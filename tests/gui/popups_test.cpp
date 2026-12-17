/*
 * eez-framework tests: the internal pages of gui/page.cpp (toast, question,
 * menu with buttons, select from enum) and AppContext::yesNoDialog.
 */

#include <stdlib.h>
#include <string.h>
#include <string>
#include <vector>

#include <eez/flow/flow_defs_v3.h>

#include "gui_test.h"

using namespace gui_test;

static int countButtons(InternalPage *page, int action) {
    int count = 0;
    for (int i = 0; i < 8; i++) {
        int x, y;
        if (findInternalWidget(page, [&](const WidgetCursor &wc) { return getWidgetAction(wc) == action && wc.cursor == i; }, x, y)) {
            count++;
        }
    }
    return count;
}

static void showPageA() {
    app()->showPage(PAGE_ID_GUI_PAGE_A);
    harness::frame(2);
    harness::advance(400);
}

////////////////////////////////////////////////////////////////////////////////
// question

static int g_questionCallbackCount;
static unsigned g_questionButton;
static void *g_questionUserParam;

static void questionCallback(void *userParam, unsigned buttonIndex) {
    g_questionCallbackCount++;
    g_questionButton = buttonIndex;
    g_questionUserParam = userParam;
}

static Value makeButtons(int n, const char **labels) {
    Value buttons = Value::makeArrayRef(n, flow::defs_v3::ARRAY_TYPE_STRING, 0);
    for (int i = 0; i < n; i++) {
        buttons.getArray()->values[i] = Value(labels[i]);
    }
    return buttons;
}

static bool questionButtonPosition(int i, int &x, int &y) {
    auto page = (InternalPage *)app()->getActivePage();
    return findInternalWidget(page, [i](const WidgetCursor &wc) {
        return getWidgetAction(wc) == ACTION_ID_INTERNAL_QUESTION_PAGE_BUTTON && wc.cursor == i;
    }, x, y);
}

TEST("gui/page: questionDialog calls the callback with the tapped button and closes the page") {
    static const char *labels[] = { "Yes", "No", "Maybe" };
    showPageA();
    int userParam;
    app()->questionDialog(Value("Delete?"), makeButtons(3, labels), &userParam, questionCallback);
    harness::frame(2);
    harness::advance(400);
    REQUIRE(activePageId() == INTERNAL_PAGE_ID_QUESTION);
    int x, y;
    REQUIRE(questionButtonPosition(1, x, y));
    tap(x, y);
    CHECK_EQ(g_questionCallbackCount, 1);
    CHECK_EQ(g_questionButton, 1u);
    CHECK(g_questionUserParam == &userParam);
    CHECK_EQ(activePageId(), (int)PAGE_ID_GUI_PAGE_A);
}

TEST("gui/page: the question is centered and shows all buttons") {
    static const char *labels[] = { "A", "B", "C", "D" };
    app()->questionDialog(Value("Choose"), makeButtons(4, labels), nullptr, questionCallback);
    auto page = (InternalPage *)app()->getActivePage();
    CHECK_EQ(page->x, (800 - page->width) / 2);
    CHECK_EQ(page->y, (480 - page->height) / 2);
    CHECK_EQ(countButtons(page, ACTION_ID_INTERNAL_QUESTION_PAGE_BUTTON), 4);
}

TEST("gui/page: a tap outside of the question doesn't close it") {
    // pinned: findWidgetInternalPage returns the container for any point, so
    // the question is never touched outside
    static const char *labels[] = { "OK" };
    showPageA();
    app()->questionDialog(Value("Question"), makeButtons(1, labels), nullptr, questionCallback);
    harness::frame(2);
    harness::advance(400);
    tap(20, 460);
    CHECK_EQ(activePageId(), (int)INTERNAL_PAGE_ID_QUESTION);
    CHECK_EQ(g_questionCallbackCount, 0);
}

