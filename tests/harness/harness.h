/*
 * eez-framework tests: the application around the framework.
 *
 * harness::init() starts the framework like the BB3+ does (memory, GUI thread,
 * main assets of projects/fwtest, flow, display) with a headless SDL display and
 * shows the "main" page. Every test starts from that state (test.h).
 *
 * The GUI loop runs on the test thread: frame() processes the GUI queue until one
 * display update is done. millis() of the framework is a fake clock that only
 * advance() and frame() move.
 */

#pragma once

#include <stdint.h>
#include <string>
#include <vector>

namespace eez {
struct Value;
struct Assets;
namespace gui {
class AppContext;
class PageStack;
struct WidgetCursor;
struct Style;
}
namespace flow {
struct FlowState;
}
}

namespace harness {

void init();

// fake clock (eez::millis())
uint32_t now();
void advance(uint32_t ms);

// GUI
eez::gui::AppContext *appContext();

// GUI frames: before each one the clock advances by FRAME_MS
static const uint32_t FRAME_MS = 16;
void frame(int count = 1);
int frameCount();

// RGBA of the frame drawn last (bytes R, G, B, A in memory, 0xAABBGGRR)
uint32_t pixel(int x, int y);
// RGBA of the frame presented last
uint32_t presentedPixel(int x, int y);
// the number of the presented frames that were not the same as the frame
// before
int presentedFrameCount();

// touch screen state, read by the touch pipeline in the next frames
void touch(int x, int y);
// two fingers, touch lifts the second one
void touchTwo(int x, int y, int x2, int y2);
// lifts the first one of two fingers, the second one stays
void releaseFirst();
void release();
// called when the touch pipeline reads the touch screen: in a frame after the
// screen is updated and before the touch is processed (nullptr: no call)
extern void (*g_onTouchRead)();

// keypad pages besides PAGE_ID_NUMERIC_KEYPAD: getActiveKeypad() returns the
// active page if its id is registered (numeric: getActiveNumericKeypad() too)
void registerKeypadPage(int pageId, bool numeric);

// overrides of the AppContext virtual functions of the device app context
// (nullptr: the AppContext default)
struct AppContextOverrides {
    int (*getLongTouchAction)(const eez::gui::WidgetCursor &widgetCursor);
    bool (*isAutoRepeatAction)(int action);
    bool (*testExecuteActionOnTouchDown)(int action);
    bool (*canExecuteActionWhenTouchedOutsideOfActivePage)(int pageId, int action);
    bool (*isFocusWidget)(const eez::gui::WidgetCursor &widgetCursor);
    bool (*isBlinking)(const eez::gui::WidgetCursor &widgetCursor, int16_t id);
    bool (*getFocusEditValue)(const eez::gui::WidgetCursor &widgetCursor, int16_t id, eez::Value &value);
    const char *(*getFocusIcon)(const eez::gui::WidgetCursor &widgetCursor, const eez::gui::Style *&iconStyle);
    // direction: a SwipeDirection
    eez::gui::PageStack *(*getPageSwipeStack)(int direction, const eez::gui::WidgetCursor &foundWidget, int x, int y);
    int32_t (*getPageContext)();
    void (*setPageContext)(int32_t context);
    bool (*isPageClosedWhenHidden)(const eez::gui::PageStack &stack, int index);
    void (*onPageChanged)(int previousPageId, int activePageId);
    void (*onShownStackChanged)(eez::gui::PageStack &from, eez::gui::PageStack &to);
};
extern AppContextOverrides g_appContextOverrides;

// flow errors (onFlowErrorHook), stopScriptHook calls and Log component messages
struct FlowErrorRecord {
    int flowIndex;
    int componentIndex;
    std::string message;
};
std::vector<FlowErrorRecord> &flowErrors();
int stopScriptCount();
// the assets of the flow state of every stopScriptHook call
std::vector<eez::Assets *> &stopScriptAssets();
std::vector<std::string> &logMessages();
void clearFlowRecords();

} // namespace harness
