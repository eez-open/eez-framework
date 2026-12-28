/*
 * eez-framework tests: the Chart widget: when it is drawn again, and what it
 * draws from the YT history of a field and from the trace of a trace field. How
 * the points are drawn is in render/chart_test.cpp.
 *
 * The Chart has no page in the test project: its widget, flow component and
 * traces are built in memory (ModuleChart below) and its updateState and render
 * are called directly.
 */

#include <cmath>
#include <string.h>

#include <string>
#include <vector>

#include "wtest.h"

#include <eez/flow/flow.h>
#include <eez/flow/hooks.h>
#include <eez/flow/private.h>
#include <eez/flow/components/chart_widget.h>
#include <eez/gui/widgets/chart.h>

using namespace eez;
using namespace eez::gui;
using namespace wt;

namespace {

////////////////////////////////////////////////////////////////////////////////
// Chart built in memory

int globalVariableIndex(Var var) {
    uint32_t count = g_mainAssets->flowDefinition->globalVariables.count;
    for (uint32_t i = 0; i < count; i++) {
        Value value = flow::getGlobalVariable(i);
        if (value.isString() && value.getString() && strcmp(value.getString(), "w_marker") == 0) {
            return (int)i + var;
        }
    }
    REQUIRE(false);
    return -1;
}

// index of a constant of the flow definition with a number that is not 0
int findNumberConstant(float &number) {
    auto &constants = g_mainAssets->flowDefinition->constants;
    for (uint32_t i = 0; i < constants.count; i++) {
        const Value *value = constants[i];
        if ((value->isInt32OrLess() || value->isFloat() || value->isDouble()) && value->toFloat() != 0) {
            number = value->toFloat();
            return (int)i;
        }
    }
    REQUIRE(false);
    return -1;
}

uint16_t pushConstant(int index) {
    return EXPR_EVAL_INSTRUCTION_TYPE_PUSH_CONSTANT | (uint16_t)index;
}

uint16_t pushGlobal(Var var) {
    return EXPR_EVAL_INSTRUCTION_TYPE_PUSH_GLOBAL_VAR | (uint16_t)globalVariableIndex(var);
}

// a native variable is pushed as a global variable after the global variables
uint16_t pushNative(int dataId) {
    return EXPR_EVAL_INSTRUCTION_TYPE_PUSH_GLOBAL_VAR | (uint16_t)(g_mainAssets->flowDefinition->globalVariables.count + dataId - 1);
}

uint32_t g_ytPosition;
float g_ytPeriod = 0.001f;
// the value at a position, nullptr: 0.5
flow::YtHistoryValue (*g_ytValue)(uint32_t fieldIndex, uint32_t position);

const flow::YtHistoryValue NO_VALUE = { NAN, NAN, NAN };

bool ytHistory(uint32_t moduleFieldId, uint32_t endPosition, flow::YtHistoryValue *values, uint32_t count, uint32_t &position, float &period) {
    for (uint32_t i = 0; i < count; i++) {
        int64_t p = (int64_t)endPosition - count + i;
        values[i] = p < 0 ? NO_VALUE : g_ytValue ? g_ytValue(moduleFieldId & 0xFFFF, (uint32_t)p) : flow::YtHistoryValue{ 0.5f, 0.5f, 0.5f };
    }
    position = g_ytPosition;
    period = g_ytPeriod;
    return true;
}

uint32_t g_capture;
// a min and a max of each point
std::vector<int16_t> g_trace;

bool moduleTrace(uint32_t, int16_t *points, uint16_t maxPoints, uint16_t &numPoints, uint32_t &capture) {
    numPoints = (uint16_t)(g_trace.size() / 2);
    capture = g_capture;
    for (int i = 0; points && i < numPoints && i < maxPoints; i++) {
        points[2 * i] = g_trace[2 * i];
        points[2 * i + 1] = g_trace[2 * i + 1];
    }
    return true;
}

struct ModuleChart {
    static const int MAX_TRACES = 3;

    // ListOfAssetsPtr: count and the offset of the items from the offset field
    struct RawList {
        uint32_t count;
        int32_t offset;
    };

