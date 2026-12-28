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

#include <eez/platform/touch.h>

namespace eez {
namespace platform {
namespace simulator {

extern int g_mouseX;
extern int g_mouseY;
extern bool g_mouseButton1IsPressed;

void readEvents();

// The touch by the mouse, or the simulated one that is played now. The mouse
// button pressed with Shift is two fingers, to try the zoom of a chart: moved to
// the right they go apart, to the left together, and what was at the mouse when
// it was pressed stays there.
void getTouch(touch::TouchState &state);

bool isMiddleButtonPressed();

// touch at x, y pressed for durationMs (e.g. from a SCPI command for the GUI
// tests)
void simulateTouch(int x, int y, uint32_t durationMs);
// touch moving from (x1, y1) to (x2, y2) during durationMs, e.g. a swipe.
// From any thread. The touches are played in their order, each one released
// before the next one starts; the duration counts from the first read of the
// events that sees the touch (readEvents, the GUI thread).
void simulateDrag(int x1, int y1, int x2, int y2, uint32_t durationMs);
// from (x1, y1) to (x2, y2)
struct SimulatedFinger {
    int x1;
    int y1;
    int x2;
    int y2;
};
// The same with two fingers, put down and lifted together, e.g. a pinch.
void simulateTwoFingers(const SimulatedFinger &first, const SimulatedFinger &second, uint32_t durationMs);

} // namespace simulator
} // namespace platform
} // namespace eez
