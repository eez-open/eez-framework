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

#include <eez/flow/private.h>

namespace eez {
namespace gui {

struct InputWidget : public Widget {
	uint16_t flags;
	// min, max, precision, unit, info and defaultValue: one value, or an array
	// with a value for each of the ranges
	int16_t min;
	int16_t max;
    int16_t precision;
	int16_t unit;
	// the selected range: an index of ranges (used only with ranges)
	int16_t range;
	int16_t info;
	int16_t defaultValue;
	// a number Input is shown in this unit (a string such as "mA", 0 if not
	// set: in unit) with the decimals of its precision, see getValueInUnit
	int16_t displayUnit;
	// a text above the value, or left of it with INPUT_WIDGET_LABEL_LEFT_FLAG
	// (a flow expression, 0 if not set), in labelStyle (0: the widget style),
	// see drawValueParts
	int16_t label;
	int16_t labelStyle;
	// an icon at the left, before the label, and one at the right, after the
	// value (a row of a settings group): a text in the font of its style
	// (flow expressions, 0 if not set; the styles 0: the widget style), see
	// ValueParts
	int16_t icon;
	int16_t iconStyle;
	int16_t trailingIcon;
	int16_t trailingIconStyle;
	// The ranges of a number: an array of their names, not an array or an empty
	// one: the Input has no ranges (e.g. one of the Inputs of a List), 0 if not
	// set. The name of the selected range is shown with the label
	// (ValueParts::labelNote), there is no focus icon then. The keypad selects
	// the range together with the value.
	int16_t ranges;
};

struct InputWidgetState : public WidgetState {
	WidgetStateFlags flags;
	Value data;
	// a number: data as it is shown (getInputWidgetShownValue), it changes
	// also with the display unit and the precision
	Value shownData;
	Value label;
	// the name of the selected range
	Value rangeName;
	Value icon;
	Value trailingIcon;
	// style after overrideStyle and the text color after the
	// overrideStyleColor hook
	int styleId;
	uint16_t color;
	// g_blinkOpacity while the widget blinks, else 255 (see BlinkOpacity)
	uint8_t blinkOpacity;

    bool updateState() override;
	void render() override;
};

static const uint16_t INPUT_WIDGET_TYPE_TEXT = 0x0001;
static const uint16_t INPUT_WIDGET_TYPE_NUMBER = 0x0002;
static const uint16_t INPUT_WIDGET_PASSWORD_FLAG = 0x0100;
// the label is left of the value (ValueParts::labelLeft)
static const uint16_t INPUT_WIDGET_LABEL_LEFT_FLAG = 0x0200;
// a number with a label: the unit in the font of the label
// (ValueParts::unitInLabelFont)
static const uint16_t INPUT_WIDGET_SMALL_UNIT_FLAG = 0x0400;

bool getInputWidgetIsPassword(const gui::WidgetCursor &widgetCursor);

// The ranges of a number Input: their count (0: it has no ranges), the name of
// a range, the selected range (-1 if it isn't one of them).
int getInputWidgetNumRanges(const gui::WidgetCursor &widgetCursor);
Value getInputWidgetRangeName(const gui::WidgetCursor &widgetCursor, int range);
int getInputWidgetRange(const gui::WidgetCursor &widgetCursor);
// (the action of the Input is not executed)
void setInputWidgetRange(const gui::WidgetCursor &widgetCursor, int range);

// The parameters of a number for the range of the Input (min, max, default
// value, precision, unit and info can be arrays with a value for each range),
// or for the selected one.
static const int INPUT_WIDGET_SELECTED_RANGE = -1;

Value getInputWidgetMin(const gui::WidgetCursor &widgetCursor, int range = INPUT_WIDGET_SELECTED_RANGE);
Value getInputWidgetMax(const gui::WidgetCursor &widgetCursor, int range = INPUT_WIDGET_SELECTED_RANGE);

Value getInputWidgetDefaultValue(const gui::WidgetCursor &widgetCursor, int range = INPUT_WIDGET_SELECTED_RANGE);

Value getInputWidgetPrecision(const gui::WidgetCursor &widgetCursor, int range = INPUT_WIDGET_SELECTED_RANGE);

Unit getInputWidgetUnit(const gui::WidgetCursor &widgetCursor, int range = INPUT_WIDGET_SELECTED_RANGE);

// the display unit, or the unit when it is not set
Unit getInputWidgetDisplayUnit(const gui::WidgetCursor &widgetCursor);

// The number data (in the base unit, see getInputWidgetData) as the Input shows
// it: in the display unit with the decimals of the precision (getValueInUnit),
// or with the display unit "auto" in the unit that fits it, with its own
// decimals.
Value getInputWidgetShownValue(const gui::WidgetCursor &widgetCursor, const Value &data);

Value getInputWidgetInfo(const gui::WidgetCursor &widgetCursor, int range = INPUT_WIDGET_SELECTED_RANGE);

Value getInputWidgetData(const gui::WidgetCursor &widgetCursor, const Value &dataValue);

// The y of the baseline of the value the Input widget widgetCursor.widget shows
// in a box of the height h, from the top of the box; -1 if its style has no
// font.
int InputWidget_getBaseline(const WidgetCursor &widgetCursor, int h);

} // namespace gui
} // namespace eez
