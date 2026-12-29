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

#include <string>
#include <vector>

#include <eez/gui/chart.h>

// What a Chart widget of CHART_AXIS_SOURCE shows: the application makes the
// scene, the widget draws it. The horizontal positions are pixels from the left
// edge of the chart, so the axis can be anything (time, logarithmic, ...).

namespace eez {
namespace gui {
namespace chart {

// The colors are color indexes (display::getColorFromIndex).
struct Scene {
    // a vertical grid line, with a label at the bottom of the chart if it has one
    struct GridLine {
        float x;
        std::string label;
    };

    struct Trace {
        std::vector<Point> points;
        // the bit of a bit field, -1: a value
        int bit = -1;
        uint16_t color = 0;
        // also the area below the line
        bool isFilled = false;
    };

    // a bar of a bar chart: from the bottom of the lane up to the value
    struct Column {
        float x1;
        float x2;
        float value;
        uint16_t color;
    };

    // a ring at a point of a trace, with its label above it. A label that would be over
    // another text is left out, the first ones have the priority.
    struct Mark {
        float x;
        float value;
        std::string label;
        uint16_t color;
    };

    // A dashed horizontal line, with its label at the left: above it, or where no other
    // text is. Without such a place the label is left out.
    struct Line {
        float value;
        std::string label;
        uint16_t color;
    };

    // a horizontal grid line of a lane, with its label at the right
    struct Level {
        float value;
        std::string label;
    };

    // the name of a trace and its value at the cursor
    struct Title {
        std::string name;
        std::string value;
        uint16_t color;
    };

    // The traces with one scale. The lanes are one below the other; a lane of
    // bits is a small one at the bottom.
    struct Lane {
        std::vector<Trace> traces;
        std::vector<Title> titles;
        bool isBits = false;
        // the values at the bottom and at the top edge
        float min = 0;
        float max = 1;
        std::vector<Level> levels;
        std::vector<Line> lines;
        std::vector<Column> columns;
        std::vector<Mark> marks;
    };

    // a mark at the top with a dashed line down the chart
    struct Flag {
        float x;
        uint16_t color;
    };

    // a line below the marks
    struct Bar {
        float x1;
        float x2;
    };

    struct Cursor {
        float x;
        // at the bottom
        std::string label;
        uint16_t color;
        uint16_t labelColor;
    };

    // room at the top for the flags and the bars
    bool hasHeader = true;
    std::vector<GridLine> gridLines;
    std::vector<Lane> lanes;
    // The lanes of values are one over the other, each with its scale. The
    // levels are the ones of this lane (index in lanes); -1: not over each other.
    int overlay = -1;
    std::vector<Flag> flags;
    std::vector<Bar> bars;
    uint16_t barColor = 0;
    // of the values in the titles
    uint16_t valueColor = 0;
    // the last one is on top
    std::vector<Cursor> cursors;
    // in the middle of the chart, instead of the traces
    std::string message;
};

// The places of the parts of a scene in a chart, in pixels.
struct Layout {
    struct Lane {
        int top;
        int height;
    };
    // the marks and the bars
    int headerHeight;
    // the labels of the grid lines and of the cursors
    int footerTop;
    int footerHeight;
    // of each lane of the scene
    std::vector<Lane> lanes;

    Layout(const Scene &scene, int height, int fontHeight);
};

// Gives a Chart widget its scenes. The data item of the widget returns a pointer
// to it (Value(source, VALUE_TYPE_POINTER)). GUI thread.
class Source {
public:
    virtual ~Source() {
    }

    // The scene for the size of the chart, it is good until the next call.
    // revision changes with every change of the scene.
    virtual const Scene &getScene(int width, int height, uint32_t &revision) = 0;

    // The touch down, move and up of one finger on the chart, in its pixels.
    virtual void onTouch(const WidgetCursor &widgetCursor, EventType type, int x, int y) = 0;

    // The zoom by two fingers, after the touch down of the first one: x is the
    // middle between them.
    virtual void startPinch(float x) = 0;
    // What was at the x of startPinch is at x now, and everything is so many
    // times wider than it was then.
    virtual void pinch(float x, float scale) = 0;
    // One of the fingers is lifted, onTouch is of the other one from now on. It is
    // at x and can move the chart. Its touch up is not a tap.
    virtual void endPinch(int x) = 0;
};

// The scene without the texts, then the texts, on the display with the chart at
// (x, y).
void drawScene(Canvas &canvas, const Scene &scene, const Style *style);
void drawSceneTexts(const Scene &scene, const Style *style, int x, int y, int width, int height);

} // namespace chart
} // namespace gui
} // namespace eez
