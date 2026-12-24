/*
 * eez-framework tests: BarGraph, ListGraph, Progress widgets (pages w_bar,
 * w_lgraph, w_progress).
 */

#include <math.h>

#include "wtest.h"

#include <eez/gui/widgets/bar_graph.h>

using namespace eez;
using namespace eez::gui;
using namespace wt;

namespace {

// w_bar: green bar on blue (style w_bar), line 1 red, line 2 yellow
const int BAR_LR[] = { 10, 10, 200, 30 };
const int BAR_BT[] = { 10, 60, 40, 200 };
const int BAR_TEXT[] = { 300, 10, 200, 30 };

// w_lgraph: background black, y1 red, y2 yellow, cursor gray
const int LG[] = { 10, 10, 300, 150 };

// w_progress: blue, green part
const int PR_H[] = { 10, 10, 200, 30 };
const int PR_V[] = { 10, 60, 30, 200 };

#define RECT(R) R[0], R[1], R[2], R[3]

void noLines() {
    set(V_B, intValue(-1));
    set(V_C, intValue(-1));
}

} // namespace

////////////////////////////////////////////////////////////////////////////////
// BarGraph

TEST("widgets/bargraph: the bar fills the part of the value") {
    set(V_A, intValue(50));
    noLines();
    show(PAGE_ID_W_BAR);
    // 50 of 0..100 in 200 px
    CHECK_EQ(countOther(BAR_LR[0], BAR_LR[1], 100, BAR_LR[3], GREEN), 0);
    CHECK_EQ(countOther(BAR_LR[0] + 100, BAR_LR[1], 100, BAR_LR[3], BLUE), 0);
    CHECK_EQ(framesWithDrawing(3), 0);
}

TEST("widgets/bargraph: redrawn when the value changes") {
    set(V_A, intValue(50));
    noLines();
    show(PAGE_ID_W_BAR);
    set(V_A, intValue(25));
    harness::frame();
    CHECK(drawn());
    CHECK_EQ(countOther(BAR_LR[0], BAR_LR[1], 50, BAR_LR[3], GREEN), 0);
    CHECK_EQ(countOther(BAR_LR[0] + 50, BAR_LR[1], 150, BAR_LR[3], BLUE), 0);
    CHECK_EQ(diffWithFullRedraw(), 0);
}

TEST("widgets/bargraph: threshold lines at their values") {
    set(V_A, intValue(10));
    set(V_B, intValue(25));
    set(V_C, intValue(75));
    show(PAGE_ID_W_BAR);
    CHECK_EQ(countOther(BAR_LR[0] + 50, BAR_LR[1], 1, BAR_LR[3] - 1, RED), 0);
    CHECK_EQ(countOther(BAR_LR[0] + 150, BAR_LR[1], 1, BAR_LR[3] - 1, YELLOW), 0);
    CHECK_EQ(rgb(BAR_LR[0] + 100, BAR_LR[1] + 10), BLUE);
}

TEST("widgets/bargraph: bottom-top bar grows from the bottom") {
    set(V_A, intValue(50));
    show(PAGE_ID_W_BAR);
    CHECK_EQ(countOther(BAR_BT[0], BAR_BT[1] + 100, BAR_BT[2], 100, GREEN), 0);
    CHECK_EQ(countOther(BAR_BT[0], BAR_BT[1], BAR_BT[2], 50, BLUE), 0);
}

TEST("widgets/bargraph: vertical bar without display value draws no value text") {
    set(V_A, intValue(50));
    show(PAGE_ID_W_BAR);
    // only the bar and the background (W12: the vertical branches ignored the flag)
    CHECK_EQ(BAR_BT[2] * BAR_BT[3] - count(RECT(BAR_BT), GREEN) - count(RECT(BAR_BT), BLUE), 0);
}

TEST("widgets/bargraph: the value is drawn in the bar with display value") {
    set(V_A, intValue(50));
    show(PAGE_ID_W_BAR);
    // w_bar_text: white text
    CHECK(count(RECT(BAR_TEXT), WHITE) > 0);
    CHECK(count(RECT(BAR_TEXT), GREEN) > 0);
}

TEST("widgets/bargraph: horizontal bar with display value and no text style draws the bar") {
    // Studio always builds a text style (the default style), only assets
    // from elsewhere have 0 here: the bar is drawn without the value, as a
    // track (W12: neither the bar nor the value was drawn)
    ((BarGraphWidget *)pageWidget(PAGE_ID_W_BAR, 2))->textStyle = 0;
    set(V_A, intValue(50));
    show(PAGE_ID_W_BAR);
    CHECK_EQ(countOther(BAR_TEXT[0], BAR_TEXT[1], 90, BAR_TEXT[3], GREEN), 0);
}

