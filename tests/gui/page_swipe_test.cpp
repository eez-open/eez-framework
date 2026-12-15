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
    int downCount;      // canPageSwipe calls at touch down (the finger is where it touched the screen)
    int canCount;       // canPageSwipe calls after the finger has moved
    int direction;      // of the last canPageSwipe after the finger has moved
    int x;
    int y;
    int widgetX;        // the widget found at the touch down, -1: none
    int widgetW;
    int startCount;     // onPageSwipe calls
    int startDirection;
    int finishCount;    // onPageSwipeFinished calls
    int cancelCount;    // onPageSwipeCanceled calls
    int accept;         // the direction canPageSwipe accepts, -1: every direction, -2: none
    int pageId;         // the page onPageSwipe pushes
};
static Swipe g_swipe;

static float g_animationDuration;

// the app context takes the swipes, the screens move on their own for the
// duration (0: they don't) after the finger is lifted
static void enableSwipe(int accept = -1, float animationDuration = 0.15f) {
    g_swipe = Swipe();
    g_swipe.accept = accept;
    g_swipe.pageId = PAGE_ID_GUI_PAGE_LIGHT;

    harness::g_appContextOverrides.canPageSwipe = [](int direction, const WidgetCursor &foundWidget, int x, int y) {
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
        return g_swipe.accept == -1 || g_swipe.accept == direction;
    };
    harness::g_appContextOverrides.onPageSwipe = [](int direction, int x, int y) {
        g_swipe.startCount++;
        g_swipe.startDirection = direction;
        app()->pushPage(g_swipe.pageId);
        return true;
    };
    harness::g_appContextOverrides.onPageSwipeFinished = []() {
        g_swipe.finishCount++;
    };
    harness::g_appContextOverrides.onPageSwipeCanceled = []() {
        g_swipe.cancelCount++;
        app()->popPage();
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

// The finger touches the screen at x, y and moves by 13 px (beyond the drag
// threshold) in the direction (dx, dy: -1, 0 or 1): a swipe takes over the
// touch there and its screens start to move from there, in the third frame.
static void startDrag(int x, int y, int dx, int dy) {
    press(x, y);
    moveTo(x + 13 * dx, y + 13 * dy);
}

// the finger moves on to `offset` px from where the swipe took over the touch
static void dragTo(int x, int y, int dx, int dy, int offset) {
    moveTo(x + (13 + offset) * dx, y + (13 + offset) * dy);
}

// the finger stays still for more than the velocity window (100 ms): no flick
static void hold() {
    harness::frame(10);
}

static void settle() {
    harness::frame(40);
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
    CHECK_EQ(display::getActiveAnimationId(), 0u);
    releaseTouch();
    CHECK_EQ(activePageId(), (int)PAGE_ID_GUI_PAGE_A);
}

TEST("gui/page_swipe: the app context is asked for the direction of the finger once, when it passes the drag threshold") {
    showPageA();
    enableSwipe(-2);
    press(EMPTY_X, EMPTY_Y);
    moveTo(EMPTY_X + 5, EMPTY_Y + 11);
    CHECK_EQ(g_swipe.canCount, 0);
    moveTo(EMPTY_X + 5, EMPTY_Y + 12);
    CHECK_EQ(g_swipe.canCount, 1);
    CHECK_EQ(g_swipe.direction, (int)SWIPE_DIRECTION_DOWN);
    // where the finger touched the screen
    CHECK_EQ(g_swipe.x, EMPTY_X);
    CHECK_EQ(g_swipe.y, EMPTY_Y);
    // refused: not asked again in this touch
    moveTo(EMPTY_X + 5, EMPTY_Y + 100);
    moveTo(EMPTY_X + 200, EMPTY_Y + 100);
    CHECK_EQ(g_swipe.canCount, 1);
    CHECK_EQ(g_swipe.startCount, 0);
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
        { -13, 4, SWIPE_DIRECTION_LEFT },
        { 13, -4, SWIPE_DIRECTION_RIGHT },
        { 4, -13, SWIPE_DIRECTION_UP },
        { -4, 13, SWIPE_DIRECTION_DOWN },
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

TEST("gui/page_swipe: the pressed button is released without its action and the pages are changed one frame later") {
    showPageA();
    enableSwipe();
    // the finger stays on the button: pressed after the touch down delay
    // (150 ms)
    press(A_BTN1_X, A_BTN1_Y);
    harness::frame(9);
    CHECK_EQ(shown(A_BTN1_X - 60, A_BTN1_Y), ERROR);

    harness::touch(A_BTN1_X, A_BTN1_Y + 13);
    harness::frame(1);
    // the swipe took over the touch
    CHECK_EQ(g_swipe.canCount, 1);
    // with the button found at the touch down
    CHECK_EQ(g_swipe.widgetX, 20);
    CHECK_EQ(g_swipe.widgetW, 200);
    CHECK(isPageSwipeActive());
    CHECK(g_activeWidget.widget == nullptr);
    CHECK_EQ(g_swipe.startCount, 0);

    // the frame with the button released
    harness::frame(1);
    CHECK_EQ(g_swipe.startCount, 0);
    CHECK_EQ(shown(A_BTN1_X - 60, A_BTN1_Y), ACCENT);

    harness::frame(1);
    CHECK_EQ(g_swipe.startCount, 1);
    CHECK_EQ(g_swipe.startDirection, (int)SWIPE_DIRECTION_DOWN);
    CHECK_EQ(activePageId(), (int)PAGE_ID_GUI_PAGE_LIGHT);
    // the screen with the button has not moved yet
    CHECK_EQ(shown(A_BTN1_X - 60, A_BTN1_Y), ACCENT);

    // the old screen moves with the button released
    dragTo(A_BTN1_X, A_BTN1_Y, 0, 1, 100);
    CHECK_EQ(shown(A_BTN1_X - 60, A_BTN1_Y + 100), ACCENT);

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
    CHECK_EQ(g_swipe.cancelCount, 1);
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

    harness::touch(A_BTN1_X, A_BTN1_Y + 13);
    harness::frame(1);
    CHECK(isPageSwipeActive());
    for (int i = 0; i < 3; i++) {
        CHECK(g_activeWidget.widget == nullptr);
        CHECK_EQ(shown(A_BTN1_X - 60, A_BTN1_Y), ACCENT);
        harness::frame(1);
    }
    CHECK_EQ(g_swipe.startCount, 1);

    // the screen moves with the button not pressed
    dragTo(A_BTN1_X, A_BTN1_Y, 0, 1, 100);
    CHECK_EQ(shown(A_BTN1_X - 60, A_BTN1_Y + 100), ACCENT);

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
    harness::touch(A_BTN1_X + 13, A_BTN1_Y);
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
// the screens follow the finger

TEST("gui/page_swipe: swipe down, the old screen moves down and the new one comes in from above") {
    showPageA();
    enableSwipe();
    startDrag(EMPTY_X, EMPTY_Y, 0, 1);
    dragTo(EMPTY_X, EMPTY_Y, 0, 1, 100);
    CHECK(isPageSwipeActive());
    CHECK_EQ(shown(EMPTY_X, 99), WHITE);
    CHECK_EQ(shown(EMPTY_X, 100), BLACK);
    // button A1 moved down by 100 px, the new screen is where it was
    CHECK_EQ(shown(A_BTN1_X - 60, A_BTN1_Y + 100), ACCENT);
    CHECK_EQ(shown(A_BTN1_X - 60, A_BTN1_Y), WHITE);

    // and back up with the finger
    dragTo(EMPTY_X, EMPTY_Y, 0, 1, 30);
    CHECK_EQ(shown(EMPTY_X, 29), WHITE);
    CHECK_EQ(shown(EMPTY_X, 30), BLACK);
    CHECK_EQ(shown(A_BTN1_X - 60, A_BTN1_Y + 30), ACCENT);
}

TEST("gui/page_swipe: swipe up, the old screen moves up and the new one comes in from below") {
    showPageA();
    enableSwipe();
    startDrag(EMPTY_X, 400, 0, -1);
    dragTo(EMPTY_X, 400, 0, -1, 100);
    CHECK_EQ(shown(EMPTY_X, 379), BLACK);
    CHECK_EQ(shown(EMPTY_X, 380), WHITE);
    // the "Off" button moved up by 100 px
    CHECK_EQ(shown(A_DISABLED_X - 60, A_DISABLED_Y - 100), ACCENT);
    CHECK_EQ(shown(A_DISABLED_X - 60, A_DISABLED_Y), BLACK);
}

TEST("gui/page_swipe: swipe right, the old screen moves right and the new one comes in from the left") {
    showPageA();
    enableSwipe();
    startDrag(300, 400, 1, 0);
    dragTo(300, 400, 1, 0, 100);
    CHECK_EQ(shown(99, 400), WHITE);
    CHECK_EQ(shown(100, 400), BLACK);
    CHECK_EQ(shown(A_BTN1_X - 60 + 100, A_BTN1_Y), ACCENT);
    CHECK_EQ(shown(A_BTN1_X - 60, A_BTN1_Y), WHITE);
}

TEST("gui/page_swipe: swipe left, the old screen moves left and the new one comes in from the right") {
    showPageA();
    enableSwipe();
    startDrag(EMPTY_X, 400, -1, 0);
    dragTo(EMPTY_X, 400, -1, 0, 100);
    CHECK_EQ(shown(699, 400), BLACK);
    CHECK_EQ(shown(700, 400), WHITE);
    // button A2 (300 .. 499) moved left by 100 px
    CHECK_EQ(shown(320 - 100, A_BTN2_Y), ACCENT);
    CHECK_EQ(shown(480, A_BTN2_Y), BLACK);
}

TEST("gui/page_swipe: the screens don't move when the finger goes back beyond where the swipe started") {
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
    CHECK(display::getActiveAnimationId() != 0u);
    // one row of the old screen is left
    CHECK_EQ(shown(EMPTY_X, 478), WHITE);
    CHECK_EQ(shown(EMPTY_X, 479), BLACK);
    // and it can go back
    dragTo(EMPTY_X, 10, 0, 1, 100);
    CHECK_EQ(shown(EMPTY_X, 100), BLACK);
}

////////////////////////////////////////////////////////////////////////////////
// the finger is lifted

TEST("gui/page_swipe: lifted after half of the way, the screens move on to the end") {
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
    CHECK_EQ(display::getActiveAnimationId(), 0u);
    CHECK_EQ(activePageId(), (int)PAGE_ID_GUI_PAGE_LIGHT);
    CHECK_EQ(g_swipe.finishCount, 1);
    CHECK_EQ(g_swipe.cancelCount, 0);
    CHECK_EQ(shown(EMPTY_X, 479), WHITE);
    CHECK_EQ(harness::pixel(EMPTY_X, 479) & 0xFFFFFF, WHITE);
}

TEST("gui/page_swipe: lifted before half of the way, the screens move back and the pages are changed back") {
    showPageA();
    enableSwipe();
    startDrag(EMPTY_X, 100, 0, 1);
    dragTo(EMPTY_X, 100, 0, 1, 100);
    hold();
    harness::release();
    harness::frame(4);
    // on the way back: between 100 px and the start, the pages not changed yet
    CHECK(isPageSwipeActive());
    CHECK_EQ(shown(EMPTY_X, 0), WHITE);
    CHECK_EQ(shown(EMPTY_X, 100), BLACK);
    CHECK_EQ(g_swipe.cancelCount, 0);
    CHECK_EQ(activePageId(), (int)PAGE_ID_GUI_PAGE_LIGHT);
    settle();
    CHECK(!isPageSwipeActive());
    CHECK_EQ(display::getActiveAnimationId(), 0u);
    CHECK_EQ(g_swipe.finishCount, 0);
    CHECK_EQ(g_swipe.cancelCount, 1);
    CHECK_EQ(activePageId(), (int)PAGE_ID_GUI_PAGE_A);
    CHECK_EQ(shown(EMPTY_X, 0), BLACK);
    CHECK_EQ(shown(A_BTN1_X - 60, A_BTN1_Y), ACCENT);
    // the page works again
    harness::advance(400);
    tap(A_BTN1_X, A_BTN1_Y);
    CHECK_EQ(g_actions.clickA, 1);
}

TEST("gui/page_swipe: the screens never show the new page alone when a swipe is canceled") {
    // every presented frame of the way back has the old screen at the bottom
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

TEST("gui/page_swipe: a flick finishes the swipe before half of the way") {
    showPageA();
    enableSwipe();
    press(EMPTY_X, 100);
    harness::touch(EMPTY_X, 113);
    harness::frame(1);
    harness::touch(EMPTY_X, 173);
    harness::frame(1);
    harness::release();
    harness::frame(4);
    CHECK(isPageSwipeActive());
    settle();
    CHECK_EQ(g_swipe.startCount, 1);
    CHECK_EQ(g_swipe.cancelCount, 0);
    CHECK_EQ(activePageId(), (int)PAGE_ID_GUI_PAGE_LIGHT);
    CHECK_EQ(shown(EMPTY_X, 479), WHITE);
}

TEST("gui/page_swipe: a flick back cancels the swipe after half of the way") {
    showPageA();
    enableSwipe();
    startDrag(EMPTY_X, 100, 0, 1);
    dragTo(EMPTY_X, 100, 0, 1, 300);
    hold();
    harness::touch(EMPTY_X, 113 + 270);
    harness::frame(1);
    harness::touch(EMPTY_X, 113 + 240);
    harness::frame(1);
    harness::release();
    settle();
    CHECK_EQ(g_swipe.cancelCount, 1);
    CHECK_EQ(activePageId(), (int)PAGE_ID_GUI_PAGE_A);
    CHECK_EQ(shown(EMPTY_X, 0), BLACK);
}

TEST("gui/page_swipe: the screens don't move on their own when the default animation duration is 0") {
    showPageA();
    enableSwipe(-1, 0);
    startDrag(EMPTY_X, 100, 0, 1);
    dragTo(EMPTY_X, 100, 0, 1, 300);
    CHECK_EQ(shown(EMPTY_X, 299), WHITE);
    CHECK_EQ(shown(EMPTY_X, 300), BLACK);
    hold();
    harness::release();
    harness::frame(3);
    CHECK(!isPageSwipeActive());
    CHECK_EQ(display::getActiveAnimationId(), 0u);
    CHECK_EQ(activePageId(), (int)PAGE_ID_GUI_PAGE_LIGHT);
    CHECK_EQ(g_swipe.finishCount, 1);
    CHECK_EQ(shown(EMPTY_X, 479), WHITE);

    // and back at once when canceled
    harness::advance(400);
    app()->popPage();
    harness::frame(2);
    harness::advance(400);
    startDrag(EMPTY_X, 100, 0, 1);
    dragTo(EMPTY_X, 100, 0, 1, 100);
    hold();
    harness::release();
    harness::frame(3);
    CHECK(!isPageSwipeActive());
    CHECK_EQ(g_swipe.cancelCount, 1);
    CHECK_EQ(activePageId(), (int)PAGE_ID_GUI_PAGE_A);
    CHECK_EQ(shown(EMPTY_X, 0), BLACK);
}

TEST("gui/page_swipe: a touch that starts while the screens still move is ignored") {
    showPageA();
    enableSwipe();
    g_swipe.pageId = PAGE_ID_GUI_PAGE_B;
    startDrag(EMPTY_X, EMPTY_Y, 0, 1);
    dragTo(EMPTY_X, EMPTY_Y, 0, 1, 100);
    hold();
    harness::release();
    harness::frame(2);
    // page B is on its way out, its button is still the widget at this place
    CHECK_EQ(activePageId(), (int)PAGE_ID_GUI_PAGE_B);
    harness::touch(B_BTN1_X, B_BTN1_Y);
    harness::frame(2);
    CHECK(isPageSwipeActive());
    CHECK(getFoundWidgetAtDown().widget == nullptr);
    harness::release();
    harness::frame(4);
    settle();
    CHECK_EQ(g_actions.clickD, 0);
    CHECK_EQ(activePageId(), (int)PAGE_ID_GUI_PAGE_A);
}

TEST("gui/page_swipe: a finger lifted before the pages are changed still flicks them") {
    // the touch up comes in the frame after the swipe took over the touch
    showPageA();
    enableSwipe();
    press(EMPTY_X, 100);
    harness::touch(EMPTY_X, 160);
    harness::frame(1);
    CHECK(isPageSwipeActive());
    CHECK_EQ(g_swipe.startCount, 0);
    harness::release();
    harness::frame(1);
    CHECK_EQ(g_swipe.startCount, 0);
    settle();
    CHECK_EQ(g_swipe.startCount, 1);
    CHECK_EQ(g_swipe.cancelCount, 0);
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
    CHECK_EQ(g_swipe.cancelCount, 1);
    CHECK_EQ(activePageId(), (int)PAGE_ID_GUI_PAGE_A);
}

TEST("gui/page_swipe: the swipe is over when another animation takes the place of its animation") {
    showPageA();
    enableSwipe();
    startDrag(EMPTY_X, 100, 0, 1);
    dragTo(EMPTY_X, 100, 0, 1, 100);
    auto swipeAnimationId = display::getActiveAnimationId();
    CHECK(swipeAnimationId != 0u);

    animateOpen(Rect{ 350, 200, 100, 80 }, Rect{ 0, 0, 800, 480 });
    CHECK(display::getActiveAnimationId() != swipeAnimationId);
    harness::frame(1);
    CHECK(!isPageSwipeActive());

    // the finger does nothing anymore
    dragTo(EMPTY_X, 100, 0, 1, 20);
    hold();
    releaseTouch();
    settle();
    CHECK_EQ(g_swipe.finishCount, 0);
    CHECK_EQ(g_swipe.cancelCount, 0);
    CHECK_EQ(display::getActiveAnimationId(), 0u);
    CHECK_EQ(activePageId(), (int)PAGE_ID_GUI_PAGE_LIGHT);
    CHECK_EQ(shown(EMPTY_X, 479), WHITE);
}

TEST("gui/page_swipe: onPageSwipe that changes nothing ends the swipe") {
    showPageA();
    enableSwipe();
    harness::g_appContextOverrides.onPageSwipe = [](int direction, int x, int y) {
        g_swipe.startCount++;
        return false;
    };
    startDrag(EMPTY_X, 100, 0, 1);
    CHECK_EQ(g_swipe.startCount, 1);
    CHECK(!isPageSwipeActive());
    CHECK_EQ(display::getActiveAnimationId(), 0u);
    dragTo(EMPTY_X, 100, 0, 1, 300);
    hold();
    releaseTouch();
    settle();
    CHECK_EQ(g_swipe.startCount, 1);
    CHECK_EQ(g_swipe.finishCount, 0);
    CHECK_EQ(g_swipe.cancelCount, 0);
    CHECK_EQ(activePageId(), (int)PAGE_ID_GUI_PAGE_A);
}

////////////////////////////////////////////////////////////////////////////////
// the list under the finger

TEST("gui/page_swipe: the list under the finger scrolls when it can scroll the way the finger moves") {
    showLists();
    enableSwipe();
    // the finger moves up: the list scrolls toward its end
    press(200, 250);
    moveTo(200, 230);
    CHECK_EQ(g_swipe.canCount, 0);
    CHECK(isTouchScrollDragging());
    moveTo(200, 70);
    hold();
    releaseTouch();
    harness::frame(100);
    harness::advance(400);

    // not at its start anymore: the finger that moves down scrolls it back
    press(200, 100);
    moveTo(200, 120);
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
    moveTo(200, 113);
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
        press(200, 250);
        for (int step = 1; step <= 6; step++) {
            moveTo(200, 250 - 30 * step);
        }
        hold();
        releaseTouch();
        harness::frame(100);
        harness::advance(400);
    }
    CHECK_EQ(g_swipe.canCount, 0);

    press(200, 250);
    moveTo(200, 237);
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
    moveTo(213, 100);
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
    moveTo(200, 113);
    CHECK_EQ(g_swipe.canCount, 1);
    CHECK(!isPageSwipeActive());
    CHECK(isTouchScrollDragging());
    hold();
    releaseTouch();
    harness::frame(100);
    CHECK_EQ(activePageId(), (int)PAGE_ID_GUI_LISTS);
}

////////////////////////////////////////////////////////////////////////////////
// the animation held at a position

struct AnimationCall {
    int count;
    float t;
    uint32_t oldColor;
    uint32_t newColor;
};
static AnimationCall g_animationCall;

// shows the new buffer left of x = 800 * t, the old one right of it
static void animationCallback(float t, VideoBuffer bufferOld, VideoBuffer bufferNew, VideoBuffer bufferDst) {
    g_animationCall.count++;
    g_animationCall.t = t;
    g_animationCall.oldColor = bufferOld[479 * DISPLAY_WIDTH + EMPTY_X] & 0xFFFFFF;
    g_animationCall.newColor = bufferNew[479 * DISPLAY_WIDTH + EMPTY_X] & 0xFFFFFF;
    int split = (int)(DISPLAY_WIDTH * t);
    for (int y = 0; y < (int)DISPLAY_HEIGHT; y++) {
        for (int x = 0; x < (int)DISPLAY_WIDTH; x++) {
            bufferDst[y * DISPLAY_WIDTH + x] = (x < split ? bufferNew : bufferOld)[y * DISPLAY_WIDTH + x];
        }
    }
}

// from gui_page_a (black) to gui_page_light (white)
static void startAnimation(float duration) {
    showPageA();
    g_animationCall = AnimationCall();
    app()->pushPage(PAGE_ID_GUI_PAGE_LIGHT);
    display::animate(BUFFER_OLD, animationCallback, duration);
}

TEST("gui/display: an animation run by the clock ends after its duration") {
    startAnimation(0.2f);
    CHECK(display::getActiveAnimationId() != 0u);
    harness::frame(6);
    CHECK(display::getActiveAnimationId() != 0u);
    CHECK_EQ(g_animationCall.oldColor, BLACK);
    CHECK_EQ(g_animationCall.newColor, WHITE);
    CHECK(g_animationCall.t > 0.2f && g_animationCall.t < 0.6f);
    harness::frame(10);
    CHECK_EQ(display::getActiveAnimationId(), 0u);
    CHECK_EQ(shown(799, 479), WHITE);
}

TEST("gui/display: an animation held at a position stays there, whatever the clock") {
    startAnimation(0.2f);
    display::setAnimationPosition(0.25f);
    harness::frame(2);
    CHECK_EQ(g_animationCall.t, 0.25f);
    CHECK_EQ(shown(199, 479), WHITE);
    CHECK_EQ(shown(200, 479), BLACK);

    harness::advance(5000);
    harness::frame(5);
    CHECK(display::getActiveAnimationId() != 0u);
    CHECK_EQ(g_animationCall.t, 0.25f);
    CHECK_EQ(shown(200, 479), BLACK);

    display::setAnimationPosition(0.75f);
    harness::frame(1);
    CHECK_EQ(g_animationCall.t, 0.75f);
    CHECK_EQ(shown(599, 479), WHITE);
    CHECK_EQ(shown(600, 479), BLACK);
}

TEST("gui/display: an animation held at a position is drawn again only when something changed") {
    startAnimation(0.2f);
    display::setAnimationPosition(0.25f);
    harness::frame(3);
    int count = g_animationCall.count;
    int presented = harness::presentedFrameCount();
    harness::frame(10);
    CHECK_EQ(g_animationCall.count, count);
    CHECK_EQ(harness::presentedFrameCount(), presented);

    // the new screen changed
    refreshScreen();
    harness::frame(2);
    CHECK_EQ(g_animationCall.count, count + 1);
    CHECK_EQ(harness::presentedFrameCount(), presented + 1);
}

TEST("gui/display: an animation held at a position is finished by the position 1") {
    startAnimation(0.2f);
    display::setAnimationPosition(0.25f);
    harness::frame(2);
    display::setAnimationPosition(1.0f);
    harness::frame(1);
    CHECK_EQ(display::getActiveAnimationId(), 0u);
    CHECK_EQ(shown(799, 479), WHITE);
    CHECK_EQ(harness::pixel(799, 479) & 0xFFFFFF, WHITE);
    harness::frame(3);
    CHECK_EQ(shown(0, 0), WHITE);
}

TEST("gui/display: a canceled animation shows the screen as it is drawn then") {
    startAnimation(0.2f);
    display::setAnimationPosition(0.25f);
    harness::frame(2);
    CHECK_EQ(shown(799, 479), BLACK);

    // back to the old page: it is presented, not the end of the animation
    app()->popPage();
    display::cancelAnimation();
    CHECK_EQ(display::getActiveAnimationId(), 0u);
    harness::frame(1);
    CHECK_EQ(shown(0, 479), BLACK);
    CHECK_EQ(shown(799, 479), BLACK);
    CHECK_EQ(shown(A_BTN1_X - 60, A_BTN1_Y), ACCENT);
    harness::frame(3);
    CHECK_EQ(shown(A_BTN1_X - 60, A_BTN1_Y), ACCENT);
    CHECK_EQ(harness::pixel(A_BTN1_X - 60, A_BTN1_Y) & 0xFFFFFF, ACCENT);
}

TEST("gui/display: a canceled animation shows the new screen when the pages are not changed back") {
    startAnimation(0.2f);
    display::setAnimationPosition(0.25f);
    harness::frame(2);
    display::cancelAnimation();
    harness::frame(1);
    CHECK_EQ(shown(0, 479), WHITE);
    CHECK_EQ(shown(799, 479), WHITE);
    harness::frame(3);
    CHECK_EQ(shown(799, 479), WHITE);
}

TEST("gui/display: an animation started during another one starts from the screen after that one") {
    startAnimation(0.2f);
    display::setAnimationPosition(0.25f);
    harness::frame(2);
    auto id = display::getActiveAnimationId();

    // from gui_page_light (white) back to gui_page_a (black)
    app()->popPage();
    g_animationCall = AnimationCall();
    display::animate(BUFFER_OLD, animationCallback, 0.2f);
    CHECK(display::getActiveAnimationId() != 0u);
    CHECK(display::getActiveAnimationId() != id);
    display::setAnimationPosition(0.5f);
    harness::frame(2);
    CHECK_EQ(g_animationCall.oldColor, WHITE);
    CHECK_EQ(g_animationCall.newColor, BLACK);
    CHECK_EQ(shown(399, 479), BLACK);
    CHECK_EQ(shown(400, 479), WHITE);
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
        // let it end: the animation is finished
        display::setAnimationPosition(1.0f);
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

TEST("gui/display: a screenshot waits for the end of an animation run by the clock") {
    startAnimation(0.2f);
    harness::frame(2);
    const uint8_t *screenshot;
    int frames = takeScreenshot(screenshot, 1000);
    CHECK(frames >= 8);
    CHECK_EQ(display::getActiveAnimationId(), 0u);
    REQUIRE(screenshot != nullptr);
    CHECK_EQ(screenshotPixel(screenshot, 0, 479), WHITE);
    CHECK_EQ(screenshotPixel(screenshot, 799, 479), WHITE);
    display::releaseScreenshot();
}

TEST("gui/display: a screenshot of an animation held at a position is of its frame") {
    startAnimation(0.2f);
    display::setAnimationPosition(0.25f);
    harness::frame(2);
    const uint8_t *screenshot;
    int frames = takeScreenshot(screenshot, 200);
    CHECK(frames >= 0);
    CHECK(display::getActiveAnimationId() != 0u);
    REQUIRE(screenshot != nullptr);
    CHECK_EQ(screenshotPixel(screenshot, 199, 479), WHITE);
    CHECK_EQ(screenshotPixel(screenshot, 200, 479), BLACK);
    display::releaseScreenshot();

    // the animation goes on while the screenshot is read
    display::setAnimationPosition(0.5f);
    harness::frame(1);
    CHECK_EQ(shown(399, 479), WHITE);
    CHECK_EQ(shown(400, 479), BLACK);
}

TEST("gui/display: a screenshot waits for an animation that is on its way to the end") {
    startAnimation(0.2f);
    display::setAnimationPosition(0.25f, true);
    harness::frame(2);
    const uint8_t *screenshot;
    int frames = takeScreenshot(screenshot, 30);
    // not taken in 30 frames: only after the animation was finished
    CHECK_EQ(frames, -1);
    REQUIRE(screenshot != nullptr);
    CHECK_EQ(screenshotPixel(screenshot, 799, 479), WHITE);
    display::releaseScreenshot();
}

TEST("gui/page_swipe: a screenshot shows the screens under the finger") {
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

////////////////////////////////////////////////////////////////////////////////
// a swipe that takes the active page away: the page is hidden while the
// screens move and removed from the stack when the swipe is finished

// the app context hides the active page in onPageSwipe and pops it in
// onPageSwipeFinished
static void enableSwipeBack(float animationDuration = 0.15f) {
    enableSwipe(-1, animationDuration);
    harness::g_appContextOverrides.onPageSwipe = [](int direction, int x, int y) {
        g_swipe.startCount++;
        g_swipe.startDirection = direction;
        app()->setTopPagesHidden(1);
        return app()->getNumHiddenPages() == 1;
    };
    harness::g_appContextOverrides.onPageSwipeFinished = []() {
        g_swipe.finishCount++;
        app()->popPage();
    };
    harness::g_appContextOverrides.onPageSwipeCanceled = []() {
        g_swipe.cancelCount++;
    };
}

// the page over gui_page_a (black)
static void showOverPageA(int pageId) {
    showPageA();
    app()->pushPage(pageId);
    harness::frame(2);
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

TEST("gui/app_context: a hidden active page is not drawn, the page below it is") {
    showOverPageA(PAGE_ID_GUI_PAGE_LIGHT);
    CHECK(isPageFullyCovered(app(), 0));
    CHECK_EQ(shown(A_BTN1_X - 60, A_BTN1_Y), WHITE);

    app()->setTopPagesHidden(1);
    CHECK(app()->getNumHiddenPages() == 1);
    harness::frame(2);
    CHECK(!isPageFullyCovered(app(), 0));
    CHECK_EQ(shown(A_BTN1_X - 60, A_BTN1_Y), ACCENT);
    CHECK_EQ(shown(EMPTY_X, EMPTY_Y), BLACK);
    // it is still the active page, on the stack
    CHECK_EQ(activePageId(), (int)PAGE_ID_GUI_PAGE_LIGHT);
    CHECK_EQ(app()->getNumPagesOnStack(), 2);

    app()->setTopPagesHidden(0);
    CHECK(app()->getNumHiddenPages() == 0);
    harness::frame(2);
    CHECK(isPageFullyCovered(app(), 0));
    CHECK_EQ(shown(A_BTN1_X - 60, A_BTN1_Y), WHITE);
    CHECK_EQ(shown(EMPTY_X, EMPTY_Y), WHITE);
}

TEST("gui/app_context: the only page on the stack is not hidden") {
    showPageA();
    app()->setTopPagesHidden(1);
    CHECK(app()->getNumHiddenPages() == 0);
    harness::frame(2);
    CHECK_EQ(shown(A_BTN1_X - 60, A_BTN1_Y), ACCENT);
}

TEST("gui/app_context: a hidden active page is shown again when a page is shown") {
    showOverPageA(PAGE_ID_GUI_PAGE_LIGHT);

    // pushed over it
    app()->setTopPagesHidden(1);
    harness::frame(2);
    app()->pushPage(PAGE_ID_GUI_POPUP);
    CHECK(app()->getNumHiddenPages() == 0);
    harness::frame(2);
    // the popup (200, 120, 400x240) is over the light page
    CHECK_EQ(activePageId(), (int)PAGE_ID_GUI_POPUP);
    CHECK_EQ(shown(A_BTN1_X - 60, A_BTN1_Y) == ACCENT, false);

    // the page above it popped: the page that was hidden is the active page
    app()->popPage();
    harness::frame(2);
    CHECK_EQ(shown(A_BTN1_X - 60, A_BTN1_Y), WHITE);

    // popped itself
    app()->setTopPagesHidden(1);
    harness::frame(2);
    app()->popPage();
    CHECK(app()->getNumHiddenPages() == 0);
    harness::frame(2);
    CHECK_EQ(activePageId(), (int)PAGE_ID_GUI_PAGE_A);
    CHECK_EQ(shown(A_BTN1_X - 60, A_BTN1_Y), ACCENT);

    // replaced
    app()->pushPage(PAGE_ID_GUI_PAGE_LIGHT);
    harness::frame(2);
    app()->setTopPagesHidden(1);
    harness::frame(2);
    app()->replacePage(PAGE_ID_GUI_PAGE_B);
    CHECK(app()->getNumHiddenPages() == 0);

    // the whole stack replaced
    app()->setTopPagesHidden(1);
    harness::frame(2);
    app()->showPage(PAGE_ID_GUI_PAGE_LIGHT);
    CHECK(app()->getNumHiddenPages() == 0);
    harness::frame(2);
    CHECK_EQ(app()->getNumPagesOnStack(), 1);
    CHECK_EQ(shown(A_BTN1_X - 60, A_BTN1_Y), WHITE);
}

TEST("gui/app_context: a page removed below the hidden active page leaves it hidden") {
    showPageA();
    app()->pushPage(PAGE_ID_GUI_PAGE_B);
    app()->pushPage(PAGE_ID_GUI_PAGE_LIGHT);
    harness::frame(2);
    app()->setTopPagesHidden(1);
    harness::frame(2);

    app()->removePageFromStack(PAGE_ID_GUI_PAGE_B);
    CHECK(app()->getNumHiddenPages() == 1);
    harness::frame(2);
    CHECK_EQ(app()->getNumPagesOnStack(), 2);
    CHECK_EQ(activePageId(), (int)PAGE_ID_GUI_PAGE_LIGHT);
    CHECK_EQ(shown(A_BTN1_X - 60, A_BTN1_Y), ACCENT);
}

TEST("gui/app_context: hidden pages on the top of the stack are not drawn, the page below them is") {
    showOverPageA(PAGE_ID_GUI_PAGE_B);
    app()->pushPage(PAGE_ID_GUI_PAGE_LIGHT);
    harness::frame(2);
    CHECK_EQ(shown(A_BTN1_X - 60, A_BTN1_Y), WHITE);

    app()->setTopPagesHidden(2);
    CHECK_EQ(app()->getNumHiddenPages(), 2);
    harness::frame(2);
    CHECK(!isPageFullyCovered(app(), 0));
    CHECK_EQ(shown(A_BTN1_X - 60, A_BTN1_Y), ACCENT);
    CHECK_EQ(activePageId(), (int)PAGE_ID_GUI_PAGE_LIGHT);
    CHECK_EQ(app()->getNumPagesOnStack(), 3);

    // never the page at the bottom
    app()->setTopPagesHidden(3);
    CHECK_EQ(app()->getNumHiddenPages(), 2);

    app()->setTopPagesHidden(0);
    harness::frame(2);
    CHECK_EQ(shown(A_BTN1_X - 60, A_BTN1_Y), WHITE);

    // shown again when a page is shown
    app()->setTopPagesHidden(2);
    app()->popPage();
    CHECK_EQ(app()->getNumHiddenPages(), 0);
}

// the app context hides all the pages over the page at the bottom in
// onPageSwipe and pops them in onPageSwipeFinished
static void enableSwipeBackToBottom() {
    enableSwipeBack();
    harness::g_appContextOverrides.onPageSwipe = [](int direction, int x, int y) {
        g_swipe.startCount++;
        g_swipe.startDirection = direction;
        int numPages = app()->getNumPagesOnStack() - 1;
        app()->setTopPagesHidden(numPages);
        return app()->getNumHiddenPages() == numPages && numPages > 0;
    };
    harness::g_appContextOverrides.onPageSwipeFinished = []() {
        g_swipe.finishCount++;
        app()->popPages(app()->getNumPagesOnStack() - 1);
    };
}

TEST("gui/page_swipe: a swipe that hides two pages brings in the page below them, removes them when it is finished") {
    showOverPageA(PAGE_ID_GUI_PAGE_B);
    app()->pushPage(PAGE_ID_GUI_PAGE_LIGHT);
    harness::frame(2);
    harness::advance(400);
    enableSwipeBackToBottom();

    startDrag(EMPTY_X, 100, 0, 1);
    dragTo(EMPTY_X, 100, 0, 1, 100);
    CHECK(isPageSwipeActive());
    CHECK_EQ(app()->getNumHiddenPages(), 2);
    // page A comes in from above, its bottom part above the old screen
    CHECK_EQ(shown(EMPTY_X, 99), BLACK);
    CHECK_EQ(shown(EMPTY_X, 100), WHITE);

    // canceled: both are back
    moveTo(EMPTY_X, 100);
    hold();
    releaseTouch();
    settle();
    harness::advance(400);
    CHECK_EQ(g_swipe.cancelCount, 1);
    CHECK_EQ(app()->getNumHiddenPages(), 0);
    CHECK_EQ(app()->getNumPagesOnStack(), 3);
    CHECK_EQ(shown(A_BTN1_X - 60, A_BTN1_Y), WHITE);

    // finished
    startDrag(EMPTY_X, 100, 0, 1);
    dragTo(EMPTY_X, 100, 0, 1, 300);
    hold();
    releaseTouch();
    settle();
    CHECK_EQ(g_swipe.finishCount, 1);
    CHECK_EQ(app()->getNumPagesOnStack(), 1);
    CHECK_EQ(activePageId(), (int)PAGE_ID_GUI_PAGE_A);
    CHECK_EQ(shown(A_BTN1_X - 60, A_BTN1_Y), ACCENT);
    CHECK_EQ(shown(EMPTY_X, 479), BLACK);
}

TEST("gui/page_swipe: a swipe that hides the active page brings in the page below it and changes no page") {
    showOverPageA(PAGE_ID_GUI_PAGE_LIGHT);
    enableSwipeBack();

    // down: the page below comes in from above
    startDrag(EMPTY_X, EMPTY_Y, 0, 1);
    CHECK_EQ(g_swipe.startCount, 1);
    CHECK(app()->getNumHiddenPages() == 1);
    dragTo(EMPTY_X, EMPTY_Y, 0, 1, 100);
    CHECK(isPageSwipeActive());
    CHECK_EQ(shown(EMPTY_X, 99), BLACK);
    CHECK_EQ(shown(EMPTY_X, 100), WHITE);
    CHECK_EQ(shown(EMPTY_X, 479), WHITE);
    CHECK_EQ(activePageId(), (int)PAGE_ID_GUI_PAGE_LIGHT);
    CHECK_EQ(app()->getNumPagesOnStack(), 2);
    CHECK_EQ(g_swipe.finishCount, 0);
    CHECK_EQ(g_swipe.cancelCount, 0);
    // back where it started
    moveTo(EMPTY_X, EMPTY_Y);
    hold();
    releaseTouch();
    settle();
    harness::advance(400);
    CHECK_EQ(g_swipe.cancelCount, 1);

    // up: from below, with its button A1 (20, 20, 200x60)
    startDrag(EMPTY_X, 400, 0, -1);
    dragTo(EMPTY_X, 400, 0, -1, 100);
    CHECK_EQ(shown(EMPTY_X, 379), WHITE);
    CHECK_EQ(shown(EMPTY_X, 380), BLACK);
    CHECK_EQ(shown(A_BTN1_X - 60, 380 + A_BTN1_Y), ACCENT);
    CHECK_EQ(shown(A_BTN1_X - 60, A_BTN1_Y), WHITE);
}

TEST("gui/page_swipe: a finished swipe that hid the active page removes it in onPageSwipeFinished") {
    showOverPageA(PAGE_ID_GUI_PAGE_LIGHT);
    enableSwipeBack();
    startDrag(EMPTY_X, 100, 0, 1);
    dragTo(EMPTY_X, 100, 0, 1, 300);
    hold();
    harness::release();
    harness::frame(4);
    // on the way: nothing is changed yet
    CHECK(isPageSwipeActive());
    CHECK_EQ(g_swipe.finishCount, 0);
    CHECK_EQ(activePageId(), (int)PAGE_ID_GUI_PAGE_LIGHT);
    CHECK_EQ(shown(EMPTY_X, 300), BLACK);
    CHECK_EQ(shown(EMPTY_X, 479), WHITE);
    settle();
    CHECK(!isPageSwipeActive());
    CHECK_EQ(display::getActiveAnimationId(), 0u);
    CHECK_EQ(g_swipe.finishCount, 1);
    CHECK_EQ(g_swipe.cancelCount, 0);
    CHECK(app()->getNumHiddenPages() == 0);
    CHECK_EQ(activePageId(), (int)PAGE_ID_GUI_PAGE_A);
    CHECK_EQ(app()->getNumPagesOnStack(), 1);
    CHECK_EQ(shown(EMPTY_X, 479), BLACK);
    CHECK_EQ(harness::pixel(A_BTN1_X - 60, A_BTN1_Y) & 0xFFFFFF, ACCENT);
    // the page works
    harness::advance(400);
    tap(A_BTN1_X, A_BTN1_Y);
    CHECK_EQ(g_actions.clickA, 1);
}

TEST("gui/page_swipe: the screens never show the page below alone when a swipe that hid the active page is finished") {
    // no frame of the way to the end shows the old screen again after the
    // page is removed
    showOverPageA(PAGE_ID_GUI_PAGE_LIGHT);
    enableSwipeBack();
    startDrag(EMPTY_X, 100, 0, 1);
    dragTo(EMPTY_X, 100, 0, 1, 300);
    hold();
    harness::release();
    for (int i = 0; i < 40; i++) {
        harness::frame(1);
        CHECK_EQ(shown(EMPTY_X, 0), BLACK);
    }
    CHECK_EQ(activePageId(), (int)PAGE_ID_GUI_PAGE_A);
}

TEST("gui/page_swipe: a canceled swipe that hid the active page shows it again, the pages are not changed") {
    showOverPageA(PAGE_ID_GUI_PAGE_LIGHT);
    enableSwipeBack();
    startDrag(EMPTY_X, 100, 0, 1);
    dragTo(EMPTY_X, 100, 0, 1, 100);
    hold();
    harness::release();
    harness::frame(4);
    CHECK(isPageSwipeActive());
    CHECK(app()->getNumHiddenPages() == 1);
    settle();
    CHECK(!isPageSwipeActive());
    CHECK_EQ(display::getActiveAnimationId(), 0u);
    CHECK_EQ(g_swipe.finishCount, 0);
    CHECK_EQ(g_swipe.cancelCount, 1);
    CHECK(app()->getNumHiddenPages() == 0);
    CHECK_EQ(activePageId(), (int)PAGE_ID_GUI_PAGE_LIGHT);
    CHECK_EQ(app()->getNumPagesOnStack(), 2);
    CHECK_EQ(shown(EMPTY_X, 0), WHITE);
    CHECK_EQ(shown(A_BTN1_X - 60, A_BTN1_Y), WHITE);
    CHECK_EQ(harness::pixel(A_BTN1_X - 60, A_BTN1_Y) & 0xFFFFFF, WHITE);
    // the button of the page below is not there
    harness::advance(400);
    tap(A_BTN1_X, A_BTN1_Y);
    CHECK_EQ(g_actions.clickA, 0);
}

TEST("gui/page_swipe: the page keeps its scroll position when the swipe that hid it is canceled") {
    showOverPageA(PAGE_ID_GUI_LISTS);
    // the list to item 3
    press(200, 250);
    for (int step = 1; step <= 6; step++) {
        moveTo(200, 250 - 30 * step);
    }
    hold();
    releaseTouch();
    harness::frame(100);
    harness::advance(400);
    REQUIRE(listTop() == 3);

    enableSwipeBack();
    // across the list, below it
    startDrag(300, 400, 1, 0);
    dragTo(300, 400, 1, 0, 100);
    CHECK(isPageSwipeActive());
    CHECK(app()->getNumHiddenPages() == 1);
    hold();
    releaseTouch();
    settle();
    CHECK_EQ(g_swipe.cancelCount, 1);
    CHECK_EQ(activePageId(), (int)PAGE_ID_GUI_LISTS);
    CHECK_EQ(listTop(), 3);
}

TEST("gui/page_swipe: a swipe that hid the active page is over when a page is shown") {
    showOverPageA(PAGE_ID_GUI_PAGE_LIGHT);
    enableSwipeBack();
    startDrag(EMPTY_X, 100, 0, 1);
    dragTo(EMPTY_X, 100, 0, 1, 100);
    CHECK(app()->getNumHiddenPages() == 1);

    app()->pushPage(PAGE_ID_GUI_PAGE_B);
    CHECK(app()->getNumHiddenPages() == 0);
    harness::frame(1);
    CHECK(!isPageSwipeActive());
    CHECK_EQ(display::getActiveAnimationId(), 0u);

    // the finger does nothing anymore
    dragTo(EMPTY_X, 100, 0, 1, 300);
    hold();
    releaseTouch();
    settle();
    CHECK_EQ(g_swipe.finishCount, 0);
    CHECK_EQ(g_swipe.cancelCount, 0);
    CHECK_EQ(activePageId(), (int)PAGE_ID_GUI_PAGE_B);
    CHECK_EQ(app()->getNumPagesOnStack(), 3);
    CHECK_EQ(shown(EMPTY_X, 0), BLACK);
    // page B works: its button is where it is seen
    harness::advance(400);
    tap(B_BTN1_X, B_BTN1_Y);
    CHECK_EQ(g_actions.clickD, 1);
}

TEST("gui/page_swipe: a swipe that hid the active page shows it again when another animation takes the place of its animation") {
    showOverPageA(PAGE_ID_GUI_PAGE_LIGHT);
    enableSwipeBack();
    startDrag(EMPTY_X, 100, 0, 1);
    dragTo(EMPTY_X, 100, 0, 1, 100);
    CHECK(app()->getNumHiddenPages() == 1);

    animateOpen(Rect{ 350, 200, 100, 80 }, Rect{ 0, 0, 800, 480 });
    harness::frame(1);
    CHECK(!isPageSwipeActive());
    CHECK(app()->getNumHiddenPages() == 0);

    hold();
    releaseTouch();
    settle();
    CHECK_EQ(g_swipe.finishCount, 0);
    CHECK_EQ(g_swipe.cancelCount, 0);
    CHECK_EQ(display::getActiveAnimationId(), 0u);
    CHECK_EQ(activePageId(), (int)PAGE_ID_GUI_PAGE_LIGHT);
    CHECK_EQ(app()->getNumPagesOnStack(), 2);
    CHECK_EQ(shown(EMPTY_X, 0), WHITE);
}

TEST("gui/page_swipe: a hidden page that onPageSwipeFinished doesn't remove is shown again") {
    showOverPageA(PAGE_ID_GUI_PAGE_LIGHT);
    enableSwipeBack();
    harness::g_appContextOverrides.onPageSwipeFinished = []() {
        g_swipe.finishCount++;
    };
    startDrag(EMPTY_X, 100, 0, 1);
    dragTo(EMPTY_X, 100, 0, 1, 300);
    hold();
    releaseTouch();
    settle();
    CHECK_EQ(g_swipe.finishCount, 1);
    CHECK(app()->getNumHiddenPages() == 0);
    CHECK_EQ(activePageId(), (int)PAGE_ID_GUI_PAGE_LIGHT);
    CHECK_EQ(shown(EMPTY_X, 0), WHITE);
}

TEST("gui/page_swipe: no swipe when onPageSwipe can't hide the only page on the stack") {
    showPageA();
    enableSwipeBack();
    startDrag(EMPTY_X, 100, 0, 1);
    CHECK_EQ(g_swipe.startCount, 1);
    CHECK(!isPageSwipeActive());
    dragTo(EMPTY_X, 100, 0, 1, 300);
    hold();
    releaseTouch();
    settle();
    CHECK_EQ(g_swipe.finishCount, 0);
    CHECK_EQ(g_swipe.cancelCount, 0);
    CHECK_EQ(activePageId(), (int)PAGE_ID_GUI_PAGE_A);
    CHECK_EQ(shown(A_BTN1_X - 60, A_BTN1_Y), ACCENT);
}

TEST("gui/page_swipe: a swipe that hid the active page ends at once when the default animation duration is 0") {
    showOverPageA(PAGE_ID_GUI_PAGE_LIGHT);
    enableSwipeBack(0);
    startDrag(EMPTY_X, 100, 0, 1);
    dragTo(EMPTY_X, 100, 0, 1, 100);
    CHECK_EQ(shown(EMPTY_X, 99), BLACK);
    CHECK_EQ(shown(EMPTY_X, 100), WHITE);
    hold();
    harness::release();
    harness::frame(3);
    CHECK(!isPageSwipeActive());
    CHECK_EQ(g_swipe.cancelCount, 1);
    CHECK_EQ(activePageId(), (int)PAGE_ID_GUI_PAGE_LIGHT);
    CHECK_EQ(shown(EMPTY_X, 0), WHITE);

    harness::advance(400);
    startDrag(EMPTY_X, 100, 0, 1);
    dragTo(EMPTY_X, 100, 0, 1, 300);
    hold();
    harness::release();
    harness::frame(3);
    CHECK(!isPageSwipeActive());
    CHECK_EQ(display::getActiveAnimationId(), 0u);
    CHECK_EQ(g_swipe.finishCount, 1);
    CHECK_EQ(activePageId(), (int)PAGE_ID_GUI_PAGE_A);
    CHECK_EQ(shown(EMPTY_X, 479), BLACK);
}

TEST("gui/page_swipe: an animation started by the pages changed in onPageSwipeFinished is not played") {
    // as an application starts the animation of a page change from
    // AppContext::onPageChanged
    showOverPageA(PAGE_ID_GUI_PAGE_LIGHT);
    enableSwipeBack();
    harness::g_appContextOverrides.onPageSwipeFinished = []() {
        g_swipe.finishCount++;
        app()->popPage();
        animateOpen(Rect{ 350, 200, 100, 80 }, Rect{ 0, 0, 800, 480 });
    };
    startDrag(EMPTY_X, 100, 0, 1);
    dragTo(EMPTY_X, 100, 0, 1, 300);
    hold();
    harness::release();
    // every frame from the one that finishes the swipe shows the page below
    bool finished = false;
    for (int i = 0; i < 40; i++) {
        harness::frame(1);
        if (g_swipe.finishCount == 1) {
            finished = true;
            CHECK_EQ(display::getActiveAnimationId(), 0u);
            CHECK_EQ(shown(EMPTY_X, 0), BLACK);
            CHECK_EQ(shown(EMPTY_X, 479), BLACK);
            CHECK_EQ(shown(A_BTN1_X - 60, A_BTN1_Y), ACCENT);
        }
    }
    CHECK(finished);
    CHECK_EQ(activePageId(), (int)PAGE_ID_GUI_PAGE_A);
}

////////////////////////////////////////////////////////////////////////////////
// the screens moved without a finger, for pages changed by something else
// (animatePageSwipe)

// px the screens have moved in the presented frame: how far the new screen
// (gui_page_light, white) has come in over gui_page_a (black where it is
// looked at) from the side the finger of the swipe moves away from
static int moved(int direction) {
    int n = 0;
    if (direction == SWIPE_DIRECTION_DOWN) {
        while (n < 480 && shown(EMPTY_X, n) == WHITE) {
            n++;
        }
    } else if (direction == SWIPE_DIRECTION_UP) {
        while (n < 480 && shown(EMPTY_X, 479 - n) == WHITE) {
            n++;
        }
    } else if (direction == SWIPE_DIRECTION_RIGHT) {
        while (n < 800 && shown(n, 400) == WHITE) {
            n++;
        }
    } else {
        while (n < 800 && shown(799 - n, 400) == WHITE) {
            n++;
        }
    }
    return n;
}

// px the screens have moved `ms` after their first frame, of `extent` px:
// ease-out cubic over 300 ms, one px before the end until the time is over
static int expectedMove(int extent, int ms) {
    if (ms >= 300) {
        return extent;
    }
    float u = 1.0f - ms / 300.0f;
    int px = (int)roundf(extent * (1.0f - u * u * u));
    return px > extent - 1 ? extent - 1 : px;
}

static int noSwipeFunctionCalls() {
    return g_swipe.downCount + g_swipe.canCount + g_swipe.startCount + g_swipe.finishCount + g_swipe.cancelCount;
}

TEST("gui/page_swipe: animatePageSwipe moves the screens the whole way as after a flick, without a finger") {
    showPageA();
    enableSwipe();
    app()->pushPage(PAGE_ID_GUI_PAGE_LIGHT);
    animatePageSwipe(app(), SWIPE_DIRECTION_DOWN);
    CHECK(isPageSwipeActive());
    CHECK(display::getActiveAnimationId() != 0u);

    // the first frame: the screens where they start
    harness::frame(1);
    CHECK(isPageSwipeActive());
    CHECK_EQ(moved(SWIPE_DIRECTION_DOWN), 0);
    CHECK_EQ(shown(A_BTN1_X - 60, A_BTN1_Y), ACCENT);

    // from then on they move, fast at first
    int previous = 0;
    int previousStep = 480;
    for (int frame = 1; frame <= 18; frame++) {
        harness::frame(1);
        CHECK(isPageSwipeActive());
        int px = moved(SWIPE_DIRECTION_DOWN);
        CHECK(abs(px - expectedMove(480, frame * harness::FRAME_MS)) <= 1);
        CHECK(px >= previous);
        CHECK(px - previous <= previousStep);
        // the old screen moved down with it: button A1
        if (A_BTN1_Y + px < 480) {
            CHECK_EQ(shown(A_BTN1_X - 60, A_BTN1_Y + px), ACCENT);
        }
        previousStep = px - previous;
        previous = px;
    }
    CHECK(previous >= 478);

    // and are at the end 300 ms after the first frame
    harness::frame(1);
    CHECK(!isPageSwipeActive());
    CHECK_EQ(display::getActiveAnimationId(), 0u);
    CHECK_EQ(shown(EMPTY_X, 479), WHITE);
    CHECK_EQ(harness::pixel(EMPTY_X, 479) & 0xFFFFFF, WHITE);
    harness::frame(2);
    CHECK_EQ(shown(EMPTY_X, 479), WHITE);

    // the pages are as they were changed, the app context was not asked
    CHECK_EQ(activePageId(), (int)PAGE_ID_GUI_PAGE_LIGHT);
    CHECK_EQ(app()->getNumPagesOnStack(), 2);
    CHECK_EQ(noSwipeFunctionCalls(), 0);
}

TEST("gui/page_swipe: animatePageSwipe moves the screens the way the finger of the swipe moves") {
    static const struct {
        SwipeDirection direction;
        int extent;
    } cases[] = {
        { SWIPE_DIRECTION_DOWN, 480 },
        { SWIPE_DIRECTION_UP, 480 },
        { SWIPE_DIRECTION_RIGHT, 800 },
        { SWIPE_DIRECTION_LEFT, 800 },
    };
    enableSwipe();
    for (auto &c : cases) {
        showPageA();
        app()->pushPage(PAGE_ID_GUI_PAGE_LIGHT);
        animatePageSwipe(app(), c.direction);
        harness::frame(6);
        CHECK(isPageSwipeActive());
        int px = moved(c.direction);
        CHECK(abs(px - expectedMove(c.extent, 5 * harness::FRAME_MS)) <= 1);
        // the rest of the frame is the old screen
        int other =
            c.direction == SWIPE_DIRECTION_DOWN ? SWIPE_DIRECTION_UP :
            c.direction == SWIPE_DIRECTION_UP ? SWIPE_DIRECTION_DOWN :
            c.direction == SWIPE_DIRECTION_RIGHT ? SWIPE_DIRECTION_LEFT : SWIPE_DIRECTION_RIGHT;
        CHECK_EQ(moved(other), 0);
        settle();
        CHECK(!isPageSwipeActive());
        CHECK_EQ(moved(c.direction), c.extent);
    }
    CHECK_EQ(noSwipeFunctionCalls(), 0);
}

TEST("gui/page_swipe: animatePageSwipe starts to move the screens when their first frame is drawn") {
    // the frame of the new pages is drawn late: nothing of the way is lost
    showPageA();
    enableSwipe();
    app()->pushPage(PAGE_ID_GUI_PAGE_LIGHT);
    animatePageSwipe(app(), SWIPE_DIRECTION_DOWN);
    harness::advance(200);
    harness::frame(1);
    CHECK_EQ(moved(SWIPE_DIRECTION_DOWN), 0);
    harness::frame(1);
    CHECK(abs(moved(SWIPE_DIRECTION_DOWN) - expectedMove(480, harness::FRAME_MS)) <= 1);
}

TEST("gui/page_swipe: a touch that starts while animatePageSwipe moves the screens is ignored") {
    showPageA();
    enableSwipe();
    app()->pushPage(PAGE_ID_GUI_PAGE_B);
    animatePageSwipe(app(), SWIPE_DIRECTION_DOWN);
    harness::frame(3);
    // the button of page B is the widget at this place, it is not seen there
    harness::touch(B_BTN1_X, B_BTN1_Y);
    harness::frame(2);
    CHECK(isPageSwipeActive());
    CHECK(getFoundWidgetAtDown().widget == nullptr);
    harness::release();
    harness::frame(4);
    settle();
    CHECK(!isPageSwipeActive());
    CHECK_EQ(g_actions.clickD, 0);
    CHECK_EQ(activePageId(), (int)PAGE_ID_GUI_PAGE_B);
    // and it is clicked when the screens are at the end
    harness::advance(400);
    tap(B_BTN1_X, B_BTN1_Y);
    CHECK_EQ(g_actions.clickD, 1);
}

TEST("gui/page_swipe: animatePageSwipe moves nothing when the default animation duration is 0") {
    showPageA();
    enableSwipe(-1, 0);
    app()->pushPage(PAGE_ID_GUI_PAGE_LIGHT);
    animatePageSwipe(app(), SWIPE_DIRECTION_DOWN);
    CHECK(!isPageSwipeActive());
    CHECK_EQ(display::getActiveAnimationId(), 0u);
    harness::frame(1);
    CHECK_EQ(shown(EMPTY_X, 0), WHITE);
    CHECK_EQ(shown(EMPTY_X, 479), WHITE);
    CHECK_EQ(noSwipeFunctionCalls(), 0);
}

TEST("gui/page_swipe: animatePageSwipe ends the swipe of a finger, the pages stay as they are") {
    showPageA();
    enableSwipe();
    startDrag(EMPTY_X, 100, 0, 1);
    dragTo(EMPTY_X, 100, 0, 1, 100);
    CHECK_EQ(activePageId(), (int)PAGE_ID_GUI_PAGE_LIGHT);

    // a button closes the page the swipe opened
    app()->popPage();
    animatePageSwipe(app(), SWIPE_DIRECTION_UP);
    CHECK(isPageSwipeActive());
    harness::frame(6);
    // the screen with the opened page moves up, the page below comes in
    CHECK(abs(moved(SWIPE_DIRECTION_DOWN) - (480 - expectedMove(480, 5 * harness::FRAME_MS))) <= 1);
    CHECK_EQ(shown(EMPTY_X, 479), BLACK);

    // the finger does nothing anymore
    dragTo(EMPTY_X, 100, 0, 1, 300);
    hold();
    releaseTouch();
    settle();
    CHECK(!isPageSwipeActive());
    CHECK_EQ(g_swipe.finishCount, 0);
    CHECK_EQ(g_swipe.cancelCount, 0);
    CHECK_EQ(activePageId(), (int)PAGE_ID_GUI_PAGE_A);
    CHECK_EQ(app()->getNumPagesOnStack(), 1);
    CHECK_EQ(shown(EMPTY_X, 0), BLACK);
    CHECK_EQ(shown(EMPTY_X, 479), BLACK);
}

TEST("gui/page_swipe: animatePageSwipe shows the active page a swipe of a finger hid") {
    showOverPageA(PAGE_ID_GUI_PAGE_LIGHT);
    enableSwipeBack();
    startDrag(EMPTY_X, 100, 0, 1);
    dragTo(EMPTY_X, 100, 0, 1, 100);
    CHECK(app()->getNumHiddenPages() == 1);

    animatePageSwipe(app(), SWIPE_DIRECTION_DOWN);
    CHECK(app()->getNumHiddenPages() == 0);
    hold();
    releaseTouch();
    settle();
    CHECK(!isPageSwipeActive());
    CHECK_EQ(g_swipe.finishCount, 0);
    CHECK_EQ(g_swipe.cancelCount, 0);
    CHECK_EQ(activePageId(), (int)PAGE_ID_GUI_PAGE_LIGHT);
    CHECK_EQ(app()->getNumPagesOnStack(), 2);
    CHECK_EQ(shown(EMPTY_X, 0), WHITE);
    CHECK_EQ(shown(EMPTY_X, 479), WHITE);
}

TEST("gui/page_swipe: a touch in progress doesn't become a swipe after animatePageSwipe") {
    showPageA();
    enableSwipe();
    press(EMPTY_X, 100);
    app()->pushPage(PAGE_ID_GUI_PAGE_LIGHT);
    animatePageSwipe(app(), SWIPE_DIRECTION_DOWN);
    int asked = g_swipe.canCount;
    moveTo(EMPTY_X, 160);
    CHECK_EQ(g_swipe.canCount, asked);
    CHECK_EQ(g_swipe.startCount, 0);
    releaseTouch();
    settle();
    CHECK(!isPageSwipeActive());
    CHECK_EQ(g_swipe.startCount, 0);
    CHECK_EQ(activePageId(), (int)PAGE_ID_GUI_PAGE_LIGHT);
    CHECK_EQ(app()->getNumPagesOnStack(), 2);
}

TEST("gui/display: the time of the first frame of an animation") {
    showPageA();
    CHECK_EQ(display::getAnimationFirstFrameTime(), 0u);
    startAnimation(0.2f);
    CHECK_EQ(display::getAnimationFirstFrameTime(), 0u);
    harness::advance(100);
    harness::frame(1);
    uint32_t time = display::getAnimationFirstFrameTime();
    CHECK_EQ(time, millis());
    harness::frame(3);
    CHECK_EQ(display::getAnimationFirstFrameTime(), time);
    harness::advance(400);
    harness::frame(1);
    CHECK_EQ(display::getAnimationFirstFrameTime(), 0u);
}
