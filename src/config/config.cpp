#include "../../include/config/config.hpp"
#include "../../include/config/legacy.hpp"
#include "../../include/config/editor.hpp"

#include <gen/defaults.hpp>
#include <toml++/toml.hpp>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <fstream>
#include <functional>
#include <list>
#include <mutex>
#include <optional>
#include <pwd.h>
#include <sstream>
#include <stdexcept>
#include <unistd.h>

namespace {

std::atomic<const Config*> current{nullptr};

fs::path homePath() {
    const auto* pw = getpwuid(getuid());
    return pw && pw->pw_dir ? pw->pw_dir : "";
}

std::string_view defaultConfig() {
    return {reinterpret_cast<const char*>(bonsai_default), bonsai_default_len};
}

void writeConfigFile(const fs::path& path, std::string_view config) {
    std::error_code ec;
    fs::create_directories(path.parent_path(), ec);

    std::ofstream out(path, std::ios::binary);
    out << config;
    out.close();

    if (!out) {
        // Never leave half of a config
        fs::remove(path, ec);
        throw std::runtime_error("Can't create " + path.string());
    }
}

/* Read a value of the config file:
- One overload per type of setting
- They return what was expected if the value doesn't have the right type, nullptr if everything went well
*/
const char* read(const toml::node& node, int& out) {
    const auto value = node.is_integer() ? node.value<int>() : std::nullopt;
    if (!value) return "an integer";

    out = *value;
    return nullptr;
}

const char* read(const toml::node& node, double& out) {
    const auto value = node.is_number() ? node.value<double>() : std::nullopt;
    if (!value) return "a number";

    out = *value;
    return nullptr;
}

const char* read(const toml::node& node, bool& out) {
    const auto value = node.value_exact<bool>();
    if (!value) return "true or false";

    out = *value;
    return nullptr;
}

const char* read(const toml::node& node, std::string& out) {
    const auto value = node.value_exact<std::string>();
    if (!value) return "a string";

    out = *value;
    return nullptr;
}

const char* read(const toml::node& node, std::array<int, 3>& out) {
    constexpr const char* expected = "a color: [R, G, B], from 0 to 255";

    const toml::array* values = node.as_array();
    if (!values || values->size() != out.size()) return expected;

    for (size_t i = 0; i < out.size(); i++) {
        if (read((*values)[i], out[i]) || out[i] < 0 || out[i] > 255) return expected;
    }

    return nullptr;
}

const char* read(const toml::node& node, std::vector<std::array<int, 3>>& out) {
    constexpr const char* expected = "a list of at least one color: [[R, G, B], ...], from 0 to 255";

    const toml::array* values = node.as_array();
    if (!values || values->empty()) return expected;

    std::vector<std::array<int, 3>> colors(values->size());
    for (size_t i = 0; i < colors.size(); i++) {
        if (read((*values)[i], colors[i])) return expected;
    }

    out = std::move(colors);
    return nullptr;
}

const char* read(const toml::node& node, std::vector<Config::ColorStop>& out) {
    constexpr const char* expected = "a list of at least one { percentage = 0, color = [R, G, B] }";

    const toml::array* values = node.as_array();
    if (!values || values->empty()) return expected;

    std::vector<Config::ColorStop> stops(values->size());
    for (size_t i = 0; i < stops.size(); i++) {
        const toml::table* stop = (*values)[i].as_table();
        const toml::node* percentage = stop ? stop->get("percentage") : nullptr;
        const toml::node* color = stop ? stop->get("color") : nullptr;

        if (!percentage || read(*percentage, stops[i].percentage) || !std::isfinite(stops[i].percentage)) return expected;
        if (!color || read(*color, stops[i].color)) return expected;
    }

    std::stable_sort(stops.begin(), stops.end(), [](const Config::ColorStop& a, const Config::ColorStop& b) {
        return a.percentage < b.percentage;
    });

    out = std::move(stops);
    return nullptr;
}

const char* read(const toml::node& node, fs::path& out) {
    const char* const expected = "the path of a file, that starts with / or ~/";

    std::string value;
    if (read(node, value)) return expected;

    fs::path path = value;
    if (value.rfind("~/", 0) == 0) path = homePath() / value.substr(2);
    if (!path.is_absolute() || !path.has_filename()) return expected;

    out = std::move(path);
    return nullptr;
}

// Names of the explorer orders, in the order of AppData::BonsaiMenuSort
const std::array<std::string, AppData::SORT_COUNT> SORT_NAMES = {"default", "name", "change", "size", "items", "modified"};

const char* read(const toml::node& node, AppData::BonsaiMenuSort& out) {
    const auto name = std::find(SORT_NAMES.begin(), SORT_NAMES.end(), node.value_or(std::string()));
    if (name == SORT_NAMES.end()) return "one of \"default\", \"name\", \"change\", \"size\", \"items\" or \"modified\"";

    out = static_cast<AppData::BonsaiMenuSort>(name - SORT_NAMES.begin());
    return nullptr;
}

struct Field {
    const char* path;
    std::function<const char*(const toml::node&, Config&)> read;
};

// The type of the setting is the one of the `member` it's read into
template <typename T> Field field(const char* path, T Config::* member) {
    return {path, [member](const toml::node& node, Config& config) {
        return read(node, config.*member);
    }};
}

// Every setting, to add a new one: add it here, in the Config class and in the default config
const std::vector<Field>& fields() {
    static const std::vector<Field> fields = {
        field("app.enable_folder_size_percentages",  &Config::ENABLE_FOLDER_SIZE_PERCENTAGES),
        field("app.update_sizes_on_close",           &Config::UPDATE_SIZES_ON_CLOSE),
        field("app.sizes_path",                      &Config::SIZES_PATH),
        field("app.scanner_threads",                 &Config::SCANNER_THREADS),

        field("sidebar.growth_threshold_percentage", &Config::SIDEBAR_GROWTH_THRESHOLD_PERCENTAGE),
        field("sidebar.width",                       &Config::SIDEBAR_WIDTH),
        field("sidebar.sort",                        &Config::SIDEBAR_SORT),
        field("sidebar.columns.usage",               &Config::SIDEBAR_SHOW_USAGE),
        field("sidebar.columns.name",                &Config::SIDEBAR_SHOW_NAME),
        field("sidebar.columns.change",              &Config::SIDEBAR_SHOW_CHANGE),
        field("sidebar.columns.size",                &Config::SIDEBAR_SHOW_SIZE),
        field("sidebar.columns.items",               &Config::SIDEBAR_SHOW_ITEMS),
        field("sidebar.columns.modified",            &Config::SIDEBAR_SHOW_MODIFIED),
        field("sidebar.icons.selected_folder",       &Config::SIDEBAR_SELECTED_FOLDER_ICON),
        field("sidebar.icons.selected_file",         &Config::SIDEBAR_SELECTED_FILE_ICON),
        field("sidebar.icons.folder",                &Config::SIDEBAR_FOLDER_ICON),
        field("sidebar.icons.file",                  &Config::SIDEBAR_FILE_ICON),
        field("sidebar.icons.back",                  &Config::SIDEBAR_BACK_ICON),
        field("sidebar.icons.selected_symlink",      &Config::SIDEBAR_SELECTED_SYMLINK_ICON),
        field("sidebar.icons.symlink",               &Config::SIDEBAR_SYMLINK_ICON),
        field("sidebar.icons.growth",                &Config::SIDEBAR_GROWTH_ICON),
        field("sidebar.icons.shrink",                &Config::SIDEBAR_SHRINK_ICON),
        field("sidebar.icons.search",                &Config::SIDEBAR_SEARCH_ICON),
        field("sidebar.colors.growth",               &Config::SIDEBAR_GROWTH_COLOR),
        field("sidebar.colors.shrink",               &Config::SIDEBAR_SHRINK_COLOR),
        field("sidebar.colors.column_key",           &Config::SIDEBAR_COLUMN_KEY_COLOR),
        field("sidebar.colors.highlight",            &Config::SIDEBAR_HIGHLIGHT_COLOR),
        field("sidebar.colors.usage",                &Config::SIDEBAR_USAGE_COLORS),
        field("sidebar.colors.usage_gradient",       &Config::SIDEBAR_USAGE_GRADIENT),

        field("search.fullscreen",                   &Config::SEARCH_FULLSCREEN),

        field("chart.max_size_threshold_percentage", &Config::CHART_MAX_SIZE_THRESHOLD_PERCENTAGE),
        {"chart.max_generations", [](const toml::node& node, Config& config) {
            const char* error = read(node, config.CHART_MAX_GENERATIONS);
            return error || config.CHART_MAX_GENERATIONS < 1 ? "an integer above 0" : nullptr;
        }},
        field("chart.min_slices",                    &Config::CHART_MIN_SLICES),
        field("chart.dim_factor",                    &Config::CHART_DIM_FACTOR),
        field("chart.colors",                        &Config::CHART_COLORS),
    };
    return fields;
}

// Replace the settings of `config` with the ones that are in the file, the other ones are left as is
void apply(const toml::table& file, const std::string& name, Config& config) {
    for (const auto& field : fields()) {
        const auto node = file.at_path(field.path);
        if (!node) {
            continue;
        }

        if (const char* expected = field.read(*node.node(), config)) {
            throw std::runtime_error(name + ":" + std::to_string(node.node()->source().begin.line)
                                     + ": " + field.path + " must be " + expected);
        }
    }
}

}

