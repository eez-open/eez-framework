/*
 * eez-framework tests: gui/app_context.cpp, the values kept for widgets
 * (AppContext::getWidgetMemory) for a page on the stack or for the app context.
 */

#include "gui_test.h"

using namespace gui_test;

// widgets and assets only compared, never used
static char g_widgetBytes[3][16];
static char g_otherAssetsBytes[16];

static const Assets *otherAssets() {
    return (const Assets *)g_otherAssetsBytes;
}

static WidgetCursor widgetCursor(int widgetIndex, const Assets *assets = nullptr) {
    WidgetCursor widgetCursor;
    widgetCursor.widget = (const Widget *)g_widgetBytes[widgetIndex];
    widgetCursor.assets = (Assets *)(assets ? assets : g_mainAssets);
    return widgetCursor;
}

static const int KIND_A = WIDGET_MEMORY_FIRST_APP_KIND;
static const int KIND_B = WIDGET_MEMORY_FIRST_APP_KIND + 1;

static WidgetMemory &memory() {
    return app()->getWidgetMemory();
}

static void set(int kind, uint32_t pageInstanceId, const WidgetCursor &wc, int value, int16_t dataId = 1) {
    WidgetMemoryValue v;
    v.intValue = value;
    memory().set(kind, pageInstanceId, wc, dataId, v);
}

// the kept value, -1 if none
static int get(int kind, uint32_t pageInstanceId, const WidgetCursor &wc, int16_t dataId = 1) {
    WidgetMemoryValue v;
    return memory().get(kind, pageInstanceId, wc, dataId, v) ? v.intValue : -1;
}

// pushes the page, returns its instance id
static uint32_t push(int pageId) {
    app()->pushPage(pageId);
    return app()->getActivePageInstanceId();
}

TEST("gui/widget_memory: a value of the app context stays when the pages change") {
    set(KIND_A, WIDGET_MEMORY_APP, widgetCursor(0), 5);
    app()->pushPage(PAGE_ID_GUI_PAGE_A);
    app()->popPage();
    app()->showPage(PAGE_ID_GUI_PAGE_B);
    CHECK_EQ(get(KIND_A, WIDGET_MEMORY_APP, widgetCursor(0)), 5);
}

TEST("gui/widget_memory: a float value") {
    WidgetMemoryValue v;
    v.floatValue = 0.1f;
    memory().set(KIND_A, WIDGET_MEMORY_APP, widgetCursor(0), 1, v);
    WidgetMemoryValue result;
    REQUIRE(memory().get(KIND_A, WIDGET_MEMORY_APP, widgetCursor(0), 1, result));
    CHECK_EQ(result.floatValue, 0.1f);
}

TEST("gui/widget_memory: the kind, the scope, the widget, the assets, the cursor, the iterators and the data id are separate values") {
    set(KIND_A, WIDGET_MEMORY_APP, widgetCursor(0), 1);
    CHECK_EQ(get(KIND_B, WIDGET_MEMORY_APP, widgetCursor(0)), -1);
    CHECK_EQ(get(KIND_A, app()->getActivePageInstanceId(), widgetCursor(0)), -1);
    CHECK_EQ(get(KIND_A, WIDGET_MEMORY_APP, widgetCursor(1)), -1);
    CHECK_EQ(get(KIND_A, WIDGET_MEMORY_APP, widgetCursor(0, otherAssets())), -1);
    CHECK_EQ(get(KIND_A, WIDGET_MEMORY_APP, widgetCursor(0), 2), -1);

    auto withCursor = widgetCursor(0);
    withCursor.cursor = 3;
    CHECK_EQ(get(KIND_A, WIDGET_MEMORY_APP, withCursor), -1);

    auto withIterator = widgetCursor(0);
    withIterator.iterators[0] = 2;
    CHECK_EQ(get(KIND_A, WIDGET_MEMORY_APP, withIterator), -1);

    set(KIND_A, WIDGET_MEMORY_APP, withIterator, 2);
    CHECK_EQ(get(KIND_A, WIDGET_MEMORY_APP, widgetCursor(0)), 1);
    CHECK_EQ(get(KIND_A, WIDGET_MEMORY_APP, withIterator), 2);
}

TEST("gui/widget_memory: a value set again replaces the old one, a removed value is gone") {
    set(KIND_A, WIDGET_MEMORY_APP, widgetCursor(0), 1);
    set(KIND_A, WIDGET_MEMORY_APP, widgetCursor(0), 2);
    CHECK_EQ(get(KIND_A, WIDGET_MEMORY_APP, widgetCursor(0)), 2);
    memory().remove(KIND_A, WIDGET_MEMORY_APP, widgetCursor(0), 1);
    CHECK_EQ(get(KIND_A, WIDGET_MEMORY_APP, widgetCursor(0)), -1);
}

