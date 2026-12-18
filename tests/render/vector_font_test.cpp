/*
 * eez-framework tests: vector fonts (EEZ_OPTION_GUI_VECTOR_FONTS), drawn from
 * fonts/Roboto-Regular.ttf at runtime with HarfBuzz and FreeType. VRoboto and
 * VRobotoTnum (tnum, letter spacing 1 px) are made from the same file (parts/
 * render.mjs), the page render_vector shows them.
 */

#include <stdlib.h>
#include <string.h>

#include <atomic>
#include <string>
#include <thread>

#include <eez/conf-internal.h>
#include <eez/core/assets.h>
#include <eez/gui/gui.h>
#include <eez/gui/display.h>
#include <eez/gui/font.h>
#include <eez/gui/vector_font.h>

#include "document.h"
#include "harness.h"
#include "render_util.h"
#include "test.h"

using namespace eez;
using namespace eez::gui;
using render::rgb;

namespace {

font::Font vroboto() {
    return font::Font(getFontData(FONT_ID_VROBOTO));
}

font::Font vrobotoTnum() {
    return font::Font(getFontData(FONT_ID_VROBOTO_TNUM));
}

int measure(font::Font font, const char *text) {
    return display::measureStr(text, -1, font);
}

uint32_t px(int x, int y) {
    return harness::pixel(x, y) | 0xFF000000u;
}

// pixels in the rectangle that are not the color
int countOther(int x, int y, int w, int h, uint32_t color) {
    int count = 0;
    for (int j = y; j < y + h; j++) {
        for (int i = x; i < x + w; i++) {
            if (px(i, j) != color) {
                count++;
            }
        }
    }
    return count;
}

const uint32_t NAVY = rgb(0, 0, 0x80);

} // namespace

////////////////////////////////////////////////////////////////////////////////
// assets

TEST("render/vector: a vector font is of the vector kind with its font file") {
    auto font = vroboto();
    REQUIRE(font.isVector());
    auto data = font.getVectorFontData();
    const FontFile *file = data->file;
    REQUIRE(file != nullptr);
    CHECK(file->size > 100000u);
    // 14 pt at 100 dpi, in 1/64 px
    CHECK_EQ(data->size, (uint32_t)(14 * 100 * 64 / 72 + 0.5));
    CHECK_EQ((int)font.getAscent(), 21);
    CHECK_EQ((int)font.getHeight(), 26);
}

TEST("render/vector: two vector fonts of one font file share it in the assets") {
    const FontFile *file1 = vroboto().getVectorFontData()->file;
    const FontFile *file2 = vrobotoTnum().getVectorFontData()->file;
    CHECK(file1 == file2);
    CHECK_STR(static_cast<const char *>(vrobotoTnum().getVectorFontData()->features), "tnum");
    CHECK_EQ(vrobotoTnum().getVectorFontData()->letterSpacing, 64);
}

TEST("render/vector: a vector font has no glyphs in the assets") {
    auto font = vroboto();
    CHECK(font.getGlyph('A') == nullptr);
}

////////////////////////////////////////////////////////////////////////////////
// measuring

TEST("render/vector: text is measured") {
    auto font = vroboto();
    CHECK(measure(font, "A") > 5);
    CHECK(measure(font, "Hello") > measure(font, "Hell"));
    CHECK_EQ(measure(font, ""), 0);
}

TEST("render/vector: a kerning pair is narrower than its glyphs") {
    auto font = vroboto();
    CHECK(measure(font, "AV") < measure(font, "A") + measure(font, "V"));
    CHECK(measure(font, "Ty") < measure(font, "T") + measure(font, "y"));
}

TEST("render/vector: tnum digits have one width") {
    auto font = vrobotoTnum();
    CHECK_EQ(measure(font, "1111"), measure(font, "8888"));
    CHECK_EQ(measure(font, "1.111"), measure(font, "8.888"));
}

TEST("render/vector: the letter spacing is added after every glyph") {
    // "xox" has no digits, so tnum changes nothing
    int plain = measure(vroboto(), "xox");
    int spaced = measure(vrobotoTnum(), "xox");
    CHECK(abs(spaced - (plain + 3)) <= 1);
}

