#include "../../include/config/legacy.hpp"

#include <array>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <vector>

namespace {

enum class Type { INTEGER, POSITIVE, NUMBER, BOOLEAN, STRING, COLOR, COLORS, COLOR_STOPS };

struct LegacyField {
    const char* old_key;
    const char* section;
    const char* key;
    Type type;
};

constexpr LegacyField FIELDS[] = {
    {"ENABLE_FOLDER_SIZE_PERCENTAGES",      "app",            "enable_folder_size_percentages", Type::BOOLEAN},
    {"UPDATE_SIZES_ON_CLOSE",               "app",            "update_sizes_on_close",          Type::BOOLEAN},
    {"SCANNER_THREADS",                     "app",            "scanner_threads",                Type::INTEGER},
    {"SIDEBAR_GROWTH_THRESHOLD_PERCENTAGE", "sidebar",        "growth_threshold_percentage",    Type::NUMBER},
    {"SIDEBAR_WIDTH",                       "sidebar",        "width",                          Type::INTEGER},
    {"SIDEBAR_SELECTED_FOLDER_ICON",        "sidebar.icons",  "selected_folder",                Type::STRING},
    {"SIDEBAR_SELECTED_FILE_ICON",          "sidebar.icons",  "selected_file",                  Type::STRING},
    {"SIDEBAR_FOLDER_ICON",                 "sidebar.icons",  "folder",                         Type::STRING},
    {"SIDEBAR_FILE_ICON",                   "sidebar.icons",  "file",                           Type::STRING},
    {"SIDEBAR_BACK_ICON",                   "sidebar.icons",  "back",                           Type::STRING},
    {"SIDEBAR_SELECTED_SYMLINK_ICON",       "sidebar.icons",  "selected_symlink",               Type::STRING},
    {"SIDEBAR_SYMLINK_ICON",                "sidebar.icons",  "symlink",                        Type::STRING},
    {"SIDEBAR_SHOW_USAGE",                  "sidebar.columns", "usage",                         Type::BOOLEAN},
    {"SIDEBAR_SHOW_NAME",                   "sidebar.columns", "name",                          Type::BOOLEAN},
    {"SIDEBAR_SHOW_CHANGE",                 "sidebar.columns", "change",                        Type::BOOLEAN},
    {"SIDEBAR_SHOW_SIZE",                   "sidebar.columns", "size",                          Type::BOOLEAN},
    {"SIDEBAR_SHOW_ITEMS",                  "sidebar.columns", "items",                         Type::BOOLEAN},
    {"SIDEBAR_SHOW_MODIFIED",               "sidebar.columns", "modified",                      Type::BOOLEAN},
    {"SIDEBAR_GROWTH_ICON",                 "sidebar.icons",  "growth",                         Type::STRING},
    {"SIDEBAR_SHRINK_ICON",                 "sidebar.icons",  "shrink",                         Type::STRING},
    {"SIDEBAR_USAGE_COLORS",                "sidebar.colors", "usage",                          Type::COLOR_STOPS},
    {"SIDEBAR_USAGE_GRADIENT",              "sidebar.colors", "usage_gradient",                 Type::BOOLEAN},
    {"SIDEBAR_GROWTH_COLOR",                "sidebar.colors", "growth",                         Type::COLOR},
    {"SIDEBAR_SHRINK_COLOR",                "sidebar.colors", "shrink",                         Type::COLOR},
    {"CHART_MAX_SIZE_THRESHOLD_PERCENTAGE", "chart",          "max_size_threshold_percentage",  Type::NUMBER},
    {"CHART_MAX_GENERATIONS",               "chart",          "max_generations",                Type::POSITIVE},
    {"CHART_MIN_SLICES",                    "chart",          "min_slices",                     Type::INTEGER},
    {"CHART_DIM_FACTOR",                    "chart",          "dim_factor",                     Type::NUMBER},
    {"CHART_COLORS",                        "chart",          "colors",                         Type::COLORS},
};

std::string trim(const std::string& s) {
    const size_t start = s.find_first_not_of(" \t\r");
    return start == std::string::npos ? "" : s.substr(start, s.find_last_not_of(" \t\r") - start + 1);
}

// {R, G, B} to [R, G, B]
std::string convertColor(const std::string& value) {
    std::array<int, 3> color{};
    if (std::sscanf(value.c_str(), " { %d , %d , %d", &color[0], &color[1], &color[2]) != 3) {
        throw std::invalid_argument("color");
    }

    std::string result;
    for (int channel : color) {
        if (channel < 0 || channel > 255) throw std::invalid_argument("color");
        result += (result.empty() ? "[" : ", ") + std::to_string(channel);
    }

    return result + "]";
}

// Throws if the value is invalid
std::string convert(const std::string& value, Type type) {
    switch (type) {
        case Type::INTEGER:
            return std::to_string(std::stoi(value));

        case Type::POSITIVE: {
            const int number = std::stoi(value);
            if (number < 1) throw std::invalid_argument("positive");
            return std::to_string(number);
        }

        case Type::NUMBER: {
            std::ostringstream ss;
            ss << std::stod(value);
            return ss.str();
        }

        case Type::BOOLEAN:
            return value.substr(0, value.find_first_of(" \t#")) == "true" ? "true" : "false";

        case Type::STRING: {
            const size_t end = value.find('"', 1);
            if (value.empty() || value[0] != '"' || end == std::string::npos) throw std::invalid_argument("string");

            std::string result = "\"";
            for (char c : value.substr(1, end - 1)) {
                if (c == '\\') result += '\\';
                result += c;
            }
            return result + "\"";
        }

        case Type::COLOR:
            return convertColor(value);

        case Type::COLORS: {
            if (value.find('{') == std::string::npos) throw std::invalid_argument("colors");

            std::string result = "[\n";
            for (size_t at = value.find('{'); at != std::string::npos; at = value.find('{', at + 1)) {
                result += "    " + convertColor(value.substr(at)) + ",\n";
            }
            return result + "]";
        }

        // [percentage: {R, G, B}, ...]
        case Type::COLOR_STOPS: {
            if (value.find('{') == std::string::npos) throw std::invalid_argument("color stops");

            std::string result = "[\n";
            size_t start = 0;
            for (size_t at = value.find('{'); at != std::string::npos; at = value.find('{', at + 1)) {
                start = value.find_first_not_of("[,} \t", start);

                std::ostringstream percentage;
                percentage << std::stod(value.substr(start, at - start));

                result += "    { percentage = " + percentage.str() + ", color = " + convertColor(value.substr(at)) + " },\n";
                start = value.find('}', at);
            }
            return result + "]";
        }
    }

    throw std::invalid_argument("type");
}

// Replace a value of the default config, comments are kept
void replaceValue(std::string& toml, const LegacyField& field, const std::string& value) {
    const size_t section = toml.find("\n[" + std::string(field.section) + "]\n");
    if (section == std::string::npos) return;

    const std::string key = "\n" + std::string(field.key) + " = ";
    size_t start = toml.find(key, section);
    if (start == std::string::npos) return;
    start += key.size();

    size_t end;
    if (field.type == Type::COLORS || field.type == Type::COLOR_STOPS) {
        end = toml.find("\n]", start) + 2;
    } else {
        end = toml.find_first_of("#\n", start);
        end = toml.find_last_not_of(' ', end - 1) + 1;
    }

    toml.replace(start, end - start, value);
}

}

