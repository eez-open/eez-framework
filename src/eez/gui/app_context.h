/*
 * eez-framework
 *
 * MIT License
 * Copyright 2024 Envox d.o.o.
 * Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the “Software”), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:
 * The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.
 * THE SOFTWARE IS PROVIDED “AS IS”, WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
 */

#pragma once

#define CONF_GUI_PAGE_NAVIGATION_STACK_SIZE 10

#define APP_CONTEXT_ID_DEVICE 0
#define APP_CONTEXT_ID_SIMULATOR_FRONT_PANEL 1

namespace eez {
namespace gui {

// The number of values kept for the widgets of an app context (see
// AppContext::getWidgetMemory), 0: none are kept.
#ifndef CONF_GUI_WIDGET_MEMORY_SIZE
#define CONF_GUI_WIDGET_MEMORY_SIZE 64
#endif

class Page;

// What is kept for a widget: the kinds of the framework, then the ones of the
// application from WIDGET_MEMORY_FIRST_APP_KIND.
enum WidgetMemoryKind {
    // The scroll position of a List, a Grid or a scrolling Container that
    // keeps its position in its widget state
    // (ScrollableWidgetState::localPosition), for the page on the stack.
    WIDGET_MEMORY_SCROLL_POSITION,

    WIDGET_MEMORY_FIRST_APP_KIND = 32
};

// a value kept for the app context, not for a page on the stack
static const int WIDGET_MEMORY_APP = -1;

union WidgetMemoryValue {
    int32_t intValue;
    float floatValue;
};

struct WidgetMemoryEntry {
    uint8_t kind;
    // WIDGET_MEMORY_APP or the index of the page on the stack
    int16_t pageStackIndex;
    int16_t dataId;
    // the widget WidgetCursor::operator== compares and its assets
    const Widget *widget;
    const Assets *assets;
    Cursor cursor;
    int32_t iterators[MAX_ITERATORS];
    uint32_t userWidgetPath;
    WidgetMemoryValue value;
};

struct PageOnStack {
    int pageId = EEZ_PAGE_ID_NONE;
    Page *page = nullptr;
    int displayBufferIndex = -1;
    float timelinePosition;
};

// Pages taken off the stack and kept to be pushed again later
// (AppContext::savePages, pushSavedPages): their ids and the values kept for
// their widgets (AppContext::getWidgetMemory). The page objects are not kept:
// a page pushed again is a new page, as with pushPage.
struct SavedPages {
    int pageIds[CONF_GUI_PAGE_NAVIGATION_STACK_SIZE];
    int numPages = 0;
#if CONF_GUI_WIDGET_MEMORY_SIZE > 0
    // pageStackIndex: the index in pageIds
    WidgetMemoryEntry widgetMemory[CONF_GUI_WIDGET_MEMORY_SIZE];
    int widgetMemorySize = 0;
#endif
};

class ToastMessagePage;

class AppContext {
    friend struct AppViewWidgetState;

public:
    int app_context_id;

	Rect rect;

    AppContext();

    virtual void stateManagment();

    void showPage(int pageId);
    void replacePage(int pageId, Page *page = nullptr);
    void pushPage(int pageId, Page *page = nullptr);
    void popPage();
    // The pages on the top of the stack, numPages of them, are closed at once
    // and the page below them is shown, as with popPage, which closes one
    // page. The page at the bottom of the stack stays.
    void popPages(int numPages);
    void removePageFromStack(int pageId);

    // The page goes under the pages on the stack, as the first one: it is
    // shown when the pages above it are closed. The active page stays as it
    // is. false: the stack is full.
    bool insertPageAtBottom(int pageId);

    // The ids of the pages from the stack index up and the values kept for
    // their widgets are saved, the pages stay on the stack.
    void savePages(int fromPageStackIndex, SavedPages &savedPages);
    // The saved pages are pushed again, each one as with pushPage, and the
    // values kept for their widgets are back. A page the stack has no room
    // for is not pushed, nor are the pages after it.
    void pushSavedPages(const SavedPages &savedPages);

    int getActivePageStackPointer() {
        return m_updatePageIndex != -1 ? m_updatePageIndex : m_pageNavigationStackPointer;
    }

    // true while the widgets of the page on the top of the stack are enumerated
    bool isTopPageEnumerated() {
        return m_updatePageIndex == m_pageNavigationStackPointer;
    }

    int getActivePageId() {
        return m_pageNavigationStack[getActivePageStackPointer()].pageId;
    }

    Page *getActivePage() {
        return m_pageNavigationStack[getActivePageStackPointer()].page;
    }

    bool isActivePageInternal();

    int getPreviousPageId() {
        int index = getActivePageStackPointer();
        return index == 0 ? 0 : m_pageNavigationStack[index - 1].pageId;
    }

    // The pages on the top of the stack, numPages of them, are not drawn and
    // the pages below them are, as if they were not on the stack. The active
    // page stays the active page. For a page swipe that takes pages away (see
    // page_swipe.h): hidden in onPageSwipe, removed from the stack in
    // onPageSwipeFinished. They are shown again when the swipe is canceled
    // (0) and whenever a page is shown (pushPage, popPage, showPage,
    // replacePage). The page at the bottom of the stack is never hidden.
    void setTopPagesHidden(int numPages);

