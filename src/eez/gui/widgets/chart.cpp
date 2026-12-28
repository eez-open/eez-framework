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
#include <stddef.h>

#include <vector>

#include <eez/core/alloc.h>
#include <eez/core/util.h>

#include <eez/gui/gui.h>
#include <eez/gui/chart.h>
#include <eez/gui/widgets/chart.h>

#include <eez/flow/expression.h>
#include <eez/flow/hooks.h>
#include <eez/flow/components/chart_widget.h>

// the most points of a trace (BB3_TRACE_MAX_POINTS of the BB3 module protocol)
#define MAX_TRACE_POINTS 2048

// a point of a trace is in 1/1000 of a division (BB3_TRACE_UNITS_PER_DIVISION)
#define TRACE_UNITS_PER_DIVISION 1000.0f

#define LINE_WIDTH 1.5f

// the scan mode: empty columns after the cursor
#define BLANK_COLUMNS_AFTER_CURSOR 10

// Two fingers that move less, in pixels, don't zoom.
#define PINCH_THRESHOLD 8
// Fingers that are nearer to each other are taken as so far, in pixels: a small
// move there would be a big zoom.
#define MIN_PINCH_DISTANCE 40.0f

namespace eez {
namespace gui {

static_assert(
    (int)chart::MARKER_SIDE_LEFT == CHART_MARKER_SIDE_LEFT &&
    (int)chart::MARKER_SIDE_RIGHT == CHART_MARKER_SIDE_RIGHT &&
    (int)chart::MARKER_SIDE_TOP == CHART_MARKER_SIDE_TOP &&
    (int)chart::MARKER_SIDE_BOTTOM == CHART_MARKER_SIDE_BOTTOM,
    "the sides of the markers in the assets and in chart.h"
);

static flow::ChartWidgetComponent *getComponent(const WidgetCursor &widgetCursor, const ChartWidget *widget) {
    if (!widgetCursor.flowState) {
        return nullptr;
    }
    return (flow::ChartWidgetComponent *)widgetCursor.flowState->flow->components[widget->componentIndex];
}

// as DibModule.field: slot of the module (assets reserved) and field index
static uint32_t getModuleFieldId(const WidgetCursor &widgetCursor, uint16_t fieldIndex) {
    uint16_t slotIndex = (uint16_t)widgetCursor.flowState->assets->reserved;
    return ((uint32_t)slotIndex << 16) | fieldIndex;
}

static bool isFieldTrace(const flow::ChartTrace *trace) {
    return trace->type == CHART_TRACE_TYPE_FIELD;
}

static bool isBitTrace(const flow::ChartTrace *trace) {
    return isFieldTrace(trace) && trace->bit >= 0 && trace->bit <= 7;
}

// NaN never compares equal: it would be taken as a change in every frame
static bool isSameFloat(float a, float b) {
    return a == b || (isNaN(a) && isNaN(b));
}

// the expression is only a constant: [PUSH_CONSTANT index] [END]
static bool isConstantExpression(const uint8_t *instructions) {
    uint16_t instruction = instructions[0] + (instructions[1] << 8);
    uint16_t nextInstruction = instructions[2] + (instructions[3] << 8);
    return
        (instruction & EXPR_EVAL_INSTRUCTION_TYPE_MASK) == EXPR_EVAL_INSTRUCTION_TYPE_PUSH_CONSTANT &&
        nextInstruction == EXPR_EVAL_INSTRUCTION_TYPE_END;
}

// The expressions of the traces and the markers. They are evaluated in every
// frame (what they depend on is not known), except an expression that is only a
// constant, if the value before is good (hasValue).
struct Evaluator {
    const WidgetCursor &widgetCursor;
    const ChartWidget *widget;

    bool evaluate(const uint8_t *expression, const char *errorMessage, Value &value) {
        return flow::evalExpression(
            widgetCursor.flowState, widget->componentIndex, expression, value,
            flow::FlowError::Plain(errorMessage), nullptr, widgetCursor.iterators
        );
    }

