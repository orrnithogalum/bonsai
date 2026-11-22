/* MENU SORTING
- The orders of the explorer, see AppData::BonsaiMenuSort
*/

#pragma once

#include "../../include/core/app_data.hpp"

class BonsaiMenuSorting {
public:
    // Whether `a` goes before `b`. Files and directories are mixed, except in the default order that is also used for equal entries
    static bool isBefore(const AppData::BonsaiMenuEntry& a, const AppData::BonsaiMenuEntry& b, AppData::BonsaiMenuSort sort);

    // Column the explorer is sorted by, COLUMN_COUNT in the default order
    static int column(AppData::BonsaiMenuSort sort);
};
