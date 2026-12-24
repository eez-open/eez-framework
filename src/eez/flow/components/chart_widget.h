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

// ChartTrace.type
#define CHART_TRACE_TYPE_FIELD 0 // the YT history of the field (getModuleFieldYtHistoryHook)
#define CHART_TRACE_TYPE_TRACE 1 // the trace of the trace field (getModuleTraceHook)

// Trace of the Chart widget, of a module field.
struct ChartTrace {
    // index of the field in the module metadata (as DibModule.field)
    uint16_t fieldIndex;
    uint16_t color;
    // CHART_TRACE_TYPE_...
    uint8_t type;
    // CHART_TRACE_TYPE_FIELD: bit 0..7 of a bit field, drawn as a digital trace
    // in a lane of its own, -1 for a value trace
    int8_t bit;
    uint16_t reserved;
    // expressions, the y range of a value trace of CHART_TRACE_TYPE_FIELD and
    // if the trace is drawn
    AssetsPtr<uint8_t> min;
    AssetsPtr<uint8_t> max;
    AssetsPtr<uint8_t> visible;
};

// ChartMarker.side
#define CHART_MARKER_SIDE_LEFT 0
#define CHART_MARKER_SIDE_RIGHT 1
#define CHART_MARKER_SIDE_TOP 2
#define CHART_MARKER_SIDE_BOTTOM 3

// ChartMarker.flags: a dashed line across the chart at the position
#define CHART_MARKER_FLAG_LINE 1

// Marker of the Chart widget at an edge of the chart (e.g. the ground of a
// channel at the left, the trigger level at the right, the trigger position at
// the top).
struct ChartMarker {
    // CHART_MARKER_SIDE_...
    uint8_t side;
    // CHART_MARKER_FLAG_...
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

struct ChartWidgetComponent : public Component {
    ListOfAssetsPtr<ChartTrace> traces;
    ListOfAssetsPtr<ChartMarker> markers;
};

} // flow
} // eez
