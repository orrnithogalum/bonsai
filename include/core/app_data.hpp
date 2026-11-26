/* APP DATA
- Shared data between all bonsai components
*/

#pragma once

#include <ftxui/screen/color.hpp>
#include <condition_variable>
#include <vector>
#include <array>
#include <cstdint>
#include <string>
#include <mutex>

using namespace ftxui;

class AppData {
public:
    // Columns of the explorer, from left to right
    enum BonsaiMenuColumn {
        COLUMN_USAGE,
        COLUMN_NAME,
        COLUMN_GROWTH,
        COLUMN_SIZE,
        COLUMN_CONTENTS,
        COLUMN_MODIFIED,
        COLUMN_COUNT
    };

    // Orders of the explorer, in the order they are switched: the default one, then the same order as the columns
    enum BonsaiMenuSort {
        SORT_DEFAULT, // Folders first, then by size
        SORT_NAME,
        SORT_GROWTH,
        SORT_SIZE,    // Also the order of the usage column
        SORT_CONTENTS,
        SORT_MODIFIED,
        SORT_COUNT
    };

    /* BonsaiMenuEntry
    - Represents a single filesystem entry in the menu.
    - Contains:
      size   → folder size (0 for directories)
      label  → display name in the menu
      path   → absolute filesystem path
      is_dir → whether entry is a directory (follows symlinks)
      is_symlink → whether entry itself is a symbolic link
      is_new → whether it's a directory created since the last saved sizes
      usage → share of the current directory's size, from 0 to 1
      growth → size change in percent since the last saved sizes, 0 if there are none
      items → number of items in a directory and its sub-directories, -1 for files or if it's unknown
      modified → last modification in nanoseconds, INT64_MIN if it can't be read
      cells → text displayed in each column
    */
    struct BonsaiMenuEntry {
        std::uintmax_t size;
        std::uintmax_t snapped_size;
        std::string label;
        std::string path;

        bool is_dir;
        bool is_symlink = false;
        bool is_new = false;
        double usage = 0.0;
        double growth = 0.0;
        std::int64_t items = -1;
        std::int64_t modified = INT64_MIN;

        std::array<std::string, COLUMN_COUNT> cells;
    };

    struct BonsaiPieEntry {
        std::string label;
        Color text_color;
        Color color;

        int inner_radius;
        int outer_radius;
        double offset_angle;
        double sweep;
        int depth;

        std::uintmax_t size;
        double share; // Part of the current directory's size, from 0 to 1
        int parent;   // Index of the parent directory in the entries, -1 if there is none
    };

    /* BonsaiMenuData
    - Shared state between UI and worker thread.
    - entries_mutex protects entries/labels updates.
    - cv_mutex + condition variable coordinate worker sleeping/waking.
    - path_changed signals directory navigation.
    - stop signals worker termination.
    */
    struct BonsaiData {
        std::mutex menu_mutex;
        std::shared_ptr<std::vector<BonsaiMenuEntry>> menu_entries;
        std::shared_ptr<std::vector<std::string>> menu_labels;
        std::array<int, COLUMN_COUNT> menu_widths{}; // Widest text of each column

        std::mutex pie_mutex;
        std::shared_ptr<std::vector<BonsaiPieEntry>> pie_entries;

        std::shared_ptr<std::string> path;
        std::shared_ptr<int> selected;
        std::string path_to_select; // Entry to select once its folder is listed, empty if there is none

        std::mutex cv_mutex;
        std::condition_variable cv;

        bool menu_path_changed = false;
        bool pie_path_changed = false;
        bool pie_sel_changed = false;
        bool stop = false;

    };

    /* stop()
    - Sets done flag to true.
    - Any thread created will a data struct is watching that flag.
    - Intended to be called during application exit.
    */
    static void stop(std::shared_ptr<AppData::BonsaiData> data);
};
