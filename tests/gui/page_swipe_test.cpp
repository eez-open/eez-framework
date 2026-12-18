/*
 * eez-framework tests: gui/page_swipe.cpp, the pages changed by dragging the
 * screen with a finger, and the animation held at a position
 * (display::setAnimationPosition, cancelAnimation).
 *
 * The swipes go from gui_page_a (black, buttons in accent) to gui_page_light
 * (white) or gui_page_b; gui_lists has a vertical list at 0, 0, 400x300.
 */

#include <atomic>
#include <thread>

#include "gui_test.h"

#include <eez/gui/scrolling.h>

using namespace gui_test;

// where the finger is, as the touch pipeline read it last (harness/app.cpp)
extern int g_last_touch_x;
extern int g_last_touch_y;

static const uint32_t BLACK = 0x000000;
static const uint32_t WHITE = 0xFFFFFF;
static const uint32_t ACCENT = 0xC06020; // #2060c0
static const uint32_t ERROR = 0x0000C0;  // #c00000

// color of the presented pixel without alpha (0xBBGGRR), also during an
// animation
static uint32_t shown(int x, int y) {
    return harness::presentedPixel(x, y) & 0xFFFFFF;
}

// what the app context was asked and what it did
struct Swipe {
    int downCount;      // getPageSwipeStack calls at touch down (the finger is where it touched the screen)
    int canCount;       // getPageSwipeStack calls after the finger has moved
    int direction;      // of the last getPageSwipeStack after the finger has moved
    int x;
    int y;
    int widgetX;        // the widget found at the touch down, -1: none
    int widgetW;
    int changeCount;    // onShownStackChanged calls
    int accept;         // the direction with a stack, -1: every direction, -2: none
    PageStack *stack;   // the stack the swipe shows
};
static Swipe g_swipe;

static float g_animationDuration;

// the stack with gui_page_light as the root page
static PageStack g_sideStack;

// the app context takes the swipes: from the main stack to the side stack and
// back; the pages move on their own for the duration (0: they don't) after the
// finger is lifted
static void enableSwipe(int accept = -1, float animationDuration = 0.15f) {
    g_swipe = Swipe();
    g_swipe.accept = accept;
    g_sideStack.setRootPage(PAGE_ID_GUI_PAGE_LIGHT);

    harness::g_appContextOverrides.getPageSwipeStack = [](int direction, const WidgetCursor &foundWidget, int x, int y) -> PageStack * {
        if (g_last_touch_x == x && g_last_touch_y == y) {
            g_swipe.downCount++;
        } else {
            g_swipe.canCount++;
            g_swipe.direction = direction;
            g_swipe.x = x;
            g_swipe.y = y;
            g_swipe.widgetX = foundWidget.widget ? foundWidget.x : -1;
            g_swipe.widgetW = foundWidget.widget ? foundWidget.w : -1;
        }
        if (g_swipe.accept != -1 && g_swipe.accept != direction) {
            return nullptr;
        }
        return app()->isMainStackShown() ? &g_sideStack : &app()->getMainStack();
    };
    harness::g_appContextOverrides.onShownStackChanged = [](PageStack &from, PageStack &to) {
        g_swipe.changeCount++;
    };

    g_animationDuration = animationDuration;
    g_hooks.getDefaultAnimationDuration = []() { return g_animationDuration; };
}

static void showPageA() {
    app()->showPage(PAGE_ID_GUI_PAGE_A);
    harness::frame(2);
    harness::advance(400);
}

static void showLists() {
    app()->showPage(PAGE_ID_GUI_LISTS);
    harness::frame(2);
    harness::advance(400);
}

// px the finger moves to pass the drag threshold
static const int D = TOUCH_SCROLL_DRAG_THRESHOLD;

// The finger touches the screen at x, y and moves by D px (to the drag
// threshold) in the direction (dx, dy: -1, 0 or 1): a swipe takes over the
// touch there and the pages start to move from there, in the third frame.
static void startDrag(int x, int y, int dx, int dy) {
    press(x, y);
    moveTo(x + D * dx, y + D * dy);
}

// the finger moves on to `offset` px from where the swipe took over the touch
static void dragTo(int x, int y, int dx, int dy, int offset) {
    moveTo(x + (D + offset) * dx, y + (D + offset) * dy);
}

// the finger stays still for more than the velocity window (100 ms): no flick
static void hold() {
    harness::frame(10);
}

static void settle() {
    harness::frame(40);
}

// the list of gui_lists dragged by 3 items (180 px) toward its end, at rest
// after it
static void scrollListBy3() {
    press(200, 250);
    moveTo(200, 250 - D);
    for (int step = 1; step <= 6; step++) {
        moveTo(200, 250 - D - 30 * step);
    }
    hold();
    releaseTouch();
    harness::frame(100);
    harness::advance(400);
}

// first item fully visible at the top of the list of gui_lists
static int listTop() {
    auto widgetCursor = findWidget(200, 30, false);
    if (!widgetCursor.widget || widgetCursor.widget->type != WIDGET_TYPE_TEXT) {
        return -1;
    }
    return widgetCursor.iterators[0];
}

// an empty place of gui_page_a
static const int EMPTY_X = 600, EMPTY_Y = 200;

////////////////////////////////////////////////////////////////////////////////
// who gets the touch

