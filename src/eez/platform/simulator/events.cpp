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

#include <math.h>

#include <mutex>

#if EEZ_USE_SDL && !defined(__EMSCRIPTEN__)
#include <SDL.h>
#endif


#include <eez/core/encoder.h>
#include <eez/core/keyboard.h>
#include <eez/core/os.h>

#include <eez/gui/gui.h>

#include <eez/platform/simulator/events.h>

namespace eez {

namespace platform {
namespace simulator {

int g_mouseX;
int g_mouseY;
bool g_mouseButton1IsPressed;

// The last press of the mouse button was with Shift, at this position. The first
// finger stays there and the second one is below it, so also the middle between
// them stays at the same x.
static bool g_isMousePinch;
static int g_mousePinchX;
static int g_mousePinchY;
// the distance between the fingers at the press, in pixels
static const float MOUSE_PINCH_DISTANCE = 400;
// moved so far to the right the distance is doubled, to the left it is halved
static const float MOUSE_PINCH_DOUBLE_DISTANCE = 100;

// the second finger of the simulated touch
static bool g_isSecondTouchPressed;
static int g_secondTouchX;
static int g_secondTouchY;

static void startMousePress(int x, int y, bool withShift) {
    g_mousePinchX = x;
    g_mousePinchY = y;
    g_isMousePinch = withShift;
}

void getTouch(touch::TouchState &state) {
    state = {};
    state.isPressed = g_mouseButton1IsPressed;
    if (g_isMousePinch) {
        float doublings = (g_mouseX - g_mousePinchX) / MOUSE_PINCH_DOUBLE_DISTANCE;
        doublings = doublings < -10 ? -10 : doublings > 10 ? 10 : doublings;
        state.x = g_mousePinchX;
        state.y = g_mousePinchY;
        state.isSecondPressed = g_mouseButton1IsPressed;
        state.x2 = g_mousePinchX;
        state.y2 = g_mousePinchY + (int)roundf(MOUSE_PINCH_DISTANCE * powf(2, doublings));
    } else {
        state.x = g_mouseX;
        state.y = g_mouseY;
        state.isSecondPressed = g_mouseButton1IsPressed && g_isSecondTouchPressed;
        state.x2 = g_secondTouchX;
        state.y2 = g_secondTouchY;
    }
}

// The simulated touches: simulateDrag (any thread, e.g. the SCPI thread) puts
// them in the queue, readEvents (the GUI thread) plays them one after the
// other. The duration of a touch counts from the read that starts it, not from
// simulateDrag: when the GUI thread reads the events late, the press is still
// seen, it is pressed in that read and released in a later one.
struct SimulatedTouch {
    SimulatedFinger first;
    bool hasSecond;
    SimulatedFinger second;
    uint32_t durationMs;
};

static const int MAX_QUEUED_TOUCHES = 8;
static std::mutex g_queuedTouchesMutex;
static SimulatedTouch g_queuedTouches[MAX_QUEUED_TOUCHES];
static int g_firstQueuedTouch;
static int g_numQueuedTouches;

void simulateTouch(int x, int y, uint32_t durationMs) {
    simulateDrag(x, y, x, y, durationMs);
}

static void queueTouch(const SimulatedTouch &touch) {
    std::lock_guard<std::mutex> lock(g_queuedTouchesMutex);
    // when the queue is full, the last touch is replaced
    if (g_numQueuedTouches < MAX_QUEUED_TOUCHES) {
        g_numQueuedTouches++;
    }
    g_queuedTouches[(g_firstQueuedTouch + g_numQueuedTouches - 1) % MAX_QUEUED_TOUCHES] = touch;
}

void simulateDrag(int x1, int y1, int x2, int y2, uint32_t durationMs) {
    queueTouch({ { x1, y1, x2, y2 }, false, {}, durationMs });
}

void simulateTwoFingers(const SimulatedFinger &first, const SimulatedFinger &second, uint32_t durationMs) {
    queueTouch({ first, true, second, durationMs });
}

#if EEZ_USE_SDL && !defined(__EMSCRIPTEN__)

// the touch being played (readEvents only)
static SimulatedTouch g_simulatedTouch;
static bool g_simulatedTouchActive;
static uint32_t g_simulatedTouchStart;

// the next touch of the queue, when the touch played before it is released
static bool startQueuedTouch() {
    std::lock_guard<std::mutex> lock(g_queuedTouchesMutex);
    if (g_simulatedTouchActive || g_numQueuedTouches == 0) {
        return false;
    }
    g_simulatedTouch = g_queuedTouches[g_firstQueuedTouch];
    g_firstQueuedTouch = (g_firstQueuedTouch + 1) % MAX_QUEUED_TOUCHES;
    g_numQueuedTouches--;
    g_simulatedTouchActive = true;
    g_simulatedTouchStart = millis();
    return true;
}

// t: 0 at the start, 1 at the end
static void moveFinger(const SimulatedFinger &finger, float t, int &x, int &y) {
    x = finger.x1 + (int)((finger.x2 - finger.x1) * t);
    y = finger.y1 + (int)((finger.y2 - finger.y1) * t);
}

#endif

void readEvents() {
#if EEZ_USE_SDL && !defined(__EMSCRIPTEN__)
    int yMouseWheel = 0;
    bool mouseButton2IsUp = false;
    bool isMousePressStarted = false;
    bool isMousePressWithShift = false;

    SDL_Event event;
    while (SDL_PollEvent(&event)) {
        if (event.type == SDL_MOUSEMOTION || event.type == SDL_MOUSEBUTTONDOWN || event.type == SDL_MOUSEBUTTONUP) {
            if (event.button.button == 1) {
                if (event.type == SDL_MOUSEBUTTONDOWN) {
                    g_mouseButton1IsPressed = true;
                    isMousePressStarted = true;
                    isMousePressWithShift = (SDL_GetModState() & KMOD_SHIFT) != 0;
                } else if (event.type == SDL_MOUSEBUTTONUP) {
                    g_mouseButton1IsPressed = false;
                }
            }
            if (event.button.button == 2) {
                if (event.type == SDL_MOUSEBUTTONUP) {
                    mouseButton2IsUp = true;
                }
            }
        } else if (event.type == SDL_MOUSEWHEEL) {
            // A wheel notch is an encoder detent, the wheel turned away from
            // the user is the encoder turned clockwise. The notches are
            // written once per call, i.e. once per display frame as the
            // SYSMCU frames on the hardware, the encoder measures the speed.
            yMouseWheel += event.wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -event.wheel.y : event.wheel.y;
        } else if (event.type == SDL_KEYDOWN) {
            keyboard::onKeyboardEvent(&event.key);
        } else if (event.type == SDL_WINDOWEVENT)  {
            if (event.window.event == SDL_WINDOWEVENT_SHOWN || event.window.event == SDL_WINDOWEVENT_RESTORED) {
                eez::gui::refreshScreen();
            }
        }

        if (event.type == SDL_QUIT) {
            eez::shutdown();
        }
    }

    SDL_GetMouseState(&g_mouseX, &g_mouseY);
    if (isMousePressStarted) {
        startMousePress(g_mouseX, g_mouseY, isMousePressWithShift);
    }

    // simulated touch: pressed for its duration from the read that starts it
    // (moving from the start to the end point), then released
    bool started = startQueuedTouch();
    if (g_simulatedTouchActive) {
        const SimulatedTouch &touch = g_simulatedTouch;
        uint32_t elapsed = millis() - g_simulatedTouchStart;
        float t = touch.durationMs > 0 && elapsed < touch.durationMs ? (float)elapsed / touch.durationMs : 1.0f;
        moveFinger(touch.first, t, g_mouseX, g_mouseY);
        moveFinger(touch.second, t, g_secondTouchX, g_secondTouchY);
        g_mouseButton1IsPressed = started || elapsed < touch.durationMs;
        g_isSecondTouchPressed = touch.hasSecond && g_mouseButton1IsPressed;
        g_isMousePinch = false;
        if (!g_mouseButton1IsPressed) {
            g_simulatedTouchActive = false;
        }
    }

    // for web simulator
    if (yMouseWheel >= 100 || yMouseWheel <= -100) {
        yMouseWheel /= 100;
    }

#if OPTION_ENCODER
    platform::encoder::write(yMouseWheel, mouseButton2IsUp);
#endif
#endif
}

bool isMiddleButtonPressed() {
#if EEZ_USE_SDL && !defined(__EMSCRIPTEN__)
    int x;
    int y;
    auto buttons = SDL_GetMouseState(&x, &y);
    return buttons & SDL_BUTTON(2) ? true : false;
#else
    return false;
#endif
}

} // namespace simulator
} // namespace platform
} // namespace eez

#if defined(__EMSCRIPTEN__)

static void onPointer(int x, int y, bool pressed, bool withShift) {
    using namespace eez::platform::simulator;

    if (pressed && !g_mouseButton1IsPressed) {
        startMousePress(x, y, withShift);
    }
    g_mouseX = x;
    g_mouseY = y;
    g_mouseButton1IsPressed = pressed;
}

EM_PORT_API(void) onPointerEvent(int x, int y, int pressed) {
    onPointer(x, y, pressed != 0, false);
}

// The pointer that was pressed with Shift (getTouch).
EM_PORT_API(void) onShiftPointerEvent(int x, int y, int pressed) {
    onPointer(x, y, pressed != 0, true);
}

EM_PORT_API(void) onMouseWheelEvent(double yMouseWheel, int clicked) {
#if OPTION_ENCODER
    if (yMouseWheel >= 100 || yMouseWheel <= -100) {
        yMouseWheel /= 100;
    }
    eez::platform::encoder::write(round(yMouseWheel), clicked);
#endif
}

#endif

#endif

#endif // defined(EEZ_PLATFORM_SIMULATOR)
