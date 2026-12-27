/*
 * eez-framework tests: interactive widgets, UpDown, ScrollBar, Input, Roller,
 * Switch, Slider, DropDownList, Checkbox, Radio (pages w_updown, w_sbar,
 * w_input, w_roller, w_switch, w_ddl, w_check).
 */

#include <math.h>

#include "wtest.h"

#include <eez/flow/flow.h>
#include <eez/flow/flow_defs_v3.h>
#include <eez/gui/widgets/input.h>

using namespace eez;
using namespace eez::gui;
using namespace wt;

namespace {

// w_updown: 200x50, buttons 26 px (font height) on both sides
const int UD[] = { 10, 10, 200, 50 };

// w_sbar: 300x40, buttons 40 px, track 220 px, thumb 40 px (min = button size)
const int SB[] = { 10, 10, 300, 40 };

// w_input
const int IN_TEXT[] = { 10, 10, 200, 40 };
const int IN_PW[] = { 10, 60, 200, 40 };
const int IN_NUM[] = { 10, 110, 200, 40 };
const int IN_PW2[] = { 10, 160, 200, 40 };
// w_e in A shown in mA with the precision 0.0005 A, a reference text (w_str)
const int IN_SHOWN[] = { 10, 210, 200, 40 };
const int IN_REF[] = { 250, 210, 200, 40 };
// w_e in A with the precision 0.00001 A
const int IN_DECIMALS[] = { 10, 260, 200, 40 };
// w_e in A, the display unit "auto"
const int IN_AUTO[] = { 10, 360, 200, 40 };

// w_roller: items 26 px high, the selected one in the middle (y + 87 .. y + 113)
const int RO_NAT[] = { 10, 10, 120, 200 };
const int RO_FLOW[] = { 200, 10, 120, 200 };

// w_switch: switch (padding 2) and slider (padding 2)
const int SW[] = { 10, 10, 100, 40 };
const int SL[] = { 10, 100, 300, 40 };

// w_ddl
const int DL[] = { 10, 10, 200, 40 };
// only the icon (w_str)
const int DL_ICON[] = { 10, 60, 60, 40 };
// native data (w_ddl_sel)
const int DL_NAT[] = { 10, 110, 200, 40 };

// w_check: check boxes and radio buttons (white on black, left aligned)
const int CB[] = { 10, 10, 200, 40 };
const int CB_OV[] = { 10, 60, 200, 40 };
const int RA0[] = { 300, 10, 200, 40 };
const int RA1[] = { 300, 60, 200, 40 };
const int RAS[] = { 300, 110, 200, 40 };

#define RECT(R) R[0], R[1], R[2], R[3]
#define CENTER(R) R[0] + R[2] / 2, R[1] + R[3] / 2

const Widget *g_overrideWidget;
int g_overrideStyle;

int overrideStyleHook(const WidgetCursor &widgetCursor, int styleId) {
    if (g_overrideStyle && widgetCursor.widget == g_overrideWidget) {
        return g_overrideStyle;
    }
    return styleId;
}

} // namespace

////////////////////////////////////////////////////////////////////////////////
// UpDown

TEST("widgets/updown: the value between the down and up buttons") {
    set(V_INT, intValue(2));
    show(PAGE_ID_W_UPDOWN);
    CHECK_EQ(rgb(UD[0] + 2, UD[1] + 2), BLUE);
    CHECK_EQ(rgb(UD[0] + UD[2] - 3, UD[1] + 2), BLUE);
    CHECK_EQ(rgb(UD[0] + 40, UD[1] + 2), GRAY);
    CHECK(count(UD[0] + 26, UD[1], UD[2] - 52, UD[3], YELLOW) > 0);
    CHECK_EQ(framesWithDrawing(3), 0);
}

TEST("widgets/updown: a tap on the right half increments, on the left half decrements, within min and max") {
    set(V_INT, intValue(2));
    show(PAGE_ID_W_UPDOWN);
    tap(UD[0] + 150, UD[1] + 25);
    CHECK_EQ(get(V_INT).getInt(), 3);
    tap(UD[0] + 150, UD[1] + 25);
    CHECK_EQ(get(V_INT).getInt(), 3);
    tap(UD[0] + 50, UD[1] + 25);
    CHECK_EQ(get(V_INT).getInt(), 2);
    set(V_INT, intValue(0));
    harness::frame();
    tap(UD[0] + 50, UD[1] + 25);
    CHECK_EQ(get(V_INT).getInt(), 0);
    CHECK_EQ(diffWithFullRedraw(), 0);
}

////////////////////////////////////////////////////////////////////////////////
// ScrollBar ($ScrollbarState: numItems, itemsPerPage, positionIncrement, position)

namespace {

void scrollbar(int numItems, int itemsPerPage, int increment, int position) {
    Value value = Value::makeArrayRef(4, flow::defs_v3::SYSTEM_STRUCTURE_SCROLLBAR_STATE, 0x5b5b5b5b);
    value.getArray()->values[0] = intValue(numItems);
    value.getArray()->values[1] = intValue(itemsPerPage);
    value.getArray()->values[2] = intValue(increment);
    value.getArray()->values[3] = intValue(position);
    set(V_SB, value);
}

int position() {
    return get(V_SB).getArray()->values[3].getInt();
}

} // namespace

