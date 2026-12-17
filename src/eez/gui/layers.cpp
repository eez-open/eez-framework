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

// M_PI in math.h of MSVC
#define _USE_MATH_DEFINES

#include <assert.h>
#include <math.h>
#include <string.h>

#include <vector>

#include <eez/core/memory.h>
#include <eez/core/util.h>

#include <eez/gui/gui.h>
#include <eez/gui/display-private.h>

#if defined(EEZ_NEMA_GFX)
#include <eez/gui/nema_hal_stm32.h>
#include <nema_graphics.h>
#include <nema_blender.h>
#include <tsi_malloc.h>
#endif

#define CONF_BACKDROP_OPACITY 128

#if EEZ_USE_SDL
#define EEZ_SW_BACKDROP_BLUR 1

// backdrop blur: downscale -> N x box blur (approximates gaussian) -> bilinear upscale + tint
#define CONF_BACKDROP_BLUR_DOWNSCALE 2
#define CONF_BACKDROP_BLUR_RADIUS 2 // in downscaled pixels
#define CONF_BACKDROP_BLUR_PASSES 3
#define CONF_BACKDROP_BLUR_TINT_OPACITY 80
#endif

// The buffers of the layers, one for each layer drawn in a frame.
// NUM_AUX_BUFFERS of them are allocated by initLayers, the others when they
// are needed the first time, and then kept.
#ifndef NUM_AUX_BUFFERS
#if defined(EEZ_PLATFORM_STM32)
// allocated at the start, before the heap is fragmented
#define NUM_AUX_BUFFERS 6
#else
#define NUM_AUX_BUFFERS 0
#endif
#endif

// the most layers in a frame, a layer above them is drawn into the buffer
// drawn into before it
#ifndef MAX_RENDER_BUFFERS
#define MAX_RENDER_BUFFERS 32
#endif

static_assert(NUM_AUX_BUFFERS <= MAX_RENDER_BUFFERS, "NUM_AUX_BUFFERS is greater than MAX_RENDER_BUFFERS");

#if EEZ_FULL_REDRAW && DISPLAY_BPP != 32
#error "full redraw needs a 32-bit display buffer: the layers are composed by the alpha of their pixels"
#endif

namespace eez {
namespace gui {
namespace display {

struct LayerBuffer {
    VideoBuffer pixels;

    Layer layer;

    // the bounding rectangle of what is drawn into this buffer in the current frame
    DamageRect damage;

