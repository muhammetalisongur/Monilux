// Giving a monitor its factory values back: asked first, with what will change; undone if wanted.
#include "core/percent.h"
#include "app/controller.h"

#include <algorithm>
#include <utility>

#include "app/language.h"
#include "platform/system.h"

namespace monilux {
namespace {

// Percent of the hardware range, learned from the first reset of any monitor of that model:
// a monitor cannot be asked for its factory values.
std::string factory_section(const std::wstring& id) { return "factory:" + monitor_model(narrow(id)); }


}  // namespace

void Controller::factory_rows(std::vector<Item>& items, const MonitorState& monitor) {
    if (monitor.internal || monitor.software) return;
    std::uint8_t code = 0;
    bool known = false;
    for (const MonitorDetails& details : details_) {
        if (details.id != monitor.id) continue;
        known = true;
        code = details.reset;
    }
    if (!known) return;
    Item item;
    item.kind = Item::Kind::action;
    item.id = L"factory." + monitor.id;
    item.label = tr("factory");
    item.button = tr("reset_button");
    item.quiet = item.removes = true;
    item.enabled = code != 0 && !factory_busy_;
    item.detail = tr(code == 0 ? "factory_none" : code == kResetAll ? "factory_detail_all" : "factory_detail");
    if (factory_monitor_ == monitor.id && !factory_status_.empty()) item.detail = tr(factory_status_.c_str());
    item.clicked = [this, id = monitor.id] { ask_factory_reset(id); };
    items.push_back(item);

    if (factory_monitor_ != monitor.id || !before_factory_ || factory_busy_) return;
    Item undo;
    undo.kind = Item::Kind::action;
    undo.id = L"factory.undo." + monitor.id;
    undo.label = tr("factory_undo");
    undo.detail = tr("brightness") + L" " + percent_text(before_factory_->level.value_or(0));
    if (before_factory_->contrast) undo.detail += L"  \u00B7  " + tr("contrast") + L" " + percent_text(*before_factory_->contrast);
    if (before_factory_->volume) undo.detail += L"  \u00B7  " + tr("volume_short") + L" " + percent_text(*before_factory_->volume);
    undo.button = tr("undo");
    undo.quiet = true;
    undo.clicked = [this] { undo_factory_reset(); };
    items.push_back(undo);
}

void Controller::ask_factory_reset(const std::wstring& id) {
    const auto monitor = std::find_if(state_.monitors.begin(), state_.monitors.end(), [&](const auto& found) { return found.id == id; });
    const auto details = std::find_if(details_.begin(), details_.end(), [&](const auto& found) { return found.id == id; });
    if (monitor == state_.monitors.end() || details == details_.end() || !details->reset || factory_busy_) return;
    const bool all = details->reset == kResetAll;

    Question question;
    question.title = tr("factory_ask");
    question.text = monitor->label;
    bool unknown = false;
    const auto line = [&](const char* label, int now, const char* key) {
        const int learned = settings_.get_int(factory_section(id), key, -1);
        unknown = unknown || learned < 0;
        question.lines.push_back({tr(label), percent_text(now), learned < 0 ? tr("factory_value") : percent_text(learned)});
    };
    line("brightness", monitor->percent, "brightness");
    if (details->contrast) line("contrast", *details->contrast, "contrast");
    if (all && details->volume) line("volume_short", *details->volume, "volume");
    if (const LevelRange range = range_of(*monitor); range.low != 0 || range.high != 100) {
        question.lines.push_back({tr("range"), percent_text(range.low) + L" - " + percent_text(range.high), percent_text(0) + L" - " + percent_text(100)});
    }
    if (all) question.note = tr("factory_note_all");
    if (unknown) question.note += (all ? L" " : L"") + tr("factory_note_unknown");
    question.confirm = tr("reset_button");
    question.confirmed = [this, id] { factory_reset(id); };
    settings_window_.ask(std::move(question));
}

void Controller::factory_reset(const std::wstring& id) {
    if (locked_ || factory_busy_) return;
    end_idle();
    changed_by_hand({id});  // focus mode or a profile no longer decides about it
    cancel_ramp();
    gate_.changed();
    for (const MonitorDetails& details : details_) {
        if (details.id != id || !details.reset) continue;
        for (const MonitorState& monitor : state_.monitors) {
            if (monitor.id != id) continue;
            before_factory_ = ProfileMonitor{};
            before_factory_->level = monitor.percent;
            before_factory_->contrast = details.contrast;
            if (details.reset == kResetAll) before_factory_->volume = details.volume;
            before_factory_range_ = range_of(monitor);
        }
        factory_monitor_ = id;
        factory_status_ = "factory_working";
        factory_busy_ = true;
        monitors_.factory_reset(id, details.reset, kFactoryMessage);
    }
    flyout_.update(rows(), linked());
}

void Controller::on_factory_reset(std::unique_ptr<FactoryResult> result) {
    factory_busy_ = false;
    factory_status_ = result->accepted ? "factory_done" : "factory_failed";
    if (!result->accepted) {
        before_factory_.reset();
        settings_window_.refresh();
        return;
    }
    const std::string known = factory_section(result->id), own = monitor_section(result->id);
    const auto learn = [&](const char* key, const std::optional<int>& value) {
        if (value) settings_.set(known, key, std::to_string(*value));
    };
    settings_.set(own, "min", "");
    settings_.set(own, "max", "");
    settings_.set(own, "match_at", "");
    settings_.set(own, "match_level", "");
    settings_.set(own, "gains", "");  // its colours are the factory ones now
    warmed_.erase(result->id);
    if (details_have_colours_) load_colours();
    gate_.changed();
    for (MonitorState& monitor : state_.monitors) {
        if (monitor.id == result->id && result->brightness) monitor.percent = *result->brightness;
    }
    sync_shades();
    learn("brightness", result->brightness);
    learn("contrast", result->contrast);
    for (MonitorDetails& details : details_) {
        if (details.id != result->id) continue;
        if (result->contrast) details.contrast = result->contrast;
        if (details.reset != kResetAll) continue;
        learn("volume", result->volume);  // the other reset leaves it alone
        if (result->volume) details.volume = result->volume;
    }
    save_settings(settings_);
    update_icon();
    flyout_.update(rows(), linked());
    settings_window_.refresh();
}

void Controller::undo_factory_reset() {
    const auto before = std::exchange(before_factory_, std::nullopt);
    if (!before || locked_) return;
    factory_status_.clear();
    const std::string own = monitor_section(factory_monitor_);
    if (before_factory_range_.low != 0) settings_.set(own, "min", std::to_string(before_factory_range_.low));
    if (before_factory_range_.high != 100) settings_.set(own, "max", std::to_string(before_factory_range_.high));
    if (before_factory_range_.at) {
        settings_.set(own, "match_at", std::to_string(before_factory_range_.at));
        settings_.set(own, "match_level", std::to_string(before_factory_range_.level));
    }
    save_settings(settings_);
    end_idle();
    changed_by_hand({factory_monitor_});
    cancel_ramp();
    gate_.changed();
    for (MonitorState& monitor : state_.monitors) {
        if (monitor.id != factory_monitor_) continue;
        monitor.percent = before->level.value_or(monitor.percent);
        write(monitor);
    }
    for (MonitorDetails& details : details_) {
        if (details.id != factory_monitor_) continue;
        if (before->contrast) {
            details.contrast = before->contrast;
            monitors_.set_feature(details.id, vcp::kContrast, *before->contrast);
        }
        if (before->volume) {
            details.volume = before->volume;
            monitors_.set_feature(details.id, vcp::kVolume, *before->volume);
        }
    }
    update_icon();
    flyout_.update(rows(), linked());
}

}  // namespace monilux
