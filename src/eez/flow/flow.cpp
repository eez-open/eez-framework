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

#include <eez/core/util.h>

#include <eez/core/os.h>
#include <eez/core/alloc.h>

#include <eez/flow/flow.h>
#include <eez/flow/components.h>
#include <eez/flow/queue.h>
#include <eez/flow/flow_defs_v3.h>
#include <eez/flow/debugger.h>
#include <eez/flow/hooks.h>
#include <eez/flow/components/lvgl_user_widget.h>
#include <eez/flow/watch_list.h>
#include <eez/flow/expression.h>

#if EEZ_OPTION_GUI
#include <eez/gui/gui.h>
#include <eez/gui/keypad.h>
#include <eez/gui/widgets/input.h>
#include <eez/gui/widgets/containers/user_widget.h>
using namespace eez::gui;
#endif

#if defined(EEZ_DASHBOARD_API)
#include <eez/flow/dashboard_api.h>
#endif

namespace eez {
namespace flow {

#if defined(__EMSCRIPTEN__)
uint32_t g_wasmModuleId = 0;
#endif

#if !defined(EEZ_FLOW_TICK_MAX_DURATION_MS)
#define EEZ_FLOW_TICK_MAX_DURATION_MS 5
#endif
static const uint32_t FLOW_TICK_MAX_DURATION_MS = EEZ_FLOW_TICK_MAX_DURATION_MS;

static unsigned g_tick_max_duration_count = 0;

int g_selectedLanguage = 0;
const char *(*g_translateHook)(const char *textId) = nullptr;
FlowState *g_firstFlowState;
FlowState *g_lastFlowState;

static bool g_isStopping = false;
static bool g_isStopped = true;

// some flow states, at any level of the tree, are marked with deleteOnNextTick
static bool g_hasFlowStatesToDelete = false;

// The external assets whose flows run: start(assets) adds them, the end of
// their stop removes them. The flows change the global variables in the
// assets memory, the end of the stop puts their initial values back (the
// values the flows assigned are released before the assets can be freed).
struct StartedAssets {
    Assets *assets;
    // stop(assets) was called: their flow states are freed at the end of the
    // next tick, then the stop ends
    bool stopping;
    InitialValues *initialValues;
    StartedAssets *next;
};

static StartedAssets *g_firstStartedAssets;

static void doStop();
static void freeFlowStatesToDelete(FlowState *parentFlowState);
static void endStops();

////////////////////////////////////////////////////////////////////////////////

static StartedAssets *findStartedAssets(Assets *assets) {
    for (auto startedAssets = g_firstStartedAssets; startedAssets; startedAssets = startedAssets->next) {
        if (startedAssets->assets == assets) {
            return startedAssets;
        }
    }
    return nullptr;
}

// the flows of the assets run (not stopped, not stopping)
static bool isStarted(Assets *assets) {
    if (isFlowStopped() || g_isStopping) {
        return false;
    }
    if (!assets->external) {
        return true;
    }
    auto startedAssets = findStartedAssets(assets);
    return startedAssets && !startedAssets->stopping;
}

// the global variables get their initial values back, the assets are not
// started any more
static void endStop(StartedAssets *startedAssets) {
    restoreInitialValues(startedAssets->initialValues);
    free(startedAssets->initialValues);

    StartedAssets **link = &g_firstStartedAssets;
    while (*link != startedAssets) {
        link = &(*link)->next;
    }
    *link = startedAssets->next;
    free(startedAssets);
}

// ends the stops of the external assets whose flow states were freed
static void endStops() {
    for (auto startedAssets = g_firstStartedAssets; startedAssets; ) {
        auto next = startedAssets->next;
        if (startedAssets->stopping) {
            endStop(startedAssets);
        }
        startedAssets = next;
    }
}

// A start of external assets that run changes nothing. Their global variables
// have the initial values: the values at the first start, put back at the end
// of a stop (or at a restart before the stop ends).
unsigned start(Assets *assets) {
	auto flowDefinition = static_cast<FlowDefinition *>(assets->flowDefinition);
	if (!flowDefinition || flowDefinition->flows.count == 0) {
		return 0;
	}

    if (assets->external) {
        auto startedAssets = findStartedAssets(assets);
        if (startedAssets) {
            if (startedAssets->stopping) {
                // a restart before the stop ended: the flow states of the
                // stop are freed in the next tick (they are marked stopped),
                // new ones are created
                restoreInitialValues(startedAssets->initialValues);
                startedAssets->stopping = false;
            }
        } else {
            startedAssets = (StartedAssets *)alloc(sizeof(StartedAssets), 0x2f6b81d4);
            if (!startedAssets) {
                return 0;
            }
            startedAssets->assets = assets;
            startedAssets->stopping = false;
            startedAssets->initialValues = saveInitialValues(assets);
            startedAssets->next = g_firstStartedAssets;
            g_firstStartedAssets = startedAssets;
        }
    } else {
        // only the main assets start the engine: starting external assets
        // doesn't cancel a stop, and while the engine is stopped their flows
        // don't run
        g_isStopped = false;
        g_isStopping = false;

        initGlobalVariables(assets);

	    queueReset();
        watchListReset();
    }

    scpiComponentInitHook();

	onStarted(assets);

    return 1;
}

void tick() {
	if (isFlowStopped()) {
		return;
	}

    if (g_isStopping) {
        doStop();
        return;
    }

	uint32_t startTickCount = millis();

    visitWatchList();

    auto queueSizeAtTickStart = getQueueSize();

    for (size_t i = 0; i < queueSizeAtTickStart || g_numNonContinuousTaskInQueue > 0; i++) {
		FlowState *flowState;
		unsigned componentIndex;
        bool continuousTask;
		if (!peekNextTaskFromQueue(flowState, componentIndex, continuousTask)) {
			break;
		}

        if (!flowState) {
            removeNextTaskFromQueue();
            continue;
        }

		if (!continuousTask && !canExecuteStep(flowState, componentIndex)) {
			break;
		}

		removeNextTaskFromQueue();

        flowState->executingComponentIndex = componentIndex;

        if (flowState->error) {
            deallocateComponentExecutionState(flowState, componentIndex);
        } else {
            if (continuousTask) {
                if (i < queueSizeAtTickStart) {
                    executeComponent(flowState, componentIndex);
                } else {
                    addToQueue(flowState, componentIndex, -1, -1, -1, true);
                }
            } else {
                executeComponent(flowState, componentIndex);
            }
        }

        if (isFlowStopped() || g_isStopping) {
            break;
        }

        resetSequenceInputs(flowState);

        if (canFreeFlowState(flowState)) {
            freeFlowState(flowState);
        }

        // the time budget of the tick is checked after every task
        if (millis() - startTickCount >= FLOW_TICK_MAX_DURATION_MS) {
            g_tick_max_duration_count++;
            break;
        }
	}

	finishToDebuggerMessageHook();

    // delete flow states marked with deleteOnNextTick
    if (g_hasFlowStatesToDelete) {
        g_hasFlowStatesToDelete = false;
        freeFlowStatesToDelete(nullptr);
    }

    endStops();
}

// Frees the flow states marked with deleteOnNextTick among the children of the
// flow state (the top level flow states if nullptr) and below them. A user
// widget layout is also removed from the layouts its user widget keeps.
static void freeFlowStatesToDelete(FlowState *parentFlowState) {
    auto flowState = parentFlowState ? parentFlowState->firstChild : g_firstFlowState;
    while (flowState) {
        if (flowState->deleteOnNextTick) {
            flowState->deleteOnNextTick = false;
            freeFlowState(flowState);
            // start again from the first child, freeing a flow state can
            // change the list
            flowState = parentFlowState ? parentFlowState->firstChild : g_firstFlowState;
        } else {
            freeFlowStatesToDelete(flowState);
            flowState = flowState->nextSibling;
        }
    }
}

// The flow state and its children execute nothing more and are freed at the
// end of the next tick.
static void markFlowStateStopped(FlowState *flowState) {
    flowState->error = true;
    flowState->stopped = true;
    flowState->deleteOnNextTick = true;
    for (FlowState *child = flowState->firstChild; child; child = child->nextSibling) {
        markFlowStateStopped(child);
    }
}

// Marks the flow states of the assets stopped, at any level of the tree (e.g.
// an external layout in a main page, also the layouts a user widget keeps for
// later). Returns false if there are none.
static bool markFlowStatesStopped(FlowState *firstFlowState, Assets *assets) {
    bool marked = false;
    for (FlowState *flowState = firstFlowState; flowState; flowState = flowState->nextSibling) {
        if (flowState->assets == assets) {
            markFlowStateStopped(flowState);
            g_hasFlowStatesToDelete = true;
            marked = true;
        } else if (markFlowStatesStopped(flowState->firstChild, assets)) {
            marked = true;
        }
    }
    return marked;
}

void stop() {
    stop(g_mainAssets);
}

void stop(Assets* assets) {
    if (!assets) {
        return;
    }

    if (assets->external) {
        bool hasFlowStates = markFlowStatesStopped(g_firstFlowState, assets);
        auto startedAssets = findStartedAssets(assets);
        if (startedAssets) {
            if (hasFlowStates) {
                startedAssets->stopping = true;
            } else {
                // the host can free the assets now
                endStop(startedAssets);
            }
        }
    } else {
        g_isStopping = true;
    }
}

void doStop() {
    onStopped();
    finishToDebuggerMessageHook();
    g_debuggerIsConnected = false;

    freeAllChildrenFlowStates(nullptr);
    g_firstFlowState = nullptr;
    g_lastFlowState = nullptr;
    g_hasFlowStatesToDelete = false;

    g_isStopped = true;

	queueReset();
    watchListReset();

    // the flows of all the external assets are stopped
    while (g_firstStartedAssets) {
        endStop(g_firstStartedAssets);
    }
}

bool isFlowStopped() {
    return g_isStopped;
}

unsigned getTickMaxDurationCounter() {
    return g_tick_max_duration_count;
}

#if EEZ_OPTION_GUI

FlowState *getPageFlowState(Assets *assets, int16_t pageIndex, const WidgetCursor &widgetCursor) {
	if (!assets->flowDefinition) {
		return nullptr;
	}

	if (!isStarted(assets)) {
		return nullptr;
	}

	if (widgetCursor.widget && widgetCursor.widget->type == WIDGET_TYPE_USER_WIDGET && widgetCursor.flowState) {
		auto userWidgetWidget = (UserWidgetWidget *)widgetCursor.widget;
		auto flowState = widgetCursor.flowState;
		auto userWidgetWidgetComponentIndex = userWidgetWidget->componentIndex;

		return getUserWidgetFlowState(widgetCursor.assets, flowState, userWidgetWidgetComponentIndex, pageIndex);
	} else {
        if (pageIndex >= 0 && pageIndex < (int16_t)assets->pages.count) {
		    auto page = assets->pages[pageIndex];
		    if (!(page->flags & PAGE_IS_USED_AS_USER_WIDGET)) {
                FlowState *flowState;
                for (flowState = g_firstFlowState; flowState; flowState = flowState->nextSibling) {
                    if (flowState->assets == assets && flowState->flowIndex == pageIndex && !flowState->stopped) {
                        break;
                    }
                }

                if (flowState) {
                    flowState->deleteOnNextTick = false;
			    } else {
				    flowState = initPageFlowState(assets, pageIndex, nullptr, 0);
                }

			    return flowState;
		    }
        }
	}

	return nullptr;
}

#else

FlowState *getPageFlowState(Assets *assets, int16_t pageIndex) {
	if (!assets->flowDefinition) {
		return nullptr;
	}

	if (!isStarted(assets)) {
		return nullptr;
	}

    FlowState *flowState;
    for (flowState = g_firstFlowState; flowState; flowState = flowState->nextSibling) {
        if (flowState->assets == assets && flowState->flowIndex == pageIndex && !flowState->stopped) {
            break;
        }
    }

    if (flowState) {
        flowState->deleteOnNextTick = false;
    } else {
        flowState = initPageFlowState(assets, pageIndex, nullptr, 0);
    }

    return flowState;
}

#endif // EEZ_OPTION_GUI

int getPageIndex(FlowState *flowState) {
	return flowState->flowIndex;
}

int getPageIndexIncludeParents(FlowState *flowState) {
    if (flowState->parentFlowState) {
        return getPageIndexIncludeParents(flowState->parentFlowState);
    }
	return flowState->flowIndex;
}

void deletePageFlowState(Assets *assets, int16_t pageIndex) {
    for (FlowState *flowState = g_firstFlowState; flowState; flowState = flowState->nextSibling) {
        if (flowState->assets == assets && flowState->flowIndex == pageIndex && !flowState->stopped) {
            flowState->deleteOnNextTick = true;
            g_hasFlowStatesToDelete = true;
            return;
        }
    }
}

Value getGlobalVariable(uint32_t globalVariableIndex) {
    return getGlobalVariable(g_mainAssets, globalVariableIndex);
}

Value getGlobalVariable(Assets *assets, uint32_t globalVariableIndex) {
    if (globalVariableIndex < assets->flowDefinition->globalVariables.count) {
        return g_globalVariables && !assets->external ? g_globalVariables->values[globalVariableIndex] : *assets->flowDefinition->globalVariables[globalVariableIndex];
    }
    return Value();
}

void setGlobalVariable(uint32_t globalVariableIndex, const Value &value) {
    setGlobalVariable(g_mainAssets, globalVariableIndex, value);
}

void setGlobalVariable(Assets *assets, uint32_t globalVariableIndex, const Value &value) {
    if (globalVariableIndex < assets->flowDefinition->globalVariables.count) {
        if (g_globalVariables && !assets->external) {
            g_globalVariables->values[globalVariableIndex] = value;
        } else {
            *assets->flowDefinition->globalVariables[globalVariableIndex] = value;
        }
    }
}

// Outside a native action these do nothing (undefined, nullptr). Called by a
// native action without a CallAction (a widget event handler), the user
// properties are a flow error.

Value getUserProperty(unsigned propertyIndex) {
    Value value;
    if (g_executeActionFlowState) {
        evalProperty(g_executeActionFlowState, g_executeActionComponentIndex, propertyIndex, value, FlowError::PropertyNum("CallAction", propertyIndex));
    }
    return value;
}

void setUserProperty(unsigned propertyIndex, const Value &value) {
    if (!g_executeActionFlowState) {
        return;
    }
    Value dstValue;
    if (!evalAssignableProperty(g_executeActionFlowState, g_executeActionComponentIndex, propertyIndex, dstValue, FlowError::PropertyInArray("CallAction", "Assignable property", propertyIndex))) {
        return;
    }
    assignValue(g_executeActionFlowState, g_executeActionComponentIndex, dstValue, value);
}

// signal to the flow engine that async action has been started
AsyncAction *beginAsyncExecution() {
    if (!g_executeActionFlowState) {
        return nullptr;
    }
    // without a CallAction there is no component that waits for the end
    if ((int)g_executeActionComponentIndex != -1) {
        startAsyncExecution(g_executeActionFlowState, g_executeActionComponentIndex);
    }
    AsyncAction *asyncAction = (AsyncAction *) alloc(sizeof(AsyncAction), 0xcb44f51e);
    asyncAction->flowState = g_executeActionFlowState;
    asyncAction->componentIndex = g_executeActionComponentIndex;
    asyncAction->flowStateId = g_executeActionFlowState->flowStateId;
    return asyncAction;
}

// the flow state of the async action, nullptr if it was freed
static FlowState *getAsyncActionFlowState(AsyncAction *asyncAction) {
    return asyncAction ? getFlowStateById(asyncAction->flowStateId) : nullptr;
}

// signal to the flow engine that async action has been ended
void endAsyncExecution(AsyncAction *asyncAction) {
    if (!asyncAction) {
        return;
    }
    auto flowState = getAsyncActionFlowState(asyncAction);
    if (flowState && (int)asyncAction->componentIndex != -1) {
        endAsyncExecution(flowState, asyncAction->componentIndex);
        propagateValueThroughSeqout(flowState, asyncAction->componentIndex);
    }
    eez::free(asyncAction);
}

Value getUserPropertyAsync(AsyncAction *asyncAction, unsigned propertyIndex) {
    Value value;
    auto flowState = getAsyncActionFlowState(asyncAction);
    if (flowState) {
        evalProperty(flowState, asyncAction->componentIndex, propertyIndex, value, FlowError::PropertyNum("CallAction", propertyIndex));
    }
    return value;
}

void setUserPropertyAsync(AsyncAction *asyncAction, unsigned propertyIndex, const Value &value) {
    auto flowState = getAsyncActionFlowState(asyncAction);
    if (!flowState) {
        return;
    }
    Value dstValue;
    if (!evalAssignableProperty(flowState, asyncAction->componentIndex, propertyIndex, dstValue, FlowError::PropertyInArray("CallAction", "Assignable property", propertyIndex))) {
        return;
    }
    assignValue(flowState, asyncAction->componentIndex, dstValue, value);
}

#if EEZ_OPTION_GUI
void executeFlowAction(const WidgetCursor &widgetCursor, int16_t actionId, void *param) {
	if (isFlowStopped()) {
		return;
	}

	auto flowState = widgetCursor.flowState;
    if (!flowState || flowState->error) {
        return;
    }

	actionId = -actionId - 1;

	auto flow = flowState->flow;

	if (actionId >= 0 && actionId < (int16_t)flow->widgetActions.count) {
		auto componentOutput = flow->widgetActions[actionId];
		// componentIndex is -1 if the widget event handler is an action: the
		// action flow gets the event as the input value (Input component)
		if (componentOutput->componentOutputIndex != -1) {
            if (widgetCursor.widget->type == WIDGET_TYPE_DROP_DOWN_LIST) {
                auto params = Value::makeArrayRef(defs_v3::SYSTEM_STRUCTURE_DROP_DOWN_LIST_CHANGE_EVENT_NUM_FIELDS, defs_v3::SYSTEM_STRUCTURE_DROP_DOWN_LIST_CHANGE_EVENT, 0x53e3b30b);
                auto indexes = Value::makeArrayRef(MAX_ITERATORS, defs_v3::ARRAY_TYPE_INTEGER, 0xb1f68ef8);
                if (!params.getArray() || !indexes.getArray()) {
                    throwError(flowState, componentOutput->componentIndex, FlowError::Plain("Out of memory"));
                    return;
                }

                // index
                ((ArrayValueRef *)params.refValue)->arrayValue.values[defs_v3::SYSTEM_STRUCTURE_DROP_DOWN_LIST_CHANGE_EVENT_FIELD_INDEX] = widgetCursor.iterators[0];

                // indexes
                for (size_t i = 0; i < MAX_ITERATORS; i++) {
                    ((ArrayValueRef *)indexes.refValue)->arrayValue.values[i] = (int)widgetCursor.iterators[i];
                }
                ((ArrayValueRef *)params.refValue)->arrayValue.values[defs_v3::SYSTEM_STRUCTURE_DROP_DOWN_LIST_CHANGE_EVENT_FIELD_INDEXES] = indexes;

                // selectedIndex: the param of the drop-down list, without it
                // the data of the widget, which the list sets before the action
                ((ArrayValueRef *)params.refValue)->arrayValue.values[defs_v3::SYSTEM_STRUCTURE_DROP_DOWN_LIST_CHANGE_EVENT_FIELD_SELECTED_INDEX] =
                    param ? Value(*((int *)param), VALUE_TYPE_INT32) : Value(get(widgetCursor, widgetCursor.widget->data).toInt32(), VALUE_TYPE_INT32);

                propagateValue(flowState, componentOutput->componentIndex, componentOutput->componentOutputIndex, params);
            } else {
                auto params = Value::makeArrayRef(defs_v3::SYSTEM_STRUCTURE_CLICK_EVENT_NUM_FIELDS, defs_v3::SYSTEM_STRUCTURE_CLICK_EVENT, 0x285940bb);
                auto indexes = Value::makeArrayRef(MAX_ITERATORS, defs_v3::ARRAY_TYPE_INTEGER, 0xb1f68ef8);
                if (!params.getArray() || !indexes.getArray()) {
                    throwError(flowState, componentOutput->componentIndex, FlowError::Plain("Out of memory"));
                    return;
                }

                // index
                ((ArrayValueRef *)params.refValue)->arrayValue.values[defs_v3::SYSTEM_STRUCTURE_CLICK_EVENT_FIELD_INDEX] = widgetCursor.iterators[0];

                // indexes
                for (size_t i = 0; i < MAX_ITERATORS; i++) {
                    ((ArrayValueRef *)indexes.refValue)->arrayValue.values[i] = (int)widgetCursor.iterators[i];
                }
                ((ArrayValueRef *)params.refValue)->arrayValue.values[defs_v3::SYSTEM_STRUCTURE_CLICK_EVENT_FIELD_INDEXES] = indexes;

                propagateValue(flowState, componentOutput->componentIndex, componentOutput->componentOutputIndex, params);
            }
		}
	}

	for (int i = 0; i < 3; i++) {
		tick();
	}
}

// Array of numbers as the float list (e.g. for the ListGraph widget). The
// buffers are used round robin, so up to NUM_FLOAT_LIST_BUFFERS lists can be
// used at the same time.
#ifndef EEZ_FLOW_FLOAT_LIST_MAX_LENGTH
#define EEZ_FLOW_FLOAT_LIST_MAX_LENGTH 256
#endif
static const int NUM_FLOAT_LIST_BUFFERS = 4;

static float *getArrayAsFloatList(const Value &arrayValue) {
    static float *g_floatListBuffers[NUM_FLOAT_LIST_BUFFERS];
    static int g_nextFloatListBuffer;

    auto &buffer = g_floatListBuffers[g_nextFloatListBuffer];
    g_nextFloatListBuffer = (g_nextFloatListBuffer + 1) % NUM_FLOAT_LIST_BUFFERS;
    if (!buffer) {
        buffer = (float *)alloc(EEZ_FLOW_FLOAT_LIST_MAX_LENGTH * sizeof(float), 0x7c1d2e5a);
        if (!buffer) {
            return nullptr;
        }
    }

    if (arrayValue.isArray()) {
        auto array = arrayValue.getArray();
        for (uint32_t i = 0; i < array->arraySize && i < EEZ_FLOW_FLOAT_LIST_MAX_LENGTH; i++) {
            buffer[i] = array->values[i].toFloat();
        }
    }

    return buffer;
}

// Scale of an array of numbers: from 0 (or the min. value if negative) to the
// max. value
static float getArrayMinMax(const Value &arrayValue, bool max) {
    auto array = arrayValue.getArray();
    float minValue = 0;
    float maxValue = 0;
    for (uint32_t i = 0; i < array->arraySize; i++) {
        float value = array->values[i].toFloat();
        if (value < minValue) {
            minValue = value;
        }
        if (value > maxValue) {
            maxValue = value;
        }
    }
    if (maxValue <= minValue) {
        maxValue = minValue + 1.0f;
    }
    return max ? maxValue : minValue;
}

static bool isScrollbarState(const Value &arrayValue) {
    if (arrayValue.isArray()) {
        return arrayValue.getArray()->arrayType == defs_v3::SYSTEM_STRUCTURE_SCROLLBAR_STATE;
    }
    if (arrayValue.isDynamicArray()) {
        return arrayValue.getDynamicArray()->arrayType == defs_v3::SYSTEM_STRUCTURE_SCROLLBAR_STATE;
    }
    return false;
}

static Value getScrollbarStateField(const Value &arrayValue, uint32_t field) {
    if (arrayValue.isArray()) {
        return arrayValue.getArray()->values[field];
    }
    return arrayValue.getDynamicArray()->getElement(field);
}

void dataOperation(int16_t dataId, DataOperationEnum operation, const WidgetCursor &widgetCursor, Value &value) {
	if (isFlowStopped()) {
		return;
	}

	auto flowState = widgetCursor.flowState;
    if (!flowState) {
        return;
    }

	auto flowDataId = -dataId - 1;

	auto flow = flowState->flow;

	if (flowDataId >= 0 && flowDataId < (int16_t)flow->widgetDataItems.count) {
		WidgetDataItem *widgetDataItem = flow->widgetDataItems[flowDataId];
		auto component = flow->components[widgetDataItem->componentIndex];

		// The data of a widget that is an own native variable of its external
		// assets (a BB3+ Script with flow): the operations other than get and
		// set (min, max, unit, label, ...) go to the variable, as for the
		// widget of assets without flow. Get and set already reach it
		// through the expression.
		if (
			operation != DATA_OPERATION_GET && operation != DATA_OPERATION_SET &&
			flowState->assets->external && dataId == widgetCursor.widget->data &&
			component->type != WIDGET_TYPE_INPUT
		) {
			int16_t nativeVariableId = getNativeVariableId(widgetCursor);
			if (nativeVariableId < 0) {
				WidgetCursor nativeWidgetCursor = widgetCursor;
				nativeWidgetCursor.assets = flowState->assets;
				nativeWidgetCursor.flowState = nullptr;
				DATA_OPERATION_FUNCTION(nativeVariableId, operation, nativeWidgetCursor, value);
				return;
			}
		}

		if (operation == DATA_OPERATION_GET) {
			getValue(flowDataId, operation, widgetCursor, value);
			if (component->type == WIDGET_TYPE_INPUT && dataId == widgetCursor.widget->data) {
				value = getInputWidgetData(widgetCursor, value);
			}
		} else if (operation == DATA_OPERATION_COUNT) {
			Value arrayValue;
			getValue(flowDataId, operation, widgetCursor, arrayValue);
			if (isScrollbarState(arrayValue)) {
                value = getScrollbarStateField(arrayValue, defs_v3::SYSTEM_STRUCTURE_SCROLLBAR_STATE_FIELD_NUM_ITEMS);
			} else if (arrayValue.isArray()) {
				value = arrayValue.getArray()->arraySize;
			} else if (arrayValue.isDynamicArray()) {
                value = arrayValue.getDynamicArray()->arraySize;
			} else {
                value = arrayValue;
            }
		} else if (operation == DATA_OPERATION_GET_NAME) {
			if (component->type == WIDGET_TYPE_INPUT) {
				value = getInputWidgetInfo(widgetCursor);
			}
		} else if (operation == DATA_OPERATION_GET_MIN) {
			if (component->type == WIDGET_TYPE_INPUT) {
				value = getInputWidgetMin(widgetCursor);
			} else {
				Value arrayValue;
				getValue(flowDataId, operation, widgetCursor, arrayValue);
				if (arrayValue.isArray()) {
					value = Value(getArrayMinMax(arrayValue, false), VALUE_TYPE_FLOAT);
				}
			}
		} else if (operation == DATA_OPERATION_GET_MAX) {
			if (component->type == WIDGET_TYPE_INPUT) {
				value = getInputWidgetMax(widgetCursor);
			} else {
				Value arrayValue;
				getValue(flowDataId, operation, widgetCursor, arrayValue);
				if (arrayValue.isArray()) {
					value = Value(getArrayMinMax(arrayValue, true), VALUE_TYPE_FLOAT);
				}
			}
		} else if (operation == DATA_OPERATION_GET_FLOAT_LIST_LENGTH) {
			// not more than the float list holds
			Value arrayValue;
			getValue(flowDataId, operation, widgetCursor, arrayValue);
			uint32_t length = arrayValue.isArray() ? arrayValue.getArray()->arraySize : 0;
			value = (int)(length < EEZ_FLOW_FLOAT_LIST_MAX_LENGTH ? length : EEZ_FLOW_FLOAT_LIST_MAX_LENGTH);
		} else if (operation == DATA_OPERATION_GET_FLOAT_LIST) {
			Value arrayValue;
			getValue(flowDataId, operation, widgetCursor, arrayValue);
			value = Value(getArrayAsFloatList(arrayValue), VALUE_TYPE_POINTER);
		} else if (operation == DATA_OPERATION_GET_PRECISION) {
			if (component->type == WIDGET_TYPE_INPUT) {
				value = getInputWidgetPrecision(widgetCursor);
			}
		} else if (operation == DATA_OPERATION_GET_UNIT) {
			if (component->type == WIDGET_TYPE_INPUT) {
				value = getBaseUnit(getInputWidgetUnit(widgetCursor));
			}
		} else if (operation == DATA_OPERATION_SET) {
			if (component->type == WIDGET_TYPE_INPUT) {
				auto inputWidget = (InputWidget *)widgetCursor.widget;
				if (inputWidget->flags & INPUT_WIDGET_TYPE_NUMBER) {
					if (value.isInt32()) {
						setValue(flowDataId, widgetCursor, value);
					} else {
						Value precisionValue = getInputWidgetPrecision(widgetCursor);
						float precision = precisionValue.toFloat();
						float valueFloat = value.toFloat();
						Unit unit = getInputWidgetUnit(widgetCursor);
						setValue(flowDataId, widgetCursor, Value(roundPrec(valueFloat, precision) / getUnitFactor(unit), VALUE_TYPE_FLOAT));
					}
				} else {
					setValue(flowDataId, widgetCursor, value);
				}

				executeFlowAction(widgetCursor, inputWidget->action, nullptr);
			} else {
				setValue(flowDataId, widgetCursor, value);
			}
		} else if (operation == DATA_OPERATION_YT_DATA_GET_SIZE) {
            Value arrayValue;
            getValue(flowDataId, operation, widgetCursor, arrayValue);
            if (isScrollbarState(arrayValue)) {
                value = getScrollbarStateField(arrayValue, defs_v3::SYSTEM_STRUCTURE_SCROLLBAR_STATE_FIELD_NUM_ITEMS).toInt32();
            } else {
                // not supported, value stays undefined
                value = Value();
            }
        } else if (operation == DATA_OPERATION_YT_DATA_GET_PAGE_SIZE) {
            Value arrayValue;
            getValue(flowDataId, operation, widgetCursor, arrayValue);
            if (isScrollbarState(arrayValue)) {
                value = getScrollbarStateField(arrayValue, defs_v3::SYSTEM_STRUCTURE_SCROLLBAR_STATE_FIELD_ITEMS_PER_PAGE).toInt32();
            } else {
                value = 0;
            }
        } else if (operation == DATA_OPERATION_YT_DATA_GET_POSITION_INCREMENT) {
            Value arrayValue;
            getValue(flowDataId, operation, widgetCursor, arrayValue);
            if (isScrollbarState(arrayValue)) {
                value = getScrollbarStateField(arrayValue, defs_v3::SYSTEM_STRUCTURE_SCROLLBAR_STATE_FIELD_POSITION_INCREMENT).toInt32();
            } else {
                value = 0;
            }
        } else if (operation == DATA_OPERATION_YT_DATA_GET_POSITION) {
            Value arrayValue;
            getValue(flowDataId, operation, widgetCursor, arrayValue);
            if (isScrollbarState(arrayValue)) {
                value = getScrollbarStateField(arrayValue, defs_v3::SYSTEM_STRUCTURE_SCROLLBAR_STATE_FIELD_POSITION).toInt32();
            } else {
                value = 0;
            }
        } else if (operation == DATA_OPERATION_YT_DATA_SET_POSITION) {
            Value arrayValue;
            getValue(flowDataId, operation, widgetCursor, arrayValue);
            if (isScrollbarState(arrayValue)) {
                auto newPosition = value.getInt();
                auto numItems = getScrollbarStateField(arrayValue, defs_v3::SYSTEM_STRUCTURE_SCROLLBAR_STATE_FIELD_NUM_ITEMS).getInt();
                auto itemsPerPage = getScrollbarStateField(arrayValue, defs_v3::SYSTEM_STRUCTURE_SCROLLBAR_STATE_FIELD_ITEMS_PER_PAGE).getInt();
                if (newPosition > numItems - itemsPerPage) {
                    newPosition = numItems - itemsPerPage;
                }
                if (newPosition < 0) {
                    newPosition = 0;
                }
                if (arrayValue.isArray()) {
                    auto array = arrayValue.getArray();
                    array->values[defs_v3::SYSTEM_STRUCTURE_SCROLLBAR_STATE_FIELD_POSITION] = newPosition;
                    onValueChanged(&array->values[defs_v3::SYSTEM_STRUCTURE_SCROLLBAR_STATE_FIELD_POSITION]);
                } else {
                    auto dynamicArray = arrayValue.getDynamicArray();
                    if (dynamicArray->setElement) {
                        dynamicArray->setElement(defs_v3::SYSTEM_STRUCTURE_SCROLLBAR_STATE_FIELD_POSITION, Value(newPosition, VALUE_TYPE_INT32));
                    }
                }
            } else {
                value = 0;
            }
        } else if (operation == DATA_OPERATION_GET_TEXT_REFRESH_RATE) {
            getValue(flowDataId, operation, widgetCursor, value);
        } else if (operation == DATA_OPERATION_GET_BITMAP_IMAGE) {
            getValue(flowDataId, operation, widgetCursor, value);
        } else if (operation == DATA_OPERATION_GET_OVERLAY_DATA) {
            getValue(flowDataId, operation, widgetCursor, value);
        }
#if OPTION_KEYPAD
		else if (operation == DATA_OPERATION_GET_TEXT_CURSOR_POSITION) {
            // only the Input widget has the text cursor, the value of the
            // other widgets (e.g. a number in DisplayData) is not the cursor
            // position
            if (component->type == WIDGET_TYPE_INPUT) {
                getValue(flowDataId, operation, widgetCursor, value);
            }
		}
#endif
#if EEZ_OPTION_GUI
		else if (operation == DATA_OPERATION_GET_CANVAS_REFRESH_STATE) {
            getValue(flowDataId, operation, widgetCursor, value);
		}
#endif

	} else {
		// TODO this shouldn't happen
		value = Value();
	}
}

#endif // EEZ_OPTION_GUI

void onArrayValueFree(ArrayValue *arrayValue) {
#if defined(EEZ_DASHBOARD_API)
    if (g_dashboardValueFree) {
        return;
    }
#endif

    if (arrayValue->arrayType == defs_v3::OBJECT_TYPE_MQTT_CONNECTION) {
        onFreeMQTTConnection(arrayValue);
    }

#if defined(EEZ_DASHBOARD_API)
    const uint32_t CATEGORY_SHIFT = 13;
    const uint32_t CATEGORY_MASK = 0x7;
    const uint32_t CATEGORY_OBJECT = 5;

    if (((arrayValue->arrayType >> CATEGORY_SHIFT) & CATEGORY_MASK) == CATEGORY_OBJECT) {
        // call only for object types
        eez::flow::onObjectArrayValueFree(arrayValue);
    }
#endif
}

} // namespace flow
} // namespace eez
