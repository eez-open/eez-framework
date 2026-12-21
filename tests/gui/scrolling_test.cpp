/*
 * eez-framework tests: gui/scrolling.cpp, touch scrolling of the List and the
 * Grid (gui_lists page: a list of 20 items of 60 px in 300 px at 0, 0, 400x300,
 * a grid of 60 items 90x60, 4 in a row, at 420, 0, 360x300).
 */

#include "gui_test.h"

#include <eez/gui/scrolling.h>

using namespace gui_test;

static void showLists() {
    app()->showPage(PAGE_ID_GUI_LISTS);
    harness::frame(2);
    harness::advance(400);
}

// index of the list (or grid) item under the point, -1 if none
static int itemAt(int x, int y) {
    auto widgetCursor = findWidget(x, y, false);
    if (!widgetCursor.widget || widgetCursor.widget->type != WIDGET_TYPE_TEXT) {
        return -1;
    }
    return widgetCursor.iterators[0];
}

// first item fully visible at the top of the list
static int listTop() {
    return itemAt(200, 30);
}

static int gridTopLeft() {
    return itemAt(465, 30);
}

// px the finger moves to pass the drag threshold
static const int D = TOUCH_SCROLL_DRAG_THRESHOLD;

// Drags the list by y2 - y1 px: the finger touches the screen at y1, moves by
// the drag threshold (the list takes over the touch there) and then by y2 - y1
// in steps, holds still (no fling) and is lifted.
static void drag(int x, int y1, int y2, bool fling = false) {
    press(x, y1);
    int d = y2 > y1 ? D : -D;
    moveTo(x, y1 + d);
    int steps = 6;
    for (int i = 1; i <= steps; i++) {
        moveTo(x, y1 + d + (y2 - y1) * i / steps);
    }
    if (!fling) {
        // still for more than the velocity window (100 ms)
        harness::frame(10);
    }
    releaseTouch();
}

static void settle() {
    harness::frame(100);
}

TEST("gui/scrolling: the list shows its first items") {
    showLists();
    CHECK_EQ(listTop(), 0);
    CHECK_EQ(itemAt(200, 270), 4);
    CHECK_EQ(gridTopLeft(), 0);
    CHECK_EQ(itemAt(735, 30), 3);
    CHECK_EQ(itemAt(465, 90), 4);
}

TEST("gui/scrolling: a tap on a list item executes its action with the item index") {
    showLists();
    tap(200, 90);
    CHECK_EQ(g_actions.listItem, 1);
    CHECK_EQ(g_actions.listItemIndex, 1);
}

TEST("gui/scrolling: a tap on a grid item executes its action with the item index") {
    showLists();
    tap(555, 90);
    CHECK_EQ(g_actions.gridItem, 1);
    CHECK_EQ(g_actions.gridItemIndex, 5);
}

TEST("gui/scrolling: the touch down of a list item is delayed, a button outside of lists is pressed at once") {
    showLists();
    harness::touch(600, 430);
    harness::frame(4);
    CHECK(g_activeWidget.widget != nullptr);
    releaseTouch();
    harness::advance(400);

    harness::touch(200, 90);
    harness::frame(4);
    // the list can still take over the touch
    CHECK(g_activeWidget.widget == nullptr);
    // after the touch down delay (150 ms)
    harness::frame(9);
    CHECK(g_activeWidget.widget != nullptr);
    releaseTouch();
    CHECK_EQ(g_actions.listItem, 1);
}

TEST("gui/scrolling: dragging the list scrolls it and doesn't click the item") {
    showLists();
    drag(200, 250, 70);
    settle();
    CHECK_EQ(listTop(), 3);
    CHECK_EQ(g_actions.listItem, 0);
}

TEST("gui/scrolling: the list follows the finger while it is dragged") {
    showLists();
    press(200, 250);
    // to the drag threshold: the list takes over the touch, it moves with the
    // finger from here
    moveTo(200, 250 - D);
    CHECK_EQ(listTop(), 0);
    moveTo(200, 250 - D - 60);
    // 60 px up: item 1 is at the top
    CHECK_EQ(itemAt(200, 5), 1);
    moveTo(200, 250 - D - 90);
    // 90 px up: item 1 is half visible at the top, item 2 below it
    CHECK_EQ(itemAt(200, 40), 2);
    harness::frame(10);
    releaseTouch();
}

