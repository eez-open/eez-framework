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

#include <eez/core/util.h>

#include <eez/gui/chart.h>

// the grid has dots at the fifths of a division, the middle lines ticks
#define SUBDIVISIONS 5
#define TICK_LENGTH 2

// the alpha of the band from the min to the max
#define BAND_ALPHA 90

// a point that is not a sample is a step from this width, narrower ones are
// joined at their middle
#define MIN_STEP_WIDTH 4.0f

// A line that goes up and down more than this many heights of the chart (noise, a
// signal much faster than the pixels) is drawn by the pixel columns: it fills
// them, and there it looks the same as a smooth line but is drawn many times
// faster.
#define MAX_SMOOTH_HEIGHTS 6

// the samples have dots from this distance
#define MIN_DOT_DISTANCE 8.0f
#define DOT_RADIUS 2.5f
#define TWO_PI 6.2831853f

// the size of a marker without a font
#define MARKER_SIZE_WITHOUT_FONT 12

// the dashes of the line of a marker
#define DASH_ON 4
#define DASH_PERIOD 8

namespace eez {
namespace gui {
namespace chart {

// The display colors as the RGB of raster.h (0xAABBGGRR) and back. The chart
// pixels are display colors.

static inline void getRgb(display::Color color, uint32_t &r, uint32_t &g, uint32_t &b) {
#if DISPLAY_BPP == 16
    r = (color >> 8) & 0xF8;
    g = (color >> 3) & 0xFC;
    b = (color << 3) & 0xF8;
#else
    r = color & 0xFF;
    g = (color >> 8) & 0xFF;
    b = (color >> 16) & 0xFF;
#endif
}

static inline display::Color makeColor(uint32_t r, uint32_t g, uint32_t b) {
#if DISPLAY_BPP == 16
    return (display::Color)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | ((b & 0xF8) >> 3));
#else
    return (display::Color)(r | (g << 8) | (b << 16) | 0xFF000000u);
#endif
}

uint32_t getRasterColor(display::Color color, uint8_t alpha) {
    uint32_t r, g, b;
    getRgb(color, r, g, b);
    return r | (g << 8) | (b << 16) | ((uint32_t)alpha << 24);
}

// the raster color over the pixel, with its alpha
static inline display::Color blend(uint32_t color, display::Color pixel) {
    uint32_t a = color >> 24;
    if (a == 255) {
        return makeColor(color & 0xFF, (color >> 8) & 0xFF, (color >> 16) & 0xFF);
    }
    uint32_t r, g, b;
    getRgb(pixel, r, g, b);
    uint32_t na = 255 - a;
    return makeColor(
        ((color & 0xFF) * a + r * na + 127) / 255,
        (((color >> 8) & 0xFF) * a + g * na + 127) / 255,
        (((color >> 16) & 0xFF) * a + b * na + 127) / 255
    );
}

////////////////////////////////////////////////////////////////////////////////

Canvas::Canvas(display::Color *pixels_, int w_, int h_) : pixels(pixels_), w(w_), h(h_) {
    clipX1 = 0;
    clipY1 = 0;
    clipX2 = w - 1;
    clipY2 = h - 1;
}

void Canvas::blendSpan(int x, int y, int n, const uint32_t *colors) {
    display::Color *dst = pixels + y * w + x;
    for (int i = 0; i < n; i++) {
        if (colors[i] >> 24) {
            dst[i] = blend(colors[i], dst[i]);
        }
    }
}

void Canvas::fillRect(int x1, int y1, int x2, int y2, uint32_t color) {
    for (int y = y1; y <= y2; y++) {
        display::Color *dst = pixels + y * w;
        for (int x = x1; x <= x2; x++) {
            dst[x] = blend(color, dst[x]);
        }
    }
}

void Canvas::fill(display::Color color) {
    for (int i = 0; i < w * h; i++) {
        pixels[i] = color;
    }
}

void Canvas::setPixel(int x, int y, display::Color color) {
    if (x >= 0 && x < w && y >= 0 && y < h) {
        pixels[y * w + x] = color;
    }
}

void Canvas::drawVLine(int x, int y1, int y2, display::Color color) {
    if (x < 0 || x >= w) {
        return;
    }
    if (y1 < 0) {
        y1 = 0;
    }
    if (y2 > h - 1) {
        y2 = h - 1;
    }
    for (int y = y1; y <= y2; y++) {
        pixels[y * w + x] = color;
    }
}

////////////////////////////////////////////////////////////////////////////////

Scale Scale::fromRange(float min, float max, int top, int height) {
    if (!(max > min)) {
        return { 0, NAN };
    }
    float scale = -(height - 1) / (max - min);
    return { top + height - 0.5f - scale * min, scale };
}

// The pixel columns the point covers, first .. last, limited to the chart. A
// column belongs to the point that covers its middle; a narrower point has the
// one it is in.
static bool getColumns(const Point &point, int w, int &first, int &last) {
    if (!(point.x2 > 0 && point.x1 < (float)w)) {
        return false;
    }
    float x1 = point.x1 > 0 ? point.x1 : 0;
    float x2 = point.x2 < (float)w ? point.x2 : (float)w;
    first = (int)ceilf(x1 - 0.5f);
    last = (int)ceilf(x2 - 0.5f) - 1;
    if (last < first) {
        first = last = (int)((x1 + x2) / 2);
    }
    if (last > w - 1) {
        last = w - 1;
    }
    return first <= last;
}

// the two points don't touch, or the second one is to the left (the scan mode)
static bool isGap(const Point &a, const Point &b) {
    float width = a.x2 - a.x1;
    if (b.x2 - b.x1 > width) {
        width = b.x2 - b.x1;
    }
    if (width < 1.0f) {
        width = 1.0f;
    }
    return !(fabsf(b.x1 - a.x2) < width / 2);
}

static void drawBand(Canvas &canvas, const std::vector<Point> &points, const Scale &scale, float lineWidth, uint32_t color) {
    // the band of each column once: it is blended
    static const float NONE = 1e9f;
    std::vector<float> top((size_t)canvas.w, NONE);
    std::vector<float> bottom((size_t)canvas.w, -NONE);

    for (const Point &point : points) {
        int first, last;
        if (isNaN(point.min) || isNaN(point.avg) || !getColumns(point, canvas.w, first, last)) {
            continue;
        }
        float y1 = scale.getY(point.max);
        float y2 = scale.getY(point.min);
        for (int x = first; x <= last; x++) {
            if (y1 < top[x]) {
                top[x] = y1;
            }
            if (y2 > bottom[x]) {
                bottom[x] = y2;
            }
        }
    }

    for (int x = 0; x < canvas.w; x++) {
        // a band that is inside the line is not visible
        if (!(bottom[x] - top[x] > lineWidth)) {
            continue;
        }
        int y1 = top[x] > 0 ? (int)roundf(top[x]) : 0;
        int y2 = bottom[x] < (float)canvas.h ? (int)roundf(bottom[x]) - 1 : canvas.h - 1;
        if (y1 <= y2) {
            canvas.fillRect(x, y1, x, y2, color);
        }
    }
}

// how far the line goes up and down in the canvas
static float getVerticalLength(const Canvas &canvas, const std::vector<float> &line) {
    float length = 0;
    for (size_t i = 3; i < line.size(); i += 2) {
        float dy = fabsf(line[i] - line[i - 2]);
        if (!isNaN(dy)) {
            length += dy < (float)canvas.h ? dy : (float)canvas.h;
        }
    }
    return length;
}

// The line (x and y of each point, NAN: a break) as a span in each pixel column,
// from the lowest to the highest part of the line in it.
static void drawLineByColumns(Canvas &canvas, const std::vector<float> &line, float lineWidth, uint32_t color) {
    static const float NONE = 1e9f;
    std::vector<float> top((size_t)canvas.w, NONE);
    std::vector<float> bottom((size_t)canvas.w, -NONE);

    auto add = [&](int column, float y1, float y2) {
        top[column] = fminf(top[column], fminf(y1, y2));
        bottom[column] = fmaxf(bottom[column], fmaxf(y1, y2));
    };

    float halfWidth = lineWidth / 2;
    float right = (float)canvas.w;
    for (size_t i = 0; i < line.size(); i += 2) {
        float x1 = line[i];
        float y1 = line[i + 1];
        if (x1 >= 0 && x1 < right && !isNaN(y1)) {
            add((int)x1, y1, y1);
        }
        if (i == 0) {
            continue;
        }
        float x0 = line[i - 2];
        float y0 = line[i - 1];
        if (isNaN(y0) || isNaN(y1) || !(x1 > x0) || !(x1 > 0 && x0 < right)) {
            if (x1 == x0 && x1 >= 0 && x1 < right && !isNaN(y0) && !isNaN(y1)) {
                add((int)x1, y0, y1);
            }
            continue;
        }
        // the part of the line in each column it crosses, and half the line width
        // left and right of it
        float slope = (y1 - y0) / (x1 - x0);
        int first = x0 - halfWidth > 0 ? (int)(x0 - halfWidth) : 0;
        int last = x1 + halfWidth < right ? (int)ceilf(x1 + halfWidth) - 1 : canvas.w - 1;
        for (int column = first; column <= last; column++) {
            float from = fmaxf(x0, column - halfWidth);
            float to = fminf(x1, column + 1 + halfWidth);
            add(column, y0 + (from - x0) * slope, y0 + (to - x0) * slope);
        }
    }

    for (int x = 0; x < canvas.w; x++) {
        float y1 = top[x] - halfWidth;
        float y2 = bottom[x] + halfWidth;
        if (!(y2 > 0 && y1 < (float)canvas.h && y2 > y1)) {
            continue;
        }
        y1 = fmaxf(y1, 0);
        y2 = fminf(y2, (float)canvas.h);
        // the first and the last pixel in part
        int first = (int)y1;
        int last = (int)ceilf(y2) - 1;
        for (int y : { first, last }) {
            float coverage = fminf(y2, (float)(y + 1)) - fmaxf(y1, (float)y);
            uint32_t alpha = (uint32_t)(coverage * (color >> 24) + 0.5f);
            canvas.fillRect(x, y, x, y, (color & 0xFFFFFF) | (alpha << 24));
            if (first == last) {
                break;
            }
        }
        if (first + 1 <= last - 1) {
            canvas.fillRect(x, first + 1, x, last - 1, color);
        }
    }
}

void drawTrace(Canvas &canvas, const std::vector<Point> &points, const Scale &scale, float lineWidth, display::Color color) {
    if (isNaN(scale.scale) || isNaN(scale.offset)) {
        return;
    }

    drawBand(canvas, points, scale, lineWidth, getRasterColor(color, BAND_ALPHA));

    std::vector<float> line; // x, y
    line.reserve(4 * points.size());
    auto add = [&](float x, float y) {
        line.push_back(x);
        line.push_back(y);
    };

    raster::Path dots;
    const Point *previous = nullptr;
    bool up = false;
    for (const Point &point : points) {
        if (isNaN(point.min)) {
            previous = nullptr;
            continue;
        }
        if (!line.empty() && (!previous || isGap(*previous, point))) {
            add(NAN, NAN);
        }

        float x = (point.x1 + point.x2) / 2;
        float width = point.x2 - point.x1;
        if (isNaN(point.avg)) {
            // to the end where the next point starts
            float y1 = scale.getY(up ? point.min : point.max);
            float y2 = scale.getY(up ? point.max : point.min);
            add(x, y1);
            if (y1 != y2) {
                add(x, y2);
            }
            up = !up;
        } else {
            float y = scale.getY(point.avg);
            if (!point.isSample && width >= MIN_STEP_WIDTH) {
                add(point.x1, y);
                add(point.x2, y);
            } else {
                add(x, y);
            }
            if (point.isSample && width >= MIN_DOT_DISTANCE) {
                dots.moveTo(x + DOT_RADIUS, y);
                dots.arc(x, y, DOT_RADIUS, DOT_RADIUS, 0, TWO_PI);
                dots.close();
            }
        }
        previous = &point;
    }

    uint32_t rasterColor = getRasterColor(color);
    if (getVerticalLength(canvas, line) > (float)MAX_SMOOTH_HEIGHTS * canvas.h) {
        drawLineByColumns(canvas, line, lineWidth, rasterColor);
    } else {
        raster::strokePolyline(canvas, line.data(), line.size() / 2, lineWidth, rasterColor);
    }
    if (!dots.isEmpty()) {
        raster::fillPath(canvas, dots, rasterColor);
    }
}

////////////////////////////////////////////////////////////////////////////////

void drawBits(Canvas &canvas, const std::vector<Point> &points, int bit, int top, int height, display::Color color) {
    enum Level : uint8_t {
        LEVEL_NONE = 0,
        LEVEL_LOW = 1,
        LEVEL_HIGH = 2,
        LEVEL_CHANGED = 3
    };

    // both levels in a column: the bit changed in it
    std::vector<uint8_t> levels((size_t)canvas.w, LEVEL_NONE);
    for (const Point &point : points) {
        int first, last;
        if (isNaN(point.min) || !getColumns(point, canvas.w, first, last)) {
            continue;
        }
        uint8_t level = 0;
        if (!(((uint32_t)point.min >> bit) & 1)) {
            level |= LEVEL_LOW;
        }
        if (((uint32_t)point.max >> bit) & 1) {
            level |= LEVEL_HIGH;
        }
        for (int x = first; x <= last; x++) {
            levels[x] |= level;
        }
    }

    int margin = height >= 5 ? height / 5 : 0;
    int yHigh = top + margin;
    int yLow = top + height - 1 - margin;

    for (int x = 0; x < canvas.w; x++) {
        uint8_t level = levels[x];
        if (level == LEVEL_NONE) {
            continue;
        }
        uint8_t previous = x > 0 ? levels[x - 1] : (uint8_t)LEVEL_NONE;
        bool edge = (previous == LEVEL_LOW || previous == LEVEL_HIGH) && previous != level;
        if (level == LEVEL_CHANGED || edge) {
            canvas.drawVLine(x, yHigh, yLow, color);
        } else {
            canvas.setPixel(x, level == LEVEL_HIGH ? yHigh : yLow, color);
        }
    }
}

////////////////////////////////////////////////////////////////////////////////

// Pixel position k of n equal parts of the length (0 .. length - 1), the grid
// lines are at these.
static int getGridPosition(int k, int n, int length) {
    return (int)roundf((float)k * (length - 1) / n);
}

void drawGrid(Canvas &canvas, int hdiv, int vdiv, display::Color color) {
    int w = canvas.w;
    int h = canvas.h;

    // the dots of the grid lines at the fifths of a division of the other
    // direction, the edges are solid lines
    for (int k = 0; k <= hdiv; k++) {
        int x = getGridPosition(k, hdiv, w);
        if (k == 0 || k == hdiv) {
            for (int y = 0; y < h; y++) {
                canvas.setPixel(x, y, color);
            }
        } else {
            for (int j = 0; j <= vdiv * SUBDIVISIONS; j++) {
                canvas.setPixel(x, getGridPosition(j, vdiv * SUBDIVISIONS, h), color);
            }
        }
    }

    for (int k = 0; k <= vdiv; k++) {
        int y = getGridPosition(k, vdiv, h);
        if (k == 0 || k == vdiv) {
            for (int x = 0; x < w; x++) {
                canvas.setPixel(x, y, color);
            }
        } else {
            for (int j = 0; j <= hdiv * SUBDIVISIONS; j++) {
                canvas.setPixel(getGridPosition(j, hdiv * SUBDIVISIONS, w), y, color);
            }
        }
    }

    // the middle lines with the ticks at the fifths of a division
    if (hdiv % 2 == 0) {
        int x = getGridPosition(hdiv / 2, hdiv, w);
        for (int j = 0; j <= vdiv * SUBDIVISIONS; j++) {
            int y = getGridPosition(j, vdiv * SUBDIVISIONS, h);
            for (int d = -TICK_LENGTH; d <= TICK_LENGTH; d++) {
                canvas.setPixel(x + d, y, color);
            }
        }
    }

    if (vdiv % 2 == 0) {
        int y = getGridPosition(vdiv / 2, vdiv, h);
        for (int j = 0; j <= hdiv * SUBDIVISIONS; j++) {
            int x = getGridPosition(j, hdiv * SUBDIVISIONS, w);
            for (int d = -TICK_LENGTH; d <= TICK_LENGTH; d++) {
                canvas.setPixel(x, y + d, color);
            }
        }
    }
}

////////////////////////////////////////////////////////////////////////////////

Marker::Marker(MarkerSide side, float position, const char *label, font::Font &font, int w, int h, int hdiv, int vdiv)
    : m_side(side), m_label(label), m_font(font)
{
    // the body: the label in the font, at least a square
    int mw, mh;
    if (!font) {
        mw = MARKER_SIZE_WITHOUT_FONT;
        mh = MARKER_SIZE_WITHOUT_FONT;
    } else {
        mh = font.getHeight() + 2;
        mw = (label && *label ? display::measureStr(label, -1, font) : 0) + 4;
        if (mw < mh) {
            mw = mh;
        }
    }

    int t = mh / 2;
    float *p = m_polygon;

    if (side == MARKER_SIDE_LEFT || side == MARKER_SIDE_RIGHT) {
        bool left = side == MARKER_SIDE_LEFT;
        float yc = h * 0.5f - position * h / vdiv;
        int x0 = left ? 0 : w - mw;
        int ex = left ? 0 : w;

        m_inside = yc >= 0 && yc <= h;
        m_linePosition = yc;

        if (m_inside) {
            int y0 = (int)roundf(yc - mh * 0.5f);
            if (y0 < 0) {
                y0 = 0;
            } else if (y0 > h - mh) {
                y0 = h - mh;
            }
            float tipX = left ? (float)(mw + t) : (float)(w - mw - t);
            float bx = left ? (float)mw : (float)(w - mw);
            float tipY = yc < y0 ? (float)y0 : yc > y0 + mh ? (float)(y0 + mh) : yc;
            p[0] = (float)ex; p[1] = (float)y0;
            p[2] = bx; p[3] = (float)y0;
            p[4] = tipX; p[5] = tipY;
            p[6] = bx; p[7] = (float)(y0 + mh);
            p[8] = (float)ex; p[9] = (float)(y0 + mh);
            m_y1 = y0;
        } else {
            // an arrow up or down at the edge
            bool above = yc < 0;
            int y0 = above ? t : h - t - mh;
            float tipY = above ? 0.0f : (float)h;
            float by = above ? (float)y0 : (float)(y0 + mh);
            float oy = above ? (float)(y0 + mh) : (float)y0;
            p[0] = (float)x0; p[1] = by;
            p[2] = x0 + mw * 0.5f; p[3] = tipY;
            p[4] = (float)(x0 + mw); p[5] = by;
            p[6] = (float)(x0 + mw); p[7] = oy;
            p[8] = (float)x0; p[9] = oy;
            m_y1 = y0;
        }
        m_x1 = x0;
    } else {
        bool top = side == MARKER_SIDE_TOP;
        float xc = w * 0.5f + position * w / hdiv;
        int y0 = top ? 0 : h - mh;
        int ey = top ? 0 : h;

        m_inside = xc >= 0 && xc <= w;
        m_linePosition = xc;

        if (m_inside) {
            int x0 = (int)roundf(xc - mw * 0.5f);
            if (x0 < 0) {
                x0 = 0;
            } else if (x0 > w - mw) {
                x0 = w - mw;
            }
            float tipY = top ? (float)(mh + t) : (float)(h - mh - t);
            float by = top ? (float)mh : (float)(h - mh);
            float tipX = xc < x0 ? (float)x0 : xc > x0 + mw ? (float)(x0 + mw) : xc;
            p[0] = (float)x0; p[1] = (float)ey;
            p[2] = (float)(x0 + mw); p[3] = (float)ey;
            p[4] = (float)(x0 + mw); p[5] = by;
            p[6] = tipX; p[7] = tipY;
            p[8] = (float)x0; p[9] = by;
            m_x1 = x0;
        } else {
            // an arrow to the left or to the right at the edge
            bool before = xc < 0;
            int x0 = before ? t : w - t - mw;
            float tipX = before ? 0.0f : (float)w;
            float bx = before ? (float)x0 : (float)(x0 + mw);
            float ox = before ? (float)(x0 + mw) : (float)x0;
            p[0] = bx; p[1] = (float)y0;
            p[2] = ox; p[3] = (float)y0;
            p[4] = ox; p[5] = (float)(y0 + mh);
            p[6] = bx; p[7] = (float)(y0 + mh);
            p[8] = tipX; p[9] = y0 + mh * 0.5f;
            m_x1 = x0;
        }
        m_y1 = y0;
    }

    m_x2 = m_x1 + mw - 1;
    m_y2 = m_y1 + mh - 1;
}

void Marker::draw(Canvas &canvas, bool line, display::Color color) const {
    if (line && m_inside) {
        drawLine(canvas, color);
    }

    raster::Path path;
    path.moveTo(m_polygon[0], m_polygon[1]);
    for (int i = 1; i < 5; i++) {
        path.lineTo(m_polygon[2 * i], m_polygon[2 * i + 1]);
    }
    path.close();
    raster::fillPath(canvas, path, getRasterColor(color));
}

void Marker::drawLine(Canvas &canvas, display::Color color) const {
    int p = (int)floorf(m_linePosition);
    if (m_side == MARKER_SIDE_LEFT || m_side == MARKER_SIDE_RIGHT) {
        if (p >= canvas.h) {
            p = canvas.h - 1;
        }
        for (int x = 0; x < canvas.w; x++) {
            if (x % DASH_PERIOD < DASH_ON) {
                canvas.setPixel(x, p, color);
            }
        }
    } else {
        if (p >= canvas.w) {
            p = canvas.w - 1;
        }
        for (int y = 0; y < canvas.h; y++) {
            if (y % DASH_PERIOD < DASH_ON) {
                canvas.setPixel(p, y, color);
            }
        }
    }
}

void Marker::drawLabel(int x, int y) const {
    if (!m_font || !m_label || !*m_label) {
        return;
    }
    // (the functions of display take a font that is not const)
    font::Font font = m_font;
    int textWidth = display::measureStr(m_label, -1, font);
    display::drawStr(
        m_label, -1,
        x + m_x1 + (m_x2 - m_x1 + 1 - textWidth) / 2,
        y + m_y1 + (m_y2 - m_y1 + 1 - font.getHeight()) / 2,
        x + m_x1, y + m_y1, x + m_x2, y + m_y2,
        font, -1
    );
}

} // namespace chart
} // namespace gui
} // namespace eez

#endif // EEZ_OPTION_GUI
