/* MENU COLUMNS
- What the columns of the explorer display: their text, color, labels and width
- The menu itself is in menu.cpp
*/

#pragma once

#include "../../include/config/config.hpp"
#include "../../include/core/app_data.hpp"

#include <ftxui/dom/elements.hpp>

#include <array>
#include <cstdint>
#include <filesystem>
#include <string>

namespace fs = std::filesystem;

namespace BonsaiMenuColumns {
    // They start with the key that shows or hides the column
    extern const std::array<std::string, AppData::COLUMN_COUNT> COLUMN_LABELS;

    std::string iconText(const AppData::BonsaiMenuEntry& item, bool is_selected);

    // Icon and name, empty for the back entry as it's displayed in the first column
    std::string nameText(const AppData::BonsaiMenuEntry& item, bool is_selected);

    // Share of the current directory's size taken by an entry
    std::string usageText(double usage);

    // Color set by the user for a percentage, blended with the next one if the gradient is enabled
    Color usageColor(double usage);

    // Number of items directly inside a directory, -1 if it can't be read
    std::int64_t countItems(const fs::path& path);

    // Last modification in nanoseconds, INT64_MIN if it can't be read
    std::int64_t modifiedTime(const std::string& path);

    // Day of the last modification, empty if it's unknown
    std::string modifiedText(std::int64_t modified);

    // Cut a text to a width in terminal cells, never in the middle of a character
    std::string truncate(const std::string& str, int width);

    // Setting that shows or hides a column, nullptr if there is no such column
    bool Config::* columnSetting(int column);

    // Whether the user wants to see a column
    bool isColumnEnabled(int column);

    // First column with a width, COLUMN_COUNT if there is none
    int firstColumn(const std::array<int, AppData::COLUMN_COUNT>& widths);

    // Empty cells before a column, there are less of them before the first one
    int columnSpacing(const std::array<int, AppData::COLUMN_COUNT>& widths, int column);

    /* Share the width of the explorer between the columns:
    - From left to right, each column takes the width it needs, plus the spacing before it
    - So when there isn't enough room, the rightmost column shrinks until it's gone, then the one before it, etc.
    - When there is too much room, the name takes the rest (or the first column if there is no name to display)
    */
    std::array<int, AppData::COLUMN_COUNT> columnWidths(const std::array<int, AppData::COLUMN_COUNT>& needed, int available);

    // Row of labels displayed above the menus, aligned like the columns. The one of `sorted_column` and the keys of the other ones have their own color
    Element columnLabels(const std::array<int, AppData::COLUMN_COUNT>& widths, int sorted_column);

    // How much a directory grew or shrank since the last saved sizes, in percent
    double growthPercentage(const AppData::BonsaiMenuEntry& item);

    // Text of a size change, empty if it's below the threshold
    std::string growthText(double growth);
}
