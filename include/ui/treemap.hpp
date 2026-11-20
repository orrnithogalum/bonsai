/* TREEMAP
- Other view of the chart: each entry is a rectangle, its area is its share of the current directory
- The entries are the ones computed by the worker of the pie, so both views always show the same data and colors
- The layout is computed when rendering, as it depends on the size of the chart
*/

#pragma once

#include "../../include/core/app_data.hpp"
#include "../../include/core/deleter.hpp"
#include "../../include/core/scanner.hpp"

#include <ftxui/component/component.hpp>
#include <ftxui/dom/canvas.hpp>

#include <memory>
#include <vector>

using namespace ftxui;

class BonsaiTreemap {
public:
    static Component treemap(std::shared_ptr<AppData::BonsaiData> data, Scanner* scanner, const Deleter* deleter);

private:
    struct Rect {
        double x, y;
        double width, height;
    };

    /* Squarified layout (Bruls, Huizing & van Wijk):
    - Splits `rect` into one rectangle per area, as close to squares as possible
    - Entries are placed in rows along the shortest side of what's left of `rect`. An entry is added to the current row
      as long as this makes its rectangles closer to squares, else a new row is started
    - `areas` have to be sorted from largest to smallest. If they don't fill `rect`, the space left is at its right or bottom
    */
    static std::vector<Rect> squarify(const std::vector<double>& areas, Rect rect);

    // Same as Rect, but in terminal cells
    struct Cells {
        int x, y;
        int width, height;
    };

    // Fill a rectangle, except half a cell at its right and bottom to separate it from its neighbours
    static void drawRect(Canvas& c, const Cells& cells, const Color& color, const Color& background);

    // Draw the name of an entry, and its size and percentage if there is enough room: below the name, or next to it if `one_line`
    static void drawInfo(Canvas& c, const AppData::BonsaiPieEntry& entry, const Cells& cells, bool one_line);

    // Draw the entries that are directly inside of `parent` (-1 for the current directory), which has a share of `total` and is filled with `background`
    // Returns whether anything was drawn
    static bool drawEntries(Canvas& c, const std::vector<AppData::BonsaiPieEntry>& entries, int parent, double total, const Cells& cells, const Color& background);
};