TEST("gui/scrolling: a finger move below the drag threshold is a tap") {
    showLists();
    press(200, 90);
    moveTo(200, 98);
    releaseTouch();
    CHECK_EQ(g_actions.listItem, 1);
    CHECK_EQ(listTop(), 0);
}

TEST("gui/scrolling: the list settles on an item boundary") {
    showLists();
    // 100 px: nearer to 2 items than to 1
    drag(200, 250, 150);
    settle();
    CHECK_EQ(listTop(), 2);
    CHECK_EQ(itemAt(200, 1), 2);
}

TEST("gui/scrolling: a fling moves the list further after the finger is lifted") {
    showLists();
    drag(200, 280, 160, true);
    int atRelease = itemAt(200, 1);
    settle();
    CHECK(listTop() > 2);
    CHECK(listTop() > atRelease);
}

TEST("gui/scrolling: the list doesn't scroll beyond its end") {
    showLists();
    for (int i = 0; i < 6; i++) {
        drag(200, 290, 10, true);
        settle();
        harness::advance(400);
    }
    // 20 items, 5 visible
    CHECK_EQ(listTop(), 15);
    CHECK_EQ(itemAt(200, 270), 19);
}

TEST("gui/scrolling: the list pulled beyond its start returns to the start") {
    showLists();
    drag(200, 50, 250);
    settle();
    CHECK_EQ(listTop(), 0);
    CHECK_EQ(g_actions.listItem, 0);
}

TEST("gui/scrolling: a tap on a moving list stops it and doesn't click") {
    showLists();
    drag(200, 290, 50, true);
    harness::frame(3);
    int moving = itemAt(200, 150);
    press(200, 150);
    releaseTouch();
    CHECK_EQ(g_actions.listItem, 0);
    int stopped = listTop();
    settle();
    CHECK_EQ(listTop(), stopped);
    CHECK(moving >= 0);
}

TEST("gui/scrolling: the grid scrolls by rows") {
    showLists();
    drag(600, 250, 130);
    settle();
    // two rows of 4 items
    CHECK_EQ(gridTopLeft(), 8);
    CHECK_EQ(listTop(), 0);
}

TEST("gui/scrolling: a horizontal finger move on a vertical list is a tap of the item") {
    // pinned: no list scrolls in that direction, the item gets the touch
    showLists();
    press(100, 90);
    moveTo(200, 92);
    releaseTouch();
    CHECK_EQ(listTop(), 0);
    CHECK_EQ(g_actions.listItem, 1);
}

TEST("gui/scrolling: the list scroll stops when the page is changed") {
    showLists();
    drag(200, 290, 50, true);
    app()->showPage(PAGE_ID_GUI_PAGE_A);
    harness::frame(10);
    app()->showPage(PAGE_ID_GUI_LISTS);
    harness::frame(100);
    CHECK_EQ(g_actions.listItem, 0);
    CHECK(listTop() >= 0);
}

////////////////////////////////////////////////////////////////////////////////
// the scroll indicator of the horizontal list (0, 320, 400x80, 20 items of
// 100 px): 3 px high, 2 px above the bottom (y 395 to 397), 79 px long (the
// track of 396 px * 400 / (400 + 1600 px of scroll))

static const int INDICATOR_Y = 320 + 80 - 2 - 3;

// the pixel at x is of the scroll indicator of the horizontal list (gui_list:
// text #ffffff)
static bool isHorizontalIndicatorPixel(int x, int y = INDICATOR_Y + 1) {
    return (harness::pixel(x, y) & 0xFFFFFF) == 0xFFFFFFu;
}

// as drag, horizontally
static void dragX(int y, int x1, int x2) {
    press(x1, y);
    int d = x2 > x1 ? D : -D;
    moveTo(x1 + d, y);
    int steps = 6;
    for (int i = 1; i <= steps; i++) {
        moveTo(x1 + d + (x2 - x1) * i / steps, y);
    }
    harness::frame(10);
    releaseTouch();
}

