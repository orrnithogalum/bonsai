#include "../../include/ui/menu_columns.hpp"

#include "../../include/config/config.hpp"
#include "../../include/utils/format.hpp"

#include <ftxui/screen/color.hpp>
#include <ftxui/screen/string.hpp>

#include <algorithm>
#include <cmath>
#include <ctime>
#include <iomanip>
#include <sstream>
#include <sys/stat.h>
#include <vector>

namespace BonsaiMenuColumns {

std::string iconText(const AppData::BonsaiMenuEntry& item, bool is_selected) {
    const Config& config = Config::get();

    if (item.label == "..") {
        return config.SIDEBAR_BACK_ICON;
    } else if (item.is_symlink) {
        return is_selected ? config.SIDEBAR_SELECTED_SYMLINK_ICON : config.SIDEBAR_SYMLINK_ICON;
    } else {
        return is_selected ? (item.is_dir ? config.SIDEBAR_SELECTED_FOLDER_ICON : config.SIDEBAR_SELECTED_FILE_ICON)
                           : (item.is_dir ? config.SIDEBAR_FOLDER_ICON          : config.SIDEBAR_FILE_ICON);
    }
}

std::string nameText(const AppData::BonsaiMenuEntry& item, bool is_selected) {
    if (item.label == "..") {
        return "";
    }

    return iconText(item, is_selected) + " " + item.cells[AppData::COLUMN_NAME];
}

std::string usageText(double usage) {
    std::ostringstream ss;
    ss << std::fixed << std::setprecision(1) << usage * 100.0 << '%';

    return ss.str();
}

Color usageColor(double usage) {
    const Config& config = Config::get();
    const auto& stops = config.SIDEBAR_USAGE_COLORS;
    if (stops.empty()) {
        return Color::GrayDark;
    }

    const auto rgb = [](const Config::ColorStop& stop) {
        return Color::RGB(stop.color[0], stop.color[1], stop.color[2]);
    };

    const double percentage = usage * 100.0;
    const auto next = std::find_if(stops.begin(), stops.end(), [percentage](const Config::ColorStop& stop) {
        return stop.percentage > percentage;
    });

    // Before the first color or after the last one
    if (next == stops.begin()) {
        return rgb(stops.front());
    }

    const auto current = std::prev(next);
    if (next == stops.end() || !config.SIDEBAR_USAGE_GRADIENT) {
        return rgb(*current);
    }

    return Color::Interpolate((percentage - current->percentage) / (next->percentage - current->percentage), rgb(*current), rgb(*next));
}

std::int64_t countItems(const fs::path& path) {
    std::error_code ec;
    std::int64_t count = 0;

    for (fs::directory_iterator it(path, ec), end; !ec && it != end; it.increment(ec)) {
        count++;
    }

    return ec ? -1 : count;
}

std::int64_t modifiedTime(const std::string& path) {
    struct stat st;
    if (stat(path.c_str(), &st) != 0) {
        return INT64_MIN;
    }

    return static_cast<std::int64_t>(st.st_mtim.tv_sec) * 1'000'000'000 + st.st_mtim.tv_nsec;
}

std::string modifiedText(std::int64_t modified) {
    // Rounded down, also before 1970
    const std::time_t seconds = modified / 1'000'000'000 - (modified % 1'000'000'000 < 0);
    struct tm time;
    if (modified == INT64_MIN || localtime_r(&seconds, &time) == nullptr) {
        return "";
    }

    std::ostringstream ss;
    ss << std::put_time(&time, "%Y-%m-%d");
    return ss.str();
}

std::string truncate(const std::string& str, int width) {
    const std::vector<std::string> glyphs = Utf8ToGlyphs(str);
    if (static_cast<int>(glyphs.size()) <= width) {
        return str;
    }

    const std::string suffix = FormatUtils::trimSuffix("...", width, "");
    int end = width - static_cast<int>(suffix.size());

    // A wide character is followed by an empty glyph, don't keep only half of it
    if (end > 0 && glyphs[end].empty()) {
        end--;
    }

    std::string result;
    for (int i = 0; i < end; i++) {
        result += glyphs[i];
    }

    return result + suffix;
}

const std::array<std::string, AppData::COLUMN_COUNT> COLUMN_LABELS = {
    "¹Usage", "²Name", "³Change", "⁴Size", "⁵Items", "⁶Modified"
};

