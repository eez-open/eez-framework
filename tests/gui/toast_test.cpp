/*
 * eez-framework
 *
 * MIT License
 * Copyright 2026 Envox d.o.o.
 * Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the “Software”), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:
 * The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.
 * THE SOFTWARE IS PROVIDED “AS IS”, WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
 */


#include <string.h>

#include "gui_test.h"

using namespace gui_test;

static ToastPage *shownToastPage() {
    REQUIRE(isToastShown());
    return app()->getToasts().getShownPage();
}

static bool findToastButton(int &x, int &y, WidgetCursor *found = nullptr) {
    return findInternalWidget(shownToastPage(), [](const WidgetCursor &wc) { return wc.widget->type == WIDGET_TYPE_BUTTON; }, x, y, found);
}

static const char *toastButtonLabel() {
    int x, y;
    WidgetCursor button;
    REQUIRE(findToastButton(x, y, &button));
    return ((const ButtonWidget *)button.widget)->text;
}

static void showPageA() {
    app()->showPage(PAGE_ID_GUI_PAGE_A);
    harness::frame(2);
    harness::advance(400);
}

// the toast is drawn and can be touched
static void waitToast() {
    harness::frame(2);
    harness::advance(400);
}

static void tapToastButton() {
    int x, y;
    REQUIRE(findToastButton(x, y));
    tap(x, y);
}

// checksum of the presented frame inside the rect
static uint32_t checksum(const Rect &rect) {
    uint32_t sum = 0;
    for (int yy = rect.y; yy < rect.y + rect.h; yy++) {
        for (int xx = rect.x; xx < rect.x + rect.w; xx++) {
            sum = sum * 31 + (harness::pixel(xx, yy) & 0xFFFFFF);
        }
    }
    return sum;
}

static Rect toastRect() {
    auto page = shownToastPage();
    return { (int16_t)page->x, (int16_t)page->y, (int16_t)page->width, (int16_t)page->height };
}

static int g_actionCount;
static int g_actionParam;
static int g_dismissedCount;
static int g_dismissedParam;
static std::string g_toastInAction;

// an error toast with a button, its callbacks are counted
static Toast makeToast(const char *message, int param = 0) {
    Toast toast;
    toast.type = ERROR_TOAST;
    toast.message = message;
    toast.buttonLabel = "Close";
    toast.actionWithParam = [](int param) { g_actionCount++; g_actionParam = param; };
    toast.dismissed = [](int param) { g_dismissedCount++; g_dismissedParam = param; };
    toast.param = param;
    return toast;
}

static const float ANIMATION_DURATION = 0.16f; // 10 frames

static void enableAnimations() {
    g_hooks.getDefaultAnimationDuration = []() { return ANIMATION_DURATION; };
}

////////////////////////////////////////////////////////////////////////////////
// what is shown and until when

TEST("gui/toast: a toast is shown above the page, which stays the active page") {
    showPageA();
    app()->infoMessage("info");
    CHECK_EQ(toastMessage(), std::string("info"));
    CHECK_EQ(activePageId(), (int)PAGE_ID_GUI_PAGE_A);
    CHECK_EQ(app()->getNumPagesOnStack(), 1);
}

TEST("gui/toast: infoMessage shows a toast without a button") {
    app()->infoMessage("info");
    CHECK(!app()->getToasts().isButtonShown());
    int x, y;
    CHECK(!findToastButton(x, y));
}

TEST("gui/toast: a toast without a button is closed after 1 s") {
    app()->infoMessage("info");
    harness::frame(55);
    CHECK(isToastShown());
    harness::frame(10);
    CHECK(!isToastShown());
}

TEST("gui/toast: an error toast has a Close button and is not closed by time") {
    app()->errorMessage("error");
    CHECK(app()->getToasts().isButtonShown());
    harness::frame(200);
    CHECK(isToastShown());
    CHECK_STR(toastButtonLabel(), "Close");
}

TEST("gui/toast: an error toast with autoDismiss has no button and is closed after 1 s") {
    app()->errorMessage("error", true);
    CHECK(!app()->getToasts().isButtonShown());
    harness::frame(65);
    CHECK(!isToastShown());
}

TEST("gui/toast: the toast stays when the pages below it are changed") {
    app()->errorMessage("error");
    app()->pushPage(PAGE_ID_GUI_PAGE_A);
    CHECK_EQ(activePageId(), (int)PAGE_ID_GUI_PAGE_A);
    CHECK_EQ(toastMessage(), std::string("error"));
    app()->showPage(PAGE_ID_GUI_DIALOG);
    CHECK_EQ(toastMessage(), std::string("error"));
}

