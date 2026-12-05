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

#include <stdio.h>
#include <math.h>
#include <float.h>

#include <eez/core/alloc.h>
#include <eez/core/util.h>

#include <eez/gui/gui.h>
#include <eez/gui/data.h>
#include <eez/gui/widgets/line_chart.h>

#include <eez/flow/components/line_chart_widget.h>

namespace eez {
namespace gui {

enum AxisPosition {
    AXIS_POSITION_X,
    AXIS_POSITION_Y,
};

enum AxisValueType {
    AXIS_VALUE_TYPE_NUMBER,
    AXIS_VALUE_TYPE_DATE,
};

struct Axis {
    AxisPosition position;
    AxisValueType valueType;
    Rect rect;
    unsigned maxTicks;
    double min;
    double max;
    double offset;
    double scale;
    double ticksDelta;
};

struct Chart {
    Axis xAxis;
    Axis yAxis;
};

void calcAutoTicks(Axis &axis) {
    auto pxStart =
        axis.position == AXIS_POSITION_X
            ? axis.rect.x
            : axis.rect.y + axis.rect.h;
    auto pxRange =
        axis.position == AXIS_POSITION_X
            ? axis.rect.w
            : -axis.rect.h;

    auto range = axis.max - axis.min;

    auto min = axis.min - 0.05 * range;
    auto max = axis.max + 0.05 * range;

    range = max - min;

    axis.scale = pxRange / range;
    axis.offset = pxStart - min * axis.scale;

    auto x = range / axis.maxTicks;
    auto exp = floor(log10(x));
    auto nx = x * pow(10, -exp);
    auto ndelta = nx < 2 ? 2 : nx < 5 ? 5 : 10;
    auto delta = ndelta * pow(10, exp);
    axis.ticksDelta = delta;
}

// The ticks of the axis are at from + i * ticksDelta, i < the returned count (at
// most maxTicks). No ticks when the delta is not finite or not positive.
static unsigned getTicks(const Axis &axis, double &from) {
    auto delta = axis.ticksDelta;
    if (!(delta > 0) || isinf(delta)) {
        return 0;
    }

    from = ceil(axis.min / delta) * delta;
    auto to = floor(axis.max / delta) * delta;

    unsigned count = 0;
    while (count < axis.maxTicks && from + count * delta <= to) {
        count++;
    }
    return count;
}

// at least one tick (the plot can be smaller than one label, or have a negative
// size when the legend is wider than the widget)
static unsigned clampMaxTicks(int maxTicks) {
    return maxTicks > 0 ? (unsigned)maxTicks : 1;
}

////////////////////////////////////////////////////////////////////////////////

bool LineChartWidgetState::updateState() {
    WIDGET_STATE_START(LineChartWidget);

    WIDGET_STATE(flags.active, g_isActiveWidget);

    WIDGET_STATE(title, get(widgetCursor, widget->title));

    WIDGET_STATE(showTitleValue, get(widgetCursor, widget->showTitle));
    WIDGET_STATE(showLegendValue, get(widgetCursor, widget->showLegend));
    WIDGET_STATE(showXAxisValue, get(widgetCursor, widget->showXAxis));
    WIDGET_STATE(showYAxisValue, get(widgetCursor, widget->showYAxis));
    WIDGET_STATE(showGridValue, get(widgetCursor, widget->showGrid));

    if (widget->yAxisRangeOption == Y_AXIS_RANGE_OPTION_FIXED) {
        WIDGET_STATE(yAxisRangeFrom, get(widgetCursor, widget->yAxisRangeFrom));
        WIDGET_STATE(yAxisRangeTo, get(widgetCursor, widget->yAxisRangeTo));
    }

    WIDGET_STATE(markerValue, get(widgetCursor, widget->marker));

	if (widgetCursor.flowState) {
        auto executionState = (flow::LineChartWidgetComponenentExecutionState *)widgetCursor.flowState->componenentExecutionStates[widget->componentIndex];
        if (executionState && executionState->updated) {
            executionState->updated = false;
            hasPreviousState = false;
        }
    }

    WIDGET_STATE_END()
}

void LineChartWidgetState::render() {
    using namespace display;

    const WidgetCursor &widgetCursor = g_widgetCursor;
	auto widget = (const LineChartWidget*)widgetCursor.widget;

	if (!widgetCursor.flowState) {
        return;
    }

    auto executionState = (flow::LineChartWidgetComponenentExecutionState *)widgetCursor.flowState->componenentExecutionStates[widget->componentIndex];
    if (!executionState) {
        return;
    }

    auto component = (flow::LineChartWidgetComponenent *)widgetCursor.flowState->flow->components[widget->componentIndex];

	const Style* style = getStyle(widget->style);
    const Style* titleStyle = getStyle(widget->titleStyle);
	const Style* legendStyle = getStyle(widget->legendStyle);
	const Style* xAxisStyle = getStyle(widget->xAxisStyle);
	const Style* yAxisStyle = getStyle(widget->yAxisStyle);

    auto isActive = flags.active;

    auto showTitle = showTitleValue.toBool(nullptr);
    auto showLegend = showLegendValue.toBool(nullptr);
    auto showXAxis = showXAxisValue.toBool(nullptr);
    auto showYAxis = showYAxisValue.toBool(nullptr);
    auto showGrid = showGridValue.toBool(nullptr);

    Chart chart;

    chart.xAxis.position = AXIS_POSITION_X;
    chart.xAxis.valueType = AXIS_VALUE_TYPE_NUMBER;

    chart.yAxis.position = AXIS_POSITION_Y;
    chart.yAxis.valueType = AXIS_VALUE_TYPE_NUMBER;

    if (executionState->numPoints > 0) {
        chart.xAxis.min = FLT_MAX;
        chart.xAxis.max = -FLT_MAX;

        chart.yAxis.min = FLT_MAX;
        chart.yAxis.max = -FLT_MAX;

        for (uint32_t i = 0; i < executionState->numPoints; i++) {
            uint32_t pointIndex = (executionState->startPointIndex + i) % executionState->maxPoints;

            Value xValue = executionState->getX(pointIndex);
            auto x = xValue.toDouble(nullptr);
            if (x < chart.xAxis.min) chart.xAxis.min = x;
            if (x > chart.xAxis.max) chart.xAxis.max = x;
            if (i == 0) {
                chart.xAxis.valueType = xValue.getType() == VALUE_TYPE_DATE ? AXIS_VALUE_TYPE_DATE : AXIS_VALUE_TYPE_NUMBER;
            }

            if (widget->yAxisRangeOption == Y_AXIS_RANGE_OPTION_FLOATING) {
                for (uint32_t lineIndex = 0; lineIndex < executionState->numLines; lineIndex++) {
                    auto y = executionState->getY(pointIndex, lineIndex);
                    if (y < chart.yAxis.min) chart.yAxis.min = y;
                    if (y > chart.yAxis.max) chart.yAxis.max = y;
                }
            }
        }

        if (widget->yAxisRangeOption == Y_AXIS_RANGE_OPTION_FIXED) {
            chart.yAxis.min = yAxisRangeFrom.toDouble();
            chart.yAxis.max = yAxisRangeTo.toDouble();
        }
    } else {
        chart.xAxis.min = 0;
        chart.xAxis.max = 0;
        if (widget->yAxisRangeOption == Y_AXIS_RANGE_OPTION_FLOATING) {
            chart.yAxis.min = 0;
            chart.yAxis.max = 0;
        } else {
            chart.yAxis.min = yAxisRangeFrom.toDouble();
            chart.yAxis.max = yAxisRangeTo.toDouble();
        }
    }

    // also when the range is NaN or infinite
    if (!(chart.xAxis.min < chart.xAxis.max) || isinf(chart.xAxis.max - chart.xAxis.min)) {
        chart.xAxis.min = 0;
        chart.xAxis.max = 1;
    }

    if (!(chart.yAxis.min < chart.yAxis.max) || isinf(chart.yAxis.max - chart.yAxis.min)) {
        chart.yAxis.min = 0;
        chart.yAxis.max = 1;
    }

    // the labels of a style without a font are not drawn
    auto legendFont = styleGetFont(legendStyle);
    if (!legendFont) {
        showLegend = false;
    }
    auto xAxisFont = styleGetFont(xAxisStyle);
    if (!xAxisFont) {
        showXAxis = false;
    }
    auto yAxisFont = styleGetFont(yAxisStyle);
    if (!yAxisFont) {
        showYAxis = false;
    }

    Rect widgetRect = {
        0,
        0,
        widgetCursor.w,
        widgetCursor.h
    };

    int16_t marginLeft = widget->marginLeft + style->borderSizeLeft + MAX(style->borderRadiusTLX, style->borderRadiusBLX);
    int16_t marginTop = widget->marginTop + style->borderSizeTop + MAX(style->borderRadiusTLY, style->borderRadiusTRY);
    int16_t marginRight = widget->marginRight + style->borderSizeRight + MAX(style->borderRadiusTRX, style->borderRadiusBRX);
    int16_t marginBottom = widget->marginBottom + style->borderSizeBottom + MAX(style->borderRadiusBLY, style->borderRadiusBRY);

    // measure legend width
    static const unsigned LEGEND_ICON_WIDTH = 32;
    int legendWidth;
    int legendLineHeight = 0;
    if (showLegend) {
        int maxWidth = 0;

        for (uint32_t lineIndex = 0; lineIndex < executionState->numLines; lineIndex++) {
            static const size_t MAX_LINE_LABEL_LEN = 128;
            char text[MAX_LINE_LABEL_LEN + 1];
            executionState->lineLabels[lineIndex].toText(text, sizeof(text));
            if (*text == 0) {
                snprintf(text, sizeof(text), "Trace %d", (int)(lineIndex + 1));
            }

            auto width = measureStr(
                text, -1,
                legendFont,
                widgetRect.w - LEGEND_ICON_WIDTH
            );
            if (width > maxWidth) {
                maxWidth = width;
            }
        }

        legendWidth = LEGEND_ICON_WIDTH + maxWidth,
        legendLineHeight = legendFont.getHeight();
    } else {
        legendWidth = 0;
    }

    if (legendWidth > marginRight) {
        marginRight = legendWidth;
    }

    Rect gridRect;
    gridRect.x = widgetRect.x + marginLeft;
    gridRect.y = widgetRect.y + marginTop;
    gridRect.w = widgetRect.w - (marginLeft + marginRight);
    gridRect.h = widgetRect.h - (marginTop + marginBottom);

    // the label width is 0 when the axis style has no font (or no glyphs)
    int xAxisLabelWidth = xAxisFont ? measureStr("12345", -1, xAxisFont, gridRect.w) : 0;
    int xAxisMaxTicks = xAxisLabelWidth > 0 ? gridRect.w / xAxisLabelWidth : 0;
    if (chart.xAxis.valueType == AXIS_VALUE_TYPE_DATE) {
        xAxisMaxTicks /= 2;
    }
    chart.xAxis.maxTicks = clampMaxTicks(xAxisMaxTicks);

    chart.xAxis.rect.x = gridRect.x;
    chart.xAxis.rect.y = gridRect.y + gridRect.h;
    chart.xAxis.rect.w = gridRect.w;
    chart.xAxis.rect.h = widget->marginBottom;

    auto yAxisLabelHeight = yAxisFont ? yAxisFont.getHeight() * 1.25 : 0;
    chart.yAxis.maxTicks = clampMaxTicks(yAxisLabelHeight > 0 ? (int)round(gridRect.h / yAxisLabelHeight) : 0);

    chart.yAxis.rect.x = widgetRect.x + marginLeft - widget->marginLeft;
    chart.yAxis.rect.y = gridRect.y;
    chart.yAxis.rect.w = widget->marginLeft;
    chart.yAxis.rect.h = gridRect.h;

    calcAutoTicks(chart.xAxis);
    calcAutoTicks(chart.yAxis);

    auto savedClipRect = intersectClipRect(widgetCursor.x, widgetCursor.y, widgetCursor.w, widgetCursor.h);

	// clear background
    drawRectangle(widgetCursor.x, widgetCursor.y, widgetCursor.w, widgetCursor.h, style, isActive);

    // draw title
    if (showTitle) {
        static const size_t MAX_TITLE_LEN = 128;
        char text[MAX_TITLE_LEN + 1];
        title.toText(text, sizeof(text));
        if (*text) {
            drawText(
                text, -1,
                widgetCursor.x, widgetCursor.y, widgetCursor.w, marginTop,
                titleStyle,
                flags.active
            );
        }
    }

    // draw legend
    if (showLegend) {
        auto x = widgetCursor.x + gridRect.x + gridRect.w;
        auto y = widgetCursor.y + gridRect.y;
        auto w = marginRight;

        x = x + w - legendWidth;

        for (uint32_t lineIndex = 0; lineIndex < executionState->numLines; lineIndex++) {
            if (
                y + legendLineHeight >
                widgetCursor.y + gridRect.y + gridRect.h
            ) {
                break;
            }

            auto color = component->lines[lineIndex]->color;
            setColor(component->lines[lineIndex]->color);

            fillRect(
                x,
                y + (legendLineHeight - 2) / 2,
                x + LEGEND_ICON_WIDTH - 4,
                y + (legendLineHeight - 2) / 2 + 2
            );

            {
                // reused, the path keeps its memory between the draws
                static Path path;
                path.clear();
                path.arc(x + (LEGEND_ICON_WIDTH - 4) / 2.0f, y + legendLineHeight / 2.0f, 3, 3, 0, 6.2831853f);
                setColorByValue(getColorFromIndex(color));
                fillPath(path);
            }

            static const size_t MAX_LINE_LABEL_LEN = 128;
            char text[MAX_LINE_LABEL_LEN + 1];
            executionState->lineLabels[lineIndex].toText(text, sizeof(text));
            if (*text == 0) {
                snprintf(text, sizeof(text), "Trace %d", (int)(lineIndex + 1));
            }
            drawText(
                text,
                -1,
                x + LEGEND_ICON_WIDTH,
                y,
                legendWidth - LEGEND_ICON_WIDTH,
                legendLineHeight,
                legendStyle,
                false
            );

            y += legendLineHeight;
        }
    }

    // draw X axis
    if (showXAxis) {
        double from = 0;
        unsigned numTicks = getTicks(chart.xAxis, from);

        auto maxTextWidth = chart.xAxis.ticksDelta * chart.xAxis.scale;

        auto &axis = chart.xAxis;
        auto &rect = axis.rect;

        for (unsigned i = 0; i < numTicks; i++) {
            auto tick = from + i * axis.ticksDelta;

            auto x = axis.offset + tick * axis.scale;

            char textBuffer[128];

            char *text;
            int textLength;

            char *textDate = nullptr;
            int textDateLength = -1;

            int textWidth;
            if (axis.valueType == AXIS_VALUE_TYPE_NUMBER) {
                snprintf(textBuffer, sizeof(textBuffer), "%g", tick);
                text = textBuffer;
                textLength = -1;
                textWidth = measureStr(
                    text, textLength,
                    xAxisFont,
                    maxTextWidth
                );
            } else {
                Value value(tick, VALUE_TYPE_DATE);
                value.toText(textBuffer, sizeof(textBuffer));

                // date format: YYYY-MM-DD HH:MM:SS.000000

                // remove trailing zeros from time
                for (auto i = strlen(textBuffer) - 1; i >= 0; i--) {
                    if (textBuffer[i] == '0') {
                        textBuffer[i] = 0;
                    } else {
                        if (textBuffer[i] == '.') {
                            textBuffer[i] = 0;
                        }
                        break;
                    }
                }

                // get time part
                text = strchr(textBuffer, ' ') + 1;
                textLength = -1;

                // get date part
                textDate = textBuffer;
                textDateLength = text - textBuffer - 1;

                textWidth = measureStr(
                    text, textLength,
                    xAxisFont,
                    maxTextWidth
                );

                int textDateWidth = measureStr(
                    textDate, textDateLength,
                    xAxisFont,
                    maxTextWidth
                );

                textWidth = MAX(textWidth, textDateWidth);
            }

            auto xText = widgetCursor.x + (int)round(x - textWidth / 2);
            if (xText < widgetCursor.x) {
                xText = widgetCursor.x;
            }
            if (xText + textWidth > widgetCursor.x + widgetCursor.w) {
                textWidth = widgetCursor.x + widgetCursor.w - xText;
            }

            drawText(
                text, textLength,
                xText,
                widgetCursor.y + rect.y,
                textWidth,
                rect.h / (textDate ? 2 : 1),
                xAxisStyle,
                flags.active
            );

            if (i == 0 && textDate) {
                drawText(
                    textDate, textDateLength,
                    xText,
                    widgetCursor.y + rect.y + rect.h / 2,
                    textWidth,
                    rect.h / 2,
                    xAxisStyle,
                    flags.active
                );
            }
        }
    }

    // draw Y axis
    if (showYAxis) {
        double from = 0;
        unsigned numTicks = getTicks(chart.yAxis, from);

        auto &axis = chart.yAxis;
        auto &rect = axis.rect;

        for (unsigned i = 0; i < numTicks; i++) {
            auto tick = from + i * axis.ticksDelta;

            auto y = axis.offset + tick * axis.scale;

            char text[128];
            snprintf(text, sizeof(text), "%g", tick);

            auto yText = widgetCursor.y + (int)roundf(y - yAxisFont.getHeight() / 2);
            auto hText = yAxisFont.getHeight();
            if (yText < widgetCursor.y) {
                yText = widgetCursor.y;
            }
            if (yText + hText > widgetCursor.y + widgetCursor.h) {
                hText = widgetCursor.y + widgetCursor.h - yText;
            }

            drawText(
                text, -1,
                widgetCursor.x + rect.x,
                yText,
                rect.w,
                hText,
                yAxisStyle,
                flags.active
            );
        }
    }

    // draw grid
    if (showGrid) {
        setColor(style->borderColor);

        {
            // vertical lines
            double from = 0;
            unsigned numTicks = getTicks(chart.xAxis, from);
            for (unsigned i = 0; i < numTicks; i++) {
                auto tick = from + i * chart.xAxis.ticksDelta;
                auto x = chart.xAxis.offset + tick * chart.xAxis.scale;

                drawVLine(widgetCursor.x + (int)round(x), widgetCursor.y + gridRect.y, gridRect.h - 1);
            }
        }

        {
            // horizontal lines
            double from = 0;
            unsigned numTicks = getTicks(chart.yAxis, from);
            for (unsigned i = 0; i < numTicks; i++) {
                auto tick = from + i * chart.yAxis.ticksDelta;
                auto y = chart.yAxis.offset + tick * chart.yAxis.scale;

                drawHLine(widgetCursor.x + gridRect.x, widgetCursor.y +(int)round(y), gridRect.w - 1);
            }
        }
    }

    // draw lines
    {
        // reused, the path keeps its memory between the draws
        static Path path;

        for (uint32_t lineIndex = 0; lineIndex < executionState->numLines; lineIndex++) {
            path.clear();

            for (uint32_t i = 0; i < executionState->numPoints; i++) {
                uint32_t pointIndex = (executionState->startPointIndex + i) % executionState->maxPoints;

                Value xValue = executionState->getX(pointIndex);
                auto x = chart.xAxis.offset + xValue.toDouble(nullptr) * chart.xAxis.scale;

                auto y = chart.yAxis.offset + executionState->getY(pointIndex, lineIndex) * chart.yAxis.scale;

                path.lineTo((float)(widgetCursor.x + x), (float)(widgetCursor.y + y));
            }

            setColorByValue(getColorFromIndex(component->lines[lineIndex]->color));
            strokePath(path, component->lines[lineIndex]->width);
        }
    }

    // draw marker
    int err;
    double marker = markerValue.toDouble(&err);
    if (err == 0) {
        const Style* markerStyle = getStyle(widget->markerStyle);
        setColor(markerStyle->borderColor);
        auto x = widgetCursor.x + (int)round(chart.xAxis.offset + marker * chart.xAxis.scale);
        if (x >= widgetCursor.x && x < widgetCursor.x + widgetCursor.w) {
            drawVLine(x, widgetCursor.y + gridRect.y, gridRect.h - 1);
        }
    }

    restoreClipRect(savedClipRect);
}

} // namespace gui
} // namespace eez

#endif // EEZ_OPTION_GUI