TEST("gui/page: a question with more than four buttons shows at most four") {
    static const char *labels[] = { "1", "2", "3", "4", "5", "6" };
    app()->questionDialog(Value("Question"), makeButtons(6, labels), nullptr, questionCallback);
    harness::frame(2);
    CHECK(countButtons((InternalPage *)app()->getActivePage(), ACTION_ID_INTERNAL_QUESTION_PAGE_BUTTON) <= 4);
}

TEST("gui/page: a question without buttons is lower than one with a button") {
    static const char *labels[] = { "OK" };
    app()->questionDialog(Value("Question"), makeButtons(1, labels), nullptr, questionCallback);
    int withButton = ((InternalPage *)app()->getActivePage())->height;
    app()->popPage();
    app()->questionDialog(Value("Question"), makeButtons(0, labels), nullptr, questionCallback);
    int withoutButtons = ((InternalPage *)app()->getActivePage())->height;
    CHECK(withoutButtons < withButton);
}

TEST("gui/page: the question button text from a string ref is the button string") {
    // e.g. a flow ShowMessageBox with buttons built at runtime; the text is
    // copied into the static question page (the widget text is an AssetsPtr, a
    // 32-bit offset from the widget)
    Value buttons = Value::makeArrayRef(1, flow::defs_v3::ARRAY_TYPE_STRING, 0);
    buttons.getArray()->values[0] = Value::makeStringRef("Retry", -1, 0);
    app()->questionDialog(Value::makeStringRef("Question?", -1, 0), buttons, nullptr, questionCallback);
    auto page = (InternalPage *)app()->getActivePage();
    int x, y;
    WidgetCursor button;
    REQUIRE(findInternalWidget(page, [](const WidgetCursor &wc) {
        return getWidgetAction(wc) == ACTION_ID_INTERNAL_QUESTION_PAGE_BUTTON;
    }, x, y, &button));
    const char *text = ((const TextWidget *)button.widget)->text;
    CHECK_STR(text, "Retry");
    harness::frame(2);
}

TEST("gui/page: the menu texts are copies") {
    static char item[16];
    static const char *items[] = { item, nullptr };
    strcpy(item, "Copy");
    showMenu(app(), "File", MENU_TYPE_BUTTON, items, [](int) {});
    strcpy(item, "Xxxx");
    auto page = (InternalPage *)app()->getActivePage();
    int x, y;
    WidgetCursor button;
    REQUIRE(findInternalWidget(page, [](const WidgetCursor &wc) {
        return getWidgetAction(wc) == ACTION_ID_INTERNAL_MENU_WITH_BUTTONS;
    }, x, y, &button));
    CHECK_STR(((const TextWidget *)button.widget)->text, "Copy");
    harness::frame(2);
}

TEST("gui/page: a menu without a message") {
    static const char *items[] = { "A", nullptr };
    showMenu(app(), nullptr, MENU_TYPE_BUTTON, items, [](int) {});
    harness::frame(2);
    CHECK_EQ(activePageId(), (int)INTERNAL_PAGE_ID_MENU_WITH_BUTTONS);
}

TEST("gui/page: a new question replaces the question shown before, which is dismissed") {
    static const char *labels[] = { "OK" };
    static int dismissedCount;
    static void *dismissedParam;
    int first, second;
    app()->questionDialog(Value("First"), makeButtons(1, labels), &first, questionCallback, [](void *userParam) {
        dismissedCount++;
        dismissedParam = userParam;
    });
    app()->questionDialog(Value("Second"), makeButtons(1, labels), &second, questionCallback);
    CHECK_EQ(dismissedCount, 1);
    CHECK(dismissedParam == &first);
    CHECK_EQ(app()->getNumPagesOnStack(), 2);
}

