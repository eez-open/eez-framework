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

#include <string.h>

#include <eez/gui/gui.h>
#if OPTION_KEYPAD
#include <eez/gui/keypad.h>
#endif

namespace eez {
namespace gui {

Value g_alertMessage;

////////////////////////////////////////////////////////////////////////////////

// Removes an incomplete UTF-8 character from the end of the text, left there
// when a longer text was cut.
static void removeIncompleteUtf8Char(char *text) {
    size_t n = strlen(text);

    // the first byte of the last character
    size_t start = n;
    while (start > 0 && ((uint8_t)text[start - 1] & 0xC0) == 0x80) {
        start--;
    }
    if (start == 0) {
        return;
    }
    start--;

    uint8_t first = (uint8_t)text[start];
    size_t length = (first & 0xE0) == 0xC0 ? 2 : (first & 0xF0) == 0xE0 ? 3 : (first & 0xF8) == 0xF0 ? 4 : 1;
    if (n - start < length) {
        text[start] = 0;
    }
}

void copyTextToBuffer(char *buffer, size_t bufferSize, const char *text) {
    if (bufferSize == 0) {
        return;
    }

    size_t n = text ? strlen(text) : 0;
    if (n < bufferSize) {
        memmove(buffer, text ? text : "", n + 1);
    } else {
        memmove(buffer, text, bufferSize - 1);
        buffer[bufferSize - 1] = 0;
        removeIncompleteUtf8Char(buffer);
    }
}

void copyValueTextToBuffer(char *buffer, size_t bufferSize, const Value &value) {
    value.toText(buffer, (int)bufferSize);
    if (strlen(buffer) + 1 == bufferSize) {
        // the text can be cut
        removeIncompleteUtf8Char(buffer);
    }
}

void data_alert_message(DataOperationEnum operation, const WidgetCursor &widgetCursor, Value &value) {
    if (operation == DATA_OPERATION_GET) {
        value = g_alertMessage;
    } else if (operation == DATA_OPERATION_SET) {
        g_alertMessage = value;
    }
}

////////////////////////////////////////////////////////////////////////////////

void Page::pageAlloc() {
}

void Page::pageFree() {
}

void Page::pageWillAppear() {
}

void Page::pageClosed() {
}

bool Page::closeWhenHidden() {
    return false;
}

void Page::onEncoder(int counter) {
}

void Page::onEncoderClicked() {
}

Unit Page::getEncoderUnit() {
    return UNIT_UNKNOWN;
}

int Page::getDirty() {
    return 0;
}

void Page::set() {
}

void Page::discard() {
    getPageAppContext()->popPage();
}

bool Page::showAreYouSureOnDiscard() {
    return true;
}

AppContext *Page::getPageAppContext() {
    return m_pageAppContext ? m_pageAppContext : getAppContextFromId(APP_CONTEXT_ID_DEVICE);
}

////////////////////////////////////////////////////////////////////////////////

void SetPage::edit() {
}

// The keypad that edited the value is closed, the page below it gets the value.
void SetPage::onSetValue(float value) {
#if OPTION_KEYPAD
    auto keypad = getActiveKeypad();
    AppContext *appContext = keypad ? keypad->getPageAppContext() : getAppContextFromId(APP_CONTEXT_ID_DEVICE);
#else
    AppContext *appContext = getAppContextFromId(APP_CONTEXT_ID_DEVICE);
#endif

    appContext->popPage();
    SetPage *page = (SetPage *)appContext->getActivePage();
    if (page) {
        page->setValue(value);
    }
}

void SetPage::setValue(float value) {
}

////////////////////////////////////////////////////////////////////////////////

bool InternalPage::canClickPassThrough() {
    return false;
}

bool InternalPage::closeIfTouchedOutside() {
    return true;
}

void InternalPage::close() {
    getPageAppContext()->popPage();
}

////////////////////////////////////////////////////////////////////////////////

SelectFromEnumPage g_selectFromEnumPage;

void SelectFromEnumPage::pushSelectFromEnumPage(
    AppContext *appContext,
    EnumDefinitionFunc enumDefinitionFunc,
    uint16_t currentValue,
    bool (*disabledCallback)(uint16_t value),
    void (*onSet)(uint16_t)
) {
	g_selectFromEnumPage.init(appContext, enumDefinitionFunc, currentValue, disabledCallback, onSet);
    appContext->pushPage(INTERNAL_PAGE_ID_SELECT_FROM_ENUM, PAGE_ANIMATION_FADE, &g_selectFromEnumPage);
}

SelectFromEnumPage::EnumDefinitionFunc SelectFromEnumPage::getActiveSelectEnumDefinitionFunc() {
    if (g_selectFromEnumPage.appContext && g_selectFromEnumPage.appContext->getActivePage() == &g_selectFromEnumPage) {
        return g_selectFromEnumPage.enumDefinitionFunc;
    }
    return nullptr;
}

void SelectFromEnumPage::selectEnumItem() {
    g_selectFromEnumPage.doSelectEnumItem();
}

void SelectFromEnumPage::popSelectFromEnumPage() {
    if (g_selectFromEnumPage.appContext) {
        g_selectFromEnumPage.appContext->popPage();
    }
}

void SelectFromEnumPage::init(
    AppContext *appContext_,
    EnumDefinitionFunc enumDefinitionFunc_,
    uint16_t currentValue_,
    bool (*disabledCallback_)(uint16_t value),
    void (*onSet_)(uint16_t)
) {
    appContext = appContext_;
	enumDefinitionFunc = enumDefinitionFunc_;
	currentValue = currentValue_;
	disabledCallback = disabledCallback_;
	onSet = onSet_;

    init();
}


void SelectFromEnumPage::init() {
    numColumns = 1;
    if (!calcSize()) {
        numColumns = 2;
        calcSize();
    }

    activeItemIndex = -1;

    findPagePosition();
}

uint16_t SelectFromEnumPage::getValue(int i) {
    Value value;
    WidgetCursor widgetCursor;
    widgetCursor.cursor = i;
    enumDefinitionFunc(DATA_OPERATION_GET_VALUE, widgetCursor, value);
    // the enum values are uint16_t, given as a uint8, uint16 or int value
    return (uint16_t)value.toInt32();
}

bool SelectFromEnumPage::getLabel(int i, char *text, int count) {
    Value value;
    WidgetCursor widgetCursor;
    widgetCursor.cursor = i;
    enumDefinitionFunc(DATA_OPERATION_GET_LABEL, widgetCursor, value);
    if (value.getType() == VALUE_TYPE_UNDEFINED) {
        return false;
    }
    if (text) {
        value.toText(text, count);
    }
    return true;
}

bool SelectFromEnumPage::isDisabled(int i) {
    return disabledCallback && disabledCallback(getValue(i));
}

// returns false if it doesn't fit vertically and numColumns is 1
bool SelectFromEnumPage::calcSize() {
    const Style *containerStyle = getStyle(EEZ_STYLE_ID_SELECT_ENUM_ITEM_POPUP_CONTAINER);
    const Style *itemStyle = getStyle(EEZ_STYLE_ID_SELECT_ENUM_ITEM_POPUP_ITEM);

    font::Font font = styleGetFont(itemStyle);

    // calculate geometry
    itemHeight = itemStyle->paddingTop + font.getHeight() + itemStyle->paddingBottom;
    itemWidth = 0;

    char text[64];

    numItems = 0;
    for (int i = 0; getLabel(i, nullptr, 0); ++i) {
        ++numItems;
    }

    for (int i = 0; i < numItems; ++i) {
        getLabel(i, text, sizeof(text));
        int width = display::measureStr(text, -1, font);
        if (width > itemWidth) {
            itemWidth = width;
        }
    }

    itemWidth = itemStyle->paddingLeft + itemWidth + itemStyle->paddingRight;

    Rect rect;
    appContext->getBoundingRect(rect);

    int insetWidth = containerStyle->borderSizeLeft + containerStyle->paddingLeft + containerStyle->paddingRight + containerStyle->borderSizeRight;
    int insetHeight = containerStyle->borderSizeTop + containerStyle->paddingTop + containerStyle->paddingBottom + containerStyle->borderSizeBottom;

    width = insetWidth + (numColumns == 2 ? itemWidth + containerStyle->paddingLeft + itemWidth : itemWidth);
    if (width > rect.w) {
        width = rect.w;
    }

    height = insetHeight + (numColumns == 2 ? (numItems + 1) / 2 : numItems) * itemHeight;
    if (height > rect.h) {
        if (numColumns == 1) {
            return false;
        }
        height = rect.h;
    }

    return true;
}

void SelectFromEnumPage::findPagePosition() {
    Rect rect;
    appContext->getBoundingRect(rect);

    const WidgetCursor &widgetCursorAtTouchDown = getFoundWidgetAtDown();
    if (widgetCursorAtTouchDown.widget) {
        // under the widget, the right edges aligned, inside the margins
        x = widgetCursorAtTouchDown.x + widgetCursorAtTouchDown.w - width;
        int xMargin = MAX(MIN(22, (rect.w - width) / 2), 0);
        int right = rect.x + rect.w - xMargin;
        if (x + width > right) {
            x = right - width;
        }
        // (a narrow widget near the left edge)
        int left = rect.x + xMargin;
        if (x < left) {
            x = left;
        }

        y = widgetCursorAtTouchDown.y + widgetCursorAtTouchDown.h;
        int yMargin = MAX(MIN(30, (rect.h - height) / 2), 0);
        int bottom = rect.y + rect.h - yMargin;
        if (y + height > bottom) {
            y = bottom - height;
        }
    } else {
        x = rect.x + (rect.w - width) / 2;
        y = rect.y + (rect.h - height) / 2;
    }
}

void SelectFromEnumPage::updateInternalPage() {
    WidgetCursor &widgetCursor = g_widgetCursor;

    if (widgetCursor.hasPreviousState && !dirty) {
		return;
    }

    const Style *containerStyle = getStyle(EEZ_STYLE_ID_SELECT_ENUM_ITEM_POPUP_CONTAINER);
	const Style *itemStyle = getStyle(EEZ_STYLE_ID_SELECT_ENUM_ITEM_POPUP_ITEM);

    // the border and the background of the container style
    int x1 = x;
    int y1 = y;
    int x2 = x + width - 1;
    int y2 = y + height - 1;
    drawBorderAndBackground(x1, y1, x2, y2, containerStyle, containerStyle->backgroundColor);

    // the container is the background of the items (below their rounded
    // corners when an item is drawn again, e.g. pressed)
    if (g_findCallback == nullptr && !widgetCursor.refreshed) {
        widgetCursor.pushBackground(x, y, containerStyle, false);
    }

    // draw labels: the item with the current value is selected (its selected
    // state style, or drawn active without it), the touched item is pressed,
    // a disabled item has the disabled state
    char text[64];
    for (int i = 0; getLabel(i, nullptr, 0); ++i) {
        int xItem, yItem;
        getItemPosition(i, xItem, yItem);

        getLabel(i, text, sizeof(text));
        bool pressed = i == activeItemIndex;
        bool selected = currentValue == getValue(i);
        unsigned states = getDisabledStateFlag(isDisabled(i)) | (selected ? STYLE_STATE_FLAG(STYLE_STATE_SELECTED) : 0);
        auto stateStyle = getWidgetStateStyle(itemStyle, pressed, false, states);
        bool active = stateStyle.active || (selected && !styleHasStateStyle(itemStyle, STYLE_STATE_SELECTED));
        drawText(
            text, -1,
            xItem, yItem, itemWidth, itemHeight,
            stateStyle.style,
            active
        );
    }

    if (g_findCallback == nullptr && !widgetCursor.refreshed) {
        widgetCursor.popBackground();
    }

    dirty = false;
}

WidgetCursor SelectFromEnumPage::findWidgetInternalPage(int x, int y, bool clicked) {
    const WidgetCursor &widgetCursor = g_widgetCursor;

    for (int i = 0; i < numItems; ++i) {
        int xItem, yItem;
        getItemPosition(i, xItem, yItem);
        if (!isDisabled(i)) {
        	if (x >= xItem && x < xItem + itemWidth && y >= yItem && y < yItem + itemHeight) {

                if (clicked) {
                    activeItemIndex = i;
                    currentValue = getValue(i);
                    dirty = true;
                }

        		widget.action = ACTION_ID_INTERNAL_SELECT_ENUM_ITEM;
        		widget.data = (uint16_t)i;
        		// the box of the item (its touch detection rectangle)
        		WidgetCursor found(g_mainAssets, appContext, &widget, xItem, yItem, widgetCursor.currentState, widgetCursor.refreshed, widgetCursor.hasPreviousState);
        		found.w = itemWidth;
        		found.h = itemHeight;
        		return found;
        	}
        }
    }

    return WidgetCursor();
}

void SelectFromEnumPage::doSelectEnumItem() {
    int itemIndex = getFoundWidgetAtDown().widget->data;
	if (onSet) {
		onSet(getValue(itemIndex));
	} else {
		appContext->popPage();
	}
}

void SelectFromEnumPage::getItemPosition(int itemIndex, int &xItem, int &yItem) {
    const Style *containerStyle = getStyle(EEZ_STYLE_ID_SELECT_ENUM_ITEM_POPUP_CONTAINER);

    // inside the border and the padding
    int xContent = x + containerStyle->borderSizeLeft + containerStyle->paddingLeft;
    int yContent = y + containerStyle->borderSizeTop + containerStyle->paddingTop;
    if (numColumns == 1 || itemIndex < (numItems + 1) / 2) {
        xItem = xContent;
        yItem = yContent + itemIndex * itemHeight;
    } else {
        xItem = xContent + itemWidth + containerStyle->paddingLeft / 2;
        yItem = yContent + (itemIndex - (numItems + 1) / 2) * itemHeight;
    }
}

////////////////////////////////////////////////////////////////////////////////

void showMenu(AppContext *appContext, const char *message, MenuType menuType, const char **menuItems, void(*callback)(int)) {
    if (menuType == MENU_TYPE_BUTTON) {
		appContext->pushPage(INTERNAL_PAGE_ID_MENU_WITH_BUTTONS, PAGE_ANIMATION_FADE, MenuWithButtonsPage::create(appContext, message, menuItems, callback));
    }
}

////////////////////////////////////////////////////////////////////////////////

static MenuWithButtonsPage g_menuWithButtonsPage;

MenuWithButtonsPage *MenuWithButtonsPage::create(AppContext *appContext, const char *message, const char **menuItems, void(*callback)(int)) {
    MenuWithButtonsPage *page = &g_menuWithButtonsPage;

    page->init(appContext, message, menuItems, callback);

    return page;
}

void MenuWithButtonsPage::init(AppContext *appContext, const char *message, const char **menuItems, void(*callback)(int)) {
    m_appContext = appContext;
    m_callback = callback;

    m_containerRectangleWidget.type = WIDGET_TYPE_RECTANGLE;
    m_containerRectangleWidget.data = EEZ_DATA_ID_NONE;
    m_containerRectangleWidget.action = EEZ_ACTION_ID_NONE;
    m_containerRectangleWidget.style = EEZ_STYLE_ID_MENU_WITH_BUTTONS_CONTAINER;

    // the texts are copied into the page: the widget texts are offsets from the
    // widgets (AssetsPtr), they can't point far away (e.g. to the stack)
    copyTextToBuffer(m_messageBuffer, sizeof(m_messageBuffer), message);

    m_messageTextWidget.type = WIDGET_TYPE_TEXT;
    m_messageTextWidget.data = EEZ_DATA_ID_NONE;
    m_messageTextWidget.action = EEZ_ACTION_ID_NONE;
    m_messageTextWidget.style = EEZ_STYLE_ID_MENU_WITH_BUTTONS_MESSAGE;
    m_messageTextWidget.text = m_messageBuffer;
    m_messageTextWidget.flags = 0;
    TextWidget_autoSize(m_messageTextWidget);

    size_t i;

    for (i = 0; i < MAX_MENU_ITEMS && menuItems && menuItems[i]; i++) {
        copyTextToBuffer(m_buttonTextBuffers[i], sizeof(m_buttonTextBuffers[i]), menuItems[i]);

        m_buttonTextWidgets[i].type = WIDGET_TYPE_TEXT;
        m_buttonTextWidgets[i].data = EEZ_DATA_ID_NONE;
        m_buttonTextWidgets[i].action = ACTION_ID_INTERNAL_MENU_WITH_BUTTONS;
        m_buttonTextWidgets[i].style = EEZ_STYLE_ID_MENU_WITH_BUTTONS_BUTTON;
        m_buttonTextWidgets[i].text = m_buttonTextBuffers[i];
        m_buttonTextWidgets[i].flags = 0;
        TextWidget_autoSize(m_buttonTextWidgets[i]);
    }

    m_numButtonTextWidgets = i;

    const Style *styleContainer = getStyle(EEZ_STYLE_ID_MENU_WITH_BUTTONS_CONTAINER);
    const Style *styleButton = getStyle(EEZ_STYLE_ID_MENU_WITH_BUTTONS_BUTTON);

    int maxMenuItemWidth = 0;
    for (size_t i = 0; i < m_numButtonTextWidgets; i++) {
        maxMenuItemWidth = MAX(maxMenuItemWidth, m_buttonTextWidgets[i].width);
    }

    int menuItemsWidth = 0;
    int menuItemsHeight = 0;
    if (m_numButtonTextWidgets > 0) {
        menuItemsWidth = (int)(maxMenuItemWidth * m_numButtonTextWidgets + (m_numButtonTextWidgets - 1) * styleButton->paddingLeft);
        menuItemsHeight = m_buttonTextWidgets[0].height;
    }

    int contentWidth = MAX(m_messageTextWidget.width, menuItemsWidth);
    int contentHeight = m_messageTextWidget.height + menuItemsHeight;

    width = styleContainer->borderSizeLeft + styleContainer->paddingLeft + contentWidth + styleContainer->paddingRight + styleContainer->borderSizeRight;
    height = styleContainer->borderSizeTop + styleContainer->paddingTop + contentHeight + styleContainer->paddingBottom + styleContainer->borderSizeBottom;

    Rect rect;
    m_appContext->getBoundingRect(rect);

    x = rect.x + (rect.w - width) / 2;
    y = rect.y + (rect.h - height) / 2;

    m_containerRectangleWidget.x = 0;
    m_containerRectangleWidget.y = 0;
    m_containerRectangleWidget.width = width;
    m_containerRectangleWidget.height = height;

    m_messageTextWidget.x = styleContainer->borderSizeLeft + styleContainer->paddingLeft + (contentWidth - m_messageTextWidget.width) / 2;
    m_messageTextWidget.y = styleContainer->borderSizeTop + styleContainer->paddingTop;

    int xButtonTextWidget = styleContainer->borderSizeLeft + styleContainer->paddingLeft + (contentWidth - menuItemsWidth) / 2;
    int yButtonTextWidget = styleContainer->borderSizeTop + styleContainer->paddingTop + m_messageTextWidget.height;
    for (size_t i = 0; i < m_numButtonTextWidgets; i++) {
        m_buttonTextWidgets[i].x = xButtonTextWidget;
        m_buttonTextWidgets[i].y = yButtonTextWidget;
        m_buttonTextWidgets[i].width = maxMenuItemWidth;
        xButtonTextWidget += maxMenuItemWidth + styleButton->paddingLeft;
    }

    m_dirty = true;
}

void MenuWithButtonsPage::updateInternalPage() {
    WidgetCursor &widgetCursor = g_widgetCursor;

    if (widgetCursor.hasPreviousState && !m_dirty && g_activeWidget == m_lastActiveWidget) {
        return;
    }

    m_dirty = false;
    m_lastActiveWidget = g_activeWidget;

    auto savedWidgetCursor = widgetCursor;

    widgetCursor.widget = &m_containerRectangleWidget;
    widgetCursor.x = x + m_containerRectangleWidget.x;
    widgetCursor.y = y + m_containerRectangleWidget.y;
    widgetCursor.w = m_containerRectangleWidget.width;
    widgetCursor.h = m_containerRectangleWidget.height;
    RectangleWidgetState rectangleWidgetState;
    rectangleWidgetState.flags.active = 0;
    rectangleWidgetState.flags.disabled = 0;
    rectangleWidgetState.render();

    if (g_findCallback == nullptr && !widgetCursor.refreshed) {
	    widgetCursor.pushBackground(widgetCursor.x, widgetCursor.y, getStyle(m_containerRectangleWidget.style), false);
    }

    widgetCursor.widget = &m_messageTextWidget;
    widgetCursor.x = x + m_messageTextWidget.x;
    widgetCursor.y = y + m_messageTextWidget.y;
    widgetCursor.w = m_messageTextWidget.width;
    widgetCursor.h = m_messageTextWidget.height;
    TextWidgetState textWidgetState;
    textWidgetState.flags.active = 0;
	textWidgetState.flags.disabled = 0;
	textWidgetState.flags.focused = 0;
	textWidgetState.blinkOpacity = 255;
    textWidgetState.render();

    for (size_t i = 0; i < m_numButtonTextWidgets; i++) {
        widgetCursor.widget = &m_buttonTextWidgets[i];
        widgetCursor.x = x + m_buttonTextWidgets[i].x;
        widgetCursor.y = y + m_buttonTextWidgets[i].y;
        widgetCursor.w = m_buttonTextWidgets[i].width;
        widgetCursor.h = m_buttonTextWidgets[i].height;
        widgetCursor.cursor = (Cursor)i;
		TextWidgetState textWidgetState;
		textWidgetState.flags.active = widgetCursor == g_activeWidget;
		textWidgetState.flags.disabled = 0;
		textWidgetState.flags.focused = 0;
		textWidgetState.blinkOpacity = 255;
		textWidgetState.render();
    }

    if (g_findCallback == nullptr && !widgetCursor.refreshed) {
	    widgetCursor.popBackground();
    }

    widgetCursor = savedWidgetCursor;
}

WidgetCursor MenuWithButtonsPage::findWidgetInternalPage(int x, int y, bool clicked) {
    WidgetCursor widgetCursor = g_widgetCursor;
    widgetCursor.appContext = m_appContext;

    for (size_t i = 0; i < m_numButtonTextWidgets; i++) {
        widgetCursor.widget = &m_buttonTextWidgets[i];
        widgetCursor.x = this->x + m_buttonTextWidgets[i].x;
        widgetCursor.y = this->y + m_buttonTextWidgets[i].y;
        widgetCursor.w = m_buttonTextWidgets[i].width;
        widgetCursor.h = m_buttonTextWidgets[i].height;
        widgetCursor.cursor = (Cursor)i;
        if (
            x >= widgetCursor.x && x < widgetCursor.x + widgetCursor.w &&
            y >= widgetCursor.y && y < widgetCursor.y + widgetCursor.h
        ) {
            return widgetCursor;
        }
    }

    widgetCursor.widget = &m_containerRectangleWidget;
    widgetCursor.x = this->x + m_containerRectangleWidget.x;
    widgetCursor.y = this->y + m_containerRectangleWidget.y;

    return widgetCursor;
}

void MenuWithButtonsPage::executeAction() {
    (*g_menuWithButtonsPage.m_callback)(getFoundWidgetAtDown().cursor);
}

////////////////////////////////////////////////////////////////////////////////

static QuestionPage g_questionPage;

// The question shown before (if it is still shown) is replaced by the new one.
QuestionPage *QuestionPage::create(AppContext *appContext, const Value &message, const Value &buttons, void *userParam, void (*callback)(void *userParam, unsigned buttonIndex), void (*dismissed)(void *userParam)) {
    QuestionPage *page = &g_questionPage;

    page->dismiss();

    page->init(appContext, message, buttons, userParam, callback, dismissed);

    return page;
}

void QuestionPage::pageClosed() {
    dismiss();
}

// the question is closed without a button
void QuestionPage::dismiss() {
    auto dismissed = m_dismissed;
    m_dismissed = nullptr;
    if (dismissed) {
        dismissed(m_userParam);
    }
}

void QuestionPage::init(AppContext *appContext, const Value &message, const Value &buttons, void *userParam, void (*callback)(void *userParam, unsigned buttonIndex), void (*dismissed)(void *userParam)) {
    m_appContext = appContext;
    m_userParam = userParam;
    m_callback = callback;
    m_dismissed = dismissed;

    // the page keeps the message and the buttons while it is shown

    // the texts are copied into the page: the widget texts are offsets from the
    // widgets (AssetsPtr), they can't point far away (e.g. to the heap)
    copyValueTextToBuffer(m_messageBuffer, sizeof(m_messageBuffer), message.getValue());

    m_containerRectangleWidget.type = WIDGET_TYPE_RECTANGLE;
    m_containerRectangleWidget.data = EEZ_DATA_ID_NONE;
    m_containerRectangleWidget.action = EEZ_ACTION_ID_NONE;
    m_containerRectangleWidget.style = EEZ_STYLE_ID_MENU_WITH_BUTTONS_CONTAINER;

    m_messageTextWidget.type = WIDGET_TYPE_TEXT;
    m_messageTextWidget.data = EEZ_DATA_ID_NONE;
    m_messageTextWidget.action = EEZ_ACTION_ID_NONE;
    m_messageTextWidget.style = EEZ_STYLE_ID_MENU_WITH_BUTTONS_MESSAGE;
    m_messageTextWidget.text = m_messageBuffer;
    m_messageTextWidget.flags = 0;
    TextWidget_autoSize(m_messageTextWidget);

    // at most MAX_MENU_ITEMS buttons are shown
    Value buttonsValue = buttons.getValue();
    auto buttonsArray = buttonsValue.isArray() ? buttonsValue.getArray() : nullptr;
    m_numButtonTextWidgets = buttonsArray ? MIN(buttonsArray->arraySize, (uint32_t)MAX_MENU_ITEMS) : 0;

    for (size_t i = 0; i < m_numButtonTextWidgets; i++) {
        copyValueTextToBuffer(m_buttonTextBuffers[i], sizeof(m_buttonTextBuffers[i]), buttonsArray->values[i]);

        m_buttonTextWidgets[i].type = WIDGET_TYPE_TEXT;
        m_buttonTextWidgets[i].data = EEZ_DATA_ID_NONE;
        m_buttonTextWidgets[i].action = ACTION_ID_INTERNAL_QUESTION_PAGE_BUTTON;
        m_buttonTextWidgets[i].style = EEZ_STYLE_ID_MENU_WITH_BUTTONS_BUTTON;
        m_buttonTextWidgets[i].text = m_buttonTextBuffers[i];
        m_buttonTextWidgets[i].flags = 0;
        TextWidget_autoSize(m_buttonTextWidgets[i]);
    }

    const Style *styleContainer = getStyle(EEZ_STYLE_ID_MENU_WITH_BUTTONS_CONTAINER);
    const Style *styleButton = getStyle(EEZ_STYLE_ID_MENU_WITH_BUTTONS_BUTTON);

    int maxMenuItemWidth = 0;
    for (size_t i = 0; i < m_numButtonTextWidgets; i++) {
        maxMenuItemWidth = MAX(maxMenuItemWidth, m_buttonTextWidgets[i].width);
    }

    int menuItemsWidth = 0;
    int menuItemsHeight = 0;
    if (m_numButtonTextWidgets > 0) {
        menuItemsWidth = (int)(maxMenuItemWidth * m_numButtonTextWidgets + (m_numButtonTextWidgets - 1) * styleButton->paddingLeft);
        menuItemsHeight = m_buttonTextWidgets[0].height;
    }

    int contentWidth = MAX(m_messageTextWidget.width, menuItemsWidth);
    int contentHeight = m_messageTextWidget.height + menuItemsHeight;

    width = styleContainer->borderSizeLeft + styleContainer->paddingLeft + contentWidth + styleContainer->paddingRight + styleContainer->borderSizeRight;
    height = styleContainer->borderSizeTop + styleContainer->paddingTop + contentHeight + styleContainer->paddingBottom + styleContainer->borderSizeBottom;

    Rect rect;
    m_appContext->getBoundingRect(rect);

    x = rect.x + (rect.w - width) / 2;
    y = rect.y + (rect.h - height) / 2;

    m_containerRectangleWidget.x = 0;
    m_containerRectangleWidget.y = 0;
    m_containerRectangleWidget.width = width;
    m_containerRectangleWidget.height = height;

    m_messageTextWidget.x = styleContainer->borderSizeLeft + styleContainer->paddingLeft + (contentWidth - m_messageTextWidget.width) / 2;
    m_messageTextWidget.y = styleContainer->borderSizeTop + styleContainer->paddingTop;

    int xButtonTextWidget = styleContainer->borderSizeLeft + styleContainer->paddingLeft + (contentWidth - menuItemsWidth) / 2;
    int yButtonTextWidget = styleContainer->borderSizeTop + styleContainer->paddingTop + m_messageTextWidget.height;
    for (size_t i = 0; i < m_numButtonTextWidgets; i++) {
        m_buttonTextWidgets[i].x = xButtonTextWidget;
        m_buttonTextWidgets[i].y = yButtonTextWidget;
        m_buttonTextWidgets[i].width = maxMenuItemWidth;
        xButtonTextWidget += maxMenuItemWidth + styleButton->paddingLeft;
    }

    m_dirty = true;
}

void QuestionPage::updateInternalPage() {
    WidgetCursor &widgetCursor = g_widgetCursor;

    if (widgetCursor.hasPreviousState && !m_dirty && g_activeWidget == m_lastActiveWidget) {
        return;
    }

    m_dirty = false;
    m_lastActiveWidget = g_activeWidget;

    auto savedWidgetCursor = widgetCursor;

    widgetCursor.widget = &m_containerRectangleWidget;
    widgetCursor.x = x + m_containerRectangleWidget.x;
    widgetCursor.y = y + m_containerRectangleWidget.y;
    widgetCursor.w = m_containerRectangleWidget.width;
    widgetCursor.h = m_containerRectangleWidget.height;
    RectangleWidgetState rectangleWidgetState;
    rectangleWidgetState.flags.active = 0;
    rectangleWidgetState.flags.disabled = 0;
    rectangleWidgetState.render();

    if (g_findCallback == nullptr && !widgetCursor.refreshed) {
	    widgetCursor.pushBackground(widgetCursor.x, widgetCursor.y, getStyle(m_containerRectangleWidget.style), false);
    }

    widgetCursor.widget = &m_messageTextWidget;
    widgetCursor.x = x + m_messageTextWidget.x;
    widgetCursor.y = y + m_messageTextWidget.y;
    widgetCursor.w = m_messageTextWidget.width;
    widgetCursor.h = m_messageTextWidget.height;
    TextWidgetState textWidgetState;
    textWidgetState.flags.active = 0;
	textWidgetState.flags.disabled = 0;
	textWidgetState.flags.focused = 0;
	textWidgetState.blinkOpacity = 255;
    textWidgetState.render();

    for (size_t i = 0; i < m_numButtonTextWidgets; i++) {
        widgetCursor.widget = &m_buttonTextWidgets[i];
        widgetCursor.x = x + m_buttonTextWidgets[i].x;
        widgetCursor.y = y + m_buttonTextWidgets[i].y;
        widgetCursor.w = m_buttonTextWidgets[i].width;
        widgetCursor.h = m_buttonTextWidgets[i].height;
        widgetCursor.cursor = (Cursor)i;
		TextWidgetState textWidgetState;
		textWidgetState.flags.active = widgetCursor == g_activeWidget;
		textWidgetState.flags.disabled = 0;
		textWidgetState.flags.focused = 0;
		textWidgetState.blinkOpacity = 255;
		textWidgetState.render();
    }

    if (g_findCallback == nullptr && !widgetCursor.refreshed) {
	    widgetCursor.popBackground();
    }

    widgetCursor = savedWidgetCursor;
}

WidgetCursor QuestionPage::findWidgetInternalPage(int x, int y, bool clicked) {
    WidgetCursor widgetCursor = g_widgetCursor;
    widgetCursor.appContext = m_appContext;

    for (size_t i = 0; i < m_numButtonTextWidgets; i++) {
        widgetCursor.widget = &m_buttonTextWidgets[i];
        widgetCursor.x = this->x + m_buttonTextWidgets[i].x;
        widgetCursor.y = this->y + m_buttonTextWidgets[i].y;
        widgetCursor.w = m_buttonTextWidgets[i].width;
        widgetCursor.h = m_buttonTextWidgets[i].height;
        widgetCursor.cursor = (Cursor)i;
        if (
            x >= widgetCursor.x && x < widgetCursor.x + widgetCursor.w &&
            y >= widgetCursor.y && y < widgetCursor.y + widgetCursor.h
        ) {
            return widgetCursor;
        }
    }

    widgetCursor.widget = &m_containerRectangleWidget;
    widgetCursor.x = this->x + m_containerRectangleWidget.x;
    widgetCursor.y = this->y + m_containerRectangleWidget.y;

    return widgetCursor;
}

void QuestionPage::executeAction() {
    auto callback = g_questionPage.m_callback;
    auto userParam = g_questionPage.m_userParam;
    auto buttonIndex = (unsigned)getFoundWidgetAtDown().cursor;
    // closed by a button, not dismissed
    g_questionPage.m_dismissed = nullptr;
    g_questionPage.m_appContext->popPage();
    if (callback) {
        callback(userParam, buttonIndex);
    }
}

} // namespace gui
} // namespace eez

#endif // EEZ_OPTION_GUI
