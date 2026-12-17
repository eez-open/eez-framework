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

#include <eez/gui/widgets/button.h>
#include <eez/gui/widgets/rectangle.h>
#include <eez/gui/widgets/text.h>
#include <eez/gui/data.h>

namespace eez {
namespace gui {

extern Value g_alertMessage;

// Copies the text into the buffer of the given size (with the terminating 0). A
// longer text is cut at a UTF-8 character boundary. A null text is copied as an
// empty text.
void copyTextToBuffer(char *buffer, size_t bufferSize, const char *text);
// the same for the text of the value
void copyValueTextToBuffer(char *buffer, size_t bufferSize, const Value &value);

////////////////////////////////////////////////////////////////////////////////

class Page {
    friend class AppContext;
    friend class ToastStack;

public:
    virtual ~Page() {
    }

    virtual void pageAlloc();
    // The page is not drawn anymore. This is later than pageClosed: a closed
    // page is drawn until its animation ends.
    virtual void pageFree();

    // the page is shown: it is opened, the pages above it are closed or its
    // stack is shown again
    virtual void pageWillAppear();
    // the page is closed, it is not on a page stack anymore
    virtual void pageClosed();

    // true: the page doesn't stay open when another page stack is shown instead
    // of its stack, it is closed then with the pages above it
    virtual bool closeWhenHidden();

    virtual void onEncoder(int counter);
    virtual void onEncoderClicked();
    virtual Unit getEncoderUnit();

    virtual int getDirty();
    virtual void set();
    virtual void discard();

    virtual bool showAreYouSureOnDiscard();

    // the app context in which the page was shown last, the device app context if
    // the page was never shown
    AppContext *getPageAppContext();

private:
    // set by the app context when it shows the page
    AppContext *m_pageAppContext = nullptr;
};

////////////////////////////////////////////////////////////////////////////////

class SetPage : public Page {
public:
    virtual void edit();

protected:
    int16_t editDataId;

    static void onSetValue(float value);
    virtual void setValue(float value);
};

////////////////////////////////////////////////////////////////////////////////

class InternalPage : public Page {
public:
    virtual void updateInternalPage() = 0;
	virtual WidgetCursor findWidgetInternalPage(int x, int y, bool clicked) = 0;
    virtual bool canClickPassThrough();
    virtual bool closeIfTouchedOutside();
    // touched outside
    virtual void close();

    int x;
    int y;
    int width;
    int height;

protected:
    Widget widget;
};

////////////////////////////////////////////////////////////////////////////////

class SelectFromEnumPage : public InternalPage {
public:
    typedef void (*EnumDefinitionFunc)(DataOperationEnum operation, const WidgetCursor &widgetCursor, Value &value);

    static void pushSelectFromEnumPage(
        AppContext *appContext,
        EnumDefinitionFunc enumDefinitionFunc,
        uint16_t currentValue,
        bool (*disabledCallback)(uint16_t value),
        void (*onSet)(uint16_t)
    );

    // the function of the items, if the page is active
    static EnumDefinitionFunc getActiveSelectEnumDefinitionFunc();
    static void selectEnumItem();
    static void popSelectFromEnumPage();

    void init(
        AppContext *appContext_,
        EnumDefinitionFunc enumDefinitionFunc_,
        uint16_t currentValue_,
        bool (*disabledCallback_)(uint16_t value),
        void (*onSet_)(uint16_t)
    );

    void init();

    void updateInternalPage() override;
    WidgetCursor findWidgetInternalPage(int x, int y, bool clicked) override;

    AppContext *appContext;

private:
    EnumDefinitionFunc enumDefinitionFunc;

    int numItems;
    int numColumns;
    int itemWidth;
    int itemHeight;

    int activeItemIndex;

    bool dirty;

    uint16_t getValue(int i);
    bool getLabel(int i, char *text, int count);

    uint16_t currentValue;
    bool (*disabledCallback)(uint16_t value);
    void (*onSet)(uint16_t);

    bool calcSize();
    void findPagePosition();

    bool isDisabled(int i);

    void getItemPosition(int itemIndex, int &x, int &y);

	void doSelectEnumItem();
};

////////////////////////////////////////////////////////////////////////////////

enum MenuType {
    MENU_TYPE_BUTTON
};

// the max. number of buttons of the menu with buttons and of the question page
static const size_t MAX_MENU_ITEMS = 4;

// sizes of the text buffers of the menu with buttons and of the question page
static const size_t MAX_MENU_MESSAGE_LENGTH = 200;
static const size_t MAX_MENU_ITEM_LENGTH = 48;

// menuItems: ends with nullptr, only the first MAX_MENU_ITEMS items are shown
void showMenu(AppContext *appContext, const char *message, MenuType menuType, const char **menuItems, void(*callback)(int));

// The menu page is one object: the texts are copied into it.
class MenuWithButtonsPage : public InternalPage {
public:
    static MenuWithButtonsPage *create(AppContext *appContext, const char *message, const char **menuItems, void (*callback)(int));

    void updateInternalPage() override;
    WidgetCursor findWidgetInternalPage(int x, int y, bool clicked) override;

    static void executeAction();

private:
    AppContext *m_appContext;
    RectangleWidget m_containerRectangleWidget;
    TextWidget m_messageTextWidget;
    TextWidget m_buttonTextWidgets[MAX_MENU_ITEMS];
    size_t m_numButtonTextWidgets;
    void (*m_callback)(int);

    char m_messageBuffer[MAX_MENU_MESSAGE_LENGTH];
    char m_buttonTextBuffers[MAX_MENU_ITEMS][MAX_MENU_ITEM_LENGTH];

    // drawn again only after init or when another button is pressed
    bool m_dirty;
    WidgetCursor m_lastActiveWidget;

    void init(AppContext *appContext, const char *message, const char **menuItems, void(*callback)(int));
};

////////////////////////////////////////////////////////////////////////////////

// The question page is one object: a new question replaces the question shown
// before. The texts are copied into it. It shows at most MAX_MENU_ITEMS buttons.
class QuestionPage : public InternalPage {
public:
    // dismissed: called when the page is closed without a button (closed by
    // code, replaced by a newer question)
    static QuestionPage *create(AppContext *appContext, const Value &message, const Value &buttons, void *userParam, void (*callback)(void *userParam, unsigned buttonIndex), void (*dismissed)(void *userParam) = nullptr);

    void pageClosed() override;

    void updateInternalPage() override;
    WidgetCursor findWidgetInternalPage(int x, int y, bool clicked) override;

    static void executeAction();

private:
    AppContext *m_appContext;
    void *m_userParam;
    void (*m_callback)(void *userParam, unsigned buttonIndex);
    void (*m_dismissed)(void *userParam);

    RectangleWidget m_containerRectangleWidget;
    TextWidget m_messageTextWidget;
    TextWidget m_buttonTextWidgets[MAX_MENU_ITEMS];
    size_t m_numButtonTextWidgets;

    char m_messageBuffer[MAX_MENU_MESSAGE_LENGTH];
    char m_buttonTextBuffers[MAX_MENU_ITEMS][MAX_MENU_ITEM_LENGTH];

    // drawn again only after init or when another button is pressed
    bool m_dirty;
    WidgetCursor m_lastActiveWidget;

    void init(AppContext *appContext, const Value &message, const Value &buttons, void *userParam, void (*callback)(void *userParam, unsigned buttonIndex), void (*dismissed)(void *userParam));
    void dismiss();
};

} // namespace gui
} // namespace eez
