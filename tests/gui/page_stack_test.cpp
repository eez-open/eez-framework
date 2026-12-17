/*
 * eez-framework tests: gui/app_context.cpp, the page stack.
 */

#include <vector>

#include "gui_test.h"

using namespace gui_test;

TEST("gui/app_context: showPage makes the page active and the only page on the stack") {
    app()->pushPage(PAGE_ID_GUI_PAGE_A);
    app()->pushPage(PAGE_ID_GUI_PAGE_B);
    REQUIRE(app()->getNumPagesOnStack() == 3);

    app()->showPage(PAGE_ID_GUI_DIALOG);
    CHECK_EQ(activePageId(), (int)PAGE_ID_GUI_DIALOG);
    CHECK_EQ(app()->getNumPagesOnStack(), 1);
    CHECK(!app()->isPageOnStack(PAGE_ID_MAIN));
}

TEST("gui/app_context: showPage of the active page does nothing") {
    TestPage page;
    app()->pushPage(PAGE_ID_GUI_PAGE_A, PAGE_ANIMATION_NONE, &page);
    harness::advance(100);
    auto showTime = app()->getShowPageTime();

    app()->showPage(PAGE_ID_GUI_PAGE_A);
    CHECK_EQ(app()->getNumPagesOnStack(), 2);
    CHECK_EQ(page.freeCount, 0);
    CHECK_EQ(app()->getShowPageTime(), showTime);
}

TEST("gui/app_context: pushPage puts the page on the stack, popPage returns to the previous page") {
    app()->pushPage(PAGE_ID_GUI_PAGE_A);
    CHECK_EQ(activePageId(), (int)PAGE_ID_GUI_PAGE_A);
    CHECK_EQ(app()->getNumPagesOnStack(), 2);
    CHECK_EQ(app()->getPreviousPageId(), (int)PAGE_ID_MAIN);

    app()->pushPage(PAGE_ID_GUI_PAGE_B);
    CHECK_EQ(app()->getNumPagesOnStack(), 3);
    CHECK_EQ(app()->getPreviousPageId(), (int)PAGE_ID_GUI_PAGE_A);

    app()->popPage();
    CHECK_EQ(activePageId(), (int)PAGE_ID_GUI_PAGE_A);
    app()->popPage();
    CHECK_EQ(activePageId(), (int)PAGE_ID_MAIN);
    CHECK_EQ(app()->getNumPagesOnStack(), 1);
}

TEST("gui/app_context: popPage of the only page on the stack does nothing") {
    app()->popPage();
    CHECK_EQ(activePageId(), (int)PAGE_ID_MAIN);
    CHECK_EQ(app()->getNumPagesOnStack(), 1);
    harness::frame(2);
    CHECK_EQ(activePageId(), (int)PAGE_ID_MAIN);
}

TEST("gui/app_context: the same page can be pushed twice") {
    app()->pushPage(PAGE_ID_GUI_PAGE_A);
    app()->pushPage(PAGE_ID_GUI_PAGE_A);
    CHECK_EQ(app()->getNumPagesOnStack(), 3);
    app()->popPage();
    CHECK_EQ(activePageId(), (int)PAGE_ID_GUI_PAGE_A);
}

TEST("gui/app_context: getPage and isPageOnStack find pages below the top") {
    TestPage pageA;
    TestPage pageB;
    app()->pushPage(PAGE_ID_GUI_PAGE_A, PAGE_ANIMATION_NONE, &pageA);
    app()->pushPage(PAGE_ID_GUI_PAGE_B, PAGE_ANIMATION_NONE, &pageB);

    CHECK(app()->getPage(PAGE_ID_GUI_PAGE_A) == &pageA);
    CHECK(app()->getPage(PAGE_ID_GUI_PAGE_B) == &pageB);
    CHECK(app()->getActivePage() == &pageB);
    CHECK(app()->isPageOnStack(PAGE_ID_MAIN));
    CHECK(app()->isPageOnStack(PAGE_ID_GUI_PAGE_A));
    CHECK(!app()->isPageOnStack(PAGE_ID_GUI_DIALOG));
    CHECK(app()->getPage(PAGE_ID_GUI_DIALOG) == nullptr);
}

