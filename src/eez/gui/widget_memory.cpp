/*
 * eez-framework
 *
 * MIT License
 * Copyright 2026 Envox d.o.o.
 * Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the “Software”), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:
 * The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.
 * THE SOFTWARE IS PROVIDED “AS IS”, WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
 */

#include <eez/conf-internal.h>

#if EEZ_OPTION_GUI

#include <string.h>

#include <eez/gui/gui.h>

namespace eez {
namespace gui {

#if CONF_GUI_WIDGET_MEMORY_SIZE > 0

int WidgetMemory::find(int kind, uint32_t pageInstanceId, const WidgetCursor &widgetCursor, int16_t dataId) const {
    for (int i = 0; i < m_numEntries; i++) {
        const Entry &entry = m_entries[i];
        if (
            entry.kind == kind && entry.pageInstanceId == pageInstanceId && entry.dataId == dataId &&
            entry.widget == widgetCursor.widget && entry.assets == widgetCursor.assets && entry.cursor == widgetCursor.cursor &&
            memcmp(entry.iterators, widgetCursor.iterators, sizeof(entry.iterators)) == 0 && entry.userWidgetPath == widgetCursor.userWidgetPath
        ) {
            return i;
        }
    }
    return -1;
}

void WidgetMemory::removeEntry(int index) {
    memmove((void *)(m_entries + index), m_entries + index + 1, (m_numEntries - index - 1) * sizeof(Entry));
    m_numEntries--;
}

bool WidgetMemory::get(int kind, uint32_t pageInstanceId, const WidgetCursor &widgetCursor, int16_t dataId, WidgetMemoryValue &value) const {
    int i = find(kind, pageInstanceId, widgetCursor, dataId);
    if (i == -1) {
        return false;
    }
    value = m_entries[i].value;
    return true;
}

void WidgetMemory::set(int kind, uint32_t pageInstanceId, const WidgetCursor &widgetCursor, int16_t dataId, WidgetMemoryValue value) {
    // the value set last goes to the end
    remove(kind, pageInstanceId, widgetCursor, dataId);
    if (m_numEntries == CONF_GUI_WIDGET_MEMORY_SIZE) {
        removeEntry(0);
    }

    Entry &entry = m_entries[m_numEntries++];
    entry.kind = (uint8_t)kind;
    entry.pageInstanceId = pageInstanceId;
    entry.dataId = dataId;
    entry.widget = widgetCursor.widget;
    entry.assets = widgetCursor.assets;
    entry.cursor = widgetCursor.cursor;
    memcpy(entry.iterators, widgetCursor.iterators, sizeof(entry.iterators));
    entry.userWidgetPath = widgetCursor.userWidgetPath;
    entry.value = value;
}

void WidgetMemory::remove(int kind, uint32_t pageInstanceId, const WidgetCursor &widgetCursor, int16_t dataId) {
    int i = find(kind, pageInstanceId, widgetCursor, dataId);
    if (i != -1) {
        removeEntry(i);
    }
}

void WidgetMemory::forgetPage(uint32_t pageInstanceId) {
    for (int i = m_numEntries - 1; i >= 0; i--) {
        if (m_entries[i].pageInstanceId == pageInstanceId) {
            removeEntry(i);
        }
    }
}

void WidgetMemory::forgetAssets(const Assets *assets) {
    for (int i = m_numEntries - 1; i >= 0; i--) {
        if (m_entries[i].assets == assets) {
            removeEntry(i);
        }
    }
}

#else

bool WidgetMemory::get(int, uint32_t, const WidgetCursor &, int16_t, WidgetMemoryValue &) const { return false; }
void WidgetMemory::set(int, uint32_t, const WidgetCursor &, int16_t, WidgetMemoryValue) {}
void WidgetMemory::remove(int, uint32_t, const WidgetCursor &, int16_t) {}
void WidgetMemory::forgetPage(uint32_t) {}
void WidgetMemory::forgetAssets(const Assets *) {}

#endif

int WidgetMemory::getScrollPosition(uint32_t pageInstanceId, const WidgetCursor &widgetCursor) const {
    WidgetMemoryValue value;
    return get(WIDGET_MEMORY_SCROLL_POSITION, pageInstanceId, widgetCursor, EEZ_DATA_ID_NONE, value) ? value.intValue : 0;
}

void WidgetMemory::setScrollPosition(uint32_t pageInstanceId, const WidgetCursor &widgetCursor, int position) {
    if (position == 0) {
        remove(WIDGET_MEMORY_SCROLL_POSITION, pageInstanceId, widgetCursor, EEZ_DATA_ID_NONE);
        return;
    }
    WidgetMemoryValue value;
    value.intValue = position;
    set(WIDGET_MEMORY_SCROLL_POSITION, pageInstanceId, widgetCursor, EEZ_DATA_ID_NONE, value);
}

} // namespace gui
} // namespace eez

#endif // EEZ_OPTION_GUI
