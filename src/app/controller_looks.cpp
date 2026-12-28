// The accent colour and the mouse pointers that go with the theme. What was there before is kept
// from the first change on, and comes back as soon as they are turned off.
#include "app/controller.h"

#include <algorithm>

#include "app/language.h"
#include "core/looks.h"
#include "platform/appearance.h"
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

void Controller::apply_looks() {
    if (locked_) return;
    apply_wallpaper();
    const bool themed = has(Feature::theme) && settings_.get("theme", "mode", "leave") != "leave";
    apply_accent(themed && has(Feature::accent) && settings_.get_int("accent", "on", 0));
    apply_pointers(themed && has(Feature::pointers) && settings_.get_int("pointers", "on", 0));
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
        settings_.set("accent", "applied", "");
        store("accent", "before", "");
        return;
    }
    if (before.empty()) store("accent", "before", narrow(accent_state()));
    const std::string theme = key_of(light_theme());
    if (settings_.get("accent", "applied") == theme) return;
    if (const auto colour = parse_colour(widen(settings_.get("accent", theme)))) set_accent(*colour);
    else restore_accent(widen(settings_.get("accent", "before")));  // nothing chosen for this one
    store("accent", "applied", theme);
}

void Controller::apply_pointers(bool wanted) {
    const std::wstring before = widen(settings_.get("pointers", "before"));
    if (!wanted) {
        if (before.empty()) return;
        set_pointers(parse_pointers(before));
        settings_.set("pointers", "applied", "");
        store("pointers", "before", "");
        return;
    }
    if (before.empty()) store("pointers", "before", narrow(pointer_state()));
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

HICON Controller::pointer_view(const std::wstring& file) {
    const std::wstring key = L"pointer:" + file;
    const auto known = previews_.find(key);
    return known != previews_.end() ? known->second : previews_.emplace(key, pointer_picture(file)).first->second;
}

void Controller::looks_rows(std::vector<Item>& items) {
    if (settings_.get("theme", "mode", "leave") == "leave") return;
    const auto again = [this](const char* section) {
        store(section, "applied", "");
        apply_looks();
    };
    if (has(Feature::accent)) {
        Item on = toggle(L"accent.on", "accent", "accent", "on", false, [again] { again("accent"); });
        on.icon = L'\uE771';
        on.detail = tr("about_accent");
        items.push_back(on);
        for (const bool light : {true, false}) {
            if (!on.on) break;
            Item item = make(Item::Kind::choice, light ? L"accent.light" : L"accent.dark", tr(light ? "accent_light" : "accent_dark"));
            item.joined = true;
            const unsigned chosen = parse_colour(widen(settings_.get("accent", key_of(light)))).value_or(accent_of(widen(settings_.get("accent", "before"))));
            item.selected = -1;
            item.value = colour_choice_text(chosen);
            for (const unsigned colour : accents()) {
                if (colour == chosen) item.selected = static_cast<int>(item.options.size());
                item.options.push_back(colour_choice_text(colour));
            }
            item.views = [this](int index) { return preview_of(colour_choice_text(accents()[index])); };
            item.changed = [this, again, light](int index) {
                store("accent", key_of(light), narrow(colour_text(accents()[index])));
                if (light == light_theme()) again("accent");
            };
            items.push_back(item);
        }
    }
    if (!has(Feature::pointers)) return;
    Item on = toggle(L"pointers.on", "pointers", "pointers", "on", false, [again] { again("pointers"); });
    on.icon = L'\uE962';
    on.detail = tr("about_pointers");
    items.push_back(on);
    if (!on.on) return;
    // The one from before stands first; it may be one Windows has no name for.
    std::vector<PointerScheme> schemes{parse_pointers(widen(settings_.get("pointers", "before")))};
    for (PointerScheme& scheme : pointer_schemes()) {
        if (scheme.name != schemes.front().name) schemes.push_back(std::move(scheme));
    }
    for (const bool light : {true, false}) {
        Item item = make(Item::Kind::choice, light ? L"pointers.light" : L"pointers.dark", tr(light ? "pointers_light" : "pointers_dark"));
        item.joined = true;
        const std::wstring chosen = widen(settings_.get("pointers", key_of(light)));
        for (const PointerScheme& scheme : schemes) {
            if (scheme.name == chosen) item.selected = static_cast<int>(item.options.size());
            item.options.push_back(scheme.name.empty() ? tr("leave") : scheme.name);
            item.pictures.push_back(pointer_view(scheme.files.front()));
        }
        item.changed = [this, again, light, schemes](int index) {
            store("pointers", key_of(light), index ? narrow(schemes[index].name) : "");
            if (light == light_theme()) again("pointers");
        };
        items.push_back(item);
    }
}

}  // namespace monilux