TEST("gui/toast: a toast is shown also when the page stack is full") {
    for (int i = 0; i < 9; i++) {
        app()->pushPage(i % 2 ? PAGE_ID_GUI_PAGE_A : PAGE_ID_GUI_PAGE_B);
    }
    REQUIRE(app()->getNumPagesOnStack() == 10);
    app()->errorMessage("error");
    CHECK(isToastShown());
    CHECK_EQ(app()->getNumPagesOnStack(), 10);
}

////////////////////////////////////////////////////////////////////////////////
// touch

TEST("gui/toast: the Close button closes the toast") {
    showPageA();
    app()->errorMessage("error");
    waitToast();
    tapToastButton();
    CHECK(!isToastShown());
    CHECK_EQ(activePageId(), (int)PAGE_ID_GUI_PAGE_A);
}

TEST("gui/toast: the action is executed after the toast is closed") {
    showPageA();
    app()->infoMessage("saved", []() {
        g_actionCount++;
        g_toastInAction = toastMessage();
    }, "Show");
    waitToast();
    tapToastButton();
    CHECK_EQ(g_actionCount, 1);
    CHECK_EQ(g_toastInAction, std::string("<no toast>"));
}

TEST("gui/toast: the button calls the action with the parameter, the toast is not dismissed") {
    showPageA();
    app()->showToast(makeToast("module error", 3));
    waitToast();
    tapToastButton();
    CHECK_EQ(g_actionCount, 1);
    CHECK_EQ(g_actionParam, 3);
    CHECK_EQ(g_dismissedCount, 0);
}

TEST("gui/toast: a touch outside of a toast with a button dismisses it, the button below is not clicked") {
    showPageA();
    app()->showToast(makeToast("error", 7));
    waitToast();
    tap(A_BTN1_X, A_BTN1_Y);
    CHECK(!isToastShown());
    CHECK_EQ(g_dismissedCount, 1);
    CHECK_EQ(g_dismissedParam, 7);
    CHECK_EQ(g_actionCount, 0);
    CHECK_EQ(g_actions.clickA, 0);
}

TEST("gui/toast: a toast without a button lets the touches through to the page") {
    showPageA();
    app()->infoMessage("info");
    waitToast();
    tap(A_BTN1_X, A_BTN1_Y);
    CHECK_EQ(g_actions.clickA, 1);
}

TEST("gui/toast: a touch outside of a toast with a button doesn't close the popup below it") {
    showPageA();
    app()->pushPage(PAGE_ID_GUI_POPUP);
    app()->errorMessage("error");
    waitToast();
    tap(20, 460);
    CHECK(!isToastShown());
    CHECK_EQ(activePageId(), (int)PAGE_ID_GUI_POPUP);
}

TEST("gui/toast: pressButton and close do what a touch does") {
    app()->showToast(makeToast("error", 5));
    app()->getToasts().pressButton();
    CHECK(!isToastShown());
    CHECK_EQ(g_actionParam, 5);
    CHECK_EQ(g_dismissedCount, 0);

    app()->showToast(makeToast("error", 6));
    app()->getToasts().close();
    CHECK(!isToastShown());
    CHECK_EQ(g_actionCount, 1);
    CHECK_EQ(g_dismissedParam, 6);

    // no toast, or one without a button: nothing to press
    app()->getToasts().pressButton();
    app()->infoMessage("info");
    app()->getToasts().pressButton();
    CHECK(isToastShown());
    CHECK_EQ(g_actionCount, 1);
}

////////////////////////////////////////////////////////////////////////////////
// more than one toast

TEST("gui/toast: the toasts are shown one after another") {
    app()->showToast(makeToast("first"));
    app()->showToast(makeToast("second"));
    app()->infoMessage("third");
    CHECK_EQ(toastMessage(), std::string("first"));
    app()->getToasts().close();
    CHECK_EQ(toastMessage(), std::string("second"));
    app()->getToasts().close();
    CHECK_EQ(toastMessage(), std::string("third"));
    CHECK_EQ(g_dismissedCount, 2);
    // the time starts when it is shown
    harness::frame(55);
    CHECK_EQ(toastMessage(), std::string("third"));
    harness::frame(10);
    CHECK(!isToastShown());
}

