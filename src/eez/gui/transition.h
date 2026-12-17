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

#include <eez/gui/layers.h>

namespace eez {
namespace gui {

// How a page (a page stack, a toast) comes in. It goes out the opposite way.
// The first ones are also stored in the assets (the Animation of the ShowPage
// action), so their values must stay.
enum PageAnimation {
    PAGE_ANIMATION_NONE = 0,
    PAGE_ANIMATION_SLIDE_DOWN = 1,  // comes in from the top edge
    PAGE_ANIMATION_SLIDE_UP = 2,    // from the bottom edge
    PAGE_ANIMATION_SLIDE_LEFT = 3,  // from the right edge
    PAGE_ANIMATION_SLIDE_RIGHT = 4, // from the left edge
    PAGE_ANIMATION_FADE = 5,
    PAGE_ANIMATION_ZOOM = 6,        // fades and grows to its size

    // for what goes out: the opposite of the animation it came in with
    PAGE_ANIMATION_OPPOSITE = 7
};

// slide down <-> slide up, slide left <-> slide right, others are the opposite
// of themselves
PageAnimation getOppositeAnimation(PageAnimation animation);

bool isSlideAnimation(PageAnimation animation);

// An animation in progress: it tells where what comes in or goes out is seen in
// this frame. It is run by the clock (tick) or held at a position, e.g. by a
// finger (setPosition).
class PageTransition {
public:
    // incoming: it comes in to its place, otherwise it goes out from there.
    // false: there is nothing to animate (PAGE_ANIMATION_NONE, the application
    // has its animations off or EEZ_OPTION_GUI_ANIMATIONS is 0).
    bool start(PageAnimation animation, bool incoming);
    void stop();

    // Held: it is not run by the clock anymore, it stays at the position (0: the
    // start, 1: the end) until the next one. Only a slide can be held, it moves
    // in proportion to the position. It can be started also when the
    // application has its animations off.
    bool startHeld(PageAnimation animation, bool incoming);
    void setPosition(float position);

    // Once in a frame, before it is drawn: the next position by the clock.
    // True when the animation is at its end.
    bool tick();

    bool isActive() const { return m_animation != PAGE_ANIMATION_NONE; }
    bool isHeld() const { return isActive() && m_held; }
    bool isIncoming() const { return m_incoming; }
    // what is animated is not seen where its widgets are
    bool isSliding() const { return isSlideAnimation(m_animation); }

    // how much of it is in: 0 (out) .. 1 (at its place)
    float getPresence() const;

    // Where it is seen: area is what it slides over, from edge to edge, box is
    // the rectangle it grows in, around the center.
    LayerTransform getTransform(const Rect &area, const Rect &box) const;

    // A slide: where what it covers at its place is seen. That is one area
    // beside it and moves with it: it goes out while it comes in, it comes in
    // while it goes out.
    LayerTransform getBesideTransform(const Rect &area) const;

private:
    PageAnimation m_animation = PAGE_ANIMATION_NONE;
    bool m_incoming = false;
    bool m_held = false;
    float m_position = 0;

    // by the clock (ms)
    float m_duration = 0;
    float m_elapsed = 0;
    bool m_ticked = false;
    uint32_t m_tickTime = 0;
};

} // namespace gui
} // namespace eez