TEST("gui/app_context: pageWillAppear is called on push and when the page is active again after popPage") {
    TestPage pageA;
    TestPage pageB;
    app()->pushPage(PAGE_ID_GUI_PAGE_A, PAGE_ANIMATION_NONE, &pageA);
    CHECK_EQ(pageA.willAppearCount, 1);
    app()->pushPage(PAGE_ID_GUI_PAGE_B, PAGE_ANIMATION_NONE, &pageB);
    CHECK_EQ(pageB.willAppearCount, 1);
    app()->popPage();
    CHECK_EQ(pageB.freeCount, 1);
    CHECK_EQ(pageA.willAppearCount, 2);
    CHECK_EQ(pageA.freeCount, 0);
    // pageAlloc is not called by the framework (BB3+ calls it from its getPageFromId hook)
    CHECK_EQ(pageA.allocCount, 0);
}

TEST("gui/app_context: the page object comes from the getPageFromId hook when none is given") {
    static TestPage hookPage;
    g_hooks.getPageFromId = [](int pageId) -> Page * {
        return pageId == PAGE_ID_GUI_PAGE_B ? &hookPage : nullptr;
    };
    app()->pushPage(PAGE_ID_GUI_PAGE_B);
    CHECK(app()->getActivePage() == &hookPage);
    CHECK_EQ(hookPage.willAppearCount, 1);
}

TEST("gui/app_context: replacePage replaces the active page and frees it") {
    TestPage pageA;
    TestPage pageB;
    app()->pushPage(PAGE_ID_GUI_PAGE_A, PAGE_ANIMATION_NONE, &pageA);
    app()->replacePage(PAGE_ID_GUI_PAGE_B, PAGE_ANIMATION_NONE, &pageB);
    CHECK_EQ(activePageId(), (int)PAGE_ID_GUI_PAGE_B);
    CHECK_EQ(app()->getNumPagesOnStack(), 2);
    CHECK_EQ(pageA.freeCount, 1);
    CHECK(!app()->isPageOnStack(PAGE_ID_GUI_PAGE_A));
    app()->popPage();
    CHECK_EQ(activePageId(), (int)PAGE_ID_MAIN);
}

TEST("gui/app_context: showPage frees all pages of the stack") {
    TestPage pageA;
    TestPage pageB;
    app()->pushPage(PAGE_ID_GUI_PAGE_A, PAGE_ANIMATION_NONE, &pageA);
    app()->pushPage(PAGE_ID_GUI_PAGE_B, PAGE_ANIMATION_NONE, &pageB);
    app()->showPage(PAGE_ID_GUI_DIALOG);
    CHECK_EQ(pageA.freeCount, 1);
    CHECK_EQ(pageB.freeCount, 1);
}

TEST("gui/app_context: removePageFromStack removes a page below the top") {
    TestPage pageA;
    TestPage pageB;
    app()->pushPage(PAGE_ID_GUI_PAGE_A, PAGE_ANIMATION_NONE, &pageA);
    app()->pushPage(PAGE_ID_GUI_PAGE_B, PAGE_ANIMATION_NONE, &pageB);

    app()->removePageFromStack(PAGE_ID_GUI_PAGE_A);
    CHECK_EQ(app()->getNumPagesOnStack(), 2);
    CHECK_EQ(activePageId(), (int)PAGE_ID_GUI_PAGE_B);
    CHECK(app()->getActivePage() == &pageB);
    CHECK(!app()->isPageOnStack(PAGE_ID_GUI_PAGE_A));
    CHECK_EQ(pageA.freeCount, 1);
    CHECK_EQ(pageB.freeCount, 0);

    app()->popPage();
    CHECK_EQ(activePageId(), (int)PAGE_ID_MAIN);
}

