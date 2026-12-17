/*
 * eez-framework
 *
 * MIT License
 * Copyright 2026 Envox d.o.o.
 * Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the “Software”), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:
 * The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.
 * THE SOFTWARE IS PROVIDED “AS IS”, WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
 */


// The animations of the pages (gui/transition.cpp, gui/layers.cpp and
// AppContext). gui_page_a is black with buttons, gui_page_light is white.

#include "gui_test.h"

#include <eez/flow/flow_defs_v3.h>

using namespace gui_test;

static const uint32_t BLACK = 0x000000;
static const uint32_t WHITE = 0xFFFFFF;
static const uint32_t ACCENT = 0xC06020; // #2060c0

// an empty place of gui_page_a
static const int EMPTY_X = 600, EMPTY_Y = 200;

static uint32_t shown(int x, int y) {
    return harness::presentedPixel(x, y) & 0xFFFFFF;
}

static uint32_t shownGray(int x, int y) {
    uint32_t color = shown(x, y);
    CHECK_EQ(color & 0xFF, color >> 16);
    return color & 0xFF;
}

static const float ANIMATION_DURATION = 0.32f; // 20 frames

// shows gui_page_a, then turns the animations on
static void begin() {
    app()->showPage(PAGE_ID_GUI_PAGE_A);
    harness::frame(2);
    harness::advance(400);
    g_hooks.getDefaultAnimationDuration = []() { return ANIMATION_DURATION; };
}

static void settle() {
    harness::frame(25);
    CHECK(!app()->isAnimated());
}

// the first y (x) from the top (left) where the presented color is not the given
// one, -1: none
static int firstOtherRow(int x, uint32_t color) {
    for (int y = 0; y < (int)DISPLAY_HEIGHT; y++) {
        if (shown(x, y) != color) {
            return y;
        }
    }
    return -1;
}

static int firstOtherColumn(int y, uint32_t color) {
    for (int x = 0; x < (int)DISPLAY_WIDTH; x++) {
        if (shown(x, y) != color) {
            return x;
        }
    }
    return -1;
}

static PageStack &sideStack() {
    static PageStack stack;
    stack.setRootPage(PAGE_ID_GUI_PAGE_LIGHT);
    return stack;
}

TEST("gui/transition: the opposite animations") {
    CHECK_EQ((int)getOppositeAnimation(PAGE_ANIMATION_NONE), (int)PAGE_ANIMATION_NONE);
    CHECK_EQ((int)getOppositeAnimation(PAGE_ANIMATION_SLIDE_DOWN), (int)PAGE_ANIMATION_SLIDE_UP);
    CHECK_EQ((int)getOppositeAnimation(PAGE_ANIMATION_SLIDE_UP), (int)PAGE_ANIMATION_SLIDE_DOWN);
    CHECK_EQ((int)getOppositeAnimation(PAGE_ANIMATION_SLIDE_LEFT), (int)PAGE_ANIMATION_SLIDE_RIGHT);
    CHECK_EQ((int)getOppositeAnimation(PAGE_ANIMATION_SLIDE_RIGHT), (int)PAGE_ANIMATION_SLIDE_LEFT);
    CHECK_EQ((int)getOppositeAnimation(PAGE_ANIMATION_FADE), (int)PAGE_ANIMATION_FADE);
    CHECK_EQ((int)getOppositeAnimation(PAGE_ANIMATION_ZOOM), (int)PAGE_ANIMATION_ZOOM);
}

TEST("gui/transition: a pushed page slides in and pushes the page below out") {
    begin();
    app()->pushPage(PAGE_ID_GUI_PAGE_LIGHT, PAGE_ANIMATION_SLIDE_DOWN);
    // the page is changed at once
    CHECK_EQ(activePageId(), (int)PAGE_ID_GUI_PAGE_LIGHT);
    CHECK(app()->isAnimated());
    CHECK(app()->arePagesSliding());
    harness::frame(1);
    CHECK_EQ(shown(EMPTY_X, 0), BLACK);

    int last = 0;
    for (int i = 0; i < 8; i++) {
        harness::frame(1);
        int row = firstOtherRow(EMPTY_X, WHITE);
        CHECK(row > last);
        last = row;
        CHECK_EQ(shown(EMPTY_X, 479), BLACK);
        // the page below moves with it, its button A1 (20, 20, 200x60) too
        CHECK_EQ(shown(A_BTN1_X - 60, row + 10), BLACK);
        CHECK_EQ(shown(A_BTN1_X - 60, row + A_BTN1_Y), ACCENT);
    }
    settle();
    CHECK_EQ(firstOtherRow(EMPTY_X, WHITE), -1);
}

