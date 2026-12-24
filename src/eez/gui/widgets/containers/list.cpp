/*
 * EEZ Modular Firmware
 * Copyright (C) 2015-present, Envox d.o.o.
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.

 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.

 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 */

#include <eez/conf-internal.h>

#if EEZ_OPTION_GUI

#include <eez/gui/gui.h>
#include <eez/gui/widgets/containers/list.h>

namespace eez {
namespace gui {

#define LIST_TYPE_VERTICAL 1
#define LIST_TYPE_HORIZONTAL 2

// The items are laid out in the content box of the list (without the border
// and the padding, see getScrollContentBox). An item has the size of the item
// widget, scaled when the layout resized the list (extent, size: the content
// box after the layout, see getListItemSize). Along the list it is as big as
// the content box with LIST_WIDGET_FIT_ITEMS_SINGLE and as big as makes all
// the items fill it with LIST_WIDGET_FIT_ITEMS_ALL, across it as big as the
// content box with LIST_WIDGET_FIT_ITEMS_SINGLE.

static int getItemExtent(const ListWidget *widget, bool isVertical, int extent) {
    if (widget->fitItems == LIST_WIDGET_FIT_ITEMS_SINGLE) {
        return extent;
    }
    auto itemWidget = static_cast<const Widget *>(widget->itemWidget);
    return getListItemSize(widget, !isVertical, isVertical ? itemWidget->height : itemWidget->width, widget->gap, extent);
}

// the item size across the list
static int getItemCrossSize(const ListWidget *widget, bool isVertical, int size) {
    if (widget->fitItems == LIST_WIDGET_FIT_ITEMS_SINGLE) {
        return size;
    }
    auto itemWidget = static_cast<const Widget *>(widget->itemWidget);
    return getListItemSize(widget, isVertical, isVertical ? itemWidget->width : itemWidget->height, 0, size);
}

// LIST_WIDGET_FIT_ITEMS_ALL: where item `index` of `count` items starts in a
// content box `extent` long (index == count: the list end plus the gap). An item ends
// one gap before the next one starts, so the items differ by at most 1 px.
static int getFitItemOffset(int index, int count, int extent, int gap) {
    return (int)((int64_t)index * (extent + gap) / count);
}

static bool isFitAllItems(const ListWidget *widget, int count) {
    return widget->fitItems == LIST_WIDGET_FIT_ITEMS_ALL && count > 0;
}

void ListWidget_getContentSize(WidgetCursor &widgetCursor, int &w, int &h) {
    auto widget = (const ListWidget *)widgetCursor.widget;
    if (widget->fitItems == LIST_WIDGET_FIT_ITEMS_SINGLE) {
        return;
    }
    auto itemWidget = static_cast<const Widget *>(widget->itemWidget);
    int count = eez::gui::count(widgetCursor, widget->data);
    int gaps = count > 1 ? (count - 1) * widget->gap : 0;
    bool isVertical = widget->listType == LIST_TYPE_VERTICAL;

    // the border and the padding
    int x = 0;
    int y = 0;
    int contentW = widget->width;
    int contentH = widget->height;
    getScrollContentBox(widget, x, y, contentW, contentH);

    w = (isVertical ? itemWidget->width : count * itemWidget->width + gaps) + widget->width - contentW;
    h = (isVertical ? count * itemWidget->height + gaps : itemWidget->height) + widget->height - contentH;
}

bool ListWidgetState::updateState() {
    WIDGET_STATE_START(ListWidget);

    auto newCount = eez::gui::count(widgetCursor, widget->data);
    if (newCount != count) {
        count = newCount;
        hasPreviousState = false;
    }

    isVertical = widget->listType == LIST_TYPE_VERTICAL;
    itemsPerLine = 1;

    int x = widgetCursor.x;
    int y = widgetCursor.y;
    int w = widgetCursor.w;
    int h = widgetCursor.h;
    getScrollContentBox(widget, x, y, w, h);
    int extent = isVertical ? h : w;

    // number of items that completely fit inside the list
    int visibleLines;
    if (isFitAllItems(widget, count)) {
        // all of them, nothing to scroll (the pitch is the average one)
        pitch = (extent + widget->gap) / count;
        lineExtent = pitch - widget->gap;
        visibleLines = count;
    } else {
        lineExtent = getItemExtent(widget, isVertical, extent);
        pitch = lineExtent + widget->gap;
        visibleLines = pitch > 0 ? (extent + widget->gap) / pitch : 0;
    }

    if (updateScrollState(widgetCursor, widget->data, visibleLines, hasPreviousState)) {
        hasPreviousState = false;
    }

    WIDGET_STATE_END()
}

void ListWidgetState::enumChildren() {
    WidgetCursor &widgetCursor = g_widgetCursor;

    auto widget = (const ListWidget *)widgetCursor.widget;

    EnumChildrenContext context;
    beginEnumChildren(context);

    int x = context.savedX;
    int y = context.savedY;
    int w = context.savedW;
    int h = context.savedH;
    getScrollContentBox(widget, x, y, w, h);

    int extent = isVertical ? h : w;
    int crossSize = getItemCrossSize(widget, isVertical, isVertical ? w : h);
    bool fitAllItems = isFitAllItems(widget, count);

    widgetCursor.widget = static_cast<const Widget *>(widget->itemWidget);

    // While scrolling, enumerate one item more, so that the number of
    // enumerated items doesn't change on every item boundary.
    int limit = context.scrolling ? extent + pitch : extent;

    int offset = -context.renderPixelOffset;

    Value oldValue;

    for (int index = fitAllItems ? 0 : startPosition; index >= 0 && index < count && (fitAllItems || offset < limit); ++index) {
        int itemExtent = lineExtent;
        if (fitAllItems) {
            offset = getFitItemOffset(index, count, extent, widget->gap);
            itemExtent = getFitItemOffset(index + 1, count, extent, widget->gap) - widget->gap - offset;
        }

        // the item is completely outside of the list or has no size
        if (offset + itemExtent > 0 && itemExtent > 0) {
            select(widgetCursor, widget->data, index, oldValue);

            widgetCursor.x = isVertical ? x : x + offset;
            widgetCursor.y = isVertical ? y + offset : y;
            widgetCursor.w = isVertical ? crossSize : itemExtent;
            widgetCursor.h = isVertical ? itemExtent : crossSize;

            widgetCursor.pushIterator(index);
            enumWidget();
            widgetCursor.popIterator();
        }

        offset += pitch;
    }

    deselect(widgetCursor, widget->data, oldValue);

    endEnumChildren(context);
}

void ListWidgetState::render() {
    ScrollableWidgetState::render();
    renderBackground();
}

} // namespace gui
} // namespace eez

#endif // EEZ_OPTION_GUI
