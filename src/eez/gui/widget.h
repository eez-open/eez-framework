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

#include <eez/core/memory.h>

#include <eez/gui/geometry.h>
#include <eez/gui/event.h>

namespace eez {

struct Assets;

template<typename T>
struct ListOfAssetsPtr;

namespace flow {
	struct FlowState;
}

namespace gui {

#define WIDGET_TYPES \
    WIDGET_TYPE(None,          NONE,            0) \
    WIDGET_TYPE(Container,     CONTAINER,       1) \
    WIDGET_TYPE(List,          LIST,            2) \
    WIDGET_TYPE(Grid,          GRID,            3) \
    WIDGET_TYPE(Select,        SELECT,          4) \
    WIDGET_TYPE(DisplayData,   DISPLAY_DATA,    5) \
    WIDGET_TYPE(Text,          TEXT,            6) \
    WIDGET_TYPE(MultilineText, MULTILINE_TEXT,  7) \
    WIDGET_TYPE(Rectangle,     RECTANGLE,       8) \
    WIDGET_TYPE(Bitmap,        BITMAP,          9) \
    WIDGET_TYPE(Button,        BUTTON,         10) \
    WIDGET_TYPE(ToggleButton,  TOGGLE_BUTTON,  11) \
    WIDGET_TYPE(ButtonGroup,   BUTTON_GROUP,   12) \
    WIDGET_TYPE(Reserved,      RESERVED,       13) \
    WIDGET_TYPE(BarGraph,      BAR_GRAPH,      14) \
    WIDGET_TYPE(UserWidget,    USER_WIDGET,    15) \
    WIDGET_TYPE(Reserved16,    RESERVED_16,    16) \
    WIDGET_TYPE(UpDown,        UP_DOWN,        17) \
    WIDGET_TYPE(ListGraph,     LIST_GRAPH,     18) \
    WIDGET_TYPE(AppView,       APP_VIEW,       19) \
    WIDGET_TYPE(ScrollBar,     SCROLL_BAR,     20) \
    WIDGET_TYPE(Progress,      PROGRESS,       21) \
    WIDGET_TYPE(Canvas,        CANVAS,         22) \
    WIDGET_TYPE(Gauge,         GAUGE,          23) \
    WIDGET_TYPE(Input,         INPUT,          24) \
	WIDGET_TYPE(Roller,        ROLLER,         25) \
	WIDGET_TYPE(Switch,        SWITCH,         26) \
	WIDGET_TYPE(Slider,        SLIDER,         27) \
	WIDGET_TYPE(DropDownList,  DROP_DOWN_LIST, 28) \
    WIDGET_TYPE(LineChart,     LINE_CHART,     29) \
    WIDGET_TYPE(QRCode,        QR_CODE,        30) \
    WIDGET_TYPE(Chart,         CHART,          31) \
    WIDGET_TYPE(Checkbox,      CHECKBOX,       32) \
    WIDGET_TYPE(Radio,         RADIO,          33) \
    WIDGET_TYPE(Spacer,        SPACER,         34) \

#define WIDGET_TYPE(NAME_PASCAL_CASE, NAME, ID) WIDGET_TYPE_##NAME = ID,
enum WidgetTypes {
	WIDGET_TYPES
};
#undef WIDGET_TYPE

struct Widget;

////////////////////////////////////////////////////////////////////////////////

struct WidgetState;
class AppContext;
typedef int Cursor;

struct BackgroundStyle {
	int x;
	int y;
	const Style *style;
	bool active;
};

static const size_t BACKGROUND_STYLE_STACK_SIZE = 10;

struct WidgetCursor {
	Assets *assets;
	AppContext *appContext;
    const Widget *widget;
    Cursor cursor;
	int32_t iterators[MAX_ITERATORS];
	// The user widgets the widget is in (a hash of their widgets, 0 outside of
	// user widgets): tells apart the same widget of a layout in two user
	// widgets with this layout.
	uint32_t userWidgetPath;
    flow::FlowState *flowState;
    int16_t x;
    int16_t y;
    int16_t w;
    int16_t h;
    uint8_t opacity;

	WidgetState *currentState;
	bool refreshed;
	bool hasPreviousState;

	BackgroundStyle backgroundStyleStack[BACKGROUND_STYLE_STACK_SIZE];
	size_t backgroundStyleStackPointer;

	WidgetCursor()
		: assets(nullptr)
		, appContext(nullptr)
		, widget(nullptr)
		, cursor(-1)
		, userWidgetPath(0)
		, flowState(nullptr)
		, x(0)
		, y(0)
        , opacity(255)
		, currentState(nullptr)
		, refreshed(true)
		, hasPreviousState(false)
		, backgroundStyleStackPointer(0)
	{
		iterators[0] = -1; iterators[1] = -1; iterators[2] = -1; iterators[3] = -1;
	}

