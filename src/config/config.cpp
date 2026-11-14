#include "../../include/config/config.hpp"

#include <gen/defaults.hpp>

#include <fstream>
#include <functional>
#include <optional>
#include <pwd.h>
#include <sstream>
#include <stdexcept>
#include <unistd.h>

namespace {

fs::path homePath() {
    const auto* pw = getpwuid(getuid());
    return pw && pw->pw_dir ? pw->pw_dir : "";
}

fs::path configPath() {
    return homePath() / ".config/bonsai/bonsai.conf";
}

fs::path sidebarWidthPath() {
    return homePath() / ".local/state/bonsai/sidebar_width";
}

// Create the config file with the default one if it doesn't exist
void ensureConfigFile(const fs::path& path) {
    if (fs::exists(path)) {
        return;
    }

    std::error_code ec;
    fs::create_directories(path.parent_path(), ec);

    std::ofstream out(path, std::ios::binary);
    out.write(reinterpret_cast<const char*>(bonsai_default), bonsai_default_len);
    out.close();

    if (!out) {
        throw std::runtime_error("Can't create " + path.string());
    }
}

static void trim(std::string& s) {
    size_t start = s.find_first_not_of(" \t");
    if (start == std::string::npos) { s.clear(); return; }
    size_t end = s.find_last_not_of(" \t");
    s = s.substr(start, end - start + 1);
}

static std::string unquote(const std::string& value) {
    if (value.size() < 2) return value;
    return value.substr(1, value.size() - 2);
}

static std::array<int, 3> parseColor(const std::string& value) {
    std::stringstream ss(value);
    std::array<int, 3> color{};
    char c;
    ss >> c >> color[0] >> c >> color[1] >> c >> color[2];
    return color;
}

/* Declarative field table
- Source for every "simple" config field (as in anything that is one key = one value)
- Previously this lived as separate hand-written lists that had to be kept in sync by hand.
  CHART_COLORS is the one field that can't fit in this table, since parsing it consumes multiple lines from the stream;
  It's still handled as a special case in parseConfigFile().
*/
static int parseValue(int*, const std::string& v) {
    return std::stoi(v);
}

static double parseValue(double*, const std::string& v) {
    return std::stod(v);
}

static bool parseValue(bool*, const std::string& v) {
    // The value can be followed by a comment
    return v.substr(0, v.find_first_of(" \t#")) == "true";
}

static std::string parseValue(std::string*, const std::string& v) {
    return unquote(v);
}

static std::array<int, 3> parseValue(std::array<int, 3>*, const std::string& v) {
    return parseColor(v);
}

using Setter = std::function<void(Config&, const std::string&)>;

struct FieldSpec {
    const char* key;
    Setter setter;
};

/* Builds a Setter for `member` with zero repetition of its type.
- T is deduced from the member pointer.
- parseValue() is picked by overload resolution on that same T.
*/
template <typename T> static Setter makeSetter(T Config::* member) {
    return [member](Config& c, const std::string& v) {
        c.*member = parseValue(static_cast<T*>(nullptr), v);
    };
}

static const std::vector<FieldSpec>& fieldTable() {
    static const std::vector<FieldSpec> table = {
        {"SIDEBAR_WIDTH",                       makeSetter(&Config::SIDEBAR_WIDTH)},
        {"SIDEBAR_SELECTED_FOLDER_ICON",        makeSetter(&Config::SIDEBAR_SELECTED_FOLDER_ICON)},
        {"SIDEBAR_SELECTED_FILE_ICON",          makeSetter(&Config::SIDEBAR_SELECTED_FILE_ICON)},
        {"SIDEBAR_FOLDER_ICON",                 makeSetter(&Config::SIDEBAR_FOLDER_ICON)},
        {"SIDEBAR_FILE_ICON",                   makeSetter(&Config::SIDEBAR_FILE_ICON)},
        {"SIDEBAR_BACK_ICON",                   makeSetter(&Config::SIDEBAR_BACK_ICON)},
        {"SIDEBAR_SELECTED_SYMLINK_ICON",       makeSetter(&Config::SIDEBAR_SELECTED_SYMLINK_ICON)},
        {"SIDEBAR_SYMLINK_ICON",                makeSetter(&Config::SIDEBAR_SYMLINK_ICON)},
        {"SIDEBAR_GROWTH_COLOR",                makeSetter(&Config::SIDEBAR_GROWTH_COLOR)},
        {"SIDEBAR_SHRINK_COLOR",                makeSetter(&Config::SIDEBAR_SHRINK_COLOR)},
        {"CHART_MAX_SIZE_THRESHOLD_PERCENTAGE", makeSetter(&Config::CHART_MAX_SIZE_THRESHOLD_PERCENTAGE)},
        {"CHART_MAX_GENERATIONS",               makeSetter(&Config::CHART_MAX_GENERATIONS)},
        {"CHART_MIN_SLICES",                    makeSetter(&Config::CHART_MIN_SLICES)},
        {"CHART_DIM_FACTOR",                    makeSetter(&Config::CHART_DIM_FACTOR)},
        {"ENABLE_FOLDER_SIZE_PERCENTAGES",      makeSetter(&Config::ENABLE_FOLDER_SIZE_PERCENTAGES)},
        {"UPDATE_SIZES_ON_CLOSE",               makeSetter(&Config::UPDATE_SIZES_ON_CLOSE)},
        {"SCANNER_THREADS",                     makeSetter(&Config::SCANNER_THREADS)},
    };
    return table;
}

static const FieldSpec* findField(const std::string& key) {
    for (const auto& field : fieldTable()) {
        if (key == field.key) return &field;
    }
    return nullptr;
}

static std::vector<std::array<int, 3>> parseColorList(const std::string& firstLineValue, std::ifstream& in) {
    std::string block;

    if (firstLineValue.find('[') != std::string::npos) {
        block += firstLineValue.substr(firstLineValue.find('[') + 1);
        std::string line;

        while (std::getline(in, line)) {
            if (line.find(']') != std::string::npos) {
                block += line.substr(0, line.find(']'));
                break;
            }
            block += line;
        }
    }

    std::vector<std::array<int, 3>> colors;
    std::stringstream ss(block);
    std::string tuple;

    while (std::getline(ss, tuple, '}')) {
        size_t start = tuple.find('{');
        if (start == std::string::npos) continue;

        colors.push_back(parseColor(tuple.substr(start)));
    }

    return colors;
}

/* Reads a config file and populates a Config object:
- Ignores empty lines and comments (#)
- Splits lines by '=' into key/value
- Trims leading/trailing spaces and tabs
- Converts values to int, double, or string as appropriate
- Special handling for CHART_COLORS array block
*/
static std::optional<Config> parseConfigFile(const std::string& config_path) {
    std::ifstream in(config_path);
    if (!in.is_open()) return std::nullopt;

    Config cfg;
    std::string line;

    while (std::getline(in, line)) {
        if (line.empty() || line[0] == '#')
            continue;

        size_t eq = line.find('=');
        if (eq == std::string::npos)
            continue;

        std::string key = line.substr(0, eq);
        std::string value = line.substr(eq + 1);

        trim(key);
        trim(value);

        try {
            if (key == "CHART_COLORS") {
                // Multi-line array block; doesn't fit the single-value
                // field table, so it's parsed separately.
                cfg.CHART_COLORS = parseColorList(value, in);
            } else if (const FieldSpec* field = findField(key)) {
                field->setter(cfg, value);
            }
            // Unknown keys are silently ignored, same as before.
        } catch (...) {
            return std::nullopt;
        }
    }

    return cfg;
}

}