    int getNumHiddenPages() {
        return m_numHiddenPages;
    }

    Page *getPage(int pageId);
    bool isPageOnStack(int pageId);
    // a page of the assets (pageIndex in assets->pages) is on the stack, the
    // ids of external pages are resolved with g_hooks.resolveExternalPage
    bool isPageOnStack(Assets *assets, int pageIndex);

    uint32_t getShowPageTime() {
        return m_showPageTime;
    }

    int getNumPagesOnStack() {
        return m_pageNavigationStackPointer + 1;
    }

    // the page at the index of the stack, 0: the page at the bottom
    int getPageIdOnStack(int pageStackIndex) {
        return m_pageNavigationStack[pageStackIndex].pageId;
    }

    Page *getPageOnStack(int pageStackIndex) {
        return m_pageNavigationStack[pageStackIndex].page;
    }

    // the page at the index of the stack fills the app context (rect)
    bool isPageOnStackFullSize(int pageStackIndex);

    // The values kept for widgets in memory (not saved): the widget states
    // are freed when the page is covered by another page and by refreshScreen
    // (also on every page change). A value is kept for a kind, a widget, a
    // data id and either the page at pageStackIndex (dropped when the page
    // leaves the stack or another page takes its place) or the app context
    // (WIDGET_MEMORY_APP, until forgetWidgetMemory of its assets). The least
    // recently set value is dropped when there is no room for another one.
    bool getWidgetMemory(int kind, int pageStackIndex, const WidgetCursor &widgetCursor, int16_t dataId, WidgetMemoryValue &value);
    void setWidgetMemory(int kind, int pageStackIndex, const WidgetCursor &widgetCursor, int16_t dataId, WidgetMemoryValue value);
    void removeWidgetMemory(int kind, int pageStackIndex, const WidgetCursor &widgetCursor, int16_t dataId);

    // forgets the values kept for the widgets of the assets (before the
    // assets are freed)
    void forgetWidgetMemory(const Assets *assets);

    // The scroll position kept for the widget (WIDGET_MEMORY_SCROLL_POSITION)
    // of the page at the stack index: false if none is kept (the position is 0).
    bool getScrollPosition(int pageStackIndex, const WidgetCursor &widgetCursor, int &position);
    void setScrollPosition(int pageStackIndex, const WidgetCursor &widgetCursor, int position);

    virtual bool isFocusWidget(const WidgetCursor &widgetCursor);

    virtual bool isBlinking(const WidgetCursor &widgetCursor, int16_t id);

    // The value of the data id of the widget that is being edited and not set
    // yet (e.g. the encoder value in confirmation mode): Input and DisplayData
    // show it instead of the data. false: there is no such value.
    virtual bool getFocusEditValue(const WidgetCursor &widgetCursor, int16_t id, Value &value);

    // The icon drawn before the label of the focused widget (an Input or a
    // DisplayData with a label, see ValueParts::labelIcon): its text, and its
    // style for the font, the color and the padding. nullptr: no icon (the
    // default). The widget is drawn again when its focus changes, not when
    // the icon does.
    virtual const char *getFocusIcon(const WidgetCursor &widgetCursor, const Style *&iconStyle);

    virtual void onPageTouch(const WidgetCursor &foundWidget, Event &touchEvent);

    virtual bool testExecuteActionOnTouchDown(int action);

    // true: the touch down that closed the page touched outside of it also goes
    // to the widget below the page, which has this action
    virtual bool canExecuteActionWhenTouchedOutsideOfActivePage(int pageId, int action);

    virtual bool isAutoRepeatAction(int action);

    virtual bool isWidgetActionEnabled(const WidgetCursor &widgetCursor);

    // can List widget be scrolled by dragging it with a finger
    virtual bool isTouchScrollEnabled(const WidgetCursor &widgetCursor);

    // Page swipe (see page_swipe.h): the finger that touched the screen at x, y
    // (foundWidget: the widget found there at touch down, can be empty) is
    // dragged in the direction. true: the app context changes its pages for
    // that. Nothing is changed here, onPageSwipe follows in the next frame
    // (false, the default: the touch stays with the widget). Also asked at
    // touch down, for every direction, before the finger has moved: if a swipe
    // can start there, the widget gets its touch down later.
    virtual bool canPageSwipe(SwipeDirection direction, const WidgetCursor &foundWidget, int x, int y);
    // The pages are changed here (pushPage, showPage, popPage, ...), or the
    // pages on the top of the stack are hidden (setTopPagesHidden): the screen
    // with the new pages comes in with the finger. false: nothing is changed
    // after all (the rest of the touch is ignored).
    virtual bool onPageSwipe(SwipeDirection direction, int x, int y);
    // The swipe is finished, the screen with the new pages is at its end: the
    // pages hidden in onPageSwipe are removed from the stack here.
    virtual void onPageSwipeFinished();
    // The swipe is not finished, the screen with the old pages is back: the
    // pages changed in onPageSwipe are changed back here (the pages hidden
    // there are shown again before this).
    virtual void onPageSwipeCanceled();

