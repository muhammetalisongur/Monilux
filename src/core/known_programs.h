#pragma once

#include <string>
#include <string_view>

#include "core/settings.h"

namespace monilux {

// What a chosen program is called and where it is, so that it can be shown while it does not run.
// Programs are told apart by their file names alone.
struct KnownProgram {
    std::string name, path;  // empty when not known
};
KnownProgram known_program(const Settings& settings, std::string_view file);
void remember_program(Settings& settings, std::string_view file, const KnownProgram& program);
// Forgets those that neither a profile nor keeping the screen on asks for.
void tidy_programs(Settings& settings);
bool is_program_section(std::string_view section);

// For a program that does not say what it is called: its file name without the ending.
std::string plain_program_name(std::string_view file);

}  // namespace monilux
