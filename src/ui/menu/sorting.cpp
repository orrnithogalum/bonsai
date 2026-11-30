#include "../../../include/ui/menu/sorting.hpp"

#include "../../../include/ui/menu/columns.hpp"

#include <strings.h>

namespace {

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

}

bool BonsaiMenuSorting::isBefore(const AppData::BonsaiMenuEntry& a, const AppData::BonsaiMenuEntry& b, AppData::BonsaiMenuSort sort) {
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

int BonsaiMenuSorting::column(AppData::BonsaiMenuSort sort, const std::array<int, AppData::COLUMN_COUNT>& widths) {
    // A disabled column can still have a width, when only the back entry is displayed
    const auto displayed = [&widths](int column) {
        return widths[column] > 0 && BonsaiMenuColumns::isColumnEnabled(column);
    };

    int column = AppData::COLUMN_COUNT;
    switch (sort) {
        // The usage has the same order as the size
        case AppData::SORT_SIZE:     column = displayed(AppData::COLUMN_SIZE) ? AppData::COLUMN_SIZE : AppData::COLUMN_USAGE; break;
        case AppData::SORT_NAME:     column = AppData::COLUMN_NAME; break;
        case AppData::SORT_GROWTH:   column = AppData::COLUMN_GROWTH; break;
        case AppData::SORT_CONTENTS: column = AppData::COLUMN_CONTENTS; break;
        case AppData::SORT_MODIFIED: column = AppData::COLUMN_MODIFIED; break;
        default:                     return AppData::COLUMN_COUNT;
    }

    return displayed(column) ? column : AppData::COLUMN_COUNT;
}

AppData::BonsaiMenuSort BonsaiMenuSorting::next(AppData::BonsaiMenuSort sort, const std::array<int, AppData::COLUMN_COUNT>& widths) {
    // The default order is always available
    do {
        sort = static_cast<AppData::BonsaiMenuSort>((sort + 1) % AppData::SORT_COUNT);
    } while (sort != AppData::SORT_DEFAULT && column(sort, widths) == AppData::COLUMN_COUNT);

    return sort;
}
