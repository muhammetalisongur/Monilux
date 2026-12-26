#pragma once

#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace monilux {

// The settings file: INI text in UTF-8.
class Settings {
public:
    // nullopt when the text is malformed.
    static std::optional<Settings> parse(std::string_view utf8);
    std::string serialize() const;

    std::string get(std::string_view section, std::string_view key, std::string_view fallback = {}) const;
    int get_int(std::string_view section, std::string_view key, int fallback) const;
    // Line breaks in the value are replaced with spaces.
    void set(std::string_view section, std::string_view key, std::string_view value);
    std::vector<std::string> keys(std::string_view section) const;
    std::vector<std::string> sections() const;
    void erase_section(std::string_view section);

private:
    using Section = std::map<std::string, std::string, std::less<>>;
    std::map<std::string, Section, std::less<>> sections_;
};

}  // namespace monilux