const Config& Config::get() {
    [[maybe_unused]] static const bool loaded = (set(load()), true);
    return *current.load();
}

fs::path Config::path() {
    return homePath() / ".config/bonsai/bonsai.toml";
}

fs::path Config::defaultSizesPath() {
    return homePath() / ".cache/bonsai/db.txt";
}

fs::path Config::oldPath() {
    return path().replace_extension(".conf");
}

bool Config::needsConversion() {
    std::error_code ec;
    return !fs::exists(path(), ec) && fs::exists(oldPath(), ec);
}

void Config::convertOld() {
    if (!std::ifstream(oldPath())) {
        throw std::runtime_error("Can't read " + oldPath().string());
    }

    const std::string converted = LegacyConfig::toToml(oldPath(), std::string(defaultConfig()));

    // Check it before writing it: bonsai doesn't start with an invalid config
    try {
        Config config;
        apply(toml::parse(converted), "converted config", config);
    } catch (const toml::parse_error& error) {
        throw std::runtime_error("Can't convert " + oldPath().string() + ": " + std::string(error.description()));
    }

    writeConfigFile(path(), converted);
}

void Config::createDefault() {
    writeConfigFile(path(), defaultConfig());
}

void Config::archiveOld() {
    const fs::path archive = oldPath().string() + ".old";
    if (fs::exists(fs::symlink_status(archive))) {
        throw std::runtime_error("Can't rename bonsai.conf: bonsai.conf.old already exists");
    }

    fs::rename(oldPath(), archive);
}