TEST("gui/page: a question answered with a button is not dismissed") {
    static const char *labels[] = { "Yes", "No" };
    static int dismissedCount;
    showPageA();
    app()->questionDialog(Value("Q"), makeButtons(2, labels), nullptr, questionCallback, [](void *) { dismissedCount++; });
    harness::frame(2);
    harness::advance(400);
    int x, y;
    REQUIRE(questionButtonPosition(0, x, y));
    tap(x, y);
    CHECK_EQ(g_questionCallbackCount, 1);
    CHECK_EQ(dismissedCount, 0);
}

TEST("gui/page: a question closed by code is dismissed") {
    static const char *labels[] = { "Yes" };
    static int dismissedCount;
    app()->questionDialog(Value("Q"), makeButtons(1, labels), nullptr, questionCallback, [](void *) { dismissedCount++; });
    app()->popPage();
    CHECK_EQ(dismissedCount, 1);
    CHECK_EQ(g_questionCallbackCount, 0);
}

////////////////////////////////////////////////////////////////////////////////
// menu with buttons

static int g_menuCallbackCount;
static int g_menuItem;

TEST("gui/page: showMenu calls the callback with the tapped item, the callback closes the menu") {
    static const char *items[] = { "Copy", "Move", "Delete", nullptr };
    showPageA();
    showMenu(app(), "File", MENU_TYPE_BUTTON, items, [](int item) {
        g_menuCallbackCount++;
        g_menuItem = item;
    });
    harness::frame(2);
    harness::advance(400);
    REQUIRE(activePageId() == INTERNAL_PAGE_ID_MENU_WITH_BUTTONS);
    auto page = (InternalPage *)app()->getActivePage();
    CHECK_EQ(countButtons(page, ACTION_ID_INTERNAL_MENU_WITH_BUTTONS), 3);
    int x, y;
    REQUIRE(findInternalWidget(page, [](const WidgetCursor &wc) {
        return getWidgetAction(wc) == ACTION_ID_INTERNAL_MENU_WITH_BUTTONS && wc.cursor == 2;
    }, x, y));
    tap(x, y);
    CHECK_EQ(g_menuCallbackCount, 1);
    CHECK_EQ(g_menuItem, 2);
    // the menu doesn't close itself
    CHECK_EQ(activePageId(), (int)INTERNAL_PAGE_ID_MENU_WITH_BUTTONS);
}

TEST("gui/page: a menu with more than four items shows at most four") {
    static const char *items[] = { "1", "2", "3", "4", "5", "6", nullptr };
    showMenu(app(), "Menu", MENU_TYPE_BUTTON, items, [](int) {});
    harness::frame(2);
    CHECK(countButtons((InternalPage *)app()->getActivePage(), ACTION_ID_INTERNAL_MENU_WITH_BUTTONS) <= 4);
}

////////////////////////////////////////////////////////////////////////////////
// select from enum

static int g_onSetCount;
static uint16_t g_onSetValue;

static void onSet(uint16_t value) {
    g_onSetCount++;
    g_onSetValue = value;
    SelectFromEnumPage::popSelectFromEnumPage();
}

// the items Ten, Twenty and Thirty with the values 10, 20 and 30
static void g_items(DataOperationEnum operation, const WidgetCursor &widgetCursor, Value &value) {
    static const char *labels[] = { "Ten", "Twenty", "Thirty" };
    int i = widgetCursor.cursor;
    if (i < 0 || i >= 3) {
        return;
    }
    if (operation == DATA_OPERATION_GET_VALUE) {
        value = Value((uint16_t)(10 * (i + 1)), VALUE_TYPE_UINT16);
    } else if (operation == DATA_OPERATION_GET_LABEL) {
        value = labels[i];
    }
}

static bool selectItemPosition(int i, int &x, int &y) {
    auto page = (InternalPage *)app()->getActivePage();
    return findInternalWidget(page, [i](const WidgetCursor &wc) {
        return getWidgetAction(wc) == ACTION_ID_INTERNAL_SELECT_ENUM_ITEM && wc.widget->data == i;
    }, x, y);
}