    // assets of the widget and its flow, in one block (the offsets are small)
    struct Memory {
        ChartWidget widget;
        Flow flow;
        AssetsPtr<Component> componentItems[1];
        flow::ChartWidgetComponent component;
        AssetsPtr<flow::ChartTrace> traceItems[MAX_TRACES];
        flow::ChartTrace traces[MAX_TRACES];
        // min, max and visible of each trace: [instruction] [END]
        uint8_t expressions[MAX_TRACES][3][4];
    };

    Memory *m;
    flow::FlowState *flowState;
    ChartWidgetState *state;
    bool hasPreviousState = false;
    decltype(flow::getModuleFieldYtHistoryHook) savedHook;
    decltype(flow::getModuleTraceHook) savedTraceHook;

    static void setList(void *list, void *items, uint32_t count) {
        auto raw = (RawList *)list;
        raw->count = count;
        raw->offset = (int32_t)((uint8_t *)items - (uint8_t *)&raw->offset);
    }

    static void setExpression(uint8_t *bytes, uint16_t instruction) {
        bytes[0] = (uint8_t)instruction;
        bytes[1] = (uint8_t)(instruction >> 8);
        bytes[2] = (uint8_t)EXPR_EVAL_INSTRUCTION_TYPE_END;
        bytes[3] = (uint8_t)(EXPR_EVAL_INSTRUCTION_TYPE_END >> 8);
    }

    ModuleChart() {
        m = new Memory();

        m->widget.type = WIDGET_TYPE_CHART;
        m->widget.width = 100;
        m->widget.height = 50;
        m->widget.style = 1;
        m->widget.mode = 0; // no data: scroll mode
        m->widget.axis = CHART_AXIS_TIME;
        m->widget.componentIndex = 0;

        setList(&m->flow.components, m->componentItems, 1);
        m->componentItems[0] = &m->component;
        setList(&m->component.traces, m->traceItems, 0);
        for (int i = 0; i < MAX_TRACES; i++) {
            m->traceItems[i] = &m->traces[i];
            m->traces[i].bit = -1;
            m->traces[i].type = CHART_TRACE_TYPE_FIELD;
            m->traces[i].min = m->expressions[i][0];
            m->traces[i].max = m->expressions[i][1];
            m->traces[i].visible = m->expressions[i][2];
        }

        flowState = (flow::FlowState *)calloc(1, sizeof(flow::FlowState));
        flowState->assets = g_mainAssets;
        flowState->flow = &m->flow;

        state = new ChartWidgetState();

        savedHook = flow::getModuleFieldYtHistoryHook;
        flow::getModuleFieldYtHistoryHook = ytHistory;
        savedTraceHook = flow::getModuleTraceHook;
        flow::getModuleTraceHook = moduleTrace;
        g_ytPosition = 100;
        g_ytValue = nullptr;
    }

    ~ModuleChart() {
        flow::getModuleFieldYtHistoryHook = savedHook;
        flow::getModuleTraceHook = savedTraceHook;
        delete state;
        ::free(flowState);
        delete m;
    }

    void trace(int i, uint16_t min, uint16_t max, uint16_t visible, int8_t bit = -1) {
        setExpression(m->expressions[i][0], min);
        setExpression(m->expressions[i][1], max);
        setExpression(m->expressions[i][2], visible);
        m->traces[i].bit = bit;
        auto raw = (RawList *)&m->component.traces;
        if ((int)raw->count < i + 1) {
            raw->count = i + 1;
        }
    }

    // updateState of the widget as in a frame, true if it is drawn again
    bool update() {
        WidgetCursor saved = g_widgetCursor;
        g_widgetCursor = WidgetCursor(g_mainAssets, harness::appContext(), &m->widget, 0, 0, state, false, hasPreviousState);
        g_widgetCursor.w = m->widget.width;
        g_widgetCursor.h = m->widget.height;
        g_widgetCursor.flowState = flowState;
        bool refresh = state->updateState();
        g_widgetCursor = saved;
        hasPreviousState = true;
        return refresh;
    }

    // Renders the chart, then the pixels are in it.
    void render() {
        WidgetCursor saved = g_widgetCursor;
        g_widgetCursor = WidgetCursor(g_mainAssets, harness::appContext(), &m->widget, 0, 0, state, false, true);
        g_widgetCursor.w = m->widget.width;
        g_widgetCursor.h = m->widget.height;
        g_widgetCursor.flowState = flowState;
        state->render();
        g_widgetCursor = saved;
    }

