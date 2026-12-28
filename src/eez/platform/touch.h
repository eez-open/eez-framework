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

#include <stdint.h>

namespace eez {
namespace platform {
namespace touch {

// What is on the touch screen.
struct TouchState {
    bool isPressed;
    // the first finger, or where it was lifted
    int x;
    int y;
    // The number of the finger at x, y. When the first finger is lifted while the
    // second one stays, the second one becomes the first one: another number.
    uint8_t finger;
    // a second finger, only while isPressed
    bool isSecondPressed;
    int x2;
    int y2;
};

void read(TouchState &state);

#if defined(EEZ_PLATFORM_SIMULATOR) || defined(__EMSCRIPTEN__) || defined(EEZ_PLATFORM_CM5_RASPI)
// A touch from elsewhere than the touch screen and the mouse, e.g. a remote
// GUI, x and y as the mouse (window coordinates); any thread. read takes the
// states in their order, one per read, so a press and its release are never
// one read; a move replaces the move before it that is not read yet. While it
// is pressed it comes before the mouse, the touch screen comes before it.
void inject(bool pressed, int x, int y);
#endif

#if defined(EEZ_PLATFORM_CM5_RASPI)
// The touch screen, the application has its driver.
void readTouchScreen(TouchState &state);
#elif defined(EEZ_CUSTOM_TOUCH_MEASURE_CALLBACK)
extern "C" void eez_custom_touch_measure_callback(int *x, int *y, int *pressed);
#endif

} // namespace touch
} // namespace platform
} // namespace eez