TEST("gui/app_context: removePageFromStack of the top page pops it") {
    TestPage pageA;
    app()->pushPage(PAGE_ID_GUI_PAGE_A, PAGE_ANIMATION_NONE, &pageA);
    app()->removePageFromStack(PAGE_ID_GUI_PAGE_A);
    CHECK_EQ(activePageId(), (int)PAGE_ID_MAIN);
    CHECK_EQ(pageA.freeCount, 1);
}

TEST("gui/app_context: removePageFromStack removes only the topmost of two equal pages") {
    app()->pushPage(PAGE_ID_GUI_PAGE_A);
    app()->pushPage(PAGE_ID_GUI_PAGE_B);
    app()->pushPage(PAGE_ID_GUI_PAGE_A);
    app()->removePageFromStack(PAGE_ID_GUI_PAGE_A);
    CHECK_EQ(app()->getNumPagesOnStack(), 3);
    CHECK_EQ(activePageId(), (int)PAGE_ID_GUI_PAGE_B);
    CHECK(app()->isPageOnStack(PAGE_ID_GUI_PAGE_A));
}

TEST("gui/app_context: removePageFromStack does not remove the page at the bottom of the stack") {
    // pinned: index 0 is never removed and nothing is reported (G16 suggests
    // reporting the failure)
    app()->pushPage(PAGE_ID_GUI_PAGE_A);
    app()->removePageFromStack(PAGE_ID_MAIN);
    CHECK_EQ(app()->getNumPagesOnStack(), 2);
    CHECK(app()->isPageOnStack(PAGE_ID_MAIN));
}

TEST("gui/app_context: popPages closes the pages on the top at once, the page below them is shown once") {
    TestPage pageA;
    TestPage pageB;
    TestPage pageC;
    app()->pushPage(PAGE_ID_GUI_PAGE_A, PAGE_ANIMATION_NONE, &pageA);
    app()->pushPage(PAGE_ID_GUI_PAGE_B, PAGE_ANIMATION_NONE, &pageB);
    app()->pushPage(PAGE_ID_GUI_DIALOG, PAGE_ANIMATION_NONE, &pageC);

    app()->popPages(2);
    CHECK_EQ(app()->getNumPagesOnStack(), 2);
    CHECK_EQ(activePageId(), (int)PAGE_ID_GUI_PAGE_A);
    CHECK_EQ(pageB.freeCount, 1);
    CHECK_EQ(pageC.freeCount, 1);
    CHECK_EQ(pageB.willAppearCount, 1);
    CHECK_EQ(pageA.freeCount, 0);
    CHECK_EQ(pageA.willAppearCount, 2);
}

TEST("gui/app_context: popPages doesn't close the page at the bottom of the stack") {
    app()->pushPage(PAGE_ID_GUI_PAGE_A);
    app()->popPages(5);
    CHECK_EQ(app()->getNumPagesOnStack(), 1);
    CHECK_EQ(activePageId(), (int)PAGE_ID_MAIN);
    app()->popPages(1);
    CHECK_EQ(activePageId(), (int)PAGE_ID_MAIN);
}

TEST("gui/app_context: a page pushed over the async operation page replaces it") {
    // the async operation page is transient: the page with the result replaces it
    app()->pushPage(PAGE_ID_ASYNC_OPERATION_IN_PROGRESS);
    app()->pushPage(PAGE_ID_GUI_PAGE_A);
    CHECK_EQ(app()->getNumPagesOnStack(), 2);
    CHECK(!app()->isPageOnStack(PAGE_ID_ASYNC_OPERATION_IN_PROGRESS));
}

TEST("gui/app_context: ten pages fit on the stack") {
    for (int i = 0; i < 9; i++) {
        app()->pushPage(i % 2 ? PAGE_ID_GUI_PAGE_A : PAGE_ID_GUI_PAGE_B);
    }
    CHECK_EQ(app()->getNumPagesOnStack(), 10);
    harness::frame(2);
    for (int i = 0; i < 9; i++) {
        app()->popPage();
    }
    CHECK_EQ(activePageId(), (int)PAGE_ID_MAIN);
}

