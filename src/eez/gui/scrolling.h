/*
 * EEZ Modular Firmware
 * Copyright (C) 2026-present, Envox d.o.o.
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

namespace eez {
namespace gui {

////////////////////////////////////////////////////////////////////////////////
// Touch (kinetic) scrolling of the List and the Grid widget.
//
// Items are arranged in lines: in the List each item is one line, in the Grid
// a line is one row (if items flow in rows, it scrolls vertically) or one
// column (if items flow in columns, it scrolls horizontally).
//
// If widget data supports DATA_OPERATION_YT_DATA_GET_SIZE, _GET_PAGE_SIZE,
// _GET_POSITION and _SET_POSITION (same as for the ScrollBar widget), the
// widget is scrollable when size > page size and the position (in items) is
// kept in the data. Otherwise (YT_DATA_GET_SIZE returns undefined value), the
// widget is scrollable when its lines don't fit inside it and the position is
// kept in the widget state. The widget is dragged with a finger, keeps moving
// after a flick, and comes to rest aligned to a line. If the line is exactly
// as big as the widget, a single flick moves by one line only. If scrollable
// widgets are nested, the innermost one that scrolls in the direction in
// which the finger moved takes the touch.
//
// Below, "list" is any scrollable widget (List or Grid).

struct Widget;

// A List, a Grid or a scrolling Container lays out its items in its content
// box: the box of the widget without the border and the padding of its style
// (as in CSS). The items are clipped to the padding box (without the border),
// they scroll under the padding. x, y, w, h: the box of the widget, changed to
// the content box (the padding box), w and h at least 0.
void getScrollContentBox(const Widget *widget, int &x, int &y, int &w, int &h);
void getScrollPaddingBox(const Widget *widget, int &x, int &y, int &w, int &h);

// The size of a list item in one dimension (horizontal: the width, otherwise
// the height) when the layout resized the list so that its content box is
// `size` (the design size is the content box of the list widget at its own
// size, see getScrollContentBox). The item is scaled with the list, so the items
// that fit in the design still fit (e.g. a module page shown smaller or bigger
// than designed); `gap` is the gap between the items in that dimension (it is
// kept, the pitch is scaled). A list that stretches in that dimension (pinned
// to both edges, or growing in a row or column) shows more or fewer items
// instead: its item keeps its size. An item as large as the list in the design
// always follows the list. A List doesn't use it along the list with
// LIST_WIDGET_FIT_ITEMS_ALL and with _SINGLE not at all.
int getListItemSize(const Widget *list, bool horizontal, int itemSize, int gap, int size);

struct ScrollableWidgetState : public WidgetState {
    int startPosition = 0; // in items
    int count;
    int pixelOffset;
    int renderedPixelOffset = 0;
    bool touchScrollable;
    // widget data doesn't support DATA_OPERATION_YT_DATA_GET_SIZE, ..., so
    // startPosition is not taken from the data but kept here (set by touch
    // scroll). Touch scroll also keeps it for the page on the stack (see
    // WIDGET_MEMORY_SCROLL_POSITION), from where a new state takes it.
    bool localPosition;
    // the page with the widget (PageOnStack::instanceId)
    uint32_t pageInstanceId = 0;
    bool isVertical;
    int pitch;          // distance between two lines in px
    int lineExtent;     // line size along the scroll direction in px (without gap)
    int itemsPerLine;   // 1 for the List
    int maxPosition;    // in lines
    // Page dots instead of the scroll indicator, in this style (0: the
    // indicator): one dot per scroll position in a row at the bottom of the
    // widget, over the items. A dot is a box of the border and the padding of
    // the style (as an empty box in CSS), the gap between the dots is the dot
    // width and the row is one dot height above the bottom. The dot of the
    // position is drawn in the selected state of the style (with the color and
    // the background swapped if it has no selected state style).
    int16_t pageDotsStyle = 0;
    // The widget has the focus (isFocusWidget): the scroll indicator is drawn
    // twice as thick in the color of the focused state style of the widget
    // style, the page dot of the position in that color. A style without a
    // focused state style keeps its colors.
    bool focused = false;
    // scroll indicator (the row of the page dots) drawn in the last frame
    // (w == 0 if not drawn), the page dot of the position and the focus then
    Rect renderedScrollIndicator = {};
    int renderedPageDot = -1;
    bool renderedFocused = false;
    // render() was called in this frame
    bool rendered = false;
    // renderBackground drew the widget over the items: they are drawn again
    bool backgroundDrawn = false;

    void render() override;

protected:
    // The render of a List and a Grid: the border and the background of the
    // whole widget, the items are drawn again over it (in beginEnumChildren).
    void renderBackground();

    // Called from updateState after count, isVertical, pitch, lineExtent and
    // itemsPerLine are set. visibleLines is the number of lines that
    // completely fit inside the widget, hasPreviousState is false for a new
    // state or if something is changed (e.g. the count). Returns true if
    // items are moved.
    bool updateScrollState(const WidgetCursor &widgetCursor, int16_t data, int visibleLines, bool hasPreviousState);

    // Saved between beginEnumChildren and endEnumChildren.
    struct EnumChildrenContext {
        bool isFindScrollList;

        int16_t savedX;
        int16_t savedY;
        int16_t savedW;
        int16_t savedH;
        Cursor savedCursor;
        bool savedRefreshed;

        // items are moved by renderPixelOffset along the scroll direction
        int renderPixelOffset;
        bool scrolling;

        display::ClipRect savedClipRect;
        Rect savedFindClipRect;
        Rect scrollIndicator;
        int pageDot;
        bool drawScrollIndicator;
        bool savedDirty;
    };

    // Called at the start and at the end of enumChildren, items are enumerated
    // in between. Items are clipped to the padding box of the widget (item can
    // be partially outside of it, e.g. the last item or, while touch scrolling,
    // items moved by pixelOffset).
    void beginEnumChildren(EnumChildrenContext &context);
    void endEnumChildren(EnumChildrenContext &context);
};

// scrollable lists that enclose the widget currently visited by forEachWidget
extern ScrollLists g_findEnclosingScrollLists;

bool isTouchScrollableList(const WidgetCursor &widgetCursor);

// Scrolls the Lists, Grids and scrolling Containers that enclose the widget
// (g_findEnclosingScrollLists) so that all of the widget is in view, as far as
// each of them can scroll: the view is its content box (inside
// of the border and the padding), a widget higher than the view shows its
// start. Called in the callback of forEachWidget, at the widget (e.g. at the
// widget that got the encoder focus). The lists move in the next frame and
// keep the new positions for the page, as after a touch scroll. A list that
// the finger is scrolling is not moved.
void scrollIntoView(const WidgetCursor &widgetCursor);

// Scrolls the list (isTouchScrollableList) by `lines` lines (> 0: toward the
// end), as far as it can scroll, e.g. the list with the encoder focus. Called
// in the callback of forEachWidget, at the list. The position is in its data
// or in its state; a line of a Container is CONF_GUI_CONTAINER_SCROLL_STEP px.
// It moves in the next frame and keeps the new position for the page, as after
// a touch scroll. A list under the finger is not moved, a list still moving
// after a flick is moved from where it was going.
void scrollList(const WidgetCursor &widgetCursor, int lines);

// The Studio page editor scrolls a widget that keeps its position in its
// state (a List, a Grid or a scrolling Container whose data has no position):
// its position in lines (px for a Container), -1 for none. Clamped as a
// position set by touch scrolling. Not set (nullptr) outside of the editor.
extern int (*g_editorScrollPositionHook)(const WidgetCursor &widgetCursor);

// finger travel (px) before a list (or a page swipe, see page_swipe.h) takes
// over the touch: farther than a finger moves in a tap
static const int TOUCH_SCROLL_DRAG_THRESHOLD = 32;

// Called on touch down with the scrollable lists under the finger (can be empty).
// Returns true if the touch caught the list while it was still moving: the
// touch then belongs to the list from the start.
bool touchScrollBegin(const ScrollLists &lists, const Event &touchEvent);

// Called on touch move while the touch still belongs to the widget pressed at touch down.
// Returns true once the finger moved far enough along one of the lists to start the scroll.
bool touchScrollShouldCapture(const Event &touchEvent);

// While the touch scroll is pending (isTouchScrollPending): the list that
// takes over the touch when the finger moves along the axis (vertical or
// horizontal) is not at its end in the direction it would scroll. towardEnd:
// the finger moves up or left (the list scrolls toward its end). false also if
// no list under the finger scrolls along the axis.
bool canTouchScroll(bool vertical, bool towardEnd);

// Touch function of the list after it captured the touch.
void touchScrollOnTouch(const WidgetCursor &widgetCursor, Event &touchEvent);

// Called on touch up if the list did not capture the touch.
void touchScrollEnd();

// Finger is down on a scrollable list, but hasn't moved far enough yet to start the scroll.
bool isTouchScrollPending();

// List is dragged with a finger. Touch driver can report the release without
// debounce delay, so the list continues to move as soon as the finger is lifted.
bool isTouchScrollDragging();

const WidgetCursor &getTouchScrollList();

// Called once per frame.
void touchScrollTick();

} // namespace gui
} // namespace eez