TEST("gui/widget_memory: a value of a page stays while another page is on top of it, it goes with the page") {
    uint32_t pageA = push(PAGE_ID_GUI_PAGE_A);
    set(KIND_A, pageA, widgetCursor(0), 7);
    app()->pushPage(PAGE_ID_GUI_PAGE_B);
    CHECK_EQ(get(KIND_A, pageA, widgetCursor(0)), 7);
    app()->popPage();
    CHECK_EQ(get(KIND_A, pageA, widgetCursor(0)), 7);
    app()->popPage();
    CHECK_EQ(get(KIND_A, pageA, widgetCursor(0)), -1);
    // the same page again is another one
    CHECK(push(PAGE_ID_GUI_PAGE_A) != pageA);
}

TEST("gui/widget_memory: a value of a page goes when another page replaces it or showPage shows a page") {
    uint32_t mainPage = app()->getActivePageInstanceId();
    uint32_t pageA = push(PAGE_ID_GUI_PAGE_A);
    set(KIND_A, mainPage, widgetCursor(0), 1);
    set(KIND_A, pageA, widgetCursor(1), 2);
    app()->replacePage(PAGE_ID_GUI_PAGE_B);
    CHECK_EQ(get(KIND_A, pageA, widgetCursor(1)), -1);
    CHECK_EQ(get(KIND_A, mainPage, widgetCursor(0)), 1);

    app()->showPage(PAGE_ID_GUI_PAGE_A);
    CHECK_EQ(get(KIND_A, mainPage, widgetCursor(0)), -1);
}

TEST("gui/widget_memory: removePageFromStack drops only the values of the page") {
    uint32_t pageA = push(PAGE_ID_GUI_PAGE_A);
    uint32_t pageB = push(PAGE_ID_GUI_PAGE_B);
    uint32_t dialog = push(PAGE_ID_GUI_DIALOG);
    set(KIND_A, pageA, widgetCursor(0), 1);
    set(KIND_A, pageB, widgetCursor(1), 2);
    set(KIND_A, dialog, widgetCursor(2), 3);

    app()->removePageFromStack(PAGE_ID_GUI_PAGE_B);
    REQUIRE(app()->getNumPagesOnStack() == 3);
    CHECK_EQ(get(KIND_A, pageA, widgetCursor(0)), 1);
    CHECK_EQ(get(KIND_A, pageB, widgetCursor(1)), -1);
    CHECK_EQ(get(KIND_A, dialog, widgetCursor(2)), 3);
}

TEST("gui/widget_memory: the values of a page stay while another page stack is shown") {
    static PageStack stack;
    stack.setRootPage(PAGE_ID_GUI_PAGE_B);
    uint32_t pageA = push(PAGE_ID_GUI_PAGE_A);
    set(KIND_A, pageA, widgetCursor(0), 1);
    app()->showStack(stack);
    uint32_t pageB = app()->getActivePageInstanceId();
    set(KIND_A, pageB, widgetCursor(0), 2);
    CHECK_EQ(get(KIND_A, pageA, widgetCursor(0)), 1);
    app()->showMainStack();
    CHECK_EQ(get(KIND_A, pageB, widgetCursor(0)), 2);
    app()->clearStack(stack);
    CHECK_EQ(get(KIND_A, pageB, widgetCursor(0)), -1);
    CHECK_EQ(get(KIND_A, pageA, widgetCursor(0)), 1);
}

TEST("gui/widget_memory: forgetAssets drops the values of the widgets of the assets") {
    uint32_t pageA = push(PAGE_ID_GUI_PAGE_A);
    set(KIND_A, WIDGET_MEMORY_APP, widgetCursor(0, otherAssets()), 1);
    set(KIND_A, pageA, widgetCursor(1, otherAssets()), 2);
    set(KIND_A, WIDGET_MEMORY_APP, widgetCursor(0), 3);

    memory().forgetAssets(otherAssets());
    CHECK_EQ(get(KIND_A, WIDGET_MEMORY_APP, widgetCursor(0, otherAssets())), -1);
    CHECK_EQ(get(KIND_A, pageA, widgetCursor(1, otherAssets())), -1);
    CHECK_EQ(get(KIND_A, WIDGET_MEMORY_APP, widgetCursor(0)), 3);
}

TEST("gui/widget_memory: with no room the least recently set value is dropped") {
    // the data id makes the values different
    for (int i = 0; i < CONF_GUI_WIDGET_MEMORY_SIZE; i++) {
        set(KIND_A, WIDGET_MEMORY_APP, widgetCursor(0), 100 + i, (int16_t)i);
    }
    // the first one is now the most recently set
    set(KIND_A, WIDGET_MEMORY_APP, widgetCursor(0), 100, 0);

    set(KIND_B, WIDGET_MEMORY_APP, widgetCursor(0), 1);
    CHECK_EQ(get(KIND_B, WIDGET_MEMORY_APP, widgetCursor(0)), 1);
    CHECK_EQ(get(KIND_A, WIDGET_MEMORY_APP, widgetCursor(0), 0), 100);
    CHECK_EQ(get(KIND_A, WIDGET_MEMORY_APP, widgetCursor(0), 1), -1);
    CHECK_EQ(get(KIND_A, WIDGET_MEMORY_APP, widgetCursor(0), 2), 102);
}
