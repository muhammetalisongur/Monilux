#include "core/known_programs.h"

#include <algorithm>
#include <set>

#include "core/awake.h"
#include "core/profiles.h"

namespace monilux {
namespace {

constexpr std::string_view kProgram = "program:";

std::string lower(std::string_view text) {
    std::string result(text);
    std::ranges::transform(result, result.begin(), [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c; });
    return result;
}

std::string section_of(std::string_view file) { return std::string(kProgram) + lower(file); }

}  // namespace

KnownProgram known_program(const Settings& settings, std::string_view file) {
    const std::string section = section_of(file);
    return {settings.get(section, "name"), settings.get(section, "path")};
}

void remember_program(Settings& settings, std::string_view file, const KnownProgram& program) {
    if (file.empty() || file.find_first_of("[]") != std::string_view::npos) return;
    const std::string section = section_of(file);
    settings.set(section, "name", program.name);
    settings.set(section, "path", program.path);
}

void tidy_programs(Settings& settings) {
    std::set<std::string> wanted;
    for (const std::string& app : awake_apps(settings)) wanted.insert(section_of(app));
    for (const int id : profile_ids(settings)) {
        for (const std::string& app : profile_apps(settings, id)) wanted.insert(section_of(app));
    }
    for (const std::string& section : settings.sections()) {
        if (is_program_section(section) && !wanted.contains(section)) settings.erase_section(section);
    }
}

bool is_program_section(std::string_view section) { return section.starts_with(kProgram); }

std::string plain_program_name(std::string_view file) {
    const bool ends = file.size() > 4 && lower(file.substr(file.size() - 4)) == ".exe";
    return std::string(ends ? file.substr(0, file.size() - 4) : file);
}

}  // namespace monilux
