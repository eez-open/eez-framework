/*
 * eez-framework tests: the native variables and actions of widgets.mjs
 * (data_w_* and action_w_*), their state is wt::g_native.
 */

#include <math.h>

#include "wtest.h"

#include <eez/gui/display.h>
#include <eez/flow/flow_defs_v3.h>

namespace wt {

Native g_native;

class AppViewContext : public eez::gui::AppContext {
public:
    int getMainPageId() override {
        return eez::gui::EEZ_PAGE_ID_NONE;
    }
};

static AppViewContext g_appViewContext;

eez::gui::AppContext &appViewContext() {
    return g_appViewContext;
}

static void canvasDraw(const eez::gui::WidgetCursor &widgetCursor) {
    g_native.canvasDraws++;
    eez::gui::display::setColor((uint8_t)(g_native.canvasColor >> 16), (uint8_t)(g_native.canvasColor >> 8), (uint8_t)g_native.canvasColor);
    eez::gui::display::fillRect(widgetCursor.x, widgetCursor.y, widgetCursor.x + widgetCursor.w - 1, widgetCursor.y + widgetCursor.h - 1);
}

} // namespace wt

namespace eez {
namespace gui {

using wt::g_native;

void data_w_ell(DataOperationEnum operation, const WidgetCursor &, Value &value) {
    if (operation == DATA_OPERATION_GET) {
        value = Value::makeStringRef(g_native.ell.c_str(), -1, 0xe11e11e1);
        value.options = g_native.ellOptions;
    }
}

void data_w_ref(DataOperationEnum operation, const WidgetCursor &, Value &value) {
    if (operation == DATA_OPERATION_GET) {
        value = g_native.refPointer ? Value(g_native.refPointer, VALUE_TYPE_POINTER) :
            Value::makeStringRef(g_native.ref.c_str(), -1, 0x4ef4ef01);
    }
}

void data_w_xscroll(DataOperationEnum operation, const WidgetCursor &, Value &value) {
    if (operation == DATA_OPERATION_GET) {
        value = Value::makeStringRef(g_native.xscrollText.c_str(), -1, 0x5c4011aa);
    } else if (operation == DATA_OPERATION_GET_X_SCROLL) {
        value = Value(g_native.xscroll, VALUE_TYPE_INT32);
    }
}

void data_w_counter_a(DataOperationEnum operation, const WidgetCursor &, Value &value) {
    if (operation == DATA_OPERATION_GET) {
        g_native.counterA++;
        value = Value(1, VALUE_TYPE_INT32);
    }
}

void data_w_counter_b(DataOperationEnum operation, const WidgetCursor &, Value &value) {
    if (operation == DATA_OPERATION_GET) {
        g_native.counterB++;
        value = Value(2, VALUE_TYPE_INT32);
    }
}

void data_w_canvas(DataOperationEnum operation, const WidgetCursor &, Value &value) {
    if (operation == DATA_OPERATION_GET) {
        value = Value((void *)wt::canvasDraw, VALUE_TYPE_POINTER);
    } else if (operation == DATA_OPERATION_GET_CANVAS_REFRESH_STATE) {
        value = Value(g_native.canvasRefresh, VALUE_TYPE_INT32);
    }
}

void data_w_rol(DataOperationEnum operation, const WidgetCursor &, Value &value) {
    if (operation == DATA_OPERATION_GET) {
        value = Value(g_native.rol, VALUE_TYPE_INT32);
    } else if (operation == DATA_OPERATION_SET) {
        g_native.rol = value.getInt();
        g_native.rolSets++;
    }
}

void data_w_probe(DataOperationEnum operation, const WidgetCursor &widgetCursor, Value &value) {
    if (operation == DATA_OPERATION_GET) {
        g_native.probeAssets = widgetCursor.assets;
        g_native.probeCalls++;
        value = Value::makeStringRef("P", -1, 0x9b0be001);
    }
}

void data_w_counter_arr(DataOperationEnum operation, const WidgetCursor &, Value &value) {
    if (operation == DATA_OPERATION_GET) {
        g_native.counterArrGets++;
        // the same array every time (arrays are compared by reference)
        static Value g_array;
        if (g_array.getType() == VALUE_TYPE_UNDEFINED || (int)g_array.getArray()->arraySize != g_native.counterArrSize) {
            g_array = Value::makeArrayRef(g_native.counterArrSize, flow::defs_v3::ARRAY_TYPE_INTEGER, 0xc0c0c0c0);
            for (int i = 0; i < g_native.counterArrSize; i++) {
                g_array.getArray()->values[i] = Value(i, VALUE_TYPE_INT32);
            }
        }
        value = g_array;
    }
}

void data_w_ddl_sel(DataOperationEnum operation, const WidgetCursor &, Value &value) {
    if (operation == DATA_OPERATION_GET) {
        value = Value(g_native.ddlSel, VALUE_TYPE_INT32);
    } else if (operation == DATA_OPERATION_SET) {
        g_native.ddlSel = value.getInt();
        g_native.ddlSetPageId = harness::appContext()->getActivePageId();
    }
}

void data_w_app_view(DataOperationEnum operation, const WidgetCursor &, Value &value) {
    if (operation == DATA_OPERATION_GET) {
        value = Value(&wt::appViewContext(), VALUE_TYPE_POINTER);
    }
}

void action_w_on_click() {
    g_native.clicks++;
}

void action_w_on_click2() {
    g_native.clicks2++;
}

} // namespace gui
} // namespace eez