TEST("widgets/bargraph: a value far above max fills the whole bar") {
    // (W13: (int)roundf of a too large float, INT_MIN on x86, saturates on ARM64)
    set(V_A, Value(1e10f, VALUE_TYPE_FLOAT));
    noLines();
    show(PAGE_ID_W_BAR);
    CHECK_EQ(countOther(BAR_LR[0], BAR_LR[1], 190, BAR_LR[3], GREEN), 0);
}

TEST("widgets/bargraph: a value below min shows no bar") {
    set(V_A, intValue(-50));
    noLines();
    show(PAGE_ID_W_BAR);
    CHECK_EQ(countOther(RECT(BAR_LR), BLUE), 0);
}

TEST("widgets/bargraph: NaN value is not redrawn in every frame") {
    set(V_A, Value(NAN, VALUE_TYPE_FLOAT));
    noLines();
    show(PAGE_ID_W_BAR);
    CHECK_EQ(framesWithDrawing(5), 0);
}

////////////////////////////////////////////////////////////////////////////////
// BarGraph as a track (thickness, scale, marker, zone set in the assets)

namespace {

BarGraphWidget *barWidget(int index) {
    return (BarGraphWidget *)pageWidget(PAGE_ID_W_BAR, index);
}

} // namespace

TEST("widgets/bargraph: a thickness makes a centered track, the rest is not drawn") {
    barWidget(0)->thickness = 10;
    set(V_A, intValue(50));
    noLines();
    show(PAGE_ID_W_BAR);
    uint32_t page = rgb(5, 5);
    // 30 px high widget: the track in the rows 10 .. 19
    CHECK_EQ(countOther(BAR_LR[0], BAR_LR[1] + 10, 100, 10, GREEN), 0);
    CHECK_EQ(countOther(BAR_LR[0] + 100, BAR_LR[1] + 10, 100, 10, BLUE), 0);
    CHECK_EQ(countOther(BAR_LR[0], BAR_LR[1], BAR_LR[2], 10, page), 0);
    CHECK_EQ(countOther(BAR_LR[0], BAR_LR[1] + 20, BAR_LR[2], 10, page), 0);
}

TEST("widgets/bargraph: the zone between the bar and line 1 is the dimmed bar color") {
    barWidget(0)->flags = BAR_GRAPH_FLAG_ZONE;
    set(V_A, intValue(25));
    set(V_B, intValue(75));
    set(V_C, intValue(-1));
    show(PAGE_ID_W_BAR);
    int y = BAR_LR[1] + 15;
    CHECK_EQ(rgb(BAR_LR[0] + 25, y), GREEN);
    uint32_t zone = rgb(BAR_LR[0] + 100, y);
    CHECK(zone != GREEN && zone != BLUE);
    CHECK((zone & 0x00FF00) != 0); // some of the green
    CHECK_EQ(rgb(BAR_LR[0] + 175, y), BLUE);
    // no zone when the bar is past line 1
    set(V_A, intValue(90));
    harness::frame();
    CHECK_EQ(countOther(BAR_LR[0] + 151, BAR_LR[1], 29, BAR_LR[3], GREEN), 0);
}

TEST("widgets/bargraph: the marker of line 1 is a triangle above a horizontal track") {
    barWidget(0)->flags = BAR_GRAPH_FLAG_LINE1_MARKER;
    barWidget(0)->thickness = 10;
    set(V_A, intValue(10));
    set(V_B, intValue(50));
    set(V_C, intValue(-1));
    show(PAGE_ID_W_BAR);
    // the track (no scale) is in the rows 15 .. 24, the marker (4 px gap + 7 + 1 px)
    // above it, 2 px below it for line 1 (two pixels wide at 100, 2 px longer
    // on each side)
    int trackTop = BAR_LR[1] + (BAR_LR[3] - 24) / 2 + 12;
    CHECK_EQ(rgb(BAR_LR[0] + 99, trackTop + 5), RED);
    CHECK_EQ(rgb(BAR_LR[0] + 100, trackTop + 5), RED);
    CHECK_EQ(rgb(BAR_LR[0] + 100, trackTop - 7), RED);
    CHECK_EQ(rgb(BAR_LR[0] + 100, trackTop - 1), RED); // line 1 past the track
    CHECK_EQ(rgb(BAR_LR[0] + 100, trackTop + 11), RED);
    CHECK(rgb(BAR_LR[0] + 100, trackTop - 3) != RED); // the gap
    CHECK_EQ(count(BAR_LR[0], BAR_LR[1], BAR_LR[2], trackTop - BAR_LR[1], RED) > 10, true);
    // nothing of the marker far from it
    CHECK_EQ(count(BAR_LR[0] + 120, BAR_LR[1], 80, trackTop - BAR_LR[1], RED), 0);
}