std::string LegacyConfig::toToml(const std::filesystem::path& path, std::string default_toml) {
    std::ifstream in(path);
    std::string line;

    while (std::getline(in, line)) {
        const size_t eq = line.find('=');
        if (line[0] == '#' || eq == std::string::npos) continue;

        const std::string old_key = trim(line.substr(0, eq));
        std::string value = trim(line.substr(eq + 1));

        for (const auto& field : FIELDS) {
            if (old_key != field.old_key) continue;

            // Lists can be on multiple lines, without their comments
            if (field.type == Type::COLORS || field.type == Type::COLOR_STOPS) {
                value = value.substr(0, value.find('#'));
                while (value.find(']') == std::string::npos && std::getline(in, line)) {
                    value += line.substr(0, line.find('#'));
                }
            }

            try {
                std::string converted = convert(value, field.type);

                // The space after the icons wasn't in the config. There was none if the one of a size change was empty
                const bool is_change = std::string(field.key) == "growth" || std::string(field.key) == "shrink";
                if (std::string(field.section) == "sidebar.icons" && !(is_change && converted == "\"\"")) {
                    converted.insert(converted.size() - 1, " ");
                }

                replaceValue(default_toml, field, converted);
            } catch (const std::exception&) {}
        }
    }

    return default_toml;
}
