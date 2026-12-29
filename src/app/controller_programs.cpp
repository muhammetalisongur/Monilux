// Programs in the settings, by the name and the picture people know them by.
#include "app/controller.h"

#include <algorithm>
#include <utility>

#include "app/language.h"
#include "core/known_programs.h"
#include "core/profiles.h"
#include "platform/files.h"
#include "platform/programs.h"
#include "platform/system.h"

namespace monilux {
namespace {

constexpr int kFacePixels = 48;  // enough for a scale of 250 %

std::wstring small_letters(std::wstring text) {
    CharLowerBuffW(text.data(), static_cast<DWORD>(text.size()));
    return text;
}

}  // namespace

const Controller::ProgramFace& Controller::program_face(const std::string& file, const std::wstring& path) {
    const std::wstring key = small_letters(widen(file));
    const auto found = faces_.find(key);
    if (found != faces_.end() && (found->second.icon || path.empty())) return found->second;
    const KnownProgram known = known_program(settings_, file);
    const std::wstring place = path.empty() ? widen(known.path) : path;
    ProgramFace face{widen(file), program_name(place), program_icon(place, kFacePixels)};
    if (face.name.empty()) face.name = widen(known.name.empty() ? plain_program_name(file) : known.name);
    return faces_.insert_or_assign(key, std::move(face)).first->second;
}

void Controller::clear_faces() {
    for (const auto& [file, face] : faces_) {
        if (face.icon) DestroyIcon(face.icon);
    }
    faces_.clear();
}

const Controller::ProgramFace& Controller::chosen_face(const std::string& file) {
    if (!program_face(file).icon) {  // chosen by an earlier version, or moved by an update: found again while it runs
        for (const OpenProgram& program : open_programs()) {
            if (lstrcmpiW(program.file.c_str(), widen(file).c_str())) continue;
            const std::wstring name = program_face(file, program.path).name;
            if (known_program(settings_, file).path == narrow(program.path)) break;
            remember_program(settings_, file, {narrow(name), narrow(program.path)});
            save_settings(settings_);
            break;
        }
    }
    return program_face(file);
}

Item Controller::chosen_program(std::wstring id, const std::string& file, std::function<void()> remove) {
    const ProgramFace& face = chosen_face(file);
    Item item;
    item.kind = Item::Kind::action;
    item.id = std::move(id);
    item.label = face.name;
    item.picture = face.icon;
    item.icon = L'\uECAA';  // an application, while its own picture is not known
    item.joined = true;
    item.button = tr("remove");
    item.quiet = item.removes = true;
    item.clicked = [this, remove = std::move(remove)] {
        remove();
        tidy_programs(settings_);
        save_settings(settings_);
        watch_programs();
    };
    return item;
}

// Those that are open now, under the row; "Choose" among them opens the window with all others.
// Those chosen already are named on the closed row.
Item Controller::program_choice(std::wstring id, const char* label, int profile, const std::vector<std::string>& chosen) {
    struct Offer {
        std::wstring name, path;
        std::string file;
        HICON icon;
    };
    std::vector<Offer> offers;
    for (const OpenProgram& program : open_programs()) {
        const std::string file = narrow(program.file);
        if (program_taken(profile, file)) continue;
        const ProgramFace& face = program_face(file, program.path);
        offers.push_back({face.name, program.path, file, face.icon});
    }
    std::ranges::sort(offers, [](const Offer& a, const Offer& b) { return lstrcmpiW(a.name.c_str(), b.name.c_str()) < 0; });
    Item item;
    item.kind = Item::Kind::choice;
    item.id = std::move(id);
    item.label = tr(label);
    item.joined = true;
    item.selected = -1;
    item.stays = true;  // to add several
    for (const std::string& file : chosen) item.value += (item.value.empty() ? L"" : L", ") + chosen_face(file).name;
    if (chosen.empty()) {
        item.value = tr("choose");
    } else {
        item.value_short = chosen.size() == 1 ? item.value : tr("program_count");
        if (const auto at = item.value_short.find(L"{n}"); chosen.size() > 1 && at != std::wstring::npos) {
            item.value_short.replace(at, 3, std::to_wstring(chosen.size()));
        }
    }
    item.options = {tr("choose")};
    item.pictures = {nullptr};
    for (const Offer& offer : offers) {
        // Two that call themselves the same are told apart by their files.
        const bool twice = std::ranges::count_if(offers, [&](const Offer& other) { return other.name == offer.name; }) > 1;
        item.options.push_back(twice ? offer.name + L" (" + widen(offer.file) + L")" : offer.name);
        item.pictures.push_back(offer.icon);
    }
    item.changed = [this, offers, profile](int index) {
        // Posted: the window opens once the click is over.
        if (index == 0) PostMessageW(window_, kProgramMessage, static_cast<WPARAM>(profile), 0);
        else if (index > 0 && index <= static_cast<int>(offers.size())) take_program(profile, offers[index - 1].file, offers[index - 1].name, offers[index - 1].path);
    };
    return item;
}

// The Explorer always runs: it would keep the screen on for good.
bool Controller::program_taken(int profile, const std::string& file) const {
    if (!profile) return !lstrcmpiA(file.c_str(), "explorer.exe") || keeps_awake(settings_, file);
    return std::ranges::any_of(profile_apps(settings_, profile), [&](const std::string& app) { return !lstrcmpiA(app.c_str(), file.c_str()); });
}

void Controller::take_program(int profile, const std::string& file, const std::wstring& name, const std::wstring& path) {
    if (profile) add_profile_app(settings_, profile, file);
    else add_awake_app(settings_, file);
    remember_program(settings_, file, {narrow(name), narrow(path)});
    save_settings(settings_);
    watch_programs();
}

// For a profile, or for keeping the screen on when it is 0.
void Controller::choose_program(int profile) {
    if (std::exchange(transferring_, true)) return;  // a dialog is open already
    const auto chosen = ask_program(settings_window_.handle(), tr("choose"));
    transferring_ = false;
    if (!chosen) return;
    const std::string file = narrow(chosen->file);
    // One without a file of its own cannot be recognised.
    if (file.empty() || (!profile && !lstrcmpiA(file.c_str(), "explorer.exe"))) {
        return settings_window_.hint(profile ? L"profile.app.add." + std::to_wstring(profile) : L"awake.app.add", tr("program_unfit"));
    }
    std::wstring name = program_name(chosen->path);
    if (name.empty()) name = chosen->name;
    if (const auto known = faces_.find(small_letters(chosen->file)); known != faces_.end()) {
        if (known->second.icon) DestroyIcon(known->second.icon);
        faces_.erase(known);
    }
    take_program(profile, file, name, chosen->path);
    settings_window_.refresh();
}

}  // namespace monilux
