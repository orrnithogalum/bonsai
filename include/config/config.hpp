/* CONFIG
Explanation:
- This class handles loading Bonsai's configuration from ~/.config/bonsai/bonsai.toml
- It provides default values if the file doesn't exist
- Configuration values include sidebar icons, chart parameters, colors, and UI sizing
- Singleton pattern ensures only one Config object exists at runtime
- The file is in TOML and parsed with toml++, only included in config.cpp as it's slow to compile
- Only the order, the columns and the width of the explorer are written to the file of the user, when they are changed in the app
*/

#pragma once

#include "../core/app_data.hpp"

#include <ftxui/screen/color.hpp>

#include <array>
#include <filesystem>
#include <string>
#include <vector>

namespace fs = std::filesystem;

class Config {
public:
    // Color used from a given percentage
    struct ColorStop {
        double percentage;
        std::array<int, 3> color;
    };

    std::vector<std::array<int, 3>> CHART_COLORS;

    // Icons have their own padding, nothing is added between them and the text
    std::string SIDEBAR_SELECTED_FOLDER_ICON;
    std::string SIDEBAR_SELECTED_FILE_ICON;
    std::string SIDEBAR_FOLDER_ICON;
    std::string SIDEBAR_FILE_ICON;
    std::string SIDEBAR_BACK_ICON;

    std::string SIDEBAR_SELECTED_SYMLINK_ICON;
    std::string SIDEBAR_SYMLINK_ICON;

    std::string SIDEBAR_GROWTH_ICON;
    std::string SIDEBAR_SHRINK_ICON;
    std::string SIDEBAR_SEARCH_ICON;

    std::array<int, 3> SIDEBAR_GROWTH_COLOR = {255, 175, 95};
    std::array<int, 3> SIDEBAR_SHRINK_COLOR = {95, 125, 255};
    std::array<int, 3> SIDEBAR_COLUMN_KEY_COLOR = {182, 187, 255};
    std::array<int, 3> SIDEBAR_HIGHLIGHT_COLOR = {177, 185, 249};

    // Always sorted by percentage
    std::vector<ColorStop> SIDEBAR_USAGE_COLORS;

    int CHART_MAX_GENERATIONS = 4;
    int CHART_MIN_SLICES = 10;
    int SIDEBAR_WIDTH = 40;
    int SCANNER_THREADS = 0;

    double SIDEBAR_GROWTH_THRESHOLD_PERCENTAGE = 0.2;
    double CHART_MAX_SIZE_THRESHOLD_PERCENTAGE = 2;
    double CHART_DIM_FACTOR = 0.15;

    fs::path SIZES_PATH; // Always absolute

    bool ENABLE_FOLDER_SIZE_PERCENTAGES = true;
    bool UPDATE_SIZES_ON_CLOSE = true;

    bool SEARCH_FULLSCREEN = true;

    bool SIDEBAR_USAGE_GRADIENT = true;
    bool SIDEBAR_SHOW_USAGE = true;
    bool SIDEBAR_SHOW_NAME = true;
    bool SIDEBAR_SHOW_CHANGE = true;
    bool SIDEBAR_SHOW_SIZE = true;
    bool SIDEBAR_SHOW_ITEMS = true;
    bool SIDEBAR_SHOW_MODIFIED = true;

    AppData::BonsaiMenuSort SIDEBAR_SORT = AppData::SORT_DEFAULT;

    /* Current config:
    - Loaded at first access, throws if the config file is invalid
    - Can be called from any thread, the reference stays valid even if the config is replaced
    */
    static const Config& get();

    static fs::path path();

    // File of the saved sizes, if it isn't changed in the config
    static fs::path defaultSizesPath();

    // Read the config file again, without replacing the current config. Throws if it's invalid
    static Config read();

    /* Old config:
    - Bonsai used to be configured with bonsai.conf, which can be converted to bonsai.toml
    - needsConversion() is true when only the old file exists. No file is created and the default config
      is used, until one of convertOld() or createDefault() is called
    - They all throw if a file can't be written or renamed
    */
    static fs::path oldPath();
    static bool needsConversion();

    static void convertOld();
    static void createDefault();

    // Rename bonsai.conf to bonsai.conf.old, without replacing an existing file
    static void archiveOld();

    // Become the `next` config and make it the current one. The sidebar isn't resized, unless its width was changed in the file
    void replace(Config next);

    // Make the settings changed in this config the current ones, the config file stays the same
    void publish() const;

    /* Save a setting of this config in the config file:
    - Nothing else changes in the file, see ConfigEditor
    - Throws if the file is invalid or can't be written
    */
    void saveColumn(bool Config::* column) const;
    void saveSort() const;

    // Same, but does nothing if the sidebar wasn't resized
    void saveSidebarWidth() const;

    static ftxui::Color growthColor();
    static ftxui::Color shrinkColor();
    static ftxui::Color columnKeyColor();
    static ftxui::Color highlightColor();

private:
    // Width in the config file, the current one is only saved when closing bonsai
    int configured_sidebar_width = SIDEBAR_WIDTH;

    static void save(const std::string& section, const std::string& key, const std::string& value);
    static Config load();
    static void set(Config config);

    // `name` is how the file is called in errors
    static Config parse(const fs::path& path, const std::string& name);
};