TEST("gui/transition: the animation starts fast and takes the default duration") {
    begin();
    app()->pushPage(PAGE_ID_GUI_PAGE_LIGHT, PAGE_ANIMATION_SLIDE_RIGHT);
    // the first frame is at the start, the half of the time is 10 frames later
    harness::frame(11);
    // ease-out cubic: 7/8 of the way
    int column = firstOtherColumn(400, WHITE);
    CHECK(column >= 690 && column <= 710);
    harness::frame(9);
    CHECK(app()->isAnimated());
    harness::frame(1);
    CHECK(!app()->isAnimated());
    CHECK_EQ(firstOtherColumn(400, WHITE), -1);
}

TEST("gui/transition: a popped page goes out the opposite way and the page below comes in after it") {
    begin();
    app()->pushPage(PAGE_ID_GUI_PAGE_LIGHT, PAGE_ANIMATION_SLIDE_LEFT);
    settle();
    app()->popPage();
    CHECK_EQ(activePageId(), (int)PAGE_ID_GUI_PAGE_A);
    harness::frame(1);
    CHECK_EQ(shown(0, 400), WHITE);
    harness::frame(5);
    // out to the right: the page below comes in from the left, its button A2
    // (300, 20, 200x60) is one display width before the popped page
    int column = firstOtherColumn(400, BLACK);
    CHECK(column > 400 && column < 800);
    CHECK_EQ(shown(column - 800 + 460, A_BTN2_Y), ACCENT);
    CHECK_EQ(shown(column - 800 + 510, A_BTN2_Y), BLACK);
    settle();
    CHECK_EQ(firstOtherColumn(400, BLACK), -1);
}

TEST("gui/transition: popPage with its own animation") {
    begin();
    app()->pushPage(PAGE_ID_GUI_PAGE_LIGHT, PAGE_ANIMATION_SLIDE_LEFT);
    settle();
    app()->popPage(PAGE_ANIMATION_SLIDE_DOWN);
    harness::frame(5);
    CHECK_EQ(shown(EMPTY_X, 0), BLACK);
    CHECK_EQ(shown(EMPTY_X, 479), WHITE);

    app()->pushPage(PAGE_ID_GUI_PAGE_LIGHT, PAGE_ANIMATION_SLIDE_LEFT);
    app()->popPage(PAGE_ANIMATION_NONE);
    CHECK(!app()->isAnimated());
    harness::frame(1);
    CHECK_EQ(shown(EMPTY_X, 479), BLACK);
}

TEST("gui/transition: without an animation or with the duration 0 the pages are changed at once") {
    begin();
    app()->pushPage(PAGE_ID_GUI_PAGE_LIGHT);
    CHECK(!app()->isAnimated());
    harness::frame(1);
    CHECK_EQ(firstOtherRow(EMPTY_X, WHITE), -1);

    g_hooks.getDefaultAnimationDuration = []() { return 0.0f; };
    TestPage page;
    app()->pushPage(PAGE_ID_GUI_PAGE_A, PAGE_ANIMATION_SLIDE_DOWN, &page);
    CHECK(!app()->isAnimated());
    harness::frame(1);
    CHECK_EQ(shown(EMPTY_X, 479), BLACK);
    app()->popPage();
    CHECK(!app()->isAnimated());
    CHECK_EQ(page.freeCount, 1);
}

TEST("gui/transition: a page fades in and out") {
    begin();
    app()->pushPage(PAGE_ID_GUI_PAGE_LIGHT, PAGE_ANIMATION_FADE);
    CHECK(!app()->arePagesSliding());
    harness::frame(1);
    CHECK_EQ(shown(EMPTY_X, EMPTY_Y), BLACK);
    // evenly: half of the time, half of the color
    harness::frame(10);
    CHECK_NEAR(shownGray(EMPTY_X, EMPTY_Y), 128, 4);
    CHECK_NEAR(shownGray(EMPTY_X, 479), 128, 4);
    settle();
    CHECK_EQ(shown(EMPTY_X, EMPTY_Y), WHITE);

    app()->popPage();
    harness::frame(6);
    CHECK_NEAR(shownGray(EMPTY_X, EMPTY_Y), 191, 4);
    settle();
    CHECK_EQ(shown(EMPTY_X, EMPTY_Y), BLACK);
}