TEST("widgets/scrollbar: the thumb at the position") {
    scrollbar(100, 10, 1, 0);
    show(PAGE_ID_W_SBAR);
    // track from 50 (x + 40) to 270, thumb 40 px
    CHECK_EQ(rgb(SB[0] + 60, SB[1] + 20), GREEN);
    CHECK_EQ(rgb(SB[0] + 150, SB[1] + 20), GRAY);
    CHECK_EQ(rgb(SB[0] + 5, SB[1] + 5), BLUE);
    CHECK_EQ(framesWithDrawing(3), 0);
    // position 45 of 90: thumb at 40 + 45 * 180 / 90 = 130
    scrollbar(100, 10, 1, 45);
    harness::frame();
    CHECK_EQ(rgb(SB[0] + 150, SB[1] + 20), GREEN);
    CHECK_EQ(rgb(SB[0] + 60, SB[1] + 20), GRAY);
    CHECK_EQ(diffWithFullRedraw(), 0);
}

TEST("widgets/scrollbar: buttons move by the increment, the track by a page") {
    scrollbar(100, 10, 1, 0);
    show(PAGE_ID_W_SBAR);
    tap(SB[0] + SB[2] - 20, SB[1] + 20);
    CHECK_EQ(position(), 1);
    tap(SB[0] + 20, SB[1] + 20);
    CHECK_EQ(position(), 0);
    tap(SB[0] + 200, SB[1] + 20);
    CHECK_EQ(position(), 10);
    // not below 0
    tap(SB[0] + 20, SB[1] + 20);
    tap(SB[0] + 20, SB[1] + 20);
    tap(SB[0] + 20, SB[1] + 20);
    CHECK_EQ(position(), 7);
}

TEST("widgets/scrollbar: without anything to scroll only the track is drawn") {
    scrollbar(5, 10, 1, 0);
    show(PAGE_ID_W_SBAR);
    CHECK_EQ(countOther(RECT(SB), GRAY), 0);
    tap(SB[0] + SB[2] - 20, SB[1] + 20);
    CHECK_EQ(position(), 0);
}

////////////////////////////////////////////////////////////////////////////////
// Input

namespace {

// strings for the text inputs (a number in a text input is shown as its text,
// see W7)
void inputs(const char *text, const char *password, Value number, const char *password2) {
    set(V_A, str(text));
    set(V_B, str(password));
    set(V_C, number);
    set(V_D, str(password2));
}

} // namespace

TEST("widgets/input: text input shows the string and redraws on change") {
    inputs("abc", "", intValue(0), "");
    show(PAGE_ID_W_INPUT);
    CHECK(count(RECT(IN_TEXT), YELLOW) > 0);
    CHECK_EQ(framesWithDrawing(3), 0);
    auto before = block(RECT(IN_TEXT));
    set(V_A, str("abcd"));
    harness::frame();
    CHECK(drawn());
    CHECK(diffBlock(before, RECT(IN_TEXT)) > 0);
}

TEST("widgets/input: password shows one * per character") {
    inputs("", "abc", intValue(0), "xyz");
    show(PAGE_ID_W_INPUT);
    CHECK(count(RECT(IN_PW), YELLOW) > 0);
    CHECK_EQ(diffBlocks(IN_PW[0], IN_PW[1], IN_PW2[0], IN_PW2[1], IN_PW[2], IN_PW[3]), 0);
    set(V_D, str("xy"));
    harness::frame();
    CHECK(diffBlocks(IN_PW[0], IN_PW[1], IN_PW2[0], IN_PW2[1], IN_PW[2], IN_PW[3]) > 0);
}

TEST("widgets/input: password shows one * for a non-ASCII character") {
    inputs("", "\xC3\xA9", intValue(0), "a"); // U+00E9, 2 bytes
    show(PAGE_ID_W_INPUT);
    CHECK_EQ(diffBlocks(IN_PW[0], IN_PW[1], IN_PW2[0], IN_PW2[1], IN_PW[2], IN_PW[3]), 0);
}

TEST("widgets/input: number input shows the value") {
    inputs("", "", intValue(2), "");
    show(PAGE_ID_W_INPUT);
    CHECK(count(RECT(IN_NUM), YELLOW) > 0);
    auto two = block(RECT(IN_NUM));
    set(V_C, Value(2.5f, VALUE_TYPE_FLOAT));
    harness::frame();
    CHECK(diffBlock(two, RECT(IN_NUM)) > 0);
}

TEST("widgets/input: a number is shown in the display unit with the decimals of the precision") {
    inputs("", "", intValue(0), "");
    set(V_E, Value(0.75f, UNIT_AMPER));
    show(PAGE_ID_W_INPUT);
    // 0.0005 A is 0.5 mA: one decimal
    set(V_STR, str("750.0 mA"));
    harness::frame(2);
    CHECK_EQ(diffBlocks(IN_SHOWN[0], IN_SHOWN[1], IN_REF[0], IN_REF[1], IN_REF[2], IN_REF[3]), 0);

    set(V_E, Value(0.0125f, UNIT_AMPER));
    set(V_STR, str("12.5 mA"));
    harness::frame(2);
    CHECK_EQ(diffBlocks(IN_SHOWN[0], IN_SHOWN[1], IN_REF[0], IN_REF[1], IN_REF[2], IN_REF[3]), 0);
}

TEST("widgets/input: the display unit auto shows a number in the unit that fits it") {
    inputs("", "", intValue(0), "");
    set(V_E, Value(0.0125f, UNIT_AMPER));
    show(PAGE_ID_W_INPUT);
    // not 12.5 with the one decimal of the precision in mA
    set(V_STR, str("12.5 mA"));
    harness::frame(2);
    CHECK_EQ(diffBlocks(IN_AUTO[0], IN_AUTO[1], IN_REF[0], IN_REF[1], IN_REF[2], IN_REF[3]), 0);

    set(V_E, Value(5e-6f, UNIT_AMPER));
    // a whole number of a V, A or W unit keeps its ".0"
    set(V_STR, str("5.0 uA"));
    harness::frame(2);
    CHECK_EQ(diffBlocks(IN_AUTO[0], IN_AUTO[1], IN_REF[0], IN_REF[1], IN_REF[2], IN_REF[3]), 0);

    set(V_E, Value(2.0f, UNIT_AMPER));
    set(V_STR, str("2.0 A"));
    harness::frame(2);
    CHECK_EQ(diffBlocks(IN_AUTO[0], IN_AUTO[1], IN_REF[0], IN_REF[1], IN_REF[2], IN_REF[3]), 0);
}

