/*
 * eez-framework
 *
 * MIT License
 * Copyright 2026 Envox d.o.o.
 * Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the “Software”), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:
 * The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.
 * THE SOFTWARE IS PROVIDED “AS IS”, WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
 */

#pragma once

#include <eez/gui/page.h>
#include <eez/gui/transition.h>

namespace eez {
namespace gui {

enum ToastType {
    INFO_TOAST,
    ERROR_TOAST
};

// A message shown for a moment above all the pages, or, with a button, until it
// is closed (AppContext::showToast).
struct Toast {
    ToastType type = INFO_TOAST;

    // the lines are separated with '\n', at most three are shown
    Value message;

    // The text of the button, nullptr: no button, the toast goes away on its
    // own and the touches and the encoder go to what is below it. The text is
    // not copied, it must stay valid (a string literal).
    const char *buttonLabel = nullptr;

    // called when the button is pressed, after the toast is closed
    void (*action)() = nullptr;
    void (*actionWithParam)(int param) = nullptr;
    // called when the toast is closed without its button (touched outside of it,
    // closed by code, its time is over) or will never be shown
    void (*dismissed)(int param) = nullptr;
    // for actionWithParam and dismissed
    int param = 0;

    // Not 0: a toast with the same id that is shown or waits is replaced by
    // this one in its place, without an animation (e.g. a value that changes).
    int id = 0;
};

// The page that draws a toast.
class ToastPage : public InternalPage {
public:
    // the button label and the message are copied into the page
    void init(const Rect &boundingRect, const Toast &toast);

    void updateInternalPage() override;
    WidgetCursor findWidgetInternalPage(int x, int y, bool clicked) override;
    bool canClickPassThrough() override;
    bool closeIfTouchedOutside() override;
    void close() override;

    // the action of the button (ACTION_ID_INTERNAL_TOAST_ACTION)
    static void executeAction();

private:
    static const size_t MAX_MESSAGE_LENGTH = 200;
    char m_messageBuffer[MAX_MESSAGE_LENGTH];

    static const size_t MAX_BUTTON_LABEL_LENGTH = 48;
    char m_buttonLabelBuffer[MAX_BUTTON_LABEL_LENGTH];

    static const int MAX_LINES = 3;
    RectangleWidget m_containerWidget;
    TextWidget m_lineWidgets[MAX_LINES];
    int m_numLines = 0;
    ButtonWidget m_buttonWidget;
    bool m_hasButton = false;

    WidgetCursor m_lastActiveWidget;
};

// The toasts of an app context: one is shown, the others wait until it is gone.
class ToastStack {
    friend class AppContext;

public:
    // The toast is shown when the ones before it are gone. A toast without a
    // callback that is the same as one shown or waiting is not added, the shown
    // one stays longer. When there is no room for it, the oldest waiting one is
    // dropped.
    void show(const Toast &toast);

    // the toast that is shown, nullptr: none (also while one goes away)
    const Toast *getShown() const;
    // the page that draws it
    ToastPage *getShownPage() { return getShown() ? &m_page : nullptr; }
    // a toast with a button is shown: touches and the encoder are for it
    bool isButtonShown() const;

    // as a touch of the button
    void pressButton();
    // the shown toast goes away
    void close();
    // closes the toasts, shown and waiting, for which the function returns true
    void close(bool (*isClosed)(const Toast &toast));

private:
    enum Phase {
        PHASE_HIDDEN,
        PHASE_SHOWN,
        PHASE_LEAVING
    };

    AppContext *m_appContext = nullptr;

    // the shown one is the first one
    static const int MAX_TOASTS = 8;
    Toast m_toasts[MAX_TOASTS];
    int m_numToasts = 0;

    Phase m_phase = PHASE_HIDDEN;
    uint32_t m_shownTime = 0;
    PageTransition m_transition;

    ToastPage m_page;
    uint32_t m_instanceId = 0;
    // it was drawn in the last update of the screen
    bool m_enumerated = false;

    void remove(int index);
    void initPage();
    void showNext();
    void leave();

    // once in a frame, before it is drawn
    void tick();
    void finishTransition();
};

} // namespace gui
} // namespace eez
