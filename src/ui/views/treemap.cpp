#include "../../../include/ui/views/treemap.hpp"

#include "../../../include/utils/format.hpp"

#include <ftxui/screen/string.hpp>

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <mutex>
#include <sstream>
#include <string>

namespace {

// Cut a label to a width in terminal cells, never in the middle of a character
std::string fitLabel(const std::string& label, int width) {
    const std::vector<std::string> glyphs = Utf8ToGlyphs(label);
    if (static_cast<int>(glyphs.size()) <= width) {
        return label;
    }

    // Not even one character and the dots
    if (width < 3) {
        return "";
    }

    // A wide character is followed by an empty glyph, don't keep only half of it
    int end = width - 2;
    if (glyphs[end].empty()) {
        end--;
    }

    std::string result;
    for (int i = 0; i < end; i++) {
        result += glyphs[i];
    }

    return result + "..";
}

}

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

void BonsaiTreemap::drawRect(Canvas& c, const Cells& cells, const Color& color, const Color& background) {
    // Too small to lose half a cell
    const bool gap_right = cells.width > 1;
    const bool gap_bottom = cells.height > 1;

    const auto fill = [&color](Cell& cell) {
        cell.background_color = color;
    };
    const auto fill_half = [&color, &background](Cell& cell) {
        cell.foreground_color = color;
        cell.background_color = background;
    };

    // There are 2x4 dots per cell in a canvas
    const int full_width = cells.width - gap_right;
    const std::string line(full_width, ' ');

    for (int y = 0; y < cells.height; y++) {
        const int dots_x = cells.x * 2;
        const int dots_y = (cells.y + y) * 4;

        if (gap_bottom && y == cells.height - 1) {
            for (int x = 0; x < full_width; x++) {
                c.DrawText(dots_x + x * 2, dots_y, "▀", fill_half);
            }
        } else {
            c.DrawText(dots_x, dots_y, line, fill);
        }

        if (gap_right) {
            c.DrawText(dots_x + full_width * 2, dots_y, gap_bottom && y == cells.height - 1 ? "▘" : "▌", fill_half);
        }
    }
}

void BonsaiTreemap::drawInfo(Canvas& c, const AppData::BonsaiPieEntry& entry, const Cells& cells, bool one_line) {
    const auto style = [&entry](Cell& cell) {
        cell.foreground_color = entry.text_color;
        cell.background_color = entry.color;
    };

    // One empty cell on each side
    const int width = cells.width - 2;
    const std::string label = fitLabel(entry.label, width);
    c.DrawText((cells.x + 1) * 2, cells.y * 4, label, [&style](Cell& cell) {
        style(cell);
        cell.bold = true;
    });

    std::ostringstream percentage;
    percentage << std::fixed << std::setprecision(1) << entry.share * 100.0 << '%';

    // The last line is only half a line
    one_line = one_line || cells.height < 3;
    const int available = one_line ? width - string_width(label) - 2 : width;

    // Only one of them if there isn't enough room for both, the size if possible
    std::string info = FormatUtils::toReadable(entry.size, " ");
    const std::string full_info = info + "  " + percentage.str();
    if (string_width(full_info) <= available) {
        info = full_info;
    } else if (string_width(info) > available) {
        info = percentage.str();
    }

    if (string_width(info) > available) {
        return;
    }

    if (one_line) {
        c.DrawText((cells.x + 1 + width - string_width(info)) * 2, cells.y * 4, info, style);
    } else {
        c.DrawText((cells.x + 1) * 2, (cells.y + 1) * 4, info, style);
    }
}

bool BonsaiTreemap::drawEntries(Canvas& c, const std::vector<AppData::BonsaiPieEntry>& entries, int parent, double total, const Cells& cells, const Color& background) {
    std::vector<int> children;
    double children_total = 0.0;

    for (size_t i = 0; i < entries.size(); i++) {
        // Below the top level, the parent isn't displayed if it's missing
        if (entries[i].parent == parent && (parent != -1 || entries[i].depth == 0)) {
            children.push_back(static_cast<int>(i));
            children_total += entries[i].share;
        }
    }

    // Also when there are only empty entries
    if (children_total <= 0.0 || cells.width <= 0 || cells.height <= 0) {
        return false;
    }

    std::stable_sort(children.begin(), children.end(), [&entries](int a, int b) {
        return entries[a].share > entries[b].share;
    });

    // A cell is about twice as high as it is wide
    constexpr double CELL_RATIO = 2.0;
    const Rect rect{0.0, 0.0, static_cast<double>(cells.width), cells.height * CELL_RATIO};

    // While scanning, the children can be a bit larger than what their parent was
    const double scale = rect.width * rect.height / std::max(total, children_total);

    std::vector<double> areas;
    areas.reserve(children.size());
    for (int child : children) {
        areas.push_back(entries[child].share * scale);
    }

    const std::vector<Rect> rects = squarify(areas, rect);
    bool drawn = false;

    for (size_t i = 0; i < children.size(); i++) {
        const auto& entry = entries[children[i]];

        // The sides are rounded, not the sizes: neighbours share the same side, so there is no gap between them
        const int left = static_cast<int>(std::lround(rects[i].x));
        const int right = static_cast<int>(std::lround(rects[i].x + rects[i].width));
        const int top = static_cast<int>(std::lround(rects[i].y / CELL_RATIO));
        const int bottom = static_cast<int>(std::lround((rects[i].y + rects[i].height) / CELL_RATIO));

        const Cells entry_cells{cells.x + left, cells.y + top, right - left, bottom - top};
        if (entry_cells.width <= 0 || entry_cells.height <= 0) {
            continue;
        }

        drawRect(c, entry_cells, entry.color, background);

        // The first line is kept for the directory itself, its contents are below and framed with its color
        const bool has_contents = drawEntries(c, entries, children[i], entry.share,
                                              Cells{entry_cells.x + 1, entry_cells.y + 1, entry_cells.width - 2, entry_cells.height - 2}, entry.color);

        drawInfo(c, entry, entry_cells, has_contents);
        drawn = true;
    }

    return drawn;
}

Component BonsaiTreemap::treemap(std::shared_ptr<AppData::BonsaiData> data, Scanner* scanner, const Deleter* deleter) {
    return Renderer([data, scanner, deleter] {
        return canvas([data, scanner, deleter](Canvas& c) {
            std::vector<AppData::BonsaiPieEntry> entries;
            fs::path current_path;

            {
                std::lock_guard<std::mutex> lock(data->pie_mutex);
                entries = *data->pie_entries;
                current_path = *data->path;
            }

            const int width = c.width() / 2;
            const int height = c.height() / 4;

            // Same margin as the pie, less if there isn't much room. There is always a line above for the total size
            const int margin_x = std::clamp(width / 10, 1, 7);
            const int margin_y = std::clamp(height / 8, 1, 3);
            const Cells cells{margin_x, margin_y, width - margin_x * 2, height - margin_y * 2};
            drawEntries(c, entries, -1, 1.0, cells, Color::Default);

            c.DrawText(cells.x * 2, std::max(0, cells.y - 2) * 4, FormatUtils::toReadable(scanner->get(current_path), " "));

            // Scanner & deletion status
            if (deleter->isRunning()) {
                c.DrawText(c.width() - 21, 0, "Deleting...", [](Cell& cell) { cell.foreground_color = Color::White; });
            } else if (scanner->isRunning() || scanner->isRefreshing()) {
                c.DrawText(c.width() - 21, 0, "Scanning...", [](Cell& cell) { cell.foreground_color = Color::White; });
            }
        }) | flex;
    });
}