TEST("widgets/input: more than four decimals of a number are shown in groups of three") {
    inputs("", "", intValue(0), "");
    set(V_E, Value(0.75f, UNIT_AMPER));
    set(V_STR, str("0.750\x1F" "00 A"));
    show(PAGE_ID_W_INPUT);
    harness::frame(2);
    CHECK_EQ(diffBlocks(IN_DECIMALS[0], IN_DECIMALS[1], IN_REF[0], IN_REF[1], IN_REF[2], IN_REF[3]), 0);
}

namespace {

const Widget *g_editedWidget;

// the number input is edited: 2.5 is its edit value (e.g. of the encoder in
// confirmation mode), not set yet
bool editValueOfNumberInput(const WidgetCursor &widgetCursor, int16_t id, Value &value) {
    if (widgetCursor.widget != g_editedWidget) {
        return false;
    }
    value = Value(2.5f, VALUE_TYPE_FLOAT);
    return true;
}

bool numberInputBlinks(const WidgetCursor &widgetCursor, int16_t id) {
    return widgetCursor.widget == g_editedWidget;
}

} // namespace

TEST("widgets/input: the edit value of the app context is shown instead of the data") {
    inputs("", "", Value(2.5f, VALUE_TYPE_FLOAT), "");
    show(PAGE_ID_W_INPUT);
    auto edited = block(RECT(IN_NUM));
    set(V_C, intValue(2));
    harness::frame();
    CHECK(diffBlock(edited, RECT(IN_NUM)) > 0);

    g_editedWidget = pageWidget(PAGE_ID_W_INPUT, 2);
    harness::g_appContextOverrides.getFocusEditValue = editValueOfNumberInput;
    harness::frame();
    CHECK_EQ(diffBlock(edited, RECT(IN_NUM)), 0);

    // no edit value any more (set or discarded): the data again
    harness::g_appContextOverrides.getFocusEditValue = nullptr;
    harness::frame();
    CHECK(diffBlock(edited, RECT(IN_NUM)) > 0);
}

TEST("widgets/input: blinks while the app context says so") {
    inputs("", "", intValue(2), "");
    show(PAGE_ID_W_INPUT);
    int full = count(RECT(IN_NUM), YELLOW);
    CHECK(full > 0);
    CHECK_EQ(framesWithDrawing(3), 0);

    g_editedWidget = pageWidget(PAGE_ID_W_INPUT, 2);
    harness::g_appContextOverrides.isBlinking = numberInputBlinks;
    // one blink period (CONF_GUI_BLINK_TIME 400 ms out, 400 ms in): the value
    // fades out and comes back
    int least = full;
    for (int i = 0; i < 2 * 400 / (int)harness::FRAME_MS + 2; i++) {
        harness::frame();
        int n = count(RECT(IN_NUM), YELLOW);
        least = n < least ? n : least;
    }
    CHECK(least < full / 2);

    // not blinking any more: drawn in full again
    harness::g_appContextOverrides.isBlinking = nullptr;
    harness::frame(2);
    CHECK_EQ(count(RECT(IN_NUM), YELLOW), full);
}

TEST("widgets/input: text input with a number shows the number") {
    // a number is shown as its text (W7: getInputWidgetData made a string ref
    // of the getString() of an integer)
    inputs("", "", intValue(0), "");
    set(V_A, intValue(5));
    show(PAGE_ID_W_INPUT);
    CHECK(count(RECT(IN_TEXT), YELLOW) > 0);
}

namespace {

// the widget cursor of the widget as the last frame drew it
const Widget *g_cursorOf;
WidgetCursor g_cursor;

void cursorStep() {
    if (g_widgetCursor.widget == g_cursorOf) {
        g_cursor = g_widgetCursor;
    }
}

WidgetCursor cursorOf(const Widget *widget) {
    g_cursorOf = widget;
    g_cursor = WidgetCursor();
    forEachWidget(cursorStep);
    return g_cursor;
}

} // namespace

TEST("widgets/input: native data gives the min, max, precision and default of its number Input") {
    g_native.rol = 4;
    show(PAGE_ID_W_INPUT);
    // input/native: w_rol (native, only GET and SET), min 2, max 7, precision
    // 1, default 3
    auto input = pageWidget(PAGE_ID_W_INPUT, 7);
    REQUIRE(input->type == WIDGET_TYPE_INPUT);
    auto cursor = cursorOf(input);
    REQUIRE(cursor.widget == input);
    CHECK_EQ(getMin(cursor, input->data).toFloat(), 2.0f);
    CHECK_EQ(getMax(cursor, input->data).toFloat(), 7.0f);
    CHECK_EQ(getPrecision(cursor, input->data).toFloat(), 1.0f);
    CHECK_EQ(getDef(cursor, input->data).toFloat(), 3.0f);

    // the encoder steps of the data: the range and the precision of the Input
    StepValues stepValues;
    getEncoderStepValues(cursor, input->data, stepValues);
    CHECK_EQ(stepValues.encoderSettings.range, 5.0f);
    CHECK_EQ(stepValues.encoderSettings.step, 1.0f);
}