TEST("gui/transition: a page that zooms in grows around its center") {
    begin();
    app()->pushPage(PAGE_ID_GUI_PAGE_LIGHT, PAGE_ANIMATION_ZOOM);
    harness::frame(6);
    // the page covers the middle, its edges are not there yet
    CHECK_EQ(shown(2, 2), BLACK);
    CHECK_EQ(shown(797, 477), BLACK);
    CHECK(shown(400, 400) != BLACK);
    settle();
    CHECK_EQ(shown(2, 2), WHITE);
}

TEST("gui/transition: a popup comes in over the page, the backdrop darkens at its place") {
    app()->showPage(PAGE_ID_GUI_PAGE_LIGHT);
    harness::frame(2);
    g_hooks.getDefaultAnimationDuration = []() { return ANIMATION_DURATION; };
    // gui_popup (200, 120, 400x240)
    app()->pushPage(PAGE_ID_GUI_POPUP, PAGE_ANIMATION_SLIDE_UP);
    harness::frame(1);
    CHECK_EQ(shown(10, 10), WHITE);
    harness::frame(5);
    uint32_t some = shownGray(10, 10);
    CHECK(some < 255);
    harness::frame(5);
    uint32_t more = shownGray(10, 10);
    CHECK(more < some);
    settle();
    uint32_t all = shownGray(10, 10);
    CHECK(all < more);
    uint32_t popup = shown(250, 300);

    app()->popPage();
    harness::frame(10);
    uint32_t less = shownGray(10, 10);
    CHECK(less > all && less < 255);
    settle();
    CHECK_EQ(shown(10, 10), WHITE);
    CHECK(popup != shown(250, 300));
}

////////////////////////////////////////////////////////////////////////////////
// the closed pages

TEST("gui/transition: a closed page is live until the end of its animation, then it is freed") {
    begin();
    TestPage page;
    app()->pushPage(PAGE_ID_GUI_PAGE_LIGHT, PAGE_ANIMATION_SLIDE_LEFT, &page);
    settle();
    app()->popPage();
    CHECK_EQ(page.closedCount, 1);
    CHECK_EQ(page.freeCount, 0);
    CHECK(!app()->isPageOnStack(PAGE_ID_GUI_PAGE_LIGHT));
    harness::frame(10);
    CHECK_EQ(page.freeCount, 0);
    settle();
    CHECK_EQ(page.freeCount, 1);
    CHECK_EQ(page.closedCount, 1);
}

TEST("gui/transition: getPage finds a closed page while it is still drawn, not otherwise") {
    static TestPage page;
    static bool isFound;
    static Page *foundPage;
    harness::g_appContextOverrides.isFocusWidget = [](const WidgetCursor &widgetCursor) {
        if (app()->getActivePageId() == PAGE_ID_GUI_PAGE_A) {
            isFound = app()->isPageOnStack(PAGE_ID_GUI_PAGE_A);
            foundPage = app()->getPage(PAGE_ID_GUI_PAGE_A);
        }
        return false;
    };
    begin();
    app()->showPage(PAGE_ID_GUI_PAGE_LIGHT);
    app()->pushPage(PAGE_ID_GUI_PAGE_A, PAGE_ANIMATION_NONE, &page);
    harness::frame(2);
    app()->popPage(PAGE_ANIMATION_SLIDE_RIGHT);
    isFound = false;
    foundPage = nullptr;
    harness::frame(3);
    CHECK(isFound);
    CHECK(foundPage == &page);
    CHECK(!app()->isPageOnStack(PAGE_ID_GUI_PAGE_A));
    CHECK(app()->getPage(PAGE_ID_GUI_PAGE_A) == nullptr);
    settle();
}

TEST("gui/transition: another change of the pages jumps to the end of the animation") {
    begin();
    TestPage light;
    TestPage pageB;
    app()->pushPage(PAGE_ID_GUI_PAGE_LIGHT, PAGE_ANIMATION_SLIDE_LEFT, &light);
    settle();
    app()->popPage();
    harness::frame(3);
    app()->pushPage(PAGE_ID_GUI_PAGE_B, PAGE_ANIMATION_SLIDE_LEFT, &pageB);
    CHECK_EQ(light.freeCount, 1);
    harness::frame(3);
    // no white page anymore
    CHECK_EQ(firstOtherColumn(400, BLACK), -1);
    app()->popPage();
    CHECK_EQ(pageB.freeCount, 0);
    app()->finishPageTransition();
    CHECK_EQ(pageB.freeCount, 1);
    CHECK(!app()->isAnimated());
}