TEST("gui/page_swipe: a dragged finger changes no page when the app context doesn't take the swipe") {
    showPageA();
    startDrag(EMPTY_X, EMPTY_Y, 0, 1);
    dragTo(EMPTY_X, EMPTY_Y, 0, 1, 200);
    CHECK(!isPageSwipeActive());
    releaseTouch();
    CHECK_EQ(activePageId(), (int)PAGE_ID_GUI_PAGE_A);
}

TEST("gui/page_swipe: the app context is asked for the direction of the finger once, when it passes the drag threshold") {
    showPageA();
    enableSwipe(-2);
    press(EMPTY_X, EMPTY_Y);
    moveTo(EMPTY_X + 5, EMPTY_Y + D - 1);
    CHECK_EQ(g_swipe.canCount, 0);
    moveTo(EMPTY_X + 5, EMPTY_Y + D);
    CHECK_EQ(g_swipe.canCount, 1);
    CHECK_EQ(g_swipe.direction, (int)SWIPE_DIRECTION_DOWN);
    // where the finger touched the screen
    CHECK_EQ(g_swipe.x, EMPTY_X);
    CHECK_EQ(g_swipe.y, EMPTY_Y);
    // refused: not asked again in this touch
    moveTo(EMPTY_X + 5, EMPTY_Y + 100);
    moveTo(EMPTY_X + 200, EMPTY_Y + 100);
    CHECK_EQ(g_swipe.canCount, 1);
    CHECK_EQ(g_swipe.changeCount, 0);
    CHECK(!isPageSwipeActive());
    releaseTouch();
    CHECK_EQ(activePageId(), (int)PAGE_ID_GUI_PAGE_A);
}

TEST("gui/page_swipe: the direction is the one in which the finger moved more") {
    showPageA();
    enableSwipe(-2);
    static const struct {
        int dx;
        int dy;
        int direction;
    } cases[] = {
        { -D, 10, SWIPE_DIRECTION_LEFT },
        { D, -10, SWIPE_DIRECTION_RIGHT },
        { 10, -D, SWIPE_DIRECTION_UP },
        { -10, D, SWIPE_DIRECTION_DOWN },
    };
    int n = 0;
    for (auto &c : cases) {
        press(EMPTY_X, EMPTY_Y);
        moveTo(EMPTY_X + c.dx, EMPTY_Y + c.dy);
        releaseTouch();
        harness::advance(400);
        CHECK_EQ(g_swipe.canCount, ++n);
        CHECK_EQ(g_swipe.direction, c.direction);
    }
}

TEST("gui/page_swipe: the app context is not asked when the finger moves more than about 27 degrees off the axis") {
    showPageA();
    enableSwipe();
    static const struct {
        int dx;
        int dy;
    } cases[] = {
        { D, D / 2 + 1 },
        { -(D / 2 + 1), -D },
        { D, -D },
    };
    for (auto &c : cases) {
        press(EMPTY_X, EMPTY_Y);
        moveTo(EMPTY_X + c.dx, EMPTY_Y + c.dy);
        // and not later in this touch
        moveTo(EMPTY_X + c.dx, EMPTY_Y + c.dy + 200);
        CHECK(!isPageSwipeActive());
        releaseTouch();
        harness::advance(400);
    }
    CHECK_EQ(g_swipe.canCount, 0);
    CHECK_EQ(activePageId(), (int)PAGE_ID_GUI_PAGE_A);

    // at most about 27 degrees off it
    press(EMPTY_X, EMPTY_Y);
    moveTo(EMPTY_X + D / 2, EMPTY_Y + D);
    CHECK_EQ(g_swipe.canCount, 1);
    CHECK(isPageSwipeActive());
    releaseTouch();
    settle();
}

TEST("gui/page_swipe: a tap in which the finger moves less than the drag threshold clicks the button") {
    showPageA();
    enableSwipe();
    // still on the button
    press(A_BTN1_X, A_BTN1_Y);
    moveTo(A_BTN1_X + 10, A_BTN1_Y + D - 1);
    CHECK_EQ(g_swipe.canCount, 0);
    CHECK(!isPageSwipeActive());
    releaseTouch();
    CHECK_EQ(g_actions.clickA, 1);
    CHECK_EQ(activePageId(), (int)PAGE_ID_GUI_PAGE_A);
}

TEST("gui/page_swipe: the pressed button is released without its action and the pages are changed one frame later") {
    showPageA();
    enableSwipe();
    // the finger stays on the button: pressed after the touch down delay
    // (150 ms)
    press(A_BTN1_X, A_BTN1_Y);
    harness::frame(9);
    CHECK_EQ(shown(A_BTN1_X - 60, A_BTN1_Y), ERROR);

    harness::touch(A_BTN1_X, A_BTN1_Y + D);
    harness::frame(1);
    // the swipe took over the touch
    CHECK_EQ(g_swipe.canCount, 1);
    // with the button found at the touch down
    CHECK_EQ(g_swipe.widgetX, 20);
    CHECK_EQ(g_swipe.widgetW, 200);
    CHECK(isPageSwipeActive());
    CHECK(g_activeWidget.widget == nullptr);
    CHECK_EQ(g_swipe.changeCount, 0);

    // the frame with the button released
    harness::frame(1);
    CHECK_EQ(g_swipe.changeCount, 0);
    CHECK_EQ(shown(A_BTN1_X - 60, A_BTN1_Y), ACCENT);

    harness::frame(1);
    CHECK_EQ(g_swipe.changeCount, 1);
    CHECK_EQ(activePageId(), (int)PAGE_ID_GUI_PAGE_LIGHT);
    // the new page is not over the button yet
    CHECK_EQ(shown(A_BTN1_X - 60, A_BTN1_Y), ACCENT);

    // and it pushes the button (20, 20, 200x60) down
    dragTo(A_BTN1_X, A_BTN1_Y, 0, 1, 40);
    CHECK_EQ(shown(A_BTN1_X - 60, 39), WHITE);
    CHECK_EQ(shown(A_BTN1_X - 60, 50), BLACK);
    CHECK_EQ(shown(A_BTN1_X - 60, 40 + A_BTN1_Y), ACCENT);

    hold();
    releaseTouch();
    settle();
    CHECK_EQ(g_actions.clickA, 0);
}

