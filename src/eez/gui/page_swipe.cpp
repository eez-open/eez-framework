/*
 * eez-framework
 *
 * MIT License
 * Copyright 2026 Envox d.o.o.
 * Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the “Software”), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:
 * The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.
 * THE SOFTWARE IS PROVIDED “AS IS”, WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
 */

#include <eez/conf-internal.h>

#if EEZ_OPTION_GUI

#include <math.h>
#include <stdlib.h>

#include <eez/core/os.h>
#include <eez/core/util.h>

#include <eez/gui/gui.h>
#include <eez/gui/scrolling.h>

namespace eez {
namespace gui {

// px/ms: a finger lifted while it moves faster than this is a flick, it sends
// the pages to the end (or back, if it moves against the swipe)
static const float PAGE_SWIPE_MIN_FLING_VELOCITY = 0.3f;

// the velocity is measured from the finger movement within this time before
// lift off
static const uint32_t PAGE_SWIPE_VELOCITY_WINDOW_MS = 100;

// After the finger is lifted the pages move to the end (or back) along a
// cubic Hermite curve that starts with the finger velocity and ends with zero
// velocity, as a list after a flick (scrolling.cpp). Durations are in ms.
static const float PAGE_SWIPE_MIN_SETTLE_DURATION = 120.0f;
static const float PAGE_SWIPE_MAX_SETTLE_DURATION = 300.0f;
// without a flick: ms for each px left to move, added to the min. duration
static const float PAGE_SWIPE_SETTLE_DURATION_PER_PX = 0.5f;

// The finger is taken as lifted when no touch event comes for this long while
// the pages follow it (a held finger sends its position all the time), so they
// don't stay half of the way if the touch up is lost.
static const uint32_t PAGE_SWIPE_TOUCH_TIMEOUT_MS = 1000;

static const int PAGE_SWIPE_MAX_SAMPLES = 16;

enum PageSwipePhase {
    PAGE_SWIPE_IDLE,
    PAGE_SWIPE_STARTING, // took over the touch, the stack is shown in the next frame
    PAGE_SWIPE_DRAGGING, // the pages follow the finger
    PAGE_SWIPE_SETTLING  // the finger is lifted, the pages move to the end or back
};

struct PageSwipeSample {
    uint32_t time;
    int x;
    int y;
};

struct PageSwipe {
    PageSwipePhase phase;

    // the touch: it can still become a swipe, where it started and how it
    // moved
    bool armed;
    // a swipe can start where the touch started, in some direction
    // (pageSwipeCanStart)
    bool canStart;
    int touchDownX;
    int touchDownY;
    PageSwipeSample samples[PAGE_SWIPE_MAX_SAMPLES];
    int numSamples;

    AppContext *appContext;
    PageStack *stack;       // shown by the swipe
    SwipeDirection direction;
    bool vertical;
    int sign;               // of the finger movement along the axis: 1 down or right
    int touchStart;         // along the axis, where the swipe took over the touch
    int touchPosition;      // along the axis, where the finger is
    uint32_t touchTime;     // of the last touch event

    // STARTING: the frame without the pressed widget is drawn, and the finger
    // was lifted before the stack is shown (with this velocity)
    bool frameDrawn;
    bool released;
    float releaseVelocity;

    int extent;             // px the pages move from the start to the end
    float offset;           // px the pages moved: 0 .. extent

