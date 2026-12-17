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

#include <eez/core/os.h>
#include <eez/core/util.h>

#include <eez/gui/gui.h>
#include <eez/gui/transition.h>

// A frame that took longer than this (ms) doesn't move the animation further:
// it can take long to draw a page for the first time, and the animation must
// be seen also then.
#define CONF_GUI_ANIMATION_MAX_FRAME_TIME_MS 40

// PAGE_ANIMATION_ZOOM: the size it starts from
#define CONF_GUI_ANIMATION_ZOOM_START_SCALE 0.85f

namespace eez {
namespace gui {

PageAnimation getOppositeAnimation(PageAnimation animation) {
    switch (animation) {
    case PAGE_ANIMATION_SLIDE_DOWN: return PAGE_ANIMATION_SLIDE_UP;
    case PAGE_ANIMATION_SLIDE_UP: return PAGE_ANIMATION_SLIDE_DOWN;
    case PAGE_ANIMATION_SLIDE_LEFT: return PAGE_ANIMATION_SLIDE_RIGHT;
    case PAGE_ANIMATION_SLIDE_RIGHT: return PAGE_ANIMATION_SLIDE_LEFT;
    default: return animation;
    }
}

bool isSlideAnimation(PageAnimation animation) {
    return animation >= PAGE_ANIMATION_SLIDE_DOWN && animation <= PAGE_ANIMATION_SLIDE_RIGHT;
}

bool PageTransition::start(PageAnimation animation, bool incoming) {
    stop();

#if EEZ_OPTION_GUI_ANIMATIONS
    float duration = 1000 * g_hooks.getDefaultAnimationDuration();
    if (animation == PAGE_ANIMATION_NONE || duration <= 0) {
        return false;
    }

    m_animation = animation;
    m_incoming = incoming;
    m_held = false;
    m_position = 0;
    m_duration = duration;
    m_elapsed = 0;
    m_ticked = false;
    return true;
#else
    return false;
#endif
}

void PageTransition::stop() {
    m_animation = PAGE_ANIMATION_NONE;
}

bool PageTransition::startHeld(PageAnimation animation, bool incoming) {
    stop();

#if EEZ_OPTION_GUI_ANIMATIONS
    if (!isSlideAnimation(animation)) {
        return false;
    }

    m_animation = animation;
    m_incoming = incoming;
    m_held = true;
    m_position = 0;
    return true;
#else
    return false;
#endif
}

void PageTransition::setPosition(float position) {
    m_position = clamp(position, 0.0f, 1.0f);
}

bool PageTransition::tick() {
    if (!isActive() || m_held) {
        return false;
    }

    // the first frame is drawn at the start, whenever that is
    uint32_t time = millis();
    if (m_ticked) {
        m_elapsed += MIN(time - m_tickTime, (uint32_t)CONF_GUI_ANIMATION_MAX_FRAME_TIME_MS);
    }
    m_ticked = true;
    m_tickTime = time;

    if (m_elapsed >= m_duration) {
        stop();
        return true;
    }

    m_position = m_elapsed / m_duration;
    return false;
}

float PageTransition::getPresence() const {
    if (!isActive()) {
        return 1;
    }
    // fast at the start, slow at the end; what only fades does it evenly, what
    // is held is where the finger is
    float position = m_held || m_animation == PAGE_ANIMATION_FADE ? m_position : remapOutCubic(m_position, 0, 0, 1, 1);
    return m_incoming ? position : 1 - position;
}

// way: the part of the area from its place, in the direction of the animation
// (-1: one area before it, 1: one area after it)
static LayerTransform getSlideTransform(PageAnimation animation, const Rect &area, float way) {
    // in whole pixels
    LayerTransform transform;
    if (animation == PAGE_ANIMATION_SLIDE_DOWN) {
        transform.y = roundf(way * area.h);
    } else if (animation == PAGE_ANIMATION_SLIDE_UP) {
        transform.y = roundf(-way * area.h);
    } else if (animation == PAGE_ANIMATION_SLIDE_RIGHT) {
        transform.x = roundf(way * area.w);
    } else {
        transform.x = roundf(-way * area.w);
    }
    return transform;
}

// a slide: the way to its place or from it
static float getSlideWay(bool incoming, float presence) {
    return incoming ? presence - 1 : 1 - presence;
}

LayerTransform PageTransition::getTransform(const Rect &area, const Rect &box) const {
    LayerTransform transform;
    if (!isActive()) {
        return transform;
    }

    float presence = getPresence();

    if (isSliding()) {
        return getSlideTransform(m_animation, area, getSlideWay(m_incoming, presence));
    }

    transform.opacity = presence;
    if (m_animation == PAGE_ANIMATION_ZOOM) {
        transform.scale = CONF_GUI_ANIMATION_ZOOM_START_SCALE + (1 - CONF_GUI_ANIMATION_ZOOM_START_SCALE) * presence;
        transform.originX = box.x + box.w / 2.0f;
        transform.originY = box.y + box.h / 2.0f;
    }
    return transform;
}

LayerTransform PageTransition::getBesideTransform(const Rect &area) const {
    if (!isSliding()) {
        return LayerTransform();
    }
    // one area further on the way
    float way = getSlideWay(m_incoming, getPresence());
    return getSlideTransform(m_animation, area, m_incoming ? way + 1 : way - 1);
}

} // namespace gui
} // namespace eez

#endif // EEZ_OPTION_GUI