TEST("gui/page_swipe: a canceled swipe doesn't click the button it started on") {
    showPageA();
    enableSwipe();
    startDrag(A_BTN1_X, A_BTN1_Y, 0, 1);
    dragTo(A_BTN1_X, A_BTN1_Y, 0, 1, 5);
    // back on the button
    moveTo(A_BTN1_X, A_BTN1_Y);
    hold();
    releaseTouch();
    settle();
    CHECK_EQ(g_swipe.changeCount, 2);
    CHECK_EQ(activePageId(), (int)PAGE_ID_GUI_PAGE_A);
    CHECK_EQ(g_actions.clickA, 0);
}

TEST("gui/page_swipe: a tap still clicks the button when the app context takes swipes") {
    showPageA();
    enableSwipe();
    tap(A_BTN1_X, A_BTN1_Y);
    CHECK_EQ(g_actions.clickA, 1);
    CHECK_EQ(g_swipe.canCount, 0);
}

////////////////////////////////////////////////////////////////////////////////
// the widget under the finger is not pressed when the finger starts a swipe

TEST("gui/page_swipe: the app context is asked at touch down if a swipe can start there, for every direction") {
    showPageA();
    enableSwipe(-2);
    press(EMPTY_X, EMPTY_Y);
    CHECK_EQ(g_swipe.downCount, 4);
    CHECK_EQ(g_swipe.canCount, 0);
    releaseTouch();
    harness::advance(400);

    // until one is taken
    enableSwipe();
    press(EMPTY_X, EMPTY_Y);
    CHECK_EQ(g_swipe.downCount, 1);
    releaseTouch();
    harness::advance(400);

    enableSwipe(SWIPE_DIRECTION_DOWN);
    press(EMPTY_X, EMPTY_Y);
    CHECK_EQ(g_swipe.downCount, 4);
    releaseTouch();
}

TEST("gui/page_swipe: the button under the finger is never drawn pressed when the finger starts a swipe") {
    showPageA();
    enableSwipe();
    harness::touch(A_BTN1_X, A_BTN1_Y);
    for (int i = 0; i < 2; i++) {
        harness::frame(1);
        CHECK(g_activeWidget.widget == nullptr);
        CHECK_EQ(shown(A_BTN1_X - 60, A_BTN1_Y), ACCENT);
    }

    harness::touch(A_BTN1_X, A_BTN1_Y + D);
    harness::frame(1);
    CHECK(isPageSwipeActive());
    for (int i = 0; i < 3; i++) {
        CHECK(g_activeWidget.widget == nullptr);
        CHECK_EQ(shown(A_BTN1_X - 60, A_BTN1_Y), ACCENT);
        harness::frame(1);
    }
    CHECK_EQ(g_swipe.changeCount, 1);

    hold();
    releaseTouch();
    settle();
    CHECK_EQ(g_actions.clickA, 0);
}

TEST("gui/page_swipe: the button under a finger that stays on it is drawn pressed after the touch down delay") {
    showPageA();
    enableSwipe();
    harness::touch(A_BTN1_X, A_BTN1_Y);
    // The touch down in the first frame. The touch events of a finger that
    // doesn't move come every 32 ms: 144 ms after the touch down the button
    // is not pressed yet (the delay is 150 ms).
    harness::frame(10);
    CHECK(g_activeWidget.widget == nullptr);
    CHECK_EQ(shown(A_BTN1_X - 60, A_BTN1_Y), ACCENT);
    // the event of 160 ms: the button gets the touch down, drawn in the next
    // frame
    harness::frame(2);
    CHECK(g_activeWidget.widget != nullptr);
    harness::frame(1);
    CHECK_EQ(shown(A_BTN1_X - 60, A_BTN1_Y), ERROR);

    releaseTouch();
    CHECK_EQ(g_actions.clickA, 1);
    CHECK_EQ(shown(A_BTN1_X - 60, A_BTN1_Y), ACCENT);
}

TEST("gui/page_swipe: the button is pressed at once where the app context takes no swipe") {
    showPageA();
    enableSwipe(-2);
    harness::touch(A_BTN1_X, A_BTN1_Y);
    harness::frame(1);
    CHECK(g_activeWidget.widget != nullptr);
    harness::frame(1);
    CHECK_EQ(shown(A_BTN1_X - 60, A_BTN1_Y), ERROR);
    releaseTouch();
    CHECK_EQ(g_actions.clickA, 1);
}