TEST("gui/toast: the same message without a button again only stays longer") {
    app()->infoMessage("info");
    harness::frame(40);
    app()->infoMessage("info");
    harness::frame(40);
    CHECK_EQ(toastMessage(), std::string("info"));
    harness::frame(30);
    CHECK(!isToastShown());

    // also when it waits
    app()->errorMessage("error");
    app()->infoMessage("info");
    app()->infoMessage("info");
    app()->getToasts().close();
    CHECK_EQ(toastMessage(), std::string("info"));
    app()->getToasts().close();
    CHECK(!isToastShown());

    // also with the Close button
    app()->errorMessage("error");
    app()->errorMessage("error");
    app()->getToasts().close();
    CHECK(!isToastShown());
}

TEST("gui/toast: the same message as an error is another toast") {
    app()->infoMessage("message");
    app()->errorMessage("message", true);
    app()->getToasts().close();
    CHECK_EQ(toastMessage(), std::string("message"));
}

TEST("gui/toast: a toast with the same id takes the place of the older one, which is dismissed") {
    Toast toast = makeToast("10 %", 1);
    toast.id = 100;
    app()->showToast(toast);
    app()->showToast(makeToast("other", 2));

    toast = makeToast("20 %", 3);
    toast.id = 100;
    app()->showToast(toast);
    CHECK_EQ(toastMessage(), std::string("20 %"));
    CHECK_EQ(g_dismissedCount, 1);
    CHECK_EQ(g_dismissedParam, 1);

    app()->getToasts().close();
    CHECK_EQ(toastMessage(), std::string("other"));
    app()->getToasts().close();
    CHECK(!isToastShown());
}

TEST("gui/toast: when too many toasts wait the oldest waiting one is dismissed") {
    char message[16];
    for (int i = 0; i < 9; i++) {
        snprintf(message, sizeof(message), "toast %d", i);
        app()->showToast(makeToast(message, i));
    }
    CHECK_EQ(g_dismissedCount, 1);
    CHECK_EQ(g_dismissedParam, 1);
    CHECK_EQ(toastMessage(), std::string("toast 0"));
    app()->getToasts().close();
    CHECK_EQ(toastMessage(), std::string("toast 2"));
}

TEST("gui/toast: close with a function closes the shown and the waiting toasts it accepts") {
    app()->showToast(makeToast("a", 1));
    app()->showToast(makeToast("b", 2));
    app()->showToast(makeToast("c", 1));
    app()->showToast(makeToast("d", 2));
    app()->getToasts().close([](const Toast &toast) { return toast.param == 1; });
    CHECK_EQ(g_dismissedCount, 2);
    CHECK_EQ(toastMessage(), std::string("b"));
    app()->getToasts().close();
    CHECK_EQ(toastMessage(), std::string("d"));
}

TEST("gui/toast: the action can show another toast") {
    app()->infoMessage("question", []() { app()->infoMessage("answer"); }, "Ask");
    app()->getToasts().pressButton();
    CHECK_EQ(toastMessage(), std::string("answer"));
}

////////////////////////////////////////////////////////////////////////////////
// the animation

TEST("gui/toast: a toast comes in and goes out with an animation") {
    enableAnimations();
    showPageA();
    uint32_t page = harness::pixel(400, 120) & 0xFFFFFF;
    app()->infoMessage("a message in the middle");
    Rect rect = toastRect();
    int x = rect.x + 4;
    int y = rect.y + 4;

    harness::frame(1);
    CHECK(app()->isAnimated());
    CHECK_EQ(harness::pixel(x, y) & 0xFFFFFF, page);
    harness::frame(12);
    CHECK(!app()->isAnimated());
    uint32_t color = harness::pixel(x, y) & 0xFFFFFF;
    CHECK(color != page);

    // 1 s after it is at its place
    harness::frame(55);
    CHECK(isToastShown());
    CHECK_EQ(harness::pixel(x, y) & 0xFFFFFF, color);
    harness::frame(10);
    CHECK(!isToastShown());
    // it is still seen on its way out
    CHECK(app()->isAnimated());
    uint32_t center = harness::pixel(rect.x + rect.w / 2, rect.y + 4) & 0xFFFFFF;
    CHECK(center != page);
    harness::frame(12);
    CHECK(!app()->isAnimated());
    CHECK_EQ(harness::pixel(rect.x + rect.w / 2, rect.y + 4) & 0xFFFFFF, page);
}

TEST("gui/toast: the next toast comes in when the one before it is gone") {
    enableAnimations();
    showPageA();
    app()->errorMessage("first");
    app()->errorMessage("second");
    harness::frame(15);
    CHECK_EQ(toastMessage(), std::string("first"));
    app()->getToasts().close();
    CHECK(!isToastShown());
    harness::frame(5);
    CHECK(!isToastShown());
    CHECK(app()->isAnimated());
    harness::frame(8);
    CHECK_EQ(toastMessage(), std::string("second"));
    CHECK(app()->isAnimated());
    harness::frame(12);
    CHECK(!app()->isAnimated());
}