// w_input_ranges: the same Input with ranges and without them, 200x70
const int IN_RANGES[] = { 10, 10, 200, 70 };
const int IN_NO_RANGES[] = { 10, 110, 200, 70 };

TEST("widgets/input: min, max, precision and unit of the selected range") {
    set(V_INT, intValue(1));
    set(V_C, Value(2.5f, VALUE_TYPE_FLOAT));
    show(PAGE_ID_W_INPUT_RANGES);
    auto input = pageWidget(PAGE_ID_W_INPUT_RANGES, 0);
    REQUIRE(input->type == WIDGET_TYPE_INPUT);
    auto cursor = cursorOf(input);
    CHECK_EQ(getInputWidgetNumRanges(cursor), 3);
    CHECK_EQ(getInputWidgetRange(cursor), 1);
    CHECK_STR(getInputWidgetRangeName(cursor, 2).getString(), "20 mA");
    CHECK_EQ(getMin(cursor, input->data).toFloat(), -10.0f);
    CHECK_EQ(getMax(cursor, input->data).toFloat(), 10.0f);
    CHECK_NEAR(getPrecision(cursor, input->data).toFloat(), 0.1f, 1e-6f);
    CHECK_EQ((int)getInputWidgetUnit(cursor), (int)UNIT_VOLT);

    // another range than the selected one: its values are in its unit
    CHECK_NEAR(getInputWidgetMin(cursor, 2).toFloat(), 0.004f, 1e-7f);
    CHECK_NEAR(getInputWidgetMax(cursor, 2).toFloat(), 0.020f, 1e-7f);
    CHECK_EQ((int)getInputWidgetMax(cursor, 2).getUnit(), (int)UNIT_AMPER);
    CHECK_EQ((int)getInputWidgetUnit(cursor, 2), (int)UNIT_MILLI_AMPER);

    // a selected range that isn't one of them
    set(V_INT, intValue(3));
    CHECK_EQ(getInputWidgetRange(cursor), -1);
    set(V_INT, intValue(-1));
    CHECK_EQ(getInputWidgetRange(cursor), -1);

    // without ranges
    auto noRanges = cursorOf(pageWidget(PAGE_ID_W_INPUT_RANGES, 1));
    CHECK_EQ(getInputWidgetNumRanges(noRanges), 0);
    CHECK_EQ(getInputWidgetRange(noRanges), -1);
    CHECK_EQ(getInputWidgetMax(noRanges).toFloat(), 5.0f);
    CHECK_EQ(harness::flowErrors().size(), (size_t)0);
}

TEST("widgets/input: setting the range doesn't change the value") {
    set(V_INT, intValue(0));
    set(V_C, Value(2.5f, VALUE_TYPE_FLOAT));
    show(PAGE_ID_W_INPUT_RANGES);
    auto cursor = cursorOf(pageWidget(PAGE_ID_W_INPUT_RANGES, 0));
    setInputWidgetRange(cursor, 1);
    CHECK_EQ(getInputWidgetRange(cursor), 1);
    CHECK_EQ(get(cursor, cursor.widget->data).toFloat(), 2.5f);
    // the value is rounded to the precision of the new range
    set(cursor, cursor.widget->data, Value(-3.14f, UNIT_VOLT));
    CHECK_NEAR(get(cursor, cursor.widget->data).toFloat(), -3.1f, 1e-6f);
}

TEST("widgets/input: the name of the range is at the right end of the line of the label") {
    set(V_INT, intValue(0));
    set(V_C, Value(2.5f, VALUE_TYPE_FLOAT));
    show(PAGE_ID_W_INPUT_RANGES);
    harness::frame(2);

    // the same value and unit, only the line of the label differs: its right
    // end is empty without a range
    const int *a = IN_RANGES;
    const int *b = IN_NO_RANGES;
    CHECK(count(a[0] + 150, a[1], 50, 30, YELLOW) > 0);
    CHECK_EQ(count(b[0] + 150, b[1], 50, 30, YELLOW), 0);
    CHECK_EQ(diffBlocks(a[0], a[1] + 40, b[0], b[1] + 40, 200, 30), 0);

    CHECK_EQ(framesWithDrawing(3), 0);
    auto shown = block(RECT(IN_RANGES));
    set(V_INT, intValue(1));
    harness::frame(2);
    CHECK(diffBlock(shown, RECT(IN_RANGES)) > 0);
}

// the bounds of the yellow pixels in the box: the texts in the color of the value
static void yellowBounds(int x, int y, int w, int h, int &left, int &top, int &right, int &bottom) {
    left = w;
    top = h;
    right = bottom = -1;
    for (int j = 0; j < h; j++) {
        for (int i = 0; i < w; i++) {
            if (count(x + i, y + j, 1, 1, YELLOW)) {
                left = MIN(left, i);
                top = MIN(top, j);
                right = MAX(right, i);
                bottom = MAX(bottom, j);
            }
        }
    }
}

