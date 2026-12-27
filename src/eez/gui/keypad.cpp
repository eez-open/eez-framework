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

#if OPTION_KEYPAD

#include <assert.h>
#include <ctype.h>
#include <math.h>
#include <string.h>

#include <eez/core/sound.h>

#include <eez/gui/gui.h>
#include <eez/gui/widgets/button.h>
#include <eez/gui/widgets/text.h>
#include <eez/gui/widgets/display_data.h>
#include <eez/gui/keypad.h>

#ifdef _MSC_VER
#pragma warning(disable : 4996)
#endif

#define CONF_GUI_KEYPAD_PASSWORD_LAST_CHAR_VISIBLE_DURATION_MS 500UL

namespace eez {
namespace gui {

// The keypad text is UTF-8, its characters are counted as the display counts
// them (display::decodeUtf8), so a character index is the one of drawStr and
// getCharIndexAtPosition.

// the number of characters in the first length bytes of the text
static int getNumChars(const char *text, size_t length) {
    int numChars = 0;
    const char *end = text + length;
    while (text < end && *text) {
        int32_t codePoint;
        text = display::decodeUtf8(text, codePoint);
        numChars++;
    }
    return numChars;
}

// the byte index of the character at charIndex, the length of the text for a
// charIndex after the last character
static int getByteIndex(const char *text, int charIndex) {
    const char *p = text;
    for (int i = 0; i < charIndex && *p; i++) {
        int32_t codePoint;
        p = display::decodeUtf8(p, codePoint);
    }
    return (int)(p - text);
}

void Keypad::pageAlloc() {
}

void Keypad::pageFree() {
    m_appContext = nullptr;
    m_keypadTextValue = Value();
}

void Keypad::init(AppContext *appContext, const char *label_) {
    if (m_appContext != appContext) {
        if (m_appContext && m_appContext->getActivePage() == this) {
            m_appContext->popPage();
        }
        m_appContext = appContext;
    }

    m_label[0] = 0;
    m_keypadText[0] = 0;
    m_cursorPosition = 0;
    m_xScroll = 0;
    m_okCallback = 0;
    m_cancelCallback = 0;
    m_setDefaultCallback = 0;
    m_keypadMode = KEYPAD_MODE_LOWERCASE;
    m_isPassword = false;

    copyTextToBuffer(m_label, sizeof(m_label), label_);
}

Value Keypad::getKeypadTextValue() {
    char text[MAX_KEYPAD_TEXT_LENGTH + 2];
    getKeypadText(text, sizeof(text));

    const char *lastText = m_keypadTextValue.getString();
    if (!lastText || strcmp(lastText, text) != 0) {
        m_keypadTextValue = Value::makeStringRef(text, (int)strlen(text), 0x893cbf99);
    }

    return m_keypadTextValue;
}

const char *Keypad::getKeypadLabel() {
    return m_label;
}

void Keypad::getKeypadText(char *text, size_t count) {
    if (count == 0) {
        return;
    }

    // label
    char *textPtr = text;

    if (*m_label) {
        stringCopy(textPtr, count, m_label);
        auto len = strlen(textPtr);
        textPtr += len;
        count -= len;
    }

    // text, count is at least 1 here
    if (m_isPassword) {
        // a '*' for every character
        size_t numChars = 0;
        const char *lastChar = m_keypadText;
        for (const char *p = m_keypadText; *p; numChars++) {
            lastChar = p;
            int32_t codePoint;
            p = display::decodeUtf8(p, codePoint);
        }
        size_t lastCharLength = strlen(lastChar);

        // the last typed character is visible for a while
        bool lastCharVisible = numChars > 0 && millis() - m_lastKeyAppendTimeMs <= CONF_GUI_KEYPAD_PASSWORD_LAST_CHAR_VISIBLE_DURATION_MS;

        if (numChars > count - 1) {
            numChars = count - 1;
            lastCharVisible = false;
        }

        size_t n = lastCharVisible ? numChars - 1 : numChars;

        if (lastCharVisible && n + lastCharLength > count - 1) {
            lastCharVisible = false;
            n = numChars;
        }

        for (size_t i = 0; i < n; i++) {
            textPtr[i] = '*';
        }

        if (lastCharVisible) {
            memcpy(textPtr + n, lastChar, lastCharLength);
            n += lastCharLength;
        }

        textPtr[n] = 0;
    } else {
        stringCopy(textPtr, count, m_keypadText);
    }
}

void Keypad::start(AppContext *appContext, const char *label, const char *text, int minChars_, int maxChars_, bool isPassword_, void (*ok)(char *), void (*cancel)(), void (*setDefault)()) {
    init(appContext, label);

    m_okCallback = ok;
    m_cancelCallback = cancel;
    m_setDefaultCallback = setDefault;

    m_minChars = minChars_;
    m_maxChars = maxChars_;
    m_isPassword = isPassword_;

    // the label and the text together have at most MAX_KEYPAD_TEXT_LENGTH
    // characters (see insertChar)
    size_t labelLength = strlen(m_label);
    size_t maxTextLength = labelLength < MAX_KEYPAD_TEXT_LENGTH ? MAX_KEYPAD_TEXT_LENGTH - labelLength : 0;
    copyTextToBuffer(m_keypadText, maxTextLength + 1, text);
    m_cursorPosition = (int)strlen(m_keypadText);
    m_keypadMode = KEYPAD_MODE_LOWERCASE;
}

void Keypad::insertChar(char c) {
    insertChar(&c, 1);
}

void Keypad::insertChar(const char *character, size_t length) {
    size_t n = strlen(m_keypadText);
    if ((int)(n + length) <= m_maxChars && strlen(m_label) + n + length <= MAX_KEYPAD_TEXT_LENGTH) {
        memmove(m_keypadText + m_cursorPosition + length, m_keypadText + m_cursorPosition, n - m_cursorPosition + 1);
        memcpy(m_keypadText + m_cursorPosition, character, length);
        m_cursorPosition += (int)length;
        m_lastKeyAppendTimeMs = millis();
    } else {
        sound::playBeep();
    }
}

void Keypad::key() {
	auto widgetCursor = getFoundWidgetAtDown();
	auto widget = widgetCursor.widget;

	const char *label = nullptr;
	char str[10];

	if (widget->type == WIDGET_TYPE_TEXT && ((TextWidget *)widget)->text) {
		label = static_cast<const char *>(((TextWidget *)widget)->text);
	} else if (widget->type == WIDGET_TYPE_BUTTON && ((ButtonWidget *)widget)->text) {
		label = static_cast<const char *>(((ButtonWidget *)widget)->text);
	} else {
		Value value = get(widgetCursor, widget->data);
		value.toText(str, sizeof(str));
		label = str;
	}

	// the first character of the label, a key with an empty label does nothing
	int32_t codePoint;
	const char *next = display::decodeUtf8(label, codePoint);
	if (next - label == 1) {
		key(label[0]);
	} else if (next > label) {
		key(label, next - label);
	}
}

void Keypad::key(char ch) {
    insertChar(ch);
}

void Keypad::key(const char *character, size_t length) {
    insertChar(character, length);
}

void Keypad::space() {
    insertChar(' ');
}

void Keypad::back() {
    if (m_cursorPosition > 0) {
        // the whole character before the cursor
        char *cursor = m_keypadText + m_cursorPosition;
        char *charStart = m_keypadText;
        for (char *p = m_keypadText; p < cursor; ) {
            charStart = p;
            int32_t codePoint;
            p = (char *)display::decodeUtf8(p, codePoint);
        }
        memmove(charStart, cursor, strlen(cursor) + 1);
        m_cursorPosition = (int)(charStart - m_keypadText);
    } else {
        sound::playBeep();
    }
}

void Keypad::clear() {
    m_keypadText[0] = 0;
    m_cursorPosition = 0;
}

void Keypad::sign() {
}

void Keypad::unit() {
}

bool Keypad::isOkEnabled() {
    int n = (int)strlen(m_keypadText);
    return n >= m_minChars && n <= m_maxChars;
}

void Keypad::ok() {
    m_okCallback(m_keypadText);
}

void Keypad::cancel() {
    if (m_cancelCallback) {
        m_cancelCallback();
    } else {
        m_appContext->popPage();
    }
}

bool Keypad::canSetDefault() {
    return m_setDefaultCallback != nullptr;
}

void Keypad::setDefault() {
    if (m_setDefaultCallback) {
        m_setDefaultCallback();
    }
}

int Keypad::getCursorPosition() {
    return getNumChars(m_label, strlen(m_label)) + getNumChars(m_keypadText, m_cursorPosition);
}

void Keypad::setCursorPosition(int cursorPosition) {
    int charIndex = cursorPosition - getNumChars(m_label, strlen(m_label));
    m_cursorPosition = charIndex > 0 ? getByteIndex(m_keypadText, charIndex) : 0;
}

int Keypad::getXScroll(const WidgetCursor &widgetCursor) {
    int x = DISPLAY_DATA_getCursorXPosition(getCursorPosition(), widgetCursor);

    x -= widgetCursor.x;

    if (x < m_xScroll + widgetCursor.w / 4) {
        m_xScroll = MAX(x - widgetCursor.w / 2, 0);
    } else if (m_xScroll + widgetCursor.w < x + CURSOR_WIDTH) {
        m_xScroll = x + CURSOR_WIDTH - widgetCursor.w;
    }

    return m_xScroll;
}

////////////////////////////////////////////////////////////////////////////////

NumericKeypadOptions::NumericKeypadOptions() {
    pageId = EEZ_PAGE_ID_NUMERIC_KEYPAD;

    this->slotIndex = -1;
    this->subchannelIndex = -1;

    allowZero = false;
    min = NAN;
    max = NAN;

    flags.checkWhileTyping = false;
    flags.signButtonEnabled = false;
    flags.dotButtonEnabled = false;
    flags.unitChangeEnabled = true;

    option1Action = NUMERIC_KEYPAD_OPTION_ACTION_NONE;
    option2Action = NUMERIC_KEYPAD_OPTION_ACTION_NONE;
    option3Action = NUMERIC_KEYPAD_OPTION_ACTION_NONE;

    editValueUnit = UNIT_UNKNOWN;

    encoderPrecision = 0.01f;

    numRanges = 0;
    range = -1;
    getRange = nullptr;
    setRange = nullptr;
}

void NumericKeypadOptions::enableMaxButton() {
    option1Action = NUMERIC_KEYPAD_OPTION_ACTION_MAX;
    option1ButtonText = "max";
}

void NumericKeypadOptions::enableMinButton() {
    if (option2Action != NUMERIC_KEYPAD_OPTION_ACTION_NONE) {
        option3Action = NUMERIC_KEYPAD_OPTION_ACTION_MIN;
        option3ButtonText = "min";
    } else {
        option2Action = NUMERIC_KEYPAD_OPTION_ACTION_MIN;
        option2ButtonText = "min";
    }
}

void NumericKeypadOptions::enableDefButton() {
	if (option2Action != NUMERIC_KEYPAD_OPTION_ACTION_NONE) {
        option3Action = NUMERIC_KEYPAD_OPTION_ACTION_DEF;
        option3ButtonText = "def";
    } else {
        option2Action = NUMERIC_KEYPAD_OPTION_ACTION_DEF;
        option2ButtonText = "def";
    }
}

////////////////////////////////////////////////////////////////////////////////

void NumericKeypad::init(
    AppContext *appContext,
    const char *label,
    const Value &value,
    NumericKeypadOptions &options,
    void(*okFloat)(float),
    void(*okUint32)(uint32_t),
    void(*cancel)()
) {
    Keypad::init(appContext, label);

    m_okFloatCallback = okFloat;
    m_okUint32Callback = okUint32;
    m_cancelCallback = cancel;

    m_startValue = value;

    m_options = options;

    m_initialValue = value;
    m_initialRange = options.range;

    if (value.getType() == VALUE_TYPE_IP_ADDRESS) {
        m_options.flags.dotButtonEnabled = true;
    }

    initEditUnit();

    m_minChars = 0;
    m_maxChars = 16;

    reset();

    if (value.getType() == VALUE_TYPE_IP_ADDRESS) {
        ipAddressToString(value.getUInt32(), m_keypadText, sizeof(m_keypadText));
        m_cursorPosition = (int)strlen(m_keypadText);
        m_state = BEFORE_DOT;
    }
}

void NumericKeypad::initEditUnit() {
    Unit unit = m_startValue.getUnit();
    if (m_options.flags.unitChangeEnabled) {
        float value = fabsf(m_startValue.getFloat());
        if (value == 0 && m_options.max > 0 && m_options.max < 1.0f) {
            // 0 has no unit of its own: the one of the biggest value, so 0 A with
            // the max. 24 mA is edited in mA
            value = m_options.max;
        }
        unit = findDerivedUnit(value, unit);
    }
    m_options.editValueUnit = unit;
}

bool NumericKeypad::isEditing() {
    return m_state != EMPTY && m_state != START;
}

char NumericKeypad::getDotSign() {
    if (m_startValue.getType() == VALUE_TYPE_TIME_ZONE) {
        return ':';
    }
    return '.';
}

void NumericKeypad::appendEditUnit(char *text, size_t maxTextLength) {
    stringAppendString(text, maxTextLength, " ");
    stringAppendString(text, maxTextLength, getUnitName(m_options.editValueUnit));
}

void NumericKeypad::getKeypadText(char *text, size_t count) {
    getText(text, count);
}

bool NumericKeypad::getText(char *text, size_t count) {
    if (m_state == START) {
        m_startValue.toText(text, (int)count);
        if ((!m_startValue.isFloat() && !m_startValue.isDouble()) || m_startValue.unit == UNIT_UNKNOWN) {
            appendEditUnit(text, count);
        }
        return false;
    }
    stringCopy(text, count, m_keypadText);
    appendEditUnit(text, count);
    return true;
}

////////////////////////////////////////////////////////////////////////////////

Unit NumericKeypad::getEditUnit() {
    return m_options.editValueUnit;
}


// A small unit (uA, us, ns) makes sense only if the value can be set with a
// resolution below 1000 of it or if the range itself goes below that: a
// timebase in ns, not a delay set in ms
bool NumericKeypad::isSmallUnitAllowed(Unit unit) {
    float limit = getUnitFactor(unit) * 1000.0f;

    float precision = getPrecision();
    if (!isnan(precision) && precision > 0 && precision < limit) {
        return true;
    }

    float min = fabsf(m_options.min);
    if (!isnan(min) && min > 0 && min < limit) {
        return true;
    }

    float max = fabsf(m_options.max);
    if (!isnan(max) && max > 0 && max < limit) {
        return true;
    }

    return false;
}

// uA makes sense only if the value can be set with sub-mA resolution
// or if the range itself goes below 1 mA
bool NumericKeypad::isMicroAmperAllowed() {
    return isSmallUnitAllowed(UNIT_MICRO_AMPER);
}

// A makes sense only if the range reaches 1 A (unknown range is treated as unlimited)
// or if the value can't be set with sub-A resolution
bool NumericKeypad::isAmperAllowed() {
    if (isnan(m_options.min) || isnan(m_options.max)) {
        return true;
    }

    if (fabsf(m_options.min) >= 1.0f || fabsf(m_options.max) >= 1.0f) {
        return true;
    }

    float precision = getPrecision();
    if (!isnan(precision) && precision >= 1.0f) {
        return true;
    }

    return false;
}

float NumericKeypad::getPrecision() {
    return m_options.encoderPrecision;
}

Unit NumericKeypad::getSwitchToUnit() {
    Unit unit = getSmallerUnit(m_options.editValueUnit, m_options.min, getPrecision());
    if (unit == UNIT_UNKNOWN) {
        unit = getBiggestUnit(m_options.editValueUnit, m_options.max);
    }

	if (unit == UNIT_UNKNOWN) {
		return m_options.editValueUnit;
	}

    if (unit == UNIT_MICRO_AMPER) {
        if (isMicroAmperAllowed()) {
            return UNIT_MICRO_AMPER;
        } else {
            return getBiggestUnit(m_options.editValueUnit, m_options.max);
        }
    }

    if (unit == UNIT_MICRO_AMPER_PP) {
        if (isMicroAmperAllowed()) {
            return UNIT_MICRO_AMPER_PP;
        } else {
            return getBiggestUnit(m_options.editValueUnit, m_options.max);
        }
    }

    if (unit == UNIT_MICRO_SECOND || unit == UNIT_NANO_SECOND) {
        if (isSmallUnitAllowed(unit)) {
            return unit;
        } else {
            return getBiggestUnit(m_options.editValueUnit, m_options.max);
        }
    }

    if (unit == UNIT_AMPER) {
        if (isAmperAllowed()) {
            return UNIT_AMPER;
        } else {
            return getSmallestUnit(m_options.editValueUnit, m_options.min, getPrecision());
        }
    }

    if (unit == UNIT_AMPER_PP) {
        if (isAmperAllowed()) {
            return UNIT_AMPER_PP;
        } else {
            return getSmallestUnit(m_options.editValueUnit, m_options.min, getPrecision());
        }
    }

    return unit;
}

void NumericKeypad::toggleEditUnit() {
    m_options.editValueUnit = getSwitchToUnit();
}

int NumericKeypad::getCursorPosition() {
    if (m_state == START) {
        return -1;
    }

    return m_cursorPosition;
}

void NumericKeypad::setCursorPosition(int cursorPosition) {
    m_cursorPosition = cursorPosition;

    if (m_cursorPosition < 0) {
        m_cursorPosition = 0;
    } else {
        int n = (int)strlen(m_keypadText);
        if (m_cursorPosition > n) {
            m_cursorPosition = n;
        }
    }
}

////////////////////////////////////////////////////////////////////////////////

double NumericKeypad::getValue() {
    const char *p = m_keypadText;

    bool empty = true;

    // double: a long integer part doesn't overflow, the min/max check rejects it
    double a = 0;
    double b = 0;
    int sign = 1;

    if (*p == '-') {
        sign = -1;
        ++p;
    } else if (*p == '+') {
        ++p;
    }

    while (*p && *p != getDotSign()) {
        a = a * 10 + (*p - '0');
        ++p;
        empty = false;
    }

    if (*p) {
        const char *q = p + strlen(p) - 1;
        while (q != p) {
            b = (b + (*q - '0')) / 10;
            --q;
            empty = false;
        }
    }

    if (empty) {
        return NAN;
    }

    return sign * (a + b) * getUnitFactor(m_options.editValueUnit);
}

bool NumericKeypad::checkNumSignificantDecimalDigits() {
    return true;
}

void NumericKeypad::digit(int d) {
    if (m_state == START || m_state == EMPTY) {
        m_state = BEFORE_DOT;
        if (m_startValue.getType() == VALUE_TYPE_TIME_ZONE) {
            if (strlen(m_keypadText) == 0) {
                insertChar('+');
            }
        }
    } else {
        if (m_keypadText[m_cursorPosition] == '-' || m_keypadText[m_cursorPosition] == '+') {
            sound::playBeep();
            return;
        }
    }

    insertChar(d + '0');

    if (!checkNumSignificantDecimalDigits()) {
        back();
        sound::playBeep();
    }
}

void NumericKeypad::dot() {
    if (!m_options.flags.dotButtonEnabled) {
        return;
    }

    if (m_startValue.getType() == VALUE_TYPE_IP_ADDRESS) {
        if (m_state == EMPTY || m_state == START) {
            sound::playBeep();
        } else {
            insertChar(getDotSign());
        }
        return;
    }

    if (m_state == START || m_state == EMPTY) {
        if (m_startValue.getType() == VALUE_TYPE_TIME_ZONE) {
            if (strlen(m_keypadText) == 0) {
                insertChar('+');
            }
        }
        insertChar('0');
        m_state = BEFORE_DOT;
    }

    if (m_state == BEFORE_DOT && m_keypadText[m_cursorPosition] != '-' && m_keypadText[m_cursorPosition] != '+') {
        insertChar(getDotSign());
        m_state = AFTER_DOT;
    } else {
        sound::playBeep();
    }
}

void NumericKeypad::reset() {
    m_state = m_startValue.getType() != VALUE_TYPE_UNDEFINED ? START : EMPTY;
    m_keypadText[0] = 0;
    m_cursorPosition = 0;
}

void NumericKeypad::key(char ch) {
    if (ch >= '0' && ch <= '9') {
        digit(ch - '0');
    } else if (ch == '.') {
        dot();
    }
}

void NumericKeypad::key(const char *, size_t) {
    // a character of more than one byte is not a digit or the dot
}

void NumericKeypad::space() {
    // DO NOTHING
}

void NumericKeypad::caps() {
    // DO NOTHING
}

void NumericKeypad::back() {
    if (m_cursorPosition > 0) {
        if (m_keypadText[m_cursorPosition - 1] == getDotSign()) {
            m_state = BEFORE_DOT;
        }

        Keypad::back();

        int n = (int)strlen(m_keypadText);

        if (n == 1) {
            if (m_keypadText[0] == '+' || m_keypadText[0] == '-') {
                m_state = EMPTY;
            }
        } else if (n == 0) {
            m_state = EMPTY;
        }
    } else if (m_state == START) {
        m_state = EMPTY;
    } else {
        sound::playBeep();
    }
}

void NumericKeypad::clear() {
    if (m_state != START) {
        reset();
    } else {
        sound::playBeep();
    }
}

void NumericKeypad::sign() {
    if (m_options.flags.signButtonEnabled) {
        if (m_startValue.getType() == VALUE_TYPE_TIME_ZONE) {
            if (m_keypadText[0] == 0) {
                m_keypadText[0] = '-';
                m_keypadText[1] = 0;
                m_cursorPosition = 1;
                m_state = BEFORE_DOT;
            } else if (m_keypadText[0] == '-') {
                m_keypadText[0] = '+';
            } else {
                m_keypadText[0] = '-';
            }
        } else {
            if (m_keypadText[0] == '-') {
                memmove(m_keypadText, m_keypadText + 1, strlen(m_keypadText));
                if (m_cursorPosition > 0) {
                    m_cursorPosition--;
                }
            } else if (m_keypadText[0] == '+') {
                m_keypadText[0] = '-';
            } else {
                auto n = strlen(m_keypadText);
                memmove(m_keypadText + 1, m_keypadText, n);
                m_keypadText[n + 1] = 0;
                m_keypadText[0] = '-';
                m_cursorPosition++;
            }

            if (m_state == START || m_state == EMPTY) {
                m_state = BEFORE_DOT;
            }
        }
    } else {
        // not supported
        sound::playBeep();
    }
}

void NumericKeypad::unit() {
    if (m_state == START) {
        m_state = EMPTY;
    }
    toggleEditUnit();
}

bool NumericKeypad::isOkEnabled() {
    return true;
}

// A limit can be a few float steps from the decimal value it stands for (a max
// of 50 mA computed as 0.049999997): a typed value that close is the limit.
// 1E-6 of the limit is about 8 float steps, far below any resolution.
static float getLimitTolerance(float limit) {
    return fmaxf(fabsf(limit) * 1E-6f, 1E-9f);
}

void NumericKeypad::showLessThanMinErrorMessage() {
	m_appContext->errorMessage("Less than min. allowed value");
}

void NumericKeypad::showGreaterThanMaxErrorMessage() {
	m_appContext->errorMessage("Greater than max. allowed value");
}

void NumericKeypad::ok() {
    if (m_state == START) {
        if (m_startValue.getType() == VALUE_TYPE_IP_ADDRESS) {
            m_okFloatCallback(1.0f * m_startValue.getUInt32());
        } else if (m_startValue.getType() == VALUE_TYPE_TIME_ZONE) {
            m_okFloatCallback(m_startValue.getInt() / 100.0f);
        } else {
            setValue(m_startValue.isFloat() ? m_startValue.getFloat()
                                            : m_startValue.getInt());
        }

        return;
    }

    if (m_state != EMPTY) {
        if (m_startValue.getType() == VALUE_TYPE_IP_ADDRESS) {
            uint32_t ipAddress;
            if (parseIpAddress(m_keypadText, strlen(m_keypadText), ipAddress)) {
                m_okUint32Callback(ipAddress);
                m_state = START;
                m_keypadText[0] = 0;
                m_cursorPosition = 0;
            } else {
				m_appContext->errorMessage("Invalid IP address format!");
            }

            return;
        } else {
            float value = (float)getValue();
            if (isNaN(value)) {
                sound::playBeep();
                return;
            }

            if (!isNaN(m_options.min) && value < m_options.min && !(value == 0 && m_options.allowZero)) {
                if (value < m_options.min - getLimitTolerance(m_options.min)) {
					showLessThanMinErrorMessage();
                    return;
                }
                value = m_options.min;
            } else if (!isNaN(m_options.max) && value > m_options.max) {
                if (value > m_options.max + getLimitTolerance(m_options.max)) {
					showGreaterThanMaxErrorMessage();
					return;
                }
                value = m_options.max;
            }

            setValue(value);

            return;
        }
    }

    sound::playBeep();
}

void NumericKeypad::cancel() {
    if (m_cancelCallback) {
        m_cancelCallback();
    } else {
        m_appContext->popPage();
    }
}

void NumericKeypad::setValue(float value) {
    if (isRangeChanged()) {
        m_options.setRange(m_options.range);
    }
    m_okFloatCallback(value);
}

void NumericKeypad::setMaxValue() {
    setValue(m_options.max);
}

void NumericKeypad::setMinValue() {
    setValue(m_options.min);
}

void NumericKeypad::setDefValue() {
    setValue(m_options.def);
}

void NumericKeypad::selectRange(int range) {
    if (range < 0 || range >= m_options.numRanges || range == m_options.range) {
        return;
    }

    NumericKeypadRange keypadRange;
    m_options.getRange(range, keypadRange);

    m_options.range = range;
    m_options.min = keypadRange.min;
    m_options.max = keypadRange.max;
    m_options.def = keypadRange.def;
    m_options.encoderPrecision = keypadRange.precision;

    bool isUnitChanged = keypadRange.unit != m_startValue.getUnit();
    float value = keypadRange.unit == m_initialValue.getUnit() ? m_initialValue.toFloat() : 0;
    m_startValue = Value(clamp(value, m_options.min, m_options.max), keypadRange.unit);

    onLimitsChanged();

    if (m_state == START || isUnitChanged) {
        initEditUnit();
    }
}

bool NumericKeypad::isRangeChanged() {
    return m_options.range != m_initialRange;
}

void NumericKeypad::onLimitsChanged() {
}

////////////////////////////////////////////////////////////////////////////////

void onKeypadTextTouch(const WidgetCursor &widgetCursor, Event &touchEvent) {
    if (touchEvent.type != EVENT_TYPE_TOUCH_DOWN && touchEvent.type != EVENT_TYPE_TOUCH_MOVE) {
        return;
    }

    Keypad *keypad = getActiveKeypad();
    if (keypad) {
        keypad->setCursorPosition(DISPLAY_DATA_getCharIndexAtPosition(touchEvent.x, widgetCursor));
    }
}

////////////////////////////////////////////////////////////////////////////////

void data_keypad_edit_unit(DataOperationEnum operation, const WidgetCursor &widgetCursor, Value &value) {
    if (operation == DATA_OPERATION_GET) {
        Keypad *keypad = getActiveKeypad();
        if (keypad) {
            value = getUnitName(keypad->getSwitchToUnit());
        }
    }
}

void data_keypad_text(DataOperationEnum operation, const WidgetCursor &widgetCursor, Value &value) {
    if (operation == DATA_OPERATION_GET) {
        Keypad *keypad = getActiveKeypad();
        if (keypad) {
            value = keypad->getKeypadTextValue();
        }
    } else if (operation == DATA_OPERATION_GET_TEXT_CURSOR_POSITION) {
        Keypad *keypad = getActiveKeypad();
        if (keypad) {
            value = keypad->getCursorPosition();
        }
    } else if (operation == DATA_OPERATION_GET_X_SCROLL) {
        Keypad *keypad = getActiveKeypad();
        if (keypad) {
            value = keypad->getXScroll(*(WidgetCursor *)value.getVoidPointer());
        }
    }
}

void data_keypad_label(DataOperationEnum operation, const WidgetCursor &widgetCursor, Value &value) {
    if (operation == DATA_OPERATION_GET) {
        Keypad *keypad = getActiveKeypad();
        if (keypad) {
            value = keypad->getKeypadLabel();
        }
    }
}

void data_keypad_mode(DataOperationEnum operation, const WidgetCursor &widgetCursor, Value &value) {
    if (operation == DATA_OPERATION_GET) {
        Keypad *keypad = getActiveKeypad();
        if (keypad) {
            value = keypad->m_keypadMode;
        }
    }
}

void data_keypad_option1_text(DataOperationEnum operation, const WidgetCursor &widgetCursor, Value &value) {
    if (operation == DATA_OPERATION_GET) {
        NumericKeypad *keypad = getActiveNumericKeypad();
        if (keypad) {
            value = Value(keypad->m_options.option1Action != NUMERIC_KEYPAD_OPTION_ACTION_NONE ? keypad->m_options.option1ButtonText : "");
        }
    }
}

void data_keypad_option1_enabled(DataOperationEnum operation, const WidgetCursor &widgetCursor, Value &value) {
    if (operation == DATA_OPERATION_GET) {
        NumericKeypad *keypad = getActiveNumericKeypad();
        if (keypad) {
            value = (int)(keypad->m_options.option1Action != NUMERIC_KEYPAD_OPTION_ACTION_NONE);
        }
    }
}

void data_keypad_option2_text(DataOperationEnum operation, const WidgetCursor &widgetCursor, Value &value) {
    if (operation == DATA_OPERATION_GET) {
        NumericKeypad *keypad = getActiveNumericKeypad();
        if (keypad) {
            value = Value(keypad->m_options.option2Action != NUMERIC_KEYPAD_OPTION_ACTION_NONE ? keypad->m_options.option2ButtonText : "");
        }
    }
}

void data_keypad_option2_enabled(DataOperationEnum operation, const WidgetCursor &widgetCursor, Value &value) {
    if (operation == DATA_OPERATION_GET) {
        NumericKeypad *keypad = getActiveNumericKeypad();
        if (keypad) {
            value = (int)(keypad->m_options.option2Action != NUMERIC_KEYPAD_OPTION_ACTION_NONE);
        }
    }
}

void data_keypad_option3_text(DataOperationEnum operation, const WidgetCursor &widgetCursor, Value &value) {
    if (operation == DATA_OPERATION_GET) {
        NumericKeypad *keypad = getActiveNumericKeypad();
        if (keypad) {
            value = Value(keypad->m_options.option3Action != NUMERIC_KEYPAD_OPTION_ACTION_NONE ? keypad->m_options.option3ButtonText : "");
        }
    }
}

void data_keypad_option3_enabled(DataOperationEnum operation, const WidgetCursor &widgetCursor, Value &value) {
    if (operation == DATA_OPERATION_GET) {
        NumericKeypad *keypad = getActiveNumericKeypad();
        if (keypad) {
            value = (int)(keypad->m_options.option3Action != NUMERIC_KEYPAD_OPTION_ACTION_NONE);
        }
    }
}

void data_keypad_sign_enabled(DataOperationEnum operation, const WidgetCursor &widgetCursor, Value &value) {
    if (operation == DATA_OPERATION_GET) {
        NumericKeypad *keypad = getActiveNumericKeypad();
        if (keypad) {
            value = (int)keypad->m_options.flags.signButtonEnabled;
        }
    }
}

void data_keypad_dot_enabled(DataOperationEnum operation, const WidgetCursor &widgetCursor, Value &value) {
    if (operation == DATA_OPERATION_GET) {
        NumericKeypad *keypad = getActiveNumericKeypad();
        if (keypad) {
            value = (int)keypad->m_options.flags.dotButtonEnabled;
        }
    }
}

void data_keypad_unit_enabled(DataOperationEnum operation, const WidgetCursor &widgetCursor, Value &value) {
    if (operation == DATA_OPERATION_GET) {
        NumericKeypad *keypad = getActiveNumericKeypad();
        if (keypad) {
            value =
                getSmallestUnit(keypad->m_options.editValueUnit, keypad->m_options.min, keypad->getPrecision()) !=
                getBiggestUnit(keypad->m_options.editValueUnit, keypad->m_options.max);
        }
    }
}

// the number of the ranges, their names and the selected one
void data_keypad_ranges(DataOperationEnum operation, const WidgetCursor &widgetCursor, Value &value) {
    if (operation == DATA_OPERATION_COUNT || operation == DATA_OPERATION_GET) {
        NumericKeypad *keypad = getActiveNumericKeypad();
        if (keypad) {
            value = keypad->m_options.numRanges;
        }
    }
}

void data_keypad_range_name(DataOperationEnum operation, const WidgetCursor &widgetCursor, Value &value) {
    if (operation == DATA_OPERATION_GET) {
        NumericKeypad *keypad = getActiveNumericKeypad();
        if (keypad && widgetCursor.cursor >= 0 && widgetCursor.cursor < keypad->m_options.numRanges) {
            NumericKeypadRange keypadRange;
            keypad->m_options.getRange(widgetCursor.cursor, keypadRange);
            value = keypadRange.name;
        }
    }
}

void data_keypad_range(DataOperationEnum operation, const WidgetCursor &widgetCursor, Value &value) {
    if (operation == DATA_OPERATION_GET) {
        NumericKeypad *keypad = getActiveNumericKeypad();
        if (keypad) {
            value = keypad->m_options.range;
        }
    }
}

void data_keypad_ok_enabled(DataOperationEnum operation, const WidgetCursor &widgetCursor, Value &value) {
    if (operation == DATA_OPERATION_GET) {
        Keypad *keypad = getActiveKeypad();
        if (keypad) {
            value = keypad->isOkEnabled() ? 1 : 0;
        }
    }
}

void data_keypad_can_set_default(DataOperationEnum operation, const WidgetCursor &widgetCursor, Value &value) {
    if (operation == DATA_OPERATION_GET) {
        Keypad *keypad = getActiveKeypad();
        if (keypad) {
            value = keypad->canSetDefault();
        }
    }
}

void action_keypad_key() {
    getActiveKeypad()->key();
}

void action_keypad_space() {
    getActiveKeypad()->space();
}

void action_keypad_back() {
    getActiveKeypad()->back();
}

void action_keypad_clear() {
    getActiveKeypad()->clear();
}

void action_toggle_keypad_mode() {
    auto keypad = getActiveKeypad();
    if (keypad->m_keypadMode == KEYPAD_MODE_LOWERCASE) {
        getActiveKeypad()->m_keypadMode = KEYPAD_MODE_UPPERCASE;
    } else if (keypad->m_keypadMode == KEYPAD_MODE_UPPERCASE) {
        getActiveKeypad()->m_keypadMode = KEYPAD_MODE_SYMBOL;
    } else {
        getActiveKeypad()->m_keypadMode = KEYPAD_MODE_LOWERCASE;
    }
}

void action_keypad_ok() {
    getActiveKeypad()->ok();
}

void action_keypad_cancel() {
    getActiveKeypad()->cancel();
}

void action_keypad_set_default() {
    getActiveKeypad()->setDefault();
}

void action_keypad_sign() {
    getActiveKeypad()->sign();
}

void action_keypad_unit() {
    getActiveKeypad()->unit();
}

void action_keypad_range() {
    NumericKeypad *keypad = getActiveNumericKeypad();
    if (keypad) {
        keypad->selectRange(getFoundWidgetAtDown().cursor);
    }
}

void action_keypad_option1() {
    executeNumericKeypadOptionHook(1);
}

void action_keypad_option2() {
    executeNumericKeypadOptionHook(2);
}

void action_keypad_option3() {
    executeNumericKeypadOptionHook(3);
}

} // namespace gui
} // namespace eez

#endif

#endif // EEZ_OPTION_GUI