    display::Color pixel(int x, int y) {
        return ((display::Color *)state->buffer)[y * m->widget.width + x];
    }

    bool isBackground(int x) {
        for (int y = 0; y < m->widget.height; y++) {
            if (pixel(x, y) != display::getColorFromIndex(getStyle(1)->backgroundColor)) {
                return false;
            }
        }
        return true;
    }

    // The rows of the column with this color, "3-5", "" if none.
    std::string rows(int x, display::Color color) {
        int first = -1, last = -1;
        for (int y = 0; y < m->widget.height; y++) {
            if (pixel(x, y) == color) {
                first = first == -1 ? y : first;
                last = y;
            }
        }
        return first == -1 ? "" : std::to_string(first) + "-" + std::to_string(last);
    }

    int framesWithRefresh(int frames) {
        int n = 0;
        for (int i = 0; i < frames; i++) {
            if (update()) {
                n++;
            }
        }
        return n;
    }
};

} // namespace

////////////////////////////////////////////////////////////////////////////////
// Chart

TEST("widgets/chart: min and max of a hidden trace and of a bit trace are not evaluated") {
    float number;
    int constant = findNumberConstant(number);
    set(V_BOOL, boolValue(false));

    ModuleChart chart;
    // value trace, bit trace, hidden value trace: min and max count the evaluations
    chart.trace(0, pushNative(DATA_ID_W_COUNTER_A), pushConstant(constant), pushNative(DATA_ID_W_COUNTER_B));
    chart.trace(1, pushNative(DATA_ID_W_COUNTER_A), pushNative(DATA_ID_W_COUNTER_A), pushConstant(constant), 3);
    chart.trace(2, pushNative(DATA_ID_W_COUNTER_A), pushNative(DATA_ID_W_COUNTER_A), pushGlobal(V_BOOL));

    CHECK(chart.update());
    int a = g_native.counterA;
    int b = g_native.counterB;
    CHECK_EQ(chart.framesWithRefresh(5), 0);
    // only min of the first trace, its max is a constant
    CHECK_EQ(g_native.counterA - a, 5);
    CHECK_EQ(g_native.counterB - b, 5);

    // the hidden trace is visible: its min and max are evaluated, the chart is drawn again
    set(V_BOOL, boolValue(true));
    a = g_native.counterA;
    CHECK(chart.update());
    CHECK_EQ(g_native.counterA - a, 3);
    CHECK(chart.state->traces[2].visible);
    CHECK_EQ(chart.framesWithRefresh(3), 0);
}

TEST("widgets/chart: a constant min is used when a hidden trace is visible") {
    float number;
    int constant = findNumberConstant(number);
    set(V_BOOL, boolValue(false));

    ModuleChart chart;
    chart.trace(0, pushConstant(constant), pushConstant(constant), pushGlobal(V_BOOL));
    CHECK(chart.update());
    CHECK_EQ(chart.framesWithRefresh(3), 0);
    CHECK(!chart.state->traces[0].visible);

    set(V_BOOL, boolValue(true));
    CHECK(chart.update());
    CHECK(chart.state->traces[0].visible);
    CHECK_EQ(chart.state->traces[0].min, number);
    CHECK_EQ(chart.state->traces[0].max, number);
    CHECK_EQ(chart.framesWithRefresh(3), 0);
}

TEST("widgets/chart: NaN max and NaN period are not drawn again in every frame") {
    float number;
    int constant = findNumberConstant(number);
    set(V_DOUBLE, doubleValue(NAN));

    ModuleChart chart;
    chart.trace(0, pushConstant(constant), pushGlobal(V_DOUBLE), pushConstant(constant));
    CHECK(chart.update());
    CHECK(std::isnan(chart.state->traces[0].max));
    CHECK_EQ(chart.framesWithRefresh(5), 0);

    g_ytPeriod = NAN;
    CHECK(chart.update());
    CHECK_EQ(chart.framesWithRefresh(5), 0);
    g_ytPeriod = 0.001f;

    // a change of max and of the position still draws the chart again
    set(V_DOUBLE, doubleValue(10));
    CHECK(chart.update());
    CHECK_EQ(chart.state->traces[0].max, 10.0f);
    g_ytPosition++;
    CHECK(chart.update());
    CHECK_EQ(chart.framesWithRefresh(3), 0);
}