TEST("gui/app_context: a push on a full page stack doesn't abort") {
    // e.g. DISP:WIND:DLOG sent 10 times: every call pushes the DLOG view page
    for (int i = 0; i < 11; i++) {
        app()->pushPage(PAGE_ID_GUI_PAGE_A);
    }
    CHECK(app()->getNumPagesOnStack() <= 10);
    harness::frame(2);
}

TEST("gui/app_context: a page change notes the time of the change") {
    harness::advance(1234);
    app()->pushPage(PAGE_ID_GUI_PAGE_A);
    CHECK_EQ(app()->getShowPageTime(), harness::now());
}

TEST("gui/app_context: getPageRect of a page is its rect in the app context") {
    int x, y, w, h;
    CHECK(app()->getPageRect(PAGE_ID_GUI_POPUP, nullptr, x, y, w, h));
    CHECK_EQ(x, 200);
    CHECK_EQ(y, 120);
    CHECK_EQ(w, 400);
    CHECK_EQ(h, 240);
}

TEST("gui/app_context: a transparent page doesn't cover the page below") {
    app()->pushPage(PAGE_ID_GUI_TRANSPARENT);
    // the page below the transparent page is drawn (dimmed by the backdrop):
    // its box is visible
    harness::frame(2);
    uint32_t inside = harness::pixel(60, 85) & 0xFFFFFF;
    uint32_t outside = harness::pixel(400, 300) & 0xFFFFFF;
    CHECK(inside != outside);
    CHECK((inside >> 16) > (inside & 0xFF));
}

TEST("gui/app_context: a page under a full screen page is not drawn") {
    app()->pushPage(PAGE_ID_GUI_PAGE_B);
    harness::frame(2);
    // main page box (10, 60, 100x50) is not visible, page B has the background there
    CHECK_EQ(harness::pixel(60, 85) & 0xFFFFFF, 0u);
}

TEST("gui/app_context: the pages on the stack, by index") {
    app()->pushPage(PAGE_ID_GUI_POPUP);
    app()->pushPage(PAGE_ID_GUI_PAGE_A);
    PageStack &stack = app()->getShownStack();
    REQUIRE(stack.getNumPages() == 3);
    CHECK_EQ(stack.getPage(0).pageId, (int)PAGE_ID_MAIN);
    CHECK_EQ(stack.getPage(1).pageId, (int)PAGE_ID_GUI_POPUP);
    CHECK_EQ(stack.getPage(2).pageId, (int)PAGE_ID_GUI_PAGE_A);
    CHECK(stack.getPage(2).instanceId != stack.getPage(1).instanceId);
    CHECK_EQ(stack.getPage(2).instanceId, app()->getActivePageInstanceId());
    CHECK_EQ(stack.findPage(PAGE_ID_GUI_POPUP), 1);
    CHECK_EQ(stack.findPage(PAGE_ID_GUI_DIALOG), -1);
}

TEST("gui/app_context: pages with the same page object, the older one is closed before") {
    // the object is not freed: it is made ready for the new page already
    TestPage page;
    app()->pushPage(PAGE_ID_GUI_PAGE_A, PAGE_ANIMATION_NONE, &page);
    app()->replacePage(PAGE_ID_GUI_PAGE_B, PAGE_ANIMATION_NONE, &page);
    CHECK_EQ(page.freeCount, 0);
    CHECK(app()->getActivePage() == &page);
    CHECK_EQ(app()->getNumPagesOnStack(), 2);
    app()->popPage();
    CHECK_EQ(page.freeCount, 1);
}