TEST("widgets/input: the name of the range is under a label at the left, or after it in a low widget") {
    set(V_INT, intValue(0));
    set(V_C, Value(2.5f, VALUE_TYPE_FLOAT));
    show(PAGE_ID_W_INPUT_RANGES);
    harness::frame(2);

    // The box, 300 px wide: the value is at its right end (the right half is the
    // same with and without ranges, also its y), the label and the name in the
    // left half.
    const int X = 10;
    const int TWO_LINES = 210;
    const int ONE_LINE = 290;
    const int NO_RANGES = 330;
    CHECK_EQ(diffBlocks(X + 150, TWO_LINES, X + 150, NO_RANGES, 150, 60), 0);

    int labelLeft, labelTop, labelRight, labelBottom;
    yellowBounds(X, NO_RANGES, 150, 60, labelLeft, labelTop, labelRight, labelBottom);
    REQUIRE(labelRight > labelLeft);

    // two lines: from the left of the label, higher than the label alone, its
    // middle where the middle of the label was
    int left, top, right, bottom;
    yellowBounds(X, TWO_LINES, 150, 60, left, top, right, bottom);
    CHECK_NEAR(left, labelLeft, 2);
    CHECK(top < labelTop);
    CHECK(bottom > labelBottom);
    CHECK_NEAR(top + bottom, labelTop + labelBottom, 4);

    // one line: the name is after the label
    yellowBounds(X, ONE_LINE, 150, 24, left, top, right, bottom);
    CHECK_EQ(left, labelLeft);
    CHECK_EQ(bottom - top, labelBottom - labelTop);
    CHECK(right > labelRight + 10);
}

TEST("widgets/input: no focus icon in the line of the label with the name of the range") {
    set(V_INT, intValue(0));
    set(V_C, Value(2.5f, VALUE_TYPE_FLOAT));
    show(PAGE_ID_W_INPUT_RANGES);

    static int numIcons;
    static int focusY;
    numIcons = 0;
    harness::g_appContextOverrides.getFocusIcon = [](const WidgetCursor &, const Style *&iconStyle) -> const char * {
        numIcons++;
        iconStyle = nullptr;
        return "#";
    };
    harness::g_appContextOverrides.isFocusWidget = [](const WidgetCursor &widgetCursor) { return widgetCursor.y == focusY; };

    focusY = IN_RANGES[1];
    harness::frame(2);
    CHECK_EQ(numIcons, 0);
    focusY = IN_NO_RANGES[1];
    harness::frame(2);
    CHECK(numIcons > 0);
}

TEST("widgets/input: no focus icon next to a label at the left when the value has no room next to it") {
    set(V_INT, intValue(0));
    set(V_C, Value(2.5f, VALUE_TYPE_FLOAT));
    show(PAGE_ID_W_INPUT_RANGES);

    // the input without ranges, 300 px wide
    const int LEFT_NO_RANGES[] = { 10, 330, 300, 60 };
    static const char *icon;
    static int focusY;
    harness::g_appContextOverrides.getFocusIcon = [](const WidgetCursor &, const Style *&iconStyle) -> const char * {
        iconStyle = nullptr;
        return icon;
    };
    harness::g_appContextOverrides.isFocusWidget = [](const WidgetCursor &widgetCursor) { return widgetCursor.y == focusY; };
    auto focused = [&](const char *text) {
        focusY = -1;
        harness::frame(2);
        icon = text;
        focusY = LEFT_NO_RANGES[1];
        harness::frame(2);
        return block(RECT(LEFT_NO_RANGES));
    };

    auto noIcon = focused(nullptr);
    focused("#");
    CHECK(diffBlock(noIcon, RECT(LEFT_NO_RANGES)) > 0);
    // the label and the value as without the icon, the value isn't in a smaller font
    focused("########################");
    CHECK_EQ(diffBlock(noIcon, RECT(LEFT_NO_RANGES)), 0);
}

TEST("widgets/input: native data has no min and max in a widget that isn't an Input") {
    g_native.rol = 4;
    show(PAGE_ID_W_ROLLER);
    // the Roller of w_rol (min 0, max 9 are the Roller's, not of the data)
    auto roller = pageWidget(PAGE_ID_W_ROLLER, 0);
    REQUIRE(roller->type == WIDGET_TYPE_ROLLER);
    auto cursor = cursorOf(roller);
    REQUIRE(cursor.widget == roller);
    CHECK_EQ((int)getMin(cursor, roller->data).getType(), (int)VALUE_TYPE_UNDEFINED);
    CHECK_EQ((int)getMax(cursor, roller->data).getType(), (int)VALUE_TYPE_UNDEFINED);
}

////////////////////////////////////////////////////////////////////////////////
// Roller

TEST("widgets/roller: the selected item in the middle in the selected style") {
    set(V_INT, intValue(3));
    show(PAGE_ID_W_ROLLER);
    // selected: yellow, the others gray
    CHECK(count(RO_FLOW[0], RO_FLOW[1] + 87, RO_FLOW[2], 26, YELLOW) > 0);
    CHECK(count(RO_FLOW[0], RO_FLOW[1], RO_FLOW[2], 80, GRAY) > 0);
    CHECK_EQ(count(RO_FLOW[0], RO_FLOW[1], RO_FLOW[2], 80, YELLOW), 0);
    CHECK_EQ(get(V_INT).getInt(), 3);
}

TEST("widgets/roller: drawing does not change the bound flow variable") {
    // render assigns every visible item to the flow variable to evaluate its
    // text, directly (no change notification), and restores it
    g_native.rol = 3;
    set(V_INT, intValue(3));
    show(PAGE_ID_W_ROLLER);
    CHECK_EQ(get(V_INT).getType(), VALUE_TYPE_INT32);
    CHECK_EQ(get(V_INT).getInt(), 3);
    // the items of the flow roller are the items of the native roller (rows
    // of 26 px, the selected item at y + 87), and they differ from each other
    for (int y = 87 - 3 * 26; y + 26 <= 200; y += 26) {
        CHECK_EQ(diffBlocks(RO_NAT[0], RO_NAT[1] + y, RO_FLOW[0], RO_FLOW[1] + y, 120, 26), 0);
    }
    CHECK(diffBlocks(RO_FLOW[0], RO_FLOW[1] + 35, RO_FLOW[0], RO_FLOW[1] + 61, 120, 26) > 0);
    CHECK_EQ(framesWithDrawing(3), 0);
}

