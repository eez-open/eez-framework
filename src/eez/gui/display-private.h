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

// What display.cpp (drawing, the display update) and layers.cpp (the layers
// and their composition) share. Not for other files: they use display.h and
// layers.h.

#include <stdint.h>
#include <algorithm>

#include <eez/gui/gui.h>
#include <eez/gui/blend.h>

////////////////////////////////////////////////////////////////////////////////
// colors

#if DISPLAY_BPP == 16
#define COLOR_BLACK 0x0000
#define COLOR_WHITE 0xFFFF
#define COLOR_RED 0xF800
#define COLOR_GREEN 0x0400
#define COLOR_BLUE 0x001F
#else
#define COLOR_BLACK 0xFF000000
#define COLOR_WHITE 0xFFFFFFFF
#define COLOR_RED 0xFF0000FF
#define COLOR_GREEN 0xFF00FF00
#define COLOR_BLUE 0xFFFF0000
#endif

// 8 bits of a channel of an RGB565 color: the bits of the channel, then its
// high bits again, so the maximum is 255
#define RGB565_COLOR_TO_R(C) (uint8_t((((C) >> 8) & 0xF8) | (((C) >> 13) & 0x07)))
#define RGB565_COLOR_TO_G(C) (uint8_t((((C) >> 3) & 0xFC) | (((C) >> 9) & 0x03)))
#define RGB565_COLOR_TO_B(C) (uint8_t((((C) << 3) & 0xF8) | (((C) >> 2) & 0x07)))

#if DISPLAY_BPP == 16
// C: rrrrrggggggbbbbb
#define RGB_TO_COLOR(R, G, B) (uint16_t((R)&0xF8) << 8) | (uint16_t((G)&0xFC) << 3) | (((B)&0xF8) >> 3)

#define COLOR_TO_R(C) RGB565_COLOR_TO_R(C)
#define COLOR_TO_G(C) RGB565_COLOR_TO_G(C)
#define COLOR_TO_B(C) RGB565_COLOR_TO_B(C)
#define COLOR_TO_A(C) 255
#else
// C: aaaaaaaabbbbbbbbggggggggrrrrrrrr
#define RGB_TO_COLOR(R, G, B) (Color(((R) << 0) | ((G) << 8) | ((B) << 16) | (255 << 24)))

#define COLOR_TO_R(C) (uint8_t((C) & 0xFF))
#define COLOR_TO_G(C) (uint8_t(((C) >> 8) & 0xFF))
#define COLOR_TO_B(C) (uint8_t(((C) >> 16) & 0xFF))
#define COLOR_TO_A(C) (uint8_t(((C) >> 24) & 0xFF))
#endif

namespace eez {
namespace gui {
namespace display {

////////////////////////////////////////////////////////////////////////////////
// damage: what is drawn in a frame

// rectangle in display coordinates (inclusive), empty when x1 > x2
struct DamageRect {
    int x1 = 0;
    int y1 = 0;
    int x2 = -1;
    int y2 = -1;

    bool isEmpty() const { return x1 > x2 || y1 > y2; }

    void clear() {
        x1 = y1 = 0;
        x2 = y2 = -1;
    }

    void add(int ax1, int ay1, int ax2, int ay2) {
        if (ax1 > ax2 || ay1 > ay2) {
            return;
        }
        if (isEmpty()) {
            x1 = ax1;
            y1 = ay1;
            x2 = ax2;
            y2 = ay2;
        } else {
            x1 = std::min(x1, ax1);
            y1 = std::min(y1, ay1);
            x2 = std::max(x2, ax2);
            y2 = std::max(y2, ay2);
        }
    }

    void intersect(int ax1, int ay1, int ax2, int ay2) {
        x1 = std::max(x1, ax1);
        y1 = std::max(y1, ay1);
        x2 = std::min(x2, ax2);
        y2 = std::min(y2, ay2);
    }

    bool intersects(int ax1, int ay1, int ax2, int ay2) const {
        return ax1 <= x2 && ax2 >= x1 && ay1 <= y2 && ay2 >= y1;
    }
};

////////////////////////////////////////////////////////////////////////////////
// display.cpp

// the two frames that are drawn and presented in turn: the presented one
// (synced) and the one drawn now
extern VideoBuffer g_renderBuffer1;
extern VideoBuffer g_renderBuffer2;
extern VideoBuffer g_syncedBuffer;

// the frame to be drawn next is not the same as the synced buffer
extern bool g_renderBufferStale;
// the synced buffer must be transferred to the screen
extern bool g_presentNeeded;

// Dry run (see update): the drawing functions draw nothing, they only note
// that something would be drawn (isDirty).
extern bool g_dryRun;

// what is drawn into the buffer currently drawn into in this frame (nullptr when not collected)
extern DamageRect *g_damage;

// The screen is transparent where no widget draws (see clearScreenTransparent)
extern bool g_transparentScreen;

inline void clearDirty() { clearRenderBufferDirty(); }
inline void setDirty() { markRenderBufferDirty(); }
inline bool isDirty() { return isRenderBufferDirty(); }

uint32_t getVideoBufferSize();

// the clip rectangle is the whole display again
void resetClipRect();
// the rectangle (inclusive) inside the clip rectangle, false if nothing is left
bool clipToClipRect(int &x1, int &y1, int &x2, int &y2);

////////////////////////////////////////////////////////////////////////////////
// layers.cpp

// allocates the buffers of the layers that are allocated at the start
void initLayers();

// the buffers of the layers are transparent
void clearLayers();

// the frame has no layers yet
void beginLayers();

// How the layers of the frame are different from the layers of the frame before.
enum LayersChange {
    // the same layers at the same places
    LAYERS_SAME,
    // the same layers, not at the same places: the frame must be composed, what
    // is drawn in the layers stays
    LAYERS_MOVED,
    // other layers: their widgets must be drawn
    LAYERS_CHANGED
};

// Called once in a frame, after the widgets are updated: the layers of this
// frame are the last ones from now on.
LayersChange updateLayers();

// A layer covers the whole display, nothing is seen below the layers.
bool isDisplayCovered();

// composes the layers into the frame drawn now
void composeLayers();

} // namespace display
} // namespace gui
} // namespace eez