TEST("widgets/chart: scroll mode, the newest value is at the right edge") {
    float number;
    int constant = findNumberConstant(number);
    set(V_DOUBLE, doubleValue(number + 1));

    ModuleChart chart;
    chart.trace(0, pushConstant(constant), pushGlobal(V_DOUBLE), pushConstant(constant));
    // only the values 95 .. 99
    static float bottom;
    bottom = number;
    g_ytValue = [](uint32_t, uint32_t position) { return position < 95 ? NO_VALUE : flow::YtHistoryValue{ bottom, bottom, bottom }; };
    chart.update();
    chart.render();
    CHECK(chart.isBackground(92));
    CHECK(!chart.isBackground(96));
    CHECK(!chart.isBackground(99));

    // three more values
    g_ytPosition += 3;
    CHECK(chart.update());
    chart.render();
    CHECK(chart.isBackground(89));
    CHECK(!chart.isBackground(93));
    CHECK(!chart.isBackground(99));
}

TEST("widgets/chart: scan mode, the values are at their position, the oldest ones are cleared after the cursor") {
    float number;
    int constant = findNumberConstant(number);
    set(V_DOUBLE, doubleValue(number + 1));

    ModuleChart chart;
    // the data is always 1
    static_assert(CHART_MODE_SCAN == 1, "the value of w_counter_a");
    chart.m->widget.mode = DATA_ID_W_COUNTER_A;
    static float bottom;
    bottom = number;
    g_ytValue = [](uint32_t, uint32_t) { return flow::YtHistoryValue{ bottom, bottom, bottom }; };
    chart.trace(0, pushConstant(constant), pushGlobal(V_DOUBLE), pushConstant(constant));
    g_ytPosition = 230; // the cursor is at the column 30
    chart.update();
    REQUIRE(chart.state->mode == CHART_MODE_SCAN);
    chart.render();
    CHECK(!chart.isBackground(0));
    CHECK(!chart.isBackground(29));
    CHECK(chart.pixel(30, 0) == display::getColorFromIndex(getStyle(1)->color));
    CHECK(chart.isBackground(33));
    CHECK(chart.isBackground(39));
    CHECK(!chart.isBackground(42));
    CHECK(!chart.isBackground(99));
}

TEST("widgets/chart: the visible bit traces split the height into lanes") {
    float number;
    int constant = findNumberConstant(number);
    set(V_BOOL, boolValue(true));

    ModuleChart chart; // 100 x 50
    auto background = display::getColorFromIndex(getStyle(1)->backgroundColor);
    display::Color colors[2];
    uint16_t colorIndex = 0;
    for (int i = 0; i < 2; i++) {
        chart.trace(i, pushConstant(constant), pushConstant(constant), i == 0 ? pushGlobal(V_BOOL) : pushConstant(constant), (int8_t)i);
        do {
            colors[i] = display::getColorFromIndex(++colorIndex);
        } while (colors[i] == background || (i == 1 && colors[1] == colors[0]));
        chart.m->traces[i].color = colorIndex;
    }
    auto a = colors[0];
    auto b = colors[1];
    // bit 0 is low, bit 1 is high from the value 50 on and changes in it
    g_ytValue = [](uint32_t, uint32_t position) {
        return position < 50 ? flow::YtHistoryValue{ 0, 0, 0 } : position == 50 ? flow::YtHistoryValue{ 0, 2, 1 } : flow::YtHistoryValue{ 2, 2, 2 };
    };
    chart.update();
    chart.render();
    // lanes 0 .. 24 and 25 .. 49, the margin is 5
    CHECK_EQ(chart.rows(20, a), "19-19");
    CHECK_EQ(chart.rows(20, b), "44-44");
    CHECK_EQ(chart.rows(50, b), "30-44");
    CHECK_EQ(chart.rows(70, b), "30-30");

    // one lane
    set(V_BOOL, boolValue(false));
    CHECK(chart.update());
    chart.render();
    CHECK_EQ(chart.rows(20, a), "");
    CHECK_EQ(chart.rows(20, b), "39-39");
}