TEST("widgets/bargraph: the marker of a vertical track is right of it") {
    barWidget(1)->flags = BAR_GRAPH_FLAG_LINE1_MARKER;
    barWidget(1)->line1Data = barWidget(0)->line1Data; // w_b
    set(V_A, intValue(10));
    set(V_B, intValue(50));
    set(V_C, intValue(-1));
    show(PAGE_ID_W_BAR);
    // 40 px wide: 2 px for line 1 left, the track 26 px, the marker (4 px gap
    // + 7 + 1 px) right of it
    CHECK_EQ(rgb(BAR_BT[0] + 10, BAR_BT[1] + 100), RED);
    CHECK_EQ(rgb(BAR_BT[0] + 36, BAR_BT[1] + 100), RED);
    CHECK_EQ(rgb(BAR_BT[0], BAR_BT[1] + 100), RED); // line 1 past the track
    CHECK_EQ(rgb(BAR_BT[0] + 29, BAR_BT[1] + 100), RED);
    CHECK(rgb(BAR_BT[0] + 31, BAR_BT[1] + 100) != RED); // the gap
    CHECK_EQ(count(BAR_BT[0] + 30, BAR_BT[1], 10, 90, RED), 0);
}

TEST("widgets/bargraph: a scale has ticks and numbers below a horizontal track") {
    barWidget(0)->scaleStyle = STYLE_ID_W_BAR_TEXT;
    barWidget(0)->thickness = 6;
    set(V_A, intValue(50));
    noLines();
    show(PAGE_ID_W_BAR);
    // ticks at 0, 50 and 100 (step 50 for 0 .. 100 in 200 px)
    int trackBottom = -1;
    for (int y = BAR_LR[1]; y < BAR_LR[1] + BAR_LR[3]; y++) {
        if (rgb(BAR_LR[0] + 150, y) == BLUE) {
            trackBottom = y;
        }
    }
    CHECK(trackBottom > 0);
    CHECK_EQ(rgb(BAR_LR[0], trackBottom + 5), WHITE);
    CHECK_EQ(rgb(BAR_LR[0] + 100, trackBottom + 5), WHITE);
    CHECK_EQ(rgb(BAR_LR[0] + 199, trackBottom + 5), WHITE);
    CHECK_EQ(rgb(BAR_LR[0] + 150, trackBottom + 5) == WHITE, false);
    // numbers below the ticks
    CHECK(count(BAR_LR[0], trackBottom + 8, BAR_LR[2], BAR_LR[1] + BAR_LR[3] + 20 - trackBottom - 8, TEXT) +
          count(BAR_LR[0], trackBottom + 8, BAR_LR[2], BAR_LR[1] + BAR_LR[3] + 20 - trackBottom - 8, WHITE) > 0);
}

TEST("widgets/bargraph: a value far above max fills the whole track") {
    barWidget(0)->flags = BAR_GRAPH_FLAG_ZONE;
    set(V_A, Value(1e10f, VALUE_TYPE_FLOAT));
    noLines();
    show(PAGE_ID_W_BAR);
    CHECK_EQ(countOther(RECT(BAR_LR), GREEN), 0);
    set(V_A, Value(NAN, VALUE_TYPE_FLOAT));
    harness::frame();
    CHECK_EQ(countOther(RECT(BAR_LR), BLUE), 0);
}

TEST("widgets/bargraph: a track is redrawn when the value changes, as a full redraw") {
    barWidget(0)->flags = BAR_GRAPH_FLAG_ZONE | BAR_GRAPH_FLAG_LINE1_MARKER;
    barWidget(0)->scaleStyle = STYLE_ID_W_BAR_TEXT;
    set(V_A, intValue(50));
    set(V_B, intValue(75));
    set(V_C, intValue(90));
    show(PAGE_ID_W_BAR);
    set(V_A, intValue(20));
    harness::frame();
    CHECK(drawn());
    CHECK_EQ(diffWithFullRedraw(), 0);
    CHECK_EQ(framesWithDrawing(3), 0);
}

////////////////////////////////////////////////////////////////////////////////
// ListGraph (flow arrays)

