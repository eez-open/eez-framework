/*
 * eez-framework
 *
 * MIT License
 * Copyright 2026 Envox d.o.o.
 * Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the “Software”), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:
 * The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.
 * THE SOFTWARE IS PROVIDED “AS IS”, WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
 */

#include <eez/conf-internal.h>

#if EEZ_OPTION_GUI

#include <string.h>

#include <eez/core/hmi.h>
#include <eez/core/os.h>
#include <eez/core/sound.h>
#include <eez/core/util.h>

#include <eez/gui/gui.h>
#include <eez/gui/widgets/button.h>
#include <eez/gui/widgets/rectangle.h>

// how long a toast without a button is shown
#define CONF_GUI_TOAST_DURATION_MS 1000

namespace eez {
namespace gui {

static const PageAnimation TOAST_ANIMATION = PAGE_ANIMATION_ZOOM;

////////////////////////////////////////////////////////////////////////////////

// it only shows its message
static bool isMessageOnly(const Toast &toast) {
    return !toast.action && !toast.actionWithParam && !toast.dismissed;
}

static bool isSameMessage(const Toast &a, const Toast &b) {
    if (a.type != b.type || !isMessageOnly(a) || !isMessageOnly(b)) {
        return false;
    }
    if (strcmp(a.buttonLabel ? a.buttonLabel : "", b.buttonLabel ? b.buttonLabel : "") != 0) {
        return false;
    }
    char textA[200];
    char textB[200];
    a.message.toText(textA, sizeof(textA));
    b.message.toText(textB, sizeof(textB));
    return strcmp(textA, textB) == 0;
}

// The callbacks are called last, they can show or close toasts.
static void dismiss(const Toast &toast) {
    if (toast.dismissed) {
        toast.dismissed(toast.param);
    }
}

void ToastStack::show(const Toast &newToast) {
    Toast toast = newToast;
    if (toast.message.getType() == VALUE_TYPE_STRING) {
        // a copy: the buffer of the caller can be used again before the toast
        // is gone
        const char *str = toast.message.getString();
        toast.message = Value::makeStringRef(str ? str : "", -1, 0x5d0a7c21);
    }

    // the toasts that are not on their way out
    int first = m_phase == PHASE_LEAVING ? 1 : 0;

    for (int i = first; i < m_numToasts; i++) {
        bool isShown = i == 0 && m_phase == PHASE_SHOWN;
        if (toast.id != 0 && m_toasts[i].id == toast.id) {
            Toast replacedToast = m_toasts[i];
            m_toasts[i] = toast;
            if (isShown) {
                initPage();
                m_shownTime = millis();
            }
            dismiss(replacedToast);
            return;
        }
        if (isSameMessage(toast, m_toasts[i])) {
            if (isShown) {
                m_shownTime = millis();
            }
            return;
        }
    }

    Toast droppedToast;
    if (m_numToasts == MAX_TOASTS) {
        droppedToast = m_toasts[1];
        remove(1);
    }
    m_toasts[m_numToasts++] = toast;

    if (m_phase == PHASE_HIDDEN) {
        showNext();
    }

    dismiss(droppedToast);
}

void ToastStack::remove(int index) {
    for (int i = index + 1; i < m_numToasts; i++) {
        m_toasts[i - 1] = m_toasts[i];
    }
    // the last one doesn't keep its message
    m_toasts[--m_numToasts] = Toast();
}

void ToastStack::initPage() {
    Rect boundingRect;
    m_appContext->getBoundingRect(boundingRect);
    m_page.m_pageAppContext = m_appContext;
    m_page.init(boundingRect, m_toasts[0]);
    m_instanceId = getNextPageInstanceId();
}

void ToastStack::showNext() {
    m_phase = PHASE_HIDDEN;
    if (m_numToasts == 0) {
        return;
    }

    m_phase = PHASE_SHOWN;
    initPage();
    m_shownTime = millis();
    m_transition.start(TOAST_ANIMATION, true);

    m_appContext->onToastShown(m_toasts[0]);
}

void ToastStack::leave() {
    m_phase = PHASE_LEAVING;
    if (!m_transition.start(TOAST_ANIMATION, false)) {
        remove(0);
        showNext();
    }
}

const Toast *ToastStack::getShown() const {
    return m_phase == PHASE_SHOWN ? &m_toasts[0] : nullptr;
}

bool ToastStack::isButtonShown() const {
    return m_phase == PHASE_SHOWN && m_toasts[0].buttonLabel;
}

void ToastStack::pressButton() {
    if (!isButtonShown()) {
        return;
    }

    Toast toast = m_toasts[0];
    leave();

    if (toast.action) {
        toast.action();
    }
    if (toast.actionWithParam) {
        toast.actionWithParam(toast.param);
    }
}

void ToastStack::close() {
    if (m_phase != PHASE_SHOWN) {
        return;
    }

    Toast toast = m_toasts[0];
    leave();
    dismiss(toast);
}

void ToastStack::close(bool (*isClosed)(const Toast &toast)) {
    for (int i = m_numToasts - 1; i >= 1; i--) {
        if (isClosed(m_toasts[i])) {
            Toast toast = m_toasts[i];
            remove(i);
            dismiss(toast);
        }
    }
    if (m_phase == PHASE_SHOWN && isClosed(m_toasts[0])) {
        close();
    }
}

void ToastStack::tick() {
    bool ended = m_transition.tick();

    if (m_phase == PHASE_LEAVING) {
        if (ended) {
            remove(0);
            showNext();
        }
    } else if (m_phase == PHASE_SHOWN) {
        if (m_transition.isActive()) {
            // the time starts when it is at its place
            m_shownTime = millis();
        } else if (!m_toasts[0].buttonLabel && millis() - m_shownTime >= CONF_GUI_TOAST_DURATION_MS) {
            close();
        }
    }
}

void ToastStack::finishTransition() {
    if (m_transition.isActive()) {
        m_transition.stop();
        if (m_phase == PHASE_LEAVING) {
            remove(0);
            showNext();
            // the next one is at its place at once
            m_transition.stop();
        }
    }
}

////////////////////////////////////////////////////////////////////////////////

// splits the text at the first '\n', returns the rest (nullptr: one line)
static char *splitLine(char *text) {
    char *rest = strchr(text, '\n');
    if (rest) {
        *rest++ = 0;
    }
    return rest;
}

static void initWidget(Widget &widget, uint16_t type, int style, int x, int y, int w, int h) {
    widget.type = type;
    widget.data = EEZ_DATA_ID_NONE;
    widget.visible = EEZ_DATA_ID_NONE;
    widget.action = EEZ_ACTION_ID_NONE;
    widget.style = style;
    widget.flags = 0;
    widget.variant = 0;
    widget.fixedVariant = 0;
    widget.x = x;
    widget.y = y;
    widget.width = w;
    widget.height = h;
}

void ToastPage::init(const Rect &boundingRect, const Toast &toast) {
    bool isInfo = toast.type == INFO_TOAST;
    int styleId = isInfo ? EEZ_STYLE_ID_INFO_ALERT : EEZ_STYLE_ID_ERROR_ALERT;
    int buttonStyleId = isInfo ? EEZ_STYLE_ID_INFO_ALERT_BUTTON : EEZ_STYLE_ID_ERROR_ALERT_BUTTON;
    const Style *style = getStyle(styleId);
    const Style *buttonStyle = getStyle(buttonStyleId);
    font::Font font = styleGetFont(style);
    font::Font buttonFont = styleGetFont(buttonStyle);
    if (!buttonFont) {
        buttonFont = font;
    }

    copyValueTextToBuffer(m_messageBuffer, sizeof(m_messageBuffer), toast.message);
    copyTextToBuffer(m_buttonLabelBuffer, sizeof(m_buttonLabelBuffer), toast.buttonLabel);
    m_hasButton = toast.buttonLabel != nullptr;

    char *lines[MAX_LINES];
    int lineWidths[MAX_LINES];
    m_numLines = 0;
    int textWidth = 80;
    for (char *line = m_messageBuffer; line && m_numLines < MAX_LINES; m_numLines++) {
        lines[m_numLines] = line;
        line = splitLine(line);
        lineWidths[m_numLines] = display::measureStr(lines[m_numLines], -1, font, 0);
        textWidth = MAX(textWidth, lineWidths[m_numLines]);
    }

    int buttonWidth = 0;
    int buttonHeight = 0;
    if (m_hasButton) {
        buttonWidth = buttonStyle->paddingLeft + display::measureStr(m_buttonLabelBuffer, -1, buttonFont, 0) + buttonStyle->paddingRight;
        buttonHeight = buttonStyle->paddingTop + buttonFont.getHeight() + buttonStyle->paddingBottom;
        textWidth = MAX(textWidth, buttonWidth);
    }

    // not wider than the display: longer lines (and the button) are cut
    int insetWidth = style->borderSizeLeft + style->paddingLeft + style->paddingRight + style->borderSizeRight;
    textWidth = MIN(textWidth, MAX(boundingRect.w - insetWidth, 0));
    buttonWidth = MIN(buttonWidth, textWidth);

    int textHeight = font.getHeight();
    // the content box: inside the border and the padding
    int xContent = style->borderSizeLeft + style->paddingLeft;
    int yContent = style->borderSizeTop + style->paddingTop;

    for (int i = 0; i < m_numLines; i++) {
        int lineWidth = MIN(lineWidths[i], textWidth);
        initWidget(m_lineWidgets[i], WIDGET_TYPE_TEXT, styleId, xContent + (textWidth - lineWidth) / 2, yContent, lineWidth, textHeight);
        m_lineWidgets[i].text = lines[i];
        m_lineWidgets[i].flags = 0;
        yContent += textHeight;
    }

    if (m_hasButton) {
        // the top padding of the toast between the text and the button
        yContent += style->paddingTop;
        initWidget(m_buttonWidget, WIDGET_TYPE_BUTTON, buttonStyleId, xContent + (textWidth - buttonWidth) / 2, yContent, buttonWidth, buttonHeight);
        m_buttonWidget.action = ACTION_ID_INTERNAL_TOAST_ACTION;
        m_buttonWidget.text = m_buttonLabelBuffer;
        yContent += buttonHeight;
    }

    width = insetWidth + textWidth;
    height = yContent + style->paddingBottom + style->borderSizeBottom;
    initWidget(m_containerWidget, WIDGET_TYPE_RECTANGLE, styleId, 0, 0, width, height);

    // in the middle of the upper half, if it fits there
    x = boundingRect.x + (boundingRect.w - width) / 2;
    int upperHalfHeight = boundingRect.h / 2;
    if (height <= upperHalfHeight) {
        y = boundingRect.y + (upperHalfHeight - height) / 2;
    } else {
        y = boundingRect.y + MAX(boundingRect.h - height, 0) / 2;
    }

    m_lastActiveWidget = WidgetCursor();
}

static void setWidget(WidgetCursor &widgetCursor, const Widget &widget, int xPage, int yPage) {
    widgetCursor.widget = &widget;
    widgetCursor.x = xPage + widget.x;
    widgetCursor.y = yPage + widget.y;
    widgetCursor.w = widget.width;
    widgetCursor.h = widget.height;
}

void ToastPage::updateInternalPage() {
    WidgetCursor &widgetCursor = g_widgetCursor;

    if (widgetCursor.hasPreviousState && g_activeWidget == m_lastActiveWidget) {
        return;
    }
    m_lastActiveWidget = g_activeWidget;

    auto savedWidgetCursor = widgetCursor;

    setWidget(widgetCursor, m_containerWidget, x, y);
    RectangleWidgetState rectangleWidgetState;
    rectangleWidgetState.flags.active = 0;
    rectangleWidgetState.flags.disabled = 0;
    rectangleWidgetState.render();

    const Style *style = getStyle(m_containerWidget.style);
    bool pushBackground = g_findCallback == nullptr && !widgetCursor.refreshed;
    if (pushBackground) {
        widgetCursor.pushBackground(widgetCursor.x, widgetCursor.y, style, false);
    }

    // the lines in the font and the color of the toast style, over its
    // background (not in boxes of the style, its border and padding are around
    // all lines)
    font::Font font = styleGetFont(style);
    if (font && style->color != TRANSPARENT_COLOR_INDEX) {
        display::setColor(style->color);
        for (int i = 0; i < m_numLines; i++) {
            const TextWidget &line = m_lineWidgets[i];
            int x1 = x + line.x;
            int y1 = y + line.y;
            display::drawStr(
                static_cast<const char *>(line.text), -1,
                x1, y1, x1, y1, x1 + line.width - 1, y1 + line.height - 1,
                font, -1
            );
        }
    }

    if (m_hasButton) {
        setWidget(widgetCursor, m_buttonWidget, x, y);
        ButtonWidgetState buttonWidgetState;
        buttonWidgetState.flags.active = g_activeWidget.widget == &m_buttonWidget;
        buttonWidgetState.flags.disabled = 0;
        buttonWidgetState.flags.focused = 0;
        buttonWidgetState.flags.enabled = 1;
        buttonWidgetState.blinkOpacity = 255;
        buttonWidgetState.render();
    }

    if (pushBackground) {
        widgetCursor.popBackground();
    }

    widgetCursor = savedWidgetCursor;
}

WidgetCursor ToastPage::findWidgetInternalPage(int xFind, int yFind, bool clicked) {
    if (m_hasButton && pointInsideRect(xFind, yFind, x + m_buttonWidget.x, y + m_buttonWidget.y, m_buttonWidget.width, m_buttonWidget.height)) {
        WidgetCursor widgetCursor = g_widgetCursor;
        widgetCursor.appContext = getPageAppContext();
        setWidget(widgetCursor, m_buttonWidget, x, y);
        return widgetCursor;
    }
    return WidgetCursor();
}

bool ToastPage::canClickPassThrough() {
    return !m_hasButton;
}

bool ToastPage::closeIfTouchedOutside() {
    return m_hasButton;
}

void ToastPage::close() {
    getPageAppContext()->getToasts().close();
}

void ToastPage::executeAction() {
    // the app context of the touched button, the device one for the encoder
    AppContext *appContext = getFoundWidgetAtDown().appContext;
    if (!appContext || !appContext->getToasts().isButtonShown()) {
        appContext = getAppContextFromId(APP_CONTEXT_ID_DEVICE);
    }
    appContext->getToasts().pressButton();
}

} // namespace gui
} // namespace eez

#endif // EEZ_OPTION_GUI
