#include "../../include/ui/treemap.hpp"

#include <algorithm>

std::vector<BonsaiTreemap::Rect> BonsaiTreemap::squarify(const std::vector<double>& areas, Rect rect) {
    std::vector<Rect> rects;
    rects.reserve(areas.size());

    size_t start = 0;
    while (start < areas.size()) {
        const double side = std::min(rect.width, rect.height);
        if (side <= 0.0 || areas[start] <= 0.0) {
            break;
        }

        // Ratio of the least square rectangle of a row, from its total area and its largest & smallest ones
        const auto worst_ratio = [side](double total, double largest, double smallest) {
            const double thickness = total / side;
            return std::max(largest / (thickness * thickness), thickness * thickness / smallest);
        };

        double total = areas[start];
        size_t end = start + 1;

        while (end < areas.size() && areas[end] > 0.0
               && worst_ratio(total + areas[end], areas[start], areas[end]) <= worst_ratio(total, areas[start], areas[end - 1])) {
            total += areas[end];
            end++;
        }

        const double thickness = total / side;
        double offset = 0.0;

        for (size_t i = start; i < end; i++) {
            const double length = areas[i] / thickness;

            rects.push_back(rect.width >= rect.height
                ? Rect{rect.x, rect.y + offset, thickness, length}
                : Rect{rect.x + offset, rect.y, length, thickness});
            offset += length;
        }

        // Keep going with what's left
        if (rect.width >= rect.height) {
            rect.x += thickness;
            rect.width -= thickness;
        } else {
            rect.y += thickness;
            rect.height -= thickness;
        }

        start = end;
    }

    // Empty entries don't get a rectangle, but there is still one result per area
    rects.resize(areas.size(), Rect{rect.x, rect.y, 0.0, 0.0});
    return rects;
}