TEST("gui/app_context: a page whose assets are gone is not rendered") {
    // BB3+: external (module) page whose assets were unloaded, the hook
    // resolves it to no assets (G16: its page asset, nullptr, was read)
    g_hooks.resolveExternalPage = [](int pageId, Assets **assets) -> int {
        *assets = nullptr;
        return 0;
    };
    app()->pushPage(-1);
    harness::frame(2);
    CHECK_EQ(activePageId(), -1);
    // it covers nothing: the main page box (10, 60, 100x50) is drawn
    CHECK((harness::pixel(60, 85) & 0xFFFFFF) != 0u);
}

// the 4x4 pixels in the corners of the box
static std::vector<uint32_t> cornerPixels(int x, int y, int w, int h) {
    std::vector<uint32_t> pixels;
    for (int dy = 0; dy < 4; dy++) {
        for (int dx = 0; dx < 4; dx++) {
            pixels.push_back(harness::pixel(x + dx, y + dy));
            pixels.push_back(harness::pixel(x + w - 1 - dx, y + dy));
            pixels.push_back(harness::pixel(x + dx, y + h - 1 - dy));
            pixels.push_back(harness::pixel(x + w - 1 - dx, y + h - 1 - dy));
        }
    }
    return pixels;
}

TEST("gui/app_context: the rounded corners of a page show the page below, not an earlier popup") {
    // gui_rounded_popup (300, 200, 200x80, radius 16) and gui_popup2 (the
    // same place, square corners)
    app()->showPage(PAGE_ID_GUI_PAGE_A);
    harness::frame(2);
    app()->pushPage(PAGE_ID_GUI_ROUNDED_POPUP);
    harness::frame(3);
    auto corners = cornerPixels(300, 200, 200, 80);
    app()->popPage();
    harness::frame(2);

    app()->pushPage(PAGE_ID_GUI_POPUP2);
    harness::frame(3);
    app()->popPage();
    harness::frame(2);

    app()->pushPage(PAGE_ID_GUI_ROUNDED_POPUP);
    harness::frame(3);
    auto again = cornerPixels(300, 200, 200, 80);
    int different = 0;
    for (size_t i = 0; i < corners.size(); i++) {
        different += corners[i] != again[i];
    }
    CHECK_EQ(different, 0);
    app()->popPage();
}

////////////////////////////////////////////////////////////////////////////////
// page stacks

// a stack with gui_page_light as the root page
static PageStack &sideStack() {
    static PageStack stack;
    stack.setRootPage(PAGE_ID_GUI_PAGE_LIGHT);
    return stack;
}

TEST("gui/page_stacks: an empty stack is shown with its root page, the main stack keeps its pages") {
    TestPage page;
    app()->pushPage(PAGE_ID_GUI_PAGE_A, PAGE_ANIMATION_NONE, &page);
    app()->showStack(sideStack());
    CHECK(&app()->getShownStack() == &sideStack());
    CHECK(!app()->isMainStackShown());
    CHECK_EQ(activePageId(), (int)PAGE_ID_GUI_PAGE_LIGHT);
    CHECK_EQ(app()->getNumPagesOnStack(), 1);
    CHECK_EQ(app()->getPreviousPageId(), EEZ_PAGE_ID_NONE);
    CHECK_EQ(app()->getMainStack().getNumPages(), 2);
    // also the pages of the hidden stack are on a stack
    CHECK(app()->isPageOnStack(PAGE_ID_GUI_PAGE_A));
    CHECK(app()->getPage(PAGE_ID_GUI_PAGE_A) == &page);
    harness::frame(2);
    CHECK_EQ(harness::pixel(400, 400) & 0xFFFFFF, 0xFFFFFFu);

    app()->showMainStack();
    CHECK(app()->isMainStackShown());
    CHECK_EQ(activePageId(), (int)PAGE_ID_GUI_PAGE_A);
    CHECK_EQ(app()->getNumPagesOnStack(), 2);
    CHECK_EQ(page.freeCount, 0);
    CHECK_EQ(page.closedCount, 0);
    CHECK_EQ(page.willAppearCount, 2);
    harness::frame(2);
    CHECK_EQ(harness::pixel(400, 400) & 0xFFFFFF, 0u);
}

