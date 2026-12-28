#include "platform/files.h"

#include <shlobj.h>
#include <shobjidl.h>
#include <propkey.h>  // needs the ones above
#include <wrl/client.h>

#include <filesystem>
#include <fstream>

namespace monilux {
namespace {

// By these Windows remembers the last folder of each use.
constexpr GUID kSettings{0x6b1b0f5e, 0x2c57, 0x4c0e, {0x9d, 0x0a, 0x4e, 0x1f, 0x3a, 0x77, 0xc2, 0x51}};
constexpr GUID kPrograms{0xc84f03e1, 0x1b69, 0x4f52, {0xb7, 0x2e, 0x9a, 0x35, 0xd0, 0x7c, 0x18, 0x64}};
constexpr GUID kDiagnostics{0x0e4c7a92, 0x7d3f, 0x4b8a, {0x8e, 0x61, 0xb5, 0x20, 0x94, 0x1d, 0x6f, 0x38}};

std::wstring ask(REFCLSID dialog_class, HWND owner, FileUse use, const std::wstring& name) {
    Microsoft::WRL::ComPtr<IFileDialog> dialog;
    if (FAILED(CoCreateInstance(dialog_class, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog)))) return {};
    const bool plain = use == FileUse::diagnostics;
    dialog->SetClientGuid(plain ? kDiagnostics : kSettings);
    Microsoft::WRL::ComPtr<IShellItem> folder;
    if (SUCCEEDED(SHGetKnownFolderItem(plain ? FOLDERID_Desktop : FOLDERID_Documents, KF_FLAG_DEFAULT, nullptr, IID_PPV_ARGS(&folder)))) {
        dialog->SetDefaultFolder(folder.Get());
    }
    const COMDLG_FILTERSPEC filter{plain ? L"Monilux (*.txt)" : L"Monilux (*.ini)", plain ? L"*.txt" : L"*.ini"};
    dialog->SetFileTypes(1, &filter);
    dialog->SetDefaultExtension(plain ? L"txt" : L"ini");
    if (!name.empty()) dialog->SetFileName(name.c_str());
    FILEOPENDIALOGOPTIONS options{};
    dialog->GetOptions(&options);
    dialog->SetOptions(options | FOS_FORCEFILESYSTEM | FOS_DONTADDTORECENT);
    Microsoft::WRL::ComPtr<IShellItem> chosen;
    if (FAILED(dialog->Show(owner)) || FAILED(dialog->GetResult(&chosen))) return {};
    PWSTR path = nullptr;
    if (FAILED(chosen->GetDisplayName(SIGDN_FILESYSPATH, &path))) return {};
    const std::wstring result = path;
    CoTaskMemFree(path);
    return result;
}

}  // namespace

std::wstring ask_file_to_save(HWND owner, FileUse use, const std::wstring& name) { return ask(CLSID_FileSaveDialog, owner, use, name); }
std::wstring ask_file_to_open(HWND owner, FileUse use) { return ask(CLSID_FileOpenDialog, owner, use, L""); }

std::optional<PickedProgram> ask_program(HWND owner, const std::wstring& words) {
    using Microsoft::WRL::ComPtr;
    ComPtr<IFileDialog> dialog;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog)))) return std::nullopt;
    dialog->SetClientGuid(kPrograms);
    dialog->SetTitle(words.c_str());
    dialog->SetOkButtonLabel(words.c_str());
    ComPtr<IShellItem> applications;
    if (SUCCEEDED(SHGetKnownFolderItem(FOLDERID_AppsFolder, KF_FLAG_DEFAULT, nullptr, IID_PPV_ARGS(&applications)))) dialog->SetFolder(applications.Get());
    FILEOPENDIALOGOPTIONS options{};
    dialog->GetOptions(&options);
    // The applications are no files; their shortcuts say more than what they point to.
    dialog->SetOptions((options & ~FOS_FORCEFILESYSTEM) | FOS_ALLNONSTORAGEITEMS | FOS_NODEREFERENCELINKS | FOS_DONTADDTORECENT);
    ComPtr<IShellItem> chosen;
    if (FAILED(dialog->Show(owner)) || FAILED(dialog->GetResult(&chosen))) return std::nullopt;

    const auto text_of = [](PWSTR text) {
        const std::wstring result = text ? text : L"";
        CoTaskMemFree(text);
        return result;
    };
    const auto is_program = [](const std::wstring& path) { return path.size() > 4 && !lstrcmpiW(path.c_str() + path.size() - 4, L".exe"); };
    PickedProgram picked;
    PWSTR text = nullptr;
    if (SUCCEEDED(chosen->GetDisplayName(SIGDN_NORMALDISPLAY, &text))) picked.name = text_of(text);
    text = nullptr;
    if (SUCCEEDED(chosen->GetDisplayName(SIGDN_FILESYSPATH, &text))) picked.path = text_of(text);
    if (!is_program(picked.path)) {
        picked.path.clear();
        ComPtr<IShellItem2> link;
        text = nullptr;
        if (SUCCEEDED(chosen.As(&link)) && SUCCEEDED(link->GetString(PKEY_Link_TargetParsingPath, &text))) picked.path = text_of(text);
        text = nullptr;
        // Some start through their updater, which names the program itself.
        if (link && SUCCEEDED(link->GetString(PKEY_Link_Arguments, &text))) {
            const std::wstring arguments = text_of(text);
            constexpr std::wstring_view kStart = L"--processStart";
            if (const auto at = arguments.find(kStart); at != std::wstring::npos) {
                auto from = arguments.find_first_not_of(L" \"=", at + kStart.size());
                if (from != std::wstring::npos) {
                    picked.file = arguments.substr(from, arguments.find_first_of(L"\" ", from) - from);
                    picked.path.clear();
                }
            }
        }
        if (!is_program(picked.path)) picked.path.clear();
    }
    if (picked.file.empty()) picked.file = picked.path.substr(picked.path.find_last_of(L'\\') + 1);
    return picked;
}

std::optional<std::string> read_small_file(const std::wstring& path) {
    constexpr std::streamoff kMost = 1024 * 1024;
    std::ifstream in(std::filesystem::path(path), std::ios::binary | std::ios::ate);
    const std::streamoff size = in ? static_cast<std::streamoff>(in.tellg()) : -1;
    if (size < 0 || size > kMost) return std::nullopt;
    std::string text(static_cast<std::size_t>(size), '\0');
    in.seekg(0);
    if (!in.read(text.data(), size)) return std::nullopt;
    return text;
}

bool write_file(const std::wstring& path, const std::string& text) {
    std::ofstream out(std::filesystem::path(path), std::ios::binary | std::ios::trunc);
    out << text;
    return static_cast<bool>(out.flush());
}

}  // namespace monilux