TEST("gui/scrolling: a horizontal list shows the scroll indicator at its bottom") {
    showLists();
    // from x 2 to 80
    CHECK(isHorizontalIndicatorPixel(2));
    CHECK(isHorizontalIndicatorPixel(80));
    CHECK(!isHorizontalIndicatorPixel(120));
    CHECK(isHorizontalIndicatorPixel(40, INDICATOR_Y));
    CHECK(isHorizontalIndicatorPixel(40, INDICATOR_Y + 2));
    CHECK(!isHorizontalIndicatorPixel(40, INDICATOR_Y - 2));
}

TEST("gui/scrolling: the scroll indicator follows the position of the horizontal list") {
    showLists();
    dragX(350, 300, 100);
    settle();
    // 200 px of 1600: from x 2 + 317 * 200 / 1600 = 41 to 119
    CHECK(!isHorizontalIndicatorPixel(36));
    CHECK(isHorizontalIndicatorPixel(46));
    CHECK(isHorizontalIndicatorPixel(114));
    CHECK(!isHorizontalIndicatorPixel(124));
}

////////////////////////////////////////////////////////////////////////////////
// a container that scrolls vertically (gui_scroll page: 10 rows of 60 px in a
// container 400x300 at 0, 0), scrolled by pixels

static void showScroll() {
    app()->showPage(PAGE_ID_GUI_SCROLL);
    harness::frame(2);
    harness::advance(400);
}

// the row under the point (its design y / 60), -1 if none
static int rowAt(int x, int y) {
    auto widgetCursor = findWidget(x, y, false);
    if (!widgetCursor.widget || widgetCursor.widget->type != WIDGET_TYPE_TEXT) {
        return -1;
    }
    return widgetCursor.widget->y / 60;
}

TEST("gui/scrolling: a container that scrolls vertically shows its first rows") {
    showScroll();
    CHECK_EQ(rowAt(200, 30), 0);
    CHECK_EQ(rowAt(200, 270), 4);
    // the rows below the container are not found
    CHECK_EQ(rowAt(200, 330), -1);
}

TEST("gui/scrolling: dragging the container scrolls it by pixels") {
    showScroll();
    // 100 px, not moved to a row boundary
    drag(200, 250, 150);
    settle();
    // row 1 from y = -40 to 19, row 2 from 20
    CHECK_EQ(rowAt(200, 19), 1);
    CHECK_EQ(rowAt(200, 20), 2);
    CHECK_EQ(rowAt(200, 295), 6);
}

TEST("gui/scrolling: the container doesn't scroll beyond the end of its content") {
    showScroll();
    drag(200, 290, 10);
    drag(200, 290, 10);
    settle();
    // 600 px of content in 300 px: the last row at the bottom
    CHECK_EQ(rowAt(200, 270), 9);
    CHECK_EQ(rowAt(200, 5), 5);
}

// the position the editor sets for every scrollable widget (the hook is set
// while the test runs)
static int g_editorScrollPosition;

static int editorScrollPosition(const WidgetCursor &) {
    return g_editorScrollPosition;
}

struct EditorScrollHook {
    explicit EditorScrollHook(int position) {
        g_editorScrollPosition = position;
        g_editorScrollPositionHook = editorScrollPosition;
    }
    ~EditorScrollHook() {
        g_editorScrollPositionHook = nullptr;
    }
};

TEST("gui/scrolling: the editor scrolls the container by pixels") {
    showScroll();
    EditorScrollHook hook(130);
    harness::frame(2);
    // row 2 from y = -10 to 49, row 3 from 50
    CHECK_EQ(rowAt(200, 49), 2);
    CHECK_EQ(rowAt(200, 50), 3);
    CHECK_EQ(rowAt(200, 295), 7);
}

TEST("gui/scrolling: the editor doesn't scroll the container beyond the end of its content") {
    showScroll();
    EditorScrollHook hook(1000);
    harness::frame(2);
    // 600 px of content in 300 px: the last row at the bottom
    CHECK_EQ(rowAt(200, 270), 9);
    CHECK_EQ(rowAt(200, 5), 5);
}

TEST("gui/scrolling: a tap on a row of the scrolled container is a tap of that row") {
    showScroll();
    drag(200, 250, 130);
    settle();
    int clicks = 0;
    g_onAction = [&clicks](int actionId) {
        if (actionId == ACTION_ID_GUI_CLICK_A) {
            clicks++;
        }
    };
    tap(200, 30);
    CHECK_EQ(clicks, 1);
    g_onAction = nullptr;
}

