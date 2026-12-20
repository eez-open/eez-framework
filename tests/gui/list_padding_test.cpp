/*
 * eez-framework tests: a List and a Grid lay out their items in the content
 * box, without the border and the padding of the style. gui_list_padding has
 * the style gui_list_padded (border 2 white, padding 8 10 12 6, background
 * accent: the content box is inset by 8 at the left, 10 at the top, 12 at the
 * right and 14 at the bottom), a list of 8 items 100x40 at 0, 0, 200x300, a
 * grid of 8 items 40x40 at 220, 0, 200x200 and a horizontal list with
 * fitItems "single" of 3 items and a gap of 10 at 420, 320, 300x100.
 */

#include "gui_test.h"
#include <eez/gui/scrolling.h>

using namespace gui_test;

static void showListPadding() {
    app()->showPage(PAGE_ID_GUI_LIST_PADDING);
    harness::frame(2);
    harness::advance(400);
}

// index of the list item under the point, -1 if none
static int itemAt(int x, int y) {
    auto widgetCursor = findWidget(x, y, false);
    if (!widgetCursor.widget || widgetCursor.widget->type != WIDGET_TYPE_TEXT) {
        return -1;
    }
    return widgetCursor.iterators[0];
}

// the box of the list item under the point
static Rect itemBoxAt(int x, int y) {
    auto widgetCursor = findWidget(x, y, false);
    return Rect{ widgetCursor.x, widgetCursor.y, widgetCursor.w, widgetCursor.h };
}

// the pixel is the accent color (#2060c0), not the border (white)
static bool isAccent(uint32_t pixel) {
    int r = pixel & 0xFF;
    int b = (pixel >> 16) & 0xFF;
    return r < 0x40 && b > 0xA0;
}

// the pixel is white (the border, the scroll indicator)
static bool isWhite(uint32_t pixel) {
    return (pixel & 0xFFFFFF) == 0xFFFFFF;
}

TEST("gui/list_padding: the items of a list start in the content box") {
    showListPadding();
    auto box = itemBoxAt(50, 30);
    CHECK_EQ(box.x, 8);
    CHECK_EQ(box.y, 10);
    CHECK_EQ(box.w, 100);
    CHECK_EQ(box.h, 40);
    CHECK_EQ(itemAt(50, 51), 1);
    // the border: the items are clipped to the padding box (a touch near an
    // item finds it, so not a point in the padding)
    CHECK_EQ(itemAt(1, 30), -1);
    CHECK_EQ(itemAt(50, 1), -1);
}

TEST("gui/list_padding: an item is clipped to the padding box") {
    showListPadding();
    // item 6 at 250..290 goes into the bottom padding (286..298)
    CHECK_EQ(itemAt(50, 289), 6);
    CHECK_EQ(itemAt(50, 299), -1);
}

TEST("gui/list_padding: the padding has the background of the list") {
    showListPadding();
    CHECK(isAccent(harness::pixel(4, 150)));
    CHECK(isAccent(harness::pixel(150, 150)));
    CHECK(!isAccent(harness::pixel(0, 150)));
}

TEST("gui/list_padding: the items of a grid fill rows of the content box") {
    showListPadding();
    // 180 px wide: 4 items in a row
    auto box = itemBoxAt(232, 15);
    CHECK_EQ(box.x, 228);
    CHECK_EQ(box.y, 10);
    CHECK_EQ(itemAt(273, 15), 1);
    CHECK_EQ(itemAt(232, 55), 4);
    CHECK_EQ(itemAt(221, 15), -1);
    CHECK(isAccent(harness::pixel(415, 100)));
}

TEST("gui/list_padding: with a single item fit an item is as big as the content box") {
    showListPadding();
    auto box = itemBoxAt(450, 350);
    CHECK_EQ(box.x, 428);
    CHECK_EQ(box.y, 330);
    CHECK_EQ(box.w, 280);
    CHECK_EQ(box.h, 76);
    CHECK_EQ(itemAt(424, 350), -1);
}

TEST("gui/list_padding: a list with a single item fit scrolls by one item") {
    showListPadding();
    // dragged left by more than half of the content box, held still and lifted
    press(700, 370);
    for (int i = 1; i <= 6; i++) {
        moveTo(700 - TOUCH_SCROLL_DRAG_THRESHOLD - 180 * i / 6, 370);
    }
    harness::frame(10);
    releaseTouch();
    harness::frame(100);
    auto box = itemBoxAt(450, 350);
    CHECK_EQ(box.x, 428);
    CHECK_EQ(box.w, 280);
    CHECK_EQ(itemAt(450, 350), 1);
}

TEST("gui/list_padding: the scroll indicator is drawn in the padding") {
    showListPadding();
    // 8 items, 6 fit: the indicator (3 px, 2 px from the edge of the padding
    // box) is at 193..195 in the right padding (188..198), from the top padding
    CHECK(isWhite(harness::pixel(194, 5)));
    CHECK(isWhite(harness::pixel(194, 30)));
    CHECK(isAccent(harness::pixel(191, 30)));
}