TEST("gui/toast: a toast on its way out gets no touches") {
    enableAnimations();
    showPageA();
    app()->showToast(makeToast("error"));
    harness::frame(15);
    harness::advance(400);
    int x, y;
    REQUIRE(findToastButton(x, y));
    app()->getToasts().close();
    CHECK_EQ(g_dismissedCount, 1);
    tap(x, y);
    CHECK_EQ(g_actionCount, 0);
    CHECK_EQ(g_dismissedCount, 1);
}

TEST("gui/toast: finishAnimations shows the next toast at its place") {
    enableAnimations();
    app()->errorMessage("first");
    app()->errorMessage("second");
    harness::frame(3);
    app()->finishAnimations();
    CHECK(!app()->isAnimated());
    CHECK_EQ(toastMessage(), std::string("first"));
    app()->getToasts().close();
    harness::frame(3);
    app()->finishAnimations();
    CHECK(!app()->isAnimated());
    CHECK_EQ(toastMessage(), std::string("second"));
}

////////////////////////////////////////////////////////////////////////////////
// how it looks

TEST("gui/toast: a toast with a button has the backdrop, a toast without has not") {
    showPageA();
    uint32_t accent = harness::pixel(A_BTN1_X - 60, A_BTN1_Y) & 0xFFFFFF;
    app()->infoMessage("info");
    harness::frame(2);
    CHECK_EQ(harness::pixel(A_BTN1_X - 60, A_BTN1_Y) & 0xFFFFFF, accent);
    app()->getToasts().close();
    app()->errorMessage("error");
    harness::frame(2);
    CHECK(((harness::pixel(A_BTN1_X - 60, A_BTN1_Y) & 0xFFFFFF) != accent));
    app()->getToasts().close();
    harness::frame(2);
    CHECK_EQ(harness::pixel(A_BTN1_X - 60, A_BTN1_Y) & 0xFFFFFF, accent);
}

TEST("gui/toast: the toast is centered in the upper half of the display") {
    app()->infoMessage("centered");
    auto toast = shownToastPage();
    CHECK(toast->height <= 480 / 2);
    CHECK_EQ(toast->x, (800 - toast->width) / 2);
    CHECK_EQ(toast->y, (480 / 2 - toast->height) / 2);
}

TEST("gui/toast: the toast is placed in the app context that is not at 0, 0") {
    // e.g. the device app context inside the simulator front panel; the frame
    // rendering sets the rect from the AppView, so no frame runs here
    app()->showPage(PAGE_ID_GUI_PAGE_A);
    app()->rect.x = 100;
    app()->rect.y = 50;
    app()->infoMessage("info");
    auto toast = shownToastPage();
    CHECK_EQ(toast->x, 100 + (800 - toast->width) / 2);
    CHECK_EQ(toast->y, 50 + (480 / 2 - toast->height) / 2);
}

TEST("gui/toast: a toast taller than the upper half uses space from the lower half") {
    // gui_dialog (250, 150, 300x180): upper half is 90 px tall
    app()->showPage(PAGE_ID_GUI_DIALOG);
    app()->errorMessage("line 1\nline 2\nline 3");
    auto toast = shownToastPage();
    REQUIRE(toast->height > 180 / 2);
    REQUIRE(toast->height <= 180);
    CHECK_EQ(toast->x, 250 + (300 - toast->width) / 2);
    CHECK_EQ(toast->y, 150 + (180 - toast->height) / 2);
    app()->getToasts().close();

    // gui_popup2 (300, 200, 200x80): toast taller than the full height stays at top
    app()->showPage(PAGE_ID_GUI_POPUP2);
    app()->errorMessage("line 1\nline 2\nline 3");
    toast = shownToastPage();
    REQUIRE(toast->height > 80);
    CHECK_EQ(toast->y, 200);
}

TEST("gui/toast: the toast text is at least 80 px wide") {
    // info_alert: border 2, padding 8
    app()->infoMessage("x");
    CHECK_EQ(shownToastPage()->width, 2 + 8 + 80 + 8 + 2);
}

static Rect infoToastRect(const char *message) {
    app()->infoMessage(message);
    Rect rect = toastRect();
    app()->getToasts().close();
    return rect;
}

