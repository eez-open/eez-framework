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

#include <eez/flow/private.h>
#include <eez/flow/operations.h>

#if EEZ_OPTION_GUI
#include <eez/gui/gui.h>
using namespace eez::gui;
#endif

namespace eez {
namespace flow {

EvalStack g_stack;

// Removes what an evaluation left on the stack above sp (e.g. the operands of an
// operation that stopped at an error), so the next evaluation starts clean.
static void restoreStack(size_t sp) {
    while (g_stack.sp > sp) {
        g_stack.stack[--g_stack.sp] = Value();
    }
}

// An instruction that refers to something the assets don't have (damaged
// assets): its value is an error, so the evaluation fails.
static void pushInvalidInstructionError() {
    g_stack.push(Value::makeError());
    g_stack.setErrorMessage("Invalid instruction in expression");
}

// baseSp: the stack pointer at the start of the evaluation
static void evalExpression(FlowState *flowState, const uint8_t *instructions, int *numInstructionBytes, size_t baseSp) {
	auto flowDefinition = static_cast<FlowDefinition*>(flowState->assets->flowDefinition);
	auto flow = flowState->flow;

	int i = 0;
	while (true) {
		uint16_t instruction = instructions[i] + (instructions[i + 1] << 8);
		auto instructionType = instruction & EXPR_EVAL_INSTRUCTION_TYPE_MASK;
		auto instructionArg = instruction & EXPR_EVAL_INSTRUCTION_PARAM_MASK;
		if (instructionType == EXPR_EVAL_INSTRUCTION_TYPE_PUSH_CONSTANT) {
            if ((uint32_t)instructionArg < flowDefinition->constants.count) {
			    g_stack.push(*flowDefinition->constants[instructionArg]);
            } else {
                pushInvalidInstructionError();
            }
		} else if (instructionType == EXPR_EVAL_INSTRUCTION_TYPE_PUSH_INPUT) {
            if ((uint32_t)instructionArg < flow->componentInputs.count) {
			    g_stack.push(flowState->values[instructionArg]);
            } else {
                pushInvalidInstructionError();
            }
		} else if (instructionType == EXPR_EVAL_INSTRUCTION_TYPE_PUSH_LOCAL_VAR) {
            if ((uint32_t)instructionArg < flow->localVariables.count) {
			    g_stack.push(&flowState->values[flow->componentInputs.count + instructionArg]);
            } else {
                pushInvalidInstructionError();
            }
		} else if (instructionType == EXPR_EVAL_INSTRUCTION_TYPE_PUSH_GLOBAL_VAR) {
			if ((uint32_t)instructionArg < flowDefinition->globalVariables.count) {
                if (g_globalVariables && !flowState->assets->external) {
				    g_stack.push(g_globalVariables->values + instructionArg);
                } else {
                    g_stack.push(flowDefinition->globalVariables[instructionArg]);
                }
			} else {
				// native variable
				uint32_t nativeIndex = instructionArg - flowDefinition->globalVariables.count;
				// External assets with a master project have their own
				// native variables after the flow variables in variableNames,
				// then come the variables of the master project (the main
				// assets). An own one gets the data id of the widgets of the
				// assets without flow: -(index in variableNames + 1).
				uint32_t numOwnNativeVariables = 0;
				if (flowState->assets->external && flowState->assets->variableNames.count > flowDefinition->globalVariables.count) {
					numOwnNativeVariables = flowState->assets->variableNames.count - flowDefinition->globalVariables.count;
				}
				if (nativeIndex < numOwnNativeVariables) {
					g_stack.push(Value(-(int)(flowDefinition->globalVariables.count + nativeIndex + 1), VALUE_TYPE_NATIVE_VARIABLE));
				} else {
					g_stack.push(Value((int)(nativeIndex - numOwnNativeVariables + 1), VALUE_TYPE_NATIVE_VARIABLE));
				}
			}
		} else if (instructionType == EXPR_EVAL_INSTRUCTION_TYPE_PUSH_OUTPUT) {
            if (
                g_stack.componentIndex >= 0 && g_stack.componentIndex < (int)flow->components.count &&
                (uint32_t)instructionArg < flow->components[g_stack.componentIndex]->outputs.count
            ) {
			    g_stack.push(Value((uint16_t)instructionArg, VALUE_TYPE_FLOW_OUTPUT));
            } else {
                pushInvalidInstructionError();
            }
		} else if (instructionType == EXPR_EVAL_INSTRUCTION_ARRAY_ELEMENT) {
			auto elementIndexValue = g_stack.pop().getValue();
			auto arrayValue = g_stack.pop().getValue();

            if (arrayValue.getType() == VALUE_TYPE_UNDEFINED || arrayValue.getType() == VALUE_TYPE_NULL) {
                g_stack.push(Value(0, VALUE_TYPE_UNDEFINED));
            } else {
                if (arrayValue.isArray()) {
                    auto array = arrayValue.getArray();

                    int err;
                    auto elementIndex = elementIndexValue.toInt32(&err);
                    if (!err) {
                        if (elementIndex >= 0 && elementIndex < (int)array->arraySize) {
                            g_stack.push(Value::makeArrayElementRef(arrayValue, elementIndex, 0x132e0e2f));
                        } else {
                            g_stack.push(Value::makeError());
                            g_stack.setErrorMessage("Array element index out of bounds");
                        }
                    } else {
                        g_stack.push(Value::makeError());
                        g_stack.setErrorMessage("Integer value expected for array element index");
                    }
                } else if (arrayValue.isDynamicArray()) {
                    auto dynamicArray = arrayValue.getDynamicArray();

                    int err;
                    auto elementIndex = elementIndexValue.toInt32(&err);
                    if (!err) {
                        if (elementIndex >= 0 && elementIndex < (int)dynamicArray->arraySize) {
                            g_stack.push(Value::makeArrayElementRef(arrayValue, elementIndex, 0x132e0e2f));
                        } else {
                            g_stack.push(Value::makeError());
                            g_stack.setErrorMessage("Array element index out of bounds");
                        }
                    } else {
                        g_stack.push(Value::makeError());
                        g_stack.setErrorMessage("Integer value expected for array element index");
                    }
                } else if (arrayValue.isBlob()) {
                    auto blobRef = arrayValue.getBlob();

                    int err;
                    auto elementIndex = elementIndexValue.toInt32(&err);
                    if (!err) {
                        if (elementIndex >= 0 && elementIndex < (int)blobRef->len) {
                            g_stack.push(Value::makeArrayElementRef(arrayValue, elementIndex, 0x132e0e2f));
                        } else {
                            g_stack.push(Value::makeError());
                            g_stack.setErrorMessage("Blob element index out of bounds");
                        }
                    } else {
                        g_stack.push(Value::makeError());
                        g_stack.setErrorMessage("Integer value expected for blob element index");
                    }

                } else {
                    g_stack.push(Value::makeError());
                    g_stack.setErrorMessage("Array value expected");
                }
            }
		} else if (instructionType == EXPR_EVAL_INSTRUCTION_TYPE_OPERATION) {
            if ((uint32_t)instructionArg < g_numEvalOperations) {
			    g_evalOperations[instructionArg](g_stack);
            } else {
                pushInvalidInstructionError();
            }
		} else if ((instruction & EXPR_EVAL_INSTRUCTION_TYPE_JUMP_MASK) == EXPR_EVAL_INSTRUCTION_TYPE_JUMP && instruction <= EXPR_EVAL_INSTRUCTION_JUMP_OR) {
            // the operand is a forward offset in 16-bit words, counted from the
            // word after the operand
            int next = i + 4;
            int target = next + 2 * (instructions[i + 2] + (instructions[i + 3] << 8));

            if (instruction == EXPR_EVAL_INSTRUCTION_JUMP) {
                i = target;
            } else if (instruction == EXPR_EVAL_INSTRUCTION_JUMP_IF_FALSE) {
                // t ? c : a, the target is the JUMP over the alternate. The test is
                // popped and checked like the CONDITIONAL operation does it, an
                // error is the result.
                auto conditionValue = g_stack.sp > baseSp ? g_stack.pop() : Value::makeError();
                if (conditionValue.isError()) {
                    g_stack.push(conditionValue);
                    i = target;
                } else {
                    int err;
                    auto condition = conditionValue.toBool(&err);
                    if (err != 0) {
                        g_stack.push(Value::makeError());
                        i = target;
                    } else if (condition) {
                        i = next;
                    } else {
                        // the alternate, after the JUMP instruction and its operand
                        i = target + 4;
                    }
                }
            } else {
                // a && b, a || b: when the left operand decides the result, it is
                // replaced with the result and the right operand and the
                // LOGICAL_AND / LOGICAL_OR operation are skipped
                if (g_stack.sp <= baseSp) {
                    g_stack.push(Value::makeError());
                    i = target;
                } else {
                    Value &top = g_stack.stack[g_stack.sp - 1];
                    top = top.getValue();
                    bool isOr = instruction == EXPR_EVAL_INSTRUCTION_JUMP_OR;
                    if (top.isError()) {
                        i = target;
                    } else if (top.toBool() == isOr) {
                        top = Value(isOr, VALUE_TYPE_BOOLEAN);
                        i = target;
                    } else {
                        i = next;
                    }
                }
            }
            continue;
		} else {
            if (instruction == EXPR_EVAL_INSTRUCTION_TYPE_END_WITH_DST_VALUE_TYPE) {
    			i += 2;
                if (g_stack.sp == baseSp + 1) {
                    auto finalResult = g_stack.pop();

                    #define VALUE_TYPE (instructions[i] + (instructions[i + 1] << 8) + (instructions[i + 2] << 16) + (instructions[i + 3] << 24))
                    if (finalResult.getType() == VALUE_TYPE_VALUE_PTR) {
                        finalResult.dstValueType = VALUE_TYPE;
                    } else if (finalResult.getType() == VALUE_TYPE_ARRAY_ELEMENT_VALUE) {
                        auto arrayElementValue = (ArrayElementValue *)finalResult.refValue;
                        arrayElementValue->dstValueType = VALUE_TYPE;
                    }

                    g_stack.push(finalResult);
                }
                i += 4;
                break;
            } else {
			    i += 2;
			    break;
            }
		}

		i += 2;
	}

	if (numInstructionBytes) {
		*numInstructionBytes = i;
	}
}

#if EEZ_OPTION_GUI
bool evalExpression(FlowState *flowState, int componentIndex, const uint8_t *instructions, Value &result, const FlowError &errorMessage, int *numInstructionBytes, const int32_t *iterators, DataOperationEnum operation) {
#else
bool evalExpression(FlowState *flowState, int componentIndex, const uint8_t *instructions, Value &result, const FlowError &errorMessage, int *numInstructionBytes, const int32_t *iterators) {
#endif
	//g_stack.sp = 0;

    size_t savedSp = g_stack.sp;
    FlowState *savedFlowState = g_stack.flowState;
	int savedComponentIndex = g_stack.componentIndex;
	const int32_t *savedIterators = g_stack.iterators;
    const char *savedErrorMessage = g_stack.errorMessage;

	g_stack.flowState = flowState;
	g_stack.componentIndex = componentIndex;
	g_stack.iterators = iterators;
    g_stack.errorMessage = nullptr;

	evalExpression(flowState, instructions, numInstructionBytes, savedSp);

    // the value is taken while g_stack.flowState is still the flow of the
    // expression, a native variable reads it (Value::getValue)
    bool hasResult = g_stack.sp == savedSp + 1;
    if (hasResult) {
        result = g_stack.pop().getValue();
    }

    // why the evaluation failed, nullptr if not known
    const char *evalErrorMessage = g_stack.errorMessage;

	g_stack.flowState = savedFlowState;
	g_stack.componentIndex = savedComponentIndex;
	g_stack.iterators = savedIterators;
    g_stack.errorMessage = savedErrorMessage;

    if (hasResult && !result.isError()) {
        return true;
    }

    restoreStack(savedSp);

    FlowError flowError = errorMessage.setDescription(evalErrorMessage);
    throwError(flowState, componentIndex, flowError);
	return false;
}

bool evalAssignableExpression(FlowState *flowState, int componentIndex, const uint8_t *instructions, Value &result, const FlowError &errorMessage, int *numInstructionBytes, const int32_t *iterators) {
    size_t savedSp = g_stack.sp;
    FlowState *savedFlowState = g_stack.flowState;
	int savedComponentIndex = g_stack.componentIndex;
	const int32_t *savedIterators = g_stack.iterators;
    const char *savedErrorMessage = g_stack.errorMessage;

	g_stack.flowState = flowState;
	g_stack.componentIndex = componentIndex;
	g_stack.iterators = iterators;
    g_stack.errorMessage = nullptr;

	evalExpression(flowState, instructions, numInstructionBytes, savedSp);

    // why the evaluation failed, nullptr if not known
    const char *evalErrorMessage = g_stack.errorMessage;

	g_stack.flowState = savedFlowState;
	g_stack.componentIndex = savedComponentIndex;
	g_stack.iterators = savedIterators;
    g_stack.errorMessage = savedErrorMessage;

    if (g_stack.sp == savedSp + 1) {
        auto finalResult = g_stack.pop();
        if (
            finalResult.getType() == VALUE_TYPE_VALUE_PTR ||
            finalResult.getType() == VALUE_TYPE_NATIVE_VARIABLE ||
            finalResult.getType() == VALUE_TYPE_MODULE_FIELD ||
            finalResult.getType() == VALUE_TYPE_FLOW_OUTPUT ||
            finalResult.getType() == VALUE_TYPE_ARRAY_ELEMENT_VALUE ||
            finalResult.getType() == VALUE_TYPE_JSON_MEMBER_VALUE
        ) {
            result = finalResult;
            return true;
        }
    }

    restoreStack(savedSp);

    FlowError flowError = errorMessage.setDescription(evalErrorMessage);
    throwError(flowState, componentIndex, flowError);

	return false;
}

#if EEZ_OPTION_GUI
bool evalProperty(FlowState *flowState, int componentIndex, int propertyIndex, Value &result, const FlowError &errorMessage, int *numInstructionBytes, const int32_t *iterators, DataOperationEnum operation) {
#else
bool evalProperty(FlowState *flowState, int componentIndex, int propertyIndex, Value &result, const FlowError &errorMessage, int *numInstructionBytes, const int32_t *iterators) {
#endif
    if (componentIndex < 0 || componentIndex >= (int)flowState->flow->components.count) {
        char message[256];
        snprintf(message, sizeof(message), "invalid component index %d in flow at index %d", componentIndex, flowState->flowIndex);
        FlowError flowError = errorMessage.setDescription(message);
        throwError(flowState, componentIndex, flowError);
        return false;
    }
    auto component = flowState->flow->components[componentIndex];
    if (propertyIndex < 0 || propertyIndex >= (int)component->properties.count) {
        char message[256];
        snprintf(message, sizeof(message), "invalid property index %d in component at index %d in flow at index %d", propertyIndex, componentIndex, flowState->flowIndex);
        FlowError flowError = errorMessage.setDescription(message);
        throwError(flowState, componentIndex, flowError);
        return false;
    }
#if EEZ_OPTION_GUI
    return evalExpression(flowState, componentIndex, component->properties[propertyIndex]->evalInstructions, result, errorMessage, numInstructionBytes, iterators, operation);
#else
    return evalExpression(flowState, componentIndex, component->properties[propertyIndex]->evalInstructions, result, errorMessage, numInstructionBytes, iterators);
#endif
}

bool evalAssignableProperty(FlowState *flowState, int componentIndex, int propertyIndex, Value &result, const FlowError &errorMessage, int *numInstructionBytes, const int32_t *iterators) {
    if (componentIndex < 0 || componentIndex >= (int)flowState->flow->components.count) {
        char message[256];
        snprintf(message, sizeof(message), "invalid component index %d in flow at index %d", componentIndex, flowState->flowIndex);
        FlowError flowError = errorMessage.setDescription(message);
        throwError(flowState, componentIndex, flowError);
        return false;
    }
    auto component = flowState->flow->components[componentIndex];
    if (propertyIndex < 0 || propertyIndex >= (int)component->properties.count) {
        char message[256];
        snprintf(message, sizeof(message), "invalid property index %d in component at index %d in flow at index %d", propertyIndex, componentIndex, flowState->flowIndex);
        FlowError flowError = errorMessage.setDescription(message);
        throwError(flowState, componentIndex, flowError);
        return false;
    }
    return evalAssignableExpression(flowState, componentIndex, component->properties[propertyIndex]->evalInstructions, result, errorMessage, numInstructionBytes, iterators);
}

#if EEZ_OPTION_GUI
// The reference the data of a widget evaluates to (as in an assignment: a
// native variable, a module field, ...), without a flow error when it doesn't
// evaluate: false then. dataId is a flow data id (negative).
static bool evalWidgetDataReference(const WidgetCursor &widgetCursor, int16_t dataId, Value &result) {
	FlowState *flowState = widgetCursor.flowState;
	if (!flowState || dataId >= 0) {
		return false;
	}

	auto flow = flowState->flow;
	int flowDataId = -(dataId + 1);
	if (flowDataId >= (int)flow->widgetDataItems.count) {
		return false;
	}

	WidgetDataItem *widgetDataItem = flow->widgetDataItems[flowDataId];
	if (!widgetDataItem || widgetDataItem->componentIndex == -1 || widgetDataItem->propertyValueIndex == -1) {
		return false;
	}

	auto component = flow->components[widgetDataItem->componentIndex];
	auto property = component->properties[widgetDataItem->propertyValueIndex];

	size_t savedSp = g_stack.sp;
	FlowState *savedFlowState = g_stack.flowState;
	int savedComponentIndex = g_stack.componentIndex;
	const int32_t *savedIterators = g_stack.iterators;
	const char *savedErrorMessage = g_stack.errorMessage;

	g_stack.flowState = flowState;
	g_stack.componentIndex = widgetDataItem->componentIndex;
	g_stack.iterators = widgetCursor.iterators;
	g_stack.errorMessage = nullptr;

	evalExpression(flowState, property->evalInstructions, nullptr, savedSp);

	g_stack.flowState = savedFlowState;
	g_stack.componentIndex = savedComponentIndex;
	g_stack.iterators = savedIterators;
	g_stack.errorMessage = savedErrorMessage;

	bool found = false;
	if (g_stack.sp == savedSp + 1) {
		result = g_stack.pop();
		found = true;
	}
	restoreStack(savedSp);
	return found;
}

int16_t getNativeVariableId(const WidgetCursor &widgetCursor) {
	Value result;
	if (evalWidgetDataReference(widgetCursor, widgetCursor.widget->data, result) && result.getType() == VALUE_TYPE_NATIVE_VARIABLE) {
		return (int16_t)result.getInt();
	}
	return EEZ_DATA_ID_NONE;
}

bool getModuleFieldId(const WidgetCursor &widgetCursor, int16_t dataId, uint32_t &moduleFieldId) {
	Value result;
	if (evalWidgetDataReference(widgetCursor, dataId, result) && result.getType() == VALUE_TYPE_MODULE_FIELD) {
		moduleFieldId = result.getUInt32();
		return true;
	}
	return false;
}
#endif

} // flow
} // eez