TEST("render/vector: measureStr stops at max_width") {
    auto font = vroboto();
    int width = measure(font, "The quick brown fox");
    CHECK_EQ(display::measureStr("The quick brown fox", -1, font, width / 2), width / 2);
}

TEST("render/vector: measureStr of a part of the text counts characters") {
    auto font = vroboto();
    // 2 characters of a text with a 2-byte UTF-8 character
    CHECK_EQ(display::measureStr("\xC3\xBC" "ab", 2, font), measure(font, "\xC3\xBC" "a"));
}

TEST("render/vector: measureGlyph of a vector font") {
    auto font = vroboto();
    CHECK(display::measureGlyph(' ', font) > 0);
    CHECK_EQ(display::measureGlyph('W', font), measure(font, "W"));
}

TEST("render/vector: font tags switch between vector and bitmap fonts") {
    // U+E000 + font index switches to the font, U+E001 back
    auto font = vroboto();
    char text[32];
    snprintf(text, sizeof(text), "AB\xEE\x80\x80%cC\xEE\x80\x81" "D", (char)FONT_ID_ROBOTO_CONDENSED);
    font::Font bitmap(getFontData(FONT_ID_ROBOTO_CONDENSED));
    CHECK_EQ(measure(font, text), measure(font, "AB") + measure(bitmap, "C") + measure(font, "D"));
    CHECK_EQ(display::getFontIndexAtEnd(text, -1, 0), 0);
}

////////////////////////////////////////////////////////////////////////////////
// cursor

TEST("render/vector: the cursor positions grow and match the character at a position") {
    auto font = vroboto();
    const char *text = "Hello";
    int last = -1;
    for (int i = 0; i <= 5; i++) {
        int x = display::getCursorXPosition(i, text, -1, 100, 0, 0, 0, 800, 480, font);
        CHECK(x > last);
        last = x;
        if (i < 5) {
            // just right of the cursor is the character
            CHECK_EQ(display::getCharIndexAtPosition(x + 1, text, -1, 100, 0, 0, 0, 800, 480, font), i);
        }
    }
    CHECK_EQ(last, 100 + measure(font, text));
}

TEST("render/vector: editable text has no ligatures, the cursor can be between f and i") {
    // Roboto has an fi ligature
    auto font = vroboto();
    int x0 = display::getCursorXPosition(0, "fi", -1, 0, 0, 0, 0, 800, 480, font);
    int x1 = display::getCursorXPosition(1, "fi", -1, 0, 0, 0, 0, 800, 480, font);
    int x2 = display::getCursorXPosition(2, "fi", -1, 0, 0, 0, 0, 800, 480, font);
    CHECK(x0 < x1);
    CHECK(x1 < x2);
}

////////////////////////////////////////////////////////////////////////////////
// drawing

////////////////////////////////////////////////////////////////////////////////
// subpixel positions

namespace {

// the glyph index of the first character of the text
uint32_t glyphIndexOf(font::Font &font, const char *text) {
    vector_font::Lock lock;
    uint32_t numGlyphs;
    auto glyphs = vector_font::shape(font.getVectorFontData(), text, (int)strlen(text), true, numGlyphs);
    return glyphs && numGlyphs > 0 ? glyphs[0].glyphIndex : 0;
}

// the advance of the first glyph of the text, in 1/64 px
int advanceOf(font::Font &font, const char *text) {
    vector_font::Lock lock;
    uint32_t numGlyphs;
    auto glyphs = vector_font::shape(font.getVectorFontData(), text, (int)strlen(text), true, numGlyphs);
    return glyphs && numGlyphs > 0 ? glyphs[0].advance : 0;
}

} // namespace

