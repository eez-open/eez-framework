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

#include <eez/gui/page_stack.h>
#include <eez/gui/page_swipe.h>
#include <eez/gui/toast.h>
#include <eez/gui/widget_memory.h>

#define APP_CONTEXT_ID_DEVICE 0
#define APP_CONTEXT_ID_SIMULATOR_FRONT_PANEL 1

namespace eez {
namespace gui {

// The pages of a display, or of a part of it: the GUI of the device and, in a
// simulator, the GUI around the display of the device.
//
// The pages are on page stacks. One stack is shown at a time, its top page is
// the active page. Most applications need only the main stack; a stack of its
// own is for pages that are opened and closed together and stay open while
// another stack is shown, e.g. a menu that slides in in place of the main page.
//
// The toasts are in a stack of their own, above all the pages.
//
// The pages must be changed on the GUI thread. showPage, pushPage and the
// functions for toasts and dialogs can be called on any thread.
class AppContext {
    friend class ToastStack;

public:
    int app_context_id;

	Rect rect;

    AppContext();

    virtual void stateManagment();

    ////////////////////////////////////////
    // Pages. The animation tells how the page comes in. A slide moves also what
    // the page covers at its place: that goes out on the other side. When the
    // page is closed it goes out with the opposite animation, or with the one
    // given here, and what is below it comes in with it (a slide) or is
    // uncovered. A page that is animated is live: the closed one also, it is
    // freed (Page::pageFree) after the animation.
    //
    // Pages changed while another change is still animated: that animation
    // jumps to its end first.

    // The page is the only one on the main stack, which is shown. Nothing is
    // done if it is the active page already.
    void showPage(int pageId, PageAnimation animation = PAGE_ANIMATION_NONE);
    // The page goes above the active page. The page for an asynchronous
    // operation (EEZ_PAGE_ID_ASYNC_OPERATION_IN_PROGRESS) is replaced by it.
    void pushPage(int pageId, PageAnimation animation = PAGE_ANIMATION_NONE, Page *page = nullptr);
    // The page takes the place of the active page.
    void replacePage(int pageId, PageAnimation animation = PAGE_ANIMATION_NONE, Page *page = nullptr);
    // The active page is closed. The page at the bottom of the main stack
    // stays; the page at the bottom of another stack stays too, but the main
    // stack is shown instead of its stack.
    void popPage(PageAnimation animation = PAGE_ANIMATION_OPPOSITE);
    // numPages pages are closed at once, with the animation of the lowest one
    // of them. The page at the bottom of the stack stays.
    void popPages(int numPages, PageAnimation animation = PAGE_ANIMATION_OPPOSITE);
    // The topmost page with the id is closed, on whichever stack it is. The
    // page at the bottom of the shown stack stays.
    void removePageFromStack(int pageId);

    ////////////////////////////////////////
    // Page stacks

    PageStack &getMainStack() { return m_mainStack; }
    PageStack &getShownStack() { return *m_shownStack; }
    bool isMainStackShown() const { return m_shownStack == &m_mainStack; }

    // The stack comes in in place of the stack shown until now, whose pages
    // stay open, except the ones that don't want to (isPageClosedWhenHidden).
    // An empty stack starts with its root page (PageStack::setRootPage).
    void showStack(PageStack &stack, PageAnimation animation = PAGE_ANIMATION_NONE);
    // The shown stack goes out and the main stack comes in. Without an
    // animation given here it goes back the way it came in.
    void showMainStack(PageAnimation animation = PAGE_ANIMATION_OPPOSITE);
    // All pages of a stack that is not shown are closed: it starts with its
    // root page again.
    void clearStack(PageStack &stack);

    // the page animation in progress jumps to its end
    void finishPageTransition();

    // The stack is shown as with showStack (showMainStack for the main stack),
    // but its animation, a slide, is held at a position (0: the start, 1: the
    // end) that is set from outside, e.g. by a finger (page_swipe.h), until
    // finishPageTransition or cancelPageTransition. Another change of the pages
    // also finishes it. false: there is nothing to hold, the stack is at its
    // place.
    bool showStackHeld(PageStack &stack, PageAnimation animation);
    bool isPageTransitionHeld() const { return m_transition.isHeld(); }
    void setPageTransitionPosition(float position) { m_transition.setPosition(position); }
    // The stack shown before is shown again, its pages are as they were.
    void cancelPageTransition();

    ////////////////////////////////////////
    // The active page: the top page of the shown stack or, while the widgets
    // of a page are enumerated (drawn, searched), that page.