TEST("gui/scrolling: a tap near the edge of a row is a tap of the row, not of the scrolling container") {
    showScroll();
    drag(200, 250, 130);
    settle();
    // Scrolled by 100 px: row 4 is from y = 140 to 199, the center of the
    // container is at 200, 150. The point 10, 141 is in row 4, nearer to the
    // center of the container than to the center of the row.
    auto widgetCursor = findWidget(10, 141, true);
    REQUIRE(widgetCursor.widget != nullptr);
    CHECK_EQ((int)widgetCursor.widget->type, (int)WIDGET_TYPE_TEXT);
    CHECK_EQ(widgetCursor.widget->y / 60, 4);

    int clicks = 0;
    g_onAction = [&clicks](int actionId) {
        if (actionId == ACTION_ID_GUI_CLICK_A) {
            clicks++;
        }
    };
    tap(10, 141);
    CHECK_EQ(clicks, 1);
    // the bottom edge of the row above
    tap(390, 139);
    CHECK_EQ(clicks, 2);
    g_onAction = nullptr;

    // the container still scrolls from a touch on a row
    drag(10, 141, 61);
    settle();
    CHECK_EQ(rowAt(200, 141), 5);
}

////////////////////////////////////////////////////////////////////////////////
// the scroll position of a widget that keeps it in its state is kept for the
// page on the stack (WIDGET_MEMORY_SCROLL_POSITION), so it is not lost when
// the widget states are freed

// scrolls the list to item 3 and the grid to row 2 (item 8 at the top left)
static void scrollLists() {
    showLists();
    drag(200, 250, 70);
    settle();
    drag(465, 250, 130);
    settle();
    REQUIRE(listTop() == 3);
    REQUIRE(gridTopLeft() == 8);
}

static void pushAndPop() {
    app()->pushPage(PAGE_ID_GUI_PAGE_A);
    harness::frame(5);
    app()->popPage();
    harness::frame(5);
}

TEST("gui/scrolling: the list and the grid keep their position while another page is on top of them") {
    scrollLists();
    pushAndPop();
    CHECK_EQ(listTop(), 3);
    CHECK_EQ(gridTopLeft(), 8);
}

TEST("gui/scrolling: the scrolling container keeps its position while another page is on top of it") {
    showScroll();
    drag(200, 250, 150);
    settle();
    REQUIRE(rowAt(200, 19) == 1);
    pushAndPop();
    CHECK_EQ(rowAt(200, 19), 1);
    CHECK_EQ(rowAt(200, 20), 2);
}

TEST("gui/scrolling: the list keeps its position under a toast and after it") {
    scrollLists();
    app()->infoMessage("info");
    harness::frame(5);
    REQUIRE(isToastShown());
    CHECK_EQ(listTop(), 3);
    harness::frame(70);
    REQUIRE(!isToastShown());
    CHECK_EQ(listTop(), 3);
}

TEST("gui/scrolling: the list keeps its position after refreshScreen") {
    scrollLists();
    refreshScreen();
    harness::frame(2);
    CHECK_EQ(listTop(), 3);
    CHECK_EQ(gridTopLeft(), 8);
}

TEST("gui/scrolling: the same page pushed again starts at the top, the page below keeps its position") {
    scrollLists();
    app()->pushPage(PAGE_ID_GUI_LISTS);
    harness::frame(5);
    CHECK_EQ(listTop(), 0);
    drag(200, 250, 130);
    settle();
    REQUIRE(listTop() == 2);
    app()->popPage();
    harness::frame(5);
    CHECK_EQ(listTop(), 3);
}

TEST("gui/scrolling: the list scrolled back to the top stays at the top after another page") {
    scrollLists();
    drag(200, 10, 290);
    settle();
    REQUIRE(listTop() == 0);
    pushAndPop();
    CHECK_EQ(listTop(), 0);
    CHECK_EQ(gridTopLeft(), 8);
}

TEST("gui/scrolling: the page shown again with showPage starts at the top") {
    scrollLists();
    app()->showPage(PAGE_ID_GUI_PAGE_A);
    harness::frame(5);
    showLists();
    CHECK_EQ(listTop(), 0);
    CHECK_EQ(gridTopLeft(), 0);
}

