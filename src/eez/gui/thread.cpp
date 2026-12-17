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

#include <atomic>

#include <eez/core/os.h>

#include <eez/gui/gui.h>
#include <eez/gui/thread.h>

#include <eez/flow/flow.h>
#include <eez/flow/hooks.h>

namespace eez {
namespace gui {

#if EEZ_OPTION_THREADS
void mainLoop(void *);
#ifndef GUI_THREAD_STACK_SIZE
#define GUI_THREAD_STACK_SIZE 12 * 1024
#endif

EEZ_THREAD_DECLARE(gui, Normal, GUI_THREAD_STACK_SIZE);

EEZ_MESSAGE_QUEUE_DECLARE(gui, {
    uint8_t type;
    union {
        uint32_t param;

        struct {
            AppContext *appContext;
            int pageId;
            PageAnimation animation;
            Page *page;
        } changePage;

        struct {
            void (*func)(void *param);
            void *param;
        } call;

        Event touchEvent;
    };
});

#if EEZ_GUI_RUNS_ON_MAIN_THREAD
// static initialization runs on the process main thread
static const std::thread::id g_mainThreadId = std::this_thread::get_id();
static std::atomic<bool> g_startRequested;
#endif

void startThread() {
	EEZ_MESSAGE_QUEUE_CREATE(gui, 20);
#if EEZ_GUI_RUNS_ON_MAIN_THREAD
    g_guiThread.attach(g_mainThreadId);
    g_startRequested = true;
#else
	EEZ_THREAD_CREATE(gui, mainLoop);
#endif

#if EEZ_EMSCRIPTEN_NO_THREADS
    eez::gui::guiInit();
#endif
}

void oneIter();

#if EEZ_GUI_RUNS_ON_MAIN_THREAD
void runOnMainThread() {
    while (!g_startRequested) {
        if (g_shutdown) {
            return;
        }
        sleepMs(10);
    }
    mainLoop(nullptr);
}
#endif

void mainLoop(void *) {
#if EEZ_EMSCRIPTEN_NO_THREADS
	oneIter();
#else

    guiInit();

    while (1) {

#if defined(EEZ_PLATFORM_SIMULATOR) || defined(EEZ_PLATFORM_CM5_RASPI)
    if (g_shutdown) {
        break;
    }
#endif

        oneIter();
    }
#endif
}

void processGuiQueue(uint32_t timeout) {
#if EEZ_EMSCRIPTEN_NO_THREADS
    while (true) {
#endif
    guiMessageQueueObject obj;
    if (!EEZ_MESSAGE_QUEUE_GET(gui, obj, timeout)) {
        return;
    }

    uint8_t type = obj.type;

    if (type == GUI_QUEUE_MESSAGE_TYPE_DISPLAY_VSYNC) {
        display::update();
        guiTick();
    } else if (type == GUI_QUEUE_MESSAGE_TYPE_TOUCH_EVENT) {
        processTouchEvent(obj.touchEvent);
    } else if (type == GUI_QUEUE_MESSAGE_TYPE_SHOW_PAGE) {
        obj.changePage.appContext->showPage(obj.changePage.pageId, obj.changePage.animation);
    } else if (type == GUI_QUEUE_MESSAGE_TYPE_PUSH_PAGE) {
        obj.changePage.appContext->pushPage(obj.changePage.pageId, obj.changePage.animation, obj.changePage.page);
    } else if (type == GUI_QUEUE_MESSAGE_REFRESH_SCREEN) {
        refreshScreen();
    } else if (type == GUI_QUEUE_MESSAGE_DEBUGGER_CLIENT_CONNECTED) {
        flow::onDebuggerClientConnected();
    } else if (type == GUI_QUEUE_MESSAGE_DEBUGGER_CLIENT_DISCONNECTED) {
        flow::onDebuggerClientDisconnected();
    } else if (type == GUI_QUEUE_MESSAGE_DEBUGGER_INPUT_AVAILABLE) {
        flow::onDebuggerInputAvailableHook();
    } else if (type == GUI_QUEUE_MESSAGE_TYPE_CALL) {
        obj.call.func(obj.call.param);
    } else {
        g_hooks.onGuiQueueMessage(type, obj.param);
    }
#if EEZ_EMSCRIPTEN_NO_THREADS
    }
#endif
}

void oneIter() {
	processGuiQueue(100);
}

#endif

void sendMessageToGuiThread(uint8_t messageType, uint32_t messageParam, uint32_t timeoutMillisec) {
#if EEZ_OPTION_THREADS
    guiMessageQueueObject obj;
    obj.type = messageType;
    obj.param = messageParam;
	EEZ_MESSAGE_QUEUE_PUT(gui, obj, timeoutMillisec);
#else
	if (messageType == GUI_QUEUE_MESSAGE_TYPE_DISPLAY_VSYNC) {
		g_updateDisplay = true;
	} else {
        g_hooks.onGuiQueueMessage(messageType, messageParam);
    }
#endif
}

void sendTouchEventToGuiThread(Event &touchEvent) {
	touchEvent.time = millis();

    if (isGuiThread()) {
        // read by the display update (touch::tick): processed in guiTick right
        // after it, not behind the VSYNC message of the next frame
        postTouchEvent(touchEvent);
        return;
    }

#if EEZ_OPTION_THREADS
    guiMessageQueueObject obj;
    obj.type = GUI_QUEUE_MESSAGE_TYPE_TOUCH_EVENT;
    obj.touchEvent = touchEvent;
	EEZ_MESSAGE_QUEUE_PUT(gui, obj, 0);
#endif
}

bool pushPageInGuiThread(AppContext *appContext, int pageId, PageAnimation animation, Page *page) {
#if EEZ_OPTION_THREADS
    if (!isGuiThread()) {
        guiMessageQueueObject obj;
        obj.type = GUI_QUEUE_MESSAGE_TYPE_PUSH_PAGE;
        obj.changePage.appContext = appContext;
        obj.changePage.pageId = pageId;
        obj.changePage.animation = animation;
        obj.changePage.page = page;
        EEZ_MESSAGE_QUEUE_PUT(gui, obj, WAIT_FOREVER);
        return true;
    }
#endif
    return false;
}

bool showPageInGuiThread(AppContext *appContext, int pageId, PageAnimation animation) {
#if EEZ_OPTION_THREADS
    if (!isGuiThread()) {
        guiMessageQueueObject obj;
        obj.type = GUI_QUEUE_MESSAGE_TYPE_SHOW_PAGE;
        obj.changePage.appContext = appContext;
        obj.changePage.pageId = pageId;
        obj.changePage.animation = animation;
        EEZ_MESSAGE_QUEUE_PUT(gui, obj, WAIT_FOREVER);
        return true;
    }
#endif
    return false;
}

bool callInGuiThread(void (*func)(void *param), void *param) {
#if EEZ_OPTION_THREADS
    if (!isGuiThread()) {
        guiMessageQueueObject obj;
        obj.type = GUI_QUEUE_MESSAGE_TYPE_CALL;
        obj.call.func = func;
        obj.call.param = param;
        EEZ_MESSAGE_QUEUE_PUT(gui, obj, WAIT_FOREVER);
        return true;
    }
#endif
    return false;
}

bool isGuiThread() {
#if EEZ_OPTION_THREADS
    return EEZ_THREAD_IS_CURRENT(gui);
#else
    return true;
#endif
}

void suspendGuiThread() {
#if EEZ_OPTION_THREADS && !defined(EEZ_PLATFORM_SIMULATOR) && !defined(__EMSCRIPTEN__) && !defined(EEZ_PLATFORM_CM5_RASPI)
	vTaskSuspend((TaskHandle_t)g_guiTaskHandle);
#endif
}

void resumeGuiThread() {
#if EEZ_OPTION_THREADS && !defined(EEZ_PLATFORM_SIMULATOR) && !defined(__EMSCRIPTEN__) && !defined(EEZ_PLATFORM_CM5_RASPI)
	vTaskResume((TaskHandle_t)g_guiTaskHandle);
#endif
}

} // namespace gui
} // namespace eez

#endif // EEZ_OPTION_GUI
