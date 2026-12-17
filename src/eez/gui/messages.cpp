/*
 * eez-framework
 *
 * MIT License
 * Copyright 2026 Envox d.o.o.
 * Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the “Software”), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:
 * The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.
 * THE SOFTWARE IS PROVIDED “AS IS”, WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
 */


// The toasts and dialogs of an app context (AppContext::showToast, ...). What is
// asked for on another thread is done on the GUI thread: the pages and the fonts
// used to measure the texts belong to it.

#include <eez/conf-internal.h>

#if EEZ_OPTION_GUI

#include <eez/core/alloc.h>

#include <eez/gui/gui.h>
#include <eez/gui/thread.h>

namespace eez {
namespace gui {

// A copy of the value for the GUI thread: the reference counts of Values are not
// thread safe and a plain string can be in a buffer of the caller, so strings and
// arrays are copied into new ones that only the copy references.
static Value copyForGuiThread(const Value &value) {
    Value v = value.getValue();

    if (v.isArray()) {
        auto array = v.getArray();
        Value copy = Value::makeArrayRef(array->arraySize, array->arrayType, 0x3b5d81e2);
        auto copyArray = copy.getArray();
        if (!copyArray) {
            return Value();
        }
        for (uint32_t i = 0; i < array->arraySize; i++) {
            copyArray->values[i] = copyForGuiThread(array->values[i]);
        }
        return copy;
    }

    if (v.isString() || (v.getOptions() & VALUE_OPTIONS_REF)) {
        Value text = v.toString(0x6a0e2b41);
        const char *str = text.getString();
        return Value::makeStringRef(str ? str : "", -1, 0x47c90d16);
    }

    return v;
}

// Request: a struct with the copies of the parameters and a function show()
template <class Request> static void showRequest(void *param) {
    auto request = (Request *)param;
    request->show();
    ObjectAllocator<Request>::deallocate(request);
}

template <class Request> static void showInGuiThread(Request *request) {
    callInGuiThread(showRequest<Request>, request);
}

////////////////////////////////////////////////////////////////////////////////

struct ToastRequest {
    AppContext *appContext;
    Toast toast;

    void show() {
        appContext->showToast(toast);
    }
};

void AppContext::showToast(const Toast &toast) {
    if (isGuiThread()) {
        m_toasts.show(toast);
        return;
    }

    auto request = ObjectAllocator<ToastRequest>::allocate(0x2c6f3a9d);
    if (request) {
        request->appContext = this;
        request->toast.type = toast.type;
        request->toast.message = copyForGuiThread(toast.message);
        request->toast.buttonLabel = toast.buttonLabel;
        request->toast.action = toast.action;
        request->toast.actionWithParam = toast.actionWithParam;
        request->toast.dismissed = toast.dismissed;
        request->toast.param = toast.param;
        request->toast.id = toast.id;
        showInGuiThread(request);
    }
}

static Toast makeToast(ToastType type, const Value &message, void (*action)(), const char *buttonLabel) {
    Toast toast;
    toast.type = type;
    toast.message = message;
    toast.action = action;
    toast.buttonLabel = buttonLabel;
    return toast;
}

void AppContext::infoMessage(const Value &message) {
    showToast(makeToast(INFO_TOAST, message, nullptr, nullptr));
}

void AppContext::infoMessage(const Value &message, void (*action)(), const char *buttonLabel) {
    showToast(makeToast(INFO_TOAST, message, action, buttonLabel));
}

void AppContext::errorMessage(const Value &message, bool autoDismiss) {
    showToast(makeToast(ERROR_TOAST, message, nullptr, autoDismiss ? nullptr : "Close"));
}

void AppContext::errorMessage(const Value &message, void (*action)(), const char *buttonLabel) {
    showToast(makeToast(ERROR_TOAST, message, action, buttonLabel));
}

////////////////////////////////////////////////////////////////////////////////

struct YesNoRequest {
    AppContext *appContext;
    int yesNoPageId;
    Value message;
    void (*yesCallback)();
    void (*noCallback)();
    void (*cancelCallback)();

    void show() {
        appContext->yesNoDialog(yesNoPageId, message, yesCallback, noCallback, cancelCallback);
    }
};

void AppContext::yesNoDialog(int yesNoPageId, const Value &message, void (*yesCallback)(), void (*noCallback)(), void (*cancelCallback)()) {
    if (isGuiThread()) {
        set(WidgetCursor(), EEZ_DATA_ID_ALERT_MESSAGE, message);

        m_dialogYesCallback = yesCallback;
        m_dialogNoCallback = noCallback;
        m_dialogCancelCallback = cancelCallback;

        pushPage(yesNoPageId, PAGE_ANIMATION_FADE);
        return;
    }

    auto request = ObjectAllocator<YesNoRequest>::allocate(0x5d2a7c13);
    if (request) {
        request->appContext = this;
        request->yesNoPageId = yesNoPageId;
        request->message = copyForGuiThread(message);
        request->yesCallback = yesCallback;
        request->noCallback = noCallback;
        request->cancelCallback = cancelCallback;
        showInGuiThread(request);
    }
}

////////////////////////////////////////////////////////////////////////////////

struct QuestionRequest {
    AppContext *appContext;
    Value message;
    Value buttons;
    void *userParam;
    void (*callback)(void *userParam, unsigned buttonIndex);
    void (*dismissed)(void *userParam);

    void show() {
        appContext->questionDialog(message, buttons, userParam, callback, dismissed);
    }
};

void AppContext::questionDialog(const Value &message, const Value &buttons, void *userParam, void (*callback)(void *userParam, unsigned buttonIndex), void (*dismissed)(void *userParam)) {
    if (isGuiThread()) {
        // the question page is one object: the question shown before is closed
        // (it is dismissed)
        removePageFromStack(INTERNAL_PAGE_ID_QUESTION);

        pushPage(INTERNAL_PAGE_ID_QUESTION, PAGE_ANIMATION_FADE, QuestionPage::create(this, message, buttons, userParam, callback, dismissed));
        return;
    }

    auto request = ObjectAllocator<QuestionRequest>::allocate(0x1f7c3e55);
    if (request) {
        request->appContext = this;
        request->message = copyForGuiThread(message);
        request->buttons = copyForGuiThread(buttons);
        request->userParam = userParam;
        request->callback = callback;
        request->dismissed = dismissed;
        showInGuiThread(request);
    }
}

} // namespace gui
} // namespace eez

#endif // EEZ_OPTION_GUI