TEST("gui/transition: the object of a page that goes out can be used for a new page") {
    begin();
    TestPage page;
    app()->pushPage(PAGE_ID_GUI_PAGE_LIGHT, PAGE_ANIMATION_FADE, &page);
    settle();
    app()->popPage();
    harness::frame(3);
    app()->pushPage(PAGE_ID_GUI_PAGE_B, PAGE_ANIMATION_FADE, &page);
    // closed, and not freed: it is made ready for the new page already
    CHECK_EQ(page.closedCount, 1);
    CHECK_EQ(page.freeCount, 0);
    CHECK(app()->getActivePage() == &page);
    settle();
    CHECK_EQ(page.freeCount, 0);
    app()->popPage();
    settle();
    CHECK_EQ(page.freeCount, 1);
}

TEST("gui/transition: popPages moves the closed pages together with the animation of the lowest one") {
    begin();
    app()->pushPage(PAGE_ID_GUI_PAGE_LIGHT, PAGE_ANIMATION_SLIDE_LEFT);
    app()->pushPage(PAGE_ID_GUI_POPUP, PAGE_ANIMATION_FADE);
    settle();
    uint32_t dimmed = shown(799, 400);
    app()->popPages(2);
    harness::frame(3);
    CHECK(app()->arePagesSliding());
    CHECK_EQ(shown(5, 400), BLACK);
    CHECK_EQ(shown(799, 400), dimmed);
    settle();
    CHECK_EQ(activePageId(), (int)PAGE_ID_GUI_PAGE_A);
    CHECK_EQ(shown(799, 400), BLACK);
}

TEST("gui/transition: a replaced page goes out with the animation of the new one") {
    begin();
    app()->pushPage(PAGE_ID_GUI_PAGE_B, PAGE_ANIMATION_SLIDE_LEFT);
    settle();
    app()->replacePage(PAGE_ID_GUI_PAGE_LIGHT, PAGE_ANIMATION_FADE);
    harness::frame(11);
    CHECK_NEAR(shownGray(EMPTY_X, 100), 128, 4);
    settle();
    // and the new one as it came in
    app()->popPage();
    CHECK(!app()->arePagesSliding());
    CHECK(app()->isAnimated());
    settle();
    CHECK_EQ(activePageId(), (int)PAGE_ID_GUI_PAGE_A);

    // replaced without an animation: it goes out as the page before it would
    app()->pushPage(PAGE_ID_GUI_PAGE_B, PAGE_ANIMATION_SLIDE_LEFT);
    settle();
    app()->replacePage(PAGE_ID_GUI_PAGE_LIGHT);
    CHECK(!app()->isAnimated());
    app()->popPage();
    CHECK(app()->arePagesSliding());
}

TEST("gui/transition: showPage animates the new page and the old one") {
    begin();
    app()->showPage(PAGE_ID_GUI_PAGE_LIGHT, PAGE_ANIMATION_SLIDE_UP);
    CHECK_EQ(app()->getNumPagesOnStack(), 1);
    harness::frame(2);
    CHECK_EQ(shown(EMPTY_X, 0), BLACK);
    CHECK_EQ(shown(EMPTY_X, 479), WHITE);
    // the old page goes up as far as the new one has come, its "Off" button
    // (20, 120, 200x60) too
    int way = DISPLAY_HEIGHT - firstOtherRow(EMPTY_X, BLACK);
    CHECK(way > 20 && way < 100);
    CHECK_EQ(shown(A_DISABLED_X - 60, 110 - way), BLACK);
    CHECK_EQ(shown(A_DISABLED_X - 60, A_DISABLED_Y - way), ACCENT);
    settle();
    CHECK_EQ(shown(EMPTY_X, 0), WHITE);
}

////////////////////////////////////////////////////////////////////////////////
// page stacks

