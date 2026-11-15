/* TREEMAP
- Other view of the chart: each entry is a rectangle, its area is its share of the current directory
- The entries are the ones computed by the worker of the pie, so both views always show the same data and colors
- The layout is computed when rendering, as it depends on the size of the chart
*/

#pragma once

#include <vector>

class BonsaiTreemap {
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
};