bool Config::* columnSetting(int column) {
    switch (column) {
        case AppData::COLUMN_USAGE:    return &Config::SIDEBAR_SHOW_USAGE;
        case AppData::COLUMN_NAME:     return &Config::SIDEBAR_SHOW_NAME;
        case AppData::COLUMN_GROWTH:   return &Config::SIDEBAR_SHOW_CHANGE;
        case AppData::COLUMN_SIZE:     return &Config::SIDEBAR_SHOW_SIZE;
        case AppData::COLUMN_CONTENTS: return &Config::SIDEBAR_SHOW_ITEMS;
        case AppData::COLUMN_MODIFIED: return &Config::SIDEBAR_SHOW_MODIFIED;
        default:                       return nullptr;
    }
}

bool isColumnEnabled(int column) {
    const auto setting = columnSetting(column);
    return setting && Config::get().*setting;
}

int firstColumn(const std::array<int, AppData::COLUMN_COUNT>& widths) {
    int column = 0;
    while (column < AppData::COLUMN_COUNT && widths[column] == 0) {
        column++;
    }

    return column;
}

int columnSpacing(const std::array<int, AppData::COLUMN_COUNT>& widths, int column) {
    return firstColumn(widths) >= column ? 1 : 2;
}

std::array<int, AppData::COLUMN_COUNT> columnWidths(const std::array<int, AppData::COLUMN_COUNT>& needed, int available) {
    std::array<int, AppData::COLUMN_COUNT> widths{};

    for (int i = 0; i < AppData::COLUMN_COUNT; i++) {
        if (needed[i] == 0) {
            continue;
        }

        // Not even one cell left after the spacing
        const int spacing = columnSpacing(widths, i);
        if (available <= spacing) {
            break;
        }

        widths[i] = std::min(available - spacing, needed[i]);
        available -= widths[i] + spacing;
    }

    const int widest = widths[AppData::COLUMN_NAME] > 0 ? static_cast<int>(AppData::COLUMN_NAME) : firstColumn(widths);
    if (widest < AppData::COLUMN_COUNT) {
        widths[widest] += std::max(0, available);
    }

    return widths;
}

Element columnLabels(const std::array<int, AppData::COLUMN_COUNT>& widths, int sorted_column) {
    Elements labels;

    for (int i = 0; i < AppData::COLUMN_COUNT; i++) {
        if (widths[i] == 0) {
            continue;
        }

        const bool align_left = i == AppData::COLUMN_USAGE || i == AppData::COLUMN_NAME;
        // A disabled column can still have a width, when only the back entry is displayed
        const std::string label_text = isColumnEnabled(i) ? truncate(COLUMN_LABELS[i], widths[i]) : "";

        Element label;
        if (i == sorted_column || label_text.empty()) {
            label = text(label_text) | color(Config::sortedColumnColor());
        } else {
            // The key is the first character
            const size_t key_size = Utf8ToGlyphs(label_text).front().size();
            label = hbox({text(label_text.substr(0, key_size)) | color(Config::columnKeyColor()), text(label_text.substr(key_size))});
        }

        labels.push_back(text(std::string(columnSpacing(widths, i), ' ')));
        labels.push_back((align_left ? label : hbox({filler(), label})) | size(WIDTH, EQUAL, widths[i]));
    }

    return hbox(std::move(labels)) | bold;
}

double growthPercentage(const AppData::BonsaiMenuEntry& item) {
    if (!item.is_dir || item.snapped_size == 0) {
        return 0.0;
    }

    return (static_cast<double>(item.size) - static_cast<double>(item.snapped_size))
        / static_cast<double>(item.snapped_size)
        * 100.0;
}

std::string growthText(double growth) {
    const Config& config = Config::get();
    if (growth == 0.0 || std::abs(growth) <= config.SIDEBAR_GROWTH_THRESHOLD_PERCENTAGE) {
        return "";
    }

    std::ostringstream ss;

    const double abs_growth = std::abs(growth);

    const std::string& icon = growth > 0 ? config.SIDEBAR_GROWTH_ICON : config.SIDEBAR_SHRINK_ICON;
    if (!icon.empty()) {
        ss << icon << ' ';
    }

    if (abs_growth >= 1'000'000'000'000.0) {
        ss << std::fixed << std::setprecision(1)
           << abs_growth / 1'000'000'000'000.0 << 'T';
    } else if (abs_growth >= 1'000'000'000.0) {
        ss << std::fixed << std::setprecision(1)
           << abs_growth / 1'000'000'000.0 << 'B';
    } else if (abs_growth >= 1'000'000.0) {
        ss << std::fixed << std::setprecision(1)
           << abs_growth / 1'000'000.0 << 'M';
    } else if (abs_growth >= 1'000.0) {
        ss << std::fixed << std::setprecision(1)
           << abs_growth / 1'000.0 << 'k';
    } else {
        ss << std::fixed << std::setprecision(1)
           << abs_growth;
    }

    ss << '%';

    return ss.str();
}

}