    int getActivePageId() const { return getActivePageOnStack().pageId; }
    Page *getActivePage() const { return getActivePageOnStack().page; }
    uint32_t getActivePageInstanceId() const { return getActivePageOnStack().instanceId; }
    bool isActivePageInternal() const;

    // the page below the active page, EEZ_PAGE_ID_NONE: there is none
    int getPreviousPageId() const;
    // of the shown stack
    int getNumPagesOnStack() const { return m_shownStack->getNumPages(); }

    // true while the widgets of the top page of the shown stack are enumerated
    bool isTopPageEnumerated() const;

    // On any stack, also on one that is not shown. While the widgets of a page
    // are enumerated also the closed pages that are still drawn: their widgets
    // show the same until the end of the animation.
    bool isPageOnStack(int pageId) const;
    Page *getPage(int pageId) const;
    // a page of the assets (pageIndex in assets->pages), the ids of external
    // pages are resolved with g_hooks.resolveExternalPage
    bool isPageOnStack(Assets *assets, int pageIndex) const;

    // when the active page was changed last
    uint32_t getShowPageTime() const { return m_showPageTime; }

    ////////////////////////////////////////
    // Toasts and dialogs

    ToastStack &getToasts() { return m_toasts; }

    void showToast(const Toast &toast);
    void infoMessage(const Value &message);
    void infoMessage(const Value &message, void (*action)(), const char *buttonLabel);
    // with a Close button, unless it goes away on its own (autoDismiss)
    void errorMessage(const Value &message, bool autoDismiss = false);
    void errorMessage(const Value &message, void (*action)(), const char *buttonLabel);

    void yesNoDialog(int yesNoPageId, const Value &message, void (*yesCallback)(), void (*noCallback)(), void (*cancelCallback)());

    // The question page with a button for each string of the buttons array (at
    // most MAX_MENU_ITEMS): callback is called with the index of the pressed
    // button, dismissed (optional) when the question is closed without a button
    // (closed by code, replaced by a newer question).
    void questionDialog(const Value &message, const Value &buttons, void *userParam, void (*callback)(void *userParam, unsigned buttonIndex), void (*dismissed)(void *userParam) = nullptr);

    // the callbacks of the dialog shown last, called by its buttons
    void (*m_dialogYesCallback)() = nullptr;
    void (*m_dialogNoCallback)() = nullptr;
    void (*m_dialogCancelCallback)() = nullptr;
    void (*m_dialogLaterCallback)() = nullptr;

    ////////////////////////////////////////
    // Drawing

    // The widgets of all the pages that are seen are enumerated, in the order
    // they are drawn (AppViewWidgetState).
    void enumPages();

    // once in a display update, before the pages are drawn (tickPages)
    void tick();

    // The pages or a toast are animated by the clock (not by a finger).
    bool isAnimated() const;
    // the pages and the toast are at their places at once
    void finishAnimations();
    // the pages are not seen where their widgets are: they can't be touched
    bool arePagesSliding() const { return m_transition.isSliding(); }

    // around all the pages of the shown stack, the dialogs are placed in it
    void getBoundingRect(Rect &rect) const;

    // Where the page is on the display. false: the page is of external assets
    // that are gone, the rect is empty.
    bool getPageRect(int pageId, const Page *page, int &x, int &y, int &w, int &h) const;

    // the values kept for the widgets of this app context
    WidgetMemory &getWidgetMemory() { return m_widgetMemory; }

    ////////////////////////////////////////
    // For the application to override

    virtual int getMainPageId() = 0;

    // What the active page is about, a value of the application, e.g. the
    // selected channel. It is kept for a page while another page is the active
    // one and set again when the page is the active one again, and while its
    // widgets are enumerated. A new page starts with the context of the active
    // page before it.
    virtual int32_t getPageContext() { return 0; }
    virtual void setPageContext(int32_t context) {}

    // true: the page doesn't stay open when another stack is shown instead of
    // its stack, it is closed then with the pages above it. The default:
    // Page::closeWhenHidden.
    virtual bool isPageClosedWhenHidden(const PageStack &stack, int index);

    // Page swipe (see page_swipe.h): the finger that touched the screen at x, y
    // (foundWidget: the widget found there at touch down, can be empty) is
    // dragged in the direction. Returns the stack that is then shown instead of
    // the shown one, nullptr (the default): the touch stays with the widget.
    // It is asked more than once for a touch, nothing must be shown here.
    virtual PageStack *getPageSwipeStack(SwipeDirection direction, const WidgetCursor &foundWidget, int x, int y);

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