TEST("gui/scrolling: the positions of the widgets of freed assets are forgotten") {
    scrollLists();
    app()->getWidgetMemory().forgetAssets(g_mainAssets);
    pushAndPop();
    CHECK_EQ(listTop(), 0);
    CHECK_EQ(gridTopLeft(), 0);
}

////////////////////////////////////////////////////////////////////////////////
// scrollIntoView: the lists that enclose a widget scroll to show all of it
// (e.g. the field that got the encoder focus)

// the widget scrollIntoView is called for: a row of the gui_scroll container
// (its design y / 60) or an item of the gui_lists list (400 px wide)
static int g_intoViewRow;
static bool g_intoViewList;

static void intoViewStep() {
    const WidgetCursor &widgetCursor = g_widgetCursor;
    if (widgetCursor.widget->type != WIDGET_TYPE_TEXT) {
        return;
    }
    bool match = g_intoViewList
        ? widgetCursor.widget->width == 400 && widgetCursor.iterators[0] == g_intoViewRow
        : widgetCursor.widget->y / 60 == g_intoViewRow;
    if (match) {
        scrollIntoView(widgetCursor);
    }
}

static void intoView(int row, bool list = false) {
    g_intoViewRow = row;
    g_intoViewList = list;
    g_findEnclosingScrollLists.count = 0;
    g_findClipRect = Rect();
    forEachWidget(intoViewStep);
    harness::frame(2);
}

TEST("gui/scrolling: scrollIntoView scrolls the container down to the end of a row below the view") {
    showScroll();
    // row 7 is 420 .. 479 in the content: scrolled by 180 px
    intoView(7);
    CHECK_EQ(rowAt(200, 299), 7);
    CHECK_EQ(rowAt(200, 0), 3);
}

TEST("gui/scrolling: scrollIntoView scrolls the container up to the start of a row above the view") {
    showScroll();
    intoView(7);
    // row 1 is 60 .. 119 in the content: scrolled by 60 px
    intoView(1);
    CHECK_EQ(rowAt(200, 0), 1);
    CHECK_EQ(rowAt(200, 299), 5);
}

TEST("gui/scrolling: scrollIntoView doesn't move the container for a row in view") {
    showScroll();
    intoView(4);
    CHECK_EQ(rowAt(200, 0), 0);
    CHECK_EQ(rowAt(200, 299), 4);
}

TEST("gui/scrolling: scrollIntoView scrolls the list by whole items") {
    // gui_scroll_list: items of 70 px in 300 px, item 4 is 280 .. 349 (a
    // List draws, and visits, only the items in view)
    app()->showPage(PAGE_ID_GUI_SCROLL_LIST);
    harness::frame(2);
    harness::advance(400);
    REQUIRE(itemAt(200, 5) == 0);
    // 50 px are missing: one item down, item 4 at 210 .. 279
    intoView(4, true);
    CHECK_EQ(itemAt(200, 5), 1);
    CHECK_EQ(itemAt(200, 275), 4);
}

TEST("gui/scrolling: the container keeps the position of scrollIntoView while another page is on top of it") {
    showScroll();
    intoView(7);
    pushAndPop();
    CHECK_EQ(rowAt(200, 299), 7);
    CHECK_EQ(rowAt(200, 0), 3);
}

////////////////////////////////////////////////////////////////////////////////
// scrollList: the list scrolls by lines (e.g. the list with the encoder focus)

// the list 400x300 of gui_lists or the container 400x300 of gui_scroll
static bool isMainList(const WidgetCursor &widgetCursor) {
    return (widgetCursor.widget->type == WIDGET_TYPE_LIST || widgetCursor.widget->type == WIDGET_TYPE_CONTAINER) &&
        widgetCursor.widget->width == 400 && widgetCursor.widget->height == 300;
}

static int g_scrollListLines;

static void scrollListStep() {
    const WidgetCursor &widgetCursor = g_widgetCursor;
    if (isMainList(widgetCursor) && isTouchScrollableList(widgetCursor)) {
        scrollList(widgetCursor, g_scrollListLines);
    }
}

static void scrollMainList(int lines, int frames = 2) {
    g_scrollListLines = lines;
    g_findEnclosingScrollLists.count = 0;
    g_findClipRect = Rect();
    forEachWidget(scrollListStep);
    harness::frame(frames);
}

