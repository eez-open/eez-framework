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

#include <eez/gui/gui.h>

namespace eez {
namespace gui {

////////////////////////////////////////////////////////////////////////////////

enum KeypadMode {
    KEYPAD_MODE_LOWERCASE,
    KEYPAD_MODE_UPPERCASE,
    KEYPAD_MODE_SYMBOL
};

class Keypad : public Page {
  public:
    AppContext *getAppContext() { return m_appContext;  }

    // the text is UTF-8, minChars_ and maxChars_ are its length in bytes (the
    // ok callback can copy it into a buffer of that size)
	void start(AppContext *appContext, const char *label, const char *text, int minChars_, int maxChars_, bool isPassword_, void(*ok)(char *), void(*cancel)(), void(*setDefault)());

    void pageAlloc();
    void pageFree();

    // the key of the first character of the label of the widget found at touch
    // down: key(char) for a one byte character, else key(character, length)
    void key();
    virtual void key(char ch);
    virtual void key(const char *character, size_t length);
    virtual void space();
    virtual void back();
    virtual void clear();
    virtual void sign();
    virtual void unit();
    virtual bool isOkEnabled();
    virtual void ok();
    virtual void cancel();
    virtual bool canSetDefault();
    virtual void setDefault();

    virtual void getKeypadText(char *text, size_t count);
    // the text as a string value, a new one only when the text has changed
    // (it is read in every frame)
    Value getKeypadTextValue();

    void insertChar(char c);
    // inserts the length bytes of one UTF-8 character at the cursor
    void insertChar(const char *character, size_t length);

    virtual Unit getSwitchToUnit() {
        return UNIT_UNKNOWN;
    }

    KeypadMode m_keypadMode;

    // the cursor position is a character index into the text of getKeypadText
    virtual int getCursorPosition();
    virtual void setCursorPosition(int cursorPosition);

    int getXScroll(const WidgetCursor &widgetCursor);

    const char *getKeypadLabel();

protected:
    AppContext *m_appContext;

    char m_label[MAX_KEYPAD_LABEL_LENGTH + 1];
    char m_keypadText[MAX_KEYPAD_TEXT_LENGTH + 2];
    int m_cursorPosition;
    int m_xScroll;
    int m_minChars;
    int m_maxChars;

    void init(AppContext *appContext, const char *label);

private:
    bool m_isPassword;
    uint32_t m_lastKeyAppendTimeMs;

    // the last value of getKeypadTextValue
    Value m_keypadTextValue;

    void (*m_okCallback)(char *);
    void (*m_cancelCallback)();
    void (*m_setDefaultCallback)();
};

////////////////////////////////////////////////////////////////////////////////

enum {
    NUMERIC_KEYPAD_OPTION_ACTION_NONE,
    NUMERIC_KEYPAD_OPTION_ACTION_MAX,
    NUMERIC_KEYPAD_OPTION_ACTION_MIN,
    NUMERIC_KEYPAD_OPTION_ACTION_DEF,
    NUMERIC_KEYPAD_OPTION_USER = NUMERIC_KEYPAD_OPTION_ACTION_DEF + 1
};

// A range of the edited value (e.g. of an analog output): its name on the
// keypad and the parameters of a value in it (see NumericKeypadOptions).
struct NumericKeypadRange {
    Value name;
    // what the value is in this range (Voltage, Current)
    Value info;
    float min = NAN;
    float max = NAN;
    float def = NAN;
    // the base unit of the value
    Unit unit = UNIT_UNKNOWN;
    float precision = NAN;
};

struct NumericKeypadOptions {
    NumericKeypadOptions();

	int pageId;

    int slotIndex;
	int subchannelIndex;

    Unit editValueUnit;

    bool allowZero;
    float min;
    float max;
    float def;

    struct {
        unsigned checkWhileTyping : 1;
        unsigned signButtonEnabled : 1;
        unsigned dotButtonEnabled : 1;
        unsigned unitChangeEnabled: 1;
    } flags;

    int option1Action;
    const char *option1ButtonText;

    int option2Action;
    const char *option2ButtonText;

    int option3Action;
    const char *option3ButtonText;

    float encoderPrecision;

    // The ranges of the value that can be selected on the keypad (0: it has
    // none), the selected one (-1: none of them) and the callback that gives a
    // range. A range selected on the keypad is set together with the value (ok,
    // max, min and def): setRange is called right before the ok callback of the
    // value, only if the range is changed.
    int numRanges;
    int range;
    void (*getRange)(int range, NumericKeypadRange &keypadRange);
    void (*setRange)(int range);

	void enableMaxButton();
	void enableMinButton();
	void enableDefButton();
};

enum NumericKeypadState {
    START,
    EMPTY,
    D0,
    D1,
    DOT,
    D2,
    D3,

    BEFORE_DOT,
    AFTER_DOT
};

class NumericKeypad : public Keypad {
public:
    void init(
        AppContext *appContext,
        const char *label,
        const Value &value,
        NumericKeypadOptions &options,
        void (*okFloat)(float),
        void (*okUint32)(uint32_t),
        void (*cancel)()
    );

    bool isEditing();

    Unit getEditUnit();

    void getKeypadText(char *text, size_t count) override;
    virtual bool getText(char *text, size_t count);

    void key(char ch) override;
    void key(const char *character, size_t length) override;
    void space() override;
    void caps();
    void back() override;
    void clear() override;
    void sign() override;
    void unit() override;
    bool isOkEnabled() override;
    void ok() override;
    void cancel() override;

    void setMaxValue();
    void setMinValue();
    void setDefValue();

    // The keypad takes the limits, the unit and the precision of the range. The
    // start value becomes the closest value in the range, or the one closest to
    // 0 when the range is of another quantity. The typed text stays.
    void selectRange(int range);
    bool isRangeChanged();

	bool isSmallUnitAllowed(Unit unit);
	virtual bool isMicroAmperAllowed();
	virtual bool isAmperAllowed();

    Unit getSwitchToUnit() override;

	virtual void showLessThanMinErrorMessage();
	virtual void showGreaterThanMaxErrorMessage();

    virtual int getCursorPosition() override;
    virtual void setCursorPosition(int cursorPosition) override;

    virtual float getPrecision();

    NumericKeypadOptions m_options;

protected:
    Value m_startValue;
    // The value and the selected range the keypad is started with. m_startValue
    // is the value in the range selected now (m_options.range).
    Value m_initialValue;
    int m_initialRange;
    NumericKeypadState m_state;
    void (*m_okFloatCallback)(float);
    void (*m_okUint32Callback)(uint32_t);
    void (*m_cancelCallback)();

    // the unit the start value is edited in
    void initEditUnit();

    // sets the range if it is changed, then the value
    void setValue(float value);
    // the limits are changed (selectRange), e.g. to choose the keys for them
    virtual void onLimitsChanged();

    void appendEditUnit(char *text, size_t maxTextLength);
    double getValue();
    char getDotSign();

    void toggleEditUnit();
    bool checkNumSignificantDecimalDigits();
    void digit(int d);
    void dot();
    void reset();
};

// optionActionIndex: possible values are 1, 2 and 3 (for three possible optional actions)
void executeNumericKeypadOptionHook(int optionActionIndex);

////////////////////////////////////////////////////////////////////////////////

Keypad *getActiveKeypad();
NumericKeypad *getActiveNumericKeypad();

void onKeypadTextTouch(const WidgetCursor &widgetCursor, Event &touchEvent);

} // namespace gui
} // namespace eez
