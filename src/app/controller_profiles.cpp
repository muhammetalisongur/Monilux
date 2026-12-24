// Profiles: named sets of levels, night light and theme, and their page.
#include "app/controller.h"

#include <algorithm>

#include "app/key_names.h"
#include "app/language.h"
#include "core/profiles.h"
#include "platform/appearance.h"
#include "platform/system.h"

namespace monilux {
namespace {

Item make(Item::Kind kind, const std::wstring& id, std::wstring label = {}) {
    Item item;
    item.kind = kind;
    item.id = id;
    item.label = std::move(label);
    return item;
}

}  // namespace

std::wstring Controller::profile_name(int id) const {
    const std::wstring own = widen(settings_.get(profile_section(id), "name"));
    if (!own.empty()) return own;
    constexpr const char* standard[] = {"profile_work", "profile_film", "profile_game"};
    return id <= 3 ? tr(standard[id - 1]) : tr("profile") + L" " + std::to_wstring(id);
}

bool Controller::profile_saved(int id) const { return settings_.get_int(profile_section(id), "saved", 0) != 0; }

std::vector<int> Controller::saved_profiles() const {
    std::vector<int> ids = profile_ids(settings_);
    std::erase_if(ids, [this](int id) { return !profile_saved(id); });
    return ids;
}

void Controller::capture_profile(int id) {
    const std::string section = profile_section(id);
    for (const MonitorState& monitor : state_.monitors) {
        settings_.set(section, "level:" + narrow(monitor.id), std::to_string(monitor.percent));
        std::string contrast;
        for (const MonitorDetails& details : details_) {
            if (details.id == monitor.id && details.contrast) contrast = std::to_string(*details.contrast);
        }
        settings_.set(section, "contrast:" + narrow(monitor.id), contrast);
    }
    store(section, "saved", "1");
}

// Applied once: the schedule takes over again at its next change.
void Controller::apply_profile(int id) {
    if (locked_ || !profile_saved(id)) return;
    const std::string section = profile_section(id);
    cancel_ramp();
    gate_.changed();
    for (MonitorState& monitor : state_.monitors) {
        const int level = settings_.get_int(section, "level:" + narrow(monitor.id), -1);
        if (level >= 0) {
            monitor.percent = std::min(level, 100);
            write(monitor);
        }
        const int contrast = settings_.get_int(section, "contrast:" + narrow(monitor.id), -1);
        if (contrast >= 0 && !monitor.internal) {
            monitors_.set_feature(monitor.id, vcp::kContrast, std::min(contrast, 100));
            for (MonitorDetails& details : details_) {
                if (details.id == monitor.id) details.contrast = std::min(contrast, 100);
            }
        }
    }
    move_panel(linked_level());
    const std::string night = settings_.get(section, "night");
    if (night == "on" || night == "off") set_night_light(night == "on");
    const std::string theme = settings_.get(section, "theme");
    if (theme == "light" || theme == "dark") show_theme(theme == "light");
    update_icon();
    flyout_.update(rows(), linked_);
    settings_window_.refresh();
}

void Controller::profiles_page(std::vector<Item>& items) {
    // Contrast is saved with a profile, so it has to be known.
    if (!details_requested_) {
        details_requested_ = true;
        monitors_.read_details(kDetailsMessage);
    }
    const auto ids = profile_ids(settings_);
    const auto add = [this, &items] {
        Item item = make(Item::Kind::action, L"profile.add", tr("profile_add"));
        item.button = tr("add");
        item.quiet = true;
        item.clicked = [this] {
            selected_profile_ = add_profile(settings_);
            save_settings(settings_);
        };
        items.push_back(item);
    };
    if (ids.empty()) {
        add();
        return;
    }
    if (std::find(ids.begin(), ids.end(), selected_profile_) == ids.end()) selected_profile_ = ids.front();
    const int id = selected_profile_;
    const std::string section = profile_section(id);
    const std::wstring suffix = L"." + std::to_wstring(id);

    Item selector = make(ids.size() <= 4 ? Item::Kind::segments : Item::Kind::choice, L"profile.select", tr("profile"));
    for (std::size_t i = 0; i < ids.size(); ++i) {
        selector.options.push_back(profile_name(ids[i]));
        if (ids[i] == id) selector.selected = static_cast<int>(i);
    }
    selector.changed = [this, ids](int chosen) {
        if (chosen < static_cast<int>(ids.size())) selected_profile_ = ids[chosen];
    };
    items.push_back(selector);

    Item name = make(Item::Kind::field, L"profile.name" + suffix, tr("name"));
    name.value = widen(settings_.get(section, "name"));
    name.placeholder = profile_name(id);
    name.submitted = [this, section, shown = name.value](const std::wstring& text) {
        if (text == shown) return;
        store(section, "name", narrow(text));
        settings_window_.refresh();
    };
    items.push_back(name);

    // Saved before the monitors have answered, the contrast would be missing.
    if (!details_ready_) {
        items.push_back(make(Item::Kind::note, L"profile.reading" + suffix, tr("refreshing")));
    } else {
        Item save = make(Item::Kind::action, L"profile.save" + suffix, tr("profile_save"));
        save.detail = tr(profile_saved(id) ? "profile_save_detail" : "profile_empty");
        save.button = tr("save");
        save.quiet = profile_saved(id);
        save.clicked = [this, id] { capture_profile(id); };
        items.push_back(save);
    }
    if (profile_saved(id)) {
        Item apply = make(Item::Kind::action, L"profile.apply" + suffix, tr("profile_apply"));
        apply.button = tr("apply");
        apply.clicked = [this, id] { apply_profile(id); };
        items.push_back(apply);
    }

    Item key = make(Item::Kind::key, L"profile.key" + suffix, tr("shortcut"));
    const auto binding = parse_binding(settings_.get(section, "key"));
    key.value = binding ? binding_name(*binding) : tr("key_none");
    key.button = tr("key_change");
    key.captured = [this, section](std::optional<KeyBinding> chosen) {
        store(section, "key", chosen ? to_string(*chosen) : "");
    };
    items.push_back(key);

    const auto segments = [&](const wchar_t* row, const char* label, const char* key, const char* first, const char* second,
                              const char* first_label, const char* second_label) {
        items.push_back(make(Item::Kind::heading, std::wstring(L"h.") + row + suffix, tr(label)));
        Item item = make(Item::Kind::segments, row + suffix);
        item.options = {tr("leave"), tr(first_label), tr(second_label)};
        const std::string value = settings_.get(section, key);
        item.selected = value == first ? 1 : value == second ? 2 : 0;
        item.changed = [this, section, key = std::string(key), first = std::string(first), second = std::string(second)](int index) {
            store(section, key, index == 1 ? first : index == 2 ? second : "");
        };
        items.push_back(item);
    };
    segments(L"profile.night", "night_light", "night", "on", "off", "turn_on", "turn_off");
    segments(L"profile.theme", "theme", "theme", "light", "dark", "theme_light", "theme_dark");

    items.push_back(make(Item::Kind::heading, L"h.profile.list", tr("page_profiles")));
    add();
    Item remove = make(Item::Kind::action, L"profile.remove" + suffix, profile_name(id));
    remove.button = tr("remove");
    remove.quiet = true;
    remove.clicked = [this, id] {
        remove_profile(settings_, id);
        save_settings(settings_);
    };
    items.push_back(remove);
}

}  // namespace monilux
