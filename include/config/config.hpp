/* CONFIG
Explanation:
- This class handles loading Bonsai's configuration from ~/.config/bonsai/bonsai.conf
- It provides default values if the file doesn't exist
- Configuration values include sidebar icons, chart parameters, colors, and UI sizing
- Singleton pattern ensures only one Config object exists at runtime
- The parser reads key=value lines, trims whitespace, and converts to the appropriate type
- Complex values (like CHART_COLORS) are parsed from array blocks in the config
- All file I/O, directory creation, and parsing errors are safely handled
*/

#pragma once

#include <ftxui/screen/color.hpp>

#include <array>
#include <filesystem>
#include <string>
#include <vector>

namespace fs = std::filesystem;

class Config {
public:
    std::vector<std::array<int, 3>> CHART_COLORS;

    std::string SIDEBAR_SELECTED_FOLDER_ICON;
    std::string SIDEBAR_SELECTED_FILE_ICON;
    std::string SIDEBAR_FOLDER_ICON;
    std::string SIDEBAR_FILE_ICON;
    std::string SIDEBAR_BACK_ICON;

    std::string SIDEBAR_SELECTED_SYMLINK_ICON = "";
    std::string SIDEBAR_SYMLINK_ICON = "";

    std::array<int, 3> SIDEBAR_GROWTH_COLOR = {255, 175, 95};
    std::array<int, 3> SIDEBAR_SHRINK_COLOR = {95, 125, 255};

    int CHART_MAX_GENERATIONS = 4;
    int CHART_MIN_SLICES = 10;
    int SIDEBAR_WIDTH = 40;
    int SCANNER_THREADS = 0;

    double SIDEBAR_GROWTH_THRESHOLD_PERCENTAGE = 0.2;
    double CHART_MAX_SIZE_THRESHOLD_PERCENTAGE = 2;
    double CHART_DIM_FACTOR = 0.15;

    bool ENABLE_FOLDER_SIZE_PERCENTAGES = true;
    bool UPDATE_SIZES_ON_CLOSE = true;

    // Loaded once at first access, throws if the config file is invalid
    static const Config& get();

    /* Save the width of the sidebar:
    - It has its own file, so that the config file of the user is never modified
    - The width set in the config is saved with it: if the user changes it, it's used again instead of the saved one
    */
    bool saveSidebarWidth() const;

    static ftxui::Color growthColor();
    static ftxui::Color shrinkColor();

private:
    int configured_sidebar_width = SIDEBAR_WIDTH;

    // Use the last width of the sidebar, unless the one in the config was changed since then
    void loadSidebarWidth();

    static Config load();
    static Config parse(const fs::path& path);
};