    WidgetCursor(
		Assets *assets_,
		AppContext *appContext_,
		const Widget *widget_,
		int16_t x_,
		int16_t y_,
		WidgetState *currentState_,
		bool refreshed_,
		bool hasPreviousState_
    )
		: assets(assets_)
		, appContext(appContext_)
		, widget(widget_)
		, cursor(-1)
		, userWidgetPath(0)
		, flowState(nullptr)
		, x(x_)
		, y(y_)
        , opacity(255)
		, currentState(currentState_)
		, refreshed(refreshed_)
		, hasPreviousState(hasPreviousState_)
		, backgroundStyleStackPointer(0)
    {
		iterators[0] = -1; iterators[1] = -1; iterators[2] = -1; iterators[3] = -1;
	}

	WidgetCursor(Cursor cursor_)
		: assets(nullptr)
		, appContext(nullptr)
		, widget(nullptr)
		, cursor(cursor_)
		, userWidgetPath(0)
		, flowState(nullptr)
		, x(0)
		, y(0)
        , opacity(255)
		, currentState(nullptr)
		, refreshed(true)
		, hasPreviousState(false)
		, backgroundStyleStackPointer(0)
	{
		iterators[0] = -1; iterators[1] = -1; iterators[2] = -1; iterators[3] = -1;
	}

    bool operator!=(const WidgetCursor &rhs) const {
		if (widget != rhs.widget || cursor != rhs.cursor || userWidgetPath != rhs.userWidgetPath) {
			return true;
		}
		if (iterators[0] != rhs.iterators[0] || iterators[1] != rhs.iterators[1] || iterators[2] != rhs.iterators[2] || iterators[3] != rhs.iterators[3]) {
			return true;
		}
		return false;
	}

    bool operator==(const WidgetCursor &rhs) const {
        return !(*this != rhs);
    }

    explicit operator bool() const {
        return widget != nullptr;
    }

	void pushIterator(int32_t it) {
		iterators[3] = iterators[2]; iterators[2] = iterators[1]; iterators[1] = iterators[0]; iterators[0] = it;
	}

	void popIterator() {
		iterators[0] = iterators[1]; iterators[1] = iterators[2]; iterators[2] = iterators[3]; iterators[3] = -1;
	}

	bool isPage() const;

	void pushBackground(int x, int y, const Style *style, bool active);
	void popBackground();
};

struct WidgetStateFlags {
    unsigned active : 1;
    unsigned focused : 1;
    // the action of the widget is disabled (isWidgetActionDisabled)
    unsigned disabled : 1;
    unsigned enabled : 1;
};

// How a widget with its own touch handling (hasOnTouch) uses the touch.
enum WidgetTouchKind {
    // follows the finger (slider, scroll bar, roller, ...): the widget keeps
    // the whole touch, a list doesn't take it over
    WIDGET_TOUCH_KIND_DRAG,
    // The same with one finger or two (chart). When one of the two is lifted the
    // touch goes on with the other one; for the other kinds it ends when the
    // first finger is lifted.
    WIDGET_TOUCH_KIND_PINCH,
    // acts at touch up, as a button: only if the finger is still on the widget
    // (press cancel), and a list can take over the touch until then
    WIDGET_TOUCH_KIND_CLICK,
    // acts at touch down and repeats while pressed (up/down): a list can take
    // over the touch until the widget gets touch down, no repeat while the
    // finger is outside of the widget
    WIDGET_TOUCH_KIND_PRESS
};

struct WidgetState {
	uint16_t type;
    // state is moved to the new frame states (used for previous frame states only)
    bool moved;
    // the variant of the styles of the widget (see getWidgetVariant), 0 for none
    uint8_t variant;
    // size in bytes of this state and the states of all its descendants
    uint32_t subtreeSize;
    // widget for which this state is created
    const Widget *widget;
    int x;
    int y;
    int w;
    int h;
    Value isVisible;

	virtual ~WidgetState() {}

	virtual bool updateState();
	virtual void render();
	virtual void enumChildren();

	virtual bool hasOnTouch();
	virtual void onTouch(const WidgetCursor &widgetCursor, Event &touchEvent);
	virtual WidgetTouchKind getTouchKind();

