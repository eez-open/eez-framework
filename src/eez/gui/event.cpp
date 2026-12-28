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

#include <eez/core/os.h>
#include <eez/core/hmi.h>

#if OPTION_MOUSE
#include <eez/core/mouse.h>
#endif

#include <eez/core/util.h>

#include <eez/gui/gui.h>
#include <eez/gui/thread.h>
#include <eez/gui/scrolling.h>

#include <eez/platform/touch.h>

#define CONF_GUI_LONG_TOUCH_TIMEOUT_MS 1000
#define CONF_GUI_KEYPAD_FIRST_AUTO_REPEAT_DELAY_MS 300
#define CONF_GUI_KEYPAD_NEXT_AUTO_REPEAT_DELAY_MS 50
#define CONF_GUI_EXTRA_LONG_TOUCH_TIMEOUT_MS 15000

// While a scrollable list under the finger or a page swipe can still take over
// the touch, touch down is sent to the pressed widget with this delay. If the
// list or the swipe takes over the touch before that, the widget doesn't get
// the touch at all: it is never drawn pressed.
#define CONF_GUI_TOUCH_SCROLL_TOUCH_DOWN_DELAY_MS 150

// Touch that starts this soon after the page has changed, near the position
// where the previous touch ended, is ignored. It is an accidental double tap
// (or a touch screen bounce), the user didn't have time to see the new page.
// Set to 0 to disable.
#ifndef CONF_GUI_IGNORE_TOUCH_AFTER_PAGE_CHANGE_MS
#define CONF_GUI_IGNORE_TOUCH_AFTER_PAGE_CHANGE_MS 300
#endif

// Max. distance in pixels from the previous touch for the touch to be ignored,
// 0 means that touch is ignored at any position.
#ifndef CONF_GUI_IGNORE_TOUCH_AFTER_PAGE_CHANGE_RADIUS
#define CONF_GUI_IGNORE_TOUCH_AFTER_PAGE_CHANGE_RADIUS 50
#endif

// Press cancel: a pressed widget doesn't get its action when the finger is
// lifted farther than this from its touch detection rectangle; it isn't drawn
// pressed while the finger is out there.
#ifndef CONF_GUI_PRESS_CANCEL_MARGIN
#define CONF_GUI_PRESS_CANCEL_MARGIN 16
#endif