TEST("gui/page: a tap on a select item calls onSet with the item value") {
    showPageA();
    SelectFromEnumPage::pushSelectFromEnumPage(app(), g_items, 10, nullptr, onSet);
    harness::frame(2);
    harness::advance(400);
    REQUIRE(SelectFromEnumPage::getActiveSelectEnumDefinitionFunc() == g_items);
    int x, y;
    REQUIRE(selectItemPosition(2, x, y));
    tap(x, y);
    CHECK_EQ(g_onSetCount, 1);
    CHECK_EQ((int)g_onSetValue, 30);
    CHECK_EQ(activePageId(), (int)PAGE_ID_GUI_PAGE_A);
    CHECK(SelectFromEnumPage::getActiveSelectEnumDefinitionFunc() == nullptr);
}

TEST("gui/page: a disabled select item can't be selected, a tap on it closes the page") {
    // pinned: the disabled item is not found, so the tap is a tap outside
    showPageA();
    SelectFromEnumPage::pushSelectFromEnumPage(app(), g_items, 10, [](uint16_t value) { return value == 20; }, onSet);
    harness::frame(2);
    harness::advance(400);
    int x, y;
    CHECK(!selectItemPosition(1, x, y));
    REQUIRE(selectItemPosition(0, x, y));
    // the disabled item is just below the first one (items are 34 px high)
    tap(x, y + 34);
    CHECK_EQ(g_onSetCount, 0);
    CHECK_EQ(activePageId(), (int)PAGE_ID_GUI_PAGE_A);
}

TEST("gui/page: a disabled select item is drawn with the disabled state of the item style") {
    // select_enum_item_popup_item_disabled: the text in backdrop (#202020),
    // the other items in the text color (white)
    SelectFromEnumPage::pushSelectFromEnumPage(app(), g_items, 10, [](uint16_t value) { return value == 20; }, onSet);
    harness::frame(2);
    harness::advance(400);
    harness::frame(2);
    auto page = (InternalPage *)app()->getActivePage();
    int x, y;
    WidgetCursor item;
    REQUIRE(findInternalWidget(page, [](const WidgetCursor &wc) {
        return getWidgetAction(wc) == ACTION_ID_INTERNAL_SELECT_ENUM_ITEM && wc.widget->data == 2;
    }, x, y, &item));
    auto countWhite = [&item](int yTop) {
        int n = 0;
        for (int py = yTop; py < yTop + item.h; py++) {
            for (int px = item.x; px < item.x + item.w; px++) {
                if ((harness::pixel(px, py) & 0xFFFFFF) == 0xFFFFFF) {
                    n++;
                }
            }
        }
        return n;
    };
    // "Thirty", and the disabled "Twenty" just above it
    CHECK(countWhite(item.y) > 0);
    CHECK_EQ(countWhite(item.y - item.h), 0);
    SelectFromEnumPage::popSelectFromEnumPage();
}

TEST("gui/page: a pressed select item keeps the popup background in its rounded corners") {
    // the items have the radius 6: drawn again while pressed, what is below
    // their corners is the popup background (black), not the white page below
    // the popup
    app()->showPage(PAGE_ID_GUI_PAGE_LIGHT);
    harness::frame(2);
    SelectFromEnumPage::pushSelectFromEnumPage(app(), g_items, 10, nullptr, onSet);
    harness::frame(2);
    harness::advance(400);
    auto page = (InternalPage *)app()->getActivePage();
    int x, y;
    WidgetCursor item;
    REQUIRE(findInternalWidget(page, [](const WidgetCursor &wc) {
        return getWidgetAction(wc) == ACTION_ID_INTERNAL_SELECT_ENUM_ITEM && wc.widget->data == 0;
    }, x, y, &item));
    press(item.x + item.w / 2, item.y + item.h / 2);
    int x2 = item.x + item.w - 1;
    int y2 = item.y + item.h - 1;
    CHECK_EQ(harness::pixel(item.x, item.y) & 0xFFFFFF, 0u);
    CHECK_EQ(harness::pixel(x2, item.y) & 0xFFFFFF, 0u);
    CHECK_EQ(harness::pixel(item.x, y2) & 0xFFFFFF, 0u);
    CHECK_EQ(harness::pixel(x2, y2) & 0xFFFFFF, 0u);
    releaseTouch();
}