namespace {

void listGraph(Value y1) {
    set(V_A, doubleArray({ 1, 1, 1 }));   // length of the graph
    set(V_B, doubleArray({ 1, 1, 1 }));   // dwell: 3 equal parts of 100 px
    set(V_C, y1);
    set(V_D, doubleArray({}));             // no y2
    set(V_INT, intValue(-3));              // no cursor row
}

} // namespace

TEST("widgets/lgraph: the list is drawn as steps") {
    // y1 0, 5, 10: min 0, max 10 (getArrayMinMax)
    listGraph(doubleArray({ 0, 5, 10 }));
    show(PAGE_ID_W_LGRAPH);
    // value 5: y = 149 - int(5 * 150 / 10) = 74
    CHECK_EQ(rgb(LG[0] + 150, LG[1] + 74), RED);
    // value 0: bottom row, value 10: top row (clamped)
    CHECK_EQ(rgb(LG[0] + 50, LG[1] + 149), RED);
    CHECK_EQ(rgb(LG[0] + 250, LG[1] + 0), RED);
    CHECK_EQ(rgb(LG[0] + 150, LG[1] + 30), BLACK);
    CHECK_EQ(framesWithDrawing(3), 0);
}

TEST("widgets/lgraph: a touch moves the cursor to the touched step") {
    listGraph(doubleArray({ 0, 5, 10 }));
    set(V_INT, intValue(1));
    show(PAGE_ID_W_LGRAPH);
    tap(LG[0] + 250, LG[1] + 75);
    // step 2, the column (cursor % 3) stays
    CHECK_EQ(get(V_INT).getInt(), 2 * 3 + 1);
    // cursor row background
    CHECK_EQ(rgb(LG[0] + 220, LG[1] + 20), GRAY);
}

TEST("widgets/lgraph: a change of the y1 list redraws the graph") {
    listGraph(doubleArray({ 0, 5, 10 }));
    show(PAGE_ID_W_LGRAPH);
    CHECK_EQ(rgb(LG[0] + 150, LG[1] + 74), RED);
    // new array with the same length, data (the length list) and cursor are the same
    set(V_C, doubleArray({ 0, 10, 10 }));
    harness::frame(2);
    CHECK_EQ(rgb(LG[0] + 150, LG[1] + 74), BLACK);
    CHECK_EQ(rgb(LG[0] + 150, LG[1] + 0), RED);
}

TEST("widgets/lgraph: all-zero list is drawn at the bottom") {
    // getArrayMinMax gives 0 .. 1 for an empty range
    listGraph(doubleArray({ 0, 0, 0 }));
    show(PAGE_ID_W_LGRAPH);
    CHECK_EQ(rgb(LG[0] + 150, LG[1] + 149), RED);
}

////////////////////////////////////////////////////////////////////////////////
// Progress

TEST("widgets/progress: horizontal and vertical part of the value") {
    set(V_A, intValue(25));
    show(PAGE_ID_W_PROGRESS);
    // 25 % of 200 px
    CHECK_EQ(countOther(PR_H[0], PR_H[1], 50, PR_H[3], GREEN), 0);
    CHECK_EQ(countOther(PR_H[0] + 50, PR_H[1], 150, PR_H[3], BLUE), 0);
    // vertical: from the bottom
    CHECK_EQ(countOther(PR_V[0], PR_V[1] + 150, PR_V[2], 50, GREEN), 0);
    CHECK_EQ(countOther(PR_V[0], PR_V[1], PR_V[2], 150, BLUE), 0);
    CHECK_EQ(framesWithDrawing(3), 0);
    set(V_A, intValue(75));
    harness::frame();
    CHECK(drawn());
    CHECK_EQ(countOther(PR_H[0], PR_H[1], 150, PR_H[3], GREEN), 0);
    CHECK_EQ(diffWithFullRedraw(), 0);
}

TEST("widgets/progress: values outside of the range are clamped") {
    set(V_A, intValue(150));
    show(PAGE_ID_W_PROGRESS);
    CHECK_EQ(countOther(RECT(PR_H), GREEN), 0);
    set(V_A, intValue(-20));
    harness::frame();
    CHECK_EQ(countOther(RECT(PR_H), BLUE), 0);
}

TEST("widgets/progress: a value far above max fills the whole bar") {
    // (W13: (value - min) * 100 / (max - min) was converted to int, INT_MIN on x86)
    set(V_A, Value(1e10f, VALUE_TYPE_FLOAT));
    show(PAGE_ID_W_PROGRESS);
    CHECK_EQ(countOther(RECT(PR_H), GREEN), 0);
}