TEST("gui/page_swipe: the button is pressed when the finger passes the drag threshold in a direction without a swipe") {
    showPageA();
    enableSwipe(SWIPE_DIRECTION_DOWN);
    harness::touch(A_BTN1_X, A_BTN1_Y);
    harness::frame(1);
    CHECK(g_activeWidget.widget == nullptr);

    // to the right, 16 ms after the touch down
    harness::touch(A_BTN1_X + D, A_BTN1_Y);
    harness::frame(1);
    CHECK_EQ(g_swipe.canCount, 1);
    CHECK(!isPageSwipeActive());
    CHECK(g_activeWidget.widget != nullptr);
    harness::frame(1);
    CHECK_EQ(shown(A_BTN1_X - 60, A_BTN1_Y), ERROR);

    releaseTouch();
    CHECK_EQ(g_actions.clickA, 1);
    CHECK_EQ(activePageId(), (int)PAGE_ID_GUI_PAGE_A);
}

TEST("gui/page_swipe: a quick tap draws the button pressed once and clicks it") {
    showPageA();
    enableSwipe();
    harness::touch(A_BTN1_X, A_BTN1_Y);
    harness::frame(1);
    harness::release();
    // the touch down now, the touch up in the next GUI tick
    harness::frame(1);
    CHECK(g_activeWidget.widget != nullptr);
    CHECK_EQ(g_actions.clickA, 0);
    harness::frame(1);
    CHECK_EQ(shown(A_BTN1_X - 60, A_BTN1_Y), ERROR);
    harness::frame(2);
    CHECK_EQ(g_actions.clickA, 1);
    CHECK_EQ(shown(A_BTN1_X - 60, A_BTN1_Y), ACCENT);
}

TEST("gui/page_swipe: no swipe after the long touch time") {
    showPageA();
    enableSwipe();
    press(A_BTN1_X, A_BTN1_Y);
    harness::advance(1100);
    harness::frame(4);
    moveTo(A_BTN1_X, A_BTN1_Y + 100);
    CHECK_EQ(g_swipe.canCount, 0);
    releaseTouch();
    CHECK_EQ(activePageId(), (int)PAGE_ID_GUI_PAGE_A);
}

////////////////////////////////////////////////////////////////////////////////
// the pages follow the finger

TEST("gui/page_swipe: swipe down, the new page comes in from above and pushes the old one down") {
    showPageA();
    enableSwipe();
    startDrag(EMPTY_X, EMPTY_Y, 0, 1);
    dragTo(EMPTY_X, EMPTY_Y, 0, 1, 100);
    CHECK(isPageSwipeActive());
    CHECK_EQ(shown(EMPTY_X, 99), WHITE);
    CHECK_EQ(shown(EMPTY_X, 100), BLACK);
    // button A1 (20, 20, 200x60) is 100 px lower
    CHECK_EQ(shown(A_BTN1_X - 60, 110), BLACK);
    CHECK_EQ(shown(A_BTN1_X - 60, 100 + A_BTN1_Y), ACCENT);

    // and back up with the finger
    dragTo(EMPTY_X, EMPTY_Y, 0, 1, 30);
    CHECK_EQ(shown(EMPTY_X, 29), WHITE);
    CHECK_EQ(shown(EMPTY_X, 30), BLACK);
    CHECK_EQ(shown(A_BTN1_X - 60, 40), BLACK);
    CHECK_EQ(shown(A_BTN1_X - 60, 30 + A_BTN1_Y), ACCENT);
}

TEST("gui/page_swipe: swipe up, the new page comes in from below") {
    showPageA();
    enableSwipe();
    startDrag(EMPTY_X, 400, 0, -1);
    dragTo(EMPTY_X, 400, 0, -1, 100);
    CHECK_EQ(shown(EMPTY_X, 379), BLACK);
    CHECK_EQ(shown(EMPTY_X, 380), WHITE);
    // the old page is 100 px higher: its "Off" button (20, 120, 200x60) is
    // where button A1 was
    CHECK_EQ(shown(A_DISABLED_X - 60, 10), BLACK);
    CHECK_EQ(shown(A_DISABLED_X - 60, A_DISABLED_Y - 100), ACCENT);
}

TEST("gui/page_swipe: swipe right, the new page comes in from the left") {
    showPageA();
    enableSwipe();
    startDrag(300, 400, 1, 0);
    dragTo(300, 400, 1, 0, 100);
    CHECK_EQ(shown(99, 400), WHITE);
    CHECK_EQ(shown(100, 400), BLACK);
    // button A1 at x 20 .. 219 is 100 px further right
    CHECK_EQ(shown(110, A_BTN1_Y), BLACK);
    CHECK_EQ(shown(160, A_BTN1_Y), ACCENT);
}

TEST("gui/page_swipe: swipe left, the new page comes in from the right") {
    showPageA();
    enableSwipe();
    startDrag(EMPTY_X, 400, -1, 0);
    dragTo(EMPTY_X, 400, -1, 0, 100);
    CHECK_EQ(shown(699, 400), BLACK);
    CHECK_EQ(shown(700, 400), WHITE);
    // button A2 at x 300 .. 499 is 100 px further left
    CHECK_EQ(shown(190, A_BTN2_Y), BLACK);
    CHECK_EQ(shown(240, A_BTN2_Y), ACCENT);
    CHECK_EQ(shown(410, A_BTN2_Y), BLACK);
}