TEST("render/vector: the image of a glyph moves right by a step for each subpixel") {
    auto font = vroboto();
    uint32_t index = glyphIndexOf(font, "l");
    double centers[vector_font::SUBPIXEL_STEPS];
    for (int subpixel = 0; subpixel < vector_font::SUBPIXEL_STEPS; subpixel++) {
        vector_font::Lock lock;
        auto image = vector_font::getGlyphImage(font.getVectorFontData(), index, subpixel);
        REQUIRE(image != nullptr);
        // the center of the ink, from the pen position
        double sum = 0;
        double weighted = 0;
        for (int y = 0; y < image->height; y++) {
            for (int x = 0; x < image->width; x++) {
                int coverage = image->pixels[y * image->width + x];
                sum += coverage;
                weighted += coverage * (image->left + x + 0.5);
            }
        }
        REQUIRE(sum > 0);
        centers[subpixel] = weighted / sum;
    }
    // (the 8-bit coverage of the antialiased edges moves the center by a few
    // hundredths of a pixel more or less than the step)
    for (int subpixel = 1; subpixel < vector_font::SUBPIXEL_STEPS; subpixel++) {
        double moved = centers[subpixel] - centers[0];
        double expected = (double)subpixel / vector_font::SUBPIXEL_STEPS;
        CHECK(moved > expected - 0.1 && moved < expected + 0.1);
        CHECK(centers[subpixel] > centers[subpixel - 1]);
    }
}

TEST("render/vector: a glyph at a fractional pen position is drawn from the image of the nearest step") {
    auto font = vroboto();
    // spaces before the glyph put it at a pen position between two pixels
    int space = advanceOf(font, " ");
    REQUIRE(space > 0);
    int numSpaces = 1;
    while (numSpaces < 8 && ((numSpaces * space * vector_font::SUBPIXEL_STEPS + 32) >> 6) % vector_font::SUBPIXEL_STEPS == 0) {
        numSpaces++;
    }
    int steps = (numSpaces * space * vector_font::SUBPIXEL_STEPS + 32) >> 6;
    int subpixel = steps % vector_font::SUBPIXEL_STEPS;
    REQUIRE(subpixel != 0);

    std::string text(numSpaces, ' ');
    text += "l";

    render::resetDrawState();
    render::clearRect(0, 0, 399, 59, rgb(0, 0, 0));
    display::setColorByValue(rgb(255, 255, 255));
    display::drawStr(text.c_str(), -1, 100, 10, 0, 0, 399, 59, font, -1);

    vector_font::Lock lock;
    auto image = vector_font::getGlyphImage(font.getVectorFontData(), glyphIndexOf(font, "l"), subpixel);
    REQUIRE(image != nullptr);
    int x0 = 100 + steps / vector_font::SUBPIXEL_STEPS + image->left;
    int y0 = 10 + font.getAscent() - image->top;
    int differ = 0;
    for (int y = 0; y < image->height; y++) {
        for (int x = 0; x < image->width; x++) {
            int coverage = image->pixels[y * image->width + x];
            int drawn = (int)(px(x0 + x, y0 + y) & 0xFF);
            if (abs(drawn - coverage) > 2) {
                differ++;
            }
        }
    }
    CHECK_EQ(differ, 0);
    // nothing else drawn
    int ink = 0;
    for (int y = 0; y < 60; y++) {
        for (int x = 0; x < 400; x++) {
            bool inImage = x >= x0 && x < x0 + image->width && y >= y0 && y < y0 + image->height;
            if (!inImage && px(x, y) != rgb(0, 0, 0)) {
                ink++;
            }
        }
    }
    CHECK_EQ(ink, 0);
}

TEST("render/vector: measureStrExact is the width measureStr rounds") {
    auto font = vroboto();
    const char *texts[] = { "", "l", " ", "   ", "17.940 V", "2.060 V", "Wave AV" };
    bool fraction = false;
    for (auto text : texts) {
        int width64 = display::measureStrExact(text, -1, font);
        CHECK_EQ((width64 + 32) >> 6, measure(font, text));
        if (width64 % 64 != 0) {
            fraction = true;
        }
    }
    CHECK(fraction);
}

namespace {

// the pixels of the rectangle, x1 .. x2 and y1 .. y2
std::string capture(int x1, int y1, int x2, int y2) {
    std::string pixels;
    for (int y = y1; y <= y2; y++) {
        for (int x = x1; x <= x2; x++) {
            pixels += (char)(px(x, y) & 0xFF);
        }
    }
    return pixels;
}

} // namespace