	virtual bool hasOnKeyboard();
	virtual bool onKeyboard(const WidgetCursor &widgetCursor, uint8_t key, uint8_t mod);
};

// Start of updateState: visibility and position. A hidden widget returns here,
// the rest of its state is not updated (it is not rendered and its children
// are not enumerated). When it is visible again, the change of isVisible
// clears hasPreviousState, so the whole state is updated as for a new widget.
#define WIDGET_STATE_START(WidgetClass) \
    WIDGET_STATE_START_EVEN_IF_HIDDEN(WidgetClass) \
    WIDGET_STATE_RETURN_IF_HIDDEN()

// Same as WIDGET_STATE_START without the return for a hidden widget, for the
// widgets with updateState that must run also while hidden (it has effects
// outside of the state, e.g. it creates the flow state of a user widget).
#define WIDGET_STATE_START_EVEN_IF_HIDDEN(WidgetClass) \
    const WidgetCursor &widgetCursor = g_widgetCursor; \
	auto widget = (const WidgetClass *)widgetCursor.widget; \
	bool hasPreviousState = widgetCursor.hasPreviousState; \
	if (widget->visible) { \
    	WIDGET_STATE(isVisible, get(widgetCursor, widget->visible)); \
	} \
    if (x != widgetCursor.x || y != widgetCursor.y || w != widgetCursor.w || h != widgetCursor.h) { \
        x = widgetCursor.x; \
        y = widgetCursor.y; \
        w = widgetCursor.w; \
        h = widgetCursor.h; \
        hasPreviousState = false; \
    }

#define WIDGET_STATE_RETURN_IF_HIDDEN() \
    if (widget->visible && !isVisible.toBool()) { \
        return !hasPreviousState; \
    }

// The value that a widget state keeps. The string of a VALUE_TYPE_STRING value
// is not owned by the value, a data function can return it in a buffer that it
// reuses (a static buffer), so the state keeps a copy of it. Without the copy
// the next string in the same buffer is equal to the kept one and the widget
// is not drawn again.
inline Value widgetStateValue(const Value &value) {
	if (value.getType() == VALUE_TYPE_STRING && value.getString()) {
		Value copy = Value::makeStringRef(value.getString(), -1, 0x5d7e4b1c);
		// the borrowed string when the allocation failed
		return copy.isString() ? copy : value;
	}
	return value;
}

template <typename T>
inline T widgetStateValue(T value) {
	return value;
}

#define WIDGET_STATE(A, B) \
	if (hasPreviousState) { \
		auto temp = B; \
		if (A != temp) { \
			hasPreviousState = false; \
			A = widgetStateValue(temp); \
		} \
	} else { \
		A = widgetStateValue(B); \
	}

#define WIDGET_STATE_END() \
    return !hasPreviousState;

////////////////////////////////////////////////////////////////////////////////

extern bool g_isActiveWidget;
extern bool g_isRTL;

void enumRootWidget();
void enumWidget();
void enumNoneWidget();

extern bool g_foundWidgetAtDownInvalid;
// the largest size of the widget states so far (the limit is GUI_STATE_BUFFER_SIZE)
extern uint32_t g_maxGuiStateSize;
void freeWidgetStates(WidgetState *topWidgetState);

// called around the enumeration of all widgets in updateScreen
void beginWidgetStatesUpdate(bool hasPreviousState);
bool endWidgetStatesUpdate();

typedef void (*EnumWidgetsCallback)();
extern EnumWidgetsCallback g_findCallback;
void forEachWidget(EnumWidgetsCallback callback);

WidgetCursor findWidget(int16_t x, int16_t y, bool clicked = true);
// the last findWidget closed a dialog or a toast that was touched outside of it
// (clicked): the touch is not for anything else
bool isPageTouchedOutside();

// point is outside if it is not on some visible widget of the active page
// (widgets not on the screen and transparent containers are not taken into account)
bool isOutsideActivePageWidgets(AppContext *appContext, int16_t x, int16_t y);

static const int MAX_NESTED_SCROLL_LISTS = 4;

// scrollable lists, from the outermost to the innermost
struct ScrollLists {
    WidgetCursor lists[MAX_NESTED_SCROLL_LISTS];
    int count = 0;
};

// scrollable Lists that are (or enclose) the widget returned by the last findWidget call
const ScrollLists &getFoundWidgetScrollLists();
// the touch detection rectangle (the widget enlarged to at least
// MIN_TOUCH_DETECTION_SIZE) of the widget returned by the last findWidget
// call, w == 0 if there is none
const Rect &getFoundWidgetTouchRect();
// findWidget ignores the widgets outside of this rectangle (w == 0 means no clipping)
extern Rect g_findClipRect;

typedef void (*OnTouchFunctionType)(const WidgetCursor &widgetCursor, Event &touchEvent);
OnTouchFunctionType getWidgetTouchFunction(const WidgetCursor &widgetCursor);

void resizeWidget(
    const Widget *widget,
    Rect &widgetRect,
    int containerOriginalWidth,
    int containerOriginalHeight,
    int containerWidth,
    int containerHeight
);

void applyTimeline(
    WidgetCursor& widgetCursor,
    Rect &widgetRect
);

void doStaticLayout(
    WidgetCursor& widgetCursor,
    const ListOfAssetsPtr<Widget> &widgets,
    int containerOriginalWidth,
    int containerOriginalHeight,
    int containerWidth,
    int containerHeight
);

} // namespace gui
} // namespace eez