TEST("gui/page_swipe: the swipe back to the main stack moves the page out and the main page in after it") {
    showPageA();
    enableSwipe();
    app()->showStack(g_sideStack);
    harness::frame(2);
    harness::advance(400);
    CHECK_EQ(shown(A_BTN1_X - 60, A_BTN1_Y), WHITE);

    // up: the main page comes in from below, at 130 px
    startDrag(EMPTY_X, 400, 0, -1);
    CHECK_EQ(activePageId(), (int)PAGE_ID_GUI_PAGE_A);
    dragTo(EMPTY_X, 400, 0, -1, 350);
    CHECK_EQ(shown(EMPTY_X, 129), WHITE);
    CHECK_EQ(shown(EMPTY_X, 130), BLACK);
    CHECK_EQ(shown(A_BTN1_X - 60, 140), BLACK);
    CHECK_EQ(shown(A_BTN1_X - 60, 130 + A_BTN1_Y), ACCENT);
    CHECK_EQ(shown(EMPTY_X, 479), BLACK);

    hold();
    releaseTouch();
    settle();
    CHECK(app()->isMainStackShown());
    CHECK_EQ(shown(A_BTN1_X - 60, A_BTN1_Y), ACCENT);
    // its page stays open
    CHECK_EQ(g_sideStack.getNumPages(), 1);
}

TEST("gui/page_swipe: the pages don't move when the finger goes back beyond where the swipe started") {
    showPageA();
    enableSwipe();
    startDrag(EMPTY_X, EMPTY_Y, 0, 1);
    dragTo(EMPTY_X, EMPTY_Y, 0, 1, 50);
    moveTo(EMPTY_X, EMPTY_Y - 80);
    CHECK_EQ(shown(EMPTY_X, 0), BLACK);
    CHECK_EQ(shown(A_BTN1_X - 60, A_BTN1_Y), ACCENT);
    CHECK(isPageSwipeActive());
}

TEST("gui/page_swipe: the finger at the end of the way doesn't finish the swipe") {
    showPageA();
    enableSwipe();
    startDrag(EMPTY_X, 10, 0, 1);
    // farther than the screen is high (the finger position is not limited to
    // the screen here)
    dragTo(EMPTY_X, 10, 0, 1, 600);
    CHECK(isPageSwipeActive());
    CHECK_EQ(shown(EMPTY_X, 479), WHITE);
    // it can go back
    dragTo(EMPTY_X, 10, 0, 1, 100);
    CHECK_EQ(shown(EMPTY_X, 99), WHITE);
    CHECK_EQ(shown(EMPTY_X, 100), BLACK);
}

////////////////////////////////////////////////////////////////////////////////
// the finger is lifted

TEST("gui/page_swipe: lifted after half of the way, the pages move on to the end") {
    showPageA();
    enableSwipe();
    startDrag(EMPTY_X, 100, 0, 1);
    dragTo(EMPTY_X, 100, 0, 1, 300);
    hold();
    harness::release();
    harness::frame(4);
    // on the way: between 300 px and the end
    CHECK(isPageSwipeActive());
    CHECK_EQ(shown(EMPTY_X, 300), WHITE);
    CHECK_EQ(shown(EMPTY_X, 479), BLACK);
    settle();
    CHECK(!isPageSwipeActive());
    CHECK(!app()->arePagesSliding());
    CHECK_EQ(activePageId(), (int)PAGE_ID_GUI_PAGE_LIGHT);
    CHECK_EQ(g_swipe.changeCount, 1);
    CHECK_EQ(shown(EMPTY_X, 479), WHITE);
}

TEST("gui/page_swipe: lifted before half of the way, the pages move back and the main stack is shown again") {
    showPageA();
    enableSwipe();
    startDrag(EMPTY_X, 100, 0, 1);
    dragTo(EMPTY_X, 100, 0, 1, 100);
    hold();
    harness::release();
    harness::frame(4);
    // on the way back: between 100 px and the start, not changed back yet
    CHECK(isPageSwipeActive());
    CHECK_EQ(shown(EMPTY_X, 0), WHITE);
    CHECK_EQ(shown(EMPTY_X, 100), BLACK);
    CHECK_EQ(g_swipe.changeCount, 1);
    CHECK_EQ(activePageId(), (int)PAGE_ID_GUI_PAGE_LIGHT);
    settle();
    CHECK(!isPageSwipeActive());
    CHECK_EQ(g_swipe.changeCount, 2);
    CHECK(app()->isMainStackShown());
    CHECK_EQ(activePageId(), (int)PAGE_ID_GUI_PAGE_A);
    CHECK_EQ(shown(EMPTY_X, 0), BLACK);
    CHECK_EQ(shown(A_BTN1_X - 60, A_BTN1_Y), ACCENT);
    // the page works again
    harness::advance(400);
    tap(A_BTN1_X, A_BTN1_Y);
    CHECK_EQ(g_actions.clickA, 1);
}

TEST("gui/page_swipe: the new page is never shown alone when a swipe is canceled") {
    // every presented frame of the way back has the old page at the bottom
    showPageA();
    enableSwipe();
    startDrag(EMPTY_X, 100, 0, 1);
    dragTo(EMPTY_X, 100, 0, 1, 100);
    hold();
    harness::release();
    for (int i = 0; i < 40; i++) {
        harness::frame(1);
        CHECK_EQ(shown(EMPTY_X, 479), BLACK);
    }
    CHECK_EQ(activePageId(), (int)PAGE_ID_GUI_PAGE_A);
}

