/*
 * eez-framework
 *
 * MIT License
 * Copyright 2026 Envox d.o.o.
 * Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the “Software”), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:
 * The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.
 * THE SOFTWARE IS PROVIDED “AS IS”, WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
 */

#pragma once

namespace eez {
namespace gui {

////////////////////////////////////////////////////////////////////////////////
// Page swipe: the pages of an app context changed by dragging the screen with
// a finger.
//
// When the finger has moved far enough from where it touched the screen and
// the list under it (if any) can't scroll that way, the app context of the
// touched widget is asked with AppContext::canPageSwipe. If it wants the
// swipe, the touch belongs to the swipe from then on: the pressed widget is
// released without its action and, one frame later (so the widget is not
// drawn pressed anymore), AppContext::onPageSwipe changes the pages (pushPage,
// showPage, popPage, ...). The screen as it was then moves with the finger
// and the screen with the new pages comes in behind it, from the side the
// finger moves away from. When the finger is lifted, the swipe is finished if
// the finger was flicked in the direction of the swipe or, lifted without a
// flick, moved the screen at least half of the way: the screens move on to
// the end. Otherwise they move back and AppContext::onPageSwipeCanceled
// changes the pages back. A touch of the app context that starts while its
// screens still move is ignored.
//
// The widget under the finger is not drawn pressed when the finger starts a
// swipe: at touch down the app context is asked (canPageSwipe, for every
// direction) if a swipe can start there, and if it can, the touch down of the
// widget is postponed as under a list that can still scroll (event.cpp,
// CONF_GUI_TOUCH_SCROLL_TOUCH_DOWN_DELAY_MS). The widget gets it when that
// time has passed, when the finger has passed the drag threshold in a
// direction without a swipe, or when the finger is lifted (a tap).
//
// A swipe that takes pages away changes nothing before it is finished:
// onPageSwipe hides the pages on the top of the stack
// (AppContext::setTopPagesHidden), so the screen that comes in is the one with
// the pages below them, and AppContext::onPageSwipeFinished, called when the
// screens are at the end, removes the pages from the stack. When such a swipe
// is canceled the pages are shown again as they were (they never left the
// stack: the values kept for their widgets, their scroll positions and the
// state of their flows are untouched). The swipe is over at once, without
// onPageSwipeFinished and onPageSwipeCanceled, if a page is shown while pages
// are hidden.
//
// The screens are moved by an animation (display::animate) held at the
// position of the finger: the swipe is over at once if another animation
// takes its place. Without EEZ_OPTION_GUI_ANIMATIONS the new pages are shown
// at once and the swipe is finished there, never canceled. The screens don't
// move on their own after the finger is lifted when the default animation
// duration (g_hooks.getDefaultAnimationDuration) is 0.
//
// Pages changed by something else than a finger (a button that opens or
// closes the page a swipe opens and closes) can move the same way:
// animatePageSwipe.

// the direction in which the finger moves
enum SwipeDirection {
    SWIPE_DIRECTION_LEFT,
    SWIPE_DIRECTION_RIGHT,
    SWIPE_DIRECTION_UP,
    SWIPE_DIRECTION_DOWN
};

// Called on touch down. Returns false for a touch of the app context whose
// screens still move after the previous swipe: the touch must be ignored.
bool pageSwipeBegin(const Event &touchEvent);

// Called on touch down after pageSwipeBegin, with the widget found there, when
// that widget can lose the touch to a swipe. true: the app context takes a
// swipe from there in some direction.
bool pageSwipeCanStart(const WidgetCursor &foundWidget);

// The touch can still become a swipe: pageSwipeCanStart was true and the
// finger has not passed the drag threshold yet.
bool isPageSwipePending();

// Called on touch move while the touch still belongs to the widget found at
// touch down. Returns true once the swipe takes over the touch.
bool pageSwipeShouldCapture(const WidgetCursor &foundWidget, const Event &touchEvent);

// Touch function of the swipe after it took over the touch.
void pageSwipeOnTouch(const WidgetCursor &widgetCursor, Event &touchEvent);

// a swipe took over the touch and its screens are not at their end yet
bool isPageSwipeActive();

// The screens of the app context move as with a swipe in the direction (the
// way the finger would move) finished by a flick, without a finger. It is
// called in the GUI thread right after the pages were changed: the screen as
// it is on the display moves out and the screen with the pages as they are
// now comes in behind it, over the whole way in the longest time the screens
// take after a finger is lifted. The pages are not changed here and no swipe
// function of the app context is called. As after a swipe, a touch of the
// app context that starts while its screens move is ignored. A swipe in
// progress is over, as when a page is shown under it, and the touch in
// progress doesn't become a swipe. Nothing moves when the default animation
// duration is 0 and without EEZ_OPTION_GUI_ANIMATIONS.
void animatePageSwipe(AppContext *appContext, SwipeDirection direction);

// Called once per frame, before the frame is drawn.
void pageSwipeTick();

} // namespace gui
} // namespace eez