TEST("gui/transition: a stack slides in in place of the main stack and out again") {
    begin();
    app()->showStack(sideStack(), PAGE_ANIMATION_SLIDE_DOWN);
    harness::frame(4);
    CHECK_EQ(shown(EMPTY_X, 0), WHITE);
    CHECK_EQ(shown(EMPTY_X, 479), BLACK);
    // the main page goes down below it, with its button A1 (20, 20, 200x60)
    int row = firstOtherRow(EMPTY_X, WHITE);
    CHECK_EQ(shown(A_BTN1_X - 60, row + 10), BLACK);
    CHECK_EQ(shown(A_BTN1_X - 60, row + A_BTN1_Y), ACCENT);
    settle();
    CHECK_EQ(shown(EMPTY_X, 479), WHITE);

    // the opposite way: the main page comes in from below
    app()->showMainStack();
    harness::frame(4);
    CHECK_EQ(shown(EMPTY_X, 0), WHITE);
    CHECK_EQ(shown(EMPTY_X, 479), BLACK);
    row = firstOtherRow(EMPTY_X, WHITE);
    CHECK_EQ(shown(A_BTN1_X - 60, row + 10), BLACK);
    CHECK_EQ(shown(A_BTN1_X - 60, row + A_BTN1_Y), ACCENT);
    settle();
    CHECK_EQ(shown(EMPTY_X, 0), BLACK);
}

TEST("gui/transition: all the pages of a stack slide together with the backdrop") {
    begin();
    app()->showStack(sideStack());
    app()->pushPage(PAGE_ID_GUI_POPUP);
    settle();
    uint32_t dimmed = shown(10, 10);
    CHECK(dimmed != WHITE && dimmed != BLACK);
    app()->showMainStack(PAGE_ANIMATION_NONE);
    harness::frame(1);

    app()->showStack(sideStack(), PAGE_ANIMATION_SLIDE_RIGHT);
    harness::frame(5);
    int column = firstOtherColumn(10, dimmed);
    CHECK(column > 100 && column < 800);
    CHECK_EQ(shown(column, 10), BLACK);
    settle();
    CHECK_EQ(shown(799, 10), dimmed);
    app()->clearStack(sideStack());
}

TEST("gui/transition: a page context is set while the pages of the other stack are drawn") {
    static int32_t context;
    static int32_t contextOfMainPage;
    harness::g_appContextOverrides.getPageContext = []() { return context; };
    harness::g_appContextOverrides.setPageContext = [](int32_t newContext) { context = newContext; };
    begin();
    context = 1;
    // asked for the widgets of the pages
    harness::g_appContextOverrides.isFocusWidget = [](const WidgetCursor &widgetCursor) {
        if (app()->getActivePageId() == PAGE_ID_GUI_PAGE_A) {
            contextOfMainPage = context;
        }
        return false;
    };
    static PageStack stack;
    stack.setRootPage(PAGE_ID_GUI_PAGE_LIGHT, 2);
    app()->showStack(stack, PAGE_ANIMATION_SLIDE_DOWN);
    CHECK_EQ(context, 2);
    harness::frame(3);
    CHECK_EQ(contextOfMainPage, 1);
    CHECK_EQ(context, 2);
    settle();
    CHECK_EQ(context, 2);
}

////////////////////////////////////////////////////////////////////////////////
// held

TEST("gui/transition: a held transition stays at its position, whatever the clock") {
    begin();
    REQUIRE(app()->showStackHeld(sideStack(), PAGE_ANIMATION_SLIDE_RIGHT));
    CHECK(app()->isPageTransitionHeld());
    CHECK(!app()->isAnimated());
    app()->setPageTransitionPosition(0.25f);
    harness::frame(2);
    CHECK_EQ(firstOtherColumn(400, WHITE), 200);
    harness::advance(5000);
    harness::frame(5);
    CHECK_EQ(firstOtherColumn(400, WHITE), 200);

    app()->setPageTransitionPosition(0.75f);
    harness::frame(1);
    CHECK_EQ(firstOtherColumn(400, WHITE), 600);

    app()->finishPageTransition();
    CHECK(!app()->isPageTransitionHeld());
    harness::frame(1);
    CHECK_EQ(firstOtherColumn(400, WHITE), -1);
}

TEST("gui/transition: a held transition is drawn again only when something changed") {
    begin();
    REQUIRE(app()->showStackHeld(sideStack(), PAGE_ANIMATION_SLIDE_RIGHT));
    app()->setPageTransitionPosition(0.25f);
    harness::frame(3);
    int presented = harness::presentedFrameCount();
    harness::frame(10);
    CHECK_EQ(harness::presentedFrameCount(), presented);
    app()->setPageTransitionPosition(0.5f);
    harness::frame(3);
    CHECK_EQ(harness::presentedFrameCount(), presented + 1);
}

