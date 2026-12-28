#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "core/settings.h"

namespace monilux {

// The settings as a file for another computer: without what only counts here and now.
std::string export_settings(Settings settings);
// nullopt when this is no settings file of Monilux. Also reads settings.ini and its backup.
std::optional<Settings> import_settings(std::string_view text);

// Whether taking `next` would change anything the user chose. What the program notes for itself does not count.
bool settings_differ(const Settings& now, const Settings& next);

// A backup that is to be used again: what the program found out meanwhile stays, and night light and
// theme are applied anew.
void revive_backup(Settings& backup, const Settings& now);

// The same monitor has another id on another computer. Ids in the file that are not connected
// become those of connected monitors of the same model that the file does not know.
void adapt_monitors(Settings& settings, const std::vector<std::string>& connected);

// What a file from elsewhere may not decide, taken from the settings in use.
void keep_own_choices(Settings& imported, const Settings& now);

}  // namespace monilux
