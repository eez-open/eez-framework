/*
 * EEZ Modular Firmware
 * Copyright (C) 2021-present, Envox d.o.o.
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

#pragma once

#include <eez/gui/scrolling.h>

namespace eez {
namespace gui {

struct ListWidget : public Widget {
    AssetsPtr<Widget> itemWidget;
    uint8_t listType; // LIST_TYPE_VERTICAL or LIST_TYPE_HORIZONTAL
    uint8_t gap;
    uint16_t reserved;
    uint8_t fitItems; // LIST_WIDGET_FIT_ITEMS_...
    uint8_t reserved2;
    uint16_t reserved3;
};

// The size of the items along the list (across it an item has the size of the
// item widget, see getListItemSize, with SINGLE the size of the list):
// - NONE: the size of the item widget (see getListItemSize), the items scroll
// - ALL: the items share the extent of the list, each of them is made bigger
//   or smaller so that all of them fill the list (they differ by at most 1 px),
//   the list doesn't scroll
// - SINGLE: an item is as big as the list, the list scrolls by one item (a
//   pager)
#define LIST_WIDGET_FIT_ITEMS_NONE 0
#define LIST_WIDGET_FIT_ITEMS_ALL 1
#define LIST_WIDGET_FIT_ITEMS_SINGLE 2

// The size of all the items of the list widgetCursor.widget, in the size of the item
// widget, with the gaps, the padding and the border. w and h stay as they are with
// LIST_WIDGET_FIT_ITEMS_SINGLE: the items are as big as the list.
void ListWidget_getContentSize(WidgetCursor &widgetCursor, int &w, int &h);

struct ListWidgetState : public ScrollableWidgetState {
    bool updateState() override;
    void enumChildren() override;
    void render() override;
};

} // namespace gui
} // namespace eez
