#include "platform/files.h"

#include <shobjidl.h>
#include <wrl/client.h>

#include <filesystem>
#include <fstream>

namespace monilux {
namespace {

std::wstring ask(REFCLSID dialog_class, HWND owner, const std::wstring& name) {
    Microsoft::WRL::ComPtr<IFileDialog> dialog;
    if (FAILED(CoCreateInstance(dialog_class, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog)))) return {};
    const bool plain = name.ends_with(L".txt");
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

std::wstring ask_file_to_save(HWND owner, const std::wstring& name) { return ask(CLSID_FileSaveDialog, owner, name); }
std::wstring ask_file_to_open(HWND owner) { return ask(CLSID_FileOpenDialog, owner, L""); }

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
