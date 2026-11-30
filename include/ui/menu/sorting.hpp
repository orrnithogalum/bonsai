/* MENU SORTING
- The orders of the explorer, see AppData::BonsaiMenuSort
*/

#pragma once

#include "../../core/app_data.hpp"

#include <array>

class BonsaiMenuSorting {
public:
    // Whether `a` goes before `b`. Files and directories are mixed, except in the default order that is also used for equal entries
    static bool isBefore(const AppData::BonsaiMenuEntry& a, const AppData::BonsaiMenuEntry& b, AppData::BonsaiMenuSort sort);

    // Displayed column the explorer is sorted by, COLUMN_COUNT in the default order or if that column isn't displayed
    static int column(AppData::BonsaiMenuSort sort, const std::array<int, AppData::COLUMN_COUNT>& widths);

    // Order that comes after another one, the ones of columns that aren't displayed are skipped
    static AppData::BonsaiMenuSort next(AppData::BonsaiMenuSort sort, const std::array<int, AppData::COLUMN_COUNT>& widths);
};
