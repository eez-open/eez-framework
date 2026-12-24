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

#include <stdint.h>
#include <stdlib.h>

#include <eez/flow/private.h>
#include <eez/flow/yt_history.h>

#if defined(EEZ_FOR_LVGL)
#ifdef LV_LVGL_H_INCLUDE_SIMPLE
#include "lvgl.h"
#else
#include "lvgl/lvgl.h"
#endif
#endif

namespace eez {
namespace flow {

// The pages of ShowPage. The animation, how the page comes in, is a
// gui::PageAnimation (in an LVGL project animType is of LVGL, speed and delay
// are in ms).
extern void (*replacePageHook)(int16_t pageId, uint32_t animType, uint32_t speed, uint32_t delay);
// ShowPage with the mode "Push": the page goes on the page stack
extern void (*pushPageHook)(int16_t pageId, int16_t animation);
// ShowPage with the mode "Set": the page stack is cleared, the page is the only one
extern void (*setPageHook)(int16_t pageId, int16_t animation);
extern void (*showKeyboardHook)(Value label, Value initialText, Value minChars, Value maxChars, bool isPassword, void(*onOk)(char *), void(*onCancel)());
extern void (*showKeypadHook)(Value label, Value initialValue, Value min, Value max, Unit unit, float precision, void(*onOk)(float), void(*onCancel)());
// an End component outside an action flow (e.g. in a page flow) or a flow error
// that nothing catches (after onFlowErrorHook), in flowState: the host decides
// what stops, e.g. by flowState->assets (the main assets or external assets)
extern void (*stopScriptHook)(FlowState *flowState);

extern void (*scpiComponentInitHook)();

extern void (*startToDebuggerMessageHook)();
extern void (*writeDebuggerBufferHook)(const char *buffer, uint32_t length);
extern void (*finishToDebuggerMessageHook)();
extern void (*onDebuggerInputAvailableHook)();

#if defined(EEZ_FOR_LVGL)
extern lv_obj_t *(*getLvglObjectFromIndexHook)(int32_t index);
extern lv_group_t *(*getLvglGroupFromIndexHook)(int32_t index);

extern int32_t (*getLvglScreenByNameHook)(const char *name);
extern int32_t (*getLvglObjectByNameHook)(const char *name);
extern int32_t (*getLvglGroupByNameHook)(const char *name);
extern int32_t (*getLvglStyleByNameHook)(const char *name);
extern const void *(*getLvglImageByNameHook)(const char *name);
extern const void *(*getLvglFontByNameHook)(const char *name);

extern const char *(*getLvglObjectNameFromIndexHook)(int32_t index);

extern void (*executeLvglActionHook)(int actionIndex);

extern void (*lvglObjAddStyleHook)(lv_obj_t *object, int32_t styleIndex);
extern void (*lvglObjRemoveStyleHook)(lv_obj_t *object, int32_t styleIndex);

extern void (*lvglSetColorThemeHook)(const char *themeName);
#endif

extern double (*getDateNowHook)();

extern void (*onFlowErrorHook)(FlowState *flowState, int componentIndex, const char *errorMessage);

// the message of the Log component
extern void (*logInfoHook)(FlowState *flowState, unsigned componentIndex, const char *message);

extern Value (*getModuleFieldHook)(uint32_t moduleFieldId);
extern void (*setModuleFieldHook)(uint32_t moduleFieldId, const Value &sourceValue);

// A native action of external assets (e.g. the GUI of a BB3+ script, whose
// script serves its native actions), called by a widget or a CallAction
// component of their flows. nativeActionIndex: the index among the native
// actions of the assets. inputValue: the event of the widget (e.g. the click
// event with the index of the list element), undefined from a CallAction.
// Returns false if the host doesn't run it (then the action of the main
// assets with that index runs, as for the main assets).
extern bool (*executeExternalNativeActionHook)(FlowState *flowState, int nativeActionIndex, const Value &inputValue);

// YT history of a module field (the traces of the Chart widget): copies the
// count values that end before endPosition (YT_HISTORY_NEWEST - up to the newest
// value) to values, without a value (min NAN) where there is none. position is
// the number of values since the history start (the newest value is at position
// - 1) and period the seconds per value. Returns false if the field has no YT
// history.
extern bool (*getModuleFieldYtHistoryHook)(uint32_t moduleFieldId, uint32_t endPosition, YtHistoryValue *values, uint32_t count, uint32_t &position, float &period);

// The trace a module shows of a trace field (the traces of the Chart widget):
// copies up to maxPoints points of it to points (a min and a max for each point,
// 1/1000 of a division, 0 in the middle, positive up, min > max: no value; see
// "Traces" in bb3-protocol.h), points can be nullptr. numPoints is the number
// of points of the trace (0: none), capture the number of the capture it is
// from (it changes with every new trace). Returns false if the field has no
// trace.
extern bool (*getModuleTraceHook)(uint32_t moduleFieldId, int16_t *points, uint16_t maxPoints, uint16_t &numPoints, uint32_t &capture);

} // flow
} // eez
