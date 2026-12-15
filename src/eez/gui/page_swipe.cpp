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
// the screens to the end (or back, if it moves against the swipe)
static const float PAGE_SWIPE_MIN_FLING_VELOCITY = 0.3f;

// the velocity is measured from the finger movement within this time before
// lift off
static const uint32_t PAGE_SWIPE_VELOCITY_WINDOW_MS = 100;

// After the finger is lifted the screens move to the end (or back) along a
// cubic Hermite curve that starts with the finger velocity and ends with zero
// velocity, as a list after a flick (scrolling.cpp). Durations are in ms.
static const float PAGE_SWIPE_MIN_SETTLE_DURATION = 120.0f;
static const float PAGE_SWIPE_MAX_SETTLE_DURATION = 300.0f;
// without a flick: ms for each px left to move, added to the min. duration
static const float PAGE_SWIPE_SETTLE_DURATION_PER_PX = 0.5f;

// The finger is taken as lifted when no touch event comes for this long while
// the screens follow it (a held finger sends its position all the time), so
// the screens don't stay between the pages if the touch up is lost.
static const uint32_t PAGE_SWIPE_TOUCH_TIMEOUT_MS = 1000;

static const int PAGE_SWIPE_MAX_SAMPLES = 16;

enum PageSwipePhase {
    PAGE_SWIPE_IDLE,
    PAGE_SWIPE_STARTING, // took over the touch, the pages are changed in the next frame
    PAGE_SWIPE_DRAGGING, // the screens follow the finger
    PAGE_SWIPE_SETTLING  // the finger is lifted, the screens move to the end or back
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
    // the app context takes a swipe from where the touch started, in some
    // direction (pageSwipeCanStart)
    bool canStart;
    int touchDownX;
    int touchDownY;
    PageSwipeSample samples[PAGE_SWIPE_MAX_SAMPLES];
    int numSamples;

    AppContext *appContext;
    SwipeDirection direction;
    bool vertical;
    int sign;               // of the finger movement along the axis: 1 down or right
    int touchStart;         // along the axis, where the swipe took over the touch
    int touchPosition;      // along the axis, where the finger is
    uint32_t touchTime;     // of the last touch event

    // STARTING: the frame without the pressed widget is drawn, and the finger
    // was lifted before the pages are changed (with this velocity)
    bool frameDrawn;
    bool released;
    float releaseVelocity;

    // onPageSwipe hid the active page (AppContext::setActivePageHidden)
    bool activePageHidden;

    // animatePageSwipe: only the screens move, the pages were changed by its
    // caller and no swipe function of the app context is called
    bool animationOnly;

    int extent;             // px the screens move from the start to the end
    float offset;           // px the screens moved: 0 .. extent
    uint32_t animationId;