TEST("gui/page_swipe: the old page is not shown again when a swipe is finished") {
    showPageA();
    enableSwipe();
    startDrag(EMPTY_X, 100, 0, 1);
    dragTo(EMPTY_X, 100, 0, 1, 300);
    hold();
    harness::release();
    for (int i = 0; i < 40; i++) {
        harness::frame(1);
        CHECK_EQ(shown(EMPTY_X, 0), WHITE);
    }
    CHECK_EQ(activePageId(), (int)PAGE_ID_GUI_PAGE_LIGHT);
}

TEST("gui/page_swipe: a flick finishes the swipe before half of the way") {
    showPageA();
    enableSwipe();
    press(EMPTY_X, 100);
    harness::touch(EMPTY_X, 100 + D);
    harness::frame(1);
    harness::touch(EMPTY_X, 100 + D + 60);
    harness::frame(1);
    harness::release();
    harness::frame(4);
    CHECK(isPageSwipeActive());
    settle();
    CHECK_EQ(g_swipe.changeCount, 1);
    CHECK_EQ(activePageId(), (int)PAGE_ID_GUI_PAGE_LIGHT);
    CHECK_EQ(shown(EMPTY_X, 479), WHITE);
}

TEST("gui/page_swipe: a flick back cancels the swipe after half of the way") {
    showPageA();
    enableSwipe();
    startDrag(EMPTY_X, 100, 0, 1);
    dragTo(EMPTY_X, 100, 0, 1, 300);
    hold();
    harness::touch(EMPTY_X, 100 + D + 270);
    harness::frame(1);
    harness::touch(EMPTY_X, 100 + D + 240);
    harness::frame(1);
    harness::release();
    settle();
    CHECK_EQ(g_swipe.changeCount, 2);
    CHECK_EQ(activePageId(), (int)PAGE_ID_GUI_PAGE_A);
    CHECK_EQ(shown(EMPTY_X, 0), BLACK);
}

TEST("gui/page_swipe: the pages don't move on their own when the default animation duration is 0") {
    showPageA();
    enableSwipe(-1, 0);
    startDrag(EMPTY_X, 100, 0, 1);
    dragTo(EMPTY_X, 100, 0, 1, 300);
    // the finger moves them
    CHECK_EQ(shown(EMPTY_X, 299), WHITE);
    CHECK_EQ(shown(EMPTY_X, 300), BLACK);
    hold();
    harness::release();
    harness::frame(3);
    CHECK(!isPageSwipeActive());
    CHECK_EQ(activePageId(), (int)PAGE_ID_GUI_PAGE_LIGHT);
    CHECK_EQ(g_swipe.changeCount, 1);
    CHECK_EQ(shown(EMPTY_X, 479), WHITE);

    // and back at once when canceled
    harness::advance(400);
    app()->showMainStack();
    harness::frame(2);
    harness::advance(400);
    startDrag(EMPTY_X, 100, 0, 1);
    dragTo(EMPTY_X, 100, 0, 1, 100);
    hold();
    harness::release();
    harness::frame(3);
    CHECK(!isPageSwipeActive());
    CHECK_EQ(g_swipe.changeCount, 4);
    CHECK_EQ(activePageId(), (int)PAGE_ID_GUI_PAGE_A);
    CHECK_EQ(shown(EMPTY_X, 0), BLACK);
}

TEST("gui/page_swipe: the pages that still move are at their end when another touch starts") {
    showPageA();
    enableSwipe();
    g_sideStack.setRootPage(PAGE_ID_GUI_PAGE_B);
    startDrag(EMPTY_X, EMPTY_Y, 0, 1);
    dragTo(EMPTY_X, EMPTY_Y, 0, 1, 100);
    hold();
    harness::release();
    harness::frame(2);
    // page B is on its way out, page A gets the touch
    CHECK_EQ(activePageId(), (int)PAGE_ID_GUI_PAGE_B);
    harness::touch(A_BTN1_X, A_BTN1_Y);
    harness::frame(1);
    CHECK(!isPageSwipeActive());
    CHECK_EQ(activePageId(), (int)PAGE_ID_GUI_PAGE_A);
    harness::frame(2);
    harness::release();
    harness::frame(4);
    CHECK_EQ(g_actions.clickA, 1);
}

TEST("gui/page_swipe: a touch where the finger was just lifted doesn't stop the pages") {
    // the touch controller lost the finger for a moment
    showPageA();
    enableSwipe();
    startDrag(EMPTY_X, 100, 0, 1);
    dragTo(EMPTY_X, 100, 0, 1, 100);
    harness::advance(400);
    dragTo(EMPTY_X, 100, 0, 1, 300);
    harness::release();
    harness::frame(2);
    CHECK(isPageSwipeActive());
    harness::touch(EMPTY_X, 100 + D + 302);
    harness::frame(2);
    CHECK(isPageSwipeActive());
    settle();
    CHECK(getFoundWidgetAtDown().widget == nullptr);
    harness::release();
    harness::frame(4);
    CHECK_EQ(activePageId(), (int)PAGE_ID_GUI_PAGE_LIGHT);
}