TEST("widgets/roller: drawing restores a double flow variable exactly") {
    // the items are assigned as the declared type (integer)
    set(V_INT, doubleValue(3.0));
    show(PAGE_ID_W_ROLLER);
    CHECK_EQ(get(V_INT).getType(), VALUE_TYPE_DOUBLE);
    CHECK(get(V_INT).getDouble() == 3.0);
}

TEST("widgets/roller: drawing restores the native variable") {
    // a native variable is set to every visible item through SET
    g_native.rol = 3;
    g_native.rolSets = 0;
    show(PAGE_ID_W_ROLLER);
    CHECK(g_native.rolSets > 0);
    CHECK_EQ(g_native.rol, 3);
}

TEST("widgets/roller: dragging up by one item selects the next item") {
    set(V_INT, intValue(3));
    show(PAGE_ID_W_ROLLER);
    press(RO_FLOW[0] + 60, RO_FLOW[1] + 150);
    // more than DISPLAY_HEIGHT / 25 px starts the drag
    harness::touch(RO_FLOW[0] + 60, RO_FLOW[1] + 150 - 26);
    harness::frame(30);
    release();
    harness::frame(100);
    CHECK_EQ(get(V_INT).getInt(), 4);
    CHECK(count(RO_FLOW[0], RO_FLOW[1] + 87, RO_FLOW[2], 26, YELLOW) > 0);
    CHECK_EQ(framesWithDrawing(3), 0);
}

TEST("widgets/roller: a tap below the middle selects the next item") {
    // the touch up event has the position of the touch
    // (platform/simulator/touch.cpp on CM5)
    set(V_INT, intValue(3));
    show(PAGE_ID_W_ROLLER);
    tap(RO_FLOW[0] + 60, RO_FLOW[1] + 180);
    harness::frame(100);
    CHECK_EQ(get(V_INT).getInt(), 4);
}

////////////////////////////////////////////////////////////////////////////////
// Switch

namespace {

// the slider on the same page needs a range (min == max: W13)
void sliderRange() {
    set(V_B, intValue(0));
    set(V_C, intValue(100));
}

} // namespace

TEST("widgets/switch: off is gray with the knob left, on is green with the knob right") {
    sliderRange();
    set(V_INT, intValue(0));
    show(PAGE_ID_W_SWITCH);
    // inside the padding: x 12 .. 107, knob 32 px
    CHECK_EQ(rgb(SW[0] + 19, SW[1] + 20), WHITE);
    CHECK_EQ(rgb(SW[0] + 80, SW[1] + 20), GRAY);
    set(V_INT, intValue(1));
    harness::frame(20);
    CHECK_EQ(rgb(SW[0] + 81, SW[1] + 20), WHITE);
    CHECK_EQ(rgb(SW[0] + 20, SW[1] + 20), GREEN);
}

TEST("widgets/switch: a tap toggles it, the animation ends") {
    sliderRange();
    set(V_INT, intValue(0));
    show(PAGE_ID_W_SWITCH);
    tap(CENTER(SW));
    CHECK_EQ(get(V_INT).getInt(), 1);
    CHECK_EQ(rgb(SW[0] + 81, SW[1] + 20), WHITE);
    CHECK_EQ(framesWithDrawing(3), 0);
    tap(CENTER(SW));
    CHECK_EQ(get(V_INT).getInt(), 0);
    CHECK_EQ(diffWithFullRedraw(), 0);
}

namespace {

// the left edge of the knob, in the middle row of the switch
int knobX() {
    int x = SW[0];
    while (x < SW[0] + SW[2] && rgb(x, SW[1] + 20) != WHITE) {
        x++;
    }
    return x;
}

// the track at its two ends, where the knob never is
uint32_t trackLeft() { return rgb(SW[0] + 3, SW[1] + 20); }
uint32_t trackRight() { return rgb(SW[0] + 96, SW[1] + 20); }

} // namespace

TEST("widgets/switch: the whole track fades into the other color while the knob slides") {
    sliderRange();
    set(V_INT, intValue(0));
    show(PAGE_ID_W_SWITCH);
    int offX = knobX();
    press(CENTER(SW));
    harness::release();
    int between = 0;
    int x = offX;
    for (int i = 0; i < 20; i++) {
        harness::frame();
        CHECK_EQ(trackLeft(), trackRight());
        CHECK(knobX() >= x);
        x = knobX();
        if (trackLeft() != GRAY && trackLeft() != GREEN) {
            between++;
            CHECK(x > offX);
        }
    }
    CHECK(between >= 5);
    CHECK_EQ(trackLeft(), GREEN);
    CHECK(x > offX + 50);
}

TEST("widgets/switch: touched again during the animation the knob goes back from where it is") {
    sliderRange();
    set(V_INT, intValue(0));
    show(PAGE_ID_W_SWITCH);
    // a second touch right after the page is shown is ignored
    harness::advance(400);
    int offX = knobX();
    press(CENTER(SW));
    harness::release();
    int x = offX;
    int maxX = offX;
    auto frames = [&](int n) {
        for (int i = 0; i < n; i++) {
            harness::frame();
            // no jump
            CHECK(abs(knobX() - x) <= 20);
            x = knobX();
            maxX = MAX(maxX, x);
        }
    };
    frames(3);
    harness::touch(CENTER(SW));
    frames(2);
    harness::release();
    frames(20);
    CHECK_EQ(get(V_INT).getInt(), 0);
    CHECK_EQ(x, offX);
    CHECK_EQ(trackLeft(), GRAY);
    // it turned before the other end
    CHECK(maxX > offX + 10);
    CHECK(maxX < offX + 59);
}

