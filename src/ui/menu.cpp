#include "../../include/ui/menu.hpp"

#include "../../include/config/config.hpp"
#include "../../include/utils/disk_usage.hpp"
#include "../../include/utils/format.hpp"

#include <ftxui/dom/elements.hpp>
#include <ftxui/screen/terminal.hpp>
#include <ftxui/screen/color.hpp>
#include <ftxui/screen/string.hpp>

#include <algorithm>
#include <ctime>
#include <iomanip>
#include <sstream>
#include <strings.h>
#include <sys/stat.h>
#include <thread>
#include <unordered_map>

namespace {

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

// Icon and name, empty for the back entry as it's displayed in the first column
std::string nameText(const AppData::BonsaiMenuEntry& item, bool is_selected) {
    if (item.label == "..") {
        return "";
    }

    return iconText(item, is_selected) + " " + item.cells[AppData::COLUMN_NAME];
}

// Share of the current directory's size taken by an entry
std::string usageText(double usage) {
    std::ostringstream ss;
    ss << std::fixed << std::setprecision(1) << usage * 100.0 << '%';

    return ss.str();
}

// Color set by the user for a percentage, blended with the next one if the gradient is enabled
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

// Number of items directly inside a directory, -1 if it can't be read
std::int64_t countItems(const fs::path& path) {
    std::error_code ec;
    std::int64_t count = 0;

    for (fs::directory_iterator it(path, ec), end; !ec && it != end; it.increment(ec)) {
        count++;
    }

    return ec ? -1 : count;
}

// Last modification in nanoseconds, INT64_MIN if it can't be read
std::int64_t modifiedTime(const std::string& path) {
    struct stat st;
    if (stat(path.c_str(), &st) != 0) {
        return INT64_MIN;
    }

    return static_cast<std::int64_t>(st.st_mtim.tv_sec) * 1'000'000'000 + st.st_mtim.tv_nsec;
}

// Day of the last modification, empty if it's unknown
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

// Cut a text to a width in terminal cells, never in the middle of a character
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
    "Usage", "Name", "Change", "Size", "Items", "Modified"
};

// Whether the user wants to see a column
bool isColumnEnabled(int column) {
    const Config& config = Config::get();

    switch (column) {
        case AppData::COLUMN_USAGE:    return config.SIDEBAR_SHOW_USAGE;
        case AppData::COLUMN_NAME:     return config.SIDEBAR_SHOW_NAME;
        case AppData::COLUMN_GROWTH:   return config.SIDEBAR_SHOW_CHANGE;
        case AppData::COLUMN_SIZE:     return config.SIDEBAR_SHOW_SIZE;
        case AppData::COLUMN_CONTENTS: return config.SIDEBAR_SHOW_ITEMS;
        case AppData::COLUMN_MODIFIED: return config.SIDEBAR_SHOW_MODIFIED;
        default:                       return false;
    }
}

// First column with a width, COLUMN_COUNT if there is none
int firstColumn(const std::array<int, AppData::COLUMN_COUNT>& widths) {
    int column = 0;
    while (column < AppData::COLUMN_COUNT && widths[column] == 0) {
        column++;
    }

    return column;
}

// Empty cells before a column, there are less of them before the first one
int columnSpacing(const std::array<int, AppData::COLUMN_COUNT>& widths, int column) {
    return firstColumn(widths) >= column ? 1 : 2;
}

/* Share the width of the explorer between the columns:
- From left to right, each column takes the width it needs, plus the spacing before it
- So when there isn't enough room, the rightmost column shrinks until it's gone, then the one before it, etc.
- When there is too much room, the name takes the rest (or the first column if there is no name to display)
*/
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

// Row of labels displayed above the menus, aligned like the columns
Element columnLabels(const std::array<int, AppData::COLUMN_COUNT>& widths) {
    Elements labels;

    for (int i = 0; i < AppData::COLUMN_COUNT; i++) {
        if (widths[i] == 0) {
            continue;
        }

        const bool align_left = i == AppData::COLUMN_USAGE || i == AppData::COLUMN_NAME;
        // A disabled column can still have a width, when only the back entry is displayed
        auto label = text(isColumnEnabled(i) ? truncate(COLUMN_LABELS[i], widths[i]) : "");

        labels.push_back(text(std::string(columnSpacing(widths, i), ' ')));
        labels.push_back((align_left ? label : hbox({filler(), label})) | size(WIDTH, EQUAL, widths[i]));
    }

    return hbox(std::move(labels)) | bold;
}

// How much a directory grew or shrank since the last saved sizes, in percent
double growthPercentage(const AppData::BonsaiMenuEntry& item) {
    if (!item.is_dir || item.snapped_size == 0) {
        return 0.0;
    }

    return (static_cast<double>(item.size) - static_cast<double>(item.snapped_size))
        / static_cast<double>(item.snapped_size)
        * 100.0;
}

