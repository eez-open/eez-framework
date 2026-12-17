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

#include <stdint.h>

#include <eez/gui/geometry.h>

// Full redraw: a frame in which something changed is drawn from the start,
// every widget in order (see display::update). Without it only the widgets
// that changed are drawn, over the previous frame.
#ifndef EEZ_FULL_REDRAW
#if EEZ_USE_SDL
#define EEZ_FULL_REDRAW 1
#else
#define EEZ_FULL_REDRAW 0
#endif
#endif

namespace eez {
namespace gui {

////////////////////////////////////////////////////////////////////////////////
// Layers: every page is drawn into a buffer of its own, the buffers are then
// composed into the frame, one over the other. A layer can be drawn at another
// place than the one its widgets have, smaller or bigger, rotated and with an
// opacity (LayerTransform): an animation changes only that, the widgets are
// not drawn again for it.

// Where a layer is seen. The default is where its widgets are.
struct LayerTransform {
    // moved by x, y (px)
    float x = 0;
    float y = 0;
    // 0: can't be seen, 1: opaque
    float opacity = 1;
    // smaller (< 1) or bigger (> 1), from the origin
    float scale = 1;
    // degrees clockwise, around the origin
    float rotation = 0;
    // the point (px) that stays where it is when the layer is scaled or rotated
    float originX = 0;
    float originY = 0;

    bool operator==(const LayerTransform &other) const {
        return x == other.x && y == other.y && opacity == other.opacity &&
            scale == other.scale && rotation == other.rotation &&
            originX == other.originX && originY == other.originY;
    }
};

struct Layer {
    // What is drawn in the layer, e.g. the page: a layer with the same
    // contentId in the next frame has the same widgets.
    uint32_t contentId = 0;

    // the part of the layer that is seen, at the place of its widgets
    Rect rect = {};

    // false: what is below the layer is seen where nothing is drawn in it
    // (a transparent background, rounded corners)
    bool opaque = true;

    // the shadow around rect; a rotated layer has none
    bool hasShadow = false;

    // what is below the layer is dimmed (and blurred) in the backdrop rectangle
    bool hasBackdrop = false;
    Rect backdrop = {};
    float backdropOpacity = 1; // 0: not at all .. 1: the whole backdrop

    // nothing of the layer, its shadow and its backdrop is seen outside of it
    Rect clip = {};

    LayerTransform transform;
};

namespace display {

// What is drawn until endLayer is drawn into the layer, which is above the
// layers begun before. refreshed: everything in the layer is drawn, not only
// the widgets that changed; it is set if everything must be drawn. Returns
// the index for endLayer.
int beginLayer(const Layer &layer, bool &refreshed);
void endLayer(int layerIndex);

// Without full redraw: what is below the layer drawn now, which is not opaque,
// in the rectangle (inclusive). A widget that is drawn again without an opaque
// background draws it first. With full redraw it does nothing, the layer is
// transparent there.
void drawLayerBackground(int x1, int y1, int x2, int y2);

} // namespace display

} // namespace gui
} // namespace eez