    // what was drawn into before this layer, for endLayer
    VideoBuffer previousPixels;
    DamageRect *previousDamage;
    int previousLayerIndex;
};

static LayerBuffer g_layerBuffers[MAX_RENDER_BUFFERS];
static int g_numLayers;
// the layer drawn into now, -1: the frame itself
static int g_currentLayerIndex = -1;
// there was no buffer for some layer of this frame
static bool g_layerWithoutBuffer;

// the layers of the previous frame
static Layer g_lastLayers[MAX_RENDER_BUFFERS];
static int g_numLastLayers = -1;
static LayersChange g_lastLayersChange = LAYERS_CHANGED;

////////////////////////////////////////////////////////////////////////////////
// buffers

// the pixels of the layer, false if there is not enough memory
static bool allocLayerBuffer(int layerIndex) {
    LayerBuffer &layerBuffer = g_layerBuffers[layerIndex];
    if (!layerBuffer.pixels) {
        layerBuffer.pixels = (VideoBuffer)allocBuffer(getVideoBufferSize());
    }
    return layerBuffer.pixels != nullptr;
}

void initLayers() {
    for (int i = 0; i < NUM_AUX_BUFFERS; i++) {
        allocLayerBuffer(i);
    }
}

void clearLayers() {
    for (int i = 0; i < MAX_RENDER_BUFFERS; i++) {
        if (g_layerBuffers[i].pixels) {
            memset((void *)g_layerBuffers[i].pixels, 0, getVideoBufferSize());
        }
    }
}

////////////////////////////////////////////////////////////////////////////////
// the layers of a frame

void beginLayers() {
    g_numLayers = 0;
    g_currentLayerIndex = -1;
    g_layerWithoutBuffer = false;
}

#if EEZ_FULL_REDRAW
// nothing is drawn yet in the rectangle of the layer: it is transparent
static void clearLayerRect(const LayerBuffer &layerBuffer) {
    const Rect &rect = layerBuffer.layer.rect;
    int x1 = MAX((int)rect.x, 0);
    int y1 = MAX((int)rect.y, 0);
    int x2 = MIN(rect.x + rect.w, (int)DISPLAY_WIDTH);
    int y2 = MIN(rect.y + rect.h, (int)DISPLAY_HEIGHT);
    if (x1 < x2) {
        for (int y = y1; y < y2; y++) {
            memset((void *)(layerBuffer.pixels + y * (int)DISPLAY_WIDTH + x1), 0, (x2 - x1) * sizeof(*layerBuffer.pixels));
        }
    }
}
#else
static bool isLayerBackgroundChanged(int layerIndex);
#endif

int beginLayer(const Layer &layer, bool &refreshed) {
    if (g_numLayers >= MAX_RENDER_BUFFERS || !allocLayerBuffer(g_numLayers)) {
        // more layers than MAX_RENDER_BUFFERS or not enough memory
        g_layerWithoutBuffer = true;
        return -1;
    }

    int layerIndex = g_numLayers++;
    LayerBuffer &layerBuffer = g_layerBuffers[layerIndex];

    layerBuffer.layer = layer;

    layerBuffer.previousPixels = g_renderBuffer;
    g_renderBuffer = layerBuffer.pixels;

    layerBuffer.damage.clear();
    layerBuffer.previousDamage = g_damage;
    g_damage = &layerBuffer.damage;

    layerBuffer.previousLayerIndex = g_currentLayerIndex;
    g_currentLayerIndex = layerIndex;

#if EEZ_FULL_REDRAW
    if (!g_dryRun && (!layer.opaque || g_transparentScreen)) {
        clearLayerRect(layerBuffer);
    }
#else
    if (!layer.opaque) {
        if (isLayerBackgroundChanged(layerIndex)) {
            refreshed = true;
        }
        if (refreshed) {
            drawLayerBackground(layer.rect.x, layer.rect.y, layer.rect.x + layer.rect.w - 1, layer.rect.y + layer.rect.h - 1);
        }
    }
#endif

    return layerIndex;
}

void endLayer(int layerIndex) {
    if (layerIndex < 0) {
        return;
    }

    // the layers are ended in the reverse order of beginLayer
    assert(layerIndex == g_currentLayerIndex);

    LayerBuffer &layerBuffer = g_layerBuffers[layerIndex];
    g_renderBuffer = layerBuffer.previousPixels;
    g_damage = layerBuffer.previousDamage;
    g_currentLayerIndex = layerBuffer.previousLayerIndex;
}

static bool isSameContent(const Layer &a, const Layer &b) {
    return a.contentId == b.contentId && a.rect == b.rect && a.opaque == b.opaque;
}

static bool isSamePlace(const Layer &a, const Layer &b) {
    return a.transform == b.transform && a.clip == b.clip && a.hasShadow == b.hasShadow &&
        a.hasBackdrop == b.hasBackdrop && a.backdrop == b.backdrop && a.backdropOpacity == b.backdropOpacity;
}

LayersChange updateLayers() {
    LayersChange change = g_numLayers == g_numLastLayers && !g_layerWithoutBuffer ? LAYERS_SAME : LAYERS_CHANGED;

    for (int i = 0; i < g_numLayers; i++) {
        const Layer &layer = g_layerBuffers[i].layer;
        if (change != LAYERS_CHANGED) {
            if (!isSameContent(layer, g_lastLayers[i])) {
                change = LAYERS_CHANGED;
            } else if (!isSamePlace(layer, g_lastLayers[i])) {
                change = LAYERS_MOVED;
            }
        }
        g_lastLayers[i] = layer;
    }

    g_numLastLayers = g_numLayers;
    g_lastLayersChange = change;

    return change;
}

////////////////////////////////////////////////////////////////////////////////
// where a layer is seen

// scale and rotation need full redraw
static bool isOnlyMoved(const LayerTransform &transform) {
#if EEZ_FULL_REDRAW
    return transform.scale == 1 && transform.rotation == 0;
#else
    return true;
#endif
}

// the rectangle of a layer that is only moved, on the display
static DamageRect getMovedRect(const Layer &layer) {
    DamageRect rect;
    int x = layer.rect.x + (int)roundf(layer.transform.x);
    int y = layer.rect.y + (int)roundf(layer.transform.y);
    rect.add(x, y, x + layer.rect.w - 1, y + layer.rect.h - 1);
    return rect;
}

// nothing below the layer is seen in the rectangle
static bool isCoveredByLayer(const Layer &layer, const DamageRect &rect) {
    if (!layer.opaque || layer.transform.opacity < 1 || !isOnlyMoved(layer.transform)) {
        return false;
    }
    DamageRect seen = getMovedRect(layer);
    seen.intersect(layer.clip.x, layer.clip.y, layer.clip.x + layer.clip.w - 1, layer.clip.y + layer.clip.h - 1);
    return seen.x1 <= rect.x1 && seen.y1 <= rect.y1 && seen.x2 >= rect.x2 && seen.y2 >= rect.y2;
}

bool isDisplayCovered() {
    if (g_layerWithoutBuffer) {
        // it is drawn in the frame itself, below the other layers
        return true;
    }
    DamageRect display;
    display.add(0, 0, DISPLAY_WIDTH - 1, DISPLAY_HEIGHT - 1);
    for (int i = 0; i < g_numLayers; i++) {
        if (isCoveredByLayer(g_layerBuffers[i].layer, display)) {
            return true;
        }
    }
    return false;
}

static uint8_t toOpacity(float opacity) {
    return (uint8_t)roundf(clamp(opacity, 0.0f, 1.0f) * 255);
}

////////////////////////////////////////////////////////////////////////////////
// the backdrop

// the frame of a backdrop: its rectangle inside the display
static DamageRect getBackdropFrame(int x, int y, int w, int h) {
    DamageRect frame;
    frame.add(x, y, x + w - 1, y + h - 1);
    frame.intersect(0, 0, DISPLAY_WIDTH - 1, DISPLAY_HEIGHT - 1);
    return frame;
}

// false also if the layer covers its backdrop
static bool isBackdropVisible(const Layer &layer) {
    if (!layer.hasBackdrop || toOpacity(layer.backdropOpacity) == 0) {
        return false;
    }
    DamageRect frame = getBackdropFrame(layer.backdrop.x, layer.backdrop.y, layer.backdrop.w, layer.backdrop.h);
    return !frame.isEmpty() && !isCoveredByLayer(layer, frame);
}

#if defined(EEZ_NEMA_GFX)
static void blurBackdrop(int x, int y, int w, int h, uint8_t opacity) {
    const int DOWNSCALE_FACTOR = 4;

    if (w <= 0 || h <= 0) {
        return;
    }

    int displayWidth = getDisplayWidth();
    int displayHeight = getDisplayHeight();

    // Clamp blur rect to the visible display area.
    if (x < 0) {
        w += x;
        x = 0;
    }
    if (y < 0) {
        h += y;
        y = 0;
    }
    if (x + w > displayWidth) {
        w = displayWidth - x;
    }
    if (y + h > displayHeight) {
        h = displayHeight - y;
    }
    if (w <= 0 || h <= 0) {
        return;
    }

    uint8_t *srcBuffer = (uint8_t *)g_renderBuffer;

    int dsW = (w + DOWNSCALE_FACTOR - 1) / DOWNSCALE_FACTOR;
    int dsH = (h + DOWNSCALE_FACTOR - 1) / DOWNSCALE_FACTOR;

#if DISPLAY_BPP == 16
    const uint32_t nemaFormat = NEMA_RGB565;
    int stride = displayWidth * 2;
    int tmpStride = dsW * 2;
    int tmpSize = tmpStride * dsH;
#else
    const uint32_t nemaFormat = NEMA_ARGB8888;
    int stride = displayWidth * 4;
    int tmpStride = dsW * 4;
    int tmpSize = tmpStride * dsH;
#endif

    static uint8_t *tmpBuffer = nullptr;
    static int tmpBufferSize = 0;
    if (tmpBuffer == nullptr || tmpBufferSize < tmpSize) {
        if (tmpBuffer) {
            tsi_free(tmpBuffer);
        }
        tmpBuffer = (uint8_t *)tsi_malloc(tmpSize);
        tmpBufferSize = tmpBuffer ? tmpSize : 0;
    }
    if (tmpBuffer == nullptr) {
        return;
    }

    uintptr_t srcPhys = tsi_virt2phys((void *)srcBuffer);
    if (srcPhys == 0) {
        srcPhys = (uintptr_t)srcBuffer;
    }

    uintptr_t tmpPhys = tsi_virt2phys((void *)tmpBuffer);
    if (tmpPhys == 0) {
        tmpPhys = (uintptr_t)tmpBuffer;
    }

    nema_cl_rewind(&nema_hal_stm32_cmd_list);
    nema_cl_bind(&nema_hal_stm32_cmd_list);

    nema_set_blend_blit(NEMA_BL_SRC);
    nema_set_clip(0, 0, dsW, dsH);
    nema_bind_src_tex(srcPhys + y * stride + x * (stride / displayWidth),
                      w, h, nemaFormat, stride, NEMA_FILTER_BL | NEMA_TEX_CLAMP);
    nema_bind_dst_tex(tmpPhys, dsW, dsH, nemaFormat, tmpStride);
    nema_blit_rect_fit(0, 0, dsW, dsH);
    nema_cl_submit(&nema_hal_stm32_cmd_list);
    nema_cl_wait(&nema_hal_stm32_cmd_list);

    nema_cl_rewind(&nema_hal_stm32_cmd_list);
    nema_cl_bind(&nema_hal_stm32_cmd_list);

    nema_set_blend_blit(NEMA_BL_SRC);
    nema_set_clip(x, y, w, h);
    nema_bind_src_tex(tmpPhys, dsW, dsH, nemaFormat, tmpStride, NEMA_FILTER_BL | NEMA_TEX_CLAMP);
    nema_bind_dst_tex(srcPhys, displayWidth, getDisplayHeight(), nemaFormat, stride);
    nema_blit_rect_fit(x, y, w, h);
    nema_cl_submit(&nema_hal_stm32_cmd_list);
    nema_cl_wait(&nema_hal_stm32_cmd_list);
}
#endif

#if defined(EEZ_SW_BACKDROP_BLUR)
// box blur along "numLines" lines of "length" packed RGB pixels; "step" and "lineStep" are byte strides along/between lines
static void boxBlurLines(const uint8_t *src, uint8_t *dst, int length, int numLines, int step, int lineStep, int r) {
    const int div = 2 * r + 1;
    const int last = length - 1;
    for (int line = 0; line < numLines; line++) {
        const uint8_t *in = src + line * lineStep;
        uint8_t *out = dst + line * lineStep;
        for (int c = 0; c < 3; c++) {
            int sum = 0;
            for (int i = -r; i <= r; i++) {
                sum += in[std::min(std::max(i, 0), last) * step + c];
            }
            for (int i = 0; i < length; i++) {
                out[i * step + c] = (uint8_t)((sum + div / 2) / div);
                sum += in[std::min(i + r + 1, last) * step + c] - in[std::max(i - r, 0) * step + c];
            }
        }
    }
}

// The blur of a backdrop: its frame (the backdrop rectangle inside the display)
// is downscaled (block average), blurred with box blur passes and upscaled
// bilinearly, mixed with the backdrop tint color.

// source coordinate (8.8 fixed point) of the destination pixel center: (p + 0.5) / F - 0.5
static inline void blurSrcCoord(int p, int maxIndex, int &i0, int &i1, int &f) {
    const int F = CONF_BACKDROP_BLUR_DOWNSCALE;
    int u = ((2 * p + 1) * 256) / (2 * F) - 128;
    u = std::min(std::max(u, 0), maxIndex * 256);
    i0 = u >> 8;
    i1 = std::min(i0 + 1, maxIndex);
    f = u & 255;
}

// blurs the frame of the buffer, with opacity < 255 what was there is mixed in
static void blurBackdropFrame(uint32_t *buffer, const DamageRect &frame, uint32_t opacity) {
    const int F = CONF_BACKDROP_BLUR_DOWNSCALE;

    int displayWidth = getDisplayWidth();

    int w = frame.x2 - frame.x1 + 1;
    int h = frame.y2 - frame.y1 + 1;
    int dsW = (w + F - 1) / F;
    int dsH = (h + F - 1) / F;

    static std::vector<uint8_t> bufA;
    static std::vector<uint8_t> bufB;
    static std::vector<int> colX0;
    static std::vector<int> colX1;
    static std::vector<int> colFx;
    bufA.resize(dsW * dsH * 3);
    bufB.resize(dsW * dsH * 3);
    colX0.resize(w);
    colX1.resize(w);
    colFx.resize(w);

    // 1. downscale (block average)
    for (int dy = 0; dy < dsH; dy++) {
        int y0 = dy * F;
        int y1 = std::min(y0 + F, h);
        for (int dx = 0; dx < dsW; dx++) {
            int x0 = dx * F;
            int x1 = std::min(x0 + F, w);
            uint32_t r = 0, g = 0, b = 0;
            for (int sy = y0; sy < y1; sy++) {
                const uint8_t *p = (const uint8_t *)(buffer + (frame.y1 + sy) * displayWidth + frame.x1 + x0);
                for (int sx = x0; sx < x1; sx++, p += 4) {
                    r += p[0];
                    g += p[1];
                    b += p[2];
                }
            }
            uint32_t n = (y1 - y0) * (x1 - x0);
            uint8_t *d = &bufA[(dy * dsW + dx) * 3];
            d[0] = (uint8_t)((r + n / 2) / n);
            d[1] = (uint8_t)((g + n / 2) / n);
            d[2] = (uint8_t)((b + n / 2) / n);
        }
    }

    // 2. separable box blur passes, the lines are clamped at the edges of the frame
    for (int pass = 0; pass < CONF_BACKDROP_BLUR_PASSES; pass++) {
        boxBlurLines(bufA.data(), bufB.data(), dsW, dsH, 3, dsW * 3, CONF_BACKDROP_BLUR_RADIUS);
        boxBlurLines(bufB.data(), bufA.data(), dsH, dsW, dsW * 3, 3, CONF_BACKDROP_BLUR_RADIUS);
    }

    // 3. bilinear upscale back into the buffer, mixed with the backdrop tint color
    auto savedColor = getColor();
    setColor(EEZ_COLOR_ID_BACKDROP);
    const int ta = CONF_BACKDROP_BLUR_TINT_OPACITY;
    const Color tint = getColor();
    const int tr = COLOR_TO_R(tint) * ta;
    const int tg = COLOR_TO_G(tint) * ta;
    const int tb = COLOR_TO_B(tint) * ta;
    setColorByValue(savedColor);

    for (int px = 0; px < w; px++) {
        blurSrcCoord(px, dsW - 1, colX0[px], colX1[px], colFx[px]);
    }

    for (int py = 0; py < h; py++) {
        int y0, y1, fy;
        blurSrcCoord(py, dsH - 1, y0, y1, fy);
        const uint8_t *row0 = &bufA[y0 * dsW * 3];
        const uint8_t *row1 = &bufA[y1 * dsW * 3];
        uint32_t *dst = buffer + (frame.y1 + py) * displayWidth + frame.x1;
        for (int px = 0; px < w; px++) {
            const uint8_t *p00 = row0 + colX0[px] * 3;
            const uint8_t *p01 = row0 + colX1[px] * 3;
            const uint8_t *p10 = row1 + colX0[px] * 3;
            const uint8_t *p11 = row1 + colX1[px] * 3;
            int fx = colFx[px];

            uint32_t value = 0xFF000000;
            for (int c = 0; c < 3; c++) {
                int top = p00[c] * (256 - fx) + p01[c] * fx;
                int bottom = p10[c] * (256 - fx) + p11[c] * fx;
                int v = (top * (256 - fy) + bottom * fy) >> 16;
                int t = c == 0 ? tr : c == 1 ? tg : tb;
                v = (v * (256 - ta) + t) >> 8;
                value |= (uint32_t)v << (8 * c);
            }
            dst[px] = opacity == 255 ? value : blendColorOpaque(value, dst[px], opacity);
        }
    }
}

static void blurBackdrop(int x, int y, int w, int h, uint8_t opacity) {
    DamageRect frame = getBackdropFrame(x, y, w, h);
    if (!frame.isEmpty()) {
        blurBackdropFrame((uint32_t *)g_renderBuffer, frame, opacity);
    }
}
#endif

// opacity 255: the whole backdrop, less: what is below it is seen through it
static void composeBackdrop(const Rect &backdrop, uint8_t opacity) {
#if (0 && defined(EEZ_NEMA_GFX)) || defined(EEZ_SW_BACKDROP_BLUR)
    // only the part inside the clip rectangle
    int x1 = backdrop.x, y1 = backdrop.y, x2 = backdrop.x + backdrop.w - 1, y2 = backdrop.y + backdrop.h - 1;
    if (clipToClipRect(x1, y1, x2, y2)) {
        blurBackdrop(x1, y1, x2 - x1 + 1, y2 - y1 + 1, opacity);
    }
#else
    // opacity backdrop
    auto savedOpacity = setOpacity((uint8_t)(CONF_BACKDROP_OPACITY * opacity / 255));
    setColor(EEZ_COLOR_ID_BACKDROP);
    fillRect(backdrop.x, backdrop.y, backdrop.x + backdrop.w - 1, backdrop.y + backdrop.h - 1);
    setOpacity(savedOpacity);
#endif
}

////////////////////////////////////////////////////////////////////////////////
// composition

#if EEZ_FULL_REDRAW

// the color with its alpha multiplied by the opacity
static inline uint32_t multiplyAlpha(uint32_t color, uint32_t opacity) {
    uint32_t alpha = ((color >> 24) * opacity + 127) / 255;
    return (color & 0x00FFFFFF) | (alpha << 24);
}

// The pixels of a layer that is only moved, x1 .. y2 (inclusive) on the display.
static void composeMovedPixels(const LayerBuffer &layerBuffer, int x1, int y1, int x2, int y2, uint32_t opacity) {
    const Layer &layer = layerBuffer.layer;
    bool opaque = layer.opaque && !g_transparentScreen;
    int width = x2 - x1 + 1;

    DamageRect moved = getMovedRect(layer);
    const uint32_t *src = (const uint32_t *)layerBuffer.pixels + (y1 - moved.y1 + layer.rect.y) * (int)DISPLAY_WIDTH + x1 - moved.x1 + layer.rect.x;
    uint32_t *dst = (uint32_t *)g_renderBuffer + y1 * (int)DISPLAY_WIDTH + x1;

    for (int y = y1; y <= y2; y++, src += (int)DISPLAY_WIDTH, dst += (int)DISPLAY_WIDTH) {
        if (opaque && opacity == 255) {
            memcpy(dst, src, width * sizeof(uint32_t));
        } else if (opaque) {
            for (int x = 0; x < width; x++) {
                dst[x] = blendColorOpaque(src[x], dst[x], opacity);
            }
        } else if (opacity == 255) {
            for (int x = 0; x < width; x++) {
                dst[x] = blendColor(src[x], dst[x]);
            }
        } else {
            for (int x = 0; x < width; x++) {
                dst[x] = blendColor(multiplyAlpha(src[x], opacity), dst[x]);
            }
        }
    }
}

// The pixel of the layer at the point (px, the center of the pixel 0, 0 is at
// 0, 0), bilinear. It is transparent outside of the rectangle of the layer.
static uint32_t samplePixel(const LayerBuffer &layerBuffer, float x, float y) {
    const Rect &rect = layerBuffer.layer.rect;

    float floorX = floorf(x);
    float floorY = floorf(y);
    int x0 = (int)floorX;
    int y0 = (int)floorY;
    int fx = (int)((x - floorX) * 256);
    int fy = (int)((y - floorY) * 256);

    // the colors are weighted by their alpha; the sums fit: the weights of the
    // four pixels are 65536 together
    uint32_t alpha = 0;
    uint32_t channels[3] = { 0, 0, 0 };
    for (int i = 0; i < 4; i++) {
        int px = x0 + (i & 1);
        int py = y0 + (i >> 1);
        uint32_t weight = (i & 1 ? fx : 256 - fx) * (i >> 1 ? fy : 256 - fy);
        if (
            weight == 0 ||
            px < rect.x || px >= rect.x + rect.w || px < 0 || px >= (int)DISPLAY_WIDTH ||
            py < rect.y || py >= rect.y + rect.h || py < 0 || py >= (int)DISPLAY_HEIGHT
        ) {
            continue;
        }
        uint32_t color = ((const uint32_t *)layerBuffer.pixels)[py * (int)DISPLAY_WIDTH + px];
        uint32_t colorWeight = weight * (color >> 24);
        alpha += colorWeight;
        for (int c = 0; c < 3; c++) {
            channels[c] += ((color >> (8 * c)) & 0xFF) * colorWeight;
        }
    }
    if (alpha == 0) {
        return 0;
    }

    uint32_t result = ((alpha + 0x8000) >> 16) << 24;
    for (int c = 0; c < 3; c++) {
        result |= ((channels[c] + alpha / 2) / alpha) << (8 * c);
    }
    return result;
}

// The pixels of a scaled or rotated layer, inside the clip rectangle.
static void composeTransformedPixels(const LayerBuffer &layerBuffer, uint32_t opacity) {
    const Rect &rect = layerBuffer.layer.rect;
    const LayerTransform &transform = layerBuffer.layer.transform;
    if (transform.scale <= 0) {
        return;
    }

    float angle = transform.rotation * (float)M_PI / 180;
    float cosAngle = cosf(angle);
    float sinAngle = sinf(angle);

    // the rectangle the layer is seen in: the corners of the layer transformed
    float left = INFINITY, top = INFINITY, right = -INFINITY, bottom = -INFINITY;
    for (int i = 0; i < 4; i++) {
        float x = (rect.x + (i & 1 ? rect.w : 0) - transform.originX) * transform.scale;
        float y = (rect.y + (i >> 1 ? rect.h : 0) - transform.originY) * transform.scale;
        float tx = x * cosAngle - y * sinAngle + transform.originX + transform.x;
        float ty = x * sinAngle + y * cosAngle + transform.originY + transform.y;
        left = fminf(left, tx);
        right = fmaxf(right, tx);
        top = fminf(top, ty);
        bottom = fmaxf(bottom, ty);
    }
    int x1 = (int)floorf(left), y1 = (int)floorf(top), x2 = (int)ceilf(right), y2 = (int)ceilf(bottom);
    if (!clipToClipRect(x1, y1, x2, y2)) {
        return;
    }

    // from the center of a pixel of the display back to the point of the layer
    float stepX = cosAngle / transform.scale;
    float stepY = -sinAngle / transform.scale;
    for (int y = y1; y <= y2; y++) {
        float dx = x1 + 0.5f - transform.originX - transform.x;
        float dy = y + 0.5f - transform.originY - transform.y;
        float sx = dx * stepX - dy * stepY + transform.originX - 0.5f;
        float sy = dx * stepY + dy * stepX + transform.originY - 0.5f;
        uint32_t *dst = (uint32_t *)g_renderBuffer + y * (int)DISPLAY_WIDTH + x1;
        for (int x = x1; x <= x2; x++, dst++, sx += stepX, sy += stepY) {
            uint32_t color = samplePixel(layerBuffer, sx, sy);
            *dst = blendColor(multiplyAlpha(color, opacity), *dst);
        }
    }
}

#endif // EEZ_FULL_REDRAW

// the shadow around the rectangle (inclusive), see drawShadow
static void composeShadow(const Layer &layer, int x1, int y1, int x2, int y2, uint8_t opacity) {
    auto savedOpacity = setOpacity(opacity);
    // it is seen also through a layer that is not opaque
    drawShadow(x1, y1, x2, y2, !layer.opaque || opacity != 255);
    setOpacity(savedOpacity);
}

// Composes the layer into the buffer drawn into now: its backdrop, its shadow
// and its pixels, the part inside the clip rectangle.
static void composeLayer(const LayerBuffer &layerBuffer) {
    const Layer &layer = layerBuffer.layer;
    const LayerTransform &transform = layer.transform;

    auto savedClipRect = intersectClipRect(layer.clip.x, layer.clip.y, layer.clip.w, layer.clip.h);

    if (isBackdropVisible(layer)) {
        composeBackdrop(layer.backdrop, toOpacity(layer.backdropOpacity));
    }

    uint8_t opacity = toOpacity(transform.opacity);
    if (opacity > 0) {
        if (isOnlyMoved(transform)) {
            DamageRect moved = getMovedRect(layer);
            if (layer.hasShadow) {
                composeShadow(layer, moved.x1, moved.y1, moved.x2, moved.y2, opacity);
            }
            int x1 = moved.x1, y1 = moved.y1, x2 = moved.x2, y2 = moved.y2;
            if (!moved.isEmpty() && clipToClipRect(x1, y1, x2, y2)) {
#if EEZ_FULL_REDRAW
                composeMovedPixels(layerBuffer, x1, y1, x2, y2, opacity);
#else
                bitBlt(layerBuffer.pixels, layer.rect.x + x1 - moved.x1, layer.rect.y + y1 - moved.y1, x2 - x1 + 1, y2 - y1 + 1, x1, y1, opacity);
#endif
            }
        } else {
#if EEZ_FULL_REDRAW
            if (layer.hasShadow && transform.rotation == 0) {
                float x1 = (layer.rect.x - transform.originX) * transform.scale + transform.originX + transform.x;
                float y1 = (layer.rect.y - transform.originY) * transform.scale + transform.originY + transform.y;
                composeShadow(
                    layer,
                    (int)roundf(x1), (int)roundf(y1),
                    (int)roundf(x1 + layer.rect.w * transform.scale) - 1, (int)roundf(y1 + layer.rect.h * transform.scale) - 1,
                    opacity
                );
            }
            composeTransformedPixels(layerBuffer, opacity);
#endif
        }
    }

    restoreClipRect(savedClipRect);
}

void composeLayers() {
    for (int i = 0; i < g_numLayers; i++) {
        composeLayer(g_layerBuffers[i]);
    }
}

////////////////////////////////////////////////////////////////////////////////
// what is below a layer that is not opaque, without full redraw

#if EEZ_FULL_REDRAW

void drawLayerBackground(int x1, int y1, int x2, int y2) {
}

#else

// What is below the layer, its backdrop and its shadow are not the same as in
// the previous frame.
static bool isLayerBackgroundChanged(int layerIndex) {
    if (g_lastLayersChange != LAYERS_SAME || layerIndex >= g_numLastLayers) {
        return true;
    }

    for (int i = 0; i <= layerIndex; i++) {
        const Layer &layer = g_layerBuffers[i].layer;
        if (!isSameContent(layer, g_lastLayers[i]) || !isSamePlace(layer, g_lastLayers[i])) {
            return true;
        }
    }

    const Rect &rect = g_layerBuffers[layerIndex].layer.rect;
    for (int i = 0; i < layerIndex; i++) {
        // what is drawn in this frame in the layer below, where it is seen
        const Layer &below = g_layerBuffers[i].layer;
        DamageRect damage = g_layerBuffers[i].damage;
        damage.intersect(below.rect.x, below.rect.y, below.rect.x + below.rect.w - 1, below.rect.y + below.rect.h - 1);
        int xOffset = (int)roundf(below.transform.x);
        int yOffset = (int)roundf(below.transform.y);
        if (!damage.isEmpty() && damage.intersects(rect.x - xOffset, rect.y - yOffset, rect.x - xOffset + rect.w - 1, rect.y - yOffset + rect.h - 1)) {
            return true;
        }
    }

    return false;
}

void drawLayerBackground(int x1, int y1, int x2, int y2) {
    if (g_currentLayerIndex == -1 || g_dryRun) {
        return;
    }

    const Layer &layer = g_layerBuffers[g_currentLayerIndex].layer;
    if (layer.opaque) {
        return;
    }

    auto savedClipRect = intersectClipRect(x1, y1, x2 - x1 + 1, y2 - y1 + 1);

    const ClipRect &clipRect = getClipRect();
    if (clipRect.x1 <= clipRect.x2 && clipRect.y1 <= clipRect.y2) {
#if defined(EEZ_SW_BACKDROP_BLUR)
        if (layer.hasBackdrop) {
            // The blur of a part of the backdrop is not the same as the part
            // of the blurred backdrop, so the whole backdrop is blurred (as in
            // composeLayer) and there is no seam at the edge of the layer.
            // What is composed outside of the rectangle of the layer is not
            // shown.
            resetClipRect();
            int left = MIN(layer.backdrop.x, layer.rect.x);
            int top = MIN(layer.backdrop.y, layer.rect.y);
            int right = MAX(layer.backdrop.x + layer.backdrop.w, layer.rect.x + layer.rect.w);
            int bottom = MAX(layer.backdrop.y + layer.backdrop.h, layer.rect.y + layer.rect.h);
            intersectClipRect(left, top, right - left, bottom - top);
        }
#endif

        auto savedColor = getColor();
        auto savedOpacity = setOpacity(255);

        for (int i = 0; i < g_currentLayerIndex; i++) {
            composeLayer(g_layerBuffers[i]);
        }
        if (layer.hasBackdrop) {
            composeBackdrop(layer.backdrop, toOpacity(layer.backdropOpacity));
        }
        if (layer.hasShadow) {
            // seen outside of the rounded corners
            composeShadow(layer, layer.rect.x, layer.rect.y, layer.rect.x + layer.rect.w - 1, layer.rect.y + layer.rect.h - 1, 255);
        }

        setOpacity(savedOpacity);
        setColorByValue(savedColor);
    }

    restoreClipRect(savedClipRect);
}

#endif // EEZ_FULL_REDRAW

} // namespace display
} // namespace gui
} // namespace eez

#endif // EEZ_OPTION_GUI