TEST("widgets/chart: the trace of a trace field goes across the divisions, a new capture is drawn") {
    float number;
    int constant = findNumberConstant(number);

    ModuleChart chart;
    chart.m->widget.axis = CHART_AXIS_DIVISIONS;
    chart.trace(0, pushConstant(constant), pushConstant(constant), pushConstant(constant));
    chart.m->traces[0].type = CHART_TRACE_TYPE_TRACE;
    chart.m->traces[0].color = 1;
    chart.m->widget.horizontalDivisions = 10;
    chart.m->widget.verticalDivisions = 5; // 10 pixels each

    g_capture = 1;
    g_trace = { 1000, 1000, 1000, 1000, 1000, 1000 };
    CHECK(chart.update());
    chart.render();
    // one division up from the middle, 1.5 pixels wide around 15.0
    auto line = [&](int x, int y) { return chart.pixel(x, y) != display::getColorFromIndex(getStyle(1)->backgroundColor); };
    CHECK(line(3, 14) && line(3, 15));
    CHECK(line(97, 14) && line(97, 15));
    CHECK_EQ(chart.framesWithRefresh(3), 0);

    g_capture = 2;
    g_trace = { -1000, -1000, -1000, -1000, 100, -100, -1000, -1000, -1000, -1000 }; // no value in the middle
    CHECK(chart.update());
    chart.render();
    CHECK(!(line(3, 14) && line(3, 15)));
    CHECK(line(3, 34) && line(3, 35));
    CHECK(!(line(53, 34) && line(53, 35)));
    CHECK_EQ(chart.framesWithRefresh(3), 0);
}

////////////////////////////////////////////////////////////////////////////////
// CHART_AXIS_SOURCE

namespace {

struct TestSource : chart::Source {
    chart::Scene scene;
    uint32_t revision = 1;
    int width = 0;
    int height = 0;
    std::string touches;

    const chart::Scene &getScene(int width_, int height_, uint32_t &revision_) override {
        width = width_;
        height = height_;
        revision_ = revision;
        return scene;
    }

    void onTouch(const WidgetCursor &, EventType type, int x, int y) override {
        touches += std::to_string(type) + ":" + std::to_string(x) + "," + std::to_string(y) + " ";
    }

    void startPinch(float x) override {
        addPinch("start", x, 1);
    }

    void pinch(float x, float scale) override {
        addPinch("pinch", x, scale);
    }

    void endPinch(int x) override {
        addPinch("end", (float)x, 1);
    }

    void addPinch(const char *name, float x, float scale) {
        char text[64];
        snprintf(text, sizeof(text), "%s:%g*%.3g ", name, x, scale);
        touches += text;
    }

    std::string takeTouches() {
        std::string result;
        result.swap(touches);
        return result;
    }
};

} // namespace

TEST("widgets/chart: the scene of a source is drawn again only when it changes") {
    ModuleChart chart;
    chart.m->widget.axis = CHART_AXIS_SOURCE;
    chart.m->widget.data = DATA_ID_W_REF;

    TestSource source;
    chart::Scene::Lane lane;
    lane.traces.emplace_back();
    lane.traces[0].points = { { 0, 100, 0.5f, 0.5f, 0.5f, false } };
    lane.traces[0].color = getStyle(1)->color;
    source.scene.lanes.push_back(lane);

    // without a source it is empty and takes no touches
    CHECK(chart.update());
    CHECK(!chart.state->hasOnTouch());
    chart.render();
    CHECK(chart.isBackground(50) || chart.m->widget.height > 0);

    g_native.refPointer = &source;
    CHECK(chart.update());
    CHECK_EQ(source.width, 100);
    CHECK_EQ(source.height, 50);
    CHECK_EQ(chart.framesWithRefresh(5), 0);
    chart.render();
    CHECK(!chart.isBackground(50));

    source.revision++;
    CHECK_EQ(chart.framesWithRefresh(5), 1);

    CHECK(chart.state->hasOnTouch());
    WidgetCursor widgetCursor;
    widgetCursor.x = 10;
    widgetCursor.y = 20;
    Event event = {};
    event.type = EVENT_TYPE_TOUCH_DOWN;
    event.x = 15;
    event.y = 27;
    chart.state->onTouch(widgetCursor, event);
    event.type = EVENT_TYPE_LONG_TOUCH;
    chart.state->onTouch(widgetCursor, event);
    event.type = EVENT_TYPE_TOUCH_UP;
    chart.state->onTouch(widgetCursor, event);
    CHECK_EQ(source.touches, std::to_string(EVENT_TYPE_TOUCH_DOWN) + ":5,7 " + std::to_string(EVENT_TYPE_TOUCH_UP) + ":5,7 ");
}

