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
#include <eez/gui/widgets/containers/container.h>
#include <eez/gui/widgets/containers/user_widget.h>

#include <eez/flow/private.h>

namespace eez {
namespace gui {

int getLayoutId(const WidgetCursor &widgetCursor) {
    int layoutId;
    if (widgetCursor.widget->data) {
        auto layoutValue = get(widgetCursor, widgetCursor.widget->data);
        layoutId = layoutValue.getInt();
    } else {
        auto userWidgetWidget = (const UserWidgetWidget *)widgetCursor.widget;
        layoutId = userWidgetWidget->layout;
    }

    return layoutId;
}

bool UserWidgetWidgetState::updateState() {
    // also while hidden: getPageAsset creates (or changes) the flow state of
    // the user widget
    WIDGET_STATE_START_EVEN_IF_HIDDEN(UserWidgetWidget);

    auto savedCursor = widgetCursor.cursor;

    Value oldContext;
    Value newContext;

    if (widget->context) {
        setContext((WidgetCursor &)widgetCursor, widget->context, oldContext, newContext);
        WIDGET_STATE(context, newContext);
    } else {
        WIDGET_STATE(context, Value());
    }

    WIDGET_STATE(flags.active, g_isActiveWidget);
    WIDGET_STATE(flags.disabled, isWidgetActionDisabled(widgetCursor));

    // getPageAsset sets the flow state and the assets of the layout in the
    // cursor: the widget itself and the widgets after it keep the ones of the
    // container
    auto savedFlowState = widgetCursor.flowState;
    auto savedAssets = widgetCursor.assets;

    WIDGET_STATE(layout, getPageAsset(getLayoutId(widgetCursor), (WidgetCursor &)widgetCursor));

    flowState = widgetCursor.flowState;
    layoutAssets = widgetCursor.assets;

    if (flowState && flowState->timelinePosition != timelinePosition) {
        hasPreviousState = false;
        timelinePosition = flowState->timelinePosition;
    }

    ((WidgetCursor &)widgetCursor).flowState = savedFlowState;
    ((WidgetCursor &)widgetCursor).assets = savedAssets;

    if (widget->context) {
        restoreContext((WidgetCursor &)widgetCursor, widget->context, oldContext);
    }

    ((WidgetCursor &)widgetCursor).cursor = savedCursor;

    WIDGET_STATE_END()
}

void UserWidgetWidgetState::render() {
	const WidgetCursor& widgetCursor = g_widgetCursor;
    auto widget = (const UserWidgetWidget *)widgetCursor.widget;
    auto stateStyle = getWidgetStateStyle(getStyle(widget->style), flags.active, false, getDisabledStateFlag(flags.disabled));
    drawRectangle(widgetCursor.x, widgetCursor.y, widgetCursor.w, widgetCursor.h, stateStyle.style, stateStyle.active);
    // if (layout) {
    //     const Style* styleLayout = getStyle(layout->style);
    //     drawRectangle(widgetCursor.x, widgetCursor.y, (int)layout->w, (int)layout->h, styleLayout, flags.active);
    // }
	repainted = true;
}

// the path of the user widgets (WidgetCursor::userWidgetPath) inside the user
// widget: FNV-1a of the address of its widget added to the path outside of it
static uint32_t getUserWidgetPath(uint32_t path, const Widget *widget) {
    uintptr_t address = (uintptr_t)widget;
    for (size_t i = 0; i < sizeof(address); i++) {
        path ^= (uint8_t)(address >> (8 * i));
        path *= 16777619u;
    }
    return path;
}

void UserWidgetWidgetState::enumChildren() {
	WidgetCursor& widgetCursor = g_widgetCursor;

    auto savedFlowState = widgetCursor.flowState;
    auto savedAssets = widgetCursor.assets;
    widgetCursor.flowState = flowState;

	auto widget = (const UserWidgetWidget *)widgetCursor.widget;

	auto stateStyle = getWidgetStateStyle(getStyle(widget->style), flags.active, false, getDisabledStateFlag(flags.disabled));

	bool savedRefreshed = false;

    auto savedCursor = widgetCursor.cursor;

    Value oldContext;
    Value newContext;

    if (widget->context) {
        setContext((WidgetCursor &)widgetCursor, widget->context, oldContext, newContext);
    }

    if (g_findCallback && layout) {
        // updateState is not called when finding a widget, so flowState is the
        // one from the last render. It is freed and created again whenever the
        // flow state of the same user widget component is requested with
        // another layout (e.g. list items with different layouts), so it can
        // be dangling here. Get it again.
        widgetCursor.flowState = savedFlowState;
        getPageAsset(getLayoutId(widgetCursor), widgetCursor);
        flowState = widgetCursor.flowState;
        widgetCursor.assets = savedAssets;
    }

	if (g_findCallback == nullptr) {
        savedRefreshed = widgetCursor.refreshed;
        if (repainted) {
            repainted = false;
            widgetCursor.refreshed = true;
        } else if (!widgetCursor.refreshed) {
		    widgetCursor.pushBackground(widgetCursor.x, widgetCursor.y, stateStyle.style, stateStyle.active);
        }
	}

	// the children are inside of the rounded corners
	ChildrenRoundedClip roundedClip;
	roundedClip.begin(widgetCursor, stateStyle.style);

    // A layout of other assets (a module layout in a page of the main assets,
    // a main user widget in a module page) gets only a variant of the main
    // assets: the id of an external variant means something else there. The
    // variant of the container is restored after this widget (enumWidget).
    if (getStyleVariant() >= STYLE_VARIANT_EXTERNAL_FIRST && layoutAssets != savedAssets) {
        setStyleVariant(0);
    }

    if (layout) {
		auto savedWidget = widgetCursor.widget;
        auto savedUserWidgetPath = widgetCursor.userWidgetPath;

        // the widgets of the layout: in its assets, told apart from the same
        // widgets in another user widget with this layout
        widgetCursor.assets = layoutAssets;
        widgetCursor.userWidgetPath = getUserWidgetPath(savedUserWidgetPath, widget);

        auto &widgets = layout->widgets;

        int containerOriginalWidth = layout->width;
        int containerOriginalHeight = layout->height;
        int containerWidth = widgetCursor.w;
        int containerHeight = widgetCursor.h;

        doStaticLayout(widgetCursor, widgets, containerOriginalWidth, containerOriginalHeight, containerWidth, containerHeight);

		widgetCursor.widget = savedWidget;
        widgetCursor.userWidgetPath = savedUserWidgetPath;
        widgetCursor.assets = savedAssets;
	}

	roundedClip.end();

    if (widget->context) {
        restoreContext(widgetCursor, widget->context, oldContext);
    }

    widgetCursor.cursor = savedCursor;

    widgetCursor.flowState = savedFlowState;

    if (g_findCallback == nullptr) {
        // background is pushed only if refreshed is still false
        if (!widgetCursor.refreshed) {
            widgetCursor.popBackground();
        }

        widgetCursor.refreshed = savedRefreshed;
    }
}

} // namespace gui
} // namespace eez

#endif // EEZ_OPTION_GUI
