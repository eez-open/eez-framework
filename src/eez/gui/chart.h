/*
 * eez-framework
 *
 * MIT License
 * Copyright 2026 Envox d.o.o.
 * Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the “Software”), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:
 * The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.
 * THE SOFTWARE IS PROVIDED “AS IS”, WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
 */

#pragma once

#include <stdint.h>

#include <vector>

#include <eez/gui/gui.h>
#include <eez/gui/raster.h>

// The drawing of a chart, the same for every source of its points (the Chart
// widget): the traces, the grid and the markers, in a pixel buffer.

namespace eez {
namespace gui {
namespace chart {

// The display color with the alpha (0 .. 255) for the shapes of raster.h.
uint32_t getRasterColor(display::Color color, uint8_t alpha = 255);

// The pixels of a chart, also the target of the shapes of raster.h.
struct Canvas : raster::Target {
    display::Color *pixels;
    int w;
    int h;

    Canvas(display::Color *pixels, int w, int h);

    void blendSpan(int x, int y, int n, const uint32_t *colors) override;
    void fillRect(int x1, int y1, int x2, int y2, uint32_t color) override;

    void fill(display::Color color);
    void setPixel(int x, int y, display::Color color);
    // from y1 to y2, both included
    void drawVLine(int x, int y1, int y2, display::Color color);
};

// A point of a trace.
struct Point {
    // from x1 to x2, in pixels, 0 is the left edge of the chart
    float x1;
    float x2;
    // Of what the point covers, min NAN: no value. avg NAN: only the min and
    // the max are known. A point of a bit field has the AND of the values in
    // min and the OR in max.
    float min;
    float max;
    float avg;
    // it is one sample, not made of more of them
    bool isSample;
};

// The y of a value in pixels, 0 is the top edge of the chart: offset + scale *
// value. A value that is not finite, or a NAN scale, isn't drawn.
struct Scale {
    float offset;
    float scale;

    // min at the middle of the bottom pixel and max at the middle of the top
    // pixel of a lane, nothing is drawn if max is not more than min
    static Scale fromRange(float min, float max, int top, int height);

    float getY(float value) const {
        return offset + scale * value;
    }
};

// The points in the order of x: the average as a line and from the min to the
// max as a band in the same color. Without the average the line goes through
// the min and the max of each point, from the max to the min of one and from
// the min to the max of the next one. A line is broken where there is no value
// and between two points that don't touch, also when the next point is to the
// left (the scan mode). A point wider than a few pixels that is not a sample
// is drawn as a step. The samples have dots when they are far apart.
void drawTrace(Canvas &canvas, const std::vector<Point> &points, const Scale &scale, float lineWidth, display::Color color);

// The bit of the points of a bit field, as a digital signal in a lane: the
// level, the edges, and the whole swing where the bit changed in the point.
void drawBits(Canvas &canvas, const std::vector<Point> &points, int bit, int top, int height, display::Color color);

// The grid of an oscilloscope: dots at the fifths of a division, the edges, and
// the middle lines with ticks.
void drawGrid(Canvas &canvas, int horizontalDivisions, int verticalDivisions, display::Color color);

enum MarkerSide {
    MARKER_SIDE_LEFT,
    MARKER_SIDE_RIGHT,
    MARKER_SIDE_TOP,
    MARKER_SIDE_BOTTOM
};

// A mark at an edge of the chart: the body with the label and a tip that points
// at the position, or out of the chart when the position is out of it.
struct Marker {
    // The position in divisions from the middle, up (left and right side) or to
    // the right (top and bottom).
    Marker(MarkerSide side, float position, const char *label, font::Font &font, int w, int h, int horizontalDivisions, int verticalDivisions);

    // the shape, and the dashed line across the chart if the position is in it
    void draw(Canvas &canvas, bool line, display::Color color) const;
    // the label, on the display, with the chart at (x, y), in the current color
    void drawLabel(int x, int y) const;

private:
    MarkerSide m_side;
    const char *m_label;
    font::Font m_font;
    // the body, x1 .. x2 and y1 .. y2 inclusive
    int m_x1, m_y1, m_x2, m_y2;
    float m_polygon[2 * 5];
    // the position is in the chart, at this pixel
    bool m_inside;
    float m_linePosition;

    void drawLine(Canvas &canvas, display::Color color) const;
};

} // namespace chart
} // namespace gui
} // namespace eez