TEST("gui/page: without onSet a tap on a select item closes the page") {
    showPageA();
    SelectFromEnumPage::pushSelectFromEnumPage(app(), g_items, 10, nullptr, nullptr);
    harness::frame(2);
    harness::advance(400);
    int x, y;
    REQUIRE(selectItemPosition(1, x, y));
    tap(x, y);
    CHECK_EQ(activePageId(), (int)PAGE_ID_GUI_PAGE_A);
}

TEST("gui/page: a tap outside of the select page closes it") {
    showPageA();
    SelectFromEnumPage::pushSelectFromEnumPage(app(), g_items, 10, nullptr, onSet);
    harness::frame(2);
    harness::advance(400);
    tap(20, 460);
    CHECK_EQ(activePageId(), (int)PAGE_ID_GUI_PAGE_A);
    CHECK_EQ(g_onSetCount, 0);
}

TEST("gui/page: the select page is placed below the widget found at touch down") {
    showPageA();
    g_onAction = [](int actionId) {
        if (actionId == ACTION_ID_GUI_CLICK_A) {
            SelectFromEnumPage::pushSelectFromEnumPage(app(), g_items, 10, nullptr, onSet);
        }
    };
    tap(A_BTN1_X, A_BTN1_Y);
    REQUIRE(activePageId() == INTERNAL_PAGE_ID_SELECT_FROM_ENUM);
    auto page = (InternalPage *)app()->getActivePage();
    // button "A1": 20, 20, 200x60; right edges aligned
    CHECK_EQ(page->y, 80);
    CHECK_EQ(page->x + page->width, 220);
}

TEST("gui/page: the select page without a touch is centered") {
    SelectFromEnumPage::pushSelectFromEnumPage(app(), g_items, 10, nullptr, onSet);
    auto page = (InternalPage *)app()->getActivePage();
    CHECK_EQ(page->x, (800 - page->width) / 2);
    CHECK_EQ(page->y, (480 - page->height) / 2);
}

// 20 items: "Item 0" .. "Item 19" with the values 0 .. 19
static void manyItems(DataOperationEnum operation, const WidgetCursor &widgetCursor, Value &value) {
    static char labels[20][8];
    int i = widgetCursor.cursor;
    if (i < 0 || i >= 20) {
        return;
    }
    if (operation == DATA_OPERATION_GET_VALUE) {
        value = Value((uint16_t)i, VALUE_TYPE_UINT16);
    } else if (operation == DATA_OPERATION_GET_LABEL) {
        snprintf(labels[i], sizeof(labels[i]), "Item %d", i);
        value = (const char *)labels[i];
    }
}

TEST("gui/page: many select items are shown in two columns") {
    SelectFromEnumPage::pushSelectFromEnumPage(app(), manyItems, 0, nullptr, onSet);
    auto page = (InternalPage *)app()->getActivePage();
    CHECK(page->height <= 480);
    int x0, y0, x19, y19;
    REQUIRE(selectItemPosition(0, x0, y0));
    REQUIRE(selectItemPosition(19, x19, y19));
    CHECK(x19 > x0);
}

static void enumFunction(DataOperationEnum operation, const WidgetCursor &widgetCursor, Value &value) {
    static const char *labels[] = { "Low", "High" };
    int i = widgetCursor.cursor;
    if (i < 0 || i >= 2) {
        return;
    }
    if (operation == DATA_OPERATION_GET_VALUE) {
        value = Value((uint16_t)(300 + i), VALUE_TYPE_UINT16);
    } else if (operation == DATA_OPERATION_GET_LABEL) {
        value = labels[i];
    }
}

