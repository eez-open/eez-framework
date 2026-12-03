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

#include <stdio.h>
#include <math.h>

#include <eez/core/os.h>

#include <eez/flow/flow.h>
#include <eez/flow/components.h>
#include <eez/flow/flow_defs_v3.h>
#include <eez/flow/queue.h>
#include <eez/flow/hooks.h>

#if defined(EEZ_DASHBOARD_API)
#include <eez/flow/dashboard_api.h>
#endif

namespace eez {
namespace flow {

void executeStartComponent(FlowState *flowState, unsigned componentIndex);
void executeEndComponent(FlowState *flowState, unsigned componentIndex);
void executeInputComponent(FlowState *flowState, unsigned componentIndex);
void executeOutputComponent(FlowState *flowState, unsigned componentIndex);
void executeWatchVariableComponent(FlowState *flowState, unsigned componentIndex);
void executeEvalExprComponent(FlowState *flowState, unsigned componentIndex);
void executeSetVariableComponent(FlowState *flowState, unsigned componentIndex);
void executeSwitchComponent(FlowState *flowState, unsigned componentIndex);
void executeCompareComponent(FlowState *flowState, unsigned componentIndex);
void executeIsTrueComponent(FlowState *flowState, unsigned componentIndex);
void executeConstantComponent(FlowState *flowState, unsigned componentIndex);
void executeLogComponent(FlowState *flowState, unsigned componentIndex);
void executeCallActionComponent(FlowState *flowState, unsigned componentIndex);
void executeDelayComponent(FlowState *flowState, unsigned componentIndex);
void executeErrorComponent(FlowState *flowState, unsigned componentIndex);
void executeCatchErrorComponent(FlowState *flowState, unsigned componentIndex);
void executeCounterComponent(FlowState *flowState, unsigned componentIndex);
void executeLoopComponent(FlowState *flowState, unsigned componentIndex);
#if !defined(EEZ_FOR_LVGL)
// LVGL projects don't have ShowPage action
void executeShowPageComponent(FlowState *flowState, unsigned componentIndex);
#endif
#if EEZ_OPTION_GUI
void executeShowMessageBoxComponent(FlowState *flowState, unsigned componentIndex);
void executeShowKeyboardComponent(FlowState *flowState, unsigned componentIndex);
void executeShowKeypadComponent(FlowState *flowState, unsigned componentIndex);
void executeSetPageDirectionComponent(FlowState *flowState, unsigned componentIndex);
void executeOverrideStyleComponent(FlowState *flowState, unsigned componentIndex);
#endif
void executeSelectLanguageComponent(FlowState *flowState, unsigned componentIndex);
void executeAnimateComponent(FlowState *flowState, unsigned componentIndex);
void executeSetColorThemeComponent(FlowState *flowState, unsigned componentIndex);
void executeNoopComponent(FlowState *flowState, unsigned componentIndex);
void executeOnEventComponent(FlowState *flowState, unsigned componentIndex);
void executeLVGLComponent(FlowState *flowState, unsigned componentIndex);
void executeLVGLUserWidgetComponent(FlowState *flowState, unsigned componentIndex);
void executeSortArrayComponent(FlowState *flowState, unsigned componentIndex);
void executeTestAndSetComponent(FlowState *flowState, unsigned componentIndex);

#if EEZ_OPTION_GUI
void executeUserWidgetWidgetComponent(FlowState *flowState, unsigned componentIndex);
void executeLineChartWidgetComponent(FlowState *flowState, unsigned componentIndex);
void executeRollerWidgetComponent(FlowState *flowState, unsigned componentIndex);
#endif

void executeMQTTInitComponent(FlowState *flowState, unsigned componentIndex);
void executeMQTTConnectComponent(FlowState *flowState, unsigned componentIndex);
void executeMQTTDisconnectComponent(FlowState *flowState, unsigned componentIndex);
void executeMQTTEventComponent(FlowState *flowState, unsigned componentIndex);
void executeMQTTSubscribeComponent(FlowState *flowState, unsigned componentIndex);
void executeMQTTUnsubscribeComponent(FlowState *flowState, unsigned componentIndex);
void executeMQTTPublishComponent(FlowState *flowState, unsigned componentIndex);

void executeLabelInComponent(FlowState *flowState, unsigned componentIndex);
void executeLabelOutComponent(FlowState *flowState, unsigned componentIndex);

void executeLVGLApiComponent(FlowState *flowState, unsigned componentIndex);

typedef void (*ExecuteComponentFunctionType)(FlowState *flowState, unsigned componentIndex);

static ExecuteComponentFunctionType g_executeComponentFunctions[] = {
	executeStartComponent,
	executeEndComponent,
	executeInputComponent,
	executeOutputComponent,
	executeWatchVariableComponent,
	executeEvalExprComponent,
	executeSetVariableComponent,
	executeSwitchComponent,
	executeCompareComponent,
	executeIsTrueComponent,
	executeConstantComponent,
	executeLogComponent,
	executeCallActionComponent,
	executeDelayComponent,
	executeErrorComponent,
	executeCatchErrorComponent,
	executeCounterComponent, // COMPONENT_TYPE_COUNTER_ACTION
	executeLoopComponent,
#if !defined(EEZ_FOR_LVGL)
	executeShowPageComponent,
#else
	nullptr,
#endif
	nullptr, // COMPONENT_TYPE_SCPI_ACTION
#if EEZ_OPTION_GUI
	executeShowMessageBoxComponent,
	executeShowKeyboardComponent,
	executeShowKeypadComponent,
#else
    nullptr,
    nullptr,
    nullptr,
#endif
	executeNoopComponent, // COMPONENT_TYPE_NOOP_ACTION
	nullptr, // COMPONENT_TYPE_COMMENT_ACTION
    executeSelectLanguageComponent, // COMPONENT_TYPE_SELECT_LANGUAGE_ACTION
#if EEZ_OPTION_GUI
    executeSetPageDirectionComponent, // COMPONENT_TYPE_SET_PAGE_DIRECTION_ACTION
#else
    nullptr,
#endif
    executeAnimateComponent, // COMPONENT_TYPE_ANIMATE_ACTION
    executeOnEventComponent, // COMPONENT_TYPE_ON_EVENT_ACTION,
    executeLVGLComponent, // COMPONENT_TYPE_LVGL_ACTION
#if EEZ_OPTION_GUI
    executeOverrideStyleComponent, // COMPONENT_TYPE_OVERRIDE_STYLE_ACTION
#else
    nullptr,
#endif
    executeSortArrayComponent, // COMPONENT_TYPE_SORT_ARRAY_ACTION
    executeLVGLUserWidgetComponent, // COMPONENT_TYPE_LVGL_USER_WIDGET_WIDGET,
    executeTestAndSetComponent, // COMPONENT_TYPE_TEST_AND_SET_ACTION,

    executeMQTTInitComponent, // COMPONENT_TYPE_MQTT_INIT_ACTION,
    executeMQTTConnectComponent, // COMPONENT_TYPE_MQTT_CONNECT_ACTION,
    executeMQTTDisconnectComponent, // COMPONENT_TYPE_MQTT_DISCONNECT_ACTION,
    executeMQTTEventComponent, // COMPONENT_TYPE_MQTT_EVENT_ACTION,
    executeMQTTSubscribeComponent, // COMPONENT_TYPE_MQTT_SUBSCRIBE_ACTION,
    executeMQTTUnsubscribeComponent, // COMPONENT_TYPE_MQTT_UNSUBSCRIBE_ACTION,
    executeMQTTPublishComponent, // COMPONENT_TYPE_MQTT_PUBLISH_ACTION,

    executeLabelInComponent, // COMPONENT_TYPE_LABEL_IN_ACTION
    executeLabelOutComponent, // COMPONENT_TYPE_LABEL_OUT_ACTION

    executeLVGLApiComponent, // COMPONENT_TYPE_LVGL_API_ACTION

    executeSetColorThemeComponent,  // COMPONENT_TYPE_SET_COLOR_THEME_ACTION
};

static const unsigned NUM_EXECUTE_COMPONENT_FUNCTIONS = sizeof(g_executeComponentFunctions) / sizeof(g_executeComponentFunctions[0]);

static_assert(
    NUM_EXECUTE_COMPONENT_FUNCTIONS == defs_v3::COMPONENT_TYPE_SET_COLOR_THEME_ACTION - defs_v3::COMPONENT_TYPE_START_ACTION + 1,
    "g_executeComponentFunctions must have an entry for each action component type"
);

// the execute function of an action component type, nullptr for a type the
// table doesn't have (assets from a newer Studio can have it)
static ExecuteComponentFunctionType getExecuteComponentFunction(unsigned componentType) {
    if (componentType >= defs_v3::COMPONENT_TYPE_START_ACTION) {
        unsigned index = componentType - defs_v3::COMPONENT_TYPE_START_ACTION;
        if (index < NUM_EXECUTE_COMPONENT_FUNCTIONS) {
            return g_executeComponentFunctions[index];
        }
    }
    return nullptr;
}

// a component type the table doesn't have is ignored
void registerComponent(ComponentTypes componentType, ExecuteComponentFunctionType executeComponentFunction) {
	if (componentType >= defs_v3::COMPONENT_TYPE_START_ACTION) {
		unsigned index = componentType - defs_v3::COMPONENT_TYPE_START_ACTION;
		if (index < NUM_EXECUTE_COMPONENT_FUNCTIONS) {
			g_executeComponentFunctions[index] = executeComponentFunction;
		}
	}
}

bool hasExecFunc(FlowState *flowState, unsigned componentIndex) {
	auto component = flowState->flow->components[componentIndex];

	if (component->type >= defs_v3::FIRST_DASHBOARD_ACTION_COMPONENT_TYPE) {
#if defined(EEZ_DASHBOARD_API)
        return true;
#else
        return false;
#endif // EEZ_DASHBOARD_API
    } else if (component->type >= defs_v3::COMPONENT_TYPE_START_ACTION) {
		return getExecuteComponentFunction(component->type) != nullptr;
	}
#if EEZ_OPTION_GUI
    else if (component->type < 1000) {
		if (component->type == defs_v3::COMPONENT_TYPE_USER_WIDGET_WIDGET) {
            return true;
        } else if (component->type == defs_v3::COMPONENT_TYPE_LINE_CHART_EMBEDDED_WIDGET) {
			return true;
		} else if (component->type == defs_v3::COMPONENT_TYPE_ROLLER_WIDGET) {
			return true;
		}
		return false;
	}
#endif
	return false;
}

void executeComponent(FlowState *flowState, unsigned componentIndex) {
	auto component = flowState->flow->components[componentIndex];

	if (component->type >= defs_v3::FIRST_DASHBOARD_ACTION_COMPONENT_TYPE) {
#if defined(EEZ_DASHBOARD_API)
        executeDashboardComponent(component->type, getFlowStateIndex(flowState), componentIndex);
#endif // EEZ_DASHBOARD_API
        return;
    } else if (component->type >= defs_v3::COMPONENT_TYPE_START_ACTION) {
		auto executeComponentFunction = getExecuteComponentFunction(component->type);
		if (executeComponentFunction != nullptr) {
			executeComponentFunction(flowState, componentIndex);
			return;
		}
	}
#if EEZ_OPTION_GUI
    else if (component->type < 1000) {
		if (component->type == defs_v3::COMPONENT_TYPE_USER_WIDGET_WIDGET) {
            executeUserWidgetWidgetComponent(flowState, componentIndex);
        } else if (component->type == defs_v3::COMPONENT_TYPE_LINE_CHART_EMBEDDED_WIDGET) {
			executeLineChartWidgetComponent(flowState, componentIndex);
		} else if (component->type == defs_v3::COMPONENT_TYPE_ROLLER_WIDGET) {
			executeRollerWidgetComponent(flowState, componentIndex);
		}
		return;
	}
#endif

	char errorMessage[100];
	snprintf(errorMessage, sizeof(errorMessage), "Unknown component at index = %d, type = %d\n", componentIndex, component->type);
	throwError(flowState, componentIndex, errorMessage);
}

} // namespace flow
} // namespace eez
