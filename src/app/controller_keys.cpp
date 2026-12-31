// Keys: what each assigned one does, the user's own shortcuts, and their page.
#include "core/percent.h"
#include "app/controller.h"

#include <algorithm>
#include <cwchar>

#include "app/key_names.h"
#include "app/language.h"
#include "core/monitor_prefs.h"
#include "core/profiles.h"
#include "core/vcp.h"
#include "platform/cleaning.h"
#include "platform/appearance.h"
#include "platform/system.h"

namespace monilux {
namespace {

constexpr int kFixedKeys = 4;   // brighter, darker, off / on, focus mode; the profiles and the user's own follow

Item make(Item::Kind kind, const std::wstring& id, std::wstring label = {}) {
    Item item;
    item.kind = kind;
    item.id = id;
    item.label = std::move(label);
    return item;
}

// In the order of ShortcutStep::Action.
constexpr const char* kActionLabels[] = {"key_up", "key_down", "act_set", "key_power", "act_contrast", "act_volume",
                                         "act_input", "night_light", "theme", "act_profile", "act_vcp"};

std::wstring hex_byte(int value) {
    wchar_t text[8];
    swprintf_s(text, L"%02X", value & 0xFF);
    return text;
}

}  // namespace

void Controller::apply_key_settings() {
    if (!keys_) return;
    // A key without its feature keeps its place in the list, but is not taken from Windows.
    const auto job = [this, on = has(Feature::shortcuts)](const std::string& section, const char* key, bool repeats, bool wanted = true) {
        return KeyJob{on && wanted ? parse_binding(settings_.get(section, key)) : std::nullopt, repeats};
    };
    std::vector<KeyJob> jobs{job("keys", "up", true), job("keys", "down", true), job("keys", "toggle", false),
                             job("keys", "focus", false)};
    for (const int id : profile_ids(settings_)) jobs.push_back(job(profile_section(id), "key", false, has(Feature::profiles)));
    for (const Shortcut& shortcut : shortcuts(settings_)) {
        jobs.push_back(job(shortcut_section(shortcut.id), "key", shortcut.repeats()));
    }
    keys_->apply(settings_.get_int("keys", "brightness", 1) != 0, jobs);
}

void Controller::on_key(int job) {
    if (cleaning()) return;
    if (job < 2) {
        if (locked_) return;
        move_by_key(job == 0 ? 1 : -1);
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
    if (!has(Feature::power)) return;
    if (settings_.get("keys", "off") == "windows") return screens_off();
    if (const auto targets = key_targets(); !targets.empty()) switched_ = targets;
    toggle_power(switched_);
}

// Every screen goes off until the mouse or a key is used. After a pause: the key or
// button that asked for it is still coming up, and that would wake them at once.
void Controller::screens_off() {
    if (!locked_) SetTimer(window_, kScreenOffTimer, 700, nullptr);
}

void Controller::toggle_power(const std::vector<std::wstring>& ids) {
    if (ids.empty() || locked_) return;
    // The key decides about these now, not a profile.
    std::erase_if(profile_off_, [&](const std::wstring& id) { return std::find(ids.begin(), ids.end(), id) != ids.end(); });
    monitors_.toggle_power(ids);
    sync_warmth();
}

void Controller::run_shortcut(const Shortcut& shortcut) {
    if (locked_) return;
    bool levels = false;
    if (shortcut.cycle) {
        levels = run_step(shortcut.steps[next_step_[shortcut.id]++ % shortcut.steps.size()]);
    } else {
        for (const ShortcutStep& step : shortcut.steps) levels = run_step(step) || levels;
    }
    flyout_.update(rows(), linked());
    settings_window_.refresh();
    if (levels) peek_flyout();
}

// Steps of a feature that is off do nothing and are not offered.
bool Controller::step_available(ShortcutStep::Action action) const {
    using Action = ShortcutStep::Action;
    switch (action) {
    case Action::off: return has(Feature::power);
    case Action::contrast: return has(Feature::contrast);
    case Action::volume: return has(Feature::volume);
    case Action::input: return has(Feature::input);
    case Action::night: return has(Feature::night_light);
    case Action::theme: return has(Feature::theme);
    case Action::profile: return has(Feature::profiles);
    default: return true;
    }
}

bool Controller::run_step(const ShortcutStep& step) {
    using Action = ShortcutStep::Action;
    const std::wstring wanted = widen(step.monitor);
    if (needs_monitor(step.action) && wanted.empty()) return false;
    if (!step_available(step.action)) return false;
    switch (step.action) {
    case Action::off:
        // One that is off can be missing from the list: a chosen one is asked by its id.
        if (!wanted.empty()) {
            toggle_power({wanted});
            return false;
        }
        for (const MonitorState& monitor : state_.monitors) {
            if (can_power(monitor) && std::find(all_switched_.begin(), all_switched_.end(), monitor.id) == all_switched_.end()) {
                all_switched_.push_back(monitor.id);
            }
        }
        toggle_power(all_switched_);
        return false;
    case Action::night: {
        const auto now = night_on();
        if (step.amount != 0) switch_night(step.amount == 1);
        else if (now) switch_night(!*now);
        return false;
    }
    case Action::theme:
        if (step.amount == 0) toggle_theme();
        else show_theme(step.amount == 1);
        return false;
    case Action::profile:
        choose_profile(step.amount);
        return false;
    case Action::vcp:
        if (step.code != 0 && settings_.get_int("vcp", "accepted", 0)) {
            monitors_.send_code(wanted, static_cast<std::uint8_t>(step.code), static_cast<std::uint32_t>(step.amount), 0);
        }
        return false;
    case Action::contrast:
    case Action::volume:
    case Action::input: {
        ProfileMonitor values;
        (step.action == Action::contrast ? values.contrast : step.action == Action::volume ? values.volume : values.input) = step.amount;
        for (MonitorState& monitor : state_.monitors) {
            if (monitor.internal || (!wanted.empty() && monitor.id != wanted)) continue;
            // Some monitors wake up on any command: leave a switched off one alone.
            if (std::find(profile_off_.begin(), profile_off_.end(), monitor.id) == profile_off_.end()) set_values(monitor, values);
        }
        active_profile_ = 0;
        return false;
    }
    default: break;
    }

    std::vector<std::wstring> touched;
    for (const MonitorState& monitor : state_.monitors) {
        if (wanted.empty() || monitor.id == wanted) touched.push_back(monitor.id);
    }
    if (touched.empty()) return false;
    changed_by_hand(touched);
    cancel_ramp();
    gate_.changed();
    for (MonitorState& monitor : state_.monitors) {
        if (std::find(touched.begin(), touched.end(), monitor.id) == touched.end()) continue;
        if (step.action != Action::set) {
            step_monitor(monitor, step.action == Action::up ? step.amount : -step.amount);
            continue;
        }
        set_level(monitor, step.amount);
    }
    if (wanted.empty()) move_panel(linked_level());
    update_icon();
    return true;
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
    flyout_.peek(rows(), linked(), flyout_anchor());
}

std::wstring Controller::monitor_name(const std::string& id) const {
    if (id.empty()) return tr("all_monitors");
    for (const MonitorState& known : state_.monitors) {
        if (known.id == widen(id)) return known.label;
    }
    const std::wstring own = widen(settings_.get(monitor_section(widen(id)), "name"));
    return own.empty() ? tr("monitor") : own;  // not connected now
}

std::wstring Controller::step_name(const ShortcutStep& step) const {
    using Action = ShortcutStep::Action;
    const std::wstring percent = L": " + percent_text(step.amount);
    std::wstring name = tr(kActionLabels[static_cast<int>(step.action)]);
    switch (step.action) {
    case Action::set:
    case Action::contrast:
    case Action::volume: name += percent; break;
    case Action::input: if (step.amount) name += L": " + input_label(widen(step.monitor), static_cast<std::uint8_t>(step.amount)); break;
    case Action::night: name += L": " + tr(step.amount == 0 ? "switch_over" : step.amount == 1 ? "turn_on" : "turn_off"); break;
    case Action::theme: name += L": " + tr(step.amount == 0 ? "switch_over" : step.amount == 1 ? "tab_light" : "tab_dark"); break;
    case Action::profile: if (step.amount) name += L": " + profile_name(step.amount); break;
    case Action::vcp: name += L": " + hex_byte(step.code) + L" = " + std::to_wstring(step.amount); break;
    default: break;
    }
    if (for_a_monitor(step.action)) name += L"  \u00B7  " + monitor_name(step.monitor);
    return name;
}

std::wstring Controller::shortcut_name(const Shortcut& shortcut) const {
    std::wstring name = step_name(shortcut.steps.front());
    if (shortcut.steps.size() > 1) name += L"  +" + std::to_wstring(shortcut.steps.size() - 1);
    return name;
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
    item.key_parts = [](const KeyBinding& chosen) { return binding_parts(chosen); };
    item.key_owner = [this, section, key](const KeyBinding& chosen) {
        const KeyOwner now = key_owner(settings_, to_string(chosen));
        return now.section.empty() || now == KeyOwner{section, key} ? std::wstring() : owner_name(now);
    };
    item.captured = [store_key](std::optional<KeyBinding> chosen) { store_key(chosen ? to_string(*chosen) : ""); };
    if (binding) item.clicked = [store_key] { store_key(""); };
    return item;
}

void Controller::keys_page(std::vector<Item>& items) {
    if (has(Feature::shortcuts)) assigned_key_rows(items);
    key_option_rows(items);
}

void Controller::assigned_key_rows(std::vector<Item>& items) {
    items.push_back(make(Item::Kind::heading, L"h.keys", tr("shortcuts")));
    const struct { const wchar_t* id; const char* label; const char* key; wchar_t icon; } fixed[] = {
        {L"keys.up", "key_up", "up", L'\uE706'}, {L"keys.down", "key_down", "down", L'\uEC8A'},
        {L"keys.toggle", "key_power", "toggle", L'\uE7E8'}, {L"keys.focus", "focus_mode", "focus", L'\uE7B3'}};
    for (const auto& row : fixed) {
        // A key for the focus mode where that mode is not offered would do nothing.
        if (row.key == std::string_view("focus") && !focus_possible()) continue;
        Item item = key_row(row.id, tr(row.label), "keys", row.key);
        item.icon = row.icon;
        if (row.key == std::string_view("focus")) item.detail = tr("about_panel_focus");
        if (row.key == std::string_view("toggle")) {
            const auto targets = key_targets();
            const auto able = std::count_if(state_.monitors.begin(), state_.monitors.end(), [this](const MonitorState& monitor) { return can_power(monitor); });
            const bool windows = settings_.get("keys", "off") == "windows";
            const bool all = windows || static_cast<std::ptrdiff_t>(targets.size()) == able;
            // Saying "all monitors" where not one of them can be switched off would promise too much.
            if (!windows && able == 0) item.detail = tr("off_none");
            else if (all) item.detail = tr("all_monitors");
            else for (const std::wstring& id : targets) item.detail += (item.detail.empty() ? L"" : L", ") + monitor_name(narrow(id));
        }
        items.push_back(item);
        if (row.key == std::string_view("toggle") && !settings_.get("keys", "toggle").empty()) off_key_rows(items);
    }
    shortcut_rows(items);
    items.push_back(make(Item::Kind::note, L"keys.pad", tr("pad_note")));
}

// What the power key does and, for the monitors themselves, to which.
void Controller::off_key_rows(std::vector<Item>& items) {
    Item off = make(Item::Kind::choice, L"keys.off", tr("off_action"));
    off.joined = true;
    off.options = {tr("off_monitors"), tr("off_windows")};
    off.selected = settings_.get("keys", "off") == "windows" ? 1 : 0;
    off.detail = tr(off.selected ? "off_windows_detail" : "off_monitors_detail");
    off.changed = [this](int index) { store("keys", "off", index ? "windows" : "monitors"); };
    items.push_back(off);
    if (off.selected) return;

    Item cards = make(Item::Kind::choice, L"keys.off.monitors");
    cards.joined = cards.grid = cards.stays = true;
    cards.selected = -1;
    cards.picture_width = 190;
    cards.picture_height = 46;
    const auto targets = key_targets();
    std::vector<std::wstring> ids;
    for (const MonitorState& monitor : state_.monitors) {
        if (!can_power(monitor)) continue;
        ids.push_back(monitor.id);
        cards.options.push_back(monitor.label);
        cards.marks.push_back(std::find(targets.begin(), targets.end(), monitor.id) != targets.end());
    }
    if (ids.size() < 2) return;
    cards.changed = [this, ids, marks = cards.marks](int index) {
        // The last one stays: a key for no monitor would do nothing.
        if (marks[index] && std::count(marks.begin(), marks.end(), true) == 1) return;
        store(monitor_section(ids[index]), "key_off", marks[index] ? "0" : "1");
    };
    items.push_back(cards);
}

void Controller::key_option_rows(std::vector<Item>& items) {
    items.push_back(make(Item::Kind::heading, L"h.keys.how", tr("options")));
    Item brightness = toggle(L"keys.brightness", "brightness_keys", "keys", "brightness", true, [this] { apply_key_settings(); });
    brightness.detail = tr("brightness_keys_detail");
    brightness.icon = L'\uE765';
    items.push_back(brightness);
    Item show = toggle(L"keys.show", "show_levels", "keys", "show", true);
    show.detail = tr("show_levels_detail");
    show.icon = L'\uE7F4';
    items.push_back(show);

    const std::wstring steps = tr("step_wheel") + L" " + percent_text(step_of("step")) + L"  \u00B7  " + tr("page_keys") + L" " + percent_text(step_of("key_step"));
    if (section(items, L"fold.keys.step", tr("step"), steps, L'\uE9E9')) {
        const auto field = [&](const wchar_t* id, const char* label, const char* key) {
            Item step = make(Item::Kind::field, id, tr(label));
            step.joined = true;
            step.detail = percent_text(1) + L" \u2013 " + percent_text(25);
            step.field_kind = FieldKind::digits;
            step.value = std::to_wstring(step_of(key));
            step.submitted = [this, key, shown = step.value](const std::wstring& text) {
                if (text == shown) return;
                if (!text.empty()) store("keys", key, std::to_string(std::clamp(std::wcstol(text.c_str(), nullptr, 10), 1L, 25L)));
                settings_window_.refresh();
            };
            items.push_back(step);
        };
        field(L"keys.step", "step_wheel", "step");
        field(L"keys.key_step", "page_keys", "key_step");
    }

    Item wheel = toggle(L"wheel.enabled", "wheel", "wheel", "enabled", true);
    wheel.detail = tr("wheel_on");
    wheel.icon = L'\uE962';
    items.push_back(wheel);
    if (!wheel.on) return;
    Item invert = toggle(L"wheel.invert", "wheel_invert", "wheel", "invert", false);
    invert.detail = tr("wheel_invert_detail");
    invert.joined = true;
    items.push_back(invert);
}

void Controller::edit_shortcut(int id, const std::function<void(Shortcut&)>& edit) {
    for (Shortcut& found : shortcuts(settings_)) {
        if (found.id != id) continue;
        edit(found);
        save_shortcut(settings_, found);
    }
    next_step_.erase(id);
    code_status_.clear();
    save_settings(settings_);
    apply_key_settings();
}

// The user's own: closed, one line says everything; open, it is put together from plain choices.
void Controller::shortcut_rows(std::vector<Item>& items) {
    for (const Shortcut& shortcut : shortcuts(settings_)) {
        const std::wstring suffix = L"." + std::to_wstring(shortcut.id);
        const auto binding = parse_binding(shortcut.key);
        if (!section(items, L"shortcut" + suffix, shortcut_name(shortcut), binding ? binding_name(*binding) : tr("key_none"), L'\uE765')) continue;
        const std::size_t from = items.size();
        items.push_back(key_row(L"shortcut.key" + suffix, tr("shortcut"), shortcut_section(shortcut.id), "key"));
        for (std::size_t i = 0; i < shortcut.steps.size(); ++i) step_rows(items, shortcut, i);

        if (shortcut.steps.size() > 1) {
            Item cycle = make(Item::Kind::toggle, L"shortcut.cycle" + suffix, tr("step_next"));
            cycle.detail = tr("step_next_detail");
            cycle.on = shortcut.cycle;
            cycle.toggled = [this, id = shortcut.id](bool on) { edit_shortcut(id, [&](Shortcut& found) { found.cycle = on; }); };
            items.push_back(cycle);
        }
        if (shortcut.steps.size() < kMaxSteps) {
            Item more = make(Item::Kind::action, L"shortcut.more" + suffix, tr("step_add"));
            more.button = tr("add");
            more.quiet = true;
            more.clicked = [this, id = shortcut.id, count = shortcut.steps.size()] {
                edit_shortcut(id, [](Shortcut& found) { found.steps.emplace_back(); });
                const std::wstring step = L"shortcut.step." + std::to_wstring(id) + L".";
                for (std::size_t i = 1; i <= count; ++i) open_.erase(step + std::to_wstring(i));
                open_.insert(step + std::to_wstring(count + 1));  // only the new one is open
            };
            items.push_back(more);
        }
        Item remove = make(Item::Kind::action, L"shortcut.remove" + suffix, tr("shortcut_remove"));
        remove.detail = shortcut_name(shortcut) + (binding ? L"  ·  " + binding_name(*binding) : L"");
        remove.button = tr("remove");
        remove.quiet = remove.removes = true;
        remove.clicked = [this, id = shortcut.id] {
            remove_shortcut(settings_, id);
            save_settings(settings_);
            apply_key_settings();
        };
        items.push_back(remove);
        join(items, from);
    }
    Item add = make(Item::Kind::action, L"shortcut.add", tr("shortcut_add"));
    add.anywhere = true;
    add.detail = tr("shortcut_add_detail");
    add.button = tr("add");
    add.icon = L'\uE710';
    add.quiet = true;
    add.clicked = [this] {
        open_.clear();
        open_.insert(L"shortcut." + std::to_wstring(add_shortcut(settings_)));  // opened at once, to be filled in
        save_settings(settings_);
        apply_key_settings();
    };
    items.push_back(add);
}

// One step: what it does, to which monitor, and the value that goes with it.
void Controller::step_rows(std::vector<Item>& items, const Shortcut& shortcut, std::size_t index) {
    using Action = ShortcutStep::Action;
    const ShortcutStep step = shortcut.steps[index];
    const std::wstring suffix = L"." + std::to_wstring(shortcut.id) + L"." + std::to_wstring(index + 1);
    const auto change = [this, id = shortcut.id, index](auto&& edit) {
        edit_shortcut(id, [&](Shortcut& found) {
            if (index < found.steps.size()) edit(found.steps[index]);
        });
    };
    // Read when the key is used: there is nothing to register again while a slider moves.
    const auto keep = [this, id = shortcut.id, index](const char* name, int value) {
        store(shortcut_section(id), step_key(name, index), std::to_string(value));
    };

    // Several steps: one line each, opened to change it.
    const bool several = shortcut.steps.size() > 1;
    if (several && !section(items, L"shortcut.step" + suffix, std::to_wstring(index + 1) + L".  " + step_name(step), {})) return;

    std::vector<std::string> external;
    for (const MonitorState& monitor : state_.monitors) {
        if (!monitor.internal) external.push_back(narrow(monitor.id));
    }
    Item action = make(Item::Kind::choice, L"shortcut.action" + suffix, tr("action"));
    std::vector<Action> offered;
    for (int i = 0; i < static_cast<int>(std::size(kActionLabels)); ++i) {
        const auto each = static_cast<Action>(i);
        if (!step_available(each) && each != step.action) continue;
        if (each == step.action) action.selected = static_cast<int>(offered.size());
        offered.push_back(each);
        action.options.push_back(tr(kActionLabels[i]));
    }
    action.changed = [change, external, offered, saved = saved_profiles()](int picked) {
        if (picked < 0 || picked >= static_cast<int>(offered.size())) return;
        const Action wanted = offered[picked];
        change([&](ShortcutStep& found) {
            if (wanted == found.action) return;
            const bool steps = found.action == Action::up || found.action == Action::down;
            if (!steps || default_amount(wanted) != default_amount(found.action)) found.amount = default_amount(wanted);
            found.action = wanted;
            if (!for_a_monitor(wanted)) found.monitor.clear();
            const bool known = std::find(external.begin(), external.end(), found.monitor) != external.end();
            if (external_only(wanted) && !known) found.monitor = needs_monitor(wanted) && !external.empty() ? external.front() : "";
            if (wanted == Action::profile && !saved.empty()) found.amount = saved.front();
        });
    };
    if (step.action == Action::off) action.detail = tr("off_switch_detail");
    items.push_back(action);

    if (for_a_monitor(step.action)) {
        std::vector<std::string> ids;
        Item where = make(Item::Kind::choice, L"shortcut.monitor" + suffix, tr("which_monitor"));
        if (!needs_monitor(step.action)) ids.push_back("");
        for (const MonitorState& monitor : state_.monitors) {
            if (step.action == Action::off && !can_power(monitor)) continue;
            if (!monitor.internal || !external_only(step.action)) ids.push_back(narrow(monitor.id));
        }
        // One that is not connected now stays chosen.
        if (std::find(ids.begin(), ids.end(), step.monitor) == ids.end()) ids.push_back(step.monitor);
        for (std::size_t i = 0; i < ids.size(); ++i) {
            where.options.push_back(ids[i].empty() && needs_monitor(step.action) ? tr("choose") : monitor_name(ids[i]));
            if (ids[i] == step.monitor) where.selected = static_cast<int>(i);
        }
        where.changed = [change, ids](int picked) {
            if (picked < 0 || picked >= static_cast<int>(ids.size())) return;
            change([&](ShortcutStep& found) {
                if (found.action == Action::input && found.monitor != ids[picked]) found.amount = 0;  // it has its own inputs
                found.monitor = ids[picked];
            });
        };
        items.push_back(where);
    }

    // A choice between values: `values` holds what each option stands for.
    const auto choice = [&](const char* label, std::vector<std::wstring> options, std::vector<int> values) {
        Item item = make(Item::Kind::choice, L"shortcut.value" + suffix, tr(label));
        const auto now = std::find(values.begin(), values.end(), step.amount);
        if (now == values.end()) {
            options.insert(options.begin(), tr("choose"));
            values.insert(values.begin(), step.amount);
        } else {
            item.selected = static_cast<int>(now - values.begin());
        }
        item.options = std::move(options);
        item.changed = [change, values](int picked) {
            if (picked >= 0 && picked < static_cast<int>(values.size())) change([&](ShortcutStep& found) { found.amount = values[picked]; });
        };
        items.push_back(item);
    };
    const auto slider = [&](const char* label) {
        Item item = make(Item::Kind::slider, L"shortcut.amount" + suffix, tr(label));
        item.level = step.amount;
        item.changed = [keep](int value) { keep("amount", value); };
        items.push_back(item);
    };
    switch (step.action) {
    case Action::up:
    case Action::down: slider("step_size"); break;
    case Action::set: slider("brightness"); break;
    case Action::contrast: slider("contrast"); break;
    case Action::volume: slider("volume"); break;
    case Action::off: break;
    case Action::night: choice("night_light", {tr("switch_over"), tr("turn_on"), tr("turn_off")}, {0, 1, 2}); break;
    case Action::theme: choice("theme", {tr("switch_over"), tr("tab_light"), tr("tab_dark")}, {0, 1, 2}); break;
    case Action::profile: {
        const auto saved = saved_profiles();
        if (saved.empty()) {
            items.push_back(make(Item::Kind::note, L"shortcut.none" + suffix, tr("profile_none")));
            break;
        }
        std::vector<std::wstring> names;
        for (const int id : saved) names.push_back(profile_name(id));
        choice("profile", names, saved);
        break;
    }
    case Action::input: {
        load_details();
        std::vector<std::wstring> names;
        std::vector<int> values;
        for (const MonitorDetails& details : details_) {
            if (narrow(details.id) != step.monitor) continue;
            for (const std::uint8_t input : details.inputs) {
                names.push_back(input_label(details.id, input));
                values.push_back(input);
            }
        }
        if (names.empty()) items.push_back(make(Item::Kind::note, L"shortcut.none" + suffix, tr(details_ready_ ? "input_none" : "refreshing")));
        else choice("input", names, values);
        break;
    }
    case Action::vcp: {
        items.push_back(make(Item::Kind::note, L"vcp.warning" + suffix, tr("vcp_warning")));
        const Item accept = toggle((L"vcp.accept" + suffix).c_str(), "vcp_accept", "vcp", "accepted", false);
        items.push_back(accept);
        if (!accept.on) break;  // until then the key sends nothing either
        const auto field = [&](const wchar_t* id, const char* label, FieldKind kind, std::wstring value, int base, const char* name) {
            Item item = make(Item::Kind::field, id + suffix, tr(label));
            item.field_kind = kind;
            item.value = value;
            item.submitted = [this, keep, base, name, shown = value](const std::wstring& text) {
                if (text == shown || text.empty()) return;
                keep(name, static_cast<int>(std::min(std::wcstoul(text.c_str(), nullptr, base), base == 16 ? 0xFFul : 0xFFFFul)));
                code_status_.clear();
                settings_window_.refresh();
            };
            return item;
        };
        Item code = field(L"vcp.code", "vcp_code", FieldKind::hex, hex_byte(step.code), 16, "code");
        code.detail = tr("vcp_code_detail");
        items.push_back(code);
        items.push_back(field(L"vcp.value", "vcp_value", FieldKind::digits, std::to_wstring(step.amount), 10, "amount"));
        if (restores_factory(step.code)) items.push_back(make(Item::Kind::note, L"vcp.factory" + suffix, tr("vcp_factory")));
        Item send = make(Item::Kind::action, L"vcp.try" + suffix, tr("vcp_try"));
        send.detail = code_row_ == suffix ? code_status_ : L"";
        send.button = tr("try");
        send.quiet = true;
        send.enabled = step.code != 0 && !step.monitor.empty();
        send.clicked = [this, suffix, id = shortcut.id, index] {
            for (const Shortcut& found : shortcuts(settings_)) {
                if (found.id != id || index >= found.steps.size() || found.steps[index].action != Action::vcp || !found.steps[index].code) continue;
                code_row_ = suffix;
                code_status_ = tr("refreshing");
                monitors_.send_code(widen(found.steps[index].monitor), static_cast<std::uint8_t>(found.steps[index].code),
                                    static_cast<std::uint32_t>(found.steps[index].amount), kCodeMessage);
            }
        };
        items.push_back(send);
        break;
    }
    }
    if (!several) return;
    Item remove = make(Item::Kind::action, L"shortcut.step.remove" + suffix, tr("step_remove"));
    remove.detail = std::to_wstring(index + 1) + L".  " + step_name(step);
    remove.button = tr("remove");
    remove.quiet = remove.removes = true;
    remove.clicked = [this, id = shortcut.id, index] {
        edit_shortcut(id, [&](Shortcut& found) {
            if (found.steps.size() > 1 && index < found.steps.size()) found.steps.erase(found.steps.begin() + static_cast<std::ptrdiff_t>(index));
        });
        for (int i = 1; i <= kMaxSteps; ++i) open_.erase(L"shortcut.step." + std::to_wstring(id) + L"." + std::to_wstring(i));
    };
    items.push_back(remove);
}

void Controller::on_code_sent(bool accepted, int value) {
    code_status_ = tr(accepted ? "vcp_sent" : "vcp_refused");
    if (accepted && value >= 0) code_status_ += L"  \u00B7  " + tr("vcp_now") + L" " + std::to_wstring(value);
    settings_window_.refresh();
}

}  // namespace monilux