TEST("gui/page_swipe: the next swipe can start while the pages of the last one still move") {
    showPageA();
    enableSwipe();
    startDrag(EMPTY_X, 100, 0, 1);
    dragTo(EMPTY_X, 100, 0, 1, 300);
    harness::release();
    harness::frame(2);
    CHECK(isPageSwipeActive());
    CHECK(!app()->isMainStackShown());
    // up: the main stack again (away from where the finger was lifted, so it is
    // not an accidental double tap)
    startDrag(EMPTY_X - 100, 400, 0, -1);
    CHECK(app()->isMainStackShown());
    dragTo(EMPTY_X - 100, 400, 0, -1, 300);
    harness::release();
    settle();
    CHECK(app()->isMainStackShown());
    CHECK_EQ(activePageId(), (int)PAGE_ID_GUI_PAGE_A);
}

TEST("gui/page_swipe: a finger lifted before the stack is shown still flicks it") {
    // the touch up comes in the frame after the swipe took over the touch
    showPageA();
    enableSwipe();
    press(EMPTY_X, 100);
    harness::touch(EMPTY_X, 160);
    harness::frame(1);
    CHECK(isPageSwipeActive());
    CHECK_EQ(g_swipe.changeCount, 0);
    harness::release();
    harness::frame(1);
    CHECK_EQ(g_swipe.changeCount, 0);
    settle();
    CHECK_EQ(g_swipe.changeCount, 1);
    CHECK_EQ(activePageId(), (int)PAGE_ID_GUI_PAGE_LIGHT);
}

TEST("gui/page_swipe: the swipe is canceled when no touch event comes for 1 s") {
    // the touch up is lost: the event handling is disabled when it comes
    showPageA();
    enableSwipe();
    startDrag(EMPTY_X, 100, 0, 1);
    dragTo(EMPTY_X, 100, 0, 1, 100);
    g_hooks.isEventHandlingDisabled = []() { return true; };
    harness::release();
    harness::frame(30);
    CHECK(isPageSwipeActive());
    CHECK_EQ(shown(EMPTY_X, 99), WHITE);
    CHECK_EQ(shown(EMPTY_X, 100), BLACK);
    harness::frame(40);
    settle();
    CHECK(!isPageSwipeActive());
    CHECK_EQ(activePageId(), (int)PAGE_ID_GUI_PAGE_A);
}

TEST("gui/page_swipe: the swipe is over when the pages are changed by something else") {
    showPageA();
    enableSwipe();
    startDrag(EMPTY_X, 100, 0, 1);
    dragTo(EMPTY_X, 100, 0, 1, 100);

    app()->pushPage(PAGE_ID_GUI_PAGE_B);
    harness::frame(1);
    CHECK(!isPageSwipeActive());

    // the finger does nothing anymore
    dragTo(EMPTY_X, 100, 0, 1, 300);
    hold();
    releaseTouch();
    settle();
    CHECK_EQ(g_swipe.changeCount, 1);
    CHECK_EQ(activePageId(), (int)PAGE_ID_GUI_PAGE_B);
    CHECK_EQ(app()->getPreviousPageId(), (int)PAGE_ID_GUI_PAGE_LIGHT);
    // page B works: its button is where it is seen
    harness::advance(400);
    tap(B_BTN1_X, B_BTN1_Y);
    CHECK_EQ(g_actions.clickD, 1);
}

TEST("gui/page_swipe: a page that doesn't stay open is closed only when the swipe is finished") {
    showPageA();
    enableSwipe();
    TestPage page;
    page.closedWhenHidden = true;
    app()->pushPage(PAGE_ID_GUI_PAGE_B, PAGE_ANIMATION_NONE, &page);
    harness::frame(2);
    harness::advance(400);

    startDrag(EMPTY_X, 100, 0, 1);
    dragTo(EMPTY_X, 100, 0, 1, 100);
    hold();
    releaseTouch();
    settle();
    CHECK_EQ(page.closedCount, 0);
    CHECK(app()->getActivePage() == &page);

    harness::advance(400);
    startDrag(EMPTY_X, 100, 0, 1);
    dragTo(EMPTY_X, 100, 0, 1, 300);
    CHECK_EQ(page.closedCount, 0);
    hold();
    releaseTouch();
    settle();
    CHECK_EQ(page.closedCount, 1);
    CHECK_EQ(page.freeCount, 1);
    CHECK_EQ(app()->getMainStack().getNumPages(), 1);
}

////////////////////////////////////////////////////////////////////////////////
// the list under the finger

TEST("gui/page_swipe: the list under the finger scrolls when it can scroll the way the finger moves") {
    showLists();
    enableSwipe();
    // the finger moves up: the list scrolls toward its end
    press(200, 250);
    moveTo(200, 250 - D);
    CHECK_EQ(g_swipe.canCount, 0);
    CHECK(isTouchScrollDragging());
    moveTo(200, 70);
    hold();
    releaseTouch();
    harness::frame(100);
    harness::advance(400);

    // not at its start anymore: the finger that moves down scrolls it back
    press(200, 100);
    moveTo(200, 100 + D);
    CHECK_EQ(g_swipe.canCount, 0);
    CHECK(isTouchScrollDragging());
    hold();
    releaseTouch();
    CHECK(!isPageSwipeActive());
    CHECK_EQ(activePageId(), (int)PAGE_ID_GUI_LISTS);
}

