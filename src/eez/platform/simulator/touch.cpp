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

#if defined(EEZ_PLATFORM_SIMULATOR) || defined(__EMSCRIPTEN__) || defined(EEZ_PLATFORM_CM5_RASPI)

#if EEZ_OPTION_GUI

#include <mutex>

#include <eez/platform/touch.h>

#include <eez/platform/simulator/events.h>

#include <eez/gui/gui.h>

#if OPTION_MOUSE
#include <eez/core/mouse.h>
#endif

#if defined(EEZ_PLATFORM_CM5_RASPI)
extern int g_last_touch_x;
extern int g_last_touch_y;
extern int g_last_touch_pressed;
#endif

using namespace eez::platform::simulator;

namespace eez {
namespace platform {
namespace touch {

#if defined(EEZ_PLATFORM_CM5_RASPI)
// the touch screen at the last read
static TouchState g_lastTouchScreenState;
#endif

// the injected touch (inject): the states not read yet, the state read last
// and if its release is not read yet
struct InjectedState {
    bool pressed;
    int x;
    int y;
};
static const int MAX_INJECTED_STATES = 16;
static std::mutex g_injectedMutex;
static InjectedState g_injectedStates[MAX_INJECTED_STATES];
static int g_injectedFirst;
static int g_numInjectedStates;
static InjectedState g_injected;
static bool g_injectedReleasePending;

void inject(bool pressed, int x, int y) {
    std::lock_guard<std::mutex> lock(g_injectedMutex);
    if (g_numInjectedStates > 0) {
        // the same pressed state as the last one not read: only the position
        // changes; when full, the last one is replaced, the last state stays
        InjectedState &last = g_injectedStates[(g_injectedFirst + g_numInjectedStates - 1) % MAX_INJECTED_STATES];
        if (last.pressed == pressed || g_numInjectedStates == MAX_INJECTED_STATES) {
            last = { pressed, x, y };
            return;
        }
    }
    g_injectedStates[(g_injectedFirst + g_numInjectedStates) % MAX_INJECTED_STATES] = { pressed, x, y };
    g_numInjectedStates++;
}

// the injected touch while it is pressed and its release, false otherwise
static bool readInjected(TouchState &touchState) {
    std::lock_guard<std::mutex> lock(g_injectedMutex);
    if (g_numInjectedStates > 0) {
        InjectedState state = g_injectedStates[g_injectedFirst];
        g_injectedFirst = (g_injectedFirst + 1) % MAX_INJECTED_STATES;
        g_numInjectedStates--;
        if (g_injected.pressed && !state.pressed) {
            g_injectedReleasePending = true;
        }
        g_injected = state;
    }

    if (!g_injected.pressed && !g_injectedReleasePending) {
        return false;
    }
    g_injectedReleasePending = false;
    touchState.isPressed = g_injected.pressed;
    touchState.x = g_injected.x;
    touchState.y = g_injected.y;
    return true;
}

void read(TouchState &state) {
    readEvents();

    state = {};

    using namespace eez::gui;

#if defined(EEZ_PLATFORM_CM5_RASPI)
    // the touch screen, else the mouse
    TouchState touchScreenState = {};
    readTouchScreen(touchScreenState);
    if (touchScreenState.isPressed) {
        g_lastTouchScreenState = touchScreenState;
        state = touchScreenState;
        return;
    }

    if (g_lastTouchScreenState.isPressed) {
        // the release is where the finger was lifted: the last pressed position
        g_lastTouchScreenState.isPressed = false;
        g_lastTouchScreenState.isSecondPressed = false;
        state = g_lastTouchScreenState;
        return;
    }
#endif

    // the injected touch, else the mouse
    if (readInjected(state)) {
        return;
    }

#if OPTION_MOUSE
    if (mouse::isMouseEnabled()) {
        mouse::onMouseEvent(g_mouseButton1IsPressed, g_mouseX, g_mouseY);
    }
    else {
#endif
        getTouch(state);
#if OPTION_MOUSE
	}
#endif
}

} // namespace touch
} // namespace platform

namespace gui {

void data_touch_raw_x(DataOperationEnum operation, const WidgetCursor &widgetCursor, Value &value) {
    if (operation == DATA_OPERATION_GET) {
#if defined(EEZ_PLATFORM_CM5_RASPI)
        value = g_last_touch_pressed ? g_last_touch_x : g_mouseX;
#else
        value = g_mouseX;
#endif
    }
}

void data_touch_raw_y(DataOperationEnum operation, const WidgetCursor &widgetCursor, Value &value) {
    if (operation == DATA_OPERATION_GET) {
#if defined(EEZ_PLATFORM_CM5_RASPI)
        value = g_last_touch_pressed ? g_last_touch_y : g_mouseY;
#else
        value = g_mouseY;
#endif
    }
}

void data_touch_raw_z1(DataOperationEnum operation, const WidgetCursor &widgetCursor, Value &value) {
    if (operation == DATA_OPERATION_GET) {
#if defined(EEZ_PLATFORM_CM5_RASPI)
        value = g_last_touch_pressed ? 100 : 0;
#else
        value = 0;
#endif
    }
}

void data_touch_raw_pressed(DataOperationEnum operation, const WidgetCursor &widgetCursor, Value &value) {
    if (operation == DATA_OPERATION_GET) {
#if defined(EEZ_PLATFORM_CM5_RASPI)
        value = g_last_touch_pressed ? 1 : g_mouseButton1IsPressed;
#else
        value = g_mouseButton1IsPressed;
#endif
    }
}

} // namespace gui

} // namespace eez

#endif // EEZ_OPTION_GUI

#endif // defined(EEZ_PLATFORM_SIMULATOR)
