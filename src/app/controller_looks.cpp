// The accent colour and the mouse pointers that go with the theme. What was there before is kept
// from the first change on, and comes back as soon as they are turned off.
#include "app/controller.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "app/language.h"
#include "core/looks.h"
#include "platform/appearance.h"
#include "platform/links.h"
#include "platform/looks.h"

namespace monilux {
namespace {

Item make(Item::Kind kind, const wchar_t* id, std::wstring label) {
    Item item;
    item.kind = kind;
    item.id = id;
    item.label = std::move(label);
    return item;
}

const char* key_of(bool light) { return light ? "light" : "dark"; }

}  // namespace

// By the theme in force, also one that was chosen in Windows.
void Controller::apply_looks() {
    if (locked_) return;
    // While a sent message waits for its answer (the command line) Windows refuses every new wallpaper.
    if ((InSendMessageEx(nullptr) & (ISMEX_REPLIED | ISMEX_SEND)) == ISMEX_SEND) {
        PostMessageW(window_, kLooksMessage, 0, 0);
        return;
    }
    // First, because Windows takes an automatic one from the wallpaper that is set after it.
    accent_waits_ = false;
    apply_accent(has(Feature::accent) && settings_.get_int("accent", "on", 0));
    const std::string shown = settings_.get("wallpaper", "applied");
    apply_wallpaper();
    if (!accent_waits_ || settings_.get("wallpaper", "applied") != shown) {
        // nothing more to do: it has a new one, or needs none
    } else if (const auto same = current_wallpaper(); same && same->folder.empty()) {
        set_wallpapers(same->pictures, -1);
    }
    apply_pointers(has(Feature::pointers) && settings_.get_int("pointers", "on", 0));
}

void Controller::give_back_looks() {
    apply_accent(false);
    apply_pointers(false);
}

void Controller::apply_accent(bool wanted) {
    const std::wstring before = widen(settings_.get("accent", "before"));
    if (!wanted) {
        if (before.empty()) return;
        restore_accent(before);
        accent_back_ = {before, GetTickCount64()};
        settings_.set("accent", "applied", "");
        store("accent", "before", "");
        return;
    }
    if (before.empty()) store("accent", "before", narrow(accent_back_.recent() ? accent_back_.state : accent_state()));
    else if (parted(before).size() == 4) store("accent", "before", narrow(with_places(before, accent_places(accent_state()))));  // kept by an earlier build
    const std::string theme = key_of(light_theme());
    if (settings_.get("accent", "applied") == theme) return;
    const std::wstring kept = widen(settings_.get("accent", "before"));
    const AccentPlaces places = accent_shown(light_theme());
    if (settings_.get("accent", theme) == "auto") {
        set_automatic_accent(places);
        accent_waits_ = true;
    } else if (const auto colour = parse_colour(widen(settings_.get("accent", theme)))) {
        set_accent(*colour, places);
    } else {
        restore_accent(with_places(kept, places));  // nothing chosen for this one
    }
    store("accent", "applied", theme);
}

void Controller::apply_pointers(bool wanted) {
    const std::wstring before = widen(settings_.get("pointers", "before"));
    if (!wanted) {
        if (before.empty()) return;
        set_pointers(parse_pointers(before));
        pointers_back_ = {before, GetTickCount64()};
        settings_.set("pointers", "applied", "");
        store("pointers", "before", "");
        return;
    }
    if (before.empty()) store("pointers", "before", narrow(pointers_back_.recent() ? pointers_back_.state : pointer_state()));
    const std::string theme = key_of(light_theme());
    if (settings_.get("pointers", "applied") == theme) return;
    PointerScheme chosen = parse_pointers(widen(settings_.get("pointers", "before")));
    const std::wstring name = widen(settings_.get("pointers", theme));
    for (const PointerScheme& scheme : pointer_schemes()) {
        if (scheme.name == name) chosen = scheme;
    }
    set_pointers(chosen);
    store("pointers", "applied", theme);
}

HICON Controller::pointer_view(const std::wstring& file, int size) {
    const bool light = light_theme();
    const std::wstring key = L"pointer:" + std::to_wstring(size) + (light ? L"l" : L"d") + file;
    const auto known = previews_.find(key);
    return known != previews_.end() ? known->second : previews_.emplace(key, pointer_picture(file, size, light ? 0x000000 : 0xFFFFFF)).first->second;
}

// Windows tells of the new colour some moments after the wallpaper.
void Controller::remember_accent() {
    const std::string theme = key_of(light_theme());
    if (settings_.get("accent", "before").empty() || settings_.get("accent", theme) != "auto") return;
    const std::string found = narrow(colour_text(accent_of(accent_state())));
    if (settings_.get("accent", "found_" + theme) == found) return;
    store("accent", "found_" + theme, found);
    settings_window_.refresh();
}

// Where a theme shows its colour; as Windows had it until the user decides.
AccentPlaces Controller::accent_shown(bool light) const {
    const AccentPlaces was = accent_places(widen(settings_.get("accent", "before")));
    const std::string theme = key_of(light);
    // Windows shows it on the taskbar only while that is dark.
    return {settings_.get_int("accent", "taskbar_" + theme, was.taskbar) != 0 && !light_bar(light), settings_.get_int("accent", "titles_" + theme, was.titles) != 0};
}

// Large, so only the last one of each theme is kept.
HICON Controller::accent_view(unsigned colour, bool light, bool moving) {
    const std::wstring start = light ? L"accent:light:" : L"accent:dark:";
    AccentSample sample;
    sample.colour = colour;
    sample.light = light;
    sample.light_bar = light_bar(light);
    const AccentPlaces places = accent_shown(light);
    sample.on_taskbar = places.taskbar;
    sample.on_titles = places.titles;
    const std::wstring key = start + colour_text(colour) + (sample.light_bar ? L"l" : L"d") + (sample.on_taskbar ? L"b" : L"") + (sample.on_titles ? L"t" : L"") + (moving ? L"m" : L"");
    if (const auto known = previews_.find(key); known != previews_.end()) return known->second;
    std::erase_if(previews_, [&](const auto& entry) {
        if (!entry.first.starts_with(start)) return false;
        DestroyIcon(entry.second);
        return true;
    });
    const auto pixel = [&](float across, float down) { return sample_pixel(sample, across, down); };
    // Under the hand a coarser one will do: it is drawn many times a second.
    return previews_.emplace(key, moving ? drawn_preview(pixel, 280, 158, 12) : drawn_preview(pixel, 560, 315)).first->second;
}

// A field of hues, how bright, and the digits. Only the sample follows; Windows gets the colour once,
// by the button, because every program draws itself anew for it.
void Controller::own_accent_rows(std::vector<Item>& items, bool light, unsigned colour, std::function<void(const std::string&)> pick) {
    const auto release = [this] { settings_window_.refresh(); };  // the fine sample again
    const auto choose = [this](unsigned chosen) {
        accent_hue_ = hue_of(chosen);
        accent_moves_ = true;
        settings_window_.refresh();
    };
    // Only what shows the colour: building the page anew for every step of the hand is far too much.
    const auto follow = [this, light] {
        accent_moves_ = true;
        const unsigned now = colour_of(*accent_hue_);
        settings_window_.change(L"accent.field", [&](Item& item) { item.colour = now; });
        settings_window_.change(L"accent.sample", [&](Item& item) { item.pictures = {accent_view(now, light, true)}; });
        settings_window_.change(L"accent.own", [&](Item& item) { item.detail = colour_choice_text(now); });
        settings_window_.change(L"accent.digits", [&](Item& item) { item.value = item.placeholder = colour_text(now); });
        settings_window_.change(L"accent.use", [&](Item& item) {
            item.enabled = now != accent_was_;
            item.quiet = !item.enabled;
        });
        settings_window_.change(L"accent.colours", [&](Item& item) { item.selected = -1; });
    };
    Item field = make(Item::Kind::colour, L"accent.field", tr("accent_custom"));
    const std::wstring key = L"accent.field";
    if (!previews_.contains(key)) previews_.emplace(key, drawn_preview([](float across, float down) { return colour_of({across, 1 - down, 1}); }, 512, 168, 8));
    field.pictures = {previews_.at(key)};
    field.options = {tr("colour_hue"), tr("colour_fullness"), tr("colour_now"), tr("colour_before")};
    field.across = accent_hue_->hue;
    field.down = 1 - accent_hue_->fullness;
    field.colour = colour;
    field.colour_before = *accent_was_;
    field.pointed = [this, follow](float across, float down) {
        accent_hue_ = Hue{across, 1 - down, accent_hue_->brightness > 0 ? accent_hue_->brightness : 1};
        follow();
    };
    field.released = release;
    field.clicked = [choose, was = *accent_was_] { choose(was); };
    items.push_back(field);

    Item bright = make(Item::Kind::slider, L"accent.brightness", tr("brightness"));
    bright.level = static_cast<int>(std::lround(accent_hue_->brightness * 100));
    bright.changed = [this, follow](int percent) {
        accent_hue_->brightness = percent / 100.0f;
        follow();
    };
    bright.released = release;
    items.push_back(bright);

    Item digits = make(Item::Kind::field, L"accent.digits", tr("colour_code"));
    digits.field_kind = FieldKind::colour;
    digits.value = colour_text(colour);
    digits.placeholder = digits.value;
    digits.submitted = [this, choose, shown = digits.value](const std::wstring& text) {
        const auto typed = parse_colour(text);
        if (typed && text != shown) choose(*typed);
        else settings_window_.refresh();  // back to what it was
    };
    items.push_back(digits);

    Item use = make(Item::Kind::action, L"accent.use", tr("colour_use"));
    use.button = tr("apply");
    use.enabled = accent_moves_ && colour != *accent_was_;
    use.quiet = !use.enabled;
    use.clicked = [this, pick] {
        const std::string chosen = narrow(colour_text(colour_of(*accent_hue_)));
        open_.erase(L"accent.own");
        accent_moves_ = false;
        pick(chosen);
    };
    items.push_back(use);
}

void Controller::looks_rows(std::vector<Item>& items) {
    if (has(Feature::accent)) accent_rows(items);
    if (has(Feature::pointers)) pointer_rows(items);
}

void Controller::accent_rows(std::vector<Item>& items) {
    const auto again = [this] {
        store("accent", "applied", "");
        apply_looks();
    };
    Item on = toggle(L"accent.on", "accent", "accent", "on", false, again);
    on.icon = L'\uE771';
    on.detail = tr("about_accent");
    items.push_back(on);
    if (!on.on) return;
    const std::size_t from = items.size();
    const std::wstring before = widen(settings_.get("accent", "before"));
    const bool light = theme_tab(items, "accent", [this](bool) {
        accent_was_.reset();  // the other theme has its own
        accent_moves_ = false;
    });
    const std::string theme = key_of(light), chosen = settings_.get("accent", theme);
    const bool automatic = chosen == "auto";
    auto colour = automatic ? parse_colour(widen(settings_.get("accent", "found_" + theme))) : std::optional(parse_colour(widen(chosen)).value_or(accent_of(before)));
    // The field of the own colour starts with the one in use.
    const bool own_open = !automatic && open_.contains(L"accent.own");
    if (!own_open) {
        accent_was_.reset();
        accent_moves_ = false;
    } else {
        if (!accent_was_) accent_was_ = *colour;
        if (accent_moves_ && accent_hue_) colour = colour_of(*accent_hue_);
        else if (!accent_hue_ || colour_of(*accent_hue_) != *colour) accent_hue_ = hue_of(*colour);
    }
    const auto pick = [this, again, theme, light](const std::string& value) {
        accent_moves_ = false;
        accent_was_.reset();
        store("accent", theme, value);
        if (light == light_theme()) again();
    };
    Item source = make(Item::Kind::choice, L"accent.source", tr("accent_source"));
    source.detail = automatic ? tr("accent_auto") : L"";
    source.options = {tr("theme_auto"), tr("accent_manual")};
    source.selected = automatic ? 0 : 1;
    source.changed = [pick, shown = colour.value_or(accent_of(before))](int index) { pick(index ? narrow(colour_text(shown)) : "auto"); };
    items.push_back(source);
    if (colour) {
        Item sample = make(Item::Kind::strip, L"accent.sample", tr("preview"));
        sample.pictures = {accent_view(*colour, light)};
        sample.picture_width = 280;
        sample.picture_height = 157.5f;
        items.push_back(sample);
    }
    if (!automatic) {
        Item grid = make(Item::Kind::choice, L"accent.colours", tr("accent"));
        grid.grid = true;
        grid.picture_width = grid.picture_height = 44;
        grid.selected = -1;
        for (const unsigned each : accents()) {
            if (each == *colour) grid.selected = static_cast<int>(grid.options.size());
            grid.options.push_back(colour_choice_text(each));
        }
        grid.colours.assign(accents().begin(), accents().end());
        grid.changed = [pick](int index) { pick(narrow(colour_text(accents()[index]))); };
        items.push_back(grid);
        if (section(items, L"accent.own", tr("accent_custom"), colour_choice_text(*colour))) own_accent_rows(items, light, *colour, pick);
    }
    const auto place = [&](const wchar_t* id, const char* label, const std::string& key, bool shown) {
        Item item = make(Item::Kind::toggle, id, tr(label));
        item.on = shown;
        item.toggled = [this, again, key, light](bool on_now) {
            store("accent", key, on_now ? "1" : "0");
            if (light == light_theme()) again();
        };
        return item;
    };
    const AccentPlaces places = accent_shown(light);
    Item taskbar = place(L"accent.taskbar", "accent_taskbar", "taskbar_" + theme, places.taskbar);
    taskbar.enabled = !light_bar(light);
    if (!taskbar.enabled) taskbar.detail = tr("accent_taskbar_detail");
    items.push_back(taskbar);
    items.push_back(place(L"accent.titles", "accent_titles", "titles_" + theme, places.titles));
    join(items, from);
}

void Controller::pointer_rows(std::vector<Item>& items) {
    const auto again = [this] {
        store("pointers", "applied", "");
        apply_looks();
    };
    Item on = toggle(L"pointers.on", "pointers", "pointers", "on", false, again);
    on.icon = L'\uE962';
    on.detail = tr("about_pointers");
    items.push_back(on);
    if (!on.on) return;
    const std::size_t from = items.size();
    // The one from before stands first; it may be one Windows has no name for.
    std::vector<PointerScheme> schemes{parse_pointers(widen(settings_.get("pointers", "before")))};
    for (PointerScheme& scheme : pointer_schemes()) {
        if (scheme.name != schemes.front().name) schemes.push_back(std::move(scheme));
    }
    const bool light = theme_tab(items, "pointers");
    Item item = make(Item::Kind::choice, L"pointers.scheme", tr("pointers_scheme"));
    const std::wstring chosen = widen(settings_.get("pointers", key_of(light)));
    for (const PointerScheme& scheme : schemes) {
        if (scheme.name == chosen) item.selected = static_cast<int>(item.options.size());
        item.options.push_back(scheme.name.empty() ? tr("leave") : scheme.name);
        item.pictures.push_back(pointer_view(scheme.files.front(), 32));
    }
    item.changed = [this, again, light, schemes](int index) {
        store("pointers", key_of(light), index ? narrow(schemes[index].name) : "");
        if (light == light_theme()) again();
    };
    items.push_back(item);
    // Every pointer of the chosen scheme, the way they are.
    Item all = make(Item::Kind::strip, L"pointers.all", tr("preview"));
    all.picture_width = all.picture_height = 38;
    for (const std::wstring& file : schemes[item.selected].files) {
        if (const HICON view = pointer_view(file, 48)) all.pictures.push_back(view);
    }
    if (!all.pictures.empty()) items.push_back(all);
    Item more = make(Item::Kind::action, L"pointers.windows", tr("pointers_windows"));
    more.button = tr("open_page");
    more.quiet = true;
    more.clicked = [] { open_link(L"ms-settings:easeofaccess-mousepointer"); };
    items.push_back(more);
    join(items, from);
}

}  // namespace monilux
