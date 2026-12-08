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
#include <string.h>

#include <eez/core/alloc.h>
#include <eez/core/util.h>

#include <eez/gui/gui.h>
#include <eez/gui/raster.h>
#include <eez/gui/widgets/scope_chart.h>

#include <eez/flow/expression.h>
#include <eez/flow/hooks.h>
#include <eez/flow/components/scope_chart_widget.h>

// the most points of a trace (BB3_TRACE_MAX_POINTS of the BB3 module protocol)
#define MAX_POINTS 2048

// 1/1000 of a division (BB3_TRACE_UNITS_PER_DIVISION)
#define UNITS_PER_DIVISION 1000.0f

// the graticule has dots at the fifths of a division, the middle lines ticks
#define SUBDIVISIONS 5
#define TICK_LENGTH 2

#define TRACE_LINE_WIDTH 1.5f

// the size of a marker without a font
#define MARKER_SIZE_WITHOUT_FONT 12

// the dashes of the line of a marker
#define DASH_ON 4
#define DASH_PERIOD 8

namespace eez {
namespace gui {

////////////////////////////////////////////////////////////////////////////////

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

static uint32_t getRasterColor(display::Color color) {
#if DISPLAY_BPP == 16
    uint32_t r, g, b;
    getRgb(color, r, g, b);
    return r | (g << 8) | (b << 16) | 0xFF000000u;
#else
    return color;
#endif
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

// The chart pixels, see ScopeChartWidgetState::buffer, also the target of
// the antialiased drawing of the traces and the markers.
struct ScopeChartCanvas : raster::Target {
    display::Color *pixels;
    int w;
    int h;

    ScopeChartCanvas(display::Color *pixels_, int w_, int h_) : pixels(pixels_), w(w_), h(h_) {
        clipX1 = 0;
        clipY1 = 0;
        clipX2 = w - 1;
        clipY2 = h - 1;
    }

    void blendSpan(int x, int y, int n, const uint32_t *colors) override {
        display::Color *dst = pixels + y * w + x;
        for (int i = 0; i < n; i++) {
            if (colors[i] >> 24) {
                dst[i] = blend(colors[i], dst[i]);
            }
        }
    }

    void fillRect(int x1, int y1, int x2, int y2, uint32_t color) override {
        for (int y = y1; y <= y2; y++) {
            display::Color *dst = pixels + y * w;
            for (int x = x1; x <= x2; x++) {
                dst[x] = blend(color, dst[x]);
            }
        }
    }

    void fill(display::Color color) {
        for (int i = 0; i < w * h; i++) {
            pixels[i] = color;
        }
    }

    void setPixel(int x, int y, display::Color color) {
        if (x >= 0 && x < w && y >= 0 && y < h) {
            pixels[y * w + x] = color;
        }
    }
};

////////////////////////////////////////////////////////////////////////////////

static flow::ScopeChartWidgetComponent *getComponent(const WidgetCursor &widgetCursor, const ScopeChartWidget *widget) {
    if (!widgetCursor.flowState) {
        return nullptr;
    }
    return (flow::ScopeChartWidgetComponent *)widgetCursor.flowState->flow->components[widget->componentIndex];
}

// as the module field id of the other hooks: slot of the module (assets
// reserved) and field index
static uint32_t getModuleFieldId(const WidgetCursor &widgetCursor, uint16_t fieldIndex) {
    uint16_t slotIndex = (uint16_t)widgetCursor.flowState->assets->reserved;
    return ((uint32_t)slotIndex << 16) | fieldIndex;
}

static int getHorizontalDivisions(const ScopeChartWidget *widget) {
    return widget->horizontalDivisions > 0 ? widget->horizontalDivisions : 10;
}

static int getVerticalDivisions(const ScopeChartWidget *widget) {
    return widget->verticalDivisions > 0 ? widget->verticalDivisions : 8;
}

// the expression is only a constant: [PUSH_CONSTANT index] [END]
static bool isConstantExpression(const uint8_t *instructions) {
    uint16_t instruction = instructions[0] + (instructions[1] << 8);
    uint16_t nextInstruction = instructions[2] + (instructions[3] << 8);
    return
        (instruction & EXPR_EVAL_INSTRUCTION_TYPE_MASK) == EXPR_EVAL_INSTRUCTION_TYPE_PUSH_CONSTANT &&
        nextInstruction == EXPR_EVAL_INSTRUCTION_TYPE_END;
}

// NaN never compares equal: it would be taken as a change in every frame
static bool isSameFloat(float a, float b) {
    return a == b || (isNaN(a) && isNaN(b));
}

////////////////////////////////////////////////////////////////////////////////

// Pixel position k of n equal parts of the length (0 .. length - 1), the grid
// lines are at these.
static int getGridPosition(int k, int n, int length) {
    return (int)roundf((float)k * (length - 1) / n);
}

static void drawGraticule(ScopeChartCanvas &canvas, int hdiv, int vdiv, display::Color color) {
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

// The line through the points of the trace: for each point from its max to
// its min, or from the min to the max, in turn, so the next point is joined
// to the end where the line is. A point without a value breaks the line.
// xy has room for 4 * numPoints floats.
static void drawTrace(ScopeChartCanvas &canvas, const int16_t *points, int numPoints, int vdiv, float *xy, uint32_t color) {
    if (numPoints <= 0) {
        return;
    }

    float xScale = numPoints > 1 ? (float)(canvas.w - 1) / (numPoints - 1) : 0;
    float x0 = numPoints > 1 ? 0.5f : canvas.w * 0.5f;
    float yMiddle = canvas.h * 0.5f;
    float yScale = canvas.h / (vdiv * UNITS_PER_DIVISION);

    int n = 0;
    for (int i = 0; i < numPoints; i++) {
        int16_t min = points[2 * i];
        int16_t max = points[2 * i + 1];
        if (min > max) {
            if (n > 0 && !isNaN(xy[2 * n - 2])) {
                xy[2 * n] = NAN;
                xy[2 * n + 1] = NAN;
                n++;
            }
            continue;
        }

        float x = x0 + i * xScale;
        float yMin = yMiddle - min * yScale;
        float yMax = yMiddle - max * yScale;

        if (min == max) {
            xy[2 * n] = x;
            xy[2 * n + 1] = yMin;
            n++;
        } else {
            float y1 = i % 2 == 0 ? yMax : yMin;
            float y2 = i % 2 == 0 ? yMin : yMax;
            xy[2 * n] = x;
            xy[2 * n + 1] = y1;
            xy[2 * n + 2] = x;
            xy[2 * n + 3] = y2;
            n += 2;
        }
    }

    raster::strokePolyline(canvas, xy, n, TRACE_LINE_WIDTH, color);
}

////////////////////////////////////////////////////////////////////////////////

// Where a marker is drawn: the body with the label and the shape around it
// (the body and the tip that points at the position, or out of the chart
// when the position is out of it).
struct MarkerShape {
    // the body, x1 .. x2 and y1 .. y2 inclusive
    int x1, y1, x2, y2;
    float polygon[2 * 6];
    int numPoints;
    // the position is in the chart: the line of the marker is drawn at it
    bool inside;
    float linePosition;
};

static void getMarkerShape(int side, float position, int w, int h, int hdiv, int vdiv, int mw, int mh, MarkerShape &shape) {
    int t = mh / 2;
    float p[12];
    int n;

    if (side == SCOPE_CHART_MARKER_SIDE_LEFT || side == SCOPE_CHART_MARKER_SIDE_RIGHT) {
        bool left = side == SCOPE_CHART_MARKER_SIDE_LEFT;
        float yc = h * 0.5f - position * h / vdiv;
        int x0 = left ? 0 : w - mw;
        int ex = left ? 0 : w;

        shape.inside = yc >= 0 && yc <= h;
        shape.linePosition = yc;

        if (shape.inside) {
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
            n = 5;
            shape.y1 = y0;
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
            n = 5;
            shape.y1 = y0;
        }
        shape.x1 = x0;
    } else {
        bool top = side == SCOPE_CHART_MARKER_SIDE_TOP;
        float xc = w * 0.5f + position * w / hdiv;
        int y0 = top ? 0 : h - mh;
        int ey = top ? 0 : h;

        shape.inside = xc >= 0 && xc <= w;
        shape.linePosition = xc;

        if (shape.inside) {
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
            n = 5;
            shape.x1 = x0;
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
            n = 5;
            shape.x1 = x0;
        }
        shape.y1 = y0;
    }

    shape.x2 = shape.x1 + mw - 1;
    shape.y2 = shape.y1 + mh - 1;
    memcpy(shape.polygon, p, sizeof(float) * 2 * n);
    shape.numPoints = n;
}

// the size of the marker body: the label in the font, at least a square
static void getMarkerSize(const char *label, font::Font &font, int &mw, int &mh) {
    if (!font) {
        mw = MARKER_SIZE_WITHOUT_FONT;
        mh = MARKER_SIZE_WITHOUT_FONT;
        return;
    }
    mh = font.getHeight() + 2;
    mw = (label && *label ? display::measureStr(label, -1, font) : 0) + 4;
    if (mw < mh) {
        mw = mh;
    }
}

static void drawMarkerLine(ScopeChartCanvas &canvas, int side, float position, display::Color color) {
    int p = (int)floorf(position);
    if (side == SCOPE_CHART_MARKER_SIDE_LEFT || side == SCOPE_CHART_MARKER_SIDE_RIGHT) {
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

////////////////////////////////////////////////////////////////////////////////

ScopeChartWidgetState::~ScopeChartWidgetState() {
    eez::free(buffer);
}

bool ScopeChartWidgetState::updateState() {
    WIDGET_STATE_START(ScopeChartWidget);

    // new widget or a new size
    if (!hasPreviousState) {
        redrawAll = true;
    }

    WIDGET_STATE(flags.active, g_isActiveWidget);

    auto component = getComponent(widgetCursor, widget);

    uint8_t newNumTraces = 0;
    uint8_t newNumMarkers = 0;
    if (component) {
        newNumTraces = component->traces.count > SCOPE_CHART_MAX_TRACES ? SCOPE_CHART_MAX_TRACES : (uint8_t)component->traces.count;
        newNumMarkers = component->markers.count > SCOPE_CHART_MAX_MARKERS ? SCOPE_CHART_MAX_MARKERS : (uint8_t)component->markers.count;
    }
    if (!hasPreviousState || newNumTraces != numTraces || newNumMarkers != numMarkers) {
        numTraces = newNumTraces;
        numMarkers = newNumMarkers;
        redrawAll = true;
        hasPreviousState = false;
    }

    // The expressions are evaluated in every frame (what they depend on is
    // not known), except an expression that is only a constant (evaluated for
    // a new state or after a change) and the position of a hidden marker.
    Value value;

    for (uint8_t i = 0; i < numTraces; i++) {
        auto trace = component->traces[i];

        bool visible = traceVisible[i];
        if (!hasPreviousState || !isConstantExpression(trace->visible)) {
            visible = true;
            if (flow::evalExpression(widgetCursor.flowState, widget->componentIndex, trace->visible, value, flow::FlowError::Plain("Failed to evaluate trace visible in ScopeChart widget"), nullptr, widgetCursor.iterators)) {
                visible = value.toBool(nullptr);
            }
        }

        // the capture of the shown trace, a new one draws the chart again
        uint32_t capture = 0;
        uint16_t numPoints = 0;
        if (visible && flow::getModuleTraceHook) {
            if (!flow::getModuleTraceHook(getModuleFieldId(widgetCursor, trace->fieldIndex), nullptr, 0, numPoints, capture)) {
                numPoints = 0;
                capture = 0;
            }
        }

        if (!hasPreviousState || visible != traceVisible[i] || capture != traceCapture[i] || numPoints != traceNumPoints[i]) {
            traceVisible[i] = visible;
            traceCapture[i] = capture;
            traceNumPoints[i] = numPoints;
            redrawAll = true;
            hasPreviousState = false;
        }
    }

    for (uint8_t i = 0; i < numMarkers; i++) {
        auto marker = component->markers[i];

        bool visible = markerVisible[i];
        if (!hasPreviousState || !isConstantExpression(marker->visible)) {
            visible = true;
            if (flow::evalExpression(widgetCursor.flowState, widget->componentIndex, marker->visible, value, flow::FlowError::Plain("Failed to evaluate marker visible in ScopeChart widget"), nullptr, widgetCursor.iterators)) {
                visible = value.toBool(nullptr);
            }
        }

        bool changed = !hasPreviousState || visible != markerVisible[i];

        float position = markerPosition[i];
        if (visible && (changed || !isConstantExpression(marker->position))) {
            position = 0;
            if (flow::evalExpression(widgetCursor.flowState, widget->componentIndex, marker->position, value, flow::FlowError::Plain("Failed to evaluate marker position in ScopeChart widget"), nullptr, widgetCursor.iterators)) {
                position = value.toFloat(nullptr);
            }
        }

        if (changed || !isSameFloat(position, markerPosition[i])) {
            markerVisible[i] = visible;
            markerPosition[i] = position;
            redrawAll = true;
            hasPreviousState = false;
        }
    }

    WIDGET_STATE_END()
}

void ScopeChartWidgetState::render() {
    const WidgetCursor &widgetCursor = g_widgetCursor;
    auto widget = (const ScopeChartWidget *)widgetCursor.widget;
    const Style *style = getStyle(widget->style);

    int w = widgetCursor.w;
    int h = widgetCursor.h;
    if (w <= 0 || h <= 0) {
        return;
    }

    // pixels, then the points of a trace and the line through them
    size_t pixelsSize = (size_t)w * h * sizeof(display::Color);
    size_t pointsSize = 2 * MAX_POINTS * sizeof(int16_t);
    if (!buffer || bufferWidth != w || bufferHeight != h) {
        eez::free(buffer);
        buffer = eez::alloc(pixelsSize + pointsSize + 4 * MAX_POINTS * sizeof(float), 0x5c0e7c4a);
        if (!buffer) {
            bufferWidth = 0;
            bufferHeight = 0;
            return;
        }
        bufferWidth = w;
        bufferHeight = h;
        redrawAll = true;
    }

    ScopeChartCanvas canvas((display::Color *)buffer, w, h);
    int16_t *points = (int16_t *)((uint8_t *)buffer + pixelsSize);
    float *xy = (float *)((uint8_t *)buffer + pixelsSize + pointsSize);

    int hdiv = getHorizontalDivisions(widget);
    int vdiv = getVerticalDivisions(widget);

    auto component = getComponent(widgetCursor, widget);
    font::Font font = styleGetFont(style);

    if (redrawAll) {
        // buffer could be still in use by the previous drawBitmap
        display::startPixelsDraw();

        canvas.fill(display::getColorFromIndex(style->backgroundColor));
        drawGraticule(canvas, hdiv, vdiv, display::getColorFromIndex(style->borderColor));

        if (component && flow::getModuleTraceHook) {
            for (uint8_t i = 0; i < numTraces; i++) {
                if (!traceVisible[i]) {
                    continue;
                }
                auto trace = component->traces[i];
                uint16_t numPoints;
                uint32_t capture;
                if (!flow::getModuleTraceHook(getModuleFieldId(widgetCursor, trace->fieldIndex), points, MAX_POINTS, numPoints, capture)) {
                    continue;
                }
                if (numPoints > MAX_POINTS) {
                    numPoints = MAX_POINTS;
                }
                drawTrace(canvas, points, numPoints, vdiv, xy, getRasterColor(display::getColorFromIndex(trace->color)));
            }
        }

        if (component) {
            for (uint8_t i = 0; i < numMarkers; i++) {
                if (!markerVisible[i]) {
                    continue;
                }
                auto marker = component->markers[i];
                const char *label = marker->label;
                int mw, mh;
                getMarkerSize(label, font, mw, mh);
                MarkerShape shape;
                getMarkerShape(marker->side, markerPosition[i], w, h, hdiv, vdiv, mw, mh, shape);

                display::Color color = display::getColorFromIndex(marker->color);
                if ((marker->flags & SCOPE_CHART_MARKER_FLAG_LINE) && shape.inside) {
                    drawMarkerLine(canvas, marker->side, shape.linePosition, color);
                }

                raster::Path path;
                for (int j = 0; j < shape.numPoints; j++) {
                    if (j == 0) {
                        path.moveTo(shape.polygon[0], shape.polygon[1]);
                    } else {
                        path.lineTo(shape.polygon[2 * j], shape.polygon[2 * j + 1]);
                    }
                }
                path.close();
                raster::fillPath(canvas, path, getRasterColor(color));
            }
        }

        redrawAll = false;
    }

    Image image;
    image.width = w;
    image.height = h;
    image.bpp = DISPLAY_BPP;
    image.lineOffset = 0;
    image.pixels = (uint8_t *)buffer;
    display::drawBitmap(&image, widgetCursor.x, widgetCursor.y);

    // the labels of the markers, in the background color of the chart
    if (component && font) {
        display::setColor(style->backgroundColor);
        for (uint8_t i = 0; i < numMarkers; i++) {
            if (!markerVisible[i]) {
                continue;
            }
            auto marker = component->markers[i];
            const char *label = marker->label;
            if (!label || !*label) {
                continue;
            }
            int mw, mh;
            getMarkerSize(label, font, mw, mh);
            MarkerShape shape;
            getMarkerShape(marker->side, markerPosition[i], w, h, hdiv, vdiv, mw, mh, shape);

            int textWidth = display::measureStr(label, -1, font);
            int x = widgetCursor.x + shape.x1 + (mw - textWidth) / 2;
            int y = widgetCursor.y + shape.y1 + (mh - font.getHeight()) / 2;
            display::drawStr(
                label, -1, x, y,
                widgetCursor.x + shape.x1, widgetCursor.y + shape.y1,
                widgetCursor.x + shape.x2, widgetCursor.y + shape.y2,
                font, -1
            );
        }
    }
}

} // namespace gui
} // namespace eez

#endif // EEZ_OPTION_GUI