namespace eez {
namespace gui {

////////////////////////////////////////////////////////////////////////////////

WidgetCursor g_activeWidget;
bool g_isLongTouch;

static WidgetCursor g_foundWidgetAtDown;
// the touch detection rectangle of g_foundWidgetAtDown (w == 0: not known)
// and whether the finger is in it (with CONF_GUI_PRESS_CANCEL_MARGIN)
static Rect g_pressRect;
static bool g_pressInside;

static bool g_touchActionExecuted;
static bool g_touchActionExecutedAtDown;

static OnTouchFunctionType g_onTouchFunction;

static bool g_longTouchGenerated;
static bool g_extraLongTouchGenerated;

static bool g_touchScrollCaptured;
static bool g_pageSwipeCaptured;

static bool g_touchDownPending;
static Event g_pendingTouchDownEvent;
static uint32_t g_pendingTouchDownTimeMs;

// After postponed touch down is sent on touch up, touch up is postponed
// for one GUI tick, so that the pressed widget is rendered at least once.
static bool g_touchUpPending;
static Event g_pendingTouchUpEvent;

// whole touch, from touch down to touch up, is ignored
static bool g_touchIgnored;

static bool g_lastTouchUpValid;
static Event g_lastTouchUpEvent;

// the touch down that closed the page touched outside of it, sent to the page
// below in the next GUI tick (sendTouchDownBelowClosedPage)
static bool g_closedPageTouchDownPending;
static Event g_closedPageTouchDownEvent;
static AppContext *g_closedPageAppContext;
static int g_closedPageId;

// the touch down sent again to the page below the closed page is not accidental
static bool g_touchDownResent;

// The touch down that came while the pages were sliding: it is sent again in the
// next GUI tick, when the page that came in is drawn at its place and its
// widgets can be found.
static bool g_slidingTouchDownPending;
static Event g_slidingTouchDownEvent;

// touch events read on the GUI thread, in their order (postTouchEvent): at most
// one per frame from touch::tick in the display update, the room for more is
// for an application that calls touch::tick elsewhere on the GUI thread
static const int MAX_POSTED_TOUCH_EVENTS = 4;
static Event g_postedTouchEvents[MAX_POSTED_TOUCH_EVENTS];
static int g_numPostedTouchEvents;

////////////////////////////////////////////////////////////////////////////////

static void processTouchEvent(EventType type, Event &touchEvent);
static bool isAccidentalTouchDown(const Event &touchEvent, AppContext *touchedAppContext);
static void onPageTouch(const WidgetCursor &foundWidget, Event &touchEvent);
static void onWidgetDefaultTouch(const WidgetCursor &widgetCursor, Event &touchEvent);
static void onWidgetTouch(const WidgetCursor &widgetCursor, Event &touchEvent);

////////////////////////////////////////////////////////////////////////////////

// the fingers are not where they were at the event
static bool isMoved(const platform::touch::TouchState &state, const Event &event) {
	return state.x != event.x || state.y != event.y || state.finger != event.finger ||
		state.isSecondPressed != event.isSecondPressed ||
		(state.isSecondPressed && (state.x2 != event.x2 || state.y2 != event.y2));
}

void onTouchEvent(const platform::touch::TouchState &state, Event &lastEvent) {
	auto eventType = lastEvent.type;
	if (state.isPressed) {
		if (lastEvent.type == EVENT_TYPE_TOUCH_NONE || lastEvent.type == EVENT_TYPE_TOUCH_UP) {
			eventType = EVENT_TYPE_TOUCH_DOWN;
		} else {
			if (lastEvent.type == EVENT_TYPE_TOUCH_DOWN) {
				eventType = EVENT_TYPE_TOUCH_MOVE;
			}
		}
	} else {
		if (lastEvent.type == EVENT_TYPE_TOUCH_DOWN || lastEvent.type == EVENT_TYPE_TOUCH_MOVE) {
			eventType = EVENT_TYPE_TOUCH_UP;
		} else if (lastEvent.type == EVENT_TYPE_TOUCH_UP) {
			eventType = EVENT_TYPE_TOUCH_NONE;
		}
	}

	if (eventType != lastEvent.type || isMoved(state, lastEvent)) {
		lastEvent.type = eventType;
		lastEvent.x = state.x;
		lastEvent.y = state.y;
		lastEvent.finger = state.finger;
		lastEvent.isSecondPressed = state.isSecondPressed;
		lastEvent.x2 = state.x2;
		lastEvent.y2 = state.y2;
		if (lastEvent.type != EVENT_TYPE_TOUCH_NONE) {
			sendTouchEventToGuiThread(lastEvent);
		}
	} else {
		static const uint32_t SEND_TOUC_MOVE_EVENT_EVERY_MS = 20;
		if (lastEvent.type == EVENT_TYPE_TOUCH_MOVE) {
			auto time = millis();
			if (time - lastEvent.time > SEND_TOUC_MOVE_EVENT_EVERY_MS) {
				sendTouchEventToGuiThread(lastEvent);
			}
		}
	}
}

static WidgetTouchKind getFoundWidgetTouchKind() {
    return g_foundWidgetAtDown.currentState->getTouchKind();
}

// The touch goes on when the first finger is lifted and the second one stays.
static bool isPinchTouch() {
    return g_onTouchFunction == onWidgetTouch && g_foundWidgetAtDown && getFoundWidgetTouchKind() == WIDGET_TOUCH_KIND_PINCH;
}

// If the first finger is lifted and the second one stays, the event becomes the
// touch up where the first one was lifted, except in a pinch touch. false: the
// event is of the finger that stayed after that, it is not for any widget.
static bool checkFinger(Event &touchEvent) {
    static Event lastEvent;
    static bool isEnded;

    if (touchEvent.type == EVENT_TYPE_TOUCH_DOWN) {
        isEnded = false;
    } else if (isEnded) {
        return false;
    } else if (touchEvent.finger != lastEvent.finger && !isPinchTouch()) {
        isEnded = true;
        touchEvent.type = EVENT_TYPE_TOUCH_UP;
        touchEvent.x = lastEvent.x;
        touchEvent.y = lastEvent.y;
        touchEvent.isSecondPressed = false;
    }

    lastEvent = touchEvent;
    return true;
}

void processTouchEvent(Event &touchEvent) {
	if (g_hooks.isEventHandlingDisabled()) {
		return;
	}

    if (touchEvent.type != EVENT_TYPE_TOUCH_NONE) {
        // finish the previous touch first
        processPostponedTouchEvents();

        if (!checkFinger(touchEvent)) {
            return;
        }
    }

    static uint32_t m_lastAutoRepeatEventTimeMs;
    static uint32_t m_touchDownTimeMs;

    if (touchEvent.type != EVENT_TYPE_TOUCH_NONE) {
        uint32_t tickCountMs = millis();

        eez::hmi::noteActivity();

        if (touchEvent.type == EVENT_TYPE_TOUCH_DOWN) {
            m_touchDownTimeMs = tickCountMs;
            m_lastAutoRepeatEventTimeMs = tickCountMs;
            g_longTouchGenerated = false;
            g_extraLongTouchGenerated = false;
            processTouchEvent(EVENT_TYPE_TOUCH_DOWN, touchEvent);
        } else if (touchEvent.type == EVENT_TYPE_TOUCH_MOVE) {
            processTouchEvent(EVENT_TYPE_TOUCH_MOVE, touchEvent);

            if (!g_longTouchGenerated && int32_t(tickCountMs - m_touchDownTimeMs) >= CONF_GUI_LONG_TOUCH_TIMEOUT_MS) {
                g_longTouchGenerated = true;
                processTouchEvent(EVENT_TYPE_LONG_TOUCH, touchEvent);
            }

            if (g_longTouchGenerated && !g_extraLongTouchGenerated && int32_t(tickCountMs - m_touchDownTimeMs) >= CONF_GUI_EXTRA_LONG_TOUCH_TIMEOUT_MS) {
                g_extraLongTouchGenerated = true;
				g_touchActionExecuted = true;
				int action = g_hooks.getExtraLongTouchAction();
				if (action != EEZ_ACTION_ID_NONE) {
					executeAction(WidgetCursor(), action);
				}
            }

            if (int32_t(tickCountMs - m_lastAutoRepeatEventTimeMs) >= (m_lastAutoRepeatEventTimeMs == m_touchDownTimeMs ? CONF_GUI_KEYPAD_FIRST_AUTO_REPEAT_DELAY_MS : CONF_GUI_KEYPAD_NEXT_AUTO_REPEAT_DELAY_MS)) {
                processTouchEvent(EVENT_TYPE_AUTO_REPEAT, touchEvent);
                m_lastAutoRepeatEventTimeMs = tickCountMs;
            }
        } else if (touchEvent.type == EVENT_TYPE_TOUCH_UP) {
            processTouchEvent(EVENT_TYPE_TOUCH_UP, touchEvent);
            g_lastTouchUpValid = true;
            g_lastTouchUpEvent = touchEvent;
        }
    }
}

static bool isPageChangedRecently(AppContext *appContext, uint32_t timeMs) {
    if (!appContext) {
        return false;
    }
    // a page swipe can slide the pages for long
    return appContext->arePagesSliding() ||
        // also true if the page has changed after the touch has started
        int32_t(timeMs - appContext->getShowPageTime()) < CONF_GUI_IGNORE_TOUCH_AFTER_PAGE_CHANGE_MS;
}

static bool isAccidentalTouchDown(const Event &touchEvent, AppContext *touchedAppContext) {
    if (CONF_GUI_IGNORE_TOUCH_AFTER_PAGE_CHANGE_MS == 0) {
        return false;
    }

    // touch down sent again after the page touched outside is closed
    if (g_touchDownResent) {
        return false;
    }

    if (!g_lastTouchUpValid || int32_t(touchEvent.time - g_lastTouchUpEvent.time) >= CONF_GUI_IGNORE_TOUCH_AFTER_PAGE_CHANGE_MS) {
        return false;
    }

    if (CONF_GUI_IGNORE_TOUCH_AFTER_PAGE_CHANGE_RADIUS > 0) {
        int dx = touchEvent.x - g_lastTouchUpEvent.x;
        int dy = touchEvent.y - g_lastTouchUpEvent.y;
        if (dx * dx + dy * dy > CONF_GUI_IGNORE_TOUCH_AFTER_PAGE_CHANGE_RADIUS * CONF_GUI_IGNORE_TOUCH_AFTER_PAGE_CHANGE_RADIUS) {
            return false;
        }
    }

    return isPageChangedRecently(getRootAppContext(), touchEvent.time) || isPageChangedRecently(touchedAppContext, touchEvent.time);
}

// A list (or a page swipe) can take over the touch from the widget pressed at
// touch down only if that widget has not done anything yet that can't be
// undone.
static bool canTouchScrollCapture(bool atTouchDown) {
    if (g_longTouchGenerated) {
        return false;
    }

    if (g_onTouchFunction == onPageTouch) {
        return true;
    }

    if (g_onTouchFunction == onWidgetDefaultTouch) {
        // at touch down the widget hasn't received the event yet
        if (!atTouchDown && (g_touchActionExecutedAtDown || g_touchActionExecuted)) {
            return false;
        }

        // widget is gone if the action executed at touch down changed the page
        return (bool)g_foundWidgetAtDown;
    }

    if (g_onTouchFunction == onWidgetTouch) {
        if (!g_foundWidgetAtDown) {
            return false;
        }

        auto touchKind = getFoundWidgetTouchKind();

        // acts only at touch up (switch, drop down list, checkbox, ...)
        if (touchKind == WIDGET_TOUCH_KIND_CLICK) {
            return true;
        }

        // acts at touch down (up/down): until it has got touch down
        if (touchKind == WIDGET_TOUCH_KIND_PRESS) {
            return atTouchDown || g_touchDownPending;
        }
    }

    // widgets that follow the finger (slider, scroll bar, ...) keep the touch
    return false;
}

static void captureTouchScroll() {
    g_touchScrollCaptured = true;

    // cancel the press of the widget found at touch down
    g_activeWidget = 0;
    g_touchActionExecuted = true;

    g_foundWidgetAtDown = getTouchScrollList();
    g_onTouchFunction = touchScrollOnTouch;
}

static void capturePageSwipe() {
    g_pageSwipeCaptured = true;

    // cancel the press of the widget found at touch down
    g_activeWidget = 0;
    g_touchActionExecuted = true;

    // the list under the finger doesn't scroll
    touchScrollEnd();

    // the pages change under the swipe
    g_foundWidgetAtDown = 0;
    g_onTouchFunction = pageSwipeOnTouch;
}

static void sendPendingTouchDown() {
    g_touchDownPending = false;
    if (g_onTouchFunction) {
        Event event = g_pendingTouchDownEvent;
        event.type = EVENT_TYPE_TOUCH_DOWN;
        g_onTouchFunction(g_foundWidgetAtDown, event);
    }
}

// no widget gets the rest of the touch
static void ignoreTouch() {
    g_touchIgnored = true;
    g_foundWidgetAtDown = 0;
    g_onTouchFunction = nullptr;
    g_activeWidget = 0;
    g_touchDownPending = false;
    g_touchScrollCaptured = false;
}

static void processTouchEvent(EventType type, Event &touchEvent) {
    if (type != EVENT_TYPE_TOUCH_DOWN && g_touchIgnored) {
        if (type == EVENT_TYPE_TOUCH_UP) {
            g_slidingTouchDownPending = false;
        }
        return;
    }

    if (type == EVENT_TYPE_TOUCH_DOWN) {
        g_pageSwipeCaptured = false;

        AppContext *slidingAppContext = getSlidingAppContext(touchEvent.x, touchEvent.y);
        if (slidingAppContext) {
            // The widgets are not where they are seen. Nobody has to wait for
            // the end of the slide: the pages are at their place at once, the
            // touch is for the page that is seen there in the next frame.
            ignoreTouch();
            if (!isAccidentalTouchDown(touchEvent, slidingAppContext)) {
                pageSwipeFinish(slidingAppContext);
                slidingAppContext->finishPageTransition();
                g_slidingTouchDownPending = true;
                g_slidingTouchDownEvent = touchEvent;
            }
            return;
        }

        pageSwipeBegin(touchEvent);
        g_foundWidgetAtDown = findWidget(touchEvent.x, touchEvent.y);
        g_pressRect = getFoundWidgetTouchRect();
        g_pressInside = true;

        g_touchIgnored = isPageTouchedOutside() || isAccidentalTouchDown(touchEvent, g_foundWidgetAtDown.appContext);
        if (g_touchIgnored) {
            ignoreTouch();
            return;
        }

        g_onTouchFunction = getWidgetTouchFunction(g_foundWidgetAtDown);
        if (!g_onTouchFunction) {
            g_onTouchFunction = onPageTouch;
        }

        // widget hasn't received this touch yet
        g_touchActionExecuted = false;
        g_touchActionExecutedAtDown = false;
        g_touchDownPending = false;

        g_touchScrollCaptured = false;
        bool canCapture = canTouchScrollCapture(true);
        if (touchScrollBegin(canCapture ? getFoundWidgetScrollLists() : ScrollLists(), touchEvent)) {
            // touch stopped the moving list, it doesn't go to the widget under the finger
            captureTouchScroll();
            return;
        }

        bool pageSwipePending = canCapture && pageSwipeCanStart(g_foundWidgetAtDown);

        if (isTouchScrollPending() || pageSwipePending) {
            // postpone touch down, the list or the page swipe can still take
            // over the touch
            g_touchDownPending = true;
            g_pendingTouchDownEvent = touchEvent;
            g_pendingTouchDownTimeMs = millis();
            return;
        }
    } else if (type == EVENT_TYPE_TOUCH_MOVE) {
        bool captured = false;
        if (!g_touchScrollCaptured && !g_pageSwipeCaptured && canTouchScrollCapture(false)) {
            // the page swipe first: it leaves the touch to a list that can
            // scroll the way the finger moves
            if (pageSwipeShouldCapture(g_foundWidgetAtDown, touchEvent)) {
                capturePageSwipe();
                captured = true;
            } else if (touchScrollShouldCapture(touchEvent)) {
                captureTouchScroll();
                captured = true;
            }
        }
        if (captured) {
            // widget never gets the postponed touch down
            g_touchDownPending = false;
        } else if (
            g_touchDownPending &&
            (
                (!isTouchScrollPending() && !isPageSwipePending()) ||
                int32_t(millis() - g_pendingTouchDownTimeMs) >= CONF_GUI_TOUCH_SCROLL_TOUCH_DOWN_DELAY_MS
            )
        ) {
            sendPendingTouchDown();
        }
    } else if (type == EVENT_TYPE_TOUCH_UP) {
        if (g_touchDownPending) {
            // tap: widget gets touch down now and touch up in the next GUI tick
            sendPendingTouchDown();
            g_touchUpPending = true;
            g_pendingTouchUpEvent = touchEvent;
            return;
        }
        g_activeWidget = 0;
        if (!g_touchScrollCaptured) {
            touchScrollEnd();
        }
    }

    if (g_touchDownPending) {
        // nothing is sent to the widget before touch down
        return;
    }

    if (g_onTouchFunction) {
        Event event = touchEvent;
        event.type = type;
        g_onTouchFunction(g_foundWidgetAtDown, event);
    }
}

void processPostponedTouchEvents() {
    if (g_slidingTouchDownPending) {
        g_slidingTouchDownPending = false;
        processTouchEvent(EVENT_TYPE_TOUCH_DOWN, g_slidingTouchDownEvent);
    }

    // before the touch up of a tap that closed the page, so the widget below
    // gets it
    if (g_closedPageTouchDownPending) {
        g_closedPageTouchDownPending = false;
        auto widgetCursor = findWidget(g_closedPageTouchDownEvent.x, g_closedPageTouchDownEvent.y, false);
        if (widgetCursor.widget) {
            auto action = getWidgetAction(widgetCursor);
            if (action != EEZ_ACTION_ID_NONE && g_closedPageAppContext->canExecuteActionWhenTouchedOutsideOfActivePage(g_closedPageId, action)) {
                g_touchDownResent = true;
                processTouchEvent(EVENT_TYPE_TOUCH_DOWN, g_closedPageTouchDownEvent);
                g_touchDownResent = false;
            }
        }
    }

    if (g_touchUpPending) {
        g_touchUpPending = false;
        processTouchEvent(EVENT_TYPE_TOUCH_UP, g_pendingTouchUpEvent);
    }
}

void sendTouchDownBelowClosedPage(AppContext *appContext, int closedPageId, const Event &touchEvent) {
    g_closedPageTouchDownPending = true;
    g_closedPageTouchDownEvent = touchEvent;
    g_closedPageAppContext = appContext;
    g_closedPageId = closedPageId;
}

void postTouchEvent(const Event &touchEvent) {
    if (g_numPostedTouchEvents == MAX_POSTED_TOUCH_EVENTS) {
        // no room: the older events are processed now, in their order
        processPostedTouchEvents();
    }
    g_postedTouchEvents[g_numPostedTouchEvents++] = touchEvent;
}

void processPostedTouchEvents() {
    // one at a time from the front: an event posted while one is processed
    // comes after it
    while (g_numPostedTouchEvents > 0) {
        Event touchEvent = g_postedTouchEvents[0];
        g_numPostedTouchEvents--;
        for (int i = 0; i < g_numPostedTouchEvents; i++) {
            g_postedTouchEvents[i] = g_postedTouchEvents[i + 1];
        }
        processTouchEvent(touchEvent);
    }
}

OnTouchFunctionType getWidgetTouchFunction(const WidgetCursor &widgetCursor) {
    if (widgetCursor) {
        // isWidgetActionEnabled is called once (it can read the enabled data of a button)
        if (getWidgetAction(widgetCursor)) {
            if (!widgetCursor.appContext->isWidgetActionEnabled(widgetCursor)) {
                return nullptr;
            }

            if (widgetCursor.currentState->hasOnTouch()) {
                return onWidgetTouch;
            }

            return onWidgetDefaultTouch;
        }

        if (widgetCursor.currentState->hasOnTouch()) {
			return onWidgetTouch;
		}

        // without an action: enabled only by an app context that overrides it
        if (widgetCursor.appContext->isWidgetActionEnabled(widgetCursor)) {
            return onWidgetDefaultTouch;
        }

        return g_hooks.getWidgetTouchFunction(widgetCursor);
    }

    return nullptr;
}

static void onPageTouch(const WidgetCursor &foundWidget, Event &touchEvent) {
	if (foundWidget.appContext) {
		foundWidget.appContext->onPageTouch(foundWidget, touchEvent);
	} else {
		getRootAppContext()->onPageTouch(foundWidget, touchEvent);
	}
}

// the touch point is in the touch detection rectangle of the widget found at
// touch down, with the press cancel margin
static bool isInsidePressRect(const Event &touchEvent) {
    if (g_pressRect.w == 0) {
        return true;
    }
    return
        touchEvent.x >= g_pressRect.x - CONF_GUI_PRESS_CANCEL_MARGIN &&
        touchEvent.x < g_pressRect.x + g_pressRect.w + CONF_GUI_PRESS_CANCEL_MARGIN &&
        touchEvent.y >= g_pressRect.y - CONF_GUI_PRESS_CANCEL_MARGIN &&
        touchEvent.y < g_pressRect.y + g_pressRect.h + CONF_GUI_PRESS_CANCEL_MARGIN;
}

static void onWidgetDefaultTouch(const WidgetCursor &widgetCursor, Event &touchEvent) {
    if (!widgetCursor.widget) {
        return;
    }

    auto action = getWidgetAction(widgetCursor);

    // press cancel: outside, the widget isn't pressed and gets no action
    // (an action executed at touch down stays executed)
    if (touchEvent.type == EVENT_TYPE_TOUCH_MOVE || touchEvent.type == EVENT_TYPE_TOUCH_UP) {
        bool inside = isInsidePressRect(touchEvent);
        if (inside != g_pressInside) {
            g_pressInside = inside;
            bool shownPressed = !g_touchActionExecutedAtDown || widgetCursor.appContext->isAutoRepeatAction(action);
            if (touchEvent.type == EVENT_TYPE_TOUCH_MOVE && shownPressed) {
                g_activeWidget = inside ? widgetCursor : WidgetCursor();
            }
        }
    }

    if (touchEvent.type == EVENT_TYPE_TOUCH_DOWN) {
        g_touchActionExecuted = false;
        g_touchActionExecutedAtDown = false;

        if (widgetCursor.appContext->testExecuteActionOnTouchDown(action)) {
            executeAction(widgetCursor, action);
            g_touchActionExecutedAtDown = true;
            if (widgetCursor.appContext->isAutoRepeatAction(action)) {
                g_activeWidget = widgetCursor;
            }
        } else {
            g_activeWidget = widgetCursor;
        }
    } else if (touchEvent.type == EVENT_TYPE_AUTO_REPEAT) {
        if (g_pressInside && widgetCursor.appContext->isWidgetActionEnabled(widgetCursor) && widgetCursor.appContext->isAutoRepeatAction(action)) {
            g_touchActionExecuted = true;
            executeAction(widgetCursor, action);
        }
    } else if (touchEvent.type == EVENT_TYPE_LONG_TOUCH) {
        if (!g_pressInside) {
            return;
        }
        g_touchActionExecuted = true;
        int action = widgetCursor.appContext->getLongTouchActionHook(widgetCursor);
        if (action != EEZ_ACTION_ID_NONE) {
            g_isLongTouch = true;
            executeAction(widgetCursor, action);
            g_isLongTouch = false;
        }
    } else if (touchEvent.type == EVENT_TYPE_TOUCH_UP) {
        if (!g_touchActionExecutedAtDown && g_pressInside) {
            if (!g_touchActionExecuted) {
                executeAction(widgetCursor, action);
            }
        }
    }
}

static void onWidgetTouch(const WidgetCursor &widgetCursor, Event &touchEvent) {
	if (!widgetCursor) {
        return;
    }

    auto touchKind = widgetCursor.currentState->getTouchKind();
    if (touchKind != WIDGET_TOUCH_KIND_DRAG && touchKind != WIDGET_TOUCH_KIND_PINCH) {
        // press cancel, as for the buttons: outside, the widget isn't pressed
        // and gets no touch up, auto repeat or long touch
        if (touchEvent.type == EVENT_TYPE_TOUCH_MOVE || touchEvent.type == EVENT_TYPE_TOUCH_UP) {
            bool inside = isInsidePressRect(touchEvent);
            if (inside != g_pressInside) {
                g_pressInside = inside;
                if (touchEvent.type == EVENT_TYPE_TOUCH_MOVE) {
                    g_activeWidget = inside ? widgetCursor : WidgetCursor();
                }
            }
        }

        if (
            !g_pressInside &&
            (
                touchEvent.type == EVENT_TYPE_TOUCH_UP ||
                touchEvent.type == EVENT_TYPE_AUTO_REPEAT ||
                touchEvent.type == EVENT_TYPE_LONG_TOUCH
            )
        ) {
            return;
        }
    }

    if (touchEvent.type == EVENT_TYPE_TOUCH_DOWN) {
        g_activeWidget = g_foundWidgetAtDown;
    }

    widgetCursor.currentState->onTouch(widgetCursor, touchEvent);
}


////////////////////////////////////////////////////////////////////////////////

WidgetCursor &getFoundWidgetAtDown() {
    return g_foundWidgetAtDown;
}

void setFoundWidgetAtDown(WidgetCursor &widgetCursor) {
    g_foundWidgetAtDown = widgetCursor;
}

void clearFoundWidgetAtDown() {
    g_foundWidgetAtDown = 0;
}

} // namespace gui
} // namespace eez

#endif // EEZ_OPTION_GUI