TEST("gui/page: a select page with a function defined enum shows its items") {
    SelectFromEnumPage::pushSelectFromEnumPage(app(), enumFunction, 0, nullptr, onSet);
    int x, y;
    CHECK(selectItemPosition(0, x, y));
    CHECK(selectItemPosition(1, x, y));
    CHECK(!selectItemPosition(2, x, y));
}

TEST("gui/page: values of a function defined enum above 255 are kept") {
    // the enum values are uint16_t (G17: getValue cast the value to uint8_t)
    showPageA();
    SelectFromEnumPage::pushSelectFromEnumPage(app(), enumFunction, 0, nullptr, onSet);
    harness::frame(2);
    harness::advance(400);
    int x, y;
    REQUIRE(selectItemPosition(1, x, y));
    tap(x, y);
    CHECK_EQ(g_onSetCount, 1);
    CHECK_EQ((int)g_onSetValue, 301);
}

////////////////////////////////////////////////////////////////////////////////
// yes/no dialog

static int g_yesCount;
static int g_noCount;
static int g_cancelCount;

static void yesNo() {
    showPageA();
    app()->yesNoDialog(PAGE_ID_GUI_YES_NO, "Are you sure?",
        []() { g_yesCount++; }, []() { g_noCount++; }, []() { g_cancelCount++; });
    harness::frame(2);
    harness::advance(400);
}

TEST("gui/app_context: yesNoDialog shows the page with the message") {
    yesNo();
    CHECK_EQ(activePageId(), (int)PAGE_ID_GUI_YES_NO);
    CHECK_STR(g_alertMessage.getString(), "Are you sure?");
}

TEST("gui/app_context: Yes of the yes/no dialog closes it and calls the yes callback") {
    yesNo();
    tap(YES_X, YES_Y);
    CHECK_EQ(activePageId(), (int)PAGE_ID_GUI_PAGE_A);
    CHECK_EQ(g_yesCount, 1);
    CHECK_EQ(g_noCount + g_cancelCount, 0);
}

TEST("gui/app_context: No of the yes/no dialog closes it and calls the no callback") {
    yesNo();
    tap(NO_X, NO_Y);
    CHECK_EQ(activePageId(), (int)PAGE_ID_GUI_PAGE_A);
    CHECK_EQ(g_noCount, 1);
    CHECK_EQ(g_yesCount + g_cancelCount, 0);
}

TEST("gui/app_context: Cancel of the yes/no dialog closes it and calls the cancel callback") {
    yesNo();
    tap(CANCEL_X, CANCEL_Y);
    CHECK_EQ(activePageId(), (int)PAGE_ID_GUI_PAGE_A);
    CHECK_EQ(g_cancelCount, 1);
}

TEST("gui/app_context: yesNoDialog with a Value message") {
    showPageA();
    app()->yesNoDialog(PAGE_ID_GUI_YES_NO, Value::makeStringRef("Overwrite?", -1, 0), nullptr, nullptr, nullptr);
    CHECK_STR(g_alertMessage.getString(), "Overwrite?");
    harness::frame(2);
    harness::advance(400);
    tap(YES_X, YES_Y);
    CHECK_EQ(activePageId(), (int)PAGE_ID_GUI_PAGE_A);
}

TEST("gui/page: the select page is drawn with the border of its container style") {
    // select_enum_item_popup_container: border 1 in the text color (white),
    // padding 4, the background of the default style (black)
    SelectFromEnumPage::pushSelectFromEnumPage(app(), g_items, 10, nullptr, onSet);
    harness::frame(2);
    harness::advance(400);
    harness::frame(2);
    auto page = (InternalPage *)app()->getActivePage();
    int yMiddle = page->y + page->height / 2;
    CHECK_EQ(harness::pixel(page->x, yMiddle) & 0xFFFFFF, 0xFFFFFFu);
    CHECK_EQ(harness::pixel(page->x + page->width - 1, yMiddle) & 0xFFFFFF, 0xFFFFFFu);
    CHECK_EQ(harness::pixel(page->x + 1, yMiddle) & 0xFFFFFF, 0u);
    SelectFromEnumPage::popSelectFromEnumPage();
}