TEST("gui/scrolling: scrollList scrolls the list by items") {
    showLists();
    scrollMainList(2);
    CHECK_EQ(listTop(), 2);
    CHECK_EQ(itemAt(200, 270), 6);
    CHECK_EQ(gridTopLeft(), 0);
}

TEST("gui/scrolling: scrollList scrolls back and stops at the start") {
    showLists();
    scrollMainList(3);
    scrollMainList(-1);
    CHECK_EQ(listTop(), 2);
    scrollMainList(-5);
    CHECK_EQ(listTop(), 0);
}

TEST("gui/scrolling: scrollList doesn't scroll the list beyond its end") {
    showLists();
    // 20 items, 5 in view
    scrollMainList(100);
    CHECK_EQ(listTop(), 15);
    CHECK_EQ(itemAt(200, 270), 19);
}

TEST("gui/scrolling: scrollList calls before the next frame add up") {
    showLists();
    scrollMainList(1, 0);
    scrollMainList(2);
    CHECK_EQ(listTop(), 3);
}

TEST("gui/scrolling: scrollList scrolls a container by 64 px per line") {
    showScroll();
    scrollMainList(1);
    // row 1 from y = -4 to 55, row 2 from 56
    CHECK_EQ(rowAt(200, 55), 1);
    CHECK_EQ(rowAt(200, 56), 2);
    // 600 px of content in 300 px: the last row at the bottom
    scrollMainList(10);
    CHECK_EQ(rowAt(200, 270), 9);
    CHECK_EQ(rowAt(200, 5), 5);
}

TEST("gui/scrolling: scrollList moves the list from where touch scroll left it") {
    showLists();
    drag(200, 250, 130);
    settle();
    REQUIRE(listTop() == 2);
    scrollMainList(1);
    CHECK_EQ(listTop(), 3);
}

TEST("gui/scrolling: the list keeps the position of scrollList while another page is on top of it") {
    showLists();
    scrollMainList(3);
    pushAndPop();
    CHECK_EQ(listTop(), 3);
}

////////////////////////////////////////////////////////////////////////////////
// the focused list: its scroll indicator is twice as thick (6 px instead of
// 3 px, 2 px from the right edge of the list 400 px wide)

static bool g_mainListFocused;

static bool mainListIsFocusWidget(const WidgetCursor &widgetCursor) {
    return g_mainListFocused && isMainList(widgetCursor);
}

// the pixel at x is of the scroll indicator (as the pixel in the middle of a
// thin indicator), near the top of the list (the indicator is at the top)
static bool isIndicatorPixel(int x) {
    return (harness::pixel(x, 20) & 0xFFFFFF) == (harness::pixel(396, 20) & 0xFFFFFF);
}

TEST("gui/scrolling: the scroll indicator of the focused list is twice as thick") {
    harness::g_appContextOverrides.isFocusWidget = mainListIsFocusWidget;
    showLists();
    CHECK(isIndicatorPixel(395));
    CHECK(!isIndicatorPixel(393));

    g_mainListFocused = true;
    harness::frame(2);
    CHECK(isIndicatorPixel(392));
    CHECK(!isIndicatorPixel(391));

    // thin again without the focus
    g_mainListFocused = false;
    harness::frame(2);
    CHECK(isIndicatorPixel(395));
    CHECK(!isIndicatorPixel(393));
}

TEST("gui/scrolling: the scroll indicator of the focused container is twice as thick") {
    harness::g_appContextOverrides.isFocusWidget = mainListIsFocusWidget;
    g_mainListFocused = true;
    showScroll();
    CHECK(isIndicatorPixel(392));
    CHECK(!isIndicatorPixel(391));
}

TEST("gui/scrolling: the scroll indicator of the focused list is in the color of the focused state style") {
    harness::g_appContextOverrides.isFocusWidget = mainListIsFocusWidget;
    g_mainListFocused = true;
    showLists();
    // gui_list_focused: error #c00000 (0xBBGGRR)
    CHECK_EQ(harness::pixel(392, 20) & 0xFFFFFF, 0x0000C0u);
    CHECK_EQ(harness::pixel(397, 20) & 0xFFFFFF, 0x0000C0u);

    // without the focus in the color of gui_list: text #ffffff
    g_mainListFocused = false;
    harness::frame(2);
    CHECK_EQ(harness::pixel(396, 20) & 0xFFFFFF, 0xFFFFFFu);
}
