/*
 * eez-framework
 *
 * MIT License
 * Copyright 2026 Envox d.o.o.
 * Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the “Software”), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:
 * The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.
 * THE SOFTWARE IS PROVIDED “AS IS”, WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
 */

#pragma once

#include <stdint.h>

// The number of values kept for the widgets of an app context, 0: none are kept.
#ifndef CONF_GUI_WIDGET_MEMORY_SIZE
#define CONF_GUI_WIDGET_MEMORY_SIZE 64
#endif

namespace eez {
namespace gui {

// What is kept for a widget: the kinds of the framework, then the ones of the
// application from WIDGET_MEMORY_FIRST_APP_KIND.
enum WidgetMemoryKind {
    // The scroll position of a List, a Grid or a scrolling Container that
    // keeps its position in its widget state
    // (ScrollableWidgetState::localPosition), for the page on the stack.
    WIDGET_MEMORY_SCROLL_POSITION,

    WIDGET_MEMORY_FIRST_APP_KIND = 32
};

// the value is kept for the app context, not for a page
static const uint32_t WIDGET_MEMORY_APP = 0;

union WidgetMemoryValue {
    int32_t intValue;
    float floatValue;
};

// The values kept for the widgets of an app context in memory (not saved): the
// widget states are freed when the page is covered by another page and by
// refreshScreen (also on every page change). A value is kept for a kind, a
// widget, a data id and either a page on a stack (PageOnStack::instanceId,
// until the page leaves the stack) or the app context (WIDGET_MEMORY_APP, until
// forgetAssets of its assets). The least recently set value is dropped when
// there is no room for another one.
class WidgetMemory {
public:
    // false: no value is kept
    bool get(int kind, uint32_t pageInstanceId, const WidgetCursor &widgetCursor, int16_t dataId, WidgetMemoryValue &value) const;
    void set(int kind, uint32_t pageInstanceId, const WidgetCursor &widgetCursor, int16_t dataId, WidgetMemoryValue value);
    void remove(int kind, uint32_t pageInstanceId, const WidgetCursor &widgetCursor, int16_t dataId);

    // The scroll position of the widget (WIDGET_MEMORY_SCROLL_POSITION), 0 if
    // none is kept.
    int getScrollPosition(uint32_t pageInstanceId, const WidgetCursor &widgetCursor) const;
    void setScrollPosition(uint32_t pageInstanceId, const WidgetCursor &widgetCursor, int position);

    // forgets the values kept for the page
    void forgetPage(uint32_t pageInstanceId);
    // forgets the values kept for the widgets of the assets (before the assets
    // are freed)
    void forgetAssets(const Assets *assets);

private:
#if CONF_GUI_WIDGET_MEMORY_SIZE > 0
    struct Entry {
        uint8_t kind;
        uint32_t pageInstanceId;
        int16_t dataId;
        // the widget WidgetCursor::operator== compares and its assets
        const Widget *widget;
        const Assets *assets;
        Cursor cursor;
        int32_t iterators[MAX_ITERATORS];
        uint32_t userWidgetPath;
        WidgetMemoryValue value;
    };

    // the least recently set value first
    Entry m_entries[CONF_GUI_WIDGET_MEMORY_SIZE];
    int m_numEntries = 0;

    int find(int kind, uint32_t pageInstanceId, const WidgetCursor &widgetCursor, int16_t dataId) const;
    void removeEntry(int index);
#endif
};

} // namespace gui
} // namespace eez