TEST("gui/page: the rounded corners of a menu show the page below, not an earlier popup") {
    // menu_with_buttons_container has the radius 12: its corners are drawn
    // from the page below (the buffer background of the internal page)
    static const char *items[] = { "Yes", "No", nullptr };
    showPageA();
    showMenu(app(), "Question", MENU_TYPE_BUTTON, items, [](int) { app()->popPage(); });
    harness::frame(3);
    auto menu = (InternalPage *)app()->getActivePage();
    int x = menu->x;
    int y = menu->y;
    int w = menu->width;
    int h = menu->height;
    std::vector<uint32_t> corners;
    for (int dy = 0; dy < 4; dy++) {
        for (int dx = 0; dx < 4; dx++) {
            corners.push_back(harness::pixel(x + dx, y + dy));
            corners.push_back(harness::pixel(x + w - 1 - dx, y + h - 1 - dy));
        }
    }
    app()->popPage();
    harness::frame(2);

    // a wide error toast over the same place, closed, then the menu again
    app()->errorMessage("A long message of an error toast that is wider than the menu");
    harness::frame(3);
    app()->getToasts().close();
    harness::frame(2);
    showMenu(app(), "Question", MENU_TYPE_BUTTON, items, [](int) { app()->popPage(); });
    harness::frame(3);
    menu = (InternalPage *)app()->getActivePage();
    REQUIRE(menu->x == x && menu->y == y && menu->width == w && menu->height == h);
    int i = 0;
    int different = 0;
    for (int dy = 0; dy < 4; dy++) {
        for (int dx = 0; dx < 4; dx++) {
            different += harness::pixel(x + dx, y + dy) != corners[i++];
            different += harness::pixel(x + w - 1 - dx, y + h - 1 - dy) != corners[i++];
        }
    }
    CHECK_EQ(different, 0);
    app()->popPage();
}

TEST("gui/page: the shadow of a popup shows in its rounded corners") {
    // the shadow is drawn around the popup and below its rounded corners
    // (radius 12): the pixel in a corner, outside of the radius, is as dark as
    // the shadow next to it, not the white page below without the shadow
    static const char *items[] = { "Yes", "No", nullptr };
    app()->showPage(PAGE_ID_GUI_PAGE_LIGHT);
    harness::frame(2);
    showMenu(app(), "Question", MENU_TYPE_BUTTON, items, [](int) { app()->popPage(); });
    harness::frame(3);
    auto menu = (InternalPage *)app()->getActivePage();
    int x = menu->x;
    int y = menu->y;
    int w = menu->width;
    int h = menu->height;
    auto channel = [](uint32_t color, int shift) { return (int)((color >> shift) & 0xFF); };
    auto distance = [&](uint32_t a, uint32_t b) {
        int d = 0;
        for (int shift = 0; shift < 24; shift += 8) {
            d = MAX(d, abs(channel(a, shift) - channel(b, shift)));
        }
        return d;
    };
    // the bottom right corner (the shadow is offset 3 right and 6 down): the
    // pixels outside of the radius along the right side and along the bottom,
    // farther in than the corner radius of the shadow box (3)
    int x2 = x + w - 1;
    int y2 = y + h - 1;
    for (int d = 0; d <= 4; d++) {
        // along the right side, d px up from the bottom, next to the shadow on the right
        CHECK(distance(harness::pixel(x2, y2 - d), harness::pixel(x2 + 1, y2 - d)) <= 8);
        // along the bottom, d px left from the right, next to the shadow below
        CHECK(distance(harness::pixel(x2 - d, y2), harness::pixel(x2 - d, y2 + 1)) <= 8);
    }
    app()->popPage();
}