Config Config::read() {
    const fs::path path = Config::path();
    return parse(path, path.filename().string());
}

void Config::replace(Config next) {
    next.configured_sidebar_width = next.SIDEBAR_WIDTH;
    if (next.configured_sidebar_width == configured_sidebar_width) {
        next.SIDEBAR_WIDTH = SIDEBAR_WIDTH;
    }

    *this = std::move(next);
    set(*this);
}

void Config::publish() const {
    set(*this);
}

void Config::saveColumn(bool Config::* column) const {
    static const std::vector<std::pair<bool Config::*, std::string>> keys = {
        {&Config::SIDEBAR_SHOW_USAGE,    "usage"},
        {&Config::SIDEBAR_SHOW_NAME,     "name"},
        {&Config::SIDEBAR_SHOW_CHANGE,   "change"},
        {&Config::SIDEBAR_SHOW_SIZE,     "size"},
        {&Config::SIDEBAR_SHOW_ITEMS,    "items"},
        {&Config::SIDEBAR_SHOW_MODIFIED, "modified"},
    };

    for (const auto& [setting, key] : keys) {
        if (setting == column) save("sidebar.columns", key, this->*column ? "true" : "false");
    }
}

void Config::saveSort() const {
    save("sidebar", "sort", '"' + SORT_NAMES[SIDEBAR_SORT] + '"');
}

