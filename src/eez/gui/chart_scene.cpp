/*
 * eez-framework
 *
 * MIT License
 * Copyright 2026 Envox d.o.o.
 * Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the “Software”), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:
 * The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.
 * THE SOFTWARE IS PROVIDED “AS IS”, WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
 */

#include <eez/conf-internal.h>

#if EEZ_OPTION_GUI

#include <math.h>

#include <algorithm>

#include <eez/gui/chart_scene.h>

namespace eez {
namespace gui {
namespace chart {

static const float LINE_WIDTH = 1.5f;

// between two lanes
static const int LANE_GAP = 4;
static const int MIN_BIT_LANE_HEIGHT = 12;
// a lane of bits is as high as this many lines of text
static const float BIT_LANE_LINES = 1.4f;
// all of them are at most this part of the lanes
static const float MAX_BIT_LANES_PART = 0.5f;

static const int HEADER_HEIGHT = 24;
static const int BAR_HEIGHT = 3;
// the mark: a flag with a tip at the bottom
static const float FLAG_WIDTH = 12;
static const float FLAG_HEIGHT = 15;
static const float FLAG_TIP_HEIGHT = 5;

static const int DASH_ON = 3;
static const int DASH_PERIOD = 6;

static const int CURSOR_WIDTH = 2;
static const int LABEL_PADDING = 6;
static const float LABEL_RADIUS = 4;
static const int TEXT_MARGIN = 6;
static const int TITLE_GAP = 6;
static const int TITLES_GAP = 16;
// at least, between two texts in one row
static const int TEXTS_DISTANCE = 4;
// of the labels of two levels, in the heights of the font
static const float MIN_LABEL_DISTANCE = 0.8f;
static const int CURSOR_LABELS_GAP = 2;
// the background of a text over the traces
static const uint8_t TEXT_BACKGROUND_ALPHA = 170;
static const uint8_t LANE_GAP_ALPHA = 110;

static const uint8_t FILL_ALPHA = 40;
static const float TWO_PI = 6.2831853f;
static const float MARK_RADIUS = 4;
static const float MARK_LINE_WIDTH = 1.5f;
// from the ring to its label
static const int MARK_LABEL_GAP = 2;

////////////////////////////////////////////////////////////////////////////////

Layout::Layout(const Scene &scene, int height, int fontHeight) {
    headerHeight = scene.hasHeader ? HEADER_HEIGHT : 0;
    footerHeight = fontHeight + 4;
    footerTop = height - footerHeight;

    int numBitLanes = 0;
    int numValueLanes = 0;
    for (const auto &lane : scene.lanes) {
        (lane.isBits ? numBitLanes : numValueLanes)++;
    }
    if (scene.overlay >= 0 && numValueLanes > 0) {
        numValueLanes = 1;
    }

    int top = headerHeight;
    int available = footerTop - top;
    int bitLaneHeight = 0;
    if (numBitLanes > 0) {
        bitLaneHeight = std::max((int)(fontHeight * BIT_LANE_LINES), MIN_BIT_LANE_HEIGHT);
        if (numValueLanes > 0) {
            bitLaneHeight = std::min(bitLaneHeight, (int)(available * MAX_BIT_LANES_PART) / numBitLanes);
        } else {
            bitLaneHeight = std::min(2 * bitLaneHeight, available / numBitLanes);
        }
    }

    // the part of the value lanes, with the gap below the last one if there are bits
    int valuesHeight = available - numBitLanes * bitLaneHeight;
    int valueIndex = 0;
    int bitIndex = 0;
    for (const auto &lane : scene.lanes) {
        if (lane.isBits) {
            int start = numValueLanes > 0 ? top + valuesHeight : top;
            lanes.push_back({ start + bitIndex * bitLaneHeight, bitLaneHeight });
            bitIndex++;
        } else {
            int first = top + valuesHeight * valueIndex / numValueLanes;
            int end = top + valuesHeight * (valueIndex + 1) / numValueLanes;
            bool isLast = valueIndex == numValueLanes - 1;
            lanes.push_back({ first, std::max(end - first - (isLast && numBitLanes == 0 ? 0 : LANE_GAP), 1) });
            if (scene.overlay < 0) {
                valueIndex++;
            }
        }
    }
}

////////////////////////////////////////////////////////////////////////////////

// a part of the canvas over its whole width, with y from its top
static Canvas getPart(Canvas &canvas, int top, int height) {
    return Canvas(canvas.pixels + top * canvas.w, canvas.w, height);
}

static void drawHLine(Canvas &canvas, int y, uint32_t color) {
    if (y >= 0 && y < canvas.h) {
        canvas.fillRect(0, y, canvas.w - 1, y, color);
    }
}

// a rectangle, the part in the canvas
static void fillBox(Canvas &canvas, int x1, int y1, int x2, int y2, uint32_t color) {
    x1 = std::max(x1, 0);
    y1 = std::max(y1, 0);
    x2 = std::min(x2, canvas.w - 1);
    y2 = std::min(y2, canvas.h - 1);
    if (x1 <= x2 && y1 <= y2) {
        canvas.fillRect(x1, y1, x2, y2, color);
    }
}

// false if the position is not in the width
static bool getPixel(float x, int width, int &pixel) {
    if (!(x >= 0 && x < (float)width)) {
        return false;
    }
    pixel = (int)x;
    return true;
}

static void drawFlag(Canvas &canvas, const Scene::Flag &flag, int headerHeight, int bottom) {
    display::Color color = display::getColorFromIndex(flag.color);

    if (flag.x > -FLAG_WIDTH && flag.x < canvas.w + FLAG_WIDTH) {
        float x = floorf(flag.x) + 0.5f;
        float top = 2;
        const float points[] = {
            x - FLAG_WIDTH / 2, top,
            x + FLAG_WIDTH / 2, top,
            x + FLAG_WIDTH / 2, top + FLAG_HEIGHT - FLAG_TIP_HEIGHT,
            x, top + FLAG_HEIGHT,
            x - FLAG_WIDTH / 2, top + FLAG_HEIGHT - FLAG_TIP_HEIGHT
        };
        raster::Path path;
        path.moveTo(points[0], points[1]);
        for (int i = 1; i < 5; i++) {
            path.lineTo(points[2 * i], points[2 * i + 1]);
        }
        path.close();
        raster::fillPath(canvas, path, getRasterColor(color));
    }

    int x;
    if (getPixel(flag.x, canvas.w, x)) {
        for (int y = headerHeight; y < bottom; y++) {
            if (y % DASH_PERIOD < DASH_ON) {
                canvas.setPixel(x, y, color);
            }
        }
    }
}

// the scale of a lane, y from its top
static Scale getLaneScale(const Scene::Lane &lane, int height) {
    return Scale::fromRange(lane.min, lane.max, 0, height);
}

static void drawDashedLine(Canvas &canvas, int y, uint32_t color) {
    for (int x = 0; x < canvas.w; x += DASH_PERIOD) {
        fillBox(canvas, x, y, x + DASH_ON - 1, y, color);
    }
}

// from the line of the trace (through the middle of each point) down to the bottom
static void fillTrace(Canvas &canvas, const std::vector<Point> &points, const Scale &scale, uint32_t color) {
    raster::Path path;
    float x1 = NAN;
    float x2 = NAN;
    auto close = [&] {
        if (!isNaN(x1)) {
            path.lineTo(x2, (float)canvas.h);
            path.lineTo(x1, (float)canvas.h);
            path.close();
            x1 = NAN;
        }
    };
    for (const Point &point : points) {
        if (isNaN(point.min)) {
            close();
            continue;
        }
        x2 = (point.x1 + point.x2) / 2;
        float y = scale.getY(isNaN(point.avg) ? point.max : point.avg);
        if (isNaN(x1)) {
            x1 = x2;
            path.moveTo(x2, y);
        } else {
            path.lineTo(x2, y);
        }
    }
    close();
    raster::fillPath(canvas, path, color);
}

static void drawMark(Canvas &canvas, float x, float y, uint32_t color, uint32_t background) {
    raster::Path path;
    path.moveTo(x + MARK_RADIUS, y);
    path.arc(x, y, MARK_RADIUS, MARK_RADIUS, 0, TWO_PI);
    path.close();
    raster::fillPath(canvas, path, background);
    raster::strokePath(canvas, path, MARK_LINE_WIDTH, color);
}

static int getTextWidth(const std::string &text, font::Font &font) {
    return display::measureStr(text.c_str(), -1, font);
}

struct PlacedText {
    const std::string *text;
    int x;
    int y;
    int width;
    uint16_t color;
};

// The first of the texts that a text at (x, y) would be over, nullptr: there is none.
static const PlacedText *findTextAt(const std::vector<PlacedText> &texts, int x, int y, int width, int fontHeight) {
    for (const auto &text : texts) {
        bool isBeside = x + width + TEXTS_DISTANCE <= text.x || text.x + text.width + TEXTS_DISTANCE <= x;
        if (!isBeside && y + fontHeight > text.y && text.y + fontHeight > y) {
            return &text;
        }
    }
    return nullptr;
}

// The labels of the levels, at the right edge of the lane. In a low lane there is no room
// for all of them: the first and the last one stay.
static void placeLevels(const Scene &scene, const Layout &layout, const Style *style, font::Font &font, int width, std::vector<PlacedText> &texts) {
    int fontHeight = font.getHeight();
    for (size_t i = 0; i < scene.lanes.size(); i++) {
        const auto &lane = scene.lanes[i];
        const auto &place = layout.lanes[i];
        if (lane.isBits || (scene.overlay >= 0 && (int)i != scene.overlay)) {
            continue;
        }
        Scale scale = getLaneScale(lane, place.height);
        std::vector<PlacedText> labels;
        for (const auto &level : lane.levels) {
            float y = scale.getY(level.value);
            if (level.label.empty() || !(y >= 0 && y < (float)place.height)) {
                continue;
            }
            int textWidth = getTextWidth(level.label, font);
            int textY = std::clamp((int)y - fontHeight / 2, 0, std::max(place.height - fontHeight, 0));
            labels.push_back({ &level.label, width - TEXT_MARGIN - textWidth, place.top + textY, textWidth, style->color });
        }
        int minDistance = (int)(fontHeight * MIN_LABEL_DISTANCE);
        for (size_t j = 0; j < labels.size(); j++) {
            bool isLast = j + 1 == labels.size();
            bool isFar = j == 0 || abs(labels[j].y - texts.back().y) >= minDistance;
            bool isFarFromLast = j == 0 || isLast || abs(labels[j].y - labels.back().y) >= minDistance;
            if (isFar && isFarFromLast) {
                texts.push_back(labels[j]);
            }
        }
    }
}

// The titles of the traces, from the left at the top of the lane to the labels of the
// levels, the next row when there is no room.
static void placeTitles(const Scene &scene, const Layout &layout, const Style *style, font::Font &font, int width, std::vector<PlacedText> &texts) {
    int fontHeight = font.getHeight();
    int overlayX = TEXT_MARGIN;
    int overlayY = 0;
    for (size_t i = 0; i < scene.lanes.size(); i++) {
        const auto &lane = scene.lanes[i];
        const auto &place = layout.lanes[i];
        bool isOverlay = scene.overlay >= 0 && !lane.isBits;
        int x = isOverlay ? overlayX : TEXT_MARGIN;
        int y = isOverlay ? overlayY : lane.isBits ? (place.height - fontHeight) / 2 : 0;
        int right = width - TEXT_MARGIN;
        for (const auto &level : (isOverlay ? scene.lanes[scene.overlay] : lane).levels) {
            right = std::min(right, width - 2 * TEXT_MARGIN - getTextWidth(level.label, font));
        }
        for (const auto &title : lane.titles) {
            int nameWidth = getTextWidth(title.name, font);
            int valueWidth = title.value.empty() ? 0 : TITLE_GAP + getTextWidth(title.value, font);
            if (x > TEXT_MARGIN && x + nameWidth + valueWidth > right && !lane.isBits) {
                x = TEXT_MARGIN;
                y += fontHeight;
            }
            if (y + fontHeight > place.height && y > 0) {
                break;
            }
            texts.push_back({ &title.name, x, place.top + y, nameWidth, title.color });
            if (valueWidth > 0) {
                texts.push_back({ &title.value, x + nameWidth + TITLE_GAP, place.top + y, valueWidth - TITLE_GAP, scene.valueColor });
            }
            x += nameWidth + valueWidth + TITLES_GAP;
        }
        if (isOverlay) {
            overlayX = x;
            overlayY = y;
        }
    }
}

// The labels of the dashed lines, at the left above the line. If another text is there the
// label is below the line, or beside the text if there is no room below. Of two near lines
// the upper one has its label above and the lower one below.
static void placeLines(const Scene &scene, const Layout &layout, font::Font &font, int width, std::vector<PlacedText> &texts) {
    int fontHeight = font.getHeight();
    for (size_t i = 0; i < scene.lanes.size(); i++) {
        const auto &place = layout.lanes[i];
        Scale scale = getLaneScale(scene.lanes[i], place.height);
        std::vector<std::pair<int, const Scene::Line *>> lines;
        for (const auto &line : scene.lanes[i].lines) {
            float y = scale.getY(line.value);
            if (!line.label.empty() && y >= 0 && y < (float)place.height) {
                lines.push_back({ (int)y, &line });
            }
        }
        std::stable_sort(lines.begin(), lines.end(), [](const auto &a, const auto &b) { return a.first < b.first; });

        for (const auto &item : lines) {
            int lineY = item.first;
            const Scene::Line &line = *item.second;
            int textWidth = getTextWidth(line.label, font);
            int lowest = std::max(place.height - fontHeight, 0);
            // the one nearer to the left edge
            int labelX = width;
            int labelY = 0;
            for (int row : { std::max(lineY - fontHeight, 0), std::min(lineY + 1, lowest) }) {
                int x = TEXT_MARGIN;
                while (const PlacedText *text = findTextAt(texts, x, place.top + row, textWidth, fontHeight)) {
                    x = text->x + text->width + TITLES_GAP;
                }
                if (x < labelX) {
                    labelX = x;
                    labelY = place.top + row;
                }
            }
            if (labelX + textWidth <= width) {
                texts.push_back({ &line.label, labelX, labelY, textWidth, line.color });
            }
        }
    }
}

// The labels of the marks where there is no other text.
static void placeMarks(const Scene &scene, const Layout &layout, font::Font &font, int width, std::vector<PlacedText> &texts) {
    int fontHeight = font.getHeight();
    for (size_t i = 0; i < scene.lanes.size(); i++) {
        const auto &place = layout.lanes[i];
        Scale scale = getLaneScale(scene.lanes[i], place.height);
        for (const auto &mark : scene.lanes[i].marks) {
            int pixel;
            if (mark.label.empty() || !getPixel(mark.x, width, pixel)) {
                continue;
            }
            int textWidth = getTextWidth(mark.label, font);
            int x = pixel - textWidth / 2;
            int y = place.top + (int)(scale.getY(mark.value) - MARK_RADIUS) - MARK_LABEL_GAP - fontHeight;
            bool isInLane = x >= 0 && x + textWidth <= width && y >= place.top && y + fontHeight <= place.top + place.height;
            if (isInLane && !findTextAt(texts, x, y, textWidth, fontHeight)) {
                texts.push_back({ &mark.label, x, y, textWidth, mark.color });
            }
        }
    }
}

static std::vector<PlacedText> placeTexts(const Scene &scene, const Layout &layout, const Style *style, font::Font &font, int width) {
    std::vector<PlacedText> texts;
    placeLevels(scene, layout, style, font, width, texts);
    placeTitles(scene, layout, style, font, width, texts);
    placeLines(scene, layout, font, width, texts);
    placeMarks(scene, layout, font, width, texts);
    return texts;
}

// the left edge of a label with the width around the position, in the chart
static int placeLabel(float position, int labelWidth, int width) {
    return std::clamp((int)position - labelWidth / 2, 0, std::max(width - labelWidth, 0));
}

struct PlacedLabel {
    const Scene::Cursor *cursor;
    int left;
    int width;
};

// The labels of the cursors in the width. The last one is at its cursor, the ones before
// it are moved to its side if they are under it, or left out if there is no room.
static std::vector<PlacedLabel> placeCursorLabels(const Scene &scene, font::Font &font, int width) {
    std::vector<PlacedLabel> labels;
    for (auto cursor = scene.cursors.rbegin(); cursor != scene.cursors.rend(); ++cursor) {
        int pixel;
        if (cursor->label.empty() || !getPixel(cursor->x, width, pixel)) {
            continue;
        }
        int labelWidth = getTextWidth(cursor->label, font) + 2 * LABEL_PADDING;
        int left = placeLabel(cursor->x, labelWidth, width);
        bool isPlaced = true;
        for (const auto &other : labels) {
            if (left >= other.left + other.width || other.left >= left + labelWidth) {
                continue;
            }
            left = cursor->x < other.cursor->x ? other.left - labelWidth - CURSOR_LABELS_GAP : other.left + other.width + CURSOR_LABELS_GAP;
            isPlaced = isPlaced && left >= 0 && left + labelWidth <= width;
        }
        if (isPlaced) {
            labels.push_back({ &*cursor, left, labelWidth });
        }
    }
    return labels;
}

void drawScene(Canvas &canvas, const Scene &scene, const Style *style) {
    font::Font font = styleGetFont(style);
    Layout layout(scene, canvas.h, font ? font.getHeight() : 0);

    display::Color background = display::getColorFromIndex(style->backgroundColor);
    uint32_t gridColor = getRasterColor(display::getColorFromIndex(style->borderColor));
    canvas.fill(background);

    int x;
    if (scene.message.empty()) {
        for (const auto &line : scene.gridLines) {
            if (getPixel(line.x, canvas.w, x)) {
                fillBox(canvas, x, layout.headerHeight, x, layout.footerTop - 1, gridColor);
            }
        }
    }

    for (const auto &bar : scene.bars) {
        if (bar.x2 > 0 && bar.x1 < (float)canvas.w) {
            int x1 = bar.x1 > 0 ? (int)bar.x1 : 0;
            int x2 = bar.x2 < (float)canvas.w ? std::max((int)ceilf(bar.x2) - 1, x1) : canvas.w - 1;
            fillBox(
                canvas, x1, layout.headerHeight - BAR_HEIGHT - 1, x2, layout.headerHeight - 2,
                getRasterColor(display::getColorFromIndex(scene.barColor))
            );
        }
    }

    for (size_t i = 0; i < scene.lanes.size(); i++) {
        const auto &lane = scene.lanes[i];
        const auto &place = layout.lanes[i];
        if (place.height < 1 || place.top < 0 || place.top + place.height > canvas.h) {
            continue;
        }
        Canvas part = getPart(canvas, place.top, place.height);
        if (lane.isBits) {
            drawHLine(part, 0, gridColor);
        } else {
            if (scene.overlay < 0 || (int)i == scene.overlay) {
                Scale scale = getLaneScale(lane, place.height);
                for (const auto &level : lane.levels) {
                    float y = scale.getY(level.value);
                    if (y >= 0 && y < (float)place.height) {
                        drawHLine(part, (int)y, gridColor);
                    }
                }
                // between the lanes
                int bottom = place.top + place.height;
                if (bottom + LANE_GAP <= layout.footerTop) {
                    fillBox(canvas, 0, bottom, canvas.w - 1, bottom + LANE_GAP - 1, (gridColor & 0xFFFFFF) | ((uint32_t)LANE_GAP_ALPHA << 24));
                }
            }
        }
    }
    drawHLine(canvas, layout.footerTop, gridColor);

    for (size_t i = 0; i < scene.lanes.size(); i++) {
        const auto &lane = scene.lanes[i];
        const auto &place = layout.lanes[i];
        if (place.height < 1 || place.top < 0 || place.top + place.height > canvas.h) {
            continue;
        }
        Canvas part = getPart(canvas, place.top, place.height);
        Scale scale = getLaneScale(lane, place.height);
        for (const auto &column : lane.columns) {
            float y = scale.getY(column.value);
            if (!isNaN(y) && column.x2 > 0 && column.x1 < (float)canvas.w) {
                int x1 = (int)floorf(std::max(column.x1, 0.0f) + 0.5f);
                int x2 = (int)floorf(std::min(column.x2, (float)canvas.w) + 0.5f) - 1;
                int top = (int)std::clamp(y, 0.0f, (float)(place.height - 1));
                fillBox(part, x1, top, std::max(x1, x2), place.height - 1, getRasterColor(display::getColorFromIndex(column.color)));
            }
        }
        for (const auto &trace : lane.traces) {
            display::Color color = display::getColorFromIndex(trace.color);
            if (trace.bit >= 0) {
                drawBits(part, trace.points, trace.bit, 0, place.height, color);
            } else {
                if (trace.isFilled) {
                    fillTrace(part, trace.points, scale, getRasterColor(color, FILL_ALPHA));
                }
                drawTrace(part, trace.points, scale, LINE_WIDTH, color);
            }
        }
        for (const auto &line : lane.lines) {
            float y = scale.getY(line.value);
            if (y >= 0 && y < (float)place.height) {
                drawDashedLine(part, (int)y, getRasterColor(display::getColorFromIndex(line.color)));
            }
        }
        for (const auto &mark : lane.marks) {
            float y = scale.getY(mark.value);
            if (!isNaN(y) && mark.x >= 0 && mark.x < (float)canvas.w) {
                drawMark(part, mark.x, y, getRasterColor(display::getColorFromIndex(mark.color)), getRasterColor(background));
            }
        }
    }

    for (const auto &flag : scene.flags) {
        drawFlag(canvas, flag, layout.headerHeight, layout.footerTop);
    }

    if (font) {
        for (const auto &text : placeTexts(scene, layout, style, font, canvas.w)) {
            fillBox(
                canvas, text.x - 2, text.y, text.x + text.width + 1, text.y + font.getHeight() - 1,
                getRasterColor(background, TEXT_BACKGROUND_ALPHA)
            );
        }
    }

    for (const auto &cursor : scene.cursors) {
        uint32_t color = getRasterColor(display::getColorFromIndex(cursor.color));
        if (getPixel(cursor.x, canvas.w, x)) {
            fillBox(canvas, x - CURSOR_WIDTH / 2, layout.headerHeight, x - CURSOR_WIDTH / 2 + CURSOR_WIDTH - 1, layout.footerTop, color);
        }
    }
    if (font) {
        for (const auto &label : placeCursorLabels(scene, font, canvas.w)) {
            static const float R = LABEL_RADIUS;
            static const float RADII[8] = { R, R, R, R, R, R, R, R };
            raster::roundedRect(
                canvas, label.left, layout.footerTop, label.left + label.width - 1, canvas.h - 1, 0, RADII, 0,
                getRasterColor(display::getColorFromIndex(label.cursor->color))
            );
        }
    }
}

static void drawText(const std::string &text, int x, int y, uint16_t color, const Rect &clip, font::Font &font) {
    display::setColor(color);
    display::drawStr(text.c_str(), -1, x, y, clip.x, clip.y, clip.x + clip.w - 1, clip.y + clip.h - 1, font, -1);
}

void drawSceneTexts(const Scene &scene, const Style *style, int x, int y, int width, int height) {
    font::Font font = styleGetFont(style);
    if (!font) {
        return;
    }
    Layout layout(scene, height, font.getHeight());
    Rect clip = { (int16_t)x, (int16_t)y, (int16_t)width, (int16_t)height };

    if (!scene.message.empty()) {
        int textWidth = getTextWidth(scene.message, font);
        drawText(scene.message, x + (width - textWidth) / 2, y + (height - font.getHeight()) / 2, style->color, clip, font);
        return;
    }

    for (const auto &text : placeTexts(scene, layout, style, font, width)) {
        drawText(*text.text, x + text.x, y + text.y, text.color, clip, font);
    }

    int labelY = layout.footerTop + (layout.footerHeight - font.getHeight()) / 2;

    std::vector<PlacedLabel> cursorLabels = placeCursorLabels(scene, font, width);
    for (const auto &label : cursorLabels) {
        drawText(label.cursor->label, x + label.left + LABEL_PADDING, y + labelY, label.cursor->labelColor, clip, font);
    }

    for (const auto &line : scene.gridLines) {
        int pixel;
        if (line.label.empty() || !getPixel(line.x, width, pixel)) {
            continue;
        }
        int textWidth = getTextWidth(line.label, font);
        int left = pixel - textWidth / 2;
        // not cut at the edges, and not under the label of a cursor
        bool isFree = left >= 0 && left + textWidth <= width;
        for (const auto &label : cursorLabels) {
            isFree = isFree && (left + textWidth + 4 <= label.left || left >= label.left + label.width + 4);
        }
        if (isFree) {
            drawText(line.label, x + left, y + labelY, style->color, clip, font);
        }
    }
}

} // namespace chart
} // namespace gui
} // namespace eez

#endif // EEZ_OPTION_GUI