    uint32_t settleStartTime;
    float settleStart;
    float settleTarget;
    float settleDuration;
    float settleVelocity;   // initial velocity in px per settle duration
    // the settle time starts when the first frame of the screens is drawn
    bool settlePending;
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

bool pageSwipeBegin(const Event &touchEvent) {
    auto &ps = g_pageSwipe;

    ps.armed = false;
    ps.canStart = false;

    if (ps.phase == PAGE_SWIPE_STARTING) {
        // the touch up was lost before anything was changed
        ps.phase = PAGE_SWIPE_IDLE;
    }

    if (isPageSwipeActive()) {
        // The screens of the app context still move, its widgets are not
        // where they are seen: a touch of them is ignored. A touch outside of
        // it (the app context around it, e.g. the front panel of a simulator
        // around the display) is not, and it doesn't become a swipe.
        const Rect &rect = ps.appContext->rect;
        return
            touchEvent.x < rect.x || touchEvent.x >= rect.x + rect.w ||
            touchEvent.y < rect.y || touchEvent.y >= rect.y + rect.h;
    }

    ps.armed = true;
    ps.touchDownX = touchEvent.x;
    ps.touchDownY = touchEvent.y;
    ps.numSamples = 0;
    addSample(touchEvent);

    return true;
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
        if (appContext->canPageSwipe(direction, foundWidget, ps.touchDownX, ps.touchDownY)) {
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

    SwipeDirection direction = vertical ?
        (sign > 0 ? SWIPE_DIRECTION_DOWN : SWIPE_DIRECTION_UP) :
        (sign > 0 ? SWIPE_DIRECTION_RIGHT : SWIPE_DIRECTION_LEFT);

    AppContext *appContext = getSwipeAppContext(foundWidget);
    if (!appContext->canPageSwipe(direction, foundWidget, ps.touchDownX, ps.touchDownY)) {
        return false;
    }

    ps.appContext = appContext;
    ps.direction = direction;
    ps.vertical = vertical;
    ps.sign = sign;
    // the screens start to move from here, not from the touch down position:
    // they don't jump by the threshold
    ps.touchStart = vertical ? touchEvent.y : touchEvent.x;
    ps.touchPosition = ps.touchStart;
    ps.touchTime = touchEvent.time;
    ps.frameDrawn = false;
    ps.released = false;
    ps.animationOnly = false;
    ps.phase = PAGE_SWIPE_STARTING;

    return true;
}

bool isPageSwipeActive() {
    return g_pageSwipe.phase != PAGE_SWIPE_IDLE;
}

#if EEZ_OPTION_GUI_ANIMATIONS

// the animation of the swipe is still the animation in progress
static bool isAnimationActive() {
    return display::getActiveAnimationId() == g_pageSwipe.animationId;
}

static void setOffset(float offset, bool ending) {
    auto &ps = g_pageSwipe;
    ps.offset = offset;
    // In whole pixels, so both screens are drawn moved by the same number of
    // pixels. Never at the end, where the animation would be finished: the
    // swipe finishes it (finish).
    float pixels = roundf(offset);
    if (pixels > ps.extent - 1) {
        pixels = ps.extent - 1.0f;
    }
    display::setAnimationPosition(pixels / ps.extent, ending);
}

// the screens are where the finger is
static void setDragOffset() {
    auto &ps = g_pageSwipe;
    float offset = 1.0f * ps.sign * (ps.touchPosition - ps.touchStart);
    if (offset < 0) {
        offset = 0;
    } else if (offset > ps.extent - 1) {
        // the finger doesn't finish the swipe before it is lifted
        offset = ps.extent - 1.0f;
    }
    setOffset(offset, false);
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
    // cubic: the screens would overshoot the target.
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
    ps.settlePending = false;
    ps.phase = PAGE_SWIPE_SETTLING;
}

// The animation of the swipe (direction, vertical and sign are set): the screen
// as it is on the display moves out the way the finger moves and the screen
// with the pages as they are now comes in behind it. false: the app context
// is too small for it.
static bool startAnimation() {
    auto &ps = g_pageSwipe;

    Rect rect = { 0, 0, ps.appContext->rect.w, ps.appContext->rect.h };

    ps.extent = ps.vertical ? rect.h : rect.w;
    if (ps.extent < 2) {
        return false;
    }

    // where the old screen goes to and where the new one comes from
    Rect rectOut = rect;
    Rect rectIn = rect;
    if (ps.vertical) {
        rectOut.y = (int16_t)(ps.sign * rect.h);
        rectIn.y = (int16_t)(-ps.sign * rect.h);
    } else {
        rectOut.x = (int16_t)(ps.sign * rect.w);
        rectIn.x = (int16_t)(-ps.sign * rect.w);
    }

    g_animRects[0] = { BUFFER_OLD, rect, rectOut, 0, OPACITY_SOLID, POSITION_TOP_LEFT };
    g_animRects[1] = { BUFFER_NEW, rectIn, rect, 0, OPACITY_SOLID, POSITION_TOP_LEFT };
    animateRects(ps.appContext, BUFFER_NEW, 2);
    // the screens are where the swipe puts them (setOffset)
    g_animationState.easingRects = remap;

    ps.animationId = display::getActiveAnimationId();

    return true;
}

#endif // EEZ_OPTION_GUI_ANIMATIONS

// the screens are at the end
static void finish() {
    auto &ps = g_pageSwipe;

    ps.phase = PAGE_SWIPE_IDLE;

    if (ps.animationOnly) {
        return;
    }

    ps.appContext->onPageSwipeFinished();
    // a hidden page that was not removed from the stack
    ps.appContext->setActivePageHidden(false);
}

// the pages are changed and the screens start to follow the finger
static void start() {
    auto &ps = g_pageSwipe;

    ps.phase = PAGE_SWIPE_IDLE;

    if (!ps.appContext->onPageSwipe(ps.direction, ps.touchDownX, ps.touchDownY)) {
        return;
    }

    ps.activePageHidden = ps.appContext->isActivePageHidden();

#if EEZ_OPTION_GUI_ANIMATIONS
    if (!startAnimation()) {
        finish();
        return;
    }

    // the screens are where the finger is
    ps.phase = PAGE_SWIPE_DRAGGING;
    setDragOffset();

    if (ps.released) {
        release(ps.releaseVelocity);
    }
#else
    finish();
#endif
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
    } else if (touchEvent.type == EVENT_TYPE_TOUCH_UP) {
        if (ps.phase == PAGE_SWIPE_STARTING) {
            ps.released = true;
            ps.releaseVelocity = getVelocity(touchEvent.time);
            return;
        }
    } else {
        return;
    }

#if EEZ_OPTION_GUI_ANIMATIONS
    if (ps.phase == PAGE_SWIPE_DRAGGING && isAnimationActive()) {
        if (touchEvent.type == EVENT_TYPE_TOUCH_MOVE) {
            setDragOffset();
        } else {
            release(getVelocity(touchEvent.time));
        }
    }
#endif
}

void animatePageSwipe(AppContext *appContext, SwipeDirection direction) {
    auto &ps = g_pageSwipe;

    // The pages were changed under a swipe in progress: it is over, as when a
    // page is shown under it (pageSwipeTick). The touch in progress doesn't
    // become a swipe: the pages are not the ones it started on.
    if (ps.phase != PAGE_SWIPE_IDLE) {
        ps.phase = PAGE_SWIPE_IDLE;
        ps.appContext->setActivePageHidden(false);
    }
    ps.armed = false;

#if EEZ_OPTION_GUI_ANIMATIONS
    if (g_hooks.getDefaultAnimationDuration() <= 0) {
        // the application has its animations off
        return;
    }

    ps.appContext = appContext;
    ps.direction = direction;
    ps.vertical = direction == SWIPE_DIRECTION_UP || direction == SWIPE_DIRECTION_DOWN;
    ps.sign = direction == SWIPE_DIRECTION_DOWN || direction == SWIPE_DIRECTION_RIGHT ? 1 : -1;
    ps.activePageHidden = false;
    ps.animationOnly = true;

    if (!startAnimation()) {
        return;
    }

    setOffset(0, true);

    // the whole way as after a flick: ease-out cubic
    ps.settleStart = 0;
    ps.settleTarget = 1.0f * ps.extent;
    ps.settleDuration = PAGE_SWIPE_MAX_SETTLE_DURATION;
    ps.settleVelocity = 3.0f * ps.extent;
    ps.settlePending = true;
    ps.phase = PAGE_SWIPE_SETTLING;
#endif
}

void pageSwipeTick() {
    auto &ps = g_pageSwipe;

    if (ps.phase == PAGE_SWIPE_IDLE) {
        return;
    }

    if (ps.phase == PAGE_SWIPE_STARTING) {
        if (!ps.frameDrawn) {
            // the frame drawn now shows the widget found at touch down
            // released: the screen that moves with the finger
            ps.frameDrawn = true;
            return;
        }
        start();
        if (ps.phase != PAGE_SWIPE_SETTLING) {
            return;
        }
    }

#if EEZ_OPTION_GUI_ANIMATIONS
    if (!isAnimationActive() || (ps.activePageHidden && !ps.appContext->isActivePageHidden())) {
        // Another animation took its place (or the display is off), or a
        // page was shown while the active page was hidden: the swipe is over
        // and the pages stay as they are, a page still hidden is shown again.
        ps.phase = PAGE_SWIPE_IDLE;
        if (isAnimationActive()) {
            display::cancelAnimation();
        }
        ps.appContext->setActivePageHidden(false);
        return;
    }

    if (ps.phase == PAGE_SWIPE_DRAGGING) {
        if (int32_t(millis() - ps.touchTime) < (int32_t)PAGE_SWIPE_TOUCH_TIMEOUT_MS) {
            return;
        }
        // the touch up is lost
        release(0);
    }

    if (ps.settlePending) {
        // the screens start to move when their first frame, where they are at
        // the start, is drawn: it can take long to draw the new pages for the
        // first time
        uint32_t time = display::getAnimationFirstFrameTime();
        if (time == 0) {
            return;
        }
        ps.settleStartTime = time;
        ps.settlePending = false;
    }

    float t = ps.settleDuration > 0 ? (float)(uint32_t)(millis() - ps.settleStartTime) / ps.settleDuration : 1.0f;
    if (t < 1.0f) {
        // cubic Hermite with start velocity settleVelocity and end velocity 0
        float t2 = t * t;
        float t3 = t2 * t;
        float h10 = t3 - 2.0f * t2 + t;
        float h01 = 3.0f * t2 - 2.0f * t3;
        setOffset(ps.settleStart + ps.settleVelocity * h10 + (ps.settleTarget - ps.settleStart) * h01, true);
        return;
    }

    if (ps.settleTarget > 0) {
        finish();
        if (isAnimationActive()) {
            // this display update finishes the animation
            display::setAnimationPosition(1.0f, true);
        } else {
            // The pages changed in onPageSwipeFinished started an animation
            // of their own: the screens are at its end already, this display
            // update draws the pages as they are.
            display::cancelAnimation();
        }
    } else {
        ps.phase = PAGE_SWIPE_IDLE;

        ps.appContext->setActivePageHidden(false);
        ps.appContext->onPageSwipeCanceled();
        // also an animation of the pages changed back: this display update
        // draws them as they are
        display::cancelAnimation();
    }
#endif
}

} // namespace gui
} // namespace eez

#endif // EEZ_OPTION_GUI
