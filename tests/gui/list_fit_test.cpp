/*
 * eez-framework tests: the items of a List keep the size of the item widget
 * across the List, with LIST_WIDGET_FIT_ITEMS_ALL all of them fill the List, with
 * LIST_WIDGET_FIT_ITEMS_SINGLE an item is as big as the List. gui_list_fit
 * has a list of 8 items 100x40 at 0, 0, 200x300 (narrow), a list with
 * fitItems "all" of 8 items 100x60 at 220, 0, 100x300 (smaller), a horizontal
 * list with fitItems "all" of 3 items 20x50 and a gap of 10 at 0, 320, 400x100
 * (bigger) and a horizontal list with fitItems "single" of 3 items 50x40 and a
 * gap of 10 at 420, 320, 300x100 (single).
 */

#include "gui_test.h"
#include <eez/gui/scrolling.h>

using namespace gui_test;

static void showListFit() {
    app()->showPage(PAGE_ID_GUI_LIST_FIT);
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

TEST("gui/list_fit: an item of a vertical list is as wide as the item widget") {
    showListFit();
    // the item widget is 100 px wide, the list 200 px
    CHECK_EQ(itemAt(50, 20), 0);
    CHECK_EQ(itemAt(99, 60), 1);
    CHECK_EQ(itemAt(150, 20), -1);
    auto box = itemBoxAt(50, 20);
    CHECK_EQ(box.x, 0);
    CHECK_EQ(box.w, 100);
    CHECK_EQ(box.h, 40);
}

TEST("gui/list_fit: smaller items fill the list, they differ by at most 1 px") {
    showListFit();
    // 8 items in 300 px: item i starts at i * 300 / 8 (0, 37, 75, 112, ...)
    CHECK_EQ(itemAt(270, 0), 0);
    CHECK_EQ(itemAt(270, 36), 0);
    CHECK_EQ(itemAt(270, 38), 1);
    CHECK_EQ(itemAt(270, 74), 1);
    CHECK_EQ(itemAt(270, 76), 2);
    CHECK_EQ(itemAt(270, 263), 7);
    CHECK_EQ(itemAt(270, 299), 7);
    auto box = itemBoxAt(270, 0);
    CHECK_EQ(box.w, 100);
    CHECK_EQ(box.h, 37);
    box = itemBoxAt(270, 75);
    CHECK_EQ(box.y, 75);
    CHECK_EQ(box.h, 37);
    box = itemBoxAt(270, 299);
    CHECK_EQ(box.y, 262);
    CHECK_EQ(box.h, 38);
}

TEST("gui/list_fit: bigger items fill a horizontal list with the gaps between them") {
    showListFit();
    // 3 items in 400 px with gaps of 10: item i starts at i * 410 / 3 (0, 136,
    // 273) and ends 10 px before the next one
    auto box = itemBoxAt(0, 320);
    CHECK_EQ(box.x, 0);
    CHECK_EQ(box.y, 320);
    CHECK_EQ(box.w, 126);
    // as high as the item widget, the list is 100 px high
    CHECK_EQ(box.h, 50);
    CHECK_EQ(itemAt(125, 369), 0);
    CHECK_EQ(itemAt(125, 419), -1);
    CHECK_EQ(itemAt(130, 330), -1);
    CHECK_EQ(itemAt(136, 330), 1);
    CHECK_EQ(itemAt(262, 330), 1);
    CHECK_EQ(itemAt(274, 330), 2);
    box = itemBoxAt(399, 330);
    CHECK_EQ(box.x, 273);
    CHECK_EQ(box.w, 127);
}

TEST("gui/list_fit: a list whose items fit doesn't scroll") {
    showListFit();
    // dragged up by 100 px: the items stay
    press(270, 250);
    for (int i = 1; i <= 6; i++) {
        moveTo(270, 250 - TOUCH_SCROLL_DRAG_THRESHOLD - 100 * i / 6);
    }
    harness::frame(10);
    releaseTouch();
    harness::frame(100);
    CHECK_EQ(itemAt(270, 0), 0);
    CHECK_EQ(itemAt(270, 299), 7);
}

TEST("gui/list_fit: with a single item fit an item is as big as the list") {
    showListFit();
    auto box = itemBoxAt(430, 330);
    CHECK_EQ(box.x, 420);
    CHECK_EQ(box.y, 320);
    CHECK_EQ(box.w, 300);
    CHECK_EQ(box.h, 100);
    CHECK_EQ(itemAt(719, 419), 0);
}

TEST("gui/list_fit: a list with a single item fit scrolls by one item") {
    showListFit();
    // dragged left by more than half of the list, held still and lifted
    press(700, 370);
    for (int i = 1; i <= 6; i++) {
        moveTo(700 - TOUCH_SCROLL_DRAG_THRESHOLD - 200 * i / 6, 370);
    }
    harness::frame(10);
    releaseTouch();
    harness::frame(100);
    auto box = itemBoxAt(430, 330);
    CHECK_EQ(box.x, 420);
    CHECK_EQ(box.w, 300);
    CHECK_EQ(itemAt(430, 330), 1);
}
