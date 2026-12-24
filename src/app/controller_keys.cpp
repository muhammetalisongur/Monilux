// Keys: what each assigned one does, the user's own shortcuts, and their page.
#include "app/controller.h"

#include <algorithm>

#include "app/key_names.h"
#include "app/language.h"
#include "core/profiles.h"
#include "platform/programs.h"
#include "platform/system.h"

namespace monilux {
namespace {

constexpr int kKeyNotches = 2;  // one key press moves two steps
constexpr int kFixedKeys = 4;   // brighter, darker, off / on, focus mode; the profiles and the user's own follow

Item make(Item::Kind kind, const std::wstring& id, std::wstring label = {}) {
    Item item;
    item.kind = kind;
    item.id = id;
    item.label = std::move(label);
    return item;
}

}  // namespace

void Controller::apply_key_settings() {
    if (!keys_) return;
    const auto job = [this](const std::string& section, const char* key, bool repeats) {
        return KeyJob{parse_binding(settings_.get(section, key)), repeats};
    };
    std::vector<KeyJob> jobs{job("keys", "up", true), job("keys", "down", true), job("keys", "toggle", false),
                             job("keys", "focus", false)};
    for (const int id : profile_ids(settings_)) jobs.push_back(job(profile_section(id), "key", false));
    for (const Shortcut& shortcut : shortcuts(settings_)) {
        jobs.push_back({parse_binding(shortcut.key),
                        shortcut.action == Shortcut::Action::up || shortcut.action == Shortcut::Action::down});
    }
    keys_->apply(settings_.get_int("keys", "brightness", 1) != 0, jobs);
}

void Controller::on_key(int job) {
    if (job < 2) {
        if (locked_) return;
        on_wheel((job == 0 ? 1 : -1) * kKeyNotches * WHEEL_DELTA);
        peek_flyout();
    } else if (job == 2) {
        toggle_screens();
    } else if (job == 3) {
        set_focus_mode(!focus_);
    } else {
        std::size_t index = static_cast<std::size_t>(job - kFixedKeys);
        const auto profiles = profile_ids(settings_);
        if (index < profiles.size()) return choose_profile(profiles[index]);
        index -= profiles.size();
        const auto own = shortcuts(settings_);
        if (index < own.size()) run_shortcut(own[index]);
    }
}

// The off key for the chosen monitors.
void Controller::toggle_screens() {
    if (settings_.get("keys", "off") == "windows") return screens_off();
    if (const auto targets = power_targets(); !targets.empty()) switched_ = targets;
    toggle_power(switched_);
}

// Windows turns every screen off until the mouse or a key is used. After a pause: the key or
// button that asked for it is still coming up, and that would wake them at once.
void Controller::screens_off() {
    if (!locked_) SetTimer(window_, kScreenOffTimer, 700, nullptr);
}

void Controller::toggle_power(const std::vector<std::wstring>& ids) {
    if (ids.empty() || locked_) return;
    // The key decides about these now, not a profile.
    std::erase_if(profile_off_, [&](const std::wstring& id) { return std::find(ids.begin(), ids.end(), id) != ids.end(); });
    monitors_.toggle_power(ids);
}

void Controller::run_shortcut(const Shortcut& shortcut) {
    if (locked_) return;
    const std::wstring wanted = widen(shortcut.monitor);
    if (shortcut.action == Shortcut::Action::off) {
        // One that is off can be missing from the list: a chosen one is asked by its id.
        if (!wanted.empty()) return toggle_power({wanted});
        for (const MonitorState& monitor : state_.monitors) {
            if (!monitor.internal && std::find(all_switched_.begin(), all_switched_.end(), monitor.id) == all_switched_.end()) {
                all_switched_.push_back(monitor.id);
            }
        }
        return toggle_power(all_switched_);
    }
    std::vector<std::wstring> touched;
    for (const MonitorState& monitor : state_.monitors) {
        if (wanted.empty() || monitor.id == wanted) touched.push_back(monitor.id);
    }
    if (touched.empty()) return;
    changed_by_hand(touched);
    cancel_ramp();
    gate_.changed();
    for (MonitorState& monitor : state_.monitors) {
        if (std::find(touched.begin(), touched.end(), monitor.id) == touched.end()) continue;
        const int change = shortcut.action == Shortcut::Action::up ? shortcut.amount : -shortcut.amount;
        monitor.percent = shortcut.action == Shortcut::Action::set ? shortcut.amount : std::clamp(monitor.percent + change, 0, 100);
        write(monitor);
    }
    if (wanted.empty()) move_panel(linked_level());
    update_icon();
    flyout_.update(rows(), linked_);
    settings_window_.refresh();
    peek_flyout();
}

POINT Controller::flyout_anchor() const {
    RECT icon{};
    if (tray_.bounds(icon)) return {(icon.left + icon.right) / 2, icon.top};
    POINT pointer{};
    GetCursorPos(&pointer);
    return pointer;
}

// The answer to a key: the levels, for a moment. Never over a game or a film.
void Controller::peek_flyout() {
    if (settings_.get_int("keys", "show", 1) == 0 || locked_ || state_.monitors.empty() || full_screen_in_front()) return;
    flyout_.peek(rows(), linked_, flyout_anchor());
}

std::wstring Controller::shortcut_name(const Shortcut& shortcut) const {
    constexpr const char* labels[] = {"key_up", "key_down", "act_set", "key_power"};
    std::wstring name = tr(labels[static_cast<int>(shortcut.action)]);
    if (shortcut.action == Shortcut::Action::set) name += L": " + std::to_wstring(shortcut.amount) + L"%";
    std::wstring monitor = tr("all_monitors");
    for (const MonitorState& known : state_.monitors) {
        if (known.id == widen(shortcut.monitor)) monitor = known.label;
    }
    if (!shortcut.monitor.empty() && monitor == tr("all_monitors")) monitor = tr("monitor");  // not connected now
    return name + L"  \u00B7  " + monitor;
}

std::wstring Controller::owner_name(const KeyOwner& owner) const {
    if (owner.section == "keys") {
        return tr(owner.key == "up" ? "key_up" : owner.key == "down" ? "key_down" : owner.key == "toggle" ? "key_power" : "focus_mode");
    }
    for (const int id : profile_ids(settings_)) {
        if (profile_section(id) == owner.section) return profile_name(id);
    }
    for (const Shortcut& shortcut : shortcuts(settings_)) {
        if (shortcut_section(shortcut.id) == owner.section) return shortcut_name(shortcut);
    }
    return {};
}

// A row that holds one key: assign, change and take away work the same everywhere.
Item Controller::key_row(const std::wstring& id, std::wstring label, const std::string& section, const std::string& key) {
    Item item = make(Item::Kind::key, id, std::move(label));
    const auto binding = parse_binding(settings_.get(section, key));
    item.value = binding ? binding_name(*binding) : tr("key_none");
    item.button = tr(binding ? "key_change" : "key_assign");
    const auto store_key = [this, id, section, key](const std::string& text) {
        const KeyOwner before = key_owner(settings_, text);
        // Said, not done in silence: the key no longer does what it did.
        if (!before.section.empty() && !(before == KeyOwner{section, key})) {
            settings_window_.hint(id, tr("key_moved") + L" " + owner_name(before));
        }
        release_key(settings_, text);
        store(section, key, text);
        apply_key_settings();
    };
    item.captured = [store_key](std::optional<KeyBinding> chosen) { store_key(chosen ? to_string(*chosen) : ""); };
    if (binding) item.clicked = [store_key] { store_key(""); };
    return item;
}

void Controller::keys_page(std::vector<Item>& items) {
    items.push_back(make(Item::Kind::heading, L"h.keys", tr("shortcuts")));
    const struct { const wchar_t* id; const char* label; const char* key; } fixed[] = {
        {L"keys.up", "key_up", "up"}, {L"keys.down", "key_down", "down"}, {L"keys.toggle", "key_power", "toggle"},
        {L"keys.focus", "focus_mode", "focus"}};
    for (const auto& row : fixed) {
        Item item = key_row(row.id, tr(row.label), "keys", row.key);
        item.joined = &row != fixed;
        items.push_back(item);
    }
    shortcut_rows(items);

    items.push_back(make(Item::Kind::heading, L"h.keys.how", tr("options")));
    Item brightness = toggle(L"keys.brightness", "brightness_keys", "keys", "brightness", true, [this] { apply_key_settings(); });
    brightness.detail = tr("brightness_keys_detail");
    items.push_back(brightness);
    Item show = toggle(L"keys.show", "show_levels", "keys", "show", true);
    show.detail = tr("show_levels_detail");
    items.push_back(show);

    Item step = make(Item::Kind::field, L"keys.step", tr("step"));
    step.detail = tr("step_detail");
    step.field_kind = FieldKind::number;
    step.value = std::to_wstring(settings_.get_int("keys", "step", 5));
    step.submitted = [this, shown = step.value](const std::wstring& text) {
        if (text == shown) return;
        store("keys", "step", std::to_string(std::clamp(std::wcstol(text.c_str(), nullptr, 10), 1L, 25L)));
        settings_window_.refresh();
    };
    items.push_back(step);

    Item off = make(Item::Kind::choice, L"keys.off", tr("off_action"));
    off.options = {tr("off_monitors"), tr("off_windows")};
    off.selected = settings_.get("keys", "off") == "windows" ? 1 : 0;
    off.changed = [this](int index) { store("keys", "off", index ? "windows" : "monitors"); };
    items.push_back(off);

    items.push_back(make(Item::Kind::heading, L"h.wheel", tr("wheel")));
    const Item wheel = toggle(L"wheel.enabled", "wheel_on", "wheel", "enabled", true);
    items.push_back(wheel);
    if (!wheel.on) return;
    Item invert = toggle(L"wheel.invert", "wheel_invert", "wheel", "invert", false);
    invert.joined = true;
    items.push_back(invert);
}

// The user's own: closed, one line says everything; open, it is put together from plain choices.
void Controller::shortcut_rows(std::vector<Item>& items) {
    for (const Shortcut& shortcut : shortcuts(settings_)) {
        const std::wstring suffix = L"." + std::to_wstring(shortcut.id);
        const auto binding = parse_binding(shortcut.key);
        if (!section(items, L"shortcut" + suffix, shortcut_name(shortcut), binding ? binding_name(*binding) : tr("key_none"))) continue;
        const std::size_t from = items.size();
        items.push_back(key_row(L"shortcut.key" + suffix, tr("shortcut"), shortcut_section(shortcut.id), "key"));

        const auto change = [this, id = shortcut.id](auto&& edit) {
            for (Shortcut& found : shortcuts(settings_)) {
                if (found.id != id) continue;
                edit(found);
                save_shortcut(settings_, found);
            }
            save_settings(settings_);
            apply_key_settings();
        };
        Item action = make(Item::Kind::choice, L"shortcut.action" + suffix, tr("action"));
        action.options = {tr("key_up"), tr("key_down"), tr("act_set"), tr("key_power")};
        action.selected = static_cast<int>(shortcut.action);
        action.changed = [change](int index) {
            change([&](Shortcut& found) {
                const auto wanted = static_cast<Shortcut::Action>(std::clamp(index, 0, 3));
                const auto steps = [](Shortcut::Action value) { return value == Shortcut::Action::up || value == Shortcut::Action::down; };
                // A level makes no sense as a step, nor the other way round.
                if (steps(wanted) != steps(found.action)) found.amount = steps(wanted) ? 10 : 50;
                found.action = wanted;
            });
        };
        items.push_back(action);

        std::vector<std::string> ids{""};
        Item where = make(Item::Kind::choice, L"shortcut.monitor" + suffix, tr("which_monitor"));
        where.options.push_back(tr("all_monitors"));
        for (const MonitorState& monitor : state_.monitors) {
            if (shortcut.action == Shortcut::Action::off && monitor.internal) continue;  // it cannot be switched off alone
            ids.push_back(narrow(monitor.id));
            where.options.push_back(monitor.label);
            if (ids.back() == shortcut.monitor) where.selected = static_cast<int>(ids.size()) - 1;
        }
        where.changed = [change, ids](int index) {
            if (index >= 0 && index < static_cast<int>(ids.size())) change([&](Shortcut& found) { found.monitor = ids[index]; });
        };
        items.push_back(where);

        if (shortcut.action != Shortcut::Action::off) {
            const bool level = shortcut.action == Shortcut::Action::set;
            Item amount = make(Item::Kind::slider, L"shortcut.amount" + suffix, tr(level ? "brightness" : "step_size"));
            amount.level = shortcut.amount;
            amount.changed = [this, id = shortcut.id](int value) {  // read when the key is used: nothing to register again
                store(shortcut_section(id), "amount", std::to_string(value));
            };
            items.push_back(amount);
        }
        Item remove = make(Item::Kind::action, L"shortcut.remove" + suffix);
        remove.button = tr("remove");
        remove.quiet = true;
        remove.clicked = [this, id = shortcut.id] {
            remove_shortcut(settings_, id);
            save_settings(settings_);
            apply_key_settings();
        };
        items.push_back(remove);
        join(items, from);
    }
    Item add = make(Item::Kind::action, L"shortcut.add", tr("shortcut_add"));
    add.detail = tr("shortcut_add_detail");
    add.button = tr("add");
    add.quiet = true;
    add.clicked = [this] {
        open_.insert(L"shortcut." + std::to_wstring(add_shortcut(settings_)));  // opened at once, to be filled in
        save_settings(settings_);
        apply_key_settings();
    };
    items.push_back(add);
}

}  // namespace monilux