////////////////////////////////////////////////////////////////////////////////
// Slider: inside the padding x 12 .. 307, knob 36 px, its center from 30 to 289

TEST("widgets/slider: the knob at the value") {
    set(V_B, intValue(0));
    set(V_C, intValue(100));
    set(V_DOUBLE, doubleValue(50));
    show(PAGE_ID_W_SWITCH);
    // center 30 + 0.5 * 259 = 160
    CHECK_EQ(rgb(SL[0] + 150, SL[1] + 20), WHITE);
    CHECK_EQ(rgb(SL[0] + 40, SL[1] + 20), GRAY);
    CHECK_EQ(framesWithDrawing(3), 0);
}

TEST("widgets/slider: dragging the knob sets the value") {
    set(V_B, intValue(0));
    set(V_C, intValue(100));
    set(V_DOUBLE, doubleValue(50));
    show(PAGE_ID_W_SWITCH);
    press(SL[0] + 150, SL[1] + 20);
    harness::touch(SL[0] + 150 - 65, SL[1] + 20);
    harness::frame(3);
    // 65 px of 259 px
    CHECK_NEAR(get(V_DOUBLE).getDouble(), 50 - 65 * 100.0 / 259, 0.01);
    harness::touch(SL[0] + 299, SL[1] + 20);
    harness::frame(3);
    CHECK_NEAR(get(V_DOUBLE).getDouble(), 100, 0.001);
    release();
    harness::frame(2);
    CHECK_EQ(rgb(SL[0] + 277, SL[1] + 20), WHITE);
}

TEST("widgets/slider: min equal to max draws the knob at the start") {
    // (value - min) / (max - min) is NaN (W13: it was converted to int)
    set(V_B, intValue(50));
    set(V_C, intValue(50));
    set(V_DOUBLE, doubleValue(50));
    show(PAGE_ID_W_SWITCH);
    CHECK_EQ(rgb(SL[0] + 20, SL[1] + 20), WHITE);
}

////////////////////////////////////////////////////////////////////////////////
// DropDownList

namespace {

// center of the item in the select popup (container padding 4, item height 4 + 26 + 4)
void tapPopupItem(int i) {
    auto page = (InternalPage *)harness::appContext()->getActivePage();
    tap(page->x + 10, page->y + 4 + i * 34 + 17);
}

} // namespace

TEST("widgets/ddl: shows the selected option") {
    set(V_A, stringArray({ "one", "two", "three" }));
    set(V_INT, intValue(1));
    show(PAGE_ID_W_DDL);
    CHECK(count(DL[0], DL[1], 150, DL[3], YELLOW) > 0);
    auto two = block(RECT(DL));
    CHECK_EQ(framesWithDrawing(3), 0);
    set(V_INT, intValue(2));
    harness::frame();
    CHECK(diffBlock(two, RECT(DL)) > 0);
}

TEST("widgets/ddl: an index outside of the options shows no text") {
    set(V_A, stringArray({ "one", "two", "three" }));
    set(V_INT, intValue(5));
    show(PAGE_ID_W_DDL);
    // only the arrow on the right
    CHECK_EQ(count(DL[0], DL[1], 150, DL[3], YELLOW), 0);
    CHECK(count(DL[0] + 160, DL[1], 40, DL[3], YELLOW) > 0);
}

TEST("widgets/ddl: a tap opens the options, a tap on an option selects it") {
    set(V_A, stringArray({ "one", "two", "three" }));
    set(V_INT, intValue(0));
    show(PAGE_ID_W_DDL);
    tap(CENTER(DL));
    CHECK_EQ(harness::appContext()->getActivePageId(), (int)INTERNAL_PAGE_ID_SELECT_FROM_ENUM);
    tapPopupItem(2);
    CHECK_EQ(harness::appContext()->getActivePageId(), (int)PAGE_ID_W_DDL);
    CHECK_EQ(get(V_INT).getInt(), 2);
}

TEST("widgets/ddl: with an icon only the icon is drawn, a tap opens the options") {
    set(V_A, stringArray({ "one", "two", "three" }));
    set(V_INT, intValue(1));
    set(V_STR, str(""));
    show(PAGE_ID_W_DDL);
    // neither the selected option nor the arrow
    CHECK_EQ(count(RECT(DL_ICON), YELLOW), 0);
    set(V_STR, str("X"));
    harness::frame();
    CHECK(count(RECT(DL_ICON), YELLOW) > 0);
    auto icon = block(RECT(DL_ICON));
    // another selected option, the same icon
    set(V_INT, intValue(2));
    harness::frame();
    CHECK_EQ(diffBlock(icon, RECT(DL_ICON)), 0);
    tap(CENTER(DL_ICON));
    CHECK_EQ(harness::appContext()->getActivePageId(), (int)INTERNAL_PAGE_ID_SELECT_FROM_ENUM);
    tapPopupItem(0);
    CHECK_EQ(harness::appContext()->getActivePageId(), (int)PAGE_ID_W_DDL);
    CHECK_EQ(get(V_INT).getInt(), 0);
}

TEST("widgets/ddl: the options are under the widget, the right edges aligned") {
    set(V_A, stringArray({ "one", "two", "three" }));
    set(V_INT, intValue(0));
    show(PAGE_ID_W_DDL);
    tap(CENTER(DL));
    REQUIRE(harness::appContext()->getActivePageId() == (int)INTERNAL_PAGE_ID_SELECT_FROM_ENUM);
    auto page = (InternalPage *)harness::appContext()->getActivePage();
    CHECK_EQ(page->x + page->width, DL[0] + DL[2]);
    CHECK_EQ(page->y, DL[1] + DL[3]);
}

