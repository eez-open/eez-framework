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

#include <math.h>
#include <string.h>

#include <eez/core/alloc.h>
#include <eez/core/util.h>
#include <eez/core/utf8.h>

#include <eez/gui/gui.h>
#include <eez/gui/data.h>

#include <eez/gui/widgets/input.h>
#include <eez/gui/widgets/text.h>

#include <eez/flow/private.h>

namespace eez {
namespace gui {

static const size_t MAX_TEXT_LEN = 128;

// The parameters are evaluated with the widget cursor every time (not cached
// per component), because the same Input widget can be rendered several times
// inside a List or Grid with different parameters for each item.

int getInputWidgetNumRanges(const gui::WidgetCursor &widgetCursor) {
	auto widget = (const InputWidget*)widgetCursor.widget;
	if (!widget->ranges || !(widget->flags & INPUT_WIDGET_TYPE_NUMBER)) {
		return 0;
	}
	Value ranges = get(widgetCursor, widget->ranges);
	return ranges.isArray() ? (int)ranges.getArray()->arraySize : 0;
}

// the element of the array, undefined if it has no such element
static Value getArrayElement(const Value &arrayValue, int index) {
	auto array = arrayValue.getArray();
	return index >= 0 && index < (int)array->arraySize ? array->values[index] : Value();
}

Value getInputWidgetRangeName(const gui::WidgetCursor &widgetCursor, int range) {
	auto widget = (const InputWidget*)widgetCursor.widget;
	Value ranges = get(widgetCursor, widget->ranges);
	return ranges.isArray() ? getArrayElement(ranges, range) : Value();
}

int getInputWidgetRange(const gui::WidgetCursor &widgetCursor) {
	auto widget = (const InputWidget*)widgetCursor.widget;
	int numRanges = getInputWidgetNumRanges(widgetCursor);
	if (numRanges == 0) {
		return -1;
	}
	int err;
	int range = get(widgetCursor, widget->range).toInt32(&err);
	return !err && range >= 0 && range < numRanges ? range : -1;
}

void setInputWidgetRange(const gui::WidgetCursor &widgetCursor, int range) {
	auto widget = (const InputWidget*)widgetCursor.widget;
	set(widgetCursor, widget->range, Value(range));
}

// a parameter of the number: its value, or its element for the range
static Value getInputWidgetParam(const gui::WidgetCursor &widgetCursor, int16_t param, int range) {
	auto value = get(widgetCursor, param);
	if (value.isArray()) {
		return getArrayElement(value, range == INPUT_WIDGET_SELECTED_RANGE ? getInputWidgetRange(widgetCursor) : range);
	}
	return value;
}

Unit getInputWidgetUnit(const gui::WidgetCursor &widgetCursor, int range) {
	auto unitValue = getInputWidgetParam(widgetCursor, ((const InputWidget*)widgetCursor.widget)->unit, range);
	if (unitValue.isString()) {
		return getUnitFromName(unitValue.getString());
	} else {
		return UNIT_NONE;
	}
}

static Value getInputWidgetNumberParam(const gui::WidgetCursor &widgetCursor, int16_t param, int range) {
	auto unit = getInputWidgetUnit(widgetCursor, range);
	auto value = getInputWidgetParam(widgetCursor, param, range);
	return Value(value.toFloat() * getUnitFactor(unit), getBaseUnit(unit));
}

bool getInputWidgetIsPassword(const gui::WidgetCursor &widgetCursor) {
	auto widget = (const InputWidget*)widgetCursor.widget;
	return (widget->flags & INPUT_WIDGET_PASSWORD_FLAG) != 0;
}

Value getInputWidgetMin(const gui::WidgetCursor &widgetCursor, int range) {
	return getInputWidgetNumberParam(widgetCursor, ((const InputWidget*)widgetCursor.widget)->min, range);
}

Value getInputWidgetMax(const gui::WidgetCursor &widgetCursor, int range) {
	return getInputWidgetNumberParam(widgetCursor, ((const InputWidget*)widgetCursor.widget)->max, range);
}

Value getInputWidgetDefaultValue(const gui::WidgetCursor &widgetCursor, int range) {
	return getInputWidgetNumberParam(widgetCursor, ((const InputWidget*)widgetCursor.widget)->defaultValue, range);
}

Value getInputWidgetPrecision(const gui::WidgetCursor &widgetCursor, int range) {
	return getInputWidgetNumberParam(widgetCursor, ((const InputWidget*)widgetCursor.widget)->precision, range);
}

Unit getInputWidgetDisplayUnit(const gui::WidgetCursor &widgetCursor) {
	auto widget = (const InputWidget*)widgetCursor.widget;
	if (widget->displayUnit) {
		auto unitValue = get(widgetCursor, widget->displayUnit);
		if (unitValue.isString()) {
			Unit unit = getUnitFromName(unitValue.getString());
			if (unit != UNIT_UNKNOWN) {
				return unit;
			}
		}
	}
	return getInputWidgetUnit(widgetCursor);
}

static bool hasUnit(Unit unit) {
	return unit != UNIT_NONE && unit != UNIT_UNKNOWN;
}

// Display unit "auto": the number in the unit that fits it, with its own
// decimals (500 us, 370 mV), e.g. the timebase of a scope
static bool isInputWidgetDisplayUnitAuto(const gui::WidgetCursor &widgetCursor) {
	auto widget = (const InputWidget*)widgetCursor.widget;
	if (!widget->displayUnit) {
		return false;
	}
	auto unitValue = get(widgetCursor, widget->displayUnit);
	return unitValue.isString() && strcmp(unitValue.getString(), "auto") == 0;
}

Value getInputWidgetShownValue(const gui::WidgetCursor &widgetCursor, const Value &data) {
	if (isInputWidgetDisplayUnitAuto(widgetCursor)) {
		// without the fixed decimals of the data (a module field with a
		// resolution)
		if (data.isFloat()) {
			return Value(data.getFloat(), data.getUnit());
		}
		if (data.isDouble()) {
			Value result(data.getDouble(), VALUE_TYPE_DOUBLE);
			result.unit = data.unit;
			return result;
		}
		return data;
	}

	Unit unit = getInputWidgetDisplayUnit(widgetCursor);

	// the unit getValueInUnit shows the data in
	Unit dataUnit = data.getUnit();
	Unit shownUnit = hasUnit(unit) && (!hasUnit(dataUnit) || getBaseUnit(dataUnit) == getBaseUnit(unit)) ? unit : dataUnit;

	// the precision (in the base unit) in that unit
	double precision = getInputWidgetPrecision(widgetCursor).toDouble();
	if (precision > 0 && hasUnit(shownUnit)) {
		precision /= getUnitFactor(shownUnit);
	}

	return getValueInUnit(data, unit, precision);
}

Value getInputWidgetInfo(const gui::WidgetCursor &widgetCursor, int range) {
	return getInputWidgetParam(widgetCursor, ((const InputWidget*)widgetCursor.widget)->info, range);
}

// set while InputWidgetState::updateState reads the data: the string is
// returned without a copy, the state copies it only when it is changed
static bool g_readStringInPlace;

Value getInputWidgetData(const gui::WidgetCursor &widgetCursor, const Value &dataValue) {
	auto widget = (const InputWidget*)widgetCursor.widget;

	if (widget->flags & INPUT_WIDGET_TYPE_NUMBER) {
		auto unit = getInputWidgetUnit(widgetCursor);
		float factor = getUnitFactor(unit);
		auto baseUnit = getBaseUnit(unit);
		// the decimals of the data (a module field with a resolution) are kept
		// when the number isn't converted
		uint16_t options = 0;
		if (factor == 1.0f && (dataValue.isFloat() || dataValue.isDouble())) {
			options = dataValue.getOptions() & (FLOAT_OPTIONS_FIXED_DECIMALS | FLOAT_OPTIONS_SET_NUM_FIXED_DECIMALS(7));
		}
    	return Value(dataValue.toFloat() * factor, baseUnit, options);
	} else if (dataValue.isString()) {
		if (g_readStringInPlace) {
			return dataValue;
		}
		// a copy: the string of the data can be in a buffer that is reused
		const char *str = dataValue.getString();
        return Value::makeStringRef(str ? str : "", -1, 0xa3d4f1d4);
	} else {
		// a number is shown as its text, undefined and null as an empty text
		return dataValue.toString(0xa3d4f1d4);
	}
}

bool InputWidgetState::updateState() {
    WIDGET_STATE_START(InputWidget);

	WIDGET_STATE(styleId, overrideStyle(widgetCursor, widget->style));

	WIDGET_STATE(flags.active, g_isActiveWidget);
	WIDGET_STATE(flags.focused, isFocusWidget(widgetCursor));
	WIDGET_STATE(flags.disabled, isWidgetActionDisabled(widgetCursor));

	auto stateStyle = getWidgetStateStyle(getStyle(styleId), flags.active, flags.focused, getDisabledStateFlag(flags.disabled));
	const Style *style = stateStyle.style;

	WIDGET_STATE(blinkOpacity, styleIsBlink(style) || isBlinking(widgetCursor, widget->data) ? g_blinkOpacity : 255);
	WIDGET_STATE(color, g_hooks.overrideStyleColor(widgetCursor, style));

	// the edit value that isn't set yet (AppContext::getFocusEditValue), else
	// the data. A string is compared where it is (no copy in every frame),
	// WIDGET_STATE copies it only when it is changed
	Value newData;
	if (!widgetCursor.appContext->getFocusEditValue(widgetCursor, widget->data, newData)) {
		g_readStringInPlace = true;
		newData = get(widgetCursor, widget->data);
		g_readStringInPlace = false;
	}
	WIDGET_STATE(data, newData);

	if (widget->flags & INPUT_WIDGET_TYPE_NUMBER) {
		WIDGET_STATE(shownData, getInputWidgetShownValue(widgetCursor, data));
	}

	if (widget->label) {
		WIDGET_STATE(label, get(widgetCursor, widget->label));
	}
	if (widget->ranges) {
		WIDGET_STATE(rangeName, getInputWidgetRangeName(widgetCursor, getInputWidgetRange(widgetCursor)));
	}
	if (widget->icon) {
		WIDGET_STATE(icon, get(widgetCursor, widget->icon));
	}
	if (widget->trailingIcon) {
		WIDGET_STATE(trailingIcon, get(widgetCursor, widget->trailingIcon));
	}

    WIDGET_STATE_END()
}

// with a label or an icon: drawn by drawValueParts
static bool usesValueParts(const InputWidget *widget) {
	return widget->label != 0 || widget->icon != 0 || widget->trailingIcon != 0;
}

// the texts of the parts drawValueParts draws, next to the text of the value
struct ValuePartsTexts {
	char label[MAX_TEXT_LEN + 1];
	char rangeName[32];
	// an icon: one character, with a font tag at most
	char icon[32];
	char trailingIcon[32];
};

// The parts drawValueParts draws (usesValueParts): the label with the name of
// the range, the text of the value (it can be split into the number and the
// unit), the icons.
static void getValueParts(const InputWidget *widget, char *text, bool isNumber, const Value &label, const Value &rangeName, const Value &icon, const Value &trailingIcon, ValuePartsTexts &texts, ValueParts &parts) {
	parts.unitInLabelFont = (widget->flags & INPUT_WIDGET_SMALL_UNIT_FLAG) != 0;
	if (isNumber && parts.unitInLabelFont) {
		splitValueAndUnit(text, parts.value, parts.valueLength, parts.unit, parts.unitLength);
	} else {
		parts.value = text;
	}
	if (widget->label) {
		label.toText(texts.label, sizeof(texts.label));
		parts.label = texts.label;
	}
	if (rangeName.getType() != VALUE_TYPE_UNDEFINED) {
		rangeName.toText(texts.rangeName, sizeof(texts.rangeName));
		parts.labelNote = texts.rangeName;
	}
	parts.labelStyle = widget->labelStyle ? getStyle(widget->labelStyle) : nullptr;
	parts.labelLeft = (widget->flags & INPUT_WIDGET_LABEL_LEFT_FLAG) != 0;

	if (widget->icon && icon.getType() != VALUE_TYPE_UNDEFINED) {
		icon.toText(texts.icon, sizeof(texts.icon));
		parts.icon = texts.icon;
	}
	parts.iconStyle = widget->iconStyle ? getStyle(widget->iconStyle) : nullptr;
	if (widget->trailingIcon && trailingIcon.getType() != VALUE_TYPE_UNDEFINED) {
		trailingIcon.toText(texts.trailingIcon, sizeof(texts.trailingIcon));
		parts.trailingIcon = texts.trailingIcon;
	}
	parts.trailingIconStyle = widget->trailingIconStyle ? getStyle(widget->trailingIconStyle) : nullptr;
}

int InputWidget_getBaseline(const WidgetCursor &widgetCursor, int h) {
	auto widget = (const InputWidget *)widgetCursor.widget;
	const Style *style = getStyle(overrideStyle(widgetCursor, widget->style));

	if (usesValueParts(widget)) {
		// the value, the name of the range and the icons don't move the baseline
		ValuePartsTexts texts;
		Value label = widget->label ? get(widgetCursor, widget->label) : Value();
		ValueParts parts;
		char text[1] = { 0 };
		getValueParts(widget, text, false, label, Value(), Value(), Value(), texts, parts);
		return getValuePartsBaseline(parts, style, h);
	}

	return getTextBaseline(style, h);
}

void InputWidgetState::render() {
    const WidgetCursor &widgetCursor = g_widgetCursor;

	auto widget = (const InputWidget*)widgetCursor.widget;

	auto stateStyle = getWidgetStateStyle(getStyle(styleId), flags.active, flags.focused, getDisabledStateFlag(flags.disabled));
	const Style *style = stateStyle.style;

	// in a row only the value blinks (ValueParts::blinkOpacity)
	bool isRow = isValuePartsRow(widget->label && (widget->flags & INPUT_WIDGET_LABEL_LEFT_FLAG), widget->icon != 0, widget->trailingIcon != 0);
	BlinkOpacity blinkOpacityScope(isRow ? 255 : blinkOpacity);

	uint16_t overrideColor = color;
	uint16_t overrideBackgroundColor = style->backgroundColor;

	char text[MAX_TEXT_LEN + 1];
	bool isNumber = false;
	if (widget->flags & INPUT_WIDGET_TYPE_NUMBER) {
		shownData.toText(text, sizeof(text));
		if (shownData.isFloat() || shownData.isDouble()) {
			isNumber = true;
			// the decimals in groups of three
			display::groupDecimals(text, sizeof(text));
		}
	} else {
		data.toText(text, sizeof(text));
	}

	if ((widget->flags & INPUT_WIDGET_TYPE_TEXT) && (widget->flags & INPUT_WIDGET_PASSWORD_FLAG)) {
		// one * for each character (UTF-8 continuation bytes are skipped)
		int n = 0;
		for (int i = 0; text[i]; i++) {
#if UTF8_SUPPORT
			if (((uint8_t)text[i] & 0xC0) == 0x80) {
				continue;
			}
#endif
			text[n++] = '*';
		}
		text[n] = 0;
	}

	if (usesValueParts(widget)) {
		ValuePartsTexts texts;
		ValueParts parts;
		getValueParts(widget, text, isNumber, label, rangeName, icon, trailingIcon, texts, parts);

		// the label and the icons in the states of the widget too
		unsigned otherStates = getDisabledStateFlag(flags.disabled);
		if (parts.labelStyle) {
			parts.labelStyle = getWidgetStateStyle(parts.labelStyle, flags.active, flags.focused, otherStates).style;
		}
		if (parts.iconStyle) {
			parts.iconStyle = getWidgetStateStyle(parts.iconStyle, flags.active, flags.focused, otherStates).style;
		}
		if (parts.trailingIconStyle) {
			parts.trailingIconStyle = getWidgetStateStyle(parts.trailingIconStyle, flags.active, flags.focused, otherStates).style;
		}

		// (a label with the name of a range has no room for it)
		if (flags.focused && parts.label && !parts.labelNote) {
			parts.labelIcon = widgetCursor.appContext->getFocusIcon(widgetCursor, parts.labelIconStyle);
		}

		if (isRow) {
			parts.blinkOpacity = blinkOpacity;
		}

		drawValueParts(
			parts,
			widgetCursor.x, widgetCursor.y, widgetCursor.w, widgetCursor.h,
			style,
			stateStyle.active,
			&overrideColor, &overrideBackgroundColor,
			true // useSmallerFontIfDoesNotFit
		);
	} else {
		drawText(
			text, -1,
			widgetCursor.x, widgetCursor.y, widgetCursor.w, widgetCursor.h,
			style,
			stateStyle.active,
			&overrideColor, &overrideBackgroundColor,
			true // useSmallerFontIfDoesNotFit
		);
	}

	if (flags.focused) {
		drawFocusRing(widgetCursor.x, widgetCursor.y, widgetCursor.w, widgetCursor.h, style);
	}
}

} // namespace gui
} // namespace eez

#endif // EEZ_OPTION_GUI
