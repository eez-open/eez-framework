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

#include <eez/core/sound.h>
#include <eez/core/util.h>

#include <eez/gui/gui.h>
#include <eez/gui/widgets/drop_down_list.h>

namespace eez {
namespace gui {

// The same options: the same array or arrays with equal elements (an
// expression makes a new array every time it is evaluated).
static bool isSameOptions(const Value &a, const Value &b) {
	if (a == b) {
		return true;
	}
	if (!a.isArray() || !b.isArray()) {
		return false;
	}
	auto arrayA = a.getArray();
	auto arrayB = b.getArray();
	if (arrayA->arraySize != arrayB->arraySize) {
		return false;
	}
	for (uint32_t i = 0; i < arrayA->arraySize; i++) {
		if (arrayA->values[i] != arrayB->values[i]) {
			return false;
		}
	}
	return true;
}

bool DropDownListWidgetState::updateState() {
    WIDGET_STATE_START(DropDownListWidget);

	WIDGET_STATE(flags.active, g_isActiveWidget);
	WIDGET_STATE(data, get(widgetCursor, widget->data));
	Value newOptions = get(widgetCursor, widget->options);
	if (!hasPreviousState || !isSameOptions(options, newOptions)) {
		hasPreviousState = false;
		options = newOptions;
	}
	WIDGET_STATE(label, widget->label ? get(widgetCursor, widget->label) : Value());
	WIDGET_STATE(icon, widget->icon ? get(widgetCursor, widget->icon) : Value());

    WIDGET_STATE_END()
}

void DropDownListWidgetState::render() {
    const WidgetCursor &widgetCursor = g_widgetCursor;
    auto widget = (const DropDownListWidget *)widgetCursor.widget;
    auto stateStyle = getWidgetStateStyle(getStyle(widget->style), flags.active);
    const Style *style = stateStyle.style;

    int x1 = widgetCursor.x;
    int y1 = widgetCursor.y;
    int x2 = widgetCursor.x + widgetCursor.w - 1;
    int y2 = widgetCursor.y + widgetCursor.h - 1;

    // only the icon, as a Text widget draws its text
    if (widget->icon) {
        char iconText[64] = { 0 };
        if (icon.getType() != VALUE_TYPE_UNDEFINED) {
            icon.toText(iconText, sizeof(iconText));
        }
        drawText(iconText, -1, x1, y1, widgetCursor.w, widgetCursor.h, style, stateStyle.active);
        return;
    }

    // a row in the label style: the label at the left, the box at the right
    // inside the padding of the label style
    if (widget->label) {
        Style plainLabelStyle;
        const Style *labelStyle;
        if (widget->labelStyle) {
            // (the row is not drawn pressed, the box is)
            labelStyle = getStyle(widget->labelStyle);
        } else {
            // the font and the color of the box, without the box
            plainLabelStyle = *style;
            plainLabelStyle.borderSizeTop = plainLabelStyle.borderSizeRight = plainLabelStyle.borderSizeBottom = plainLabelStyle.borderSizeLeft = 0;
            plainLabelStyle.paddingTop = plainLabelStyle.paddingRight = plainLabelStyle.paddingBottom = plainLabelStyle.paddingLeft = 0;
            plainLabelStyle.backgroundColor = TRANSPARENT_COLOR_INDEX;
            plainLabelStyle.flags = (plainLabelStyle.flags & ~STYLE_FLAGS_HORZ_ALIGN_MASK) | STYLE_FLAGS_HORZ_ALIGN_LEFT;
            labelStyle = &plainLabelStyle;
        }

        char labelText[64] = { 0 };
        if (label.getType() != VALUE_TYPE_UNDEFINED) {
            label.toText(labelText, sizeof(labelText));
        }
        drawText(labelText, -1, x1, y1, widgetCursor.w, widgetCursor.h, labelStyle, false);

        // the content box of the row
        x1 += labelStyle->borderSizeLeft + labelStyle->paddingLeft;
        y1 += labelStyle->borderSizeTop + labelStyle->paddingTop;
        x2 -= labelStyle->borderSizeRight + labelStyle->paddingRight;
        y2 -= labelStyle->borderSizeBottom + labelStyle->paddingBottom;

        int contentWidth = x2 - x1 + 1;
        int boxWidth = widget->boxWidth > 0 ? widget->boxWidth : contentWidth / 2;
        if (boxWidth < contentWidth) {
            x1 = x2 - boxWidth + 1;
        }
    }

    drawBorderAndBackground(x1, y1, x2, y2, style, getStyleBackgroundColor(style, stateStyle.active));

    double x = x1;
    double y = y1;
    double w = x2 - x1 + 1;
    double h = y2 - y1 + 1;

	char text[64] = { 0 };

	if (options.isArray()) {
        auto array = options.getArray();
		if (data.getInt() >= 0 && data.getInt() < (int)array->arraySize) {
            const Value &value = array->values[data.getInt()];
			value.toText(text, sizeof(text));
		}
	}

	drawText(
		text,
		-1,
		x,
		y,
		w - h + (2 * h) / 6,
		h,
		style,
		stateStyle.active,
		nullptr, nullptr,
		false, -1, 0,
		true
	);

    // drow V icon on the right
    x += w - h;
    w = h;

    x += (2 * h) / 6.0;
    y += (4 * h) / 10.0;
    w -= (2 * h) / 3.0;
    h -= (4 * h) / 5.0;

    float points[] = {
        (float)x, (float)y,
        (float)(x + w / 2), (float)(y + h),
        (float)(x + w), (float)y
    };
    display::setColorByValue(display::getColorFromIndex(style->color));
    display::drawPolyline(points, 3, (float)(h / 3.0));
}

bool DropDownListWidgetState::hasOnTouch() {
    return true;
}

// The drop down list whose options are open and the options at the time they
// were opened (the popup shows them, it doesn't evaluate the options of the
// widget again).
static WidgetCursor g_dropDownListWidgetCursor;
static Value g_dropDownListOptions;

static void enumDefinitionFunc(DataOperationEnum operation, const WidgetCursor &widgetCursor, Value &value) {
	if (g_dropDownListOptions.isArray()) {
        auto array = g_dropDownListOptions.getArray();
		if (widgetCursor.cursor >= 0 && widgetCursor.cursor < (int)array->arraySize) {
			if (operation == DATA_OPERATION_GET_LABEL) {
				value = array->values[widgetCursor.cursor];
			} else if (operation == DATA_OPERATION_GET_VALUE) {
				value = widgetCursor.cursor;
			}
		}
	}
}

static WidgetCursor g_foundDropDownList;

static void findDropDownListStep() {
	if (!g_foundDropDownList && g_widgetCursor == g_dropDownListWidgetCursor && g_widgetCursor.appContext == g_dropDownListWidgetCursor.appContext) {
		g_foundDropDownList = g_widgetCursor;
	}
}

// The list is closed before the data is set: a page that the data handler or
// the action opens (e.g. an error message) stays open. The data is set and the
// action is executed with the cursor of the drop down list as it is now: its
// flow state from the time the options were opened can be freed (a restart of
// the flow, e.g. after a flow error of a module). Nothing is set when the drop
// down list is not shown anymore.
static void onSet(uint16_t value) {
    int intValue = (int)value;

	g_foundDropDownList = WidgetCursor();
	forEachWidget(findDropDownListStep);
	WidgetCursor widgetCursor = g_foundDropDownList;
	g_foundDropDownList = WidgetCursor();

	g_dropDownListWidgetCursor.appContext->popPage();
	g_dropDownListOptions = Value();

	if (widgetCursor) {
		auto widget = (const DropDownListWidget *)widgetCursor.widget;
		set(widgetCursor, widget->data, intValue);
		executeAction(widgetCursor, widget->action, &intValue);
	}
}

WidgetTouchKind DropDownListWidgetState::getTouchKind() {
    return WIDGET_TOUCH_KIND_CLICK;
}

void DropDownListWidgetState::onTouch(const WidgetCursor &widgetCursor, Event &touchEvent) {
	if (touchEvent.type == EVENT_TYPE_TOUCH_UP) {
		g_dropDownListWidgetCursor = widgetCursor;
		g_dropDownListOptions = options;
        sound::playClick();
		SelectFromEnumPage::pushSelectFromEnumPage(widgetCursor.appContext, enumDefinitionFunc, data.getInt(), nullptr, onSet, false, false);
	}
}


} // namespace gui
} // namespace eez

#endif // EEZ_OPTION_GUI