TEST("gui/page_stacks: a stack keeps its pages until it is shown again") {
    TestPage page;
    app()->showStack(sideStack());
    app()->pushPage(PAGE_ID_GUI_PAGE_B, PAGE_ANIMATION_NONE, &page);
    uint32_t instanceId = app()->getActivePageInstanceId();
    app()->showMainStack();
    harness::frame(2);
    app()->showStack(sideStack());
    CHECK_EQ(activePageId(), (int)PAGE_ID_GUI_PAGE_B);
    CHECK_EQ(app()->getActivePageInstanceId(), instanceId);
    CHECK_EQ(app()->getPreviousPageId(), (int)PAGE_ID_GUI_PAGE_LIGHT);
    CHECK_EQ(page.freeCount, 0);
    CHECK_EQ(page.willAppearCount, 2);
}

TEST("gui/page_stacks: popPage of the page at the bottom of a stack shows the main stack, the page stays") {
    app()->showStack(sideStack());
    app()->pushPage(PAGE_ID_GUI_PAGE_B);
    app()->popPage();
    CHECK_EQ(activePageId(), (int)PAGE_ID_GUI_PAGE_LIGHT);
    app()->popPage();
    CHECK(app()->isMainStackShown());
    CHECK_EQ(activePageId(), (int)PAGE_ID_MAIN);
    CHECK_EQ(sideStack().getNumPages(), 1);
}

TEST("gui/page_stacks: clearStack closes the pages of a stack that is not shown") {
    TestPage page;
    app()->showStack(sideStack());
    app()->pushPage(PAGE_ID_GUI_PAGE_B, PAGE_ANIMATION_NONE, &page);
    // not the shown one
    app()->clearStack(sideStack());
    CHECK_EQ(app()->getNumPagesOnStack(), 2);
    app()->showMainStack();
    app()->clearStack(sideStack());
    CHECK(sideStack().isEmpty());
    CHECK_EQ(page.closedCount, 1);
    CHECK_EQ(page.freeCount, 1);
    app()->showStack(sideStack());
    CHECK_EQ(activePageId(), (int)PAGE_ID_GUI_PAGE_LIGHT);
}

TEST("gui/page_stacks: showPage from another stack shows the main stack with the page") {
    TestPage page;
    app()->pushPage(PAGE_ID_GUI_PAGE_A, PAGE_ANIMATION_NONE, &page);
    app()->showStack(sideStack());
    app()->showPage(PAGE_ID_GUI_DIALOG);
    CHECK(app()->isMainStackShown());
    CHECK_EQ(activePageId(), (int)PAGE_ID_GUI_DIALOG);
    CHECK_EQ(app()->getNumPagesOnStack(), 1);
    CHECK_EQ(page.freeCount, 1);
    CHECK_EQ(sideStack().getNumPages(), 1);

    // also the page that is the only one on the hidden main stack
    app()->showStack(sideStack());
    app()->showPage(PAGE_ID_GUI_DIALOG);
    CHECK(app()->isMainStackShown());
    CHECK_EQ(activePageId(), (int)PAGE_ID_GUI_DIALOG);
}

TEST("gui/page_stacks: a page that doesn't want to stay open is closed with the pages above it when its stack is hidden") {
    TestPage first;
    TestPage second;
    TestPage third;
    second.closedWhenHidden = true;
    app()->showStack(sideStack());
    app()->pushPage(PAGE_ID_GUI_PAGE_A, PAGE_ANIMATION_NONE, &first);
    app()->pushPage(PAGE_ID_GUI_PAGE_B, PAGE_ANIMATION_NONE, &second);
    app()->pushPage(PAGE_ID_GUI_DIALOG, PAGE_ANIMATION_NONE, &third);
    app()->showMainStack();
    CHECK_EQ(first.freeCount, 0);
    CHECK_EQ(second.closedCount, 1);
    CHECK_EQ(second.freeCount, 1);
    CHECK_EQ(third.freeCount, 1);
    CHECK_EQ(sideStack().getNumPages(), 2);
    CHECK_EQ(sideStack().getTopPageId(), (int)PAGE_ID_GUI_PAGE_A);
}