    bool getBool(const uint8_t *expression, bool hasValue, bool oldValue, const char *errorMessage) {
        if (hasValue && isConstantExpression(expression)) {
            return oldValue;
        }
        Value value;
        return evaluate(expression, errorMessage, value) ? value.toBool(nullptr) : true;
    }

    float getFloat(const uint8_t *expression, bool hasValue, float oldValue, float defaultValue, const char *errorMessage) {
        if (hasValue && isConstantExpression(expression)) {
            return oldValue;
        }
        Value value;
        return evaluate(expression, errorMessage, value) ? value.toFloat(nullptr) : defaultValue;
    }
};

////////////////////////////////////////////////////////////////////////////////

ChartWidgetState::~ChartWidgetState() {
    eez::free(buffer);
}

bool ChartWidgetState::updateState() {
    WIDGET_STATE_START(ChartWidget);

    WIDGET_STATE(flags.active, g_isActiveWidget);

    chart::Source *newSource = nullptr;
    uint32_t newRevision = 0;
    if (widget->axis == CHART_AXIS_SOURCE) {
        Value value = get(widgetCursor, widget->data);
        if (value.getType() == VALUE_TYPE_POINTER) {
            newSource = (chart::Source *)value.getVoidPointer();
        }
        if (newSource && widgetCursor.w > 0 && widgetCursor.h > 0) {
            newSource->getScene(widgetCursor.w, widgetCursor.h, newRevision);
        }
    }
    WIDGET_STATE(source, newSource);
    WIDGET_STATE(revision, newRevision);

    uint8_t newMode = widget->axis == CHART_AXIS_TIME && get(widgetCursor, widget->mode).toInt32() == CHART_MODE_SCAN ?
        CHART_MODE_SCAN : CHART_MODE_SCROLL;
    WIDGET_STATE(mode, newMode);

    auto component = getComponent(widgetCursor, widget);

    uint8_t newNumTraces = 0;
    uint8_t newNumMarkers = 0;
    if (component) {
        newNumTraces = component->traces.count > CHART_MAX_TRACES ? CHART_MAX_TRACES : (uint8_t)component->traces.count;
        newNumMarkers = component->markers.count > CHART_MAX_MARKERS ? CHART_MAX_MARKERS : (uint8_t)component->markers.count;
    }
    WIDGET_STATE(numTraces, newNumTraces);
    WIDGET_STATE(numMarkers, newNumMarkers);

    Evaluator evaluator = { widgetCursor, widget };

    // the newest value all the visible traces have
    uint32_t newPosition = 0;
    float newPeriod = 0;
    bool hasPosition = false;

    for (uint8_t i = 0; i < numTraces; i++) {
        auto trace = component->traces[i];
        Trace &state = traces[i];
        Trace newState = state;

        newState.visible = evaluator.getBool(trace->visible, hasPreviousState, state.visible, "Failed to evaluate trace visible in Chart widget");
        bool hasValue = hasPreviousState && newState.visible == state.visible;

        if (isFieldTrace(trace)) {
            newState.capture = 0;
            newState.numPoints = 0;
            if (isBitTrace(trace)) {
                newState.min = 0;
                newState.max = 0;
            } else if (newState.visible) {
                // the range of a hidden trace is evaluated when it is visible
                newState.min = evaluator.getFloat(trace->min, hasValue, state.min, 0, "Failed to evaluate trace min in Chart widget");
                newState.max = evaluator.getFloat(trace->max, hasValue, state.max, 1.0f, "Failed to evaluate trace max in Chart widget");
            }

            uint32_t tracePosition;
            float tracePeriod;
            if (
                newState.visible && flow::getModuleFieldYtHistoryHook &&
                flow::getModuleFieldYtHistoryHook(getModuleFieldId(widgetCursor, trace->fieldIndex), flow::YT_HISTORY_NEWEST, nullptr, 0, tracePosition, tracePeriod)
            ) {
                if (!hasPosition || tracePosition < newPosition) {
                    newPosition = tracePosition;
                }
                if (!hasPosition) {
                    newPeriod = tracePeriod;
                }
                hasPosition = true;
            }
        } else {
            newState.min = 0;
            newState.max = 0;
            if (
                !newState.visible || !flow::getModuleTraceHook ||
                !flow::getModuleTraceHook(getModuleFieldId(widgetCursor, trace->fieldIndex), nullptr, 0, newState.numPoints, newState.capture)
            ) {
                newState.numPoints = 0;
                newState.capture = 0;
            }
        }

        if (
            !hasPreviousState || newState.visible != state.visible ||
            !isSameFloat(newState.min, state.min) || !isSameFloat(newState.max, state.max) ||
            newState.capture != state.capture || newState.numPoints != state.numPoints
        ) {
            state = newState;
            hasPreviousState = false;
        }
    }

    for (uint8_t i = 0; i < numMarkers; i++) {
        auto marker = component->markers[i];
        Marker &state = markers[i];
        Marker newState = state;

        newState.visible = evaluator.getBool(marker->visible, hasPreviousState, state.visible, "Failed to evaluate marker visible in Chart widget");
        if (newState.visible) {
            bool hasValue = hasPreviousState && newState.visible == state.visible;
            newState.position = evaluator.getFloat(marker->position, hasValue, state.position, 0, "Failed to evaluate marker position in Chart widget");
        }

        if (!hasPreviousState || newState.visible != state.visible || !isSameFloat(newState.position, state.position)) {
            state = newState;
            hasPreviousState = false;
        }
    }

    if (!hasPreviousState || !isSameFloat(newPeriod, period)) {
        period = newPeriod;
        hasPreviousState = false;
    }

    WIDGET_STATE(position, newPosition);

    if (!hasPreviousState) {
        redraw = true;
    }

    WIDGET_STATE_END()
}

////////////////////////////////////////////////////////////////////////////////

// The points of a field, a pixel column each: the newest value at the right
// edge (scroll), or each value at its position modulo the width (scan). values
// has room for w + 1 values.
static void getFieldPoints(uint32_t moduleFieldId, uint32_t position, uint8_t mode, int w, std::vector<flow::YtHistoryValue> &values, std::vector<chart::Point> &points) {
    points.clear();

    // one more, for the line from the left edge
    uint32_t count = w + 1;
    values.resize(count);
    uint32_t newestPosition;
    float period;
    if (!flow::getModuleFieldYtHistoryHook || !flow::getModuleFieldYtHistoryHook(moduleFieldId, position, values.data(), count, newestPosition, period)) {
        return;
    }

    // the scan mode: the cursor is at the column of the next value, the oldest
    // values are where it and the empty columns are
    uint32_t first = mode == CHART_MODE_SCAN ? 2 + BLANK_COLUMNS_AFTER_CURSOR : 0;
    points.reserve(count);
    for (uint32_t i = first; i < count; i++) {
        const flow::YtHistoryValue &value = values[i];
        // the values before the first one are NAN, their columns don't matter
        int x = mode == CHART_MODE_SCAN ? (int)((position + w - (count - i)) % w) : (int)i - 1;
        points.push_back({ (float)x, (float)(x + 1), value.min, value.max, value.avg, false });
    }
}

// The points of a trace field, from the left to the right edge.
static void getTracePoints(uint32_t moduleFieldId, int w, std::vector<int16_t> &values, std::vector<chart::Point> &points) {
    points.clear();

    values.resize(2 * MAX_TRACE_POINTS);
    uint16_t numPoints;
    uint32_t capture;
    if (!flow::getModuleTraceHook || !flow::getModuleTraceHook(moduleFieldId, values.data(), MAX_TRACE_POINTS, numPoints, capture)) {
        return;
    }
    if (numPoints > MAX_TRACE_POINTS) {
        numPoints = MAX_TRACE_POINTS;
    }

    // the first point in the middle of the first pixel, the last one in the
    // middle of the last pixel
    float width = numPoints > 1 ? (float)(w - 1) / (numPoints - 1) : (float)w;
    float left = numPoints > 1 ? 0.5f - width / 2 : 0;
    points.reserve(numPoints);
    for (int i = 0; i < numPoints; i++) {
        float min = values[2 * i];
        float max = values[2 * i + 1];
        points.push_back({ left + i * width, left + (i + 1) * width, min > max ? NAN : min, max, NAN, false });
    }
}

static void drawBuffer(void *buffer, int w, int h) {
    Image image;
    image.width = w;
    image.height = h;
    image.bpp = DISPLAY_BPP;
    image.lineOffset = 0;
    image.pixels = (uint8_t *)buffer;
    display::drawBitmap(&image, g_widgetCursor.x, g_widgetCursor.y);
}

static void renderSource(ChartWidgetState &state, const Style *style, int w, int h) {
    static const chart::Scene EMPTY_SCENE;
    uint32_t revision;
    const chart::Scene &scene = state.source ? state.source->getScene(w, h, revision) : EMPTY_SCENE;
    if (state.redraw) {
        // buffer could be still in use by the previous drawBitmap
        display::startPixelsDraw();
        chart::Canvas canvas((display::Color *)state.buffer, w, h);
        chart::drawScene(canvas, scene, style);
        state.redraw = false;
    }
    drawBuffer(state.buffer, w, h);
    chart::drawSceneTexts(scene, style, g_widgetCursor.x, g_widgetCursor.y, w, h);
}

void ChartWidgetState::render() {
    const WidgetCursor &widgetCursor = g_widgetCursor;
    auto widget = (const ChartWidget *)widgetCursor.widget;
    const Style *style = getStyle(widget->style);

    int w = widgetCursor.w;
    int h = widgetCursor.h;
    if (w <= 0 || h <= 0) {
        return;
    }

    if (!buffer || bufferWidth != w || bufferHeight != h) {
        eez::free(buffer);
        buffer = eez::alloc((size_t)w * h * sizeof(display::Color), 0x5c0e7c4a);
        if (!buffer) {
            bufferWidth = 0;
            bufferHeight = 0;
            return;
        }
        bufferWidth = w;
        bufferHeight = h;
        redraw = true;
    }

    if (widget->axis == CHART_AXIS_SOURCE) {
        renderSource(*this, style, w, h);
        return;
    }

    auto component = getComponent(widgetCursor, widget);
    int hdiv = widget->horizontalDivisions;
    int vdiv = widget->verticalDivisions;
    font::Font font = styleGetFont(style);

    auto getMarker = [&](int i) {
        auto marker = component->markers[i];
        return chart::Marker((chart::MarkerSide)marker->side, markers[i].position, marker->label, font, w, h, hdiv, vdiv);
    };
    int numDrawnMarkers = component && hdiv > 0 && vdiv > 0 ? numMarkers : 0;

    if (redraw) {
        // buffer could be still in use by the previous drawBitmap
        display::startPixelsDraw();

        chart::Canvas canvas((display::Color *)buffer, w, h);

        canvas.fill(display::getColorFromIndex(style->backgroundColor));
        if (hdiv > 0 && vdiv > 0) {
            chart::drawGrid(canvas, hdiv, vdiv, display::getColorFromIndex(style->borderColor));
        }

        int numLanes = 0;
        for (uint8_t i = 0; i < numTraces; i++) {
            if (component && traces[i].visible && isBitTrace(component->traces[i])) {
                numLanes++;
            }
        }

        std::vector<chart::Point> points;
        std::vector<flow::YtHistoryValue> fieldValues;
        std::vector<int16_t> traceValues;
        int lane = 0;
        for (uint8_t i = 0; component && i < numTraces; i++) {
            if (!traces[i].visible) {
                continue;
            }
            auto trace = component->traces[i];
            uint32_t moduleFieldId = getModuleFieldId(widgetCursor, trace->fieldIndex);
            display::Color color = display::getColorFromIndex(trace->color);
            if (!isFieldTrace(trace)) {
                getTracePoints(moduleFieldId, w, traceValues, points);
                chart::Scale scale = { h * 0.5f, vdiv > 0 ? -h / (vdiv * TRACE_UNITS_PER_DIVISION) : NAN };
                chart::drawTrace(canvas, points, scale, LINE_WIDTH, color);
            } else {
                getFieldPoints(moduleFieldId, position, mode, w, fieldValues, points);
                if (isBitTrace(trace)) {
                    int top = h * lane / numLanes;
                    lane++;
                    chart::drawBits(canvas, points, trace->bit, top, h * lane / numLanes - top, color);
                } else {
                    chart::drawTrace(canvas, points, chart::Scale::fromRange(traces[i].min, traces[i].max, 0, h), LINE_WIDTH, color);
                }
            }
        }

        if (mode == CHART_MODE_SCAN) {
            canvas.drawVLine(position % w, 0, h - 1, display::getColorFromIndex(style->color));
        }

        for (int i = 0; i < numDrawnMarkers; i++) {
            if (markers[i].visible) {
                auto marker = component->markers[i];
                getMarker(i).draw(canvas, (marker->flags & CHART_MARKER_FLAG_LINE) != 0, display::getColorFromIndex(marker->color));
            }
        }

        redraw = false;
    }

    drawBuffer(buffer, w, h);

    // the labels of the markers, in the background color of the chart
    display::setColor(style->backgroundColor);
    for (int i = 0; i < numDrawnMarkers; i++) {
        if (markers[i].visible) {
            getMarker(i).drawLabel(widgetCursor.x, widgetCursor.y);
        }
    }
}

////////////////////////////////////////////////////////////////////////////////

// The zoom of a chart::Source by two fingers. There is only one touch at a time.
struct Pinch {
    enum { NONE, STARTED, ZOOMING } phase;
    // of the start, of ZOOMING where it passed the threshold
    float distance;
    float x;
    // how far the middle had moved then
    float skipped;
};
static Pinch g_pinch;

static void onPinchMove(chart::Source &source, float x, float distance) {
    auto &pinch = g_pinch;
    distance = distance < MIN_PINCH_DISTANCE ? MIN_PINCH_DISTANCE : distance;
    if (pinch.phase == Pinch::NONE) {
        pinch = { Pinch::STARTED, distance, x, 0 };
        source.startPinch(x);
        return;
    }
    if (pinch.phase == Pinch::STARTED) {
        if (fabsf(distance - pinch.distance) < PINCH_THRESHOLD && fabsf(x - pinch.x) < PINCH_THRESHOLD) {
            return;
        }
        // from here, the chart doesn't jump by the threshold
        pinch = { Pinch::ZOOMING, distance, x, x - pinch.x };
    }
    source.pinch(x - pinch.skipped, distance / pinch.distance);
}

bool ChartWidgetState::hasOnTouch() {
    return source != nullptr;
}

WidgetTouchKind ChartWidgetState::getTouchKind() {
    return WIDGET_TOUCH_KIND_PINCH;
}

void ChartWidgetState::onTouch(const WidgetCursor &widgetCursor, Event &touchEvent) {
    if (
        !source ||
        (touchEvent.type != EVENT_TYPE_TOUCH_DOWN && touchEvent.type != EVENT_TYPE_TOUCH_MOVE && touchEvent.type != EVENT_TYPE_TOUCH_UP)
    ) {
        return;
    }

    int x = touchEvent.x - widgetCursor.x;
    int y = touchEvent.y - widgetCursor.y;

    if (touchEvent.type == EVENT_TYPE_TOUCH_DOWN) {
        g_pinch.phase = Pinch::NONE;
    } else if (touchEvent.type == EVENT_TYPE_TOUCH_MOVE && touchEvent.isSecondPressed) {
        int dx = touchEvent.x2 - touchEvent.x;
        int dy = touchEvent.y2 - touchEvent.y;
        onPinchMove(*source, x + dx / 2.0f, hypotf((float)dx, (float)dy));
        return;
    } else if (g_pinch.phase != Pinch::NONE) {
        g_pinch.phase = Pinch::NONE;
        source->endPinch(x);
    }

    source->onTouch(widgetCursor, touchEvent.type, x, y);
}

} // namespace gui
} // namespace eez

#endif // EEZ_OPTION_GUI
