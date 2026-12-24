/*
 * eez-framework tests: per-frame work of the widgets (WP2, NEW-widgets-1,
 * CP3): hidden widgets, the Input string and List data with a scrollbar state.
 */

#include <string.h>

#include "wtest.h"

#include <eez/flow/flow.h>
#include <eez/flow/flow_defs_v3.h>
#include <eez/flow/private.h>

#if defined(__SANITIZE_ADDRESS__)
// sanitizer/allocator_interface.h (the header is not always installed)
extern "C" int __sanitizer_install_malloc_and_free_hooks(
    void (*mallocHook)(const volatile void *, size_t),
    void (*freeHook)(const volatile void *)
);
#endif

using namespace eez;
using namespace eez::gui;
using namespace wt;

namespace {

// w_text
const int T_DATA[] = { 10, 60, 200, 40 };

#define RECT(R) R[0], R[1], R[2], R[3]

// visible of a widget asset, restored at the end of the test
struct VisibleOverride {
    Widget *widget;
    int16_t saved;

    VisibleOverride(Widget *widget_, int16_t visible) : widget(widget_), saved(widget_->visible) {
        widget->visible = visible;
    }

    ~VisibleOverride() {
        widget->visible = saved;
    }
};

#if defined(__SANITIZE_ADDRESS__)
int g_mallocs;
bool g_countMallocs;

void mallocHook(const volatile void *, size_t) {
    if (g_countMallocs) {
        g_mallocs++;
    }
}

void freeHook(const volatile void *) {
}
#endif

} // namespace

////////////////////////////////////////////////////////////////////////////////
// hidden widgets

TEST("widgets/visible: a widget shows the data changed while it was hidden") {
    // for this test visible of text/data (w_a) is the data of text/fit (w_b)
    VisibleOverride visible(pageWidget(PAGE_ID_W_TEXT, 1), pageWidget(PAGE_ID_W_TEXT, 5)->data);
    set(V_A, str("one"));
    set(V_B, boolValue(true));
    show(PAGE_ID_W_TEXT);
    CHECK(count(RECT(T_DATA), YELLOW) > 0);
    auto one = block(RECT(T_DATA));

    set(V_B, boolValue(false));
    harness::frame();
    CHECK_EQ(countOther(RECT(T_DATA), BLACK), 0);

    // the hidden widget is not drawn
    set(V_A, str("two two"));
    CHECK_EQ(framesWithDrawing(3), 0);
    CHECK_EQ(countOther(RECT(T_DATA), BLACK), 0);

    set(V_B, boolValue(true));
    harness::frame();
    CHECK(count(RECT(T_DATA), YELLOW) > 0);
    CHECK(diffBlock(one, RECT(T_DATA)) > 0);
    CHECK_EQ(framesWithDrawing(3), 0);
    CHECK_EQ(diffWithFullRedraw(), 0);
}

TEST("widgets/visible: a hidden container is drawn again with its children when it is visible") {
    set(V_BOOL, boolValue(true));
    show(PAGE_ID_W_CONT);
    // cont/static: gray container with a text
    auto shown = block(10, 10, 300, 100);
    set(V_BOOL, boolValue(false));
    harness::frame();
    CHECK_EQ(countOther(10, 10, 300, 100, BLACK), 0);
    CHECK_EQ(framesWithDrawing(3), 0);
    set(V_BOOL, boolValue(true));
    harness::frame();
    CHECK_EQ(diffBlock(shown, 10, 10, 300, 100), 0);
    CHECK_EQ(diffWithFullRedraw(), 0);
}

////////////////////////////////////////////////////////////////////////////////
// Input

TEST("widgets/input: a text input with an unchanged string doesn't allocate in a frame") {
    set(V_A, str("text"));
    set(V_B, str("secret"));
    set(V_C, doubleValue(1.5));
    set(V_D, str("other"));
    show(PAGE_ID_W_INPUT);
    CHECK_EQ(framesWithDrawing(3), 0);
#if defined(__SANITIZE_ADDRESS__)
    // All the mallocs are counted with the sanitizer hooks (not in the build
    // without the sanitizers). The three text inputs allocated two blocks each
    // in every frame, the GUI message queue (std::deque) of the PC build
    // allocates a block now and then.
    __sanitizer_install_malloc_and_free_hooks(mallocHook, freeHook);
    g_mallocs = 0;
    g_countMallocs = true;
    harness::frame(20);
    g_countMallocs = false;
    CHECK(g_mallocs < 5);
#endif
}

TEST("widgets/input: a string changed in place in the same buffer is drawn again") {
    // the string of the data is compared, not the pointer
    static char buffer[16] = "abc";
    set(V_A, Value(buffer, VALUE_TYPE_STRING));
    show(PAGE_ID_W_INPUT);
    auto before = block(10, 10, 200, 40);
    strcpy(buffer, "xyz");
    harness::frame();
    CHECK(drawn());
    CHECK(diffBlock(before, 10, 10, 200, 40) > 0);
    CHECK_EQ(framesWithDrawing(3), 0);
    CHECK_EQ(diffWithFullRedraw(), 0);
}

////////////////////////////////////////////////////////////////////////////////
// List

TEST("widgets/list: a list with a scrollbar state takes the position from it") {
    // list/v with a scrollbar state (100 items) as its data
    Value sb = get(V_SB);
    REQUIRE(sb.isArray());
    set(V_A, sb);
    show(PAGE_ID_W_LIST);
    CHECK_EQ(framesWithDrawing(3), 0);
    sb.getArray()->values[flow::defs_v3::SYSTEM_STRUCTURE_SCROLLBAR_STATE_FIELD_POSITION] = intValue(3);
    harness::frame();
    CHECK(drawn());
    CHECK_EQ(framesWithDrawing(3), 0);
    CHECK_EQ(diffWithFullRedraw(), 0);
}