    uint32_t settleStartTime;
    float settleStart;
    float settleTarget;
    float settleDuration;
    float settleVelocity;   // initial velocity in px per settle duration
};

static PageSwipe g_pageSwipe;

static void addSample(const Event &touchEvent) {
    auto &ps = g_pageSwipe;
    if (ps.numSamples > 0 && ps.samples[ps.numSamples - 1].x == touchEvent.x && ps.samples[ps.numSamples - 1].y == touchEvent.y) {
        // A touch move event with unchanged position is resent periodically
        // while the finger is held still, keep the time when the finger
        // stopped.
        return;
    }
    if (ps.numSamples == PAGE_SWIPE_MAX_SAMPLES) {
        for (int i = 1; i < PAGE_SWIPE_MAX_SAMPLES; i++) {
            ps.samples[i - 1] = ps.samples[i];
        }
        ps.numSamples--;
    }
    ps.samples[ps.numSamples].time = touchEvent.time;
    ps.samples[ps.numSamples].x = touchEvent.x;
    ps.samples[ps.numSamples].y = touchEvent.y;
    ps.numSamples++;
}

// px/ms in the direction of the swipe (negative: the finger moves back)
static float getVelocity(uint32_t liftOffTime) {
    auto &ps = g_pageSwipe;

    if (ps.numSamples < 2) {
        return 0;
    }

    auto &last = ps.samples[ps.numSamples - 1];
    if (int32_t(liftOffTime - last.time) > (int32_t)PAGE_SWIPE_VELOCITY_WINDOW_MS) {
        // the finger was held still before lift off
        return 0;
    }

    int first = ps.numSamples - 1;
    while (first > 0 && int32_t(last.time - ps.samples[first - 1].time) <= (int32_t)PAGE_SWIPE_VELOCITY_WINDOW_MS) {
        first--;
    }

    int32_t dt = int32_t(last.time - ps.samples[first].time);
    if (dt <= 0) {
        return 0;
    }

    int distance = ps.vertical ? last.y - ps.samples[first].y : last.x - ps.samples[first].x;
    return 1.0f * ps.sign * distance / dt;
}

void pageSwipeBegin(const Event &touchEvent) {
    auto &ps = g_pageSwipe;

    if (ps.phase == PAGE_SWIPE_STARTING) {
        // the touch up was lost before the stack was shown
        ps.phase = PAGE_SWIPE_IDLE;
    }

    // a touch outside of the pages that still move (e.g. of the front panel of a
    // simulator around the display) doesn't become another swipe
    ps.armed = !isPageSwipeActive();
    ps.canStart = false;
    ps.touchDownX = touchEvent.x;
    ps.touchDownY = touchEvent.y;
    if (ps.armed) {
        ps.numSamples = 0;
        addSample(touchEvent);
    }
}

static AppContext *getSwipeAppContext(const WidgetCursor &foundWidget) {
    return foundWidget.appContext ? foundWidget.appContext : getRootAppContext();
}

bool pageSwipeCanStart(const WidgetCursor &foundWidget) {
    auto &ps = g_pageSwipe;

    ps.canStart = false;

    if (!ps.armed) {
        return false;
    }

    static const SwipeDirection directions[] = {
        SWIPE_DIRECTION_LEFT, SWIPE_DIRECTION_RIGHT, SWIPE_DIRECTION_UP, SWIPE_DIRECTION_DOWN
    };
    AppContext *appContext = getSwipeAppContext(foundWidget);
    for (SwipeDirection direction : directions) {
        if (appContext->getPageSwipeStack(direction, foundWidget, ps.touchDownX, ps.touchDownY)) {
            ps.canStart = true;
            break;
        }
    }

    return ps.canStart;
}

bool isPageSwipePending() {
    return g_pageSwipe.armed && g_pageSwipe.canStart;
}

bool pageSwipeShouldCapture(const WidgetCursor &foundWidget, const Event &touchEvent) {
    auto &ps = g_pageSwipe;

    if (!ps.armed) {
        return false;
    }

    addSample(touchEvent);

    int dx = touchEvent.x - ps.touchDownX;
    int dy = touchEvent.y - ps.touchDownY;

    if (abs(dx) < TOUCH_SCROLL_DRAG_THRESHOLD && abs(dy) < TOUCH_SCROLL_DRAG_THRESHOLD) {
        return false;
    }

    // the direction is taken once, where the finger passes the threshold
    ps.armed = false;

    bool vertical = abs(dy) > abs(dx);
    int sign = (vertical ? dy : dx) > 0 ? 1 : -1;

    // the list under the finger scrolls that way (the finger moves its items
    // up or left toward the end of the list): the touch is its
    if (canTouchScroll(vertical, sign < 0)) {
        return false;
    }

    // a finger that moved more than about 27 degrees off the axis (a tap or
    // a press that slid aside) doesn't start a swipe
    int along = vertical ? abs(dy) : abs(dx);
    int across = vertical ? abs(dx) : abs(dy);
    if (2 * across > along) {
        return false;
    }

    SwipeDirection direction = vertical ?
        (sign > 0 ? SWIPE_DIRECTION_DOWN : SWIPE_DIRECTION_UP) :
        (sign > 0 ? SWIPE_DIRECTION_RIGHT : SWIPE_DIRECTION_LEFT);

    AppContext *appContext = getSwipeAppContext(foundWidget);
    PageStack *stack = appContext->getPageSwipeStack(direction, foundWidget, ps.touchDownX, ps.touchDownY);
    if (!stack) {
        return false;
    }

    ps.appContext = appContext;
    ps.stack = stack;
    ps.direction = direction;
    ps.vertical = vertical;
    ps.sign = sign;
    // the pages start to move from here, not from the touch down position:
    // they don't jump by the threshold
    ps.touchStart = vertical ? touchEvent.y : touchEvent.x;
    ps.touchPosition = ps.touchStart;
    ps.touchTime = touchEvent.time;
    ps.frameDrawn = false;
    ps.released = false;
    ps.phase = PAGE_SWIPE_STARTING;

    return true;
}

bool isPageSwipeActive() {
    return g_pageSwipe.phase != PAGE_SWIPE_IDLE;
}

static void setOffset(float offset) {
    auto &ps = g_pageSwipe;
    ps.offset = clamp(offset, 0.0f, 1.0f * ps.extent);
    ps.appContext->setPageTransitionPosition(ps.offset / ps.extent);
}

// the pages are where the finger is
static void setDragOffset() {
    auto &ps = g_pageSwipe;
    setOffset(1.0f * ps.sign * (ps.touchPosition - ps.touchStart));
}

// the finger is lifted with the velocity (px/ms in the direction of the swipe)
static void release(float velocity) {
    auto &ps = g_pageSwipe;

    bool finish;
    if (velocity >= PAGE_SWIPE_MIN_FLING_VELOCITY) {
        finish = true;
    } else if (velocity <= -PAGE_SWIPE_MIN_FLING_VELOCITY) {
        finish = false;
    } else {
        finish = 2 * ps.offset >= ps.extent;
    }

    float target = finish ? 1.0f * ps.extent : 0;
    float distance = target - ps.offset;

    float duration;
    if (fabsf(distance) < 0.5f || g_hooks.getDefaultAnimationDuration() <= 0) {
        // nowhere to move, or the application has its animations off
        duration = 0;
    } else if (fabsf(velocity) >= PAGE_SWIPE_MIN_FLING_VELOCITY) {
        // with the initial velocity 3 * distance / duration the curve is
        // ease-out cubic: the duration with which it continues with the
        // finger velocity
        duration = 3.0f * distance / velocity;
    } else {
        duration = PAGE_SWIPE_MIN_SETTLE_DURATION + PAGE_SWIPE_SETTLE_DURATION_PER_PX * fabsf(distance);
    }
    if (duration > 0) {
        duration = clamp(duration, PAGE_SWIPE_MIN_SETTLE_DURATION, PAGE_SWIPE_MAX_SETTLE_DURATION);
    }

    // It continues with the finger velocity, but not faster than ease-out
    // cubic: the pages would overshoot the target.
    float settleVelocity = velocity * duration;
    if (distance * settleVelocity <= 0) {
        settleVelocity = 0;
    } else if (fabsf(settleVelocity) > 3.0f * fabsf(distance)) {
        settleVelocity = 3.0f * distance;
    }

    ps.settleStartTime = millis();
    ps.settleStart = ps.offset;
    ps.settleTarget = target;
    ps.settleDuration = duration;
    ps.settleVelocity = settleVelocity;
    ps.phase = PAGE_SWIPE_SETTLING;
}

PageAnimation getSwipeAnimation(SwipeDirection direction) {
    static const PageAnimation ANIMATIONS[] = {
        PAGE_ANIMATION_SLIDE_LEFT,
        PAGE_ANIMATION_SLIDE_RIGHT,
        PAGE_ANIMATION_SLIDE_UP,
        PAGE_ANIMATION_SLIDE_DOWN
    };
    return ANIMATIONS[direction];
}

// the stack is shown and starts to follow the finger
static void start() {
    auto &ps = g_pageSwipe;

    ps.phase = PAGE_SWIPE_IDLE;

    ps.extent = ps.vertical ? ps.appContext->rect.h : ps.appContext->rect.w;

    if (!ps.appContext->showStackHeld(*ps.stack, getSwipeAnimation(ps.direction))) {
        return;
    }

    ps.phase = PAGE_SWIPE_DRAGGING;
    setDragOffset();

    if (ps.released) {
        release(ps.releaseVelocity);
    }
}

void pageSwipeOnTouch(const WidgetCursor &widgetCursor, Event &touchEvent) {
    auto &ps = g_pageSwipe;

    if (ps.phase != PAGE_SWIPE_STARTING && ps.phase != PAGE_SWIPE_DRAGGING) {
        return;
    }

    if (touchEvent.type == EVENT_TYPE_TOUCH_MOVE) {
        addSample(touchEvent);
        ps.touchPosition = ps.vertical ? touchEvent.y : touchEvent.x;
        ps.touchTime = touchEvent.time;
        if (ps.phase == PAGE_SWIPE_DRAGGING) {
            setDragOffset();
        }
    } else if (touchEvent.type == EVENT_TYPE_TOUCH_UP) {
        if (ps.phase == PAGE_SWIPE_STARTING) {
            ps.released = true;
            ps.releaseVelocity = getVelocity(touchEvent.time);
        } else {
            release(getVelocity(touchEvent.time));
        }
    }
}

// the pages are where they go
static void end() {
    auto &ps = g_pageSwipe;

    ps.phase = PAGE_SWIPE_IDLE;

    if (!ps.appContext->isPageTransitionHeld()) {
        // the pages were changed by something else (or the display is off): the
        // stack is at its place
        return;
    }

    if (ps.settleTarget > 0) {
        ps.appContext->finishPageTransition();
    } else {
        ps.appContext->cancelPageTransition();
    }
}

void pageSwipeFinish(AppContext *appContext) {
    auto &ps = g_pageSwipe;

    if (ps.appContext != appContext) {
        return;
    }

    if (ps.phase == PAGE_SWIPE_DRAGGING) {
        // another touch starts: the touch up is lost
        release(0);
    }

    if (ps.phase == PAGE_SWIPE_SETTLING) {
        end();
    }
}

void pageSwipeTick() {
    auto &ps = g_pageSwipe;

    if (ps.phase == PAGE_SWIPE_IDLE) {
        return;
    }

    if (ps.phase == PAGE_SWIPE_STARTING) {
        if (!ps.frameDrawn) {
            // the frame drawn now shows the widget found at touch down released
            ps.frameDrawn = true;
            return;
        }
        start();
        if (ps.phase != PAGE_SWIPE_SETTLING) {
            return;
        }
    }

    if (!ps.appContext->isPageTransitionHeld()) {
        end();
        return;
    }

    if (ps.phase == PAGE_SWIPE_DRAGGING) {
        if (int32_t(millis() - ps.touchTime) < (int32_t)PAGE_SWIPE_TOUCH_TIMEOUT_MS) {
            return;
        }
        // the touch up is lost
        release(0);
    }

    float t = ps.settleDuration > 0 ? (float)(uint32_t)(millis() - ps.settleStartTime) / ps.settleDuration : 1.0f;
    if (t < 1.0f) {
        // cubic Hermite with start velocity settleVelocity and end velocity 0
        float t2 = t * t;
        float t3 = t2 * t;
        float h10 = t3 - 2.0f * t2 + t;
        float h01 = 3.0f * t2 - 2.0f * t3;
        setOffset(ps.settleStart + ps.settleVelocity * h10 + (ps.settleTarget - ps.settleStart) * h01);
        return;
    }

    end();
}

} // namespace gui
} // namespace eez

#endif // EEZ_OPTION_GUI