TEST("gui/page_stacks: removePageFromStack finds the page on a hidden stack") {
    TestPage page;
    app()->showStack(sideStack());
    app()->pushPage(PAGE_ID_GUI_PAGE_A, PAGE_ANIMATION_NONE, &page);
    app()->pushPage(PAGE_ID_GUI_PAGE_B);
    app()->showMainStack();
    app()->removePageFromStack(PAGE_ID_GUI_PAGE_A);
    CHECK_EQ(page.closedCount, 1);
    CHECK_EQ(page.freeCount, 1);
    CHECK_EQ(sideStack().getNumPages(), 2);
    CHECK_EQ(sideStack().getTopPageId(), (int)PAGE_ID_GUI_PAGE_B);
    CHECK(app()->isMainStackShown());
}

TEST("gui/page_stacks: a page object used for a new page is released from the hidden stack") {
    static TestPage hookPage;
    hookPage = TestPage();
    g_hooks.getPageFromId = [](int pageId) -> Page * {
        return pageId == PAGE_ID_GUI_PAGE_B ? &hookPage : nullptr;
    };
    app()->showStack(sideStack());
    app()->pushPage(PAGE_ID_GUI_PAGE_B);
    app()->pushPage(PAGE_ID_GUI_PAGE_A);
    app()->showMainStack();
    app()->pushPage(PAGE_ID_GUI_PAGE_B);
    CHECK_EQ(hookPage.freeCount, 1);
    CHECK(app()->getActivePage() == &hookPage);
    // the page with the object and the pages above it are closed there
    CHECK_EQ(sideStack().getNumPages(), 1);
}

static int32_t g_pageContext;
static std::vector<std::pair<PageStack *, PageStack *>> g_stackChanges;
static std::vector<std::pair<int, int>> g_pageChanges;

TEST("gui/page_stack: every page has its page context") {
    harness::g_appContextOverrides.getPageContext = []() { return g_pageContext; };
    harness::g_appContextOverrides.setPageContext = [](int32_t context) { g_pageContext = context; };
    g_pageContext = 1;
    // a new page starts with the context of the page before it
    app()->pushPage(PAGE_ID_GUI_PAGE_A);
    CHECK_EQ(g_pageContext, 1);
    g_pageContext = 2;
    app()->pushPage(PAGE_ID_GUI_PAGE_B);
    CHECK_EQ(g_pageContext, 2);
    g_pageContext = 3;
    app()->replacePage(PAGE_ID_GUI_PAGE_LIGHT);
    CHECK_EQ(g_pageContext, 3);
    app()->popPage();
    CHECK_EQ(g_pageContext, 2);
    // a page that is removed from below the active page
    app()->pushPage(PAGE_ID_GUI_PAGE_B);
    g_pageContext = 4;
    app()->removePageFromStack(PAGE_ID_GUI_PAGE_A);
    CHECK_EQ(g_pageContext, 4);
    app()->popPage();
    CHECK_EQ(g_pageContext, 1);
}

TEST("gui/page_stack: a page below the active one is drawn with its own page context") {
    static int32_t contextOfMainPage;
    static int32_t contextOfDialog;
    harness::g_appContextOverrides.getPageContext = []() { return g_pageContext; };
    harness::g_appContextOverrides.setPageContext = [](int32_t context) { g_pageContext = context; };
    harness::g_appContextOverrides.isFocusWidget = [](const WidgetCursor &widgetCursor) {
        if (app()->getActivePageId() == PAGE_ID_GUI_PAGE_A) {
            contextOfMainPage = g_pageContext;
        } else if (app()->getActivePageId() == PAGE_ID_GUI_DIALOG) {
            contextOfDialog = g_pageContext;
        }
        return false;
    };
    app()->showPage(PAGE_ID_GUI_PAGE_A);
    g_pageContext = 1;
    app()->pushPage(PAGE_ID_GUI_DIALOG);
    g_pageContext = 2;
    harness::frame(2);
    CHECK_EQ(contextOfMainPage, 1);
    CHECK_EQ(contextOfDialog, 2);
    CHECK_EQ(g_pageContext, 2);
}