/* Default order:
- Directories go first
- Then compare size descending
- Then compare name ascending
*/
bool defaultOrder(const AppData::BonsaiMenuEntry& a, const AppData::BonsaiMenuEntry& b) {
    if (a.is_dir != b.is_dir)
        return a.is_dir;

    if (a.size != b.size)
        return a.size > b.size;

    return a.label < b.label;
}

// Whether `a` goes before `b`. Files and directories are mixed, except in the default order that is also used for equal entries
bool isBefore(const AppData::BonsaiMenuEntry& a, const AppData::BonsaiMenuEntry& b, AppData::BonsaiMenuSort sort) {
    switch (sort) {
        case AppData::SORT_SIZE:
            if (a.size != b.size) return a.size > b.size;
            break;
        case AppData::SORT_NAME:
            // Same letters in another case are next to each other
            if (const int order = strcasecmp(a.label.c_str(), b.label.c_str())) return order < 0;
            break;
        case AppData::SORT_GROWTH:
            // From the largest growth to the largest shrink, unchanged entries are in between
            if (a.growth != b.growth) return a.growth > b.growth;
            break;
        case AppData::SORT_CONTENTS:
            if (a.items != b.items) return a.items > b.items;
            break;
        case AppData::SORT_MODIFIED:
            if (a.modified != b.modified) return a.modified > b.modified;
            break;
        default:
            break;
    }

    return defaultOrder(a, b);
}

// Text of a size change, empty if it's below the threshold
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

std::string BonsaiMenu::title(AppData::BonsaiMenuSort sort) {
    switch (sort) {
        case AppData::SORT_SIZE:     return "Explorer (by size)";
        case AppData::SORT_NAME:     return "Explorer (by name)";
        case AppData::SORT_GROWTH:   return "Explorer (by change)";
        case AppData::SORT_CONTENTS: return "Explorer (by items)";
        case AppData::SORT_MODIFIED: return "Explorer (by modified)";
        default:                     return "Explorer";
    }
}

