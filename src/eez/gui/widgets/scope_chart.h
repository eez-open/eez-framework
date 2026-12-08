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

namespace eez {
namespace gui {

// ScopeChart widget (flow projects): the screen of an oscilloscope. A
// graticule of divisions, the traces of trace fields of the module (see
// flow::getModuleTraceHook) and markers at the edges. The traces and the
// markers are in the flow component (flow::ScopeChartWidgetComponent).
//
// A trace point is a min and a max in 1/1000 of a division, 0 in the middle of
// the chart; the first point is at the left edge and the last point at the
// right edge. The line goes from the max to the min of a point and on to the
// min or the max of the next one, so a point that is a span (peak detect,
// noise) is drawn as a vertical line.
//
// Style: background color is the background of the chart, border color is the
// graticule (as in the styles of the YT graphs), the font is the font of the
// marker labels; the labels are drawn in the background color.

#define SCOPE_CHART_MAX_TRACES 8
#define SCOPE_CHART_MAX_MARKERS 16

struct ScopeChartWidget : public Widget {
    // the number of divisions across and down the chart
    uint8_t horizontalDivisions;
    uint8_t verticalDivisions;
    uint16_t componentIndex;
};

struct ScopeChartWidgetState : public WidgetState {
    WidgetStateFlags flags;

    // the traces and the markers evaluated from the flow component
    uint8_t numTraces;
    bool traceVisible[SCOPE_CHART_MAX_TRACES];
    // the capture of the shown trace (it changes with every new trace) and
    // its number of points
    uint32_t traceCapture[SCOPE_CHART_MAX_TRACES];
    uint16_t traceNumPoints[SCOPE_CHART_MAX_TRACES];

    uint8_t numMarkers;
    bool markerVisible[SCOPE_CHART_MAX_MARKERS];
    float markerPosition[SCOPE_CHART_MAX_MARKERS];

    // chart pixels, drawn again only when something changes and copied to the
    // display, so the chart can be rendered again at any time
    void *buffer = nullptr;
    int bufferWidth = 0;
    int bufferHeight = 0;
    bool redrawAll = true;

    ~ScopeChartWidgetState() override;

    bool updateState() override;
    void render() override;
};

} // gui
} // eez
