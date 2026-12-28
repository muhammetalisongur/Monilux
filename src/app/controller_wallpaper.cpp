// The wallpaper that goes with the theme: its gallery, slideshows, and the way back.
#include "app/controller.h"

#include <shobjidl.h>

#include <algorithm>
#include <cstdint>
#include <iterator>
#include <utility>

#include "app/language.h"
#include "core/looks.h"
#include "core/scenes.h"
#include "platform/appearance.h"
#include "platform/looks.h"
#include "platform/system.h"

namespace monilux {
namespace {

enum Kind { kWindows, kHills, kSky, kWaves, kBlends, kColours, kOwn };  // of the pictures in the gallery

Item make(Item::Kind kind, const std::wstring& id, std::wstring label = {}) {
    Item item;
    item.kind = kind;
    item.id = id;
    item.label = std::move(label);
    return item;
}

std::wstring file_name(const std::wstring& path) { return path.substr(path.find_last_of(L"\\/") + 1); }
bool same_path(const std::wstring& a, const std::wstring& b) { return !a.empty() && lstrcmpiW(a.c_str(), b.c_str()) == 0; }

bool there(const std::wstring& path) { return GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES; }

int kind_of(const std::wstring& choice) {
    if (chosen_colour(choice)) return kColours;
    if (chosen_blend(choice)) return kBlends;
    if (const Scene* scene = chosen_scene(choice)) return kHills + static_cast<int>(scene->kind);
    const auto all = windows_pictures();
    return std::ranges::any_of(all, [&](const std::wstring& path) { return same_path(path, choice); }) ? kWindows : kOwn;
}

const char* const kKindNames[] = {"", "wallpaper_hills", "wallpaper_sky", "wallpaper_waves", "wallpaper_blends", "wallpaper_plain", "wallpaper_own"};

const char* key_of(bool light) { return light ? "light" : "dark"; }

}  // namespace

bool Controller::wallpaper_each() const { return state_.monitors.size() > 1 && settings_.get_int("wallpaper", "each", 0) != 0; }

// Empty is the picture that comes with Windows; a monitor without its own has that of all.
std::wstring Controller::wallpaper_choice(bool light, const std::wstring& monitor) const {
    std::string chosen;
    if (!monitor.empty()) chosen = settings_.get(monitor_section(monitor), std::string("wallpaper_") + key_of(light));
    if (chosen.empty()) chosen = settings_.get("wallpaper", key_of(light));
    return chosen.empty() ? windows_wallpaper(light) : widen(chosen);
}

int Controller::wallpaper_layout(bool light, const std::wstring& monitor) const {
    const int all = std::clamp(settings_.get_int("wallpaper", "layout", kLayoutFill), 0, 5);
    if (monitor.empty()) return all;
    if (chosen_colour(wallpaper_choice(light, monitor))) return kLayoutFill;  // the same everywhere
    const int own = std::clamp(settings_.get_int(monitor_section(monitor), std::string("layout_") + key_of(light), all), 0, 5);
    return own == kLayoutSpan ? kLayoutFill : own;  // one monitor has nothing to span
}

bool Controller::layouts_differ(bool light) const {
    return std::ranges::any_of(state_.monitors, [&](const MonitorState& monitor) { return wallpaper_layout(light, monitor.id) != wallpaper_layout(light, state_.monitors.front().id); });
}

void Controller::wallpaper_again() {
    store("wallpaper", "applied", "again");
    apply_wallpaper();
}

// Always the one of the theme in force, whoever has chosen that.
void Controller::apply_wallpaper() {
    if (locked_ || !has(Feature::theme) || !has(Feature::wallpaper) || settings_.get("wallpaper", "mode", "leave") == "leave") return;
    if (settings_.get("theme", "mode", "leave") == "leave") return;  // it belongs to the theme
    const bool light = light_theme();
    std::string wanted = key_of(light);
    if (settings_.get_int("wallpaper", "each", 0) && settings_.get("wallpaper", "mode") == "own") {
        if (state_.monitors.empty()) return;  // not read yet
        // Another monitor needs its picture too.
        std::uint32_t mark = 2166136261u;
        for (const MonitorState& monitor : state_.monitors) {
            for (const wchar_t letter : monitor.id) mark = (mark ^ letter) * 16777619u;
        }
        // Pictures laid out here fit one size of the screens.
        if (layouts_differ(light)) {
            for (const wchar_t letter : screen_sizes()) mark = (mark ^ letter) * 16777619u;
        }
        wanted += "+" + std::to_string(mark);
    }
    if (settings_.get("wallpaper", "applied") == wanted) return;
    show_wallpaper(light);
    store("wallpaper", "applied", wanted);
}

void Controller::show_wallpaper(bool light) {
    const int layout = wallpaper_layout(light, L"");
    if (settings_.get("wallpaper", "mode") == "slides") {
        return set_wallpaper_slides(widen(settings_.get("wallpaper", light ? "light_folder" : "dark_folder")),
                                    std::clamp(settings_.get_int("wallpaper", "minutes", 30), 1, 1440), settings_.get_int("wallpaper", "shuffle", 1) != 0, layout);
    }
    if (!wallpaper_each()) {
        const std::wstring choice = wallpaper_choice(light);
        if (const auto colour = chosen_colour(choice)) return set_wallpaper_colour(*colour);
        return set_wallpapers({{L"", picture_file(choice)}}, layout);
    }
    std::vector<std::pair<std::wstring, std::wstring>> pictures;
    const bool differ = layouts_differ(light);
    for (const MonitorState& monitor : state_.monitors) {
        const std::wstring file = picture_file(wallpaper_choice(light, monitor.id));
        const int own = wallpaper_layout(light, monitor.id);
        pictures.emplace_back(monitor.id, differ && own != kLayoutFill && !file.empty() ? laid_picture(file, own, monitor.id, widen(key_of(light))) : file);
    }
    set_wallpapers(pictures, differ || state_.monitors.empty() ? kLayoutFill : wallpaper_layout(light, state_.monitors.front().id));
}

// Whether it is one that Monilux puts there.
bool Controller::own_wallpaper(const Wallpaper& shown) const {
    const auto folder = [&](const char* key) { return same_path(shown.folder, widen(settings_.get("wallpaper", key))); };
    if (!shown.folder.empty()) return folder("light_folder") || folder("dark_folder");
    if (shown.pictures.empty()) return chosen_colour(wallpaper_choice(true)) == shown.colour || chosen_colour(wallpaper_choice(false)) == shown.colour;
    return std::ranges::all_of(shown.pictures, [&](const auto& picture) {
        if (drawn_picture(picture.second)) return true;
        for (const bool light : {true, false}) {
            if (same_path(picture.second, wallpaper_choice(light))) return true;
            for (const MonitorState& monitor : state_.monitors) {
                if (same_path(picture.second, wallpaper_choice(light, monitor.id))) return true;
            }
        }
        return false;
    });
}

// Called before the first change. Turned off and on again, what is there may still be ours.
void Controller::keep_wallpaper() {
    const auto shown = current_wallpaper();
    if (!shown || (!settings_.get("wallpaper", "before").empty() && own_wallpaper(*shown))) return;
    store("wallpaper", "before", narrow(wallpaper_text(*shown)));
    set_session_mark(kWallpaperMark, true);
}

void Controller::release_wallpaper() {
    if (has(Feature::wallpaper)) {
        // Back again: what is there now is what the next time gives back.
        const bool used = settings_.get("theme", "mode", "leave") != "leave" && settings_.get("wallpaper", "mode", "leave") != "leave";
        if (used && settings_.get("wallpaper", "applied").empty() && settings_.get("wallpaper", "before").empty()) keep_wallpaper();
        return;
    }
    const auto before = parse_wallpaper(widen(settings_.get("wallpaper", "before")));
    const auto shown = current_wallpaper();
    if (!before || !shown || !own_wallpaper(*shown)) return;  // chosen in Windows meanwhile
    restore_wallpaper(*before);
    settings_.set("wallpaper", "applied", "");
    store("wallpaper", "before", "");
}

bool Controller::theme_tab(std::vector<Item>& items, const std::string& card, std::function<void(bool)> chosen) {
    const auto known = theme_tabs_.find(card);
    const bool light = known != theme_tabs_.end() ? known->second : light_theme();
    Item tab = make(Item::Kind::segments, widen(card + ".tab"));
    tab.joined = true;
    tab.options = {tr("tab_light"), tr("tab_dark")};
    tab.selected = light ? 0 : 1;
    tab.changed = [this, card, chosen](int index) {
        theme_tabs_[card] = index == 0;
        if (chosen) chosen(index == 0);
    };
    items.push_back(tab);
    return light;
}

HICON Controller::preview_of(const std::wstring& choice) {
    if (choice.empty()) return nullptr;
    if (const auto known = previews_.find(choice); known != previews_.end()) return known->second;
    HICON view = nullptr;
    if (const auto colour = chosen_colour(choice)) view = drawn_preview([&](float, float) { return *colour; });
    else if (const Blend* blend = chosen_blend(choice)) view = drawn_preview([&](float across, float down) { return blend_pixel(*blend, across, down); });
    else if (const Scene* scene = chosen_scene(choice)) view = drawn_preview([painting = Painting(*scene, 320)](float across, float down) { return painting.at(across, down); }, 320, 180);
    else view = picture_preview(choice);
    return previews_.emplace(choice, view).first->second;
}

void Controller::clear_previews() {
    for (const auto& [path, preview] : previews_) {
        if (preview) DestroyIcon(preview);
    }
    previews_.clear();
    theme_tabs_.clear();
}

void Controller::pick_wallpaper(bool light, const std::wstring& monitor, const std::wstring& choice) {
    if (monitor.empty()) store("wallpaper", key_of(light), narrow(choice));
    else store(monitor_section(monitor), std::string("wallpaper_") + key_of(light), narrow(choice));
    if (light == light_theme()) wallpaper_again();  // the other one is seen when its theme comes
}

void Controller::choose_wallpaper() {
    if (std::exchange(transferring_, true)) return;  // a dialog is open already
    const PictureFor wanted = picture_for_;
    const bool slides = settings_.get("wallpaper", "mode") == "slides";
    const HWND owner = settings_window_.handle();
    const std::wstring chosen = slides ? choose_folder(owner) : choose_picture(owner);
    transferring_ = false;
    if (chosen.empty()) return;
    if (slides) {
        store("wallpaper", wanted.light ? "light_folder" : "dark_folder", narrow(chosen));
        if (wanted.light == light_theme()) wallpaper_again();
    } else {
        store("wallpaper", "recent", narrow(with_recent(widen(settings_.get("wallpaper", "recent")), chosen)));
        pick_wallpaper(wanted.light, wanted.monitor, chosen);
    }
    settings_window_.refresh();
}

Item Controller::layout_row(const std::wstring& id, int shown, bool span, std::function<void(int)> chosen) {
    static constexpr int kLayouts[] = {kLayoutFill, kLayoutFit, kLayoutStretch, kLayoutCenter, kLayoutTile, kLayoutSpan};
    Item layout = make(Item::Kind::choice, id, tr("layout"));
    layout.joined = true;
    layout.options = {tr("layout_fill"), tr("layout_fit"), tr("layout_stretch"), tr("layout_center"), tr("layout_tile")};
    if (span) layout.options.push_back(tr("layout_span"));
    for (int i = 0; i < static_cast<int>(layout.options.size()); ++i) {
        if (shown == kLayouts[i]) layout.selected = i;
    }
    layout.changed = [chosen](int index) { chosen(kLayouts[index]); };
    return layout;
}

void Controller::wallpaper_rows(std::vector<Item>& items) {
    const std::string mode = settings_.get("wallpaper", "mode", "leave");
    const bool themed = settings_.get("theme", "mode", "leave") != "leave";
    // Without a theme there is nothing for it to follow; only the way back stays.
    if (themed) {
        Item choice = make(Item::Kind::choice, L"wallpaper.mode", tr("wallpaper"));
        choice.icon = L'\uE91B';
        choice.detail = tr("wallpaper_theme");
        choice.options = {tr("state_off"), tr("wallpaper_picture"), tr("wallpaper_slides")};
        choice.selected = mode == "own" ? 1 : mode == "slides" ? 2 : 0;
        choice.changed = [this](int index) {
            constexpr const char* names[] = {"leave", "own", "slides"};
            if (index && settings_.get("wallpaper", "mode", "leave") == "leave") keep_wallpaper();
            store("wallpaper", "mode", names[index]);
            wallpaper_again();
        };
        items.push_back(choice);
        if (mode == "own") {
            if (state_.monitors.size() > 1) {
                Item each = toggle(L"wallpaper.each", "sliders_each", "wallpaper", "each", false, [this] { wallpaper_again(); });
                each.joined = true;
                items.push_back(each);
            }
        }
        if (mode != "leave") {
            // With pictures of their own the monitors have layouts of their own too.
            if (mode == "slides" || !wallpaper_each()) {
                items.push_back(layout_row(L"wallpaper.layout", wallpaper_layout(true, L""), true, [this](int layout) {
                    store("wallpaper", "layout", std::to_string(layout));
                    wallpaper_again();
                }));
            }
            // The open gallery stays open and shows what the other theme has.
            const bool light = theme_tab(items, "wallpaper", [this](bool now_light) {
                for (const std::wstring& id : open_) {
                    if (id.starts_with(L"gallery:")) gallery_kind_ = kind_of(wallpaper_choice(now_light, id.substr(8)));
                }
            });
            if (mode == "slides") slide_rows(items, light);
            else if (!wallpaper_each()) gallery(items, light, L"");
            else for (const MonitorState& monitor : state_.monitors) gallery(items, light, monitor.id);
        }
    }

    const auto before = parse_wallpaper(widen(settings_.get("wallpaper", "before")));
    if (!before) return;
    const std::wstring shown = !before->folder.empty() ? before->folder : before->pictures.empty() ? L"" : before->pictures.front().second;
    if (!shown.empty() && !there(shown)) return;  // deleted meanwhile
    Item back = make(Item::Kind::action, L"wallpaper.before", tr("wallpaper_before"));
    back.detail = shown.empty() ? tr("wallpaper_plain") : file_name(shown);
    back.preview = preview_of(shown.empty() ? colour_choice_text(before->colour) : shown);
    back.button = tr("restore");
    back.quiet = true;
    back.joined = themed;
    if (!themed) back.icon = L'\uE7A7';
    back.clicked = [this, was = *before] {
        settings_.set("wallpaper", "mode", "leave");
        store("wallpaper", "before", "");
        restore_wallpaper(was);
    };
    items.push_back(back);
}

void Controller::gallery(std::vector<Item>& items, bool light, const std::wstring& monitor) {
    const std::wstring id = L"gallery:" + monitor;
    const std::wstring choice = wallpaper_choice(light, monitor);
    const bool open = open_.contains(id);
    Item header = make(Item::Kind::action, id, monitor.empty() ? tr("wallpaper_picture") : monitor_name(narrow(monitor)));
    header.joined = true;
    header.fold = open ? 2 : 1;
    const bool drawn = chosen_colour(choice) || chosen_blend(choice) || chosen_scene(choice);
    header.detail = drawn ? tr(kKindNames[kind_of(choice)]) : file_name(choice);
    header.preview = preview_of(choice);
    header.clicked = [this, id, choice, open] {
        std::erase_if(open_, [](const std::wstring& other) { return other.starts_with(L"gallery:"); });  // one at a time
        if (open) return;
        open_.insert(id);
        gallery_kind_ = kind_of(choice);
    };
    items.push_back(header);
    if (!open) return;
    if (!monitor.empty() && !chosen_colour(choice)) {
        items.push_back(layout_row(L"gallery.layout", wallpaper_layout(light, monitor), false, [this, light, monitor](int layout) {
            store(monitor_section(monitor), std::string("layout_") + key_of(light), std::to_string(layout));
            if (light == light_theme()) wallpaper_again();
        }));
    }

    Item kinds = make(Item::Kind::segments, L"gallery.kind");
    kinds.joined = true;
    for (int i = kWindows; i <= kOwn; ++i) kinds.options.push_back(i == kWindows ? L"Windows" : tr(kKindNames[i]));
    kinds.selected = gallery_kind_;
    kinds.changed = [this](int index) { gallery_kind_ = index; };
    items.push_back(kinds);

    std::vector<std::wstring> offered;
    if (gallery_kind_ == kWindows) offered = windows_pictures();
    if (gallery_kind_ >= kHills && gallery_kind_ <= kWaves) {
        const auto kind = static_cast<SceneKind>(gallery_kind_ - kHills);
        for (int i = 0; i < static_cast<int>(scenes(kind, light).size()); ++i) offered.push_back(scene_choice_text(kind, light, i));
    }
    if (gallery_kind_ == kBlends) {
        for (int i = 0; i < static_cast<int>(blends(light).size()); ++i) offered.push_back(blend_choice_text(light, i));
    }
    if (gallery_kind_ == kColours) {
        for (const unsigned colour : plain_colours(light)) offered.push_back(colour_choice_text(colour));
        for (const unsigned colour : windows_colours()) {
            if (std::ranges::find(plain_colours(light), colour) == plain_colours(light).end()) offered.push_back(colour_choice_text(colour));
        }
    }
    if (gallery_kind_ == kOwn) {
        offered = recent_pictures(widen(settings_.get("wallpaper", "recent")));
        std::erase_if(offered, [](const std::wstring& path) { return !there(path); });
        // Chosen before there was a list of them.
        if (kind_of(choice) == kOwn && there(choice) && std::ranges::find(offered, choice) == offered.end()) offered.insert(offered.begin(), choice);
    }
    Item grid = make(Item::Kind::choice, L"gallery.grid", header.label);
    grid.joined = true;
    grid.grid = true;
    grid.selected = -1;
    for (const std::wstring& each : offered) {
        if (same_path(each, choice)) grid.selected = static_cast<int>(grid.options.size());
        const bool file = gallery_kind_ == kWindows || gallery_kind_ == kOwn;
        grid.options.push_back(file ? file_name(each) : gallery_kind_ == kColours ? each : tr(kKindNames[gallery_kind_]) + L" " + std::to_wstring(grid.options.size() + 1));
    }
    grid.views = [this, offered](int index) { return preview_of(offered[index]); };
    grid.changed = [this, offered, light, monitor](int index) { pick_wallpaper(light, monitor, offered[index]); };
    if (!offered.empty()) items.push_back(grid);

    if (gallery_kind_ != kOwn) return;
    Item browse = make(Item::Kind::action, L"gallery.browse", tr("picture_browse"));
    browse.joined = true;
    browse.button = tr("choose");
    browse.quiet = !offered.empty();
    // The dialog opens after this press has returned: a screen reader waits for that.
    browse.clicked = [this, light, monitor] {
        picture_for_ = {light, monitor};
        PostMessageW(window_, kPictureMessage, 0, 0);
    };
    items.push_back(browse);
}

void Controller::slide_rows(std::vector<Item>& items, bool light) {
    const auto again = [this] { wallpaper_again(); };
    {
        Item item = make(Item::Kind::action, light ? L"wallpaper.light_folder" : L"wallpaper.dark_folder", tr("folder"));
        const std::wstring path = widen(settings_.get("wallpaper", light ? "light_folder" : "dark_folder"));
        item.detail = path.empty() ? tr("none_chosen") : file_name(path);
        item.preview = preview_of(path);
        item.quiet = !path.empty();
        item.button = tr("choose");
        item.joined = true;
        item.clicked = [this, light] {
            picture_for_ = {light, L""};
            PostMessageW(window_, kPictureMessage, 0, 0);
        };
        items.push_back(item);
    }
    static constexpr int kEvery[] = {1, 10, 30, 60, 360, 1440};
    Item every = make(Item::Kind::choice, L"wallpaper.every", tr("slide_every"));
    every.joined = true;
    for (int i = 0; i < static_cast<int>(std::size(kEvery)); ++i) {
        every.options.push_back(duration_text(kEvery[i]));
        if (settings_.get_int("wallpaper", "minutes", 30) == kEvery[i]) every.selected = i;
    }
    every.changed = [this, again](int index) {
        store("wallpaper", "minutes", std::to_string(kEvery[index]));
        again();
    };
    items.push_back(every);
    Item shuffle = toggle(L"wallpaper.shuffle", "slide_shuffle", "wallpaper", "shuffle", true, again);
    shuffle.joined = true;
    items.push_back(shuffle);
}

}  // namespace monilux