void BonsaiMenu::worker(ScreenInteractive* screen, std::shared_ptr<AppData::BonsaiData> data, int* selected, Scanner* scanner, const fs::path& default_path) {
    // True once the entries were listed with their final sizes
    bool scan_listed = false;

    // While scanning, the same path is listed again and again: only count the contents of its directories once
    std::unordered_map<std::string, std::int64_t> contents;
    fs::path contents_path;

    while (true) {
        // Read before any size: if the scan is done at this point, every size read below is final
        const bool scan_running = scanner->isRunning();

        const AppData::BonsaiMenuSort sort = data->menu_sort;

        std::vector<AppData::BonsaiMenuEntry> new_entries;
        std::vector<std::string> new_labels;

        fs::path current_path;
        {
            std::lock_guard<std::mutex> lock(data->menu_mutex);
            current_path = *data->path;
        }

        if (contents_path != current_path) {
            contents_path = current_path;
            contents.clear();
        }

        // Always allow going back until default_path is reached
        std::error_code path_ec; // The current folder may not exist anymore
        if (!fs::equivalent(current_path, default_path, path_ec)) {
            new_labels.push_back("..");
            new_entries.push_back(AppData::BonsaiMenuEntry{0, 0, "..", "", true});
        }

        try {
            std::vector<AppData::BonsaiMenuEntry> unsorted_entries;

            // Parse current path and get relevant data (size, is_dir, path, etc.)
            for (const auto& entry : fs::directory_iterator(current_path)) {
                AppData::BonsaiMenuEntry item;
                item.path = entry.path().string();
                item.label = entry.path().filename().string();
                item.cells[AppData::COLUMN_NAME] = item.label;
                item.modified = modifiedTime(item.path);
                item.cells[AppData::COLUMN_MODIFIED] = modifiedText(item.modified);
                item.is_dir = entry.is_directory();

                std::error_code link_ec;
                item.is_symlink = entry.is_symlink(link_ec);

                if (!item.is_dir) {
                    item.size = DiskUsage::ofFile(entry.path()).value_or(0);
                } else {
                    item.size = scanner->get(entry.path());
                    item.snapped_size = scanner->getSnapped(entry.path());
                    item.growth = growthPercentage(item);

                    if (isColumnEnabled(AppData::COLUMN_CONTENTS) || sort == AppData::SORT_CONTENTS) {
                        auto [it, is_new] = contents.try_emplace(item.path);
                        if (is_new) {
                            it->second = countItems(entry.path());
                        }
                        item.items = it->second;
                        item.cells[AppData::COLUMN_CONTENTS] = item.items < 0 ? "" : std::to_string(item.items);
                    }
                }

                unsorted_entries.push_back(std::move(item));
            }

            // Sort the aquired data
            std::sort(unsorted_entries.begin(), unsorted_entries.end(), [sort](const AppData::BonsaiMenuEntry& a, const AppData::BonsaiMenuEntry& b) {
                return isBefore(a, b, sort);
            });

            std::uintmax_t total_size = 0;
            for (const auto& item : unsorted_entries) {
                total_size += item.size;
            }

            // Push the sorted data in the two array, in sync.
            for (auto& item : unsorted_entries) {
                item.usage = total_size == 0 ? 0.0 : static_cast<double>(item.size) / static_cast<double>(total_size);
                item.cells[AppData::COLUMN_USAGE] = usageText(item.usage);
                item.cells[AppData::COLUMN_GROWTH] = growthText(item.growth);
                item.cells[AppData::COLUMN_SIZE] = FormatUtils::toReadableShort(item.size);

                for (int i = 0; i < AppData::COLUMN_COUNT; i++) {
                    if (!isColumnEnabled(i)) {
                        item.cells[i].clear();
                    }
                }

                new_labels.push_back(item.label);
                new_entries.push_back(std::move(item));
            }

        } catch (const fs::filesystem_error&) {}

        std::array<int, AppData::COLUMN_COUNT> new_widths{};
        for (const auto& item : new_entries) {
            for (int i = 0; i < AppData::COLUMN_COUNT; i++) {
                new_widths[i] = std::max(new_widths[i], string_width(item.cells[i]));
            }

            // The name also has an icon, that changes when selected
            if (isColumnEnabled(AppData::COLUMN_NAME)) {
                new_widths[AppData::COLUMN_NAME] = std::max({
                    new_widths[AppData::COLUMN_NAME],
                    string_width(nameText(item, false)),
                    string_width(nameText(item, true))
                });
            }
        }

        // Columns with nothing to display are hidden, the other ones also have to fit their label
        for (int i = 0; i < AppData::COLUMN_COUNT; i++) {
            if (new_widths[i] > 0) {
                new_widths[i] = std::max(new_widths[i], string_width(COLUMN_LABELS[i]));
            }
        }

        // The back entry goes in the first displayed column, to be aligned to the left of the explorer
        if (!new_entries.empty() && new_entries.front().label == "..") {
            auto& back = new_entries.front();
            const int column = firstColumn(new_widths) % AppData::COLUMN_COUNT;

            back.cells[column] = iconText(back, false) + " ..";
            new_widths[column] = std::max(new_widths[column], string_width(back.cells[column]));
        }

        /* Update the menu data:
        - Done on the UI thread, as it's the one that uses the selection
        - Entries move when their size changes: the selection follows its entry, else another one would be selected
        - Not during the scan, where the selection stays on the largest entries as they are found
        */
        screen->Post(Closure([data, selected, follow = scan_listed, entries = std::move(new_entries), labels = std::move(new_labels), new_widths]() mutable {
            std::lock_guard<std::mutex> lock(data->menu_mutex);

            std::string selected_path;
            if (follow && *selected >= 0 && *selected < (int)data->menu_entries->size()) {
                selected_path = (*data->menu_entries)[*selected].path;
            }

            data->menu_entries->swap(entries);
            data->menu_labels->swap(labels);
            data->menu_widths = new_widths;

            for (size_t i = 0; !selected_path.empty() && i < data->menu_entries->size(); i++) {
                if ((*data->menu_entries)[i].path == selected_path) {
                    *selected = static_cast<int>(i);
                    *data->selected = *selected;
                    break;
                }
            }
        }));

        scan_listed = !scan_running;

        // Update render and sleep if scan is finished or new path
        screen->PostEvent(Event::Custom);

        // Sleep until woken up or keep going until scanner has completed
        if(scan_running) {
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
            continue;
        }

        {
            std::unique_lock<std::mutex> lock(data->cv_mutex);

            data->cv.wait(lock, [&] {
                return data->menu_path_changed || data->stop;
            });

            if (data->stop)
                break;

            if (data->menu_path_changed)
                data->menu_path_changed = false;
        }

        contents.clear();
    }
}