TEST("gui/page_swipe: the swipe takes the touch from a list that is at its start") {
    showLists();
    enableSwipe();
    // the finger moves down: the list can't scroll toward its start
    press(200, 100);
    moveTo(200, 100 + D);
    CHECK_EQ(g_swipe.canCount, 1);
    CHECK_EQ(g_swipe.direction, (int)SWIPE_DIRECTION_DOWN);
    CHECK(isPageSwipeActive());
    CHECK(!isTouchScrollPending());
    CHECK(!isTouchScrollDragging());
    dragTo(200, 100, 0, 1, 300);
    hold();
    releaseTouch();
    settle();
    CHECK_EQ(activePageId(), (int)PAGE_ID_GUI_PAGE_LIGHT);
    // the list item was not clicked
    CHECK_EQ(g_actions.listItem, 0);
}

TEST("gui/page_swipe: the swipe takes the touch from a list that is at its end") {
    showLists();
    enableSwipe();
    // 20 items, 5 in view: 5 drags by 3 items
    for (int i = 0; i < 5; i++) {
        scrollListBy3();
    }
    CHECK_EQ(g_swipe.canCount, 0);

    press(200, 250);
    moveTo(200, 250 - D);
    CHECK_EQ(g_swipe.canCount, 1);
    CHECK_EQ(g_swipe.direction, (int)SWIPE_DIRECTION_UP);
    CHECK(isPageSwipeActive());
    releaseTouch();
    settle();
}

TEST("gui/page_swipe: a finger that moves across the list is asked for a swipe") {
    showLists();
    enableSwipe();
    press(200, 100);
    moveTo(200 + D, 100);
    CHECK_EQ(g_swipe.canCount, 1);
    CHECK_EQ(g_swipe.direction, (int)SWIPE_DIRECTION_RIGHT);
    CHECK(isPageSwipeActive());
    releaseTouch();
    settle();
}

TEST("gui/page_swipe: the list at its start is dragged when the app context doesn't take the swipe") {
    showLists();
    enableSwipe(-2);
    press(200, 100);
    moveTo(200, 100 + D);
    CHECK_EQ(g_swipe.canCount, 1);
    CHECK(!isPageSwipeActive());
    CHECK(isTouchScrollDragging());
    hold();
    releaseTouch();
    harness::frame(100);
    CHECK_EQ(activePageId(), (int)PAGE_ID_GUI_LISTS);
}

////////////////////////////////////////////////////////////////////////////////
// screenshots during an animation

// takes a screenshot on another thread while the frames run here, returns the
// number of frames it took
static int takeScreenshot(const uint8_t *&screenshot, int maxFrames) {
    std::atomic<bool> done(false);
    const uint8_t *result = nullptr;
    std::thread thread([&] {
        result = display::takeScreenshot();
        done = true;
    });
    int frames = 0;
    while (!done && frames < maxFrames) {
        harness::frame();
        frames++;
    }
    if (!done) {
        // let it end
        app()->finishAnimations();
        while (!done) {
            harness::frame();
        }
        frames = -1;
    }
    thread.join();
    screenshot = result;
    return frames;
}

// the RGB of the screenshot pixel as 0xBBGGRR
static uint32_t screenshotPixel(const uint8_t *screenshot, int x, int y) {
    const uint8_t *p = screenshot + 3 * (y * DISPLAY_WIDTH + x);
    return p[0] | (p[1] << 8) | (p[2] << 16);
}

TEST("gui/display: a screenshot waits for the end of a page animation") {
    showPageA();
    g_hooks.getDefaultAnimationDuration = []() { return 0.2f; };
    app()->pushPage(PAGE_ID_GUI_PAGE_LIGHT, PAGE_ANIMATION_SLIDE_LEFT);
    harness::frame(2);
    const uint8_t *screenshot;
    int frames = takeScreenshot(screenshot, 1000);
    CHECK(frames >= 8);
    CHECK(!app()->isAnimated());
    REQUIRE(screenshot != nullptr);
    CHECK_EQ(screenshotPixel(screenshot, 0, 479), WHITE);
    CHECK_EQ(screenshotPixel(screenshot, 799, 479), WHITE);
    display::releaseScreenshot();
}

TEST("gui/page_swipe: a screenshot shows the pages under the finger") {
    showPageA();
    enableSwipe();
    startDrag(EMPTY_X, 100, 0, 1);
    dragTo(EMPTY_X, 100, 0, 1, 100);
    const uint8_t *screenshot;
    int frames = takeScreenshot(screenshot, 200);
    CHECK(frames >= 0);
    CHECK(isPageSwipeActive());
    REQUIRE(screenshot != nullptr);
    CHECK_EQ(screenshotPixel(screenshot, EMPTY_X, 99), WHITE);
    CHECK_EQ(screenshotPixel(screenshot, EMPTY_X, 100), BLACK);
    display::releaseScreenshot();
}

TEST("gui/page_swipe: the page keeps its scroll position when the swipe is canceled and when its stack is shown again") {
    showLists();
    // the list to item 3
    scrollListBy3();
    REQUIRE(listTop() == 3);

    enableSwipe();
    // across the list, below it
    startDrag(300, 400, 1, 0);
    dragTo(300, 400, 1, 0, 100);
    CHECK(isPageSwipeActive());
    hold();
    releaseTouch();
    settle();
    CHECK_EQ(activePageId(), (int)PAGE_ID_GUI_LISTS);
    CHECK_EQ(listTop(), 3);

    app()->showStack(g_sideStack);
    harness::frame(2);
    app()->showMainStack();
    harness::frame(2);
    CHECK_EQ(listTop(), 3);
}