    virtual int getLongTouchActionHook(const WidgetCursor &widgetCursor);

    void infoMessage(const char *message);
    void infoMessage(Value value);
    void infoMessage(const char *message, void (*action)(), const char *actionLabel);
    void errorMessage(const char *message, bool autoDismiss = false);
    void errorMessage(Value value);
    void errorMessageWithAction(const char *message, void (*action)(), const char *actionLabel);

    // A toast with a button: action is called with actionParam when the button is
    // pressed, dismissed (optional) with actionParam when the toast is closed
    // without the button (touched outside, closed by code, replaced by another
    // page or by a newer toast).
    void infoMessageWithAction(Value value, void (*action)(int param), const char *actionLabel, int actionParam, void (*dismissed)(int param) = nullptr);
    void errorMessageWithAction(Value value, void (*action)(int param), const char *actionLabel, int actionParam, void (*dismissed)(int param) = nullptr);

    void yesNoDialog(int yesNoPageId, const char *message, void (*yes_callback)(), void (*no_callback)(), void (*cancel_callback)());
    void yesNoDialog(int yesNoPageId, Value value, void(*yes_callback)(), void(*no_callback)(), void(*cancel_callback)());

    // The question page with a button for each string of the buttons array (at
    // most MAX_MENU_ITEMS): callback is called with the index of the pressed
    // button, dismissed (optional) when the question is closed without a button
    // (closed by code, replaced by a newer question).
    void questionDialog(Value message, Value buttons, void *userParam, void (*callback)(void *userParam, unsigned buttonIndex), void (*dismissed)(void *userParam) = nullptr);

    // The toasts and dialogs above can be asked for on any thread: on another
    // thread they are made later on the GUI thread, with copies of the message
    // and the buttons. The action labels are used as they are, so they must stay
    // valid (string literals). The callbacks are called on the GUI thread.

    // makes a toast or a dialog asked for on another thread (the GUI queue calls
    // it with a DeferredMessage of app_context.cpp)
    static void showDeferredMessage(void *param);

	// TODO these should be private
	void(*m_dialogYesCallback)();
	void(*m_dialogNoCallback)();
	void(*m_dialogCancelCallback)();
	void(*m_dialogLaterCallback)();

    virtual int getMainPageId() = 0;

    void getBoundingRect(Rect &rect);

protected:
    PageOnStack m_pageNavigationStack[CONF_GUI_PAGE_NAVIGATION_STACK_SIZE];
    int m_pageNavigationStackPointer = 0;
    int m_updatePageIndex;
    int m_numHiddenPages = 0;

    uint32_t m_showPageTime;

    virtual void onPageChanged(int previousPageId, int activePageId, bool activePageIsFromStack, bool previousPageIsStillOnStack);
    virtual void onBeforePushPage(int pageId);
    virtual void onBeforeShowPage(int pageId);

    void doShowPage(int index, Page *page, int previousPageId, bool activePageIsFromStack, bool previousPageIsStillOnStack);
    void setPage(int pageId);

    void updatePage(int i, WidgetCursor &widgetCursor);
    virtual void pageRenderCustom(int i, WidgetCursor &widgetCursor);

    // false: the pages are drawn without a shadow and a backdrop, so what a
    // transparent page doesn't draw stays transparent (the Studio page editor
    // draws one page on a transparent screen)
    virtual bool hasPageBackdrops() { return true; }

    // the stack index of the topmost page that is drawn
    int getTopShownPageIndex() {
        return m_pageNavigationStackPointer - m_numHiddenPages;
    }

    // false: the page is of external assets that are gone, the rect is empty
    bool getPageRect(int pageId, const Page *page, int &x, int &y, int &w, int &h);
    bool isPageFullyCovered(int pageNavigationStackIndex);

    // is the page object on the stack, not counting the stack index exceptIndex
    bool isPageObjectOnStack(const Page *page, int exceptIndex = -1);

    void pushToastMessage(ToastMessagePage *toastMessage);

private:
#if CONF_GUI_WIDGET_MEMORY_SIZE > 0
    // the least recently set value first
    WidgetMemoryEntry m_widgetMemory[CONF_GUI_WIDGET_MEMORY_SIZE];
    int m_widgetMemorySize = 0;

    int findWidgetMemory(int kind, int pageStackIndex, const WidgetCursor &widgetCursor, int16_t dataId);
    void removeWidgetMemoryEntry(int index);
    // the entry, the least recently set value is dropped when there is no room
    void addWidgetMemoryEntry(const WidgetMemoryEntry &entry);
#endif
    // the page values of the pages from the stack index up
    void forgetPageWidgetMemory(int fromPageStackIndex);
    // the page at the stack index is removed from the stack, the pages above
    // it go one down
    void removePageWidgetMemory(int pageStackIndex);
};

AppContext *getRootAppContext();

} // namespace gui
} // namespace eez
