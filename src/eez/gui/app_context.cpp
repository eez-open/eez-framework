/*
 * eez-framework
 *
 * MIT License
 * Copyright 2024 Envox d.o.o.
 * Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the “Software”), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:
 * The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.
 * THE SOFTWARE IS PROVIDED “AS IS”, WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
 */

#include <eez/conf-internal.h>

#if EEZ_OPTION_GUI

#include <stdio.h>
#include <string.h>

#include <eez/core/hmi.h>
#include <eez/core/os.h>
#include <eez/core/sound.h>
#include <eez/core/util.h>

#if OPTION_KEYBOARD
#include <eez/core/keyboard.h>
#endif

#if OPTION_MOUSE
#include <eez/core/mouse.h>
#endif

#include <eez/gui/gui.h>
#include <eez/gui/thread.h>
#include <eez/gui/touch_calibration.h>

#include <eez/flow/debugger.h>
#include <eez/flow/private.h>

namespace eez {
namespace gui {

////////////////////////////////////////////////////////////////////////////////

AppContext::AppContext() : m_shownStack(&m_mainStack) {
    m_toasts.m_appContext = this;
}

void AppContext::stateManagment() {
}

////////////////////////////////////////////////////////////////////////////////
// change of the pages

AppContext::PageChange AppContext::beginPageChange() {
    endTransition();
    keepPageContext();
    return { m_shownStack, m_shownStack->getTopPageId() };
}

void AppContext::endPageChange(const PageChange &pageChange) {
    Page *page = m_shownStack->isEmpty() ? nullptr : m_shownStack->top().page;
    if (page) {
        page->m_pageAppContext = this;
        page->pageWillAppear();
    }

    m_showPageTime = millis();

    if (m_shownStack != pageChange.shownStack) {
        onShownStackChanged(*pageChange.shownStack, *m_shownStack);
    }
    onPageChanged(pageChange.activePageId, m_shownStack->getTopPageId());

    refreshScreen();
}

void AppContext::onPageChanged(int previousPageId, int activePageId) {
    display::turnOn();
    hmi::noteActivity();

#if OPTION_MOUSE
    mouse::onPageChanged();
#endif

#if OPTION_KEYBOARD
    keyboard::onPageChanged();
#endif

    if (activePageId != previousPageId) {
        flow::onActivePageChanged(activePageId);
    }
}

void AppContext::onShownStackChanged(PageStack &from, PageStack &to) {
}

void AppContext::keepPageContext() {
    if (!m_shownStack->isEmpty()) {
        m_shownStack->top().context = getPageContext();
    }
}

void AppContext::addPage(int pageId, Page *page, PageAnimation animation) {
    releasePageObject(pageId, page);

    PageOnStack pageOnStack;
    pageOnStack.pageId = pageId;
    pageOnStack.page = page ? page : g_hooks.getPageFromId(pageId);
    pageOnStack.instanceId = getNextPageInstanceId();
    pageOnStack.animation = animation;
    m_shownStack->push(pageOnStack);

    flow::onPageOpened(pageId);
}

void AppContext::closePages(int index, const Page *keptObject) {
    PageOnStack closedPages[CONF_GUI_PAGE_NAVIGATION_STACK_SIZE];
    int numClosedPages = 0;
    for (int i = index; i < m_shownStack->m_numPages; i++) {
        closedPages[numClosedPages++] = m_shownStack->m_pages[i];
        if (!keptObject || m_shownStack->m_pages[i].page != keptObject) {
            m_closedPages.push(m_shownStack->m_pages[i]);
        }
    }
    m_shownStack->m_numPages = index;

    // the top page first
    for (int i = numClosedPages - 1; i >= 0; i--) {
        if (closedPages[i].page && closedPages[i].page != keptObject) {
            closedPages[i].page->pageClosed();
        }
        flow::onPageClosed(closedPages[i].pageId);
    }
}

void AppContext::closeHiddenPages(PageStack &stack, int index) {
    while (stack.m_numPages > index) {
        PageOnStack pageOnStack = stack.top();
        stack.m_numPages--;
        if (pageOnStack.page) {
            pageOnStack.page->pageClosed();
        }
        flow::onPageClosed(pageOnStack.pageId);
        freePage(pageOnStack);
    }
}

void AppContext::freePage(const PageOnStack &pageOnStack) {
    if (pageOnStack.page) {
        pageOnStack.page->pageFree();
    }
    m_widgetMemory.forgetPage(pageOnStack.instanceId);
}

void AppContext::releasePageObject(int pageId, const Page *page) {
    auto hasObject = [&](const PageOnStack &pageOnStack) {
        return pageOnStack.page && (page ? pageOnStack.page == page : pageOnStack.pageId == pageId);
    };

    // a page that would still be drawn until the end of its animation
    for (int i = m_closedPages.m_numPages - 1; i >= 0; i--) {
        if (hasObject(m_closedPages.m_pages[i])) {
            PageOnStack pageOnStack = m_closedPages.m_pages[i];
            m_closedPages.remove(i);
            if (pageOnStack.page == page) {
                // the object is made ready for the new page already
                pageOnStack.page = nullptr;
            }
            freePage(pageOnStack);
        }
    }

    for (PageStack *stack = &m_mainStack; stack; stack = stack->m_next) {
        if (stack != m_shownStack) {
            for (int i = 0; i < stack->m_numPages; i++) {
                if (hasObject(stack->m_pages[i])) {
                    closeHiddenPages(*stack, i);
                }
            }
        }
    }
}

////////////////////////////////////////////////////////////////////////////////
// the transition

void AppContext::startTransition(PageAnimation animation, bool incoming, bool held, PageStack &otherPages, int firstMovingPage) {
    m_otherPages = &otherPages;
    m_firstMovingPage = firstMovingPage;
    if (!(held ? m_transition.startHeld(animation, incoming) : m_transition.start(animation, incoming))) {
        endTransition();
    }
}

void AppContext::endTransition() {
    m_transition.stop();

    PageStack *otherPages = m_otherPages;
    m_otherPages = nullptr;
    if (!otherPages) {
        return;
    }

    if (otherPages == &m_closedPages) {
        while (m_closedPages.m_numPages > 0) {
            PageOnStack pageOnStack = m_closedPages.top();
            m_closedPages.m_numPages--;
            freePage(pageOnStack);
        }
    } else {
        // the stack is hidden now
        for (int i = 0; i < otherPages->m_numPages; i++) {
            if (isPageClosedWhenHidden(*otherPages, i)) {
                closeHiddenPages(*otherPages, i);
            }
        }
    }
}

void AppContext::finishPageTransition() {
    if (m_transition.isActive()) {
        endTransition();
        refreshScreen();
    }
}

////////////////////////////////////////////////////////////////////////////////
// pages

void AppContext::showPage(int pageId, PageAnimation animation) {
    if (showPageInGuiThread(this, pageId, animation)) {
        return;
    }

    if (isMainStackShown() && m_mainStack.getTopPageId() == pageId) {
        return;
    }

    PageChange pageChange = beginPageChange();

    if (isMainStackShown()) {
        closePages(0);
        addPage(pageId, nullptr, animation);
        startTransition(animation, true, false, m_closedPages, 0);
    } else {
        closeHiddenPages(m_mainStack, 0);
        setShownStack(m_mainStack);
        addPage(pageId, nullptr, animation);
        startTransition(animation, true, false, *pageChange.shownStack, 0);
    }

    endPageChange(pageChange);
}

void AppContext::pushPage(int pageId, PageAnimation animation, Page *page) {
    if (pushPageInGuiThread(this, pageId, animation, page)) {
        return;
    }

    if (page) {
        releasePageObject(pageId, page);
    }

    int activePageId = m_shownStack->getTopPageId();
    if (activePageId == EEZ_PAGE_ID_NONE || activePageId == EEZ_PAGE_ID_ASYNC_OPERATION_IN_PROGRESS) {
        replacePage(pageId, animation, page);
        return;
    }

    if (m_shownStack->isFull()) {
        printf("pushPage: the page stack is full (%d pages), page %d is not shown\n", CONF_GUI_PAGE_NAVIGATION_STACK_SIZE, pageId);
        if (page) {
            bool isOnStack = false;
            forEachPageOnStack([&](const PageStack &, const PageOnStack &pageOnStack) {
                isOnStack = isOnStack || pageOnStack.page == page;
            });
            if (!isOnStack) {
                // e.g. a question that waits to be closed is dismissed
                page->pageClosed();
                page->pageFree();
            }
        }
        return;
    }

    PageChange pageChange = beginPageChange();
    addPage(pageId, page, animation);
    startTransition(animation, true, false, m_closedPages, m_shownStack->m_numPages - 1);
    endPageChange(pageChange);
}

void AppContext::replacePage(int pageId, PageAnimation animation, Page *page) {
    if (page) {
        releasePageObject(pageId, page);
    }

    PageChange pageChange = beginPageChange();

    // without an animation of its own it goes out as the replaced page would
    PageAnimation pageAnimation = animation;
    if (!m_shownStack->isEmpty()) {
        if (animation == PAGE_ANIMATION_NONE) {
            pageAnimation = m_shownStack->top().animation;
        }
        closePages(m_shownStack->m_numPages - 1, page);
    }
    addPage(pageId, page, pageAnimation);
    startTransition(animation, true, false, m_closedPages, m_shownStack->m_numPages - 1);

    endPageChange(pageChange);
}

void AppContext::popPage(PageAnimation animation) {
    if (m_shownStack->m_numPages > 1) {
        popPages(1, animation);
    } else {
        showMainStack(animation);
    }
}

void AppContext::popPages(int numPages, PageAnimation animation) {
    numPages = MIN(numPages, m_shownStack->m_numPages - 1);
    if (numPages <= 0) {
        return;
    }

    PageChange pageChange = beginPageChange();

    int index = m_shownStack->m_numPages - numPages;
    if (animation == PAGE_ANIMATION_OPPOSITE) {
        animation = getOppositeAnimation(m_shownStack->m_pages[index].animation);
    }
    closePages(index);
    setPageContext(m_shownStack->top().context);
    startTransition(animation, false, false, m_closedPages, 0);

    endPageChange(pageChange);
}

void AppContext::removePageFromStack(int pageId) {
    if (m_otherPages && m_otherPages != &m_closedPages && m_otherPages->findPage(pageId) != -1) {
        // the page is on the stack that goes out
        finishPageTransition();
    }

    int index = m_shownStack->findPage(pageId);
    if (index > 0) {
        if (index == m_shownStack->m_numPages - 1) {
            popPage();
        } else {
            // below another page
            endTransition();
            PageOnStack pageOnStack = m_shownStack->m_pages[index];
            m_shownStack->remove(index);
            if (pageOnStack.page) {
                pageOnStack.page->pageClosed();
            }
            flow::onPageClosed(pageId);
            freePage(pageOnStack);
            refreshScreen();
        }
        return;
    }

    for (PageStack *stack = &m_mainStack; stack; stack = stack->m_next) {
        index = stack->findPage(pageId);
        if (stack != m_shownStack && index != -1) {
            // the pages above it stay
            PageOnStack pageOnStack = stack->m_pages[index];
            stack->remove(index);
            stack->push(pageOnStack);
            closeHiddenPages(*stack, stack->m_numPages - 1);
            return;
        }
    }
}

////////////////////////////////////////////////////////////////////////////////
// page stacks

void AppContext::setShownStack(PageStack &stack) {
    // a stack is one of the app context from the first time it is shown
    PageStack *last = &m_mainStack;
    while (last != &stack && last->m_next) {
        last = last->m_next;
    }
    if (last != &stack) {
        last->m_next = &stack;
    }

    m_shownStack = &stack;
}

void AppContext::changeShownStack(PageStack &stack, PageAnimation animation, bool incoming, bool held) {
    if (&stack == m_shownStack) {
        return;
    }

    PageChange pageChange = beginPageChange();

    setShownStack(stack);
    if (stack.isEmpty()) {
        int rootPageId = stack.m_rootPageId != EEZ_PAGE_ID_NONE ? stack.m_rootPageId : getMainPageId();
        setPageContext(stack.m_rootPageContext);
        addPage(rootPageId, nullptr, PAGE_ANIMATION_NONE);
    } else {
        setPageContext(stack.top().context);
    }
    if (incoming) {
        stack.m_animation = animation;
    }
    startTransition(animation, incoming, held, *pageChange.shownStack, 0);

    endPageChange(pageChange);
}

void AppContext::showStack(PageStack &stack, PageAnimation animation) {
    changeShownStack(stack, animation, true, false);
}

void AppContext::showMainStack(PageAnimation animation) {
    if (animation == PAGE_ANIMATION_OPPOSITE) {
        animation = getOppositeAnimation(m_shownStack->m_animation);
    }
    changeShownStack(m_mainStack, animation, false, false);
}

bool AppContext::showStackHeld(PageStack &stack, PageAnimation animation) {
    changeShownStack(stack, animation, &stack != &m_mainStack, true);
    return m_transition.isHeld();
}

void AppContext::cancelPageTransition() {
    if (!m_otherPages || m_otherPages == &m_closedPages) {
        return;
    }

    PageChange pageChange = { m_shownStack, m_shownStack->getTopPageId() };

    PageStack &stack = *m_otherPages;
    m_transition.stop();
    m_otherPages = nullptr;
    keepPageContext();
    setShownStack(stack);
    setPageContext(stack.top().context);

    endPageChange(pageChange);
}

void AppContext::clearStack(PageStack &stack) {
    if (&stack != m_shownStack) {
        if (m_otherPages == &stack) {
            finishPageTransition();
        }
        closeHiddenPages(stack, 0);
    }
}

////////////////////////////////////////////////////////////////////////////////
// the active page

const PageOnStack &AppContext::getActivePageOnStack() const {
    static const PageOnStack NO_PAGE;
    if (m_enumeratedPage) {
        return *m_enumeratedPage;
    }
    return m_shownStack->isEmpty() ? NO_PAGE : m_shownStack->top();
}

bool AppContext::isActivePageInternal() const {
    return isPageInternal(getActivePageId());
}

int AppContext::getPreviousPageId() const {
    const PageOnStack &activePage = getActivePageOnStack();
    for (int i = 1; i < m_shownStack->m_numPages; i++) {
        if (m_shownStack->m_pages[i].instanceId == activePage.instanceId) {
            return m_shownStack->m_pages[i - 1].pageId;
        }
    }
    return EEZ_PAGE_ID_NONE;
}

bool AppContext::isTopPageEnumerated() const {
    return m_enumeratedPage && !m_shownStack->isEmpty() && m_enumeratedPage->instanceId == m_shownStack->top().instanceId;
}

bool AppContext::isPageOnStack(int pageId) const {
    bool isOnStack = m_enumeratedPage && m_closedPages.findPage(pageId) != -1;
    forEachPageOnStack([&](const PageStack &, const PageOnStack &pageOnStack) {
        isOnStack = isOnStack || pageOnStack.pageId == pageId;
    });
    return isOnStack;
}

Page *AppContext::getPage(int pageId) const {
    Page *page = nullptr;
    forEachPageOnStack([&](const PageStack &, const PageOnStack &pageOnStack) {
        if (!page && pageOnStack.pageId == pageId) {
            page = pageOnStack.page;
        }
    });
    if (!page && m_enumeratedPage) {
        int index = m_closedPages.findPage(pageId);
        if (index != -1) {
            page = m_closedPages.getPage(index).page;
        }
    }
    return page;
}

bool AppContext::isPageOnStack(Assets *assets, int pageIndex) const {
    bool isOnStack = false;
    forEachPageOnStack([&](const PageStack &, const PageOnStack &pageOnStack) {
        int pageId = pageOnStack.pageId;
        if (pageId > 0) {
            isOnStack = isOnStack || (assets == g_mainAssets && pageId == pageIndex + 1);
        } else if (pageId < 0) {
            Assets *pageAssets = nullptr;
            int externalPageId = g_hooks.resolveExternalPage(pageId, &pageAssets);
            isOnStack = isOnStack || (pageAssets == assets && externalPageId == pageIndex + 1);
        }
    });
    return isOnStack;
}

////////////////////////////////////////////////////////////////////////////////
// touch and widgets

bool AppContext::isPageClosedWhenHidden(const PageStack &stack, int index) {
    Page *page = stack.getPage(index).page;
    return page && page->closeWhenHidden();
}

PageStack *AppContext::getPageSwipeStack(SwipeDirection direction, const WidgetCursor &foundWidget, int x, int y) {
    return nullptr;
}

bool AppContext::isTouchScrollEnabled(const WidgetCursor &widgetCursor) {
    return true;
}

bool AppContext::isWidgetActionEnabled(const WidgetCursor &widgetCursor) {
    const Widget *widget = widgetCursor.widget;
    auto action = getWidgetAction(widgetCursor);
    if (action) {
        if (isTextWidgetType(widget->type)) {
            // the Enabled of a Text, DisplayData or Button widget
            auto textWidget = (const TextWidget *)widget;
            if (textWidget->enabled) {
                auto enabled = get(widgetCursor, textWidget->enabled);
                if (!(enabled.getType() == VALUE_TYPE_UNDEFINED || enabled.getInt() ? 1 : 0)) {
                    return false;
                }
            }
        }

        return true;
    }

    return false;
}

bool AppContext::isAutoRepeatAction(int action) {
    return false;
}

bool AppContext::isFocusWidget(const WidgetCursor &widgetCursor) {
    return false;
}

bool AppContext::testExecuteActionOnTouchDown(int action) {
    return false;
}

bool AppContext::isBlinking(const WidgetCursor &widgetCursor, int16_t id) {
    return false;
}

bool AppContext::getFocusEditValue(const WidgetCursor &widgetCursor, int16_t id, Value &value) {
    return false;
}

const char *AppContext::getFocusIcon(const WidgetCursor &widgetCursor, const Style *&iconStyle) {
    iconStyle = nullptr;
    return nullptr;
}

bool AppContext::canExecuteActionWhenTouchedOutsideOfActivePage(int pageId, int action) {
    return false;
}

int AppContext::getLongTouchActionHook(const WidgetCursor &widgetCursor) {
    return EEZ_ACTION_ID_NONE;
}

void AppContext::onPageTouch(const WidgetCursor &foundWidget, Event &touchEvent) {
    int activePageId = getActivePageId();
#if OPTION_TOUCH_CALIBRATION
    if (activePageId == PAGE_ID_TOUCH_CALIBRATION) {
        onTouchCalibrationPageTouch(foundWidget, touchEvent);
        return;
    }
#endif

    // only at touch down: the rest of the touch that closed the page above must
    // not close this page also
    if (touchEvent.type == EVENT_TYPE_TOUCH_DOWN && activePageId != EEZ_PAGE_ID_NONE && !isPageInternal(activePageId)) {
        auto page = getPageAsset(activePageId);
        if (page && (page->flags & CLOSE_PAGE_IF_TOUCHED_OUTSIDE_FLAG) != 0) {
            int xPage;
            int yPage;
            int wPage;
            int hPage;
            getPageRect(activePageId, getActivePage(), xPage, yPage, wPage, hPage);

            if (
                !pointInsideRect(touchEvent.x, touchEvent.y, xPage, yPage, wPage, hPage) ||
                isOutsideActivePageWidgets(this, touchEvent.x, touchEvent.y)
            ) {
                // clicked outside page, close page
                popPage();

                sendTouchDownBelowClosedPage(this, activePageId, touchEvent);
            }
        }
    }
}

////////////////////////////////////////////////////////////////////////////////
// drawing

// page with transparent background (or rounded corners) shows what is below it
static bool isPageTransparent(int pageId) {
    if (isPageInternal(pageId)) {
        return true;
    }

    Assets *assets = g_mainAssets;
    const PageAsset *page = nullptr;
    if (pageId > 0) {
        page = g_mainAssets->pages[pageId - 1];
    } else if (pageId < 0) {
        assets = g_widgetCursor.assets;
        int externalPageId = g_hooks.resolveExternalPage(pageId, &assets);
        if (assets && externalPageId > 0 && externalPageId <= (int)assets->pages.count) {
            page = assets->pages[externalPageId - 1];
        }
    }
    if (!page) {
        return false;
    }

    // style and colors of the external page are from its assets
    auto savedAssets = g_widgetCursor.assets;
    g_widgetCursor.assets = assets;
    auto style = getStyle(page->style);
    bool hasBorderRadius =
        style->borderRadiusTLX > 0 || style->borderRadiusTLY > 0 || style->borderRadiusTRX > 0 || style->borderRadiusTRY > 0 ||
        style->borderRadiusBRX > 0 || style->borderRadiusBRY > 0 || style->borderRadiusBLX > 0 || style->borderRadiusBLY > 0;
    bool transparent = !display::isColorOpaque(style->backgroundColor) || style->opacity != 255 || hasBorderRadius;
    g_widgetCursor.assets = savedAssets;

    return transparent;
}

bool AppContext::getPageRect(int pageId, const Page *page, int &x, int &y, int &w, int &h) const {
    if (isPageInternal(pageId)) {
        // placed in the bounding rect (getBoundingRect), it is already on the
        // display
        x = ((InternalPage *)page)->x;
        y = ((InternalPage *)page)->y;
        w = ((InternalPage *)page)->width;
        h = ((InternalPage *)page)->height;
    } else {
        auto pageAsset = getPageAsset(pageId);
        if (!pageAsset) {
            x = rect.x;
            y = rect.y;
            w = 0;
            h = 0;
            return false;
        }
        if ((pageAsset->flags & PAGE_SCALE_TO_FIT) && flow::g_debuggerMode == flow::DEBUGGER_MODE_RUN) {
		    x = rect.x;
		    y = rect.y;
		    w = rect.w;
		    h = rect.h;
        } else {
            x = rect.x + pageAsset->x;
            y = rect.y + pageAsset->y;
            w = pageAsset->width;
            h = pageAsset->height;
        }
    }
    return true;
}

void AppContext::getBoundingRect(Rect &rectBounding) const {
    int x1 = rect.x + rect.w;
    int y1 = rect.y + rect.h;
    int x2 = rect.x;
    int y2 = rect.y;

    for (int i = 0; i < m_shownStack->getNumPages(); i++) {
        const PageOnStack &pageOnStack = m_shownStack->getPage(i);
        int xPage, yPage, wPage, hPage;
        if (!isPageInternal(pageOnStack.pageId) && getPageRect(pageOnStack.pageId, pageOnStack.page, xPage, yPage, wPage, hPage)) {
            if (xPage < x1) x1 = xPage;
            if (xPage + wPage > x2) x2 = xPage + wPage;
            if (yPage < y1) y1 = yPage;
            if (yPage + hPage > y2) y2 = yPage + hPage;
        }
    }

    if (x1 >= x2 || y1 >= y2) {
        // no page with a rect: only internal pages and pages of external assets
        // that are gone
        rectBounding = rect;
        return;
    }

    rectBounding.x = x1;
    rectBounding.y = y1;
    rectBounding.w = x2 - x1;
    rectBounding.h = y2 - y1;
}

void AppContext::pageRenderCustom(const PageOnStack &pageOnStack, WidgetCursor &widgetCursor) {
}

// the widgets of the pages that go out are not found
static void skipWidget() {
}

void AppContext::enumPage(PageOnStack &pageOnStack, const PageTransition *transition, PageMotion motion, bool isLeaving) {
    WidgetCursor &widgetCursor = g_widgetCursor;

    m_enumeratedPage = &pageOnStack;

    auto savedWidgetCursor = widgetCursor;
    auto savedFindCallback = g_findCallback;
    if (g_findCallback && isLeaving) {
        g_findCallback = skipWidget;
    }

    int x, y, w, h;
    getPageRect(pageOnStack.pageId, pageOnStack.page, x, y, w, h);
    widgetCursor.x = x;
    widgetCursor.y = y;
    widgetCursor.w = w;
    widgetCursor.h = h;

    Layer layer;
    layer.contentId = pageOnStack.instanceId;
    layer.rect = { (int16_t)x, (int16_t)y, (int16_t)w, (int16_t)h };
    layer.clip = rect;
    layer.opaque = !isPageTransparent(pageOnStack.pageId);

    if (hasPageBackdrops()) {
        bool hasBackdrop = g_hooks.pageHasBackdrop(pageOnStack.pageId);
        if (isPageInternal(pageOnStack.pageId)) {
            // the button of a toast or of a dialog waits to be pressed
            layer.hasShadow = true;
            layer.hasBackdrop = hasBackdrop && !((InternalPage *)pageOnStack.page)->canClickPassThrough();
        } else if (layer.opaque) {
            layer.hasShadow = x > rect.x;
            layer.hasBackdrop = layer.hasShadow && hasBackdrop;
        } else {
            // never with a shadow, always with a backdrop (also when the page is
            // full size)
            layer.hasBackdrop = true;
        }
        layer.backdrop = rect;
    }

    if (transition) {
        if (motion == PAGE_MOTION_BESIDE) {
            layer.transform = transition->getBesideTransform(rect);
        } else {
            layer.transform = transition->getTransform(rect, motion == PAGE_MOTION_WITH_BACKDROP ? rect : layer.rect);
        }
        if (motion != PAGE_MOTION_ALONE) {
            layer.backdrop.x += (int16_t)layer.transform.x;
            layer.backdrop.y += (int16_t)layer.transform.y;
            layer.backdropOpacity = layer.transform.opacity;
        } else {
            // it stays while the page moves over it
            layer.backdropOpacity = transition->getPresence();
        }
    }

    int layerIndex = -1;
    if (g_findCallback == nullptr) {
        layerIndex = display::beginLayer(layer, widgetCursor.refreshed);
    }
    // (the backgrounds of the widgets outside of the page are not used)
    widgetCursor.backgroundStyleStackPointer = 0;

    if (isPageInternal(pageOnStack.pageId)) {
        if (g_findCallback == nullptr) {
            auto hasPreviousState = widgetCursor.hasPreviousState;
            if (widgetCursor.refreshed) {
                // the page draws everything
                widgetCursor.hasPreviousState = false;
            }
            ((InternalPage *)pageOnStack.page)->updateInternalPage();
            widgetCursor.hasPreviousState = hasPreviousState;
        }
        enumNoneWidget();
    } else {
        widgetCursor.widget = getPageAsset(pageOnStack.pageId, widgetCursor);
        if (widgetCursor.flowState && widgetCursor.flowState->timelinePosition != pageOnStack.timelinePosition) {
            widgetCursor.hasPreviousState = false;
            pageOnStack.timelinePosition = widgetCursor.flowState->timelinePosition;
        }
        enumWidget();
    }

    if (g_findCallback == nullptr) {
        pageRenderCustom(pageOnStack, widgetCursor);
        display::endLayer(layerIndex);
    }

    g_findCallback = savedFindCallback;

    // the next page follows in the widget states
    auto currentState = widgetCursor.currentState;
    widgetCursor = savedWidgetCursor;
    widgetCursor.currentState = currentState;

    m_enumeratedPage = nullptr;
}

void AppContext::enumPages() {
    struct SeenPage {
        PageOnStack *pageOnStack;
        bool isMoving;
        // what the moving pages cover at their place, it moves beside them
        bool isBeside;
        bool isOther; // of m_otherPages
        int x, y, w, h;
        bool isOpaque;
    };
    SeenPage pages[2 * CONF_GUI_PAGE_NAVIGATION_STACK_SIZE];
    int numPages = 0;

    auto addPages = [&](PageStack &stack, int from, int to, bool isMoving) {
        for (int i = from; i < to; i++) {
            SeenPage &page = pages[numPages];
            page.pageOnStack = &stack.m_pages[i];
            page.isMoving = isMoving;
            page.isBeside = false;
            page.isOther = &stack == m_otherPages;
            page.isOpaque = !isPageTransparent(page.pageOnStack->pageId);
            if (
                page.pageOnStack->pageId != EEZ_PAGE_ID_NONE &&
                // (a page of external assets that are gone is not seen)
                getPageRect(page.pageOnStack->pageId, page.pageOnStack->page, page.x, page.y, page.w, page.h)
            ) {
                numPages++;
            }
        }
    };

    // in the order they are drawn
    int numShownPages = m_shownStack->m_numPages;
    int firstMovingPage = m_transition.isActive() && m_transition.isIncoming() ? m_firstMovingPage : numShownPages;
    addPages(*m_shownStack, 0, firstMovingPage, false);
    if (m_otherPages) {
        addPages(*m_otherPages, 0, m_otherPages->m_numPages, !m_transition.isIncoming());
    }
    addPages(*m_shownStack, firstMovingPage, numShownPages, true);

    auto isCoveredBy = [](const SeenPage &page, const SeenPage &above) {
        return above.isOpaque && above.x <= page.x && above.y <= page.y && above.x + above.w >= page.x + page.w && above.y + above.h >= page.y + page.h;
    };

    // A slide moves the pages that the moving pages cover at their place, the
    // pages that are seen before and after it stay.
    if (m_transition.isSliding()) {
        for (int i = 0; i < numPages; i++) {
            for (int j = 0; j < numPages && !pages[i].isBeside; j++) {
                pages[i].isBeside = !pages[i].isMoving && pages[j].isMoving && isCoveredBy(pages[i], pages[j]);
            }
        }
    }

    // A page that moves alone leaves its backdrop at its place; a whole stack
    // moves with its backdrops, and a page above another one that moves too.
    bool movesWithBackdrop = m_otherPages && m_otherPages != &m_closedPages;

    const PageOnStack *activePage = m_shownStack->isEmpty() ? nullptr : &m_shownStack->top();
    int32_t activePageContext = getPageContext();

    for (int i = 0; i < numPages; i++) {
        SeenPage &page = pages[i];

        bool isCovered = false;
        for (int j = i + 1; j < numPages && !isCovered; j++) {
            const SeenPage &above = pages[j];
            isCovered = above.isMoving == page.isMoving && above.isBeside == page.isBeside && isCoveredBy(page, above);
        }
        if (isCovered) {
            continue;
        }

        if (page.pageOnStack != activePage) {
            setPageContext(page.pageOnStack->context);
        }
        if (page.isBeside) {
            enumPage(*page.pageOnStack, &m_transition, PAGE_MOTION_BESIDE, page.isOther);
        } else {
            enumPage(*page.pageOnStack, page.isMoving ? &m_transition : nullptr, movesWithBackdrop ? PAGE_MOTION_WITH_BACKDROP : PAGE_MOTION_ALONE, page.isOther);
            movesWithBackdrop = movesWithBackdrop || page.isMoving;
        }
        if (page.pageOnStack != activePage) {
            setPageContext(activePageContext);
        }
    }

    if (numPages == 0) {
        enumNoneWidget();
    }

    // The toast is above the pages. The widgets are found in the widget states of
    // the last update, so also a toast that is gone since then is enumerated.
    if (g_findCallback == nullptr) {
        m_toasts.m_enumerated = m_toasts.m_phase != ToastStack::PHASE_HIDDEN;
    }
    if (m_toasts.m_enumerated) {
        PageOnStack toastOnStack;
        toastOnStack.pageId = INTERNAL_PAGE_ID_TOAST_MESSAGE;
        toastOnStack.page = &m_toasts.m_page;
        toastOnStack.instanceId = m_toasts.m_instanceId;
        const PageTransition *transition = m_toasts.m_transition.isActive() ? &m_toasts.m_transition : nullptr;
        enumPage(toastOnStack, transition, PAGE_MOTION_ALONE, m_toasts.m_phase != ToastStack::PHASE_SHOWN);
    }
}

void AppContext::tick() {
    if (m_transition.tick()) {
        endTransition();
    }
    m_toasts.tick();
}

bool AppContext::isAnimated() const {
    return (m_transition.isActive() && !m_transition.isHeld()) || m_toasts.m_transition.isActive();
}

void AppContext::finishAnimations() {
    finishPageTransition();
    m_toasts.finishTransition();
}

void AppContext::onToastShown(const Toast &toast) {
    display::turnOn();
    hmi::noteActivity();
    if (toast.buttonLabel) {
        // a touch that comes too soon after it is not for the toast
        m_showPageTime = millis();
    }
    if (toast.type == ERROR_TOAST) {
        sound::playBeep();
    }
}

////////////////////////////////////////////////////////////////////////////////
// all the app contexts

AppContext *getRootAppContext() {
#if defined(EEZ_PLATFORM_SIMULATOR) || defined(__EMSCRIPTEN__)
    return getAppContextFromId(APP_CONTEXT_ID_SIMULATOR_FRONT_PANEL);
#else
    return getAppContextFromId(APP_CONTEXT_ID_DEVICE);
#endif
}

template <typename Function> static void forEachAppContext(Function function) {
    AppContext *rootAppContext = getRootAppContext();
    function(*rootAppContext);
    AppContext *deviceAppContext = getAppContextFromId(APP_CONTEXT_ID_DEVICE);
    if (deviceAppContext != rootAppContext) {
        function(*deviceAppContext);
    }
}

void tickPages() {
    pageSwipeTick();
    forEachAppContext([](AppContext &appContext) { appContext.tick(); });
}

void finishPageAnimations() {
    forEachAppContext([](AppContext &appContext) { appContext.finishAnimations(); });
}

bool arePagesAnimated() {
    bool animated = false;
    forEachAppContext([&](AppContext &appContext) { animated = animated || appContext.isAnimated(); });
    return animated;
}

AppContext *getSlidingAppContext(int x, int y) {
    AppContext *slidingAppContext = nullptr;
    forEachAppContext([&](AppContext &appContext) {
        const Rect &rect = appContext.rect;
        if (appContext.arePagesSliding() && pointInsideRect(x, y, rect.x, rect.y, rect.w, rect.h)) {
            slidingAppContext = &appContext;
        }
    });
    return slidingAppContext;
}

} // namespace gui
} // namespace eez

#endif // EEZ_OPTION_GUI
