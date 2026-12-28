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

#include <eez/gui/widget.h>
#include <eez/gui/chart_scene.h>

namespace eez {
namespace gui {

// A chart of module fields. The traces and the markers are in the flow
// component (flow::ChartWidgetComponent). A trace is the YT history of a field,
// one value (min, max and average) per pixel column (flow::
// getModuleFieldYtHistoryHook), or the trace a module sends of a trace field
// (flow::getModuleTraceHook). chart.h draws them.
//
// Horizontally the chart shows the time, in the scroll or the scan mode, or the
// divisions of an oscilloscope, across which the trace of a trace field goes.
// A value trace uses the whole height (its min .. max), a trace of a trace
// field the vertical divisions. The visible bit traces split the height into
// lanes, the first one on the top.
//
// Or the application makes everything the chart shows (CHART_AXIS_SOURCE): the
// data item of the widget returns a chart::Source (chart_scene.h), and the
// touches go to it, also the zoom by two fingers.
//
// Style: background color is the background of the chart, border color is the
// grid, color the cursor of the scan mode, the font is the font of the marker
// labels; the labels are drawn in the background color.

#define CHART_AXIS_TIME 0
#define CHART_AXIS_DIVISIONS 1
#define CHART_AXIS_SOURCE 2

#define CHART_MODE_SCROLL 0
#define CHART_MODE_SCAN 1

#define CHART_MAX_TRACES 8
#define CHART_MAX_MARKERS 16

struct ChartWidget : public Widget {
    // CHART_AXIS_TIME: data item, CHART_MODE_...
    int16_t mode;
    // CHART_AXIS_...
    uint8_t axis;
    // the number of divisions of the grid across and down the chart, 0: no grid
    // and no markers
    uint8_t horizontalDivisions;
    uint8_t verticalDivisions;
    uint8_t reserved;
    uint16_t componentIndex;
};

struct ChartWidgetState : public WidgetState {
    WidgetStateFlags flags;
    uint8_t mode;

    // the traces evaluated from the flow component
    struct Trace {
        bool visible;
        // of a value trace
        float min;
        float max;
        // of a trace field: the capture of the shown trace (it changes with
        // every new trace) and its number of points
        uint32_t capture;
        uint16_t numPoints;
    };
    uint8_t numTraces;
    Trace traces[CHART_MAX_TRACES] = {};

    struct Marker {
        bool visible;
        float position;
    };
    uint8_t numMarkers;
    Marker markers[CHART_MAX_MARKERS] = {};

    // CHART_AXIS_TIME: the position of the newest value all the visible traces
    // have and the seconds per value
    uint32_t position;
    float period;

    // CHART_AXIS_SOURCE: nullptr if the data item returns none
    chart::Source *source;
    uint32_t revision;

    // The pixels, drawn again only when something changes and copied to the
    // display, so the chart can be rendered again at any time.
    void *buffer = nullptr;
    int bufferWidth = 0;
    int bufferHeight = 0;
    bool redraw = true;

    ~ChartWidgetState() override;

    bool updateState() override;
    void render() override;

    bool hasOnTouch() override;
    void onTouch(const WidgetCursor &widgetCursor, Event &touchEvent) override;
    WidgetTouchKind getTouchKind() override;
};

} // gui
} // eez