const Config& Config::get() {
    static const Config instance = load();
    return instance;
}

Config Config::load() {
    const fs::path path = configPath();
    ensureConfigFile(path);

    Config config = parse(path);
    config.loadSidebarWidth();
    return config;
}

Config Config::parse(const fs::path& path) {
    auto config = parseConfigFile(path.string());
    if (!config) {
        throw std::runtime_error("Invalid config file: " + path.string());
    }

    return *config;
}

void Config::loadSidebarWidth() {
    configured_sidebar_width = SIDEBAR_WIDTH;

    std::ifstream in(sidebarWidthPath());
    int configured, saved;
    if (in >> configured >> saved && configured == configured_sidebar_width) {
        SIDEBAR_WIDTH = saved;
    }
}

bool Config::saveSidebarWidth() const {
    const fs::path path = sidebarWidthPath();

    std::error_code ec;
    fs::create_directories(path.parent_path(), ec);

    std::ofstream out(path, std::ios::trunc);
    out << configured_sidebar_width << ' ' << SIDEBAR_WIDTH << '\n';
    return out.good();
}

ftxui::Color Config::growthColor() {
    const auto& config = Config::get();
    return ftxui::Color::RGB(
        config.SIDEBAR_GROWTH_COLOR[0],
        config.SIDEBAR_GROWTH_COLOR[1],
        config.SIDEBAR_GROWTH_COLOR[2]
    );
}

ftxui::Color Config::shrinkColor() {
    const auto& config = Config::get();
    return ftxui::Color::RGB(
        config.SIDEBAR_SHRINK_COLOR[0],
        config.SIDEBAR_SHRINK_COLOR[1],
        config.SIDEBAR_SHRINK_COLOR[2]
    );
}
