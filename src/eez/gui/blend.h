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

// Blending of 32-bit colors: 0xAABBGGRR, the alpha is not multiplied into the
// color.

#include <stdint.h>

namespace eez {
namespace gui {
namespace display {

// blends fgColor with opacity a (0..255) over the opaque bgColor, using integer arithmetic only
inline uint32_t blendColorOpaque(uint32_t fgColor, uint32_t bgColor, uint32_t a) {
    uint32_t ia = 255 - a;

    // R and B channels in parallel, G separately; (x + 128 + ((x + 128) >> 8)) >> 8 == round(x / 255)
    uint32_t rb = (fgColor & 0x00FF00FF) * a + (bgColor & 0x00FF00FF) * ia + 0x00800080;
    rb = ((rb + ((rb >> 8) & 0x00FF00FF)) >> 8) & 0x00FF00FF;

    uint32_t g = ((fgColor >> 8) & 0xFF) * a + ((bgColor >> 8) & 0xFF) * ia + 0x80;
    g = ((g + (g >> 8)) >> 8) & 0xFF;

    return 0xFF000000 | rb | (g << 8);
}

// Blends two colors with their alpha (not premultiplied), the weight of
// fgColor is fgWeight of 255 * 255 and the weight of bgColor is bgWeight.
inline uint32_t mixColors(uint32_t fgColor, uint32_t fgWeight, uint32_t bgColor, uint32_t bgWeight) {
    uint32_t weight = fgWeight + bgWeight;
    if (weight == 0) {
        return 0;
    }
    uint32_t result = ((weight + 127) / 255) << 24;
    for (int shift = 0; shift < 24; shift += 8) {
        uint32_t c = (((fgColor >> shift) & 0xFF) * fgWeight + ((bgColor >> shift) & 0xFF) * bgWeight + weight / 2) / weight;
        result |= c << shift;
    }
    return result;
}

// fgColor over bgColor, each with its alpha
inline uint32_t blendColor(uint32_t fgColor, uint32_t bgColor) {
    uint32_t fgAlpha = fgColor >> 24;
    uint32_t bgAlpha = bgColor >> 24;
    if (fgAlpha == 255 || bgAlpha == 0) {
        return fgColor;
    }
    if (fgAlpha == 0) {
        return bgColor;
    }
    if (bgAlpha == 255) {
        return blendColorOpaque(fgColor, bgColor, fgAlpha);
    }
    return mixColors(fgColor, fgAlpha * 255, bgColor, bgAlpha * (255 - fgAlpha));
}

} // namespace display
} // namespace gui
} // namespace eez