TEST("gui/page_stacks: the application tells which pages don't stay on a hidden stack") {
    harness::g_appContextOverrides.isPageClosedWhenHidden = [](const PageStack &stack, int index) {
        return &stack == &app()->getMainStack() && index > 0;
    };
    app()->pushPage(PAGE_ID_GUI_PAGE_A);
    app()->pushPage(PAGE_ID_GUI_PAGE_B);
    app()->showStack(sideStack());
    app()->pushPage(PAGE_ID_GUI_PAGE_B);
    CHECK_EQ(app()->getMainStack().getNumPages(), 1);
    CHECK_EQ(app()->getMainStack().getTopPageId(), (int)PAGE_ID_MAIN);
    app()->showMainStack();
    CHECK_EQ(sideStack().getNumPages(), 2);
}

TEST("gui/page_stacks: every stack has its page context") {
    harness::g_appContextOverrides.getPageContext = []() { return g_pageContext; };
    harness::g_appContextOverrides.setPageContext = [](int32_t context) { g_pageContext = context; };
    g_pageContext = 1;
    static PageStack stack;
    stack.setRootPage(PAGE_ID_GUI_PAGE_LIGHT, 2);
    app()->showStack(stack);
    CHECK_EQ(g_pageContext, 2);
    g_pageContext = 3;
    app()->showMainStack();
    CHECK_EQ(g_pageContext, 1);
    g_pageContext = 4;
    app()->showStack(stack);
    CHECK_EQ(g_pageContext, 3);
    app()->showMainStack();
    CHECK_EQ(g_pageContext, 4);
    // a new context for a stack that has no pages
    stack.setRootPage(PAGE_ID_GUI_PAGE_LIGHT, 5);
    app()->showStack(stack);
    CHECK_EQ(g_pageContext, 3);
    app()->showMainStack();
    app()->clearStack(stack);
    stack.setRootPage(PAGE_ID_GUI_PAGE_LIGHT, 5);
    app()->showStack(stack);
    CHECK_EQ(g_pageContext, 5);
}

TEST("gui/page_stacks: onShownStackChanged and onPageChanged tell about the change") {
    harness::g_appContextOverrides.onShownStackChanged = [](PageStack &from, PageStack &to) {
        g_stackChanges.push_back({ &from, &to });
    };
    harness::g_appContextOverrides.onPageChanged = [](int previousPageId, int activePageId) {
        g_pageChanges.push_back({ previousPageId, activePageId });
    };
    app()->pushPage(PAGE_ID_GUI_PAGE_A);
    CHECK_EQ(g_stackChanges.size(), (size_t)0);
    app()->showStack(sideStack());
    REQUIRE(g_stackChanges.size() == 1);
    CHECK(g_stackChanges[0].first == &app()->getMainStack());
    CHECK(g_stackChanges[0].second == &sideStack());
    REQUIRE(g_pageChanges.size() == 2);
    CHECK_EQ(g_pageChanges[0].first, (int)PAGE_ID_MAIN);
    CHECK_EQ(g_pageChanges[0].second, (int)PAGE_ID_GUI_PAGE_A);
    CHECK_EQ(g_pageChanges[1].first, (int)PAGE_ID_GUI_PAGE_A);
    CHECK_EQ(g_pageChanges[1].second, (int)PAGE_ID_GUI_PAGE_LIGHT);
    // nothing changes
    app()->showStack(sideStack());
    CHECK_EQ(g_stackChanges.size(), (size_t)1);
    CHECK_EQ(g_pageChanges.size(), (size_t)2);
}
