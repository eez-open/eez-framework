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

#include <eez/core/debug.h>
#include <eez/core/os.h>

#include <eez/gui/gui.h>
#include <eez/gui/widgets/containers/container.h>

#include <eez/flow/private.h>

namespace eez {
namespace gui {

static bool isScrollContainer(const ContainerWidget *widget) {
	return widget->scroll == CONTAINER_WIDGET_SCROLL_VERTICAL;
}

// The height of the content of the scrolling container widgetCursor.widget: of
// a row or column its content size, else the bottom of the lowest child with
// the padding and the border of the container under it.
static int getScrollContentHeight(const WidgetCursor &widgetCursor) {
	auto widget = (const ContainerWidget *)widgetCursor.widget;
	if (isRowOrColumn(widget)) {
		int w, h;
		getLayoutContentSize(widgetCursor, w, h);
		return h;
	}
	int bottom = 0;
	auto &widgets = widget->widgets;
	for (uint32_t index = 0; index < widgets.count; ++index) {
		auto child = widgets[index];
		bottom = MAX(bottom, child->y + child->height);
	}
	const Style *style = getStyle(overrideStyle(widgetCursor, widget->style));
	return bottom + style->paddingBottom + style->borderSizeBottom;
}

bool ContainerWidgetState::updateState() {
    WIDGET_STATE_START(ContainerWidget);

	WIDGET_STATE(styleId, overrideStyle(widgetCursor, widget->style));
	WIDGET_STATE(flags.active, g_isActiveWidget);
	WIDGET_STATE(flags.disabled, isWidgetActionDisabled(widgetCursor));

	if (isScrollContainer(widget)) {
		// lines of 1 px (see ContainerWidgetState)
		count = MAX(getScrollContentHeight(widgetCursor), (int)widgetCursor.h);
		isVertical = true;
		lineExtent = 1;
		pitch = 1;
		itemsPerLine = 1;
		if (updateScrollState(widgetCursor, EEZ_DATA_ID_NONE, widgetCursor.h, hasPreviousState)) {
			hasPreviousState = false;
		}
	}

	WIDGET_STATE_END()
}

// the dividers of a row or column (CONTAINER_WIDGET_DIVIDERS_FLAG): a line in the
// middle of the gap between two visible children, drawn with the background of
// the container (the children don't draw over the gap)
static void drawDividers(const WidgetCursor &widgetCursor, const ContainerWidget *widget, const LayoutChild *layout, int count, const Style *style) {
    bool row = widget->layout == CONTAINER_WIDGET_LAYOUT_HORIZONTAL;
    auto savedOpacity = display::setOpacity(widgetCursor.opacity);
    display::setColor(style->borderColor);
    int prev = -1;
    for (int i = 0; i < count; i++) {
        if (!layout[i].visible) {
            continue;
        }
        if (prev >= 0) {
            auto &a = layout[prev];
            auto &b = layout[i];
            if (row) {
                int end = a.x + a.w;
                int x = widgetCursor.x + end + (b.x - end - 1) / 2;
                display::fillRect(x, widgetCursor.y + style->borderSizeTop, x, widgetCursor.y + widgetCursor.h - 1 - style->borderSizeBottom);
            } else {
                int end = a.y + a.h;
                int y = widgetCursor.y + end + (b.y - end - 1) / 2;
                display::fillRect(widgetCursor.x + style->borderSizeLeft, y, widgetCursor.x + widgetCursor.w - 1 - style->borderSizeRight, y);
            }
        }
        prev = i;
    }
    display::setOpacity(savedOpacity);
}

void ContainerWidgetState::render() {
    const WidgetCursor &widgetCursor = g_widgetCursor;

	auto stateStyle = getWidgetStateStyle(getStyle(styleId), flags.active, false, getDisabledStateFlag(flags.disabled));
	drawRectangle(
		widgetCursor.x, widgetCursor.y, widgetCursor.w, widgetCursor.h,
		stateStyle.style, stateStyle.active
	);

	repainted = true;

	ScrollableWidgetState::render();
}

void ContainerWidgetState::enumChildren() {
    WidgetCursor &widgetCursor = g_widgetCursor;
	auto widget = (const ContainerWidget *)widgetCursor.widget;

	auto stateStyle = getWidgetStateStyle(getStyle(styleId), flags.active, false, getDisabledStateFlag(flags.disabled));

	// A row or column is laid out before its children are enumerated. When the
	// layout is not the same as the last time (children moved, appeared,
	// changed size), the container is drawn again and so are its children.
	LayoutChild layout[LAYOUT_MAX_CHILDREN];
	int layoutCount = 0;
	bool rowOrColumn = widget->layout == CONTAINER_WIDGET_LAYOUT_HORIZONTAL || widget->layout == CONTAINER_WIDGET_LAYOUT_VERTICAL;
	bool scroll = isScrollContainer(widget);
	if (rowOrColumn) {
		uint32_t hash;
		// a scrolling row or column is laid out in the height of its content
		auto savedH = widgetCursor.h;
		if (scroll) {
			widgetCursor.h = count;
		}
		layoutCount = layoutChildren(widgetCursor, layout, hash);
		widgetCursor.h = savedH;
		if (g_findCallback == nullptr && hash != layoutHash) {
			layoutHash = hash;
			if (!repainted && !widgetCursor.refreshed) {
				auto savedOpacity = display::setOpacity(widgetCursor.opacity);
				drawRectangle(
					widgetCursor.x, widgetCursor.y, widgetCursor.w, widgetCursor.h,
					stateStyle.style, stateStyle.active
				);
				display::setOpacity(savedOpacity);
				repainted = true;
			}
		}
	}

	bool savedRefreshed = false;

	if (g_findCallback == nullptr) {
		savedRefreshed = widgetCursor.refreshed;
		if (repainted) {
			repainted = false;
			widgetCursor.refreshed = true;
		} else if (!widgetCursor.refreshed) {
			widgetCursor.pushBackground(widgetCursor.x, widgetCursor.y, stateStyle.style, stateStyle.active);
		}
	}

	// a scrolling container: clipped to the container, found as a scroll list
	// by the touch, drawn again when it is moved, the scroll indicator over the
	// children (as a List, see ScrollableWidgetState)
	EnumChildrenContext scrollContext = {};
	if (scroll) {
		beginEnumChildren(scrollContext);
	}

	// the children are inside of the rounded corners
	ChildrenRoundedClip roundedClip;
	roundedClip.begin(widgetCursor, stateStyle.style);

	auto savedWidget = widgetCursor.widget;

	// the children of a scrolling container are moved up by the scroll position
	auto yBeforeScroll = widgetCursor.y;
	if (scroll) {
		widgetCursor.y -= startPosition + scrollContext.renderPixelOffset;
	}

	if (rowOrColumn && (widget->flags & CONTAINER_WIDGET_DIVIDERS_FLAG) && g_findCallback == nullptr && widgetCursor.refreshed) {
		drawDividers(widgetCursor, widget, layout, layoutCount, stateStyle.style);
	}

	auto &widgets = widget->widgets;

    int containerOriginalWidth = widget->width;
    int containerOriginalHeight = widget->height;
    int containerWidth = widgetCursor.w;
    int containerHeight = widgetCursor.h;

    if (widget->layout == CONTAINER_WIDGET_LAYOUT_STATIC) {
        doStaticLayout(widgetCursor, widgets, containerOriginalWidth, containerOriginalHeight, containerWidth, containerHeight);
    } else if (rowOrColumn) {
        auto savedX = widgetCursor.x;
        auto savedY = widgetCursor.y;
        auto savedLayoutPlacedWidget = g_layoutPlacedWidget;

        for (uint32_t index = 0; index < widgets.count; ++index) {
            widgetCursor.widget = widgets[index];

            if ((int)index < layoutCount) {
                auto &child = layout[index];
                widgetCursor.x = savedX + child.x;
                widgetCursor.y = savedY + child.y;
                widgetCursor.w = child.w;
                widgetCursor.h = child.h;
            } else {
                // after LAYOUT_MAX_CHILDREN: not shown
                widgetCursor.x = savedX;
                widgetCursor.y = savedY;
                widgetCursor.w = 0;
                widgetCursor.h = 0;
            }

            // the opacity at the position of the timeline of the child (its
            // size is in the layout)
            auto savedOpacity = widgetCursor.opacity;
            if (widgetCursor.widget->timeline.count > 0) {
                Rect timelineRect;
                applyTimeline(widgetCursor, timelineRect);
            }

            g_layoutPlacedWidget = widgetCursor.widget;
            enumWidget();

            widgetCursor.opacity = savedOpacity;
        }

        g_layoutPlacedWidget = savedLayoutPlacedWidget;
        widgetCursor.x = savedX;
        widgetCursor.y = savedY;
    }

	widgetCursor.widget = savedWidget;
	widgetCursor.y = yBeforeScroll;

	roundedClip.end();

	if (scroll) {
		endEnumChildren(scrollContext);
	}

	if (g_findCallback == nullptr) {
		if (!widgetCursor.refreshed) {
			widgetCursor.popBackground();
		}

		widgetCursor.refreshed = savedRefreshed;
	}
}

} // namespace gui
} // namespace eez

#endif // EEZ_OPTION_GUI
