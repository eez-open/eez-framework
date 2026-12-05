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

#if EEZ_OPTION_GUI

#include <eez/core/util.h>

#include <eez/gui/gui.h>
#include <eez/gui/widgets/progress.h>

namespace eez {
namespace gui {

static const uint8_t PROGRESS_WIDGET_ORIENTATION_HORIZONTAL = 0;
// static const uint8_t PROGRESS_WIDGET_ORIENTATION_VERTICAL = 1;

// the filled part: the background color of the checked state style, without a
// checked state style the color of the style (the background is the empty part)
static void drawFilledPart(int x, int y, int w, int h, const Style *style) {
    if (w <= 0 || h <= 0) {
        return;
    }
    int x1 = x;
    int y1 = y;
    int x2 = x + w - 1;
    int y2 = y + h - 1;
    const Style *checkedStyle = getStateStyle(style, STYLE_STATE_FLAG(STYLE_STATE_CHECKED));
    if (checkedStyle != style) {
        drawBorderAndBackground(x1, y1, x2, y2, checkedStyle, checkedStyle->backgroundColor);
    } else {
        drawBorderAndBackground(x1, y1, x2, y2, style, style->color);
    }
}

bool ProgressWidgetState::updateState() {
    WIDGET_STATE_START(ProgressWidget);

    WIDGET_STATE(data, get(widgetCursor, widget->data));
    WIDGET_STATE(min, get(widgetCursor, widget->min));
    WIDGET_STATE(max, get(widgetCursor, widget->max));

    WIDGET_STATE_END()
}

void ProgressWidgetState::render() {
    const WidgetCursor &widgetCursor = g_widgetCursor;

    auto widget = (const ProgressWidget *)widgetCursor.widget;
    const Style* style = getStyle(widget->style);

    drawRectangle(widgetCursor.x, widgetCursor.y, widgetCursor.w, widgetCursor.h, style);

    int percentFrom;
    int percentTo;

    if (widgetCursor.flowState) {
        float fmin = min.toFloat();
        float fmax = max.toFloat();
        float value = data.toFloat();
        percentFrom = 0;
        // limited before the conversion to int: a value far outside of the
        // range doesn't fit in an int, NaN is 0
        float percent = (value - fmin) * 100.0f / (fmax - fmin);
        percentTo = percent >= 100.0f ? 100 : percent > 0.0f ? (int)percent : 0;
    } else {
        if (data.getType() == VALUE_TYPE_RANGE) {
            percentFrom = data.getRangeFrom();
            percentTo = data.getRangeTo();
        } else {
            percentFrom = 0;
            percentTo = data.getInt();
        }
    }

    percentFrom = clamp(percentFrom, 0, 100.0f);
    percentTo = clamp(percentTo, 0, 100.0f);
    if (percentFrom > percentTo) {
        percentFrom = percentTo;
    }

    auto isHorizontal = widget->orientation == PROGRESS_WIDGET_ORIENTATION_HORIZONTAL;
    if (isHorizontal) {
        auto xFrom = percentFrom * widgetCursor.w / 100;
        auto xTo = percentTo * widgetCursor.w / 100;
        if (g_isRTL) {
            drawFilledPart(widgetCursor.x + widgetCursor.w - xTo, widgetCursor.y, xTo - xFrom, widgetCursor.h, style);
        } else {
            drawFilledPart(widgetCursor.x + xFrom, widgetCursor.y, xTo - xFrom, widgetCursor.h, style);
        }
    } else {
        auto yFrom = percentFrom * widgetCursor.h / 100;
        auto yTo = percentTo * widgetCursor.h / 100;
        drawFilledPart(widgetCursor.x, widgetCursor.y + widgetCursor.h - yTo, widgetCursor.w, yTo - yFrom, style);
    }
}

} // namespace gui
} // namespace eez

#endif // EEZ_OPTION_GUI
