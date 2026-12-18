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
// Page swipe: another page stack shown by dragging the screen with a finger.
//
// When the finger has moved far enough from where it touched the screen (the
// drag threshold of the lists, TOUCH_SCROLL_DRAG_THRESHOLD, farther than a
// finger moves in a tap) along one axis (at most about 27 degrees off it) and
// the list under it (if any) can't scroll that way, the app context of the
// touched widget is asked which stack the swipe shows
// (AppContext::getPageSwipeStack).
// If there is one, the touch belongs to the swipe from then on: the pressed
// widget is released without its action and, one frame later (so the widget is
// not drawn pressed anymore), the stack is shown with a slide in the direction
// of the finger (AppContext::showStackHeld): it comes in and pushes the shown
// pages out, or, when the main stack is shown again, the shown pages go out and
// the main stack comes in after them.
// The slide is held at the position of the finger.
//
// When the finger is lifted, the swipe is finished if the finger was flicked in
// the direction of the swipe or, lifted without a flick, moved the pages at
// least half of the way: the pages move on to the end. Otherwise they move back
// and the stack shown before is shown again (AppContext::cancelPageTransition).
// The pages don't move on their own after the finger is lifted when the default
// animation duration (g_hooks.getDefaultAnimationDuration) is 0. The swipe is
// over at once if the pages are changed by something else.
//
// The widget under the finger is not drawn pressed when the finger starts a
// swipe: at touch down the app context is asked (for every direction) if a swipe
// can start there, and if it can, the touch down of the widget is postponed as
// under a list that can still scroll (event.cpp,
// CONF_GUI_TOUCH_SCROLL_TOUCH_DOWN_DELAY_MS). The widget gets it when that time
// has passed, when the finger has passed the drag threshold without a swipe,
// or when the finger is lifted (a tap).

// the direction in which the finger moves
enum SwipeDirection {
    SWIPE_DIRECTION_LEFT,
    SWIPE_DIRECTION_RIGHT,
    SWIPE_DIRECTION_UP,
    SWIPE_DIRECTION_DOWN
};

// the slide that moves as the finger does
PageAnimation getSwipeAnimation(SwipeDirection direction);

// Called on touch down.
void pageSwipeBegin(const Event &touchEvent);

// Called on touch down after pageSwipeBegin, with the widget found there, when
// that widget can lose the touch to a swipe. true: a swipe can start there in
// some direction.
bool pageSwipeCanStart(const WidgetCursor &foundWidget);

// The touch can still become a swipe: pageSwipeCanStart was true and the
// finger has not passed the drag threshold yet.
bool isPageSwipePending();

// Called on touch move while the touch still belongs to the widget found at
// touch down. Returns true once the swipe takes over the touch.
bool pageSwipeShouldCapture(const WidgetCursor &foundWidget, const Event &touchEvent);

// Touch function of the swipe after it took over the touch.
void pageSwipeOnTouch(const WidgetCursor &widgetCursor, Event &touchEvent);

// a swipe took over the touch and its pages are not at their end yet
bool isPageSwipeActive();

// The pages that still move after a swipe in the app context are where they go
// at once.
void pageSwipeFinish(AppContext *appContext);

// Called once per frame, before the frame is drawn (tickPages).
void pageSwipeTick();

} // namespace gui
} // namespace eez
