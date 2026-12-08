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

#include <eez/flow/private.h>

namespace eez {
namespace flow {

// Trace of the ScopeChart widget: the trace of a trace field of the module
// (see getModuleTraceHook).
struct ScopeChartTrace {
    // index of the trace field in the module metadata
    uint16_t fieldIndex;
    uint16_t color;
    // expression, if the trace is drawn
    AssetsPtr<uint8_t> visible;
};

// ScopeChartMarker.side
#define SCOPE_CHART_MARKER_SIDE_LEFT 0
#define SCOPE_CHART_MARKER_SIDE_RIGHT 1
#define SCOPE_CHART_MARKER_SIDE_TOP 2
#define SCOPE_CHART_MARKER_SIDE_BOTTOM 3

// ScopeChartMarker.flags: a dashed line across the chart at the position
#define SCOPE_CHART_MARKER_FLAG_LINE 1

// Marker of the ScopeChart widget at an edge of the chart (e.g. the ground of
// a channel at the left, the trigger level at the right, the trigger position
// at the top).
struct ScopeChartMarker {
    // SCOPE_CHART_MARKER_SIDE_...
    uint8_t side;
    // SCOPE_CHART_MARKER_FLAG_...
    uint8_t flags;
    uint16_t color;
    // text in the marker, e.g. "1" or "T"
    AssetsPtr<const char> label;
    // expressions: the position in divisions from the middle of the chart (on
    // the left and the right side positive up, on the top and the bottom
    // positive to the right) and if the marker is drawn
    AssetsPtr<uint8_t> position;
    AssetsPtr<uint8_t> visible;
};

struct ScopeChartWidgetComponent : public Component {
    ListOfAssetsPtr<ScopeChartTrace> traces;
    ListOfAssetsPtr<ScopeChartMarker> markers;
};

} // flow
} // eez