TEST("gui/transition: a canceled transition shows the stack shown before, its pages are as they were") {
    begin();
    TestPage page;
    app()->pushPage(PAGE_ID_GUI_PAGE_B, PAGE_ANIMATION_NONE, &page);
    uint32_t instanceId = app()->getActivePageInstanceId();
    REQUIRE(app()->showStackHeld(sideStack(), PAGE_ANIMATION_SLIDE_RIGHT));
    app()->setPageTransitionPosition(0.5f);
    harness::frame(2);
    app()->cancelPageTransition();
    CHECK(app()->isMainStackShown());
    CHECK_EQ(app()->getActivePageInstanceId(), instanceId);
    CHECK_EQ(page.closedCount, 0);
    harness::frame(1);
    CHECK_EQ(firstOtherColumn(400, BLACK), -1);
}

TEST("gui/transition: only a slide is held, and only when the stack changes") {
    begin();
    CHECK(!app()->showStackHeld(app()->getMainStack(), PAGE_ANIMATION_SLIDE_RIGHT));
    CHECK(!app()->showStackHeld(sideStack(), PAGE_ANIMATION_FADE));
    // shown at once
    CHECK(!app()->isMainStackShown());
    CHECK(!app()->isAnimated());
}

////////////////////////////////////////////////////////////////////////////////
// touch

TEST("gui/transition: a touch while the pages slide ends the slide and is for the page that came in") {
    begin();
    app()->pushPage(PAGE_ID_GUI_PAGE_B, PAGE_ANIMATION_SLIDE_LEFT);
    harness::frame(2);
    CHECK(app()->arePagesSliding());
    harness::touch(B_BTN1_X, B_BTN1_Y);
    harness::frame(1);
    CHECK(!app()->arePagesSliding());
    harness::frame(2);
    CHECK(getFoundWidgetAtDown().widget != nullptr);
    harness::release();
    harness::frame(4);
    CHECK_EQ(g_actions.clickD, 1);

    // and when the page goes out: for the page below it
    harness::advance(400);
    app()->popPage();
    harness::frame(2);
    CHECK(app()->arePagesSliding());
    harness::touch(A_BTN1_X, A_BTN1_Y);
    harness::frame(3);
    CHECK(!app()->arePagesSliding());
    harness::release();
    harness::frame(4);
    CHECK_EQ(g_actions.clickA, 1);
    CHECK_EQ(g_actions.clickD, 1);
}

TEST("gui/transition: a tap of one frame while the pages slide") {
    begin();
    app()->pushPage(PAGE_ID_GUI_PAGE_B, PAGE_ANIMATION_SLIDE_LEFT);
    harness::frame(2);
    harness::touch(B_BTN1_X, B_BTN1_Y);
    harness::frame(1);
    harness::release();
    harness::frame(4);
    CHECK_EQ(g_actions.clickD, 1);
    CHECK(getFoundWidgetAtDown().widget == nullptr || !g_activeWidget);
}

TEST("gui/transition: an accidental second tap doesn't end the slide") {
    begin();
    press(B_BTN1_X, B_BTN1_Y);
    releaseTouch();
    g_actions = {};
    app()->pushPage(PAGE_ID_GUI_PAGE_B, PAGE_ANIMATION_SLIDE_LEFT);
    harness::frame(2);
    harness::touch(B_BTN1_X, B_BTN1_Y);
    harness::frame(2);
    CHECK(app()->arePagesSliding());
    settle();
    harness::release();
    harness::frame(4);
    CHECK_EQ(g_actions.clickD, 0);
}

TEST("gui/transition: a page that fades in can be touched, the one that fades out not") {
    begin();
    app()->pushPage(PAGE_ID_GUI_PAGE_B, PAGE_ANIMATION_FADE);
    harness::frame(2);
    harness::touch(B_BTN1_X, B_BTN1_Y);
    harness::frame(3);
    harness::release();
    harness::frame(4);
    CHECK_EQ(g_actions.clickD, 1);
    CHECK(app()->isAnimated());
    settle();
    harness::advance(400);

    app()->popPage();
    harness::frame(2);
    harness::advance(400);
    // the button of the page that goes out, then of the page below
    harness::touch(B_BTN1_X, B_BTN1_Y);
    harness::frame(3);
    harness::release();
    harness::frame(3);
    CHECK_EQ(g_actions.clickD, 1);
    CHECK(app()->isAnimated());
    harness::touch(A_BTN1_X, A_BTN1_Y);
    harness::frame(3);
    harness::release();
    harness::frame(4);
    CHECK_EQ(g_actions.clickA, 1);
}