void Config::saveSidebarWidth() const {
    if (SIDEBAR_WIDTH != configured_sidebar_width) {
        save("sidebar", "width", std::to_string(SIDEBAR_WIDTH));
    }
}

void Config::save(const std::string& section, const std::string& key, const std::string& value) {
    // Creating the file would skip the conversion of the old one
    if (needsConversion()) return;
    if (!fs::exists(path())) createDefault();

    // The file can be a symlink (dotfiles): it's replaced where it really is
    const fs::path file = fs::canonical(path());

    std::ifstream in(file, std::ios::binary);
    std::ostringstream content;
    content << in.rdbuf();
    if (!in) throw std::runtime_error("Can't read " + file.string());

    std::string edited;
    try {
        edited = ConfigEditor::set(content.str(), section, key, value);
    } catch (const toml::parse_error& error) {
        throw std::runtime_error("Can't save " + section + "." + key + ", " + file.filename().string() + ":"
                                 + std::to_string(error.source().begin.line) + " is invalid: " + std::string(error.description()));
    }

    if (edited == content.str()) return;

    // A read-only file stays as it is, even if its folder can be written to
    if (access(file.c_str(), W_OK) != 0) throw std::runtime_error("Can't write to " + file.string());

    // Written next to it then renamed, so there is never half of a config
    const fs::path next = file.string() + ".new";
    writeConfigFile(next, edited);

    std::error_code ec;
    fs::permissions(next, fs::status(file).permissions(), ec);
    fs::rename(next, file, ec);
    if (ec) {
        fs::remove(next, ec);
        throw std::runtime_error("Can't write to " + file.string());
    }
}

void Config::set(Config config) {
    // Previous configs are never freed: other threads could still be reading them, and they are tiny
    static std::mutex mutex;
    static std::list<Config> configs;

    std::lock_guard<std::mutex> lock(mutex);
    configs.push_back(std::move(config));
    current.store(&configs.back());
}

Config Config::load() {
    const fs::path path = Config::path();

    Config config;
    if (needsConversion()) {
        apply(toml::parse(defaultConfig()), "default config", config);
    } else {
        if (!fs::exists(path)) createDefault();
        config = parse(path, path.string());
    }

    config.configured_sidebar_width = config.SIDEBAR_WIDTH;
    return config;
}

Config Config::parse(const fs::path& path, const std::string& name) {
    Config config;

    // Settings missing from the file of the user keep their default value
    apply(toml::parse(defaultConfig()), "default config", config);

    try {
        apply(toml::parse_file(path.string()), name, config);
    } catch (const toml::parse_error& error) {
        throw std::runtime_error(name + ":" + std::to_string(error.source().begin.line)
                                 + ": " + std::string(error.description()));
    }

    return config;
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

ftxui::Color Config::columnKeyColor() {
    const auto& config = Config::get();
    return ftxui::Color::RGB(
        config.SIDEBAR_COLUMN_KEY_COLOR[0],
        config.SIDEBAR_COLUMN_KEY_COLOR[1],
        config.SIDEBAR_COLUMN_KEY_COLOR[2]
    );
}

ftxui::Color Config::highlightColor() {
    const auto& config = Config::get();
    return ftxui::Color::RGB(
        config.SIDEBAR_HIGHLIGHT_COLOR[0],
        config.SIDEBAR_HIGHLIGHT_COLOR[1],
        config.SIDEBAR_HIGHLIGHT_COLOR[2]
    );
}