TEST("gui/toast: a toast message is split into up to three lines") {
    // RobotoCondensed: 26 px line height
    int h1 = infoToastRect("one").h;
    int h2 = infoToastRect("one\ntwo").h;
    int h3 = infoToastRect("one\ntwo\nthree").h;
    CHECK_EQ(h2 - h1, 26);
    CHECK_EQ(h3 - h2, 26);
    // the fourth line stays in the third line
    CHECK_EQ(infoToastRect("one\ntwo\nthree\nfour").h, h3);
}

TEST("gui/toast: the toast is as wide as its longest line") {
    int w = infoToastRect("a much longer second line of the toast").w;
    CHECK_EQ(infoToastRect("short\na much longer second line of the toast").w, w);
}

TEST("gui/toast: the toast shows a copy of the message") {
    char buffer[32];
    strcpy(buffer, "first message");
    app()->infoMessage(buffer);
    harness::frame(2);
    uint32_t before = checksum(toastRect());
    strcpy(buffer, "other message");
    refreshScreen();
    harness::frame(2);
    CHECK_EQ(checksum(toastRect()), before);
}

// the pixels in the area that are not of the color (0xRRGGBB)
static int countOtherColor(int x, int y, int w, int h, uint32_t color) {
    int n = 0;
    for (int yy = y; yy < y + h; yy++) {
        for (int xx = x; xx < x + w; xx++) {
            if ((harness::pixel(xx, yy) & 0xFFFFFF) != color) {
                n++;
            }
        }
    }
    return n;
}

TEST("gui/toast: the toast lines are inside the border and the padding of the toast style") {
    // info_alert: border 2, padding 8; the lines are drawn in its font and
    // color, not in boxes of the style (no border, background or padding per
    // line)
    app()->infoMessage("one\ntwo");
    harness::frame(2);
    auto toast = shownToastPage();
    uint32_t accent = harness::pixel(toast->x + 2, toast->y + 2) & 0xFFFFFF;
    // the padding above the lines and on their left
    CHECK_EQ(countOtherColor(toast->x + 2, toast->y + 2, toast->width - 4, 8, accent), 0);
    CHECK_EQ(countOtherColor(toast->x + 2, toast->y + 10, 8, toast->height - 12, accent), 0);
    // the text is there
    CHECK(countOtherColor(toast->x + 10, toast->y + 10, toast->width - 20, toast->height - 20, accent) > 0);
}

TEST("gui/toast: the button has the button style of the toast type") {
    int x, y;
    WidgetCursor button;
    app()->errorMessage("error");
    REQUIRE(findToastButton(x, y, &button));
    CHECK_EQ((int)button.widget->style, (int)EEZ_STYLE_ID_ERROR_ALERT_BUTTON);
    app()->getToasts().close();

    app()->infoMessage("info", []() {}, "Do");
    REQUIRE(findToastButton(x, y, &button));
    CHECK_EQ((int)button.widget->style, (int)EEZ_STYLE_ID_INFO_ALERT_BUTTON);
}

TEST("gui/toast: a toast is not wider than the display") {
    // e.g. DISP:WIND:ERR with a 128 character message
    std::string message(128, 'W');
    app()->errorMessage(message.c_str());
    auto toast = shownToastPage();
    CHECK(toast->width <= 800);
    CHECK(toast->x >= 0);
}

TEST("gui/toast: the toast keeps its message when the caller's buffer is freed") {
    // also one that waits
    char *buffer = (char *)malloc(32);
    strcpy(buffer, "Trip on channel 1");
    app()->errorMessage(buffer);
    strcpy(buffer, "Trip on channel 2");
    app()->errorMessage(buffer);
    ::free(buffer);
    // the freed memory is used again (seen also without AddressSanitizer)
    char *other = (char *)malloc(32);
    strcpy(other, "Xxxx xx xxxxxxx x");
    harness::frame(2);
    CHECK_EQ(toastMessage(), std::string("Trip on channel 1"));
    app()->getToasts().close();
    CHECK_EQ(toastMessage(), std::string("Trip on channel 2"));
    ::free(other);
}

TEST("gui/toast: a long button label is cut at a UTF-8 character boundary") {
    // 47 bytes fit in the label buffer: 45 x 'a' and then a 2-byte character
    std::string label(45, 'a');
    label += "\xc3\xb1\xc3\xb1";
    app()->errorMessage("error", []() {}, label.c_str());
    std::string expected = std::string(45, 'a') + "\xc3\xb1";
    CHECK_STR(toastButtonLabel(), expected.c_str());
}