TEST("widgets/ddl: the options of a narrow widget near the left edge are on the display") {
    // wider than the space from the left edge to the right edge of the widget
    set(V_A, stringArray({ "one", "a very long name of an option" }));
    set(V_INT, intValue(0));
    set(V_STR, str("X"));
    show(PAGE_ID_W_DDL);
    tap(CENTER(DL_ICON));
    REQUIRE(harness::appContext()->getActivePageId() == (int)INTERNAL_PAGE_ID_SELECT_FROM_ENUM);
    auto page = (InternalPage *)harness::appContext()->getActivePage();
    REQUIRE(page->width > DL_ICON[0] + DL_ICON[2]);
    // the margin at the edges of the display
    CHECK_EQ(page->x, 22);
    tapPopupItem(1);
    CHECK_EQ(harness::appContext()->getActivePageId(), (int)PAGE_ID_W_DDL);
    CHECK_EQ(get(V_INT).getInt(), 1);
}

TEST("widgets/ddl: the options are closed before the data is set") {
    // a page that the data handler or the action opens stays open
    set(V_A, stringArray({ "one", "two", "three" }));
    show(PAGE_ID_W_DDL);
    tap(CENTER(DL_NAT));
    REQUIRE(harness::appContext()->getActivePageId() == (int)INTERNAL_PAGE_ID_SELECT_FROM_ENUM);
    tapPopupItem(1);
    CHECK_EQ(g_native.ddlSel, 1);
    CHECK_EQ(g_native.ddlSetPageId, (int)PAGE_ID_W_DDL);
}

TEST("widgets/ddl: the open options survive a restart of the flow") {
    set(V_A, stringArray({ "one", "two", "three" }));
    set(V_INT, intValue(0));
    show(PAGE_ID_W_DDL);
    tap(CENTER(DL));
    REQUIRE(harness::appContext()->getActivePageId() == (int)INTERNAL_PAGE_ID_SELECT_FROM_ENUM);
    // e.g. module flow error, then *RST: the flow states are freed and created again
    flow::stop();
    harness::frame(2);
    flow::start(g_mainAssets);
    harness::frame(2);
    // the popup shows the options from the tap, the data is set with the drop
    // down list found again (W15: the popup used the widget cursor with the
    // freed flow state from the tap)
    tapPopupItem(1);
    CHECK_EQ(harness::appContext()->getActivePageId(), (int)PAGE_ID_W_DDL);
}

////////////////////////////////////////////////////////////////////////////////
// Checkbox, Radio

TEST("widgets/checkbox: drawn checked when the data is true") {
    set(V_BOOL, boolValue(false));
    show(PAGE_ID_W_CHECK);
    CHECK(count(RECT(CB), WHITE) > 0);
    auto unchecked = block(RECT(CB));
    CHECK_EQ(framesWithDrawing(3), 0);
    set(V_BOOL, boolValue(true));
    harness::frame();
    CHECK(drawn());
    CHECK(diffBlock(unchecked, RECT(CB)) > 0);
    CHECK_EQ(diffWithFullRedraw(), 0);
}

TEST("widgets/checkbox: a tap toggles the boolean") {
    set(V_BOOL, boolValue(false));
    show(PAGE_ID_W_CHECK);
    tap(CENTER(CB));
    CHECK_EQ(get(V_BOOL).getType(), VALUE_TYPE_BOOLEAN);
    CHECK_EQ(get(V_BOOL).getBoolean(), true);
    tap(CENTER(CB));
    CHECK_EQ(get(V_BOOL).getBoolean(), false);
}

TEST("widgets/checkbox: a change of the overridden style redraws it") {
    g_overrideWidget = pageWidget(PAGE_ID_W_CHECK, 1);
    g_overrideStyle = 0;
    g_hooks.overrideStyle = overrideStyleHook;
    show(PAGE_ID_W_CHECK);
    CHECK_EQ(rgb(CB_OV[0] + 150, CB_OV[1] + 2), BLACK);
    // w_txt_alt: green on blue
    g_overrideStyle = STYLE_ID_W_TXT_ALT;
    harness::frame(3);
    CHECK_EQ(rgb(CB_OV[0] + 150, CB_OV[1] + 2), BLUE);
}

TEST("widgets/radio: checked when the data equals its value, a tap sets the value") {
    set(V_INT, intValue(0));
    show(PAGE_ID_W_CHECK);
    // the circle (19 px) without the label
    auto checkedIcon = block(RA0[0], RA0[1], 20, RA0[3]);
    auto uncheckedIcon = block(RA1[0], RA1[1], 20, RA1[3]);
    CHECK(diffBlock(checkedIcon, RA1[0], RA1[1], 20, RA1[3]) > 0);
    tap(CENTER(RA1));
    CHECK_EQ(get(V_INT).getInt(), 1);
    CHECK_EQ(diffBlock(uncheckedIcon, RA0[0], RA0[1], 20, RA0[3]), 0);
    CHECK_EQ(diffBlock(checkedIcon, RA1[0], RA1[1], 20, RA1[3]), 0);
    CHECK_EQ(diffWithFullRedraw(), 0);
}

TEST("widgets/radio: strings are compared as strings") {
    set(V_STR, str("a"));
    show(PAGE_ID_W_CHECK);
    auto unchecked = block(RECT(RAS));
    set(V_STR, str("b"));
    harness::frame();
    CHECK(diffBlock(unchecked, RECT(RAS)) > 0);
    tap(CENTER(RAS));
    CHECK_STR(get(V_STR).getString(), "b");
}