namespace {

// touches on a chart at 10, 20 with a source
struct PinchChart {
    ModuleChart chart;
    TestSource source;
    WidgetCursor widgetCursor;
    Event event = {};

    PinchChart() {
        chart.m->widget.axis = CHART_AXIS_SOURCE;
        chart.m->widget.data = DATA_ID_W_REF;
        g_native.refPointer = &source;
        chart.update();
        widgetCursor.x = 10;
        widgetCursor.y = 20;
    }

    // in the pixels of the chart
    std::string touch(EventType type, int x, int y) {
        event.type = type;
        event.x = 10 + x;
        event.y = 20 + y;
        event.isSecondPressed = false;
        chart.state->onTouch(widgetCursor, event);
        return source.takeTouches();
    }

    std::string move(int x, int y, int x2, int y2) {
        event.type = EVENT_TYPE_TOUCH_MOVE;
        event.x = 10 + x;
        event.y = 20 + y;
        event.isSecondPressed = true;
        event.x2 = 10 + x2;
        event.y2 = 20 + y2;
        chart.state->onTouch(widgetCursor, event);
        return source.takeTouches();
    }
};

} // namespace

TEST("widgets/chart: two fingers zoom a source around the middle between them") {
    PinchChart c;
    CHECK_EQ(c.chart.state->getTouchKind(), WIDGET_TOUCH_KIND_PINCH);
    CHECK_EQ(c.touch(EVENT_TYPE_TOUCH_DOWN, 100, 50), "1:100,50 ");
    CHECK_EQ(c.move(100, 50, 200, 50), "start:150*1 ");
    // fingers that only touch it don't zoom
    CHECK_EQ(c.move(98, 50, 203, 50), "");
    // the zoom starts where the threshold is passed
    CHECK_EQ(c.move(95, 50, 205, 50), "pinch:150*1 ");
    CHECK_EQ(c.move(40, 50, 260, 50), "pinch:150*2 ");
    CHECK_EQ(c.move(60, 50, 280, 50), "pinch:170*2 ");
    CHECK_EQ(c.move(115, 50, 170, 50), "pinch:142.5*0.5 ");
    // a second finger lifted: the first one goes on
    CHECK_EQ(c.touch(EVENT_TYPE_TOUCH_MOVE, 115, 50), "end:115*1 2:115,50 ");
    CHECK_EQ(c.touch(EVENT_TYPE_TOUCH_MOVE, 130, 50), "2:130,50 ");
    CHECK_EQ(c.touch(EVENT_TYPE_TOUCH_UP, 130, 50), "3:130,50 ");
}

TEST("widgets/chart: a pinch in any direction, without a jump of near fingers, and one after another in a touch") {
    PinchChart c;
    c.touch(EVENT_TYPE_TOUCH_DOWN, 100, 50);
    CHECK_EQ(c.move(100, 50, 100, 150), "start:100*1 ");
    CHECK_EQ(c.move(100, 50, 100, 160), "pinch:100*1 ");
    CHECK_EQ(c.move(100, 0, 100, 220), "pinch:100*2 ");
    // nearer than 40 px is as 40 px
    CHECK_EQ(c.move(100, 50, 100, 60), c.move(100, 50, 100, 90));
    CHECK_EQ(c.touch(EVENT_TYPE_TOUCH_MOVE, 100, 50), "end:100*1 2:100,50 ");
    CHECK_EQ(c.move(100, 50, 110, 50), "start:105*1 ");
    CHECK_EQ(c.move(100, 50, 150, 50), "pinch:105*1 ");
    CHECK_EQ(c.move(100, 50, 200, 50), "pinch:130*2 ");
    // both lifted at once
    CHECK_EQ(c.touch(EVENT_TYPE_TOUCH_UP, 100, 50), "end:100*1 3:100,50 ");
    // the next touch has nothing of it
    CHECK_EQ(c.touch(EVENT_TYPE_TOUCH_DOWN, 20, 30), "1:20,30 ");
    CHECK_EQ(c.touch(EVENT_TYPE_TOUCH_UP, 20, 30), "3:20,30 ");
}