Component BonsaiMenu::menu(ScreenInteractive* screen, std::shared_ptr<AppData::BonsaiData> data, int* selected, const int* sidebar_width, const fs::path& default_path, MenuOption options) {

    // Selected or unselected colors
    options.entries_option.animated_colors.foreground = AnimatedColorOption{
        .inactive = Color::White,
        .active = Color::Default
    };

    // Height of the terminal in rows and width of the columns, refreshed once per frame (see the Renderer at the end)
    struct Layout {
        int terminal_rows = 0;
        std::array<int, AppData::COLUMN_COUNT> widths{};
    };
    auto layout = std::make_shared<Layout>();

    // Plot one column of the entry data on its menu in a nice way
    auto transform = [data, selected, layout](AppData::BonsaiMenuColumn column, const EntryState& entry_state) {
        /* Performance:
        - FTXUI's Menu builds the element of every entry on every frame, not only of the ones on screen
        - With thousands of entries, building and laying out all these rows is what makes scrolling lag
        - The menu sits in a frame that keeps the selected entry in view, so an entry further away from
          the selection than the height of the terminal can't be visible
        - These entries get an empty line instead: same height, so the scrolling doesn't change
        */
        if (std::abs(entry_state.index - *selected) > layout->terminal_rows) {
            return text("");
        }

        const auto& item = (*data->menu_entries)[entry_state.index];
        const bool is_selected = entry_state.active;
        const Config& config = Config::get();

        const int width = layout->widths[column];

        if (width == 0) {
            return text("");
        }

        Element cell;
        if (item.label == "..") {
            cell = text(truncate(item.cells[column], width));
        } else switch (column) {
            case AppData::COLUMN_USAGE:
                cell = text(truncate(item.cells[column], width));
                // These colors are hard to read on the background of the selected row
                if (!is_selected) {
                    cell |= color(usageColor(item.usage));
                }
                break;
            case AppData::COLUMN_NAME:
                cell = text(truncate(nameText(item, is_selected), width));
                break;
            case AppData::COLUMN_GROWTH:
                cell = hbox({filler(), text(truncate(item.cells[column], width))})
                    | color(item.size > item.snapped_size ? config.growthColor() : config.shrinkColor());
                break;
            default:
                cell = hbox({filler(), text(truncate(item.cells[column], width))}) | color(Color::GrayDark);
                break;
        }

        // The spacing between columns is part of the cell, so that the selected row has no gaps
        cell = hbox({text(std::string(columnSpacing(layout->widths, column), ' ')), cell | size(WIDTH, EQUAL, width)});

        return is_selected ? cell | bgcolor(Color::White) | color(Color::Black)
                           : cell | bgcolor(Color::Default) | color(Color::White);
    };

    // On selected: update data with a new path, and wake worker thread
    options.on_enter = [screen, data, selected]() {
        std::string new_path;
        {
            std::lock_guard<std::mutex> lock(data->menu_mutex);
            if (*selected < 0 || *selected >= (int)data->menu_entries->size() || !(*data->menu_entries)[*selected].is_dir) {
                return;
            };

            new_path = (*data->menu_entries)[*selected].path;

            // For ".." go up
            if ((*data->menu_entries)[*selected].label == "..") {
                std::filesystem::path p(*data->path);
                new_path = p.parent_path().string();
            }

            *data->selected = *selected;
            *data->path = new_path;
        }

        {
            // Wake up both pie and menu on change
            std::lock_guard<std::mutex> lock(data->cv_mutex);
            data->menu_path_changed = true;
            data->pie_path_changed = true;
        }

        data->cv.notify_all();
    };

    options.on_change = [data, selected]() {
        {
            std::lock_guard<std::mutex> lock(data->menu_mutex);
            if (*selected < 0 || *selected >= (int)data->menu_entries->size()) {
                return;
            }

            *data->selected = *selected;
        }

        {
            /* Only wake up pie
            - Made so that it only partially re-renders / doesn't have to compute all children again
            */
            std::lock_guard<std::mutex> lock(data->cv_mutex);
            data->pie_sel_changed = true;
        }

        data->cv.notify_all();
    };

    /* One menu per column:
    - They all share the same labels, selected entry and focused entry, so they act like a single menu
    - Menus are updated as labels update
    */
    auto focused = std::make_shared<int>(0);
    options.focused_entry = focused.get();

    auto columns = Container::Horizontal({});
    for (int i = 0; i < AppData::COLUMN_COUNT; i++) {
        const auto column = static_cast<AppData::BonsaiMenuColumn>(i);

        options.entries_option.transform = [transform, column](const EntryState& entry_state) {
            return transform(column, entry_state);
        };

        columns->Add(Menu(data->menu_labels.get(), selected, options));
    }

    // Same menus, the layout is just updated before each frame is built
    return Renderer(columns, [data, columns, focused, sidebar_width, layout] {
        const auto terminal = Terminal::Size();
        layout->terminal_rows = terminal.dimy;

        // One cell is left empty between the explorer and the separator
        layout->widths = columnWidths(data->menu_widths, std::min(*sidebar_width, terminal.dimx) - 1);

        // Only the menus scroll, the labels stay in place
        return vbox({
            columnLabels(layout->widths),
            separator(),
            hbox({
                columns->Render() | frame | flex,
                text(" ")
            }) | flex
        });
    });
}
