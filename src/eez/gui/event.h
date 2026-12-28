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

namespace eez {

namespace platform {
namespace touch {
struct TouchState;
}
}

namespace gui {

class AppContext;

enum EventType {
    EVENT_TYPE_TOUCH_NONE,
    EVENT_TYPE_TOUCH_DOWN,
    EVENT_TYPE_TOUCH_MOVE,
    EVENT_TYPE_TOUCH_UP,

    EVENT_TYPE_LONG_TOUCH,
    EVENT_TYPE_EXTRA_LONG_TOUCH,
    EVENT_TYPE_AUTO_REPEAT
};

struct Event {
    uint32_t time;
    EventType type;
    int x;
    int y;
    // as in platform::touch::TouchState
    uint8_t finger;
    bool isSecondPressed;
    int x2;
    int y2;
};

void onTouchEvent(const platform::touch::TouchState &state, Event &lastEvent);
void processTouchEvent(Event &event);
// Called once per GUI tick, sends touch events postponed until the next tick.
void processPostponedTouchEvents();
// A touch event read on the GUI thread (by touch::tick in the display update)
// is kept until processPostedTouchEvents, which guiTick calls right after the
// display update, so the next frame shows what the touch did.
void postTouchEvent(const Event &event);
void processPostedTouchEvents();
// The touch down that closed the page touched outside of it goes to the widget
// below the page if the app context allows the action of that widget
// (canExecuteActionWhenTouchedOutsideOfActivePage). It is sent in the next GUI
// tick, when the page below is drawn and its widgets can be found.
void sendTouchDownBelowClosedPage(AppContext *appContext, int closedPageId, const Event &touchEvent);

extern bool g_isLongTouch;

} // namespace gui
} // namespace eez
