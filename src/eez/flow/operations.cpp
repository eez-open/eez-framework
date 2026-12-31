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
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <inttypes.h>

#include <string>

#include <eez/core/os.h>
#include <eez/core/value.h>
#include <eez/core/util.h>
#include <eez/core/utf8.h>

#include <eez/flow/flow.h>
#include <eez/flow/operations.h>
#include <eez/flow/flow_defs_v3.h>
#include <eez/flow/date.h>
#include <eez/flow/hooks.h>

#if defined(EEZ_DASHBOARD_API)
#include <eez/flow/dashboard_api.h>
#endif

#if defined(EEZ_FOR_LVGL)
#include <eez/flow/lvgl_api.h>
#endif

#if EEZ_FOR_LVGL_SHA256_OPTION
extern "C" {
#include <eez/libs/sha256/sha256.h>
}
#endif

#if EEZ_OPTION_GUI
#include <eez/gui/gui.h>
using namespace eez::gui;
#endif

int g_eezFlowLvlgMeterTickIndex = 0;

namespace eez {
namespace flow {

// Value::make*Ref and Value::concatenateString return a null (or an error)
// value when the allocation fails
static bool allocationFailed(const Value &value) {
    return value.getType() == VALUE_TYPE_NULL || value.isError();
}

// pushes a value made by Value::make*Ref, or an error when its allocation failed
static void pushAllocated(EvalStack &stack, const Value &value) {
    stack.push(allocationFailed(value) ? Value::makeError() : value);
}

// The integer operations calculate operands of int32 or a smaller integer type
// (also uint32 and boolean) in int64: the result is INT32 when it fits,
// otherwise INT64. An INT64 result wraps on overflow (unsigned math).
static Value makeIntegerValue(int64_t value) {
    if (value >= INT32_MIN && value <= INT32_MAX) {
        return Value((int)value, VALUE_TYPE_INT32);
    }
    return Value(value, VALUE_TYPE_INT64);
}

static int64_t wrappingAdd(int64_t a, int64_t b) {
    return (int64_t)((uint64_t)a + (uint64_t)b);
}

static int64_t wrappingSub(int64_t a, int64_t b) {
    return (int64_t)((uint64_t)a - (uint64_t)b);
}

static int64_t wrappingMul(int64_t a, int64_t b) {
    return (int64_t)((uint64_t)a * (uint64_t)b);
}

static int64_t wrappingNeg(int64_t a) {
    return (int64_t)(0 - (uint64_t)a);
}

Value op_add(const Value& a1, const Value& b1) {
    if (a1.isError()) {
        return a1;
    }

    if (b1.isError()) {
        return b1;
    }

    auto a = a1.getValue();
    auto b = b1.getValue();

    if (a.isBlob() || b.isBlob()) {
        if (a.isBlob()) {
            if (b.isUndefinedOrNull()) {
                return a;
            }
            if (!b.isBlob()) {
                return Value::makeError();
            }
        } else {
            if (a.isUndefinedOrNull()) {
                return b;
            }
            return Value::makeError();
        }

        auto aBlob = a.getBlob();
        auto bBlob = b.getBlob();

        auto res = Value::makeBlobRef(aBlob->blob, aBlob->len, bBlob->blob, bBlob->len, 0xc622dd24);
        return allocationFailed(res) ? Value::makeError() : res;
    }

    // a string is concatenated with the text of the other value, whatever its type
    if (a.isString() || b.isString()) {
        Value value1 = a.toString(0x84eafaa8);
        Value value2 = b.toString(0xd273cab6);
        if (!value1.isString() || !value2.isString()) {
            return Value::makeError();
        }
        auto res = Value::concatenateString(value1, value2);
        if (allocationFailed(res)) {
            return Value::makeError();
        }
        return res;
    }

    auto a_valid = a.isDouble() || a.isFloat() || a.isInt64() || a.isInt32OrLess();
    auto b_valid = b.isDouble() || b.isFloat() || b.isInt64() || b.isInt32OrLess();

    if (!a_valid || !b_valid) {
        return Value::makeError();
    }

    if (a.isDouble() || b.isDouble()) {
        return Value(a.toDouble() + b.toDouble(), VALUE_TYPE_DOUBLE);
    }

    if (a.isFloat() || b.isFloat()) {
        return Value(a.toFloat() + b.toFloat(), VALUE_TYPE_FLOAT);
    }

    if (a.isInt64() || b.isInt64()) {
        return Value(wrappingAdd(a.toInt64(), b.toInt64()), VALUE_TYPE_INT64);
    }

    return makeIntegerValue(a.toInt64() + b.toInt64());
}

Value op_sub(const Value& a1, const Value& b1) {
    if (a1.isError()) {
        return a1;
    }

    if (b1.isError()) {
        return b1;
    }

    auto a = a1.getValue();
    auto b = b1.getValue();

    if (!(a.isDouble() || a.isFloat() || a.isInt64() || a.isInt32OrLess())) {
        return Value::makeError();
    }

    if (!(b.isDouble() || b.isFloat() || b.isInt64() || b.isInt32OrLess())) {
        return Value::makeError();
    }

    if (a.isDouble() || b.isDouble()) {
        return Value(a.toDouble() - b.toDouble(), VALUE_TYPE_DOUBLE);
    }

    if (a.isFloat() || b.isFloat()) {
        return Value(a.toFloat() - b.toFloat(), VALUE_TYPE_FLOAT);
    }

    if (a.isInt64() || b.isInt64()) {
        return Value(wrappingSub(a.toInt64(), b.toInt64()), VALUE_TYPE_INT64);
    }

    return makeIntegerValue(a.toInt64() - b.toInt64());
}

Value op_mul(const Value& a1, const Value& b1) {
    if (a1.isError()) {
        return a1;
    }

    if (b1.isError()) {
        return b1;
    }

    auto a = a1.getValue();
    auto b = b1.getValue();

    if (!(a.isDouble() || a.isFloat() || a.isInt64() || a.isInt32OrLess())) {
        return Value::makeError();
    }

    if (!(b.isDouble() || b.isFloat() || b.isInt64() || b.isInt32OrLess())) {
        return Value::makeError();
    }

    if (a.isDouble() || b.isDouble()) {
        return Value(a.toDouble() * b.toDouble(), VALUE_TYPE_DOUBLE);
    }

    if (a.isFloat() || b.isFloat()) {
        return Value(a.toFloat() * b.toFloat(), VALUE_TYPE_FLOAT);
    }

    if (a.isInt64() || b.isInt64()) {
        return Value(wrappingMul(a.toInt64(), b.toInt64()), VALUE_TYPE_INT64);
    }

    // the product of two uint32 values can be out of the int64 range: it wraps
    return makeIntegerValue(wrappingMul(a.toInt64(), b.toInt64()));
}

Value op_div(const Value& a1, const Value& b1) {
    if (a1.isError()) {
        return a1;
    }

    if (b1.isError()) {
        return b1;
    }

    auto a = a1.getValue();
    auto b = b1.getValue();

    if (!(a.isDouble() || a.isFloat() || a.isInt64() || a.isInt32OrLess())) {
        return Value::makeError();
    }

    if (!(b.isDouble() || b.isFloat() || b.isInt64() || b.isInt32OrLess())) {
        return Value::makeError();
    }

    if (a.isDouble() || b.isDouble()) {
        return Value(a.toDouble() / b.toDouble(), VALUE_TYPE_DOUBLE);
    }

    if (a.isFloat() || b.isFloat()) {
        return Value(a.toFloat() / b.toFloat(), VALUE_TYPE_FLOAT);
    }

    // integer / integer is a double
    auto d = b.toInt64();
    if (d == 0) {
        return Value::makeError();
    }

    return Value(1.0 * a.toInt64() / d, VALUE_TYPE_DOUBLE);
}

Value op_mod(const Value& a1, const Value& b1) {
    if (a1.isError()) {
        return a1;
    }

    if (b1.isError()) {
        return b1;
    }

    auto a = a1.getValue();
    auto b = b1.getValue();

    if (!(a.isDouble() || a.isFloat() || a.isInt64() || a.isInt32OrLess())) {
        return Value::makeError();
    }

    if (!(b.isDouble() || b.isFloat() || b.isInt64() || b.isInt32OrLess())) {
        return Value::makeError();
    }

    // the result has the sign of the dividend, like in JavaScript

    if (a.isDouble() || b.isDouble()) {
        return Value(fmod(a.toDouble(), b.toDouble()), VALUE_TYPE_DOUBLE);
    }

    if (a.isFloat() || b.isFloat()) {
        return Value(fmodf(a.toFloat(), b.toFloat()), VALUE_TYPE_FLOAT);
    }

    auto d = b.toInt64();
    if (d == 0) {
        return Value::makeError();
    }

    // x % -1 is 0 (INT64_MIN % -1 overflows)
    int64_t result = d == -1 ? 0 : a.toInt64() % d;

    if (a.isInt64() || b.isInt64()) {
        return Value(result, VALUE_TYPE_INT64);
    }

    return makeIntegerValue(result);
}

Value op_left_shift(const Value& a1, const Value& b1) {
    if (a1.isError()) {
        return a1;
    }

    if (b1.isError()) {
        return b1;
    }

    auto a = a1.getValue();
    auto b = b1.getValue();

    if (!(a.isInt64() || a.isInt32OrLess())) {
        return Value::makeError();
    }

    if (!(b.isInt64() || b.isInt32OrLess())) {
        return Value::makeError();
    }

    // the shift count is masked to 0..63 (int64) or 0..31 (int32, like in
    // JavaScript); the shift is done in unsigned math

    if (a.isInt64() || b.isInt64()) {
        return Value((int64_t)((uint64_t)a.toInt64() << (b.toInt64() & 63)), VALUE_TYPE_INT64);
    }

    return Value((int)((uint32_t)a.toInt32() << (b.toInt32() & 31)), VALUE_TYPE_INT32);
}

Value op_right_shift(const Value& a1, const Value& b1) {
    if (a1.isError()) {
        return a1;
    }

    if (b1.isError()) {
        return b1;
    }

    auto a = a1.getValue();
    auto b = b1.getValue();

    if (!(a.isInt64() || a.isInt32OrLess())) {
        return Value::makeError();
    }

    if (!(b.isInt64() || b.isInt32OrLess())) {
        return Value::makeError();
    }

    // the shift count is masked to 0..63 (int64) or 0..31 (int32, like in
    // JavaScript)

    if (a.isInt64() || b.isInt64()) {
        return Value((int64_t)(a.toInt64() >> (b.toInt64() & 63)), VALUE_TYPE_INT64);
    }

    return Value((int)(a.toInt32() >> (b.toInt32() & 31)), VALUE_TYPE_INT32);

}

Value op_binary_and(const Value& a1, const Value& b1) {
    if (a1.isError()) {
        return a1;
    }

    if (b1.isError()) {
        return b1;
    }

    auto a = a1.getValue();
    auto b = b1.getValue();

    if (!(a.isInt64() || a.isInt32OrLess())) {
        return Value::makeError();
    }

    if (!(b.isInt64() || b.isInt32OrLess())) {
        return Value::makeError();
    }

    if (a.isInt64() || b.isInt64()) {
        return Value(a.toInt64() & b.toInt64(), VALUE_TYPE_INT64);
    }

    return Value((int)(a.toInt32() & b.toInt32()), VALUE_TYPE_INT32);
}

Value op_binary_or(const Value& a1, const Value& b1) {
    if (a1.isError()) {
        return a1;
    }

    if (b1.isError()) {
        return b1;
    }

    auto a = a1.getValue();
    auto b = b1.getValue();

    if (!(a.isInt64() || a.isInt32OrLess())) {
        return Value::makeError();
    }

    if (!(b.isInt64() || b.isInt32OrLess())) {
        return Value::makeError();
    }

    if (a.isInt64() || b.isInt64()) {
        return Value(a.toInt64() | b.toInt64(), VALUE_TYPE_INT64);
    }

    return Value((int)(a.toInt32() | b.toInt32()), VALUE_TYPE_INT32);
}

Value op_binary_xor(const Value& a1, const Value& b1) {
    if (a1.isError()) {
        return a1;
    }

    if (b1.isError()) {
        return b1;
    }

    auto a = a1.getValue();
    auto b = b1.getValue();

    if (!(a.isInt64() || a.isInt32OrLess())) {
        return Value::makeError();
    }

    if (!(b.isInt64() || b.isInt32OrLess())) {
        return Value::makeError();
    }

    if (a.isInt64() || b.isInt64()) {
        return Value(a.toInt64() ^ b.toInt64(), VALUE_TYPE_INT64);
    }

    return Value((int)(a.toInt32() ^ b.toInt32()), VALUE_TYPE_INT32);
}

static bool isNumber(const Value &value) {
    return value.isInt32OrLess() || value.isInt64() || value.isFloat() || value.isDouble();
}

static bool isInteger(const Value &value) {
    return value.isInt32OrLess() || value.isInt64();
}

// the order of two values in the comparison operators
enum Order {
    ORDER_LESS,
    ORDER_EQUAL,
    ORDER_GREATER,
    ORDER_UNORDERED // NaN is involved: <, <=, >, >= and == are all false
};

static Order compareDoubles(double a, double b) {
    if (a < b) {
        return ORDER_LESS;
    }
    if (a > b) {
        return ORDER_GREATER;
    }
    if (a == b) {
        return ORDER_EQUAL;
    }
    return ORDER_UNORDERED;
}

// two values of integer types, exactly (a uint64 above INT64_MAX is greater
// than any int64)
static Order compareIntegers(const Value &a, const Value &b) {
    bool aAboveInt64 = a.getType() == VALUE_TYPE_UINT64 && a.uint64Value > INT64_MAX;
    bool bAboveInt64 = b.getType() == VALUE_TYPE_UINT64 && b.uint64Value > INT64_MAX;

    if (aAboveInt64 && bAboveInt64) {
        return a.uint64Value < b.uint64Value ? ORDER_LESS : a.uint64Value > b.uint64Value ? ORDER_GREATER : ORDER_EQUAL;
    }
    if (aAboveInt64) {
        return ORDER_GREATER;
    }
    if (bAboveInt64) {
        return ORDER_LESS;
    }

    auto aValue = a.toInt64();
    auto bValue = b.toInt64();
    return aValue < bValue ? ORDER_LESS : aValue > bValue ? ORDER_GREATER : ORDER_EQUAL;
}

// <, <=, > and >= (the relational comparison of JavaScript): two strings by
// their bytes, other values as numbers, whatever their type and unit. NaN,
// undefined, null and a string that is not a number are unordered.
static Order compareOrder(const Value& a1, const Value& b1) {
    auto a = a1.getValue();
    auto b = b1.getValue();

    if (a.isString() && b.isString()) {
        const char *aStr = a.getString();
        const char *bStr = b.getString();
        if (!aStr || !bStr) {
            return ORDER_UNORDERED;
        }
        int result = strcmp(aStr, bStr);
        return result < 0 ? ORDER_LESS : result > 0 ? ORDER_GREATER : ORDER_EQUAL;
    }

    if (isInteger(a) && isInteger(b)) {
        return compareIntegers(a, b);
    }

    return compareDoubles(a.toDouble(), b.toDouble());
}

// == and !=: undefined and null are equal only to each other, strings and
// blobs compare by content, numbers by their value, whatever their type and
// unit (a NaN is not equal to anything), a string and a number as numbers
static bool is_equal(const Value& a1, const Value& b1) {
    auto a = a1.getValue();
    auto b = b1.getValue();

    auto aIsUndefinedOrNull = a.getType() == VALUE_TYPE_UNDEFINED || a.getType() == VALUE_TYPE_NULL;
    auto bIsUndefinedOrNull = b.getType() == VALUE_TYPE_UNDEFINED || b.getType() == VALUE_TYPE_NULL;

    if (aIsUndefinedOrNull) {
        return bIsUndefinedOrNull;
    } else if (bIsUndefinedOrNull) {
        return false;
    }

    if (a.isString() && b.isString()) {
        const char *aStr = a.getString();
        const char *bStr = b.getString();
        if (!aStr && !bStr) {
            return true;
        }
        if (!aStr || !bStr) {
            return false;
        }
        return strcmp(aStr, bStr) == 0;
    }

    if (a.isBlob() && b.isBlob()) {
        auto aBlobRef = a.getBlob();
        auto bBlobRef = b.getBlob();
        if (!aBlobRef && !bBlobRef) {
            return true;
        }
        if (!aBlobRef || !bBlobRef) {
            return false;
        }
        if (aBlobRef->len != bBlobRef->len) {
            return false;
        }
        return memcmp(aBlobRef->blob, bBlobRef->blob, aBlobRef->len) == 0;

    }

    // not with operator==, which compares also the unit and takes two NaNs as
    // the same value (for the change detection)
    if (isNumber(a) && isNumber(b)) {
        return compareOrder(a, b) == ORDER_EQUAL;
    }

    if (a.getType() == b.getType()) {
        return a == b;
    }

    return a.toDouble() == b.toDouble();
}

Value op_eq(const Value& a1, const Value& b1) {
    if (a1.isError()) {
        return a1;
    }

    if (b1.isError()) {
        return b1;
    }

    return Value(is_equal(a1, b1), VALUE_TYPE_BOOLEAN);
}

Value op_neq(const Value& a1, const Value& b1) {
    if (a1.isError()) {
        return a1;
    }

    if (b1.isError()) {
        return b1;
    }

    return Value(!is_equal(a1, b1), VALUE_TYPE_BOOLEAN);
}

Value op_less(const Value& a1, const Value& b1) {
    if (a1.isError()) {
        return a1;
    }

    if (b1.isError()) {
        return b1;
    }

    return Value(compareOrder(a1, b1) == ORDER_LESS, VALUE_TYPE_BOOLEAN);
}

Value op_great(const Value& a1, const Value& b1) {
    if (a1.isError()) {
        return a1;
    }

    if (b1.isError()) {
        return b1;
    }

    return Value(compareOrder(a1, b1) == ORDER_GREATER, VALUE_TYPE_BOOLEAN);
}

Value op_less_eq(const Value& a1, const Value& b1) {
    if (a1.isError()) {
        return a1;
    }

    if (b1.isError()) {
        return b1;
    }

    auto order = compareOrder(a1, b1);
    return Value(order == ORDER_LESS || order == ORDER_EQUAL, VALUE_TYPE_BOOLEAN);
}

Value op_great_eq(const Value& a1, const Value& b1) {
    if (a1.isError()) {
        return a1;
    }

    if (b1.isError()) {
        return b1;
    }

    auto order = compareOrder(a1, b1);
    return Value(order == ORDER_GREATER || order == ORDER_EQUAL, VALUE_TYPE_BOOLEAN);
}

static void do_OPERATION_TYPE_ADD(EvalStack &stack) {
    auto b = stack.pop();
    auto a = stack.pop();

    auto result = op_add(a, b);

    if (result.getType() == VALUE_TYPE_UNDEFINED) {
        result = Value::makeError();
    }

    stack.push(result);
}

static void do_OPERATION_TYPE_SUB(EvalStack &stack) {
    auto b = stack.pop();
    auto a = stack.pop();

    auto result = op_sub(a, b);

    if (result.getType() == VALUE_TYPE_UNDEFINED) {
        result = Value::makeError();
    }

    stack.push(result);
}

static void do_OPERATION_TYPE_MUL(EvalStack &stack) {
    auto b = stack.pop();
    auto a = stack.pop();

    auto result = op_mul(a, b);

    if (result.getType() == VALUE_TYPE_UNDEFINED) {
        result = Value::makeError();
    }

    stack.push(result);
}

static void do_OPERATION_TYPE_DIV(EvalStack &stack) {
    auto b = stack.pop();
    auto a = stack.pop();

    auto result = op_div(a, b);

    if (result.getType() == VALUE_TYPE_UNDEFINED) {
        result = Value::makeError();
    }

    stack.push(result);
}

static void do_OPERATION_TYPE_MOD(EvalStack &stack) {
    auto b = stack.pop();
    auto a = stack.pop();

    auto result = op_mod(a, b);

    if (result.getType() == VALUE_TYPE_UNDEFINED) {
        result = Value::makeError();
    }

    stack.push(result);
}

static void do_OPERATION_TYPE_LEFT_SHIFT(EvalStack &stack) {
    auto b = stack.pop();
    auto a = stack.pop();

    auto result = op_left_shift(a, b);

    if (result.getType() == VALUE_TYPE_UNDEFINED) {
        result = Value::makeError();
    }

    stack.push(result);
}

static void do_OPERATION_TYPE_RIGHT_SHIFT(EvalStack &stack) {
    auto b = stack.pop();
    auto a = stack.pop();

    auto result = op_right_shift(a, b);

    if (result.getType() == VALUE_TYPE_UNDEFINED) {
        result = Value::makeError();
    }

    stack.push(result);
}

static void do_OPERATION_TYPE_BINARY_AND(EvalStack &stack) {
    auto b = stack.pop();
    auto a = stack.pop();

    auto result = op_binary_and(a, b);

    if (result.getType() == VALUE_TYPE_UNDEFINED) {
        result = Value::makeError();
    }

    stack.push(result);
}

static void do_OPERATION_TYPE_BINARY_OR(EvalStack &stack) {
    auto b = stack.pop();
    auto a = stack.pop();

    auto result = op_binary_or(a, b);

    if (result.getType() == VALUE_TYPE_UNDEFINED) {
        result = Value::makeError();
    }

    stack.push(result);
}

static void do_OPERATION_TYPE_BINARY_XOR(EvalStack &stack) {
    auto b = stack.pop();
    auto a = stack.pop();

    auto result = op_binary_xor(a, b);

    if (result.getType() == VALUE_TYPE_UNDEFINED) {
        result = Value::makeError();
    }

    stack.push(result);
}

static void do_OPERATION_TYPE_EQUAL(EvalStack &stack) {
    auto b = stack.pop();
    auto a = stack.pop();
    stack.push(op_eq(a, b));
}

static void do_OPERATION_TYPE_NOT_EQUAL(EvalStack &stack) {
    auto b = stack.pop();
    auto a = stack.pop();
    stack.push(op_neq(a, b));
}

static void do_OPERATION_TYPE_LESS(EvalStack &stack) {
    auto b = stack.pop();
    auto a = stack.pop();
    stack.push(op_less(a, b));
}

static void do_OPERATION_TYPE_GREATER(EvalStack &stack) {
    auto b = stack.pop();
    auto a = stack.pop();
    stack.push(op_great(a, b));
}

static void do_OPERATION_TYPE_LESS_OR_EQUAL(EvalStack &stack) {
    auto b = stack.pop();
    auto a = stack.pop();
    stack.push(op_less_eq(a, b));
}

static void do_OPERATION_TYPE_GREATER_OR_EQUAL(EvalStack &stack) {
    auto b = stack.pop();
    auto a = stack.pop();
    stack.push(op_great_eq(a, b));
}

static void do_OPERATION_TYPE_LOGICAL_AND(EvalStack &stack) {
    auto bValue = stack.pop().getValue();
    auto aValue = stack.pop().getValue();

    if (aValue.isError()) {
        stack.push(aValue);
        return;
    }

    if (!aValue.toBool()) {
        stack.push(Value(false, VALUE_TYPE_BOOLEAN));
        return;
    }

    if (bValue.isError()) {
        stack.push(bValue);
        return;
    }

    stack.push(Value(bValue.toBool(), VALUE_TYPE_BOOLEAN));
}

static void do_OPERATION_TYPE_LOGICAL_OR(EvalStack &stack) {
    auto bValue = stack.pop().getValue();
    auto aValue = stack.pop().getValue();

    if (aValue.isError()) {
        stack.push(aValue);
        return;
    }

    if (aValue.toBool()) {
        stack.push(Value(true, VALUE_TYPE_BOOLEAN));
        return;
    }

    if (bValue.isError()) {
        stack.push(bValue);
        return;
    }

    stack.push(Value(bValue.toBool(), VALUE_TYPE_BOOLEAN));
}

static void do_OPERATION_TYPE_UNARY_PLUS(EvalStack &stack) {
    auto a = stack.pop().getValue();

    if (a.isDouble()) {
        stack.push(Value(a.getDouble(), VALUE_TYPE_DOUBLE));
        return;
    }

    if (a.isFloat()) {
        stack.push(Value(a.toFloat(), VALUE_TYPE_FLOAT));
        return;
    }

    if (a.isInt64()) {
        stack.push(Value((int64_t)a.getInt64(), VALUE_TYPE_INT64));
        return;
    }

    if (a.isInt32OrLess() && !a.isBoolean()) {
        stack.push(makeIntegerValue(a.toInt64()));
        return;
    }

    stack.push(Value::makeError());
}

static void do_OPERATION_TYPE_UNARY_MINUS(EvalStack &stack) {
    auto a = stack.pop().getValue();

    if (a.isDouble()) {
        stack.push(Value(-a.getDouble(), VALUE_TYPE_DOUBLE));
        return;
    }

    if (a.isFloat()) {
        stack.push(Value(-a.toFloat(), VALUE_TYPE_FLOAT));
        return;
    }

    if (a.isInt64()) {
        stack.push(Value(wrappingNeg(a.getInt64()), VALUE_TYPE_INT64));
        return;
    }

    if (a.isInt32OrLess() && !a.isBoolean()) {
        stack.push(makeIntegerValue(-a.toInt64()));
        return;
    }

    stack.push(Value::makeError());
}

static void do_OPERATION_TYPE_BINARY_ONE_COMPLEMENT(EvalStack &stack) {
    auto a = stack.pop().getValue();

    if (a.getType() == VALUE_TYPE_UINT64) {
        stack.push(Value(~a.uint64Value, VALUE_TYPE_UINT64));
        return;
    }

    if (a.getType() == VALUE_TYPE_INT64) {
        stack.push(Value((int64_t)~a.int64Value, VALUE_TYPE_INT64));
        return;
    }

    // the result is a signed int32, like in JavaScript
    if (a.isInt32OrLess() && !a.isBoolean()) {
        stack.push(Value((int)~a.toInt32(), VALUE_TYPE_INT32));
        return;
    }

    stack.push(Value::makeError());
}

static void do_OPERATION_TYPE_NOT(EvalStack &stack) {
    auto aValue = stack.pop();

    if (aValue.isError()) {
        stack.push(aValue);
        return;
    }

    int err;
    auto a = aValue.toBool(&err);
    if (err != 0) {
        stack.push(Value::makeError());
        return;
    }

    stack.push(Value(!a, VALUE_TYPE_BOOLEAN));
}

static void do_OPERATION_TYPE_CONDITIONAL(EvalStack &stack) {
    auto alternate = stack.pop();
    auto consequent = stack.pop();
    auto conditionValue = stack.pop();

    if (conditionValue.isError()) {
        stack.push(conditionValue);
        return;
    }

    int err;
    auto condition = conditionValue.toBool(&err);
    if (err != 0) {
        stack.push(Value::makeError());
        return;
    }

    stack.push(condition ? consequent : alternate);
}

static void do_OPERATION_TYPE_SYSTEM_GET_TICK(EvalStack &stack) {
    stack.push(Value(millis(), VALUE_TYPE_UINT32));
}

static void do_OPERATION_TYPE_FLOW_INDEX(EvalStack &stack) {
    auto a = stack.pop();

    if (!stack.iterators) {
        stack.push(Value::makeError());
        return;
    }

    int err;
    auto iteratorIndex = a.toInt32(&err);
    if (err != 0) {
        stack.push(Value::makeError());
        return;
    }

    if (iteratorIndex < 0 || iteratorIndex >= (int)MAX_ITERATORS) {
        stack.push(Value::makeError());
        return;
    }

    stack.push(stack.iterators[iteratorIndex]);
}

static void do_OPERATION_TYPE_FLOW_IS_PAGE_ACTIVE(EvalStack &stack) {
#if EEZ_OPTION_GUI
    bool isActive = false;

    // the page of the root flow state, with its assets: a layout is active
    // when the page it is in is active (also a layout of other assets)
    auto rootFlowState = stack.flowState;
    while (rootFlowState->parentFlowState) {
        rootFlowState = rootFlowState->parentFlowState;
    }

    for (int16_t appContextId = 0; ; appContextId++) {
        auto appContext = getAppContextFromId(appContextId);
        if (!appContext) {
            break;
        }

        if (appContext->isPageOnStack(rootFlowState->assets, rootFlowState->flowIndex)) {
            isActive = true;
            break;
        }
    }

    stack.push(Value(isActive, VALUE_TYPE_BOOLEAN));
#elif defined(EEZ_FOR_LVGL)
    auto pageIndex = getPageIndexIncludeParents(stack.flowState);
    stack.push(Value(pageIndex == g_currentScreen, VALUE_TYPE_BOOLEAN));
#else
    stack.push(Value::makeError());
#endif // EEZ_OPTION_GUI
}

static void do_OPERATION_TYPE_FLOW_PAGE_TIMELINE_POSITION(EvalStack &stack) {
    stack.push(Value(stack.flowState->timelinePosition, VALUE_TYPE_FLOAT));
}

// pops count operands that an operation doesn't use because it stopped at an error
static void popOperands(EvalStack &stack, int count) {
    for (int i = 0; i < count; i++) {
        stack.pop();
    }
}

static void do_OPERATION_TYPE_FLOW_MAKE_ARRAY_VALUE(EvalStack &stack) {
    auto arrayTypeValue = stack.pop();
    auto arraySizeValue = stack.pop();
    auto numInitElementsValue = stack.pop();

    // the init elements follow on the stack: their number is needed to pop them
    // even if this operation stops at an error
    int err = 0;
    int numInitElements = numInitElementsValue.isError() ? 0 : numInitElementsValue.toInt32(&err);
    if (numInitElementsValue.isError() || err) {
        stack.push(Value::makeError());
        return;
    }

    if (arrayTypeValue.isError()) {
        popOperands(stack, numInitElements);
        stack.push(arrayTypeValue);
        return;
    }

    if (arraySizeValue.isError()) {
        popOperands(stack, numInitElements);
        stack.push(arraySizeValue);
        return;
    }

    int arrayType = arrayTypeValue.getInt();

    int arraySize = arraySizeValue.toInt32(&err);
    if (err || arraySize < 0) {
        popOperands(stack, numInitElements);
        stack.push(Value::makeError());
        return;
    }

#if defined(EEZ_DASHBOARD_API)
    if (arrayType == VALUE_TYPE_JSON) {
        Value jsonValue = operationJsonMake();

        // all the properties are popped, also after an error
        Value errorValue;
        for (int i = 0; i + 1 < numInitElements; i += 2) {
            Value propertyName = stack.pop().getValue();
            Value propertyValue = stack.pop().getValue();
            if (errorValue.isError()) {
                continue;
            }

            if (!propertyName.isString()) {
                errorValue = Value::makeError();
                continue;
            }

            if (propertyValue.isError()) {
                errorValue = propertyValue;
                continue;
            }

            operationJsonSet(jsonValue.getInt(), propertyName.getString(), &propertyValue);
        }

        stack.push(errorValue.isError() ? errorValue : jsonValue);

        return;
    }
#endif

    auto arrayValue = Value::makeArrayRef(arraySize, arrayType, 0x837260d4);
    if (allocationFailed(arrayValue)) {
        popOperands(stack, numInitElements);
        stack.push(Value::makeError());
        return;
    }

    auto array = arrayValue.getArray();

    // an element that is an error makes the array an error
    Value errorValue;
    for (int i = 0; i < arraySize; i++) {
        if (i < numInitElements) {
            auto element = stack.pop().getValue();
            if (element.isError() && !errorValue.isError()) {
                errorValue = element;
            }
            array->values[i] = element;
        } else {
            array->values[i] = Value();
        }
    }

    // init elements that don't fit into the array
    if (numInitElements > arraySize) {
        popOperands(stack, numInitElements - arraySize);
    }

    stack.push(errorValue.isError() ? errorValue : arrayValue);
}

static void do_OPERATION_TYPE_FLOW_LANGUAGES(EvalStack &stack) {
    auto &languages = stack.flowState->assets->languages;

    auto arrayValue = Value::makeArrayRef(languages.count, VALUE_TYPE_STRING, 0xff4787fc);
    if (allocationFailed(arrayValue)) {
        stack.push(Value::makeError());
        return;
    }

    auto array = arrayValue.getArray();

    for (uint32_t i = 0; i < languages.count; i++) {
        array->values[i] = Value((const char *)(languages[i]->languageID));
    }

    stack.push(arrayValue);
}

static void do_OPERATION_TYPE_FLOW_TRANSLATE(EvalStack &stack) {
    auto textResourceIndexValue = stack.pop().getValue();

    if (textResourceIndexValue.isString()) {
        // the result must not point into the argument: it can be a string that
        // is freed when this operation returns
        if (!g_translateHook) {
            stack.push(textResourceIndexValue);
            return;
        }
        const char *textId = textResourceIndexValue.getString();
        const char *text = g_translateHook(textId);
        if (text == textId) {
            stack.push(textResourceIndexValue);
            return;
        }
        pushAllocated(stack, Value::makeStringRef(text ? text : "", -1, 0x5c3a7e21));
        return;
    }

    int err;
    int textResourceIndex = textResourceIndexValue.toInt32(&err);
    if (err) {
        stack.push(Value::makeError());
        return;
    }

    int languageIndex = g_selectedLanguage;

    auto &languages = stack.flowState->assets->languages;
    if (languageIndex >= 0 && languageIndex < (int)languages.count) {
        auto &translations = languages[languageIndex]->translations;
        if (textResourceIndex >= 0 && textResourceIndex < (int)translations.count) {
            stack.push(translations[textResourceIndex]);
            return;
        }
    }

    stack.push("");
}

static void do_OPERATION_TYPE_FLOW_THEMES(EvalStack &stack) {
    auto &themes = stack.flowState->assets->colorsDefinition->themes;

    auto arrayValue = Value::makeArrayRef(themes.count, VALUE_TYPE_STRING, 0x03906e8f);
    if (allocationFailed(arrayValue)) {
        stack.push(Value::makeError());
        return;
    }

    auto array = arrayValue.getArray();

    for (uint32_t i = 0; i < themes.count; i++) {
        array->values[i] = Value((const char *)(themes[i]->name));
    }

    stack.push(arrayValue);
}

static void do_OPERATION_TYPE_FLOW_GET_THEME_COLOR(EvalStack &stack) {
#if defined(EEZ_FOR_LVGL)
    auto colorIndexValue = stack.pop();
    if (colorIndexValue.isError()) {
        stack.push(colorIndexValue);
        return;
    }

    uint32_t colorIndex = colorIndexValue.getUInt32();

    uint32_t color = eez_flow_get_theme_color(colorIndex);

    stack.push(Value(color, VALUE_TYPE_UINT32));
#else
    stack.push(Value::makeError());
#endif
}

// An empty string, or one of only white space, is not a number for the parse
// functions (NaN of JavaScript's parseInt and parseFloat); the conversions of
// the values take it as 0, as JavaScript's Number("").
static bool isBlankString(const Value &value) {
    Value resolved = value.getValue();
    if (!resolved.isString()) {
        return false;
    }
    const char *str = resolved.getString();
    if (!str) {
        return true;
    }
    while (*str && strchr(" \t\n\v\f\r", *str)) {
        str++;
    }
    return *str == 0;
}

static void do_OPERATION_TYPE_FLOW_PARSE_INTEGER(EvalStack &stack) {
    auto str = stack.pop();
    if (str.isError()) {
        stack.push(str);
        return;
    }

    int err;
    auto value = str.toInt32(&err);
    if (err || isBlankString(str)) {
        stack.push(Value::makeError());
        return;
    }

    stack.push(Value((int)value, VALUE_TYPE_INT32));
}

static void do_OPERATION_TYPE_FLOW_PARSE_FLOAT(EvalStack &stack) {
    auto str = stack.pop();
    if (str.isError()) {
        stack.push(str);
        return;
    }

    int err;
    auto value = str.toFloat(&err);
    if (err || isBlankString(str)) {
        stack.push(Value::makeError());
        return;
    }

    stack.push(Value(value, VALUE_TYPE_FLOAT));
}

static void do_OPERATION_TYPE_FLOW_PARSE_DOUBLE(EvalStack &stack) {
    auto str = stack.pop();
    if (str.isError()) {
        stack.push(str);
        return;
    }

    int err;
    auto value = str.toDouble(&err);
    if (err || isBlankString(str)) {
        stack.push(Value::makeError());
        return;
    }

    stack.push(Value(value, VALUE_TYPE_DOUBLE));
}

static void do_OPERATION_TYPE_FLOW_TO_INTEGER(EvalStack &stack) {
    auto str = stack.pop();
    if (str.isError()) {
        stack.push(str);
        return;
    }

    int err;
    int value = str.toInt32(&err);
    if (err) {
        stack.push(Value::makeError());
        return;
    }

    stack.push(Value(value, VALUE_TYPE_INT32));
}

static void do_OPERATION_TYPE_FLOW_GET_BITMAP_INDEX(EvalStack &stack) {
#if EEZ_OPTION_GUI
    auto a = stack.pop().getValue();
    if (a.isError()) {
        stack.push(a);
        return;
    }

    Value bitmapName = a.toString(0x244c1880);

    // in a flow of external assets their own bitmaps first: the negative id
    // that getBitmap finds in the assets of the widget
    int bitmapId = 0;
    auto assets = stack.flowState->assets;
    if (assets->external) {
        for (uint32_t i = 0; i < assets->bitmaps.count; i++) {
            const char *name = assets->bitmaps[i]->name;
            if (name && strcmp(name, bitmapName.getString()) == 0) {
                bitmapId = -(int)(i + 1);
                break;
            }
        }
    }
    if (bitmapId == 0) {
        bitmapId = getBitmapIdByName(bitmapName.getString());
    }

    stack.push(Value(bitmapId, VALUE_TYPE_INT32));
#else
    stack.push(Value::makeError());
#endif // EEZ_OPTION_GUI
}

static void do_OPERATION_TYPE_FLOW_GET_BITMAP_AS_DATA_URL(EvalStack &stack) {
#if defined(EEZ_DASHBOARD_API)
    auto a = stack.pop().getValue();
    if (a.isError()) {
        stack.push(a);
        return;
    }

    Value bitmapName = a.toString(0xcdc34cc3);
    stack.push(getBitmapAsDataURL(bitmapName.getString()));
#else
    stack.push(Value::makeError());
#endif // EEZ_OPTION_GUI
}

static void do_OPERATION_TYPE_DATE_NOW(EvalStack &stack) {
    stack.push(Value((double)date::now(), VALUE_TYPE_DATE));
}

static void do_OPERATION_TYPE_DATE_TO_STRING(EvalStack &stack) {
#ifndef ARDUINO
    auto a = stack.pop().getValue();
    if (a.isError()) {
        stack.push(a);
        return;
    }
    if (a.getType() != VALUE_TYPE_DATE) {
        stack.push(Value::makeError());
        return;
    }

    char str[128];
    date::toString(a.getDouble(), str, sizeof(str));
    pushAllocated(stack, Value::makeStringRef(str, -1, 0xbe440ec8));
#else
    stack.push(Value::makeError());
#endif
}

static void do_OPERATION_TYPE_DATE_TO_LOCALE_STRING(EvalStack &stack) {
#ifndef ARDUINO
    auto a = stack.pop().getValue();
    if (a.isError()) {
        stack.push(a);
        return;
    }
    if (a.getType() != VALUE_TYPE_DATE) {
        stack.push(Value::makeError());
        return;
    }

    char str[128];
    date::toLocaleString(a.getDouble(), str, sizeof(str));
    pushAllocated(stack, Value::makeStringRef(str, -1, 0xbe440ec8));
#else
    stack.push(Value::makeError());
#endif
}

static void do_OPERATION_TYPE_DATE_FROM_STRING(EvalStack &stack) {
#ifndef ARDUINO
    auto a = stack.pop().getValue();
    if (a.isError()) {
        stack.push(a);
        return;
    }

    Value dateStrValue = a.toString(0x99cb1a93);
    if (!dateStrValue.isString()) {
        stack.push(Value::makeError());
        return;
    }

    auto date = (double)date::fromString(dateStrValue.getString());
    stack.push(Value(date, VALUE_TYPE_DATE));
#else
    stack.push(Value::makeError());
#endif
}

static void do_OPERATION_TYPE_DATE_GET_YEAR(EvalStack &stack) {
    auto a = stack.pop().getValue();
    if (a.isError()) {
        stack.push(a);
        return;
    }
    if (a.getType() != VALUE_TYPE_DATE) {
        stack.push(Value::makeError());
        return;
    }

    stack.push(date::getYear(a.getDouble()));
}

static void do_OPERATION_TYPE_DATE_GET_MONTH(EvalStack &stack) {
    auto a = stack.pop().getValue();
    if (a.isError()) {
        stack.push(a);
        return;
    }
    if (a.getType() != VALUE_TYPE_DATE) {
        stack.push(Value::makeError());
        return;
    }

    stack.push(date::getMonth(a.getDouble()));
}

static void do_OPERATION_TYPE_DATE_GET_DAY(EvalStack &stack) {
    auto a = stack.pop().getValue();
    if (a.isError()) {
        stack.push(a);
        return;
    }
    if (a.getType() != VALUE_TYPE_DATE) {
        stack.push(Value::makeError());
        return;
    }

    stack.push(date::getDay(a.getDouble()));
}

static void do_OPERATION_TYPE_DATE_GET_HOURS(EvalStack &stack) {
    auto a = stack.pop().getValue();
    if (a.isError()) {
        stack.push(a);
        return;
    }
    if (a.getType() != VALUE_TYPE_DATE) {
        stack.push(Value::makeError());
        return;
    }

    stack.push(date::getHours(a.getDouble()));
}

static void do_OPERATION_TYPE_DATE_GET_MINUTES(EvalStack &stack) {
    auto a = stack.pop().getValue();
    if (a.isError()) {
        stack.push(a);
        return;
    }
    if (a.getType() != VALUE_TYPE_DATE) {
        stack.push(Value::makeError());
        return;
    }

    stack.push(date::getMinutes(a.getDouble()));
}

static void do_OPERATION_TYPE_DATE_GET_SECONDS(EvalStack &stack) {
    auto a = stack.pop().getValue();
    if (a.isError()) {
        stack.push(a);
        return;
    }
    if (a.getType() != VALUE_TYPE_DATE) {
        stack.push(Value::makeError());
        return;
    }

    stack.push(date::getSeconds(a.getDouble()));
}

static void do_OPERATION_TYPE_DATE_GET_MILLISECONDS(EvalStack &stack) {
    auto a = stack.pop().getValue();
    if (a.isError()) {
        stack.push(a);
        return;
    }
    if (a.getType() != VALUE_TYPE_DATE) {
        stack.push(Value::makeError());
        return;
    }

    stack.push(date::getMilliseconds(a.getDouble()));
}

static void do_OPERATION_TYPE_DATE_MAKE(EvalStack &stack) {
    // year, month, day, hours, minutes, seconds, milliseconds
    int parts[7];

    // all the operands are popped before any of them is checked
    Value values[7];
    for (int i = 0; i < 7; i++) {
        values[i] = stack.pop().getValue();
    }

    for (int i = 0; i < 7; i++) {
        if (values[i].isError()) {
            stack.push(values[i]);
            return;
        }
        int err;
        parts[i] = values[i].toInt32(&err);
        if (err) {
            stack.push(Value::makeError());
            return;
        }
    }

    auto date = (double)date::makeDate(parts[0], parts[1], parts[2], parts[3], parts[4], parts[5], parts[6]);
    stack.push(Value(date, VALUE_TYPE_DATE));
}

static void do_OPERATION_TYPE_MATH_SIN(EvalStack &stack) {
    auto a = stack.pop().getValue();
    if (a.isError()) {
        stack.push(a);
        return;
    }

    if (a.isDouble()) {
        stack.push(Value(sin(a.getDouble()), VALUE_TYPE_DOUBLE));
        return;
    }

    if (a.isFloat()) {
        stack.push(Value(sinf(a.toFloat()), VALUE_TYPE_FLOAT));
        return;
    }

    // an integer gives a double, as Studio types it
    if (a.isInt64() || a.isInt32OrLess()) {
        stack.push(Value(sin((double)a.toInt64()), VALUE_TYPE_DOUBLE));
        return;
    }

    stack.push(Value::makeError());
}

static void do_OPERATION_TYPE_MATH_COS(EvalStack &stack) {
    auto a = stack.pop().getValue();
    if (a.isError()) {
        stack.push(a);
        return;
    }

    if (a.isDouble()) {
        stack.push(Value(cos(a.getDouble()), VALUE_TYPE_DOUBLE));
        return;
    }

    if (a.isFloat()) {
        stack.push(Value(cosf(a.toFloat()), VALUE_TYPE_FLOAT));
        return;
    }

    // an integer gives a double, as Studio types it
    if (a.isInt64() || a.isInt32OrLess()) {
        stack.push(Value(cos((double)a.toInt64()), VALUE_TYPE_DOUBLE));
        return;
    }

    stack.push(Value::makeError());
}

static void do_OPERATION_TYPE_MATH_POW(EvalStack &stack) {
    auto baseValue = stack.pop().getValue();
    auto exponentValue = stack.pop().getValue();

    if (baseValue.isError()) {
        stack.push(Value::makeError());
        return;
    }
    if (!isNumber(baseValue)) {
        stack.push(Value::makeError());
        return;
    }

    if (exponentValue.isError()) {
        stack.push(Value::makeError());
        return;
    }
    if (!isNumber(exponentValue)) {
        stack.push(Value::makeError());
        return;
    }

    if (baseValue.isFloat() && (exponentValue.isFloat() || exponentValue.isInt32OrLess())) {
        int err;

        float base = baseValue.toFloat(&err);
        if (err) {
            stack.push(Value::makeError());
            return;
        }

        float exponent = exponentValue.toFloat(&err);
        if (err) {
            stack.push(Value::makeError());
            return;
        }

        float result = powf(base, exponent);

        stack.push(Value(result, VALUE_TYPE_FLOAT));
    } else {
        int err;

        double base = baseValue.toDouble(&err);
        if (err) {
            stack.push(Value::makeError());
            return;
        }

        double exponent = exponentValue.toDouble(&err);
        if (err) {
            stack.push(Value::makeError());
            return;
        }

        double result = pow(base, exponent);

        stack.push(Value(result, VALUE_TYPE_DOUBLE));
    }
}

static void do_OPERATION_TYPE_MATH_LOG(EvalStack &stack) {
    auto a = stack.pop().getValue();
    if (a.isError()) {
        stack.push(a);
        return;
    }

    if (a.isDouble()) {
        stack.push(Value(log(a.getDouble()), VALUE_TYPE_DOUBLE));
        return;
    }

    if (a.isFloat()) {
        stack.push(Value(logf(a.toFloat()), VALUE_TYPE_FLOAT));
        return;
    }

    // an integer gives a double, as Studio types it
    if (a.isInt64() || a.isInt32OrLess()) {
        stack.push(Value(log((double)a.toInt64()), VALUE_TYPE_DOUBLE));
        return;
    }

    stack.push(Value::makeError());
}

static void do_OPERATION_TYPE_MATH_LOG10(EvalStack &stack) {
    auto a = stack.pop().getValue();
    if (a.isError()) {
        stack.push(a);
        return;
    }

    if (a.isDouble()) {
        stack.push(Value(log10(a.getDouble()), VALUE_TYPE_DOUBLE));
        return;
    }

    if (a.isFloat()) {
        stack.push(Value(log10f(a.toFloat()), VALUE_TYPE_FLOAT));
        return;
    }

    // an integer gives a double, as Studio types it
    if (a.isInt64() || a.isInt32OrLess()) {
        stack.push(Value(log10((double)a.toInt64()), VALUE_TYPE_DOUBLE));
        return;
    }

    stack.push(Value::makeError());
}

static void do_OPERATION_TYPE_MATH_ABS(EvalStack &stack) {
    auto a = stack.pop().getValue();
    if (a.isError()) {
        stack.push(a);
        return;
    }

    if (a.isDouble()) {
        stack.push(Value(abs(a.getDouble()), VALUE_TYPE_DOUBLE));
        return;
    }

    if (a.isFloat()) {
        stack.push(Value(abs(a.toFloat()), VALUE_TYPE_FLOAT));
        return;
    }

    if (a.isInt64()) {
        auto value = a.getInt64();
        stack.push(Value(value < 0 ? wrappingNeg(value) : value, VALUE_TYPE_INT64));
        return;
    }

    if (a.isInt32OrLess() && !a.isBoolean()) {
        auto value = a.toInt64();
        stack.push(makeIntegerValue(value < 0 ? -value : value));
        return;
    }

    stack.push(Value::makeError());
}

static void do_OPERATION_TYPE_MATH_FLOOR(EvalStack &stack) {
    auto a = stack.pop().getValue();
    if (a.isError()) {
        stack.push(a);
        return;
    }

    if (isInteger(a)) {
        stack.push(a);
        return;
    }

    if (a.isDouble()) {
        stack.push(Value(floor(a.getDouble()), VALUE_TYPE_DOUBLE));
        return;
    }

    if (a.isFloat()) {
        stack.push(Value(floorf(a.toFloat()), VALUE_TYPE_FLOAT));
        return;
    }

    stack.push(Value::makeError());
}

static void do_OPERATION_TYPE_MATH_CEIL(EvalStack &stack) {
    auto a = stack.pop().getValue();
    if (a.isError()) {
        stack.push(a);
        return;
    }

    if (isInteger(a)) {
        stack.push(a);
        return;
    }

    if (a.isDouble()) {
        stack.push(Value(ceil(a.getDouble()), VALUE_TYPE_DOUBLE));
        return;
    }

    if (a.isFloat()) {
        stack.push(Value(ceilf(a.toFloat()), VALUE_TYPE_FLOAT));
        return;
    }

    stack.push(Value::makeError());
}

// Math.round of JavaScript: a half rounds up (round() of C rounds it away from
// zero)
static double roundHalfUp(double value) {
    double result = floor(value);
    if (value - result >= 0.5) {
        result += 1;
    }
    return result;
}

// Math.round with digits, as Studio defines it: the value is scaled by
// 10^numDigits in decimal (Number(value + "e" + numDigits)), so 1.005 rounds to
// 1.01 with 2 digits, although 1.005 * 100 is 100.49999999999999. The binary
// product differs from the decimal one by a few ulps, so it rounds the same
// except next to a half: only there the value is scaled as text, from the
// shortest text that reads back as the value (of a float for a float).
static double roundN(double value, int numDigits, bool isFloat) {
    double scale = pow(10.0, numDigits);
    double scaled = value * scale;

    // no fraction left to round from 2^52 up (also infinity and NaN)
    if (!(fabs(scaled) < 4503599627370496.0)) {
        return value;
    }

    double fraction = scaled - floor(scaled);
    double tolerance = fabs(scaled) * (isFloat ? 1e-7 : 1e-15);
    if (numDigits > 0 && fabs(fraction - 0.5) <= tolerance) {
        char text[32];
        for (int precision = 0; precision < (isFloat ? 9 : 17); precision++) {
            snprintf(text, sizeof(text), "%.*e", precision, value);
            if (isFloat ? strtof(text, nullptr) == (float)value : strtod(text, nullptr) == value) {
                break;
            }
        }
        char *exponent = strchr(text, 'e');
        snprintf(exponent, sizeof(text) - (exponent - text), "e%d", atoi(exponent + 1) + numDigits);
        scaled = strtod(text, nullptr);
    }

    return roundHalfUp(scaled) / scale;
}

static void do_OPERATION_TYPE_MATH_ROUND(EvalStack &stack) {
    auto numArgs = stack.pop().getInt();
    auto a = stack.pop().getValue();
    Value b;
    if (numArgs > 1) {
        b = stack.pop().getValue();
    }

    if (a.isError()) {
        stack.push(a);
        return;
    }

    if (b.isError()) {
        stack.push(b);
        return;
    }

    int numDigits = 0;
    if (numArgs > 1) {
        int err;
        numDigits = b.toInt32(&err);
        if (err || numDigits < 0) {
            stack.push(Value::makeError());
            return;
        }
    }

    if (isInteger(a)) {
        stack.push(a);
        return;
    }

    if (a.isDouble()) {
        stack.push(Value(roundN(a.getDouble(), numDigits, false), VALUE_TYPE_DOUBLE));
        return;
    }

    if (a.isFloat()) {
        stack.push(Value((float)roundN(a.getFloat(), numDigits, true), VALUE_TYPE_FLOAT));
        return;
    }

    stack.push(Value::makeError());
}

static void do_OPERATION_TYPE_MATH_MIN(EvalStack &stack) {
    auto numArgs = stack.pop().getInt();

    Value minValue;
    Value errorValue;

    // all the arguments are popped, also after an error
    for (int i = 0; i < numArgs; i++) {
        auto value = stack.pop().getValue();
        if (errorValue.isError()) {
            continue;
        }
        if (value.isError()) {
            errorValue = value;
            continue;
        }
        // a NaN argument is the result, like in JavaScript
        if (minValue.isNaNNumber()) {
            continue;
        }
        if (minValue.isUndefinedOrNull() || value.isNaNNumber() || compareOrder(value, minValue) == ORDER_LESS) {
            minValue = value;
        }
    }

    stack.push(errorValue.isError() ? errorValue : minValue);
}

static void do_OPERATION_TYPE_MATH_MAX(EvalStack &stack) {
    auto numArgs = stack.pop().getInt();

    Value maxValue;
    Value errorValue;

    // all the arguments are popped, also after an error
    for (int i = 0; i < numArgs; i++) {
        auto value = stack.pop().getValue();
        if (errorValue.isError()) {
            continue;
        }
        if (value.isError()) {
            errorValue = value;
            continue;
        }
        // a NaN argument is the result, like in JavaScript
        if (maxValue.isNaNNumber()) {
            continue;
        }
        if (maxValue.isUndefinedOrNull() || value.isNaNNumber() || compareOrder(value, maxValue) == ORDER_GREATER) {
            maxValue = value;
        }
    }

    stack.push(errorValue.isError() ? errorValue : maxValue);
}

// The String.* functions count characters (UTF-8 code points), not bytes, as
// String.codePointAt does. A character is a lead byte and its continuation
// bytes.
static const char *utf8NextChar(const char *str) {
    str++;
#if UTF8_SUPPORT
    while (((uint8_t)*str & 0xC0) == 0x80) {
        str++;
    }
#endif
    return str;
}

static int utf8Length(const char *str) {
    int length = 0;
    for (; *str; str = utf8NextChar(str)) {
        length++;
    }
    return length;
}

// the character at index, the end of the string past it
static const char *utf8CharAt(const char *str, int index) {
    for (; *str && index > 0; index--) {
        str = utf8NextChar(str);
    }
    return str;
}

static void do_OPERATION_TYPE_STRING_LENGTH(EvalStack &stack) {
    auto a = stack.pop().getValue();
    if (a.isError()) {
        stack.push(a);
        return;
    }

    const char *aStr = a.getString();
    if (!aStr) {
        stack.push(Value::makeError());
        return;
    }

    stack.push(Value(utf8Length(aStr), VALUE_TYPE_INT32));
}

static void do_OPERATION_TYPE_STRING_SUBSTRING(EvalStack &stack) {
    auto numArgs = stack.pop().getInt();

    Value strValue = stack.pop().getValue();
    Value startValue = stack.pop().getValue();
    Value endValue;
    if (numArgs == 3) {
        endValue = stack.pop().getValue();
    }

    if (strValue.isError()) {
        stack.push(strValue);
        return;
    }
    if (startValue.isError()) {
        stack.push(startValue);
        return;
    }
    if (endValue.isError()) {
        stack.push(endValue);
        return;
    }

    const char *str = strValue.getString();
    if (!str) {
        stack.push(Value::makeError());
        return;
    }

    int strLen = utf8Length(str);

    int err = 0;

    int start = startValue.toInt32(&err);
    if (err != 0) {
        stack.push(Value::makeError());
        return;
    }

    int end;
    if (endValue.getType() == VALUE_TYPE_UNDEFINED) {
        end = strLen;
    } else {
        end = endValue.toInt32(&err);
        if (err != 0) {
            stack.push(Value::makeError());
            return;
        }
    }

    if (start < 0) {
        start = 0;
    } else if (start > strLen) {
        start = strLen;
    }

    if (end < 0) {
        end = 0;
    } else if (end > strLen) {
        end = strLen;
    }

    // like in JavaScript, start > end is the same as end, start
    if (start > end) {
        int temp = start;
        start = end;
        end = temp;
    }

    if (start < end) {
        const char *startChar = utf8CharAt(str, start);
        const char *endChar = utf8CharAt(startChar, end - start);
        Value resultValue = Value::makeStringRef(startChar, (int)(endChar - startChar), 0x203b08a2);
        pushAllocated(stack, resultValue);
        return;
    }

    stack.push(Value("", VALUE_TYPE_STRING));
}

static void do_OPERATION_TYPE_STRING_FIND(EvalStack &stack) {
    auto a = stack.pop().getValue();
    auto b = stack.pop().getValue();

    if (a.isError()) {
        stack.push(a);
        return;
    }
    if (b.isError()) {
        stack.push(b);
        return;
    }

    Value aStr = a.toString(0xf616bf4d);
    Value bStr = b.toString(0x81229133);
    if (!aStr.getString() || !bStr.getString()) {
        stack.push(Value(-1, VALUE_TYPE_INT32));
        return;
    }

    const char *pos = strstr(aStr.getString(), bStr.getString());
    if (pos) {
        int index = 0;
        for (const char *str = aStr.getString(); str < pos; str = utf8NextChar(str)) {
            index++;
        }
        stack.push(Value(index, VALUE_TYPE_INT32));
        return;
    }

    stack.push(Value(-1, VALUE_TYPE_INT32));
}

typedef enum {
    length_none,
    length_hh,
    length_h,
    length_l,
    length_ll,
    length_j,
    length_z,
    length_t,
    length_L
} FormatLength;

// Finds the conversion of a String.format format: there must be exactly one,
// "%[flags][width][.precision][length]specifier" ("%%" is not a conversion).
// '*' width/precision and the specifiers n and p are not supported.
static bool parseFormat(const char *format, FormatLength &length, char &specifier) {
    int numConversions = 0;

    for (const char *p = format; *p; p++) {
        if (*p != '%') {
            continue;
        }

        p++;
        if (*p == '%') {
            continue;
        }

        while (*p && strchr("-+ #0", *p)) {
            p++;
        }
        while (*p >= '0' && *p <= '9') {
            p++;
        }
        if (*p == '.') {
            p++;
            while (*p >= '0' && *p <= '9') {
                p++;
            }
        }

        FormatLength conversionLength = length_none;
        if (p[0] == 'h' && p[1] == 'h') {
            conversionLength = length_hh;
            p += 2;
        } else if (p[0] == 'l' && p[1] == 'l') {
            conversionLength = length_ll;
            p += 2;
        } else if (*p == 'h') {
            conversionLength = length_h;
            p++;
        } else if (*p == 'l') {
            conversionLength = length_l;
            p++;
        } else if (*p == 'j') {
            conversionLength = length_j;
            p++;
        } else if (*p == 'z') {
            conversionLength = length_z;
            p++;
        } else if (*p == 't') {
            conversionLength = length_t;
            p++;
        } else if (*p == 'L') {
            conversionLength = length_L;
            p++;
        }

        if (!*p || !strchr("diuoxXfFeEgGaAcs", *p)) {
            return false;
        }

        length = conversionLength;
        specifier = *p;
        numConversions++;
    }

    return numConversions == 1;
}

// Formats the value with the format, the value is converted to the C type of the
// conversion (an integer conversion of a float truncates, like JavaScript's
// parseInt). Returns the snprintf result, -1 if the value can't be converted.
static int do_string_format(const char *format, FormatLength length, char specifier, const Value &value, char *result, size_t resultSize) {
    int err = 0;

    if (specifier == 'd' || specifier == 'i') {
        int64_t v = value.toInt64(&err);
        if (err) {
            return -1;
        }
        switch (length) {
        case length_none: return snprintf(result, resultSize, format, (int)v);
        case length_hh: return snprintf(result, resultSize, format, (signed char)v);
        case length_h: return snprintf(result, resultSize, format, (short)v);
        case length_l: return snprintf(result, resultSize, format, (long)v);
        case length_ll: return snprintf(result, resultSize, format, (long long)v);
        case length_j: return snprintf(result, resultSize, format, (intmax_t)v);
        case length_z: return snprintf(result, resultSize, format, (size_t)v);
        case length_t: return snprintf(result, resultSize, format, (ptrdiff_t)v);
        default: return -1;
        }
    }

    if (specifier == 'u' || specifier == 'o' || specifier == 'x' || specifier == 'X') {
        int64_t v = value.toInt64(&err);
        if (err) {
            return -1;
        }
        switch (length) {
        case length_none: return snprintf(result, resultSize, format, (unsigned int)v);
        case length_hh: return snprintf(result, resultSize, format, (unsigned char)v);
        case length_h: return snprintf(result, resultSize, format, (unsigned short)v);
        case length_l: return snprintf(result, resultSize, format, (unsigned long)v);
        case length_ll: return snprintf(result, resultSize, format, (unsigned long long)v);
        case length_j: return snprintf(result, resultSize, format, (uintmax_t)v);
        case length_z: return snprintf(result, resultSize, format, (size_t)v);
        case length_t: return snprintf(result, resultSize, format, (ptrdiff_t)v);
        default: return -1;
        }
    }

    if (strchr("fFeEgGaA", specifier)) {
        double v = value.toDouble(&err);
        if (err) {
            return -1;
        }
        if (length == length_none || length == length_l) {
            return snprintf(result, resultSize, format, v);
        }
        if (length == length_L) {
            return snprintf(result, resultSize, format, (long double)v);
        }
        return -1;
    }

    if (specifier == 'c') {
        int32_t v = value.toInt32(&err);
        if (err || length != length_none) {
            return -1;
        }
        return snprintf(result, resultSize, format, (int)v);
    }

    // 's'
    if (length != length_none) {
        return -1;
    }
    Value str = value.toString(0x5e6b2b1c);
    if (!str.isString()) {
        return -1;
    }
    return snprintf(result, resultSize, format, str.getString());
}

static void do_OPERATION_TYPE_STRING_FORMAT(EvalStack &stack) {
    auto a = stack.pop().getValue();
    auto b = stack.pop().getValue();

    if (a.isError()) {
        stack.push(a);
        return;
    }

    if (b.isError()) {
        stack.push(b);
        return;
    }

    if (!a.isString()) {
        stack.push(Value::makeError());
        return;
    }

#if defined(EEZ_DASHBOARD_API)
    if (stack.flowState->assets->assetsType == ASSETS_TYPE_DASHBOARD) {
        stack.push(operationStringFormat(a.getString(), &b));
    } else {
#endif

    const char *format = a.getString();

    FormatLength length;
    char specifier;
    if (!parseFormat(format, length, specifier)) {
        stack.push(Value::makeError());
        return;
    }

    // the result is formatted into a stack buffer, a longer result again into a
    // heap buffer of its length
    char buffer[128];
    int resultStrLen = do_string_format(format, length, specifier, b, buffer, sizeof(buffer));
    if (resultStrLen < 0) {
        stack.push(Value::makeError());
        return;
    }

    if ((size_t)resultStrLen < sizeof(buffer)) {
        pushAllocated(stack, Value::makeStringRef(buffer, -1, 0x1e1227fd));
    } else {
        char *resultStr = (char *)eez::alloc(resultStrLen + 1, 0x987ee4eb);
        if (!resultStr) {
            stack.push(Value::makeError());
            return;
        }
        do_string_format(format, length, specifier, b, resultStr, resultStrLen + 1);

        pushAllocated(stack, Value::makeStringRef(resultStr, -1, 0x1e1227fd));

        eez::free(resultStr);
    }

#if defined(EEZ_DASHBOARD_API)
    }
#endif
}

static void do_OPERATION_TYPE_STRING_FORMAT_PREFIX(EvalStack &stack) {
    auto a = stack.pop().getValue();
    auto b = stack.pop().getValue();
    auto c = stack.pop().getValue();

    if (a.isError()) {
        stack.push(a);
        return;
    }
    if (b.isError()) {
        stack.push(b);
        return;
    }
    if (c.isError()) {
        stack.push(c);
        return;
    }

    if (!a.isString()) {
        stack.push(Value::makeError());
        return;
    }

#if defined(EEZ_DASHBOARD_API)
    stack.push(operationStringFormatPrefix(a.getString(), &b, &c));
#else
    stack.push(Value::makeError());
    return;
#endif
}

static void do_OPERATION_TYPE_STRING_PAD_START(EvalStack &stack) {
    auto a = stack.pop().getValue();
    auto b = stack.pop().getValue();
    auto c = stack.pop().getValue();

    if (a.isError()) {
        stack.push(a);
        return;
    }
    if (b.isError()) {
        stack.push(b);
        return;
    }
    if (c.isError()) {
        stack.push(c);
        return;
    }

    auto str = a.toString(0xcf6aabe6);
    if (!str.getString()) {
        stack.push(Value::makeError());
        return;
    }
    int strLen = utf8Length(str.getString());

    int err;
    int targetLength = b.toInt32(&err);
    if (err) {
        stack.push(Value::makeError());
        return;
    }
    if (targetLength < strLen) {
        targetLength = strLen;
    }

    auto padStr = c.toString(0x81353bd7);
    const char *pad = padStr.getString();
    if (!pad) {
        stack.push(Value::makeError());
        return;
    }

    // nothing to pad, or nothing to pad with: the string as it is
    if (targetLength == strLen || !*pad) {
        stack.push(str);
        return;
    }

    // the pad string repeated, cut after the characters to fill
    int numFillChars = targetLength - strLen;
    int padLen = utf8Length(pad);
    uint64_t fillSize = (uint64_t)(numFillChars / padLen) * strlen(pad) +
        (utf8CharAt(pad, numFillChars % padLen) - pad);

    size_t strSize = strlen(str.getString());
    if (fillSize + strSize > INT32_MAX) {
        stack.push(Value::makeError());
        return;
    }

    char *resultStr;
    Value resultValue = Value::makeStringRefBuffer((int)(fillSize + strSize), 0xf43b14dd, &resultStr);
    if (!resultStr) {
        stack.push(Value::makeError());
        return;
    }

    for (size_t i = 0, padIndex = 0; i < fillSize; i++, padIndex++) {
        if (!pad[padIndex]) {
            padIndex = 0;
        }
        resultStr[i] = pad[padIndex];
    }
    memcpy(resultStr + fillSize, str.getString(), strSize + 1);

    stack.push(resultValue);
}

static void do_OPERATION_TYPE_STRING_SPLIT(EvalStack &stack) {
    auto strValue = stack.pop().getValue();
    auto delimValue = stack.pop().getValue();

    if (strValue.isError()) {
        stack.push(strValue);
        return;
    }
    if (delimValue.isError()) {
        stack.push(delimValue);
        return;
    }

    auto str = strValue.getString();
    if (!str) {
        stack.push(Value::makeError());
        return;
    }

    auto delim = delimValue.getString();
    if (!delim) {
        stack.push(Value::makeError());
        return;
    }

    // like in JavaScript: the parts between the separators, also the empty
    // ones; an empty separator splits the string into its characters (an
    // empty string into no parts)
    size_t delimLen = strlen(delim);

    int arraySize;
    if (delimLen == 0) {
        arraySize = utf8Length(str);
    } else {
        arraySize = 1;
        for (const char *found = strstr(str, delim); found; found = strstr(found + delimLen, delim)) {
            arraySize++;
        }
    }

    auto arrayValue = Value::makeArrayRef(arraySize, VALUE_TYPE_STRING, 0xe82675d4);
    if (allocationFailed(arrayValue)) {
        stack.push(Value::makeError());
        return;
    }
    auto array = arrayValue.getArray();

    const char *part = str;
    for (int i = 0; i < arraySize; i++) {
        const char *partEnd;
        if (delimLen == 0) {
            partEnd = utf8NextChar(part);
        } else {
            partEnd = strstr(part, delim);
            if (!partEnd) {
                partEnd = part + strlen(part);
            }
        }

        auto element = Value::makeStringRef(part, (int)(partEnd - part), 0x45209ec0);
        if (allocationFailed(element)) {
            stack.push(Value::makeError());
            return;
        }
        array->values[i] = element;

        if (i + 1 < arraySize) {
            part = partEnd + delimLen;
        }
    }

    stack.push(arrayValue);
}

static void do_OPERATION_TYPE_STRING_FROM_CODE_POINT(EvalStack &stack) {
    Value charCodeValue = stack.pop().getValue();
    if (charCodeValue.isError()) {
        stack.push(charCodeValue);
        return;
    }

    int err = 0;
    int32_t charCode = charCodeValue.toInt32(&err);
    // not a code point: a RangeError in JavaScript
    if (err != 0 || charCode < 0 || charCode > 0x10FFFF) {
        stack.push(Value::makeError());
        return;
    }

    char str[16] = {0};

    utf8catcodepoint(str, charCode, sizeof(str));

    Value resultValue = Value::makeStringRef(str, (int)strlen(str), 0x02c2e778);
    pushAllocated(stack, resultValue);
    return;
}

static void do_OPERATION_TYPE_STRING_CODE_POINT_AT(EvalStack &stack) {
    auto strValue = stack.pop().getValue();
    Value indexValue = stack.pop().getValue();

    if (strValue.isError()) {
        stack.push(strValue);
        return;
    }
    if (indexValue.isError()) {
        stack.push(indexValue);
        return;
    }

    utf8_int32_t codePoint = 0;

    const char *str = strValue.getString();
    if (str) {
        int index = indexValue.toInt32();
        if (index >= 0) {
            do {
                str = utf8codepoint(str, &codePoint);
            } while (codePoint && --index >= 0);
        }
    }

    stack.push(Value((int)codePoint, VALUE_TYPE_INT32));

    return;
}

static void do_OPERATION_TYPE_ARRAY_LENGTH(EvalStack &stack) {
    auto a = stack.pop().getValue();
    if (a.isError()) {
        stack.push(a);
        return;
    }

    if (a.isArray()) {
        auto array = a.getArray();
        stack.push(Value(array->arraySize, VALUE_TYPE_UINT32));
        return;
    }

    if (a.isDynamicArray()) {
        stack.push(Value(a.getDynamicArray()->arraySize, VALUE_TYPE_UINT32));
        return;
    }

    if (a.isBlob()) {
        auto blobRef = a.getBlob();
        stack.push(Value(blobRef->len, VALUE_TYPE_UINT32));
        return;
    }

#if defined(EEZ_DASHBOARD_API)
    if (a.isJson()) {
        int length = operationJsonArrayLength(a.getInt());
        if (length >= 0) {
            stack.push(Value(length, VALUE_TYPE_UINT32));
            return;
        }
    }
#endif

    stack.push(Value::makeError());
}

// an index of Array.slice, like in JavaScript: a negative index counts from the
// end, the result is in 0..length
static int sliceIndex(int index, int length) {
    if (index < 0) {
        index += length;
        return index < 0 ? 0 : index;
    }
    return index > length ? length : index;
}

static void do_OPERATION_TYPE_ARRAY_SLICE(EvalStack &stack) {
    auto numArgs = stack.pop().getInt();

    auto arrayValue = stack.pop().getValue();
    Value fromValue;
    if (numArgs > 1) {
        fromValue = stack.pop().getValue();
    }
    Value toValue;
    if (numArgs > 2) {
        toValue = stack.pop().getValue();
    }

    if (arrayValue.isError()) {
        stack.push(arrayValue);
        return;
    }

    int from = 0;
    if (numArgs > 1) {
        if (fromValue.isError()) {
            stack.push(fromValue);
            return;
        }

        int err;
        from = fromValue.toInt32(&err);
        if (err) {
            stack.push(Value::makeError());
            return;
        }
    }

    int to = INT32_MAX;
    if (numArgs > 2) {
        if (toValue.isError()) {
            stack.push(toValue);
            return;
        }
        int err;
        to = toValue.toInt32(&err);
        if (err) {
            stack.push(Value::makeError());
            return;
        }
    }

    int length;
#if defined(EEZ_DASHBOARD_API)
    if (arrayValue.isJson()) {
        length = operationJsonArrayLength(arrayValue.getInt());
        if (length < 0) {
            stack.push(Value::makeError());
            return;
        }
    } else
#endif
    if (arrayValue.isArray()) {
        length = (int)arrayValue.getArray()->arraySize;
    } else {
        stack.push(Value::makeError());
        return;
    }

    from = sliceIndex(from, length);
    to = sliceIndex(to, length);
    if (to < from) {
        to = from;
    }

#if defined(EEZ_DASHBOARD_API)
    if (arrayValue.isJson()) {
        stack.push(operationJsonArraySlice(arrayValue.getInt(), from, to));
        return;
    }
#endif

    auto array = arrayValue.getArray();

    auto resultArrayValue = Value::makeArrayRef(to - from, array->arrayType, 0xe2d78c65);
    if (allocationFailed(resultArrayValue)) {
        stack.push(Value::makeError());
        return;
    }
    auto resultArray = resultArrayValue.getArray();

    for (int elementIndex = from; elementIndex < to; elementIndex++) {
        resultArray->values[elementIndex - from] = array->values[elementIndex];
    }

    stack.push(resultArrayValue);
}

static void do_OPERATION_TYPE_ARRAY_ALLOCATE(EvalStack &stack) {
    auto sizeValue = stack.pop();
    if (sizeValue.isError()) {
        stack.push(sizeValue);
        return;
    }
    int err;
    auto size = sizeValue.toInt32(&err);
    if (err || size < 0) {
        stack.push(Value::makeError());
        return;
    }

    auto resultArrayValue = Value::makeArrayRef(size, defs_v3::ARRAY_TYPE_ANY, 0xe2d78c65);

    pushAllocated(stack, resultArrayValue);
}

static void do_OPERATION_TYPE_ARRAY_APPEND(EvalStack &stack) {
    auto arrayValue = stack.pop().getValue();
    auto value = stack.pop().getValue();

    if (arrayValue.isError()) {
        stack.push(arrayValue);
        return;
    }
    if (value.isError()) {
        stack.push(value);
        return;
    }

#if defined(EEZ_DASHBOARD_API)
    if (arrayValue.isJson()) {
        stack.push(operationJsonArrayAppend(arrayValue.getInt(), &value));
        return;
    }
#endif

    if (!arrayValue.isArray()) {
        stack.push(Value::makeError());
        return;
    }

    auto array = arrayValue.getArray();
    auto resultArrayValue = Value::makeArrayRef(array->arraySize + 1, array->arrayType, 0x664c3199);
    if (allocationFailed(resultArrayValue)) {
        stack.push(Value::makeError());
        return;
    }
    auto resultArray = resultArrayValue.getArray();

    for (uint32_t elementIndex = 0; elementIndex < array->arraySize; elementIndex++) {
        resultArray->values[elementIndex] = array->values[elementIndex];
    }

    resultArray->values[array->arraySize] = value;

    stack.push(resultArrayValue);
}

static void do_OPERATION_TYPE_ARRAY_INSERT(EvalStack &stack) {
    auto arrayValue = stack.pop().getValue();
    auto positionValue = stack.pop().getValue();
    auto value = stack.pop().getValue();

    if (arrayValue.isError()) {
        stack.push(arrayValue);
        return;
    }
    if (positionValue.isError()) {
        stack.push(positionValue);
        return;
    }
    if (value.isError()) {
        stack.push(value);
        return;
    }

    int err;
    auto position = positionValue.toInt32(&err);
    if (err != 0) {
        stack.push(Value::makeError());
        return;
    }
#if defined(EEZ_DASHBOARD_API)
    if (arrayValue.isJson()) {
        stack.push(operationJsonArrayInsert(arrayValue.getInt(), position, &value));
        return;
    }
#endif

    if (!arrayValue.isArray()) {
        stack.push(Value::makeError());
        return;
    }

    auto array = arrayValue.getArray();
    auto resultArrayValue = Value::makeArrayRef(array->arraySize + 1, array->arrayType, 0xc4fa9cd9);
    if (allocationFailed(resultArrayValue)) {
        stack.push(Value::makeError());
        return;
    }
    auto resultArray = resultArrayValue.getArray();

    if (position < 0) {
        position = 0;
    } else if ((uint32_t)position > array->arraySize) {
        position = array->arraySize;
    }

    for (uint32_t elementIndex = 0; (int)elementIndex < position; elementIndex++) {
        resultArray->values[elementIndex] = array->values[elementIndex];
    }

    resultArray->values[position] = value;

    for (uint32_t elementIndex = position; elementIndex < array->arraySize; elementIndex++) {
        resultArray->values[elementIndex + 1] = array->values[elementIndex];
    }

    stack.push(resultArrayValue);
}

static void do_OPERATION_TYPE_ARRAY_REMOVE(EvalStack &stack) {
    auto arrayValue = stack.pop().getValue();
    auto positionValue = stack.pop().getValue();

    if (arrayValue.isError()) {
        stack.push(arrayValue);
        return;
    }
    if (positionValue.isError()) {
        stack.push(positionValue);
        return;
    }

    int err;
    auto position = positionValue.toInt32(&err);
    if (err != 0) {
        stack.push(Value::makeError());
        return;
    }

#if defined(EEZ_DASHBOARD_API)
    if (arrayValue.isJson()) {
        stack.push(operationJsonArrayRemove(arrayValue.getInt(), position));
        return;
    }
#endif

    if (!arrayValue.isArray()) {
        stack.push(Value::makeError());
        return;
    }

    auto array = arrayValue.getArray();

    if (position >= 0 && position < (int32_t)array->arraySize) {
        auto resultArrayValue = Value::makeArrayRef(array->arraySize - 1, array->arrayType, 0x40e9bb4b);
        if (allocationFailed(resultArrayValue)) {
            stack.push(Value::makeError());
            return;
        }
        auto resultArray = resultArrayValue.getArray();

        for (uint32_t elementIndex = 0; (int)elementIndex < position; elementIndex++) {
            resultArray->values[elementIndex] = array->values[elementIndex];
        }

        for (uint32_t elementIndex = position + 1; elementIndex < array->arraySize; elementIndex++) {
            resultArray->values[elementIndex - 1] = array->values[elementIndex];
        }

        stack.push(resultArrayValue);
    } else {
        // out of bounds error
        stack.push(Value::makeError());
    }
}

static void do_OPERATION_TYPE_ARRAY_CLONE(EvalStack &stack) {
    auto arrayValue = stack.pop().getValue();
    if (arrayValue.isError()) {
        stack.push(arrayValue);
        return;
    }

    auto resultArray = arrayValue.clone();

    stack.push(resultArray);
}

static bool arrayIsEqual(const Value &a1, const Value &b1) {
    auto a = a1.getValue();
    auto b = b1.getValue();

    if (a.isArray() && b.isArray()) {
        auto aArray = a.getArray();
        auto bArray = b.getArray();

        if (aArray->arraySize != bArray->arraySize) {
            return false;
        }

        for (uint32_t elementIndex = 0; elementIndex < aArray->arraySize; elementIndex++) {
            if (!arrayIsEqual(aArray->values[elementIndex], bArray->values[elementIndex])) {
                return false;
            }
        }

        return true;
    }

    if (a.isArray() != b.isArray()) {
        return false;
    }

    return is_equal(a, b);
}

static void do_OPERATION_TYPE_ARRAY_IS_EQUAL(EvalStack &stack) {
    auto b = stack.pop().getValue();
    auto a = stack.pop().getValue();

    if (a.isError()) {
        stack.push(a);
        return;
    }

    if (b.isError()) {
        stack.push(b);
        return;
    }

    stack.push(Value(arrayIsEqual(a, b), VALUE_TYPE_BOOLEAN));
}

static void do_OPERATION_TYPE_LVGL_METER_TICK_INDEX(EvalStack &stack) {
    stack.push(g_eezFlowLvlgMeterTickIndex);
}

static void do_OPERATION_TYPE_LVGL_COLOR_DARKEN(EvalStack &stack) {
#if defined(EEZ_FOR_LVGL)
    Value color = stack.pop().getValue();
    Value level = stack.pop().getValue();

    if (!color.isInt32OrLess() || !level.isInt32OrLess()) {
        stack.push(Value::makeError());
        return;        
    }

    auto adjustedColor = lv_color_darken(lv_color_hex(color.getUInt32()), (uint8_t)level.getUInt32());

#if LVGL_VERSION_MAJOR >= 9
    uint32_t result = lv_color_to_u32(adjustedColor);
#else
    uint32_t result = lv_color_to32(adjustedColor);
#endif
    
    stack.push(Value(result, VALUE_TYPE_UINT32));
#else
    stack.push(Value::makeError());
#endif
}

static void do_OPERATION_TYPE_LVGL_COLOR_LIGHTEN(EvalStack &stack) {
#if defined(EEZ_FOR_LVGL)
    Value color = stack.pop().getValue();
    Value level = stack.pop().getValue();

    if (!color.isInt32OrLess() || !level.isInt32OrLess()) {
        stack.push(Value::makeError());
        return;        
    }

    auto adjustedColor = lv_color_lighten(lv_color_hex(color.getUInt32()), (uint8_t)level.getUInt32());

#if LVGL_VERSION_MAJOR >= 9
    uint32_t result = lv_color_to_u32(adjustedColor);
#else
    uint32_t result = lv_color_to32(adjustedColor);
#endif
    
    stack.push(Value(result, VALUE_TYPE_UINT32));
#else
    stack.push(Value::makeError());
#endif
}

static void do_OPERATION_TYPE_CRYPTO_SHA256(EvalStack &stack) {
#if EEZ_FOR_LVGL_SHA256_OPTION
    auto value = stack.pop().getValue();
    if (value.isError()) {
        stack.push(value);
        return;
    }

    const uint8_t *data;
    uint32_t dataLen;

    if (value.isString()) {
        const char *str = value.getString();
        data = (uint8_t *)str;
        dataLen = (uint32_t)strlen(str);
    } else if (value.isBlob()) {
        auto blobRef = value.getBlob();
        data = blobRef->blob;
        dataLen = blobRef->len;
    } else {
        stack.push(Value::makeError());
        return;
    }

    BYTE buf[SHA256_BLOCK_SIZE];
    SHA256_CTX ctx;
    sha256_init(&ctx);
	sha256_update(&ctx, data, dataLen);
	sha256_final(&ctx, buf);

    auto result = Value::makeBlobRef(buf, SHA256_BLOCK_SIZE, 0x1f0c0c0c);

    pushAllocated(stack, result);
#else
    stack.push(Value::makeError());
#endif
}

static void do_OPERATION_TYPE_BLOB_ALLOCATE(EvalStack &stack) {
    auto sizeValue = stack.pop();
    if (sizeValue.isError()) {
        stack.push(sizeValue);
        return;
    }
    int err;
    auto size = sizeValue.toInt32(&err);
    if (err || size < 0) {
        stack.push(Value::makeError());
        return;
    }

    auto result = Value::makeBlobRef(nullptr, size, 0xd3de43f1);

    pushAllocated(stack, result);
}

static void do_OPERATION_TYPE_BLOB_TO_STRING(EvalStack &stack) {
#if defined(EEZ_DASHBOARD_API)
    auto blobValue = stack.pop().getValue();

    if (blobValue.isError()) {
        stack.push(blobValue);
        return;
    }

    if (!blobValue.isBlob()) {
        stack.push(Value::makeError());
        return;
    }

    auto blobRef = blobValue.getBlob();

    stack.push(operationBlobToString(blobRef->blob, blobRef->len));
#else
    stack.push(Value::makeError());
#endif
}

static void do_OPERATION_TYPE_JSON_GET(EvalStack &stack) {
#if defined(EEZ_DASHBOARD_API)
    auto jsonValue = stack.pop().getValue();
    auto propertyValue = stack.pop();

    if (jsonValue.isError()) {
        stack.push(jsonValue);
        return;
    }

    if (jsonValue.type != VALUE_TYPE_JSON) {
        stack.push(Value::makeError());
        return;
    }

    if (propertyValue.isError()) {
        stack.push(propertyValue);
        return;
    }

    pushAllocated(stack, Value::makeJsonMemberRef(jsonValue, propertyValue.toString(0xc73d02e7), 0xebcc230a));
#else
    stack.push(Value::makeError());
#endif
}

static void do_OPERATION_TYPE_JSON_CLONE(EvalStack &stack) {
#if defined(EEZ_DASHBOARD_API)
    auto jsonValue = stack.pop().getValue();

    if (jsonValue.isError()) {
        stack.push(jsonValue);
        return;
    }

    if (jsonValue.type != VALUE_TYPE_JSON) {
        stack.push(Value::makeError());
        return;
    }

    stack.push(operationJsonClone(jsonValue.getInt()));
#else
    stack.push(Value::makeError());
#endif
}

static void do_OPERATION_TYPE_EVENT_GET_CODE(EvalStack &stack) {
#if defined(EEZ_FOR_LVGL)
    auto eventValue = stack.pop().getValue();
    if (eventValue.type != VALUE_TYPE_EVENT) {
        stack.push(Value::makeError());
        return;
    }
    auto event = eventValue.getLVGLEventRef();

    stack.push(Value(event->code, VALUE_TYPE_UINT32));
#else
    stack.push(Value::makeError());
#endif
}

static void do_OPERATION_TYPE_EVENT_GET_CURRENT_TARGET(EvalStack &stack) {
#if defined(EEZ_FOR_LVGL)
    auto eventValue = stack.pop().getValue();
    if (eventValue.type != VALUE_TYPE_EVENT) {
        stack.push(Value::makeError());
        return;
    }
    auto event = eventValue.getLVGLEventRef();

    stack.push(Value(event->currentTarget, VALUE_TYPE_WIDGET));
#else
    stack.push(Value::makeError());
#endif
}

static void do_OPERATION_TYPE_EVENT_GET_TARGET(EvalStack &stack) {
#if defined(EEZ_FOR_LVGL)
    auto eventValue = stack.pop().getValue();
    if (eventValue.type != VALUE_TYPE_EVENT) {
        stack.push(Value::makeError());
        return;
    }
    auto event = eventValue.getLVGLEventRef();

    stack.push(Value(event->target, VALUE_TYPE_WIDGET));
#else
    stack.push(Value::makeError());
#endif
}

static void do_OPERATION_TYPE_EVENT_GET_USER_DATA(EvalStack &stack) {
#if defined(EEZ_FOR_LVGL)
    auto eventValue = stack.pop().getValue();
    if (eventValue.type != VALUE_TYPE_EVENT) {
        stack.push(Value::makeError());
        return;
    }
    auto event = eventValue.getLVGLEventRef();

    stack.push(Value((int)event->userData, VALUE_TYPE_INT32));
#else
    stack.push(Value::makeError());
#endif
}

static void do_OPERATION_TYPE_EVENT_GET_KEY(EvalStack &stack) {
#if defined(EEZ_FOR_LVGL)
    auto eventValue = stack.pop().getValue();
    if (eventValue.type != VALUE_TYPE_EVENT) {
        stack.push(Value::makeError());
        return;
    }
    auto event = eventValue.getLVGLEventRef();

    stack.push(Value(event->key, VALUE_TYPE_UINT32));
#else
    stack.push(Value::makeError());
#endif
}

static void do_OPERATION_TYPE_EVENT_GET_GESTURE_DIR(EvalStack &stack) {
#if defined(EEZ_FOR_LVGL)
    auto eventValue = stack.pop().getValue();
    if (eventValue.type != VALUE_TYPE_EVENT) {
        stack.push(Value::makeError());
        return;
    }
    auto event = eventValue.getLVGLEventRef();

    stack.push(Value((int)event->gestureDir, VALUE_TYPE_INT32));
#else
    stack.push(Value::makeError());
#endif
}

static void do_OPERATION_TYPE_EVENT_GET_ROTARY_DIFF(EvalStack &stack) {
#if defined(EEZ_FOR_LVGL)
    auto eventValue = stack.pop().getValue();
    if (eventValue.type != VALUE_TYPE_EVENT) {
        stack.push(Value::makeError());
        return;
    }
    auto event = eventValue.getLVGLEventRef();

    stack.push(Value((int)event->rotaryDiff, VALUE_TYPE_INT32));
#else
    stack.push(Value::makeError());
#endif
}

static void do_OPERATION_TYPE_DIB_MODULE_FIELD(EvalStack &stack) {
    auto fieldIndexValue = stack.pop().getValue();
    // the error of BB3Module.checkIndex in the field index
    if (fieldIndexValue.isError()) {
        stack.push(fieldIndexValue);
        return;
    }
    uint16_t globalVariableIndex = fieldIndexValue.getUInt16();
    uint16_t slotIndex = (uint16_t)stack.flowState->assets->reserved;
    stack.push(Value((slotIndex << 16) | globalVariableIndex, VALUE_TYPE_MODULE_FIELD));
}

// BB3Module.checkIndex(index, count): an index of an element of a BB3 module
// field group computed at run time (ain[sel].range, the Studio compiler adds
// the field index of the element to the index of the group), checked as an
// array element index, so an index out of range doesn't reach another field.
static void do_OPERATION_TYPE_BB3_MODULE_CHECK_INDEX(EvalStack &stack) {
    auto indexValue = stack.pop().getValue();
    auto countValue = stack.pop().getValue();

    int err;
    auto index = indexValue.toInt32(&err);
    if (err) {
        stack.push(Value::makeError());
        stack.setErrorMessage("Integer value expected for module field group index");
        return;
    }

    if (index < 0 || index >= countValue.getInt()) {
        stack.push(Value::makeError());
        stack.setErrorMessage("Module field group index out of bounds");
        return;
    }

    stack.push(Value((int)index, VALUE_TYPE_INT32));
}

EvalOperation g_evalOperations[] = {
    /* 0 */ do_OPERATION_TYPE_ADD,
    /* 1 */ do_OPERATION_TYPE_SUB,
    /* 2 */ do_OPERATION_TYPE_MUL,
    /* 3 */ do_OPERATION_TYPE_DIV,
    /* 4 */ do_OPERATION_TYPE_MOD,
    /* 5 */ do_OPERATION_TYPE_LEFT_SHIFT,
    /* 6 */ do_OPERATION_TYPE_RIGHT_SHIFT,
    /* 7 */ do_OPERATION_TYPE_BINARY_AND,
    /* 8 */ do_OPERATION_TYPE_BINARY_OR,
    /* 9 */ do_OPERATION_TYPE_BINARY_XOR,
    /* 10 */ do_OPERATION_TYPE_EQUAL,
    /* 11 */ do_OPERATION_TYPE_NOT_EQUAL,
    /* 12 */ do_OPERATION_TYPE_LESS,
    /* 13 */ do_OPERATION_TYPE_GREATER,
    /* 14 */ do_OPERATION_TYPE_LESS_OR_EQUAL,
    /* 15 */ do_OPERATION_TYPE_GREATER_OR_EQUAL,
    /* 16 */ do_OPERATION_TYPE_LOGICAL_AND,
    /* 17 */ do_OPERATION_TYPE_LOGICAL_OR,
    /* 18 */ do_OPERATION_TYPE_UNARY_PLUS,
    /* 19 */ do_OPERATION_TYPE_UNARY_MINUS,
    /* 20 */ do_OPERATION_TYPE_BINARY_ONE_COMPLEMENT,
    /* 21 */ do_OPERATION_TYPE_NOT,
    /* 22 */ do_OPERATION_TYPE_CONDITIONAL,
    /* 23 */ do_OPERATION_TYPE_SYSTEM_GET_TICK,
    /* 24 */ do_OPERATION_TYPE_FLOW_INDEX,
    /* 25 */ do_OPERATION_TYPE_FLOW_IS_PAGE_ACTIVE,
    /* 26 */ do_OPERATION_TYPE_FLOW_PAGE_TIMELINE_POSITION,
    /* 27 */ do_OPERATION_TYPE_FLOW_MAKE_ARRAY_VALUE,
    /* 28 */ do_OPERATION_TYPE_FLOW_MAKE_ARRAY_VALUE,
    /* 29 */ do_OPERATION_TYPE_FLOW_LANGUAGES,
    /* 30 */ do_OPERATION_TYPE_FLOW_TRANSLATE,
    /* 31 */ do_OPERATION_TYPE_FLOW_PARSE_INTEGER,
    /* 32 */ do_OPERATION_TYPE_FLOW_PARSE_FLOAT,
    /* 33 */ do_OPERATION_TYPE_FLOW_PARSE_DOUBLE,
    /* 34 */ do_OPERATION_TYPE_DATE_NOW,
    /* 35 */ do_OPERATION_TYPE_DATE_TO_STRING,
    /* 36 */ do_OPERATION_TYPE_DATE_FROM_STRING,
    /* 37 */ do_OPERATION_TYPE_MATH_SIN,
    /* 38 */ do_OPERATION_TYPE_MATH_COS,
    /* 39 */ do_OPERATION_TYPE_MATH_LOG,
    /* 40 */ do_OPERATION_TYPE_MATH_LOG10,
    /* 41 */ do_OPERATION_TYPE_MATH_ABS,
    /* 42 */ do_OPERATION_TYPE_MATH_FLOOR,
    /* 43 */ do_OPERATION_TYPE_MATH_CEIL,
    /* 44 */ do_OPERATION_TYPE_MATH_ROUND,
    /* 45 */ do_OPERATION_TYPE_MATH_MIN,
    /* 46 */ do_OPERATION_TYPE_MATH_MAX,
    /* 47 */ do_OPERATION_TYPE_STRING_LENGTH,
    /* 48 */ do_OPERATION_TYPE_STRING_SUBSTRING,
    /* 49 */ do_OPERATION_TYPE_STRING_FIND,
    /* 50 */ do_OPERATION_TYPE_STRING_PAD_START,
    /* 51 */ do_OPERATION_TYPE_STRING_SPLIT,
    /* 52 */ do_OPERATION_TYPE_ARRAY_LENGTH,
    /* 53 */ do_OPERATION_TYPE_ARRAY_SLICE,
    /* 54 */ do_OPERATION_TYPE_ARRAY_ALLOCATE,
    /* 55 */ do_OPERATION_TYPE_ARRAY_APPEND,
    /* 56 */ do_OPERATION_TYPE_ARRAY_INSERT,
    /* 57 */ do_OPERATION_TYPE_ARRAY_REMOVE,
    /* 58 */ do_OPERATION_TYPE_ARRAY_CLONE,
    /* 59 */ do_OPERATION_TYPE_DATE_TO_LOCALE_STRING,
    /* 60 */ do_OPERATION_TYPE_DATE_GET_YEAR,
    /* 61 */ do_OPERATION_TYPE_DATE_GET_MONTH,
    /* 62 */ do_OPERATION_TYPE_DATE_GET_DAY,
    /* 63 */ do_OPERATION_TYPE_DATE_GET_HOURS,
    /* 64 */ do_OPERATION_TYPE_DATE_GET_MINUTES,
    /* 65 */ do_OPERATION_TYPE_DATE_GET_SECONDS,
    /* 66 */ do_OPERATION_TYPE_DATE_GET_MILLISECONDS,
    /* 67 */ do_OPERATION_TYPE_DATE_MAKE,
    /* 68 */ do_OPERATION_TYPE_MATH_POW,
    /* 69 */ do_OPERATION_TYPE_LVGL_METER_TICK_INDEX,
    /* 70 */ do_OPERATION_TYPE_FLOW_GET_BITMAP_INDEX,
    /* 71 */ do_OPERATION_TYPE_FLOW_TO_INTEGER,
    /* 72 */ do_OPERATION_TYPE_STRING_FROM_CODE_POINT,
    /* 73 */ do_OPERATION_TYPE_STRING_CODE_POINT_AT,
    /* 74 */ do_OPERATION_TYPE_CRYPTO_SHA256,
    /* 75 */ do_OPERATION_TYPE_BLOB_ALLOCATE,
    /* 76 */ do_OPERATION_TYPE_JSON_GET,
    /* 77 */ do_OPERATION_TYPE_JSON_CLONE,
    /* 78 */ do_OPERATION_TYPE_FLOW_GET_BITMAP_AS_DATA_URL,
    /* 79 */ do_OPERATION_TYPE_STRING_FORMAT,
    /* 80 */ do_OPERATION_TYPE_STRING_FORMAT_PREFIX,
    /* 81 */ do_OPERATION_TYPE_EVENT_GET_CODE,
    /* 82 */ do_OPERATION_TYPE_EVENT_GET_CURRENT_TARGET,
    /* 83 */ do_OPERATION_TYPE_EVENT_GET_TARGET,
    /* 84 */ do_OPERATION_TYPE_EVENT_GET_USER_DATA,
    /* 85 */ do_OPERATION_TYPE_EVENT_GET_KEY,
    /* 86 */ do_OPERATION_TYPE_EVENT_GET_GESTURE_DIR,
    /* 87 */ do_OPERATION_TYPE_EVENT_GET_ROTARY_DIFF,
    /* 88 */ do_OPERATION_TYPE_BLOB_TO_STRING,
    /* 89 */ do_OPERATION_TYPE_FLOW_THEMES,
    /* 90 */ do_OPERATION_TYPE_FLOW_GET_THEME_COLOR,
    /* 91 */ do_OPERATION_TYPE_LVGL_COLOR_DARKEN,
    /* 92 */ do_OPERATION_TYPE_LVGL_COLOR_LIGHTEN,
    /* 93 */ do_OPERATION_TYPE_ARRAY_IS_EQUAL,
    /* 94 */ do_OPERATION_TYPE_ARRAY_CLONE, // Struct.clone is same as Array.clone (internally, structs are stored as arrays)
    /* 95 */ do_OPERATION_TYPE_ARRAY_IS_EQUAL, // Struct.deepEqual is same as Array.deepEqual
    /* 96 */ do_OPERATION_TYPE_DIB_MODULE_FIELD,
    /* 97 */ do_OPERATION_TYPE_BB3_MODULE_CHECK_INDEX,
};

const uint32_t g_numEvalOperations = sizeof(g_evalOperations) / sizeof(g_evalOperations[0]);

} // namespace flow
} // namespace eez