TEST("render/vector: drawStrExact draws a glyph where the pen of drawStr gets to it") {
    auto font = vroboto();
    int space = advanceOf(font, " ");

    render::resetDrawState();
    render::clearRect(0, 0, 399, 59, rgb(0, 0, 0));
    display::setColorByValue(rgb(255, 255, 255));
    display::drawStr(" l", -1, 100, 10, 0, 0, 399, 59, font, -1);
    std::string pen = capture(90, 0, 140, 59);

    render::clearRect(0, 0, 399, 59, rgb(0, 0, 0));
    display::drawStrExact("l", -1, 100 * 64 + space, 10, 0, 0, 399, 59, font, -1);
    CHECK(pen == capture(90, 0, 140, 59));
}

TEST("render/vector: a text that ends at an exact x ends there whatever its width") {
    // the right alignment: the unit at the end of two values of widths with
    // different fractions of a pixel is drawn the same
    auto font = vroboto();
    const char *texts[] = { "17.940 V", "2.060 V" };
    REQUIRE(display::measureStrExact(texts[0], -1, font) % 64 != display::measureStrExact(texts[1], -1, font) % 64);
    std::string units[2];
    for (int i = 0; i < 2; i++) {
        render::resetDrawState();
        render::clearRect(0, 0, 399, 59, rgb(0, 0, 0));
        display::setColorByValue(rgb(255, 255, 255));
        display::drawStrExact(texts[i], -1, 300 * 64 - display::measureStrExact(texts[i], -1, font), 10, 0, 0, 399, 59, font, -1);
        // the V and a pixel past it, the space before it is wider than a pixel
        units[i] = capture(300 - measure(font, "V"), 0, 301, 59);
    }
    CHECK(units[0] == units[1]);
}

TEST("render/vector: golden vector fonts") {
    render::setText(0, "Dynamic 0.123 A");
    render::showPage(PAGE_ID_RENDER_VECTOR);
    CHECK_GOLDEN("page_vector", render::captureFrame());
}

TEST("render/vector: text is drawn in its box") {
    render::showPage(PAGE_ID_RENDER_VECTOR);
    // render_v kern: (20, 20, 360, 40), padding 4, left aligned
    CHECK(countOther(24, 24, 352, 32, NAVY) > 200);
    // nothing left of the padding
    CHECK_EQ(countOther(20, 20, 4, 40, NAVY), 0);
}

TEST("render/vector: drawStr draws the glyphs where measureStr ends") {
    render::resetDrawState();
    render::clearRect(0, 0, 399, 59, NAVY);
    auto font = vroboto();
    display::setColor(COLOR_ID_TEXT);
    display::drawStr("Wave", -1, 10, 10, 0, 0, 399, 59, font, -1);
    int width = measure(font, "Wave");
    // drawn up to the measured width (the last glyph can reach a little past its
    // advance), not further
    CHECK(countOther(10, 10, width, 26, NAVY) > 50);
    CHECK_EQ(countOther(10 + width + 3, 0, 50, 60, NAVY), 0);
}

TEST("render/vector: a changing text draws the same as a full redraw") {
    render::setText(0, "one");
    render::showPage(PAGE_ID_RENDER_VECTOR);
    const char *texts[] = { "two 2.5 V", "Wave AV", "x", "" };
    for (auto text : texts) {
        render::setText(0, text);
        harness::frame();
        CHECK_EQ(render::compareWithFullRedraw("vector_dynamic"), 0);
    }
}

////////////////////////////////////////////////////////////////////////////////
// threads

TEST("render/vector: another thread measures text while the GUI thread draws") {
    // the event queue measures text in the background thread
    render::showPage(PAGE_ID_RENDER_VECTOR);
    std::atomic<bool> stop(false);
    std::atomic<int> errors(0);
    std::thread thread([&]() {
        auto font = vroboto();
        int expected = measure(font, "Background 123");
        while (!stop) {
            if (measure(font, "Background 123") != expected) {
                errors++;
            }
            char text[32];
            snprintf(text, sizeof(text), "%d", rand());
            measure(font, text);
        }
    });
    for (int i = 0; i < 20; i++) {
        char text[32];
        snprintf(text, sizeof(text), "frame %d", i);
        render::setText(0, text);
        harness::frame();
    }
    stop = true;
    thread.join();
    CHECK_EQ(errors.load(), 0);
}