    virtual int getLongTouchActionHook(const WidgetCursor &widgetCursor);

protected:
    // The active page is another one than before. The pages are in order here,
    // they can be changed again.
    virtual void onPageChanged(int previousPageId, int activePageId);
    // Another stack is shown, also when a page swipe is canceled (back from
    // "to" to "from"). Called before onPageChanged.
    virtual void onShownStackChanged(PageStack &from, PageStack &to);

    // after the widgets of the page, into the same layer
    virtual void pageRenderCustom(const PageOnStack &pageOnStack, WidgetCursor &widgetCursor);

    // false: the pages are drawn without a shadow and a backdrop, so what a
    // transparent page doesn't draw stays transparent (the Studio page editor
    // draws one page on a transparent screen)
    virtual bool hasPageBackdrops() { return true; }

    // calls the function for the pages on all the stacks, from the top page of
    // each one down; the function can't change the pages
    template <typename Function> void forEachPageOnStack(Function function) const {
        for (const PageStack *stack = &m_mainStack; stack; stack = stack->m_next) {
            for (int i = stack->getNumPages() - 1; i >= 0; i--) {
                function(*stack, stack->getPage(i));
            }
        }
    }

    uint32_t m_showPageTime = 0;

private:
    PageStack m_mainStack;
    PageStack *m_shownStack;

    // The transition: the pages of m_shownStack and of m_otherPages are seen.
    // Either pages of m_shownStack come in, the ones from m_firstMovingPage up,
    // over the pages below them and m_otherPages, or m_otherPages go out over
    // the pages of m_shownStack. A slide moves also the pages that the moving
    // pages cover at their place (enumPages).
    PageTransition m_transition;
    // m_closedPages or the stack shown before, nullptr: none
    PageStack *m_otherPages = nullptr;
    int m_firstMovingPage = 0;
    // closed, not freed until the end of the transition
    PageStack m_closedPages;

    ToastStack m_toasts;

    WidgetMemory m_widgetMemory;

    // whose widgets are enumerated now
    const PageOnStack *m_enumeratedPage = nullptr;

    const PageOnStack &getActivePageOnStack() const;

    // Every change of the pages is between beginPageChange, which finishes the
    // transition in progress, and endPageChange, which tells everybody about it.
    struct PageChange {
        PageStack *shownStack;
        int activePageId;
    };
    PageChange beginPageChange();
    void endPageChange(const PageChange &pageChange);
    // the context of the active page, before another page is the active one
    void keepPageContext();

    // on the top of the shown stack; page nullptr: the object of the pageId
    void addPage(int pageId, Page *page, PageAnimation animation);
    // The pages of the shown stack from the index up are closed, they are drawn
    // and not freed until the end of the transition. keptObject: the object of
    // the page that is added next, it is not freed.
    void closePages(int index, const Page *keptObject = nullptr);
    // the pages of a stack that is not seen from the index up are closed and
    // freed
    void closeHiddenPages(PageStack &stack, int index);
    void freePage(const PageOnStack &pageOnStack);
    // The object of the page (page nullptr: the one of the pageId) is about to be
    // used for a new page: a page that has it and is not on the shown stack is
    // closed and freed.
    void releasePageObject(int pageId, const Page *page);

    void setShownStack(PageStack &stack);
    void changeShownStack(PageStack &stack, PageAnimation animation, bool incoming, bool held);

    void startTransition(PageAnimation animation, bool incoming, bool held, PageStack &otherPages, int firstMovingPage);
    void endTransition();

    // how a page is animated by a transition
    enum PageMotion {
        // its backdrop stays while it moves (a popup that comes in alone)
        PAGE_MOTION_ALONE,
        PAGE_MOTION_WITH_BACKDROP,
        // what the moving pages cover at their place: one area beside them
        PAGE_MOTION_BESIDE
    };

    // transition: of the page, nullptr: the page is at its place
    void enumPage(PageOnStack &pageOnStack, const PageTransition *transition, PageMotion motion, bool isLeaving);

    void onToastShown(const Toast &toast);
};

AppContext *getRootAppContext();

// Once in a display update, before the pages are drawn: the page animations and
// the toasts of all the app contexts (and the page swipe) move on.
void tickPages();
// AppContext::finishAnimations of all the app contexts
void finishPageAnimations();
// AppContext::isAnimated of some app context
bool arePagesAnimated();
// the app context whose pages slide at the point, nullptr: there is none
AppContext *getSlidingAppContext(int x, int y);

} // namespace gui
} // namespace eez
