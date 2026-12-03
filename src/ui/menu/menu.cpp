#include "../../../include/ui/menu/menu.hpp"
#include "../../../include/ui/menu/columns.hpp"
#include "../../../include/ui/menu/sorting.hpp"

#include "../../../include/config/config.hpp"
#include "../../../include/utils/disk_usage.hpp"
#include "../../../include/utils/format.hpp"

#include <ftxui/dom/elements.hpp>
#include <ftxui/screen/terminal.hpp>
#include <ftxui/screen/color.hpp>
#include <ftxui/screen/string.hpp>

#include <algorithm>
#include <thread>

using namespace BonsaiMenuColumns;

void BonsaiMenu::worker(ScreenInteractive* screen, std::shared_ptr<AppData::BonsaiData> data, int* selected, Scanner* scanner, const fs::path& default_path) {
    // True once the entries were listed with their final sizes
    bool scan_listed = false;

    while (true) {
        // Read before any size: if the scan is done at this point, every size read below is final
        const bool scan_running = scanner->isRunning();

        const AppData::BonsaiMenuSort sort = Config::get().SIDEBAR_SORT;

        std::vector<AppData::BonsaiMenuEntry> new_entries;
        std::vector<std::string> new_labels;

        fs::path current_path;
        {
            std::lock_guard<std::mutex> lock(data->menu_mutex);
            current_path = *data->path;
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
                    item.is_new = scanner->isNew(entry.path());

                    item.items = scanner->getItems(entry.path());
                    item.cells[AppData::COLUMN_CONTENTS] = item.items < 0 ? "" : std::to_string(item.items);
                }

                unsorted_entries.push_back(std::move(item));
            }

            // Sort the aquired data
            std::sort(unsorted_entries.begin(), unsorted_entries.end(), [sort](const AppData::BonsaiMenuEntry& a, const AppData::BonsaiMenuEntry& b) {
                return BonsaiMenuSorting::isBefore(a, b, sort);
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
        - Except for an entry that was asked for: it stays selected until the end of the scan, or until the user moves
        */
        screen->Post(Closure([data, selected, follow = scan_listed, scan_running, current_path, entries = std::move(new_entries), labels = std::move(new_labels), new_widths]() mutable {
            std::lock_guard<std::mutex> lock(data->menu_mutex);

            std::string selected_path;
            if (follow && *selected >= 0 && *selected < (int)data->menu_entries->size()) {
                selected_path = (*data->menu_entries)[*selected].path;
            }

            const bool select = !data->path_to_select.empty() && fs::path(data->path_to_select).parent_path() == current_path;
            if (select) {
                selected_path = data->path_to_select;
                if (!scan_running) {
                    data->path_to_select.clear();
                }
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

            if (select) {
                std::lock_guard<std::mutex> cv_lock(data->cv_mutex);
                data->pie_sel_changed = true;
                data->cv.notify_all();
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
    }
}

std::array<int, AppData::COLUMN_COUNT> BonsaiMenu::displayedWidths(const AppData::BonsaiData& data, int sidebar_width) {
    // One cell is left empty between the explorer and the separator
    return columnWidths(data.menu_widths, std::min(sidebar_width, Terminal::Size().dimx) - 1);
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
                if (item.is_new && !is_selected) {
                    cell |= color(config.highlightColor());
                }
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
            data->path_to_select.clear();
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
        layout->terminal_rows = Terminal::Size().dimy;
        layout->widths = displayedWidths(*data, *sidebar_width);

        // Only the menus scroll, the labels stay in place
        return vbox({
            columnLabels(layout->widths, BonsaiMenuSorting::column(Config::get().SIDEBAR_SORT, layout->widths)),
            separator(),
            hbox({
                columns->Render() | frame | flex,
                text(" ")
            }) | flex
        });
    });
}
