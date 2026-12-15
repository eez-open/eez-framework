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

#include <limits.h>
#include <stdint.h>

#if defined(EEZ_PLATFORM_STM32)
	typedef uint16_t *VideoBuffer;
#endif
#if defined(EEZ_PLATFORM_SIMULATOR) || defined(__EMSCRIPTEN__) || defined(EEZ_PLATFORM_CM5_RASPI)
	typedef uint32_t *VideoBuffer;
#endif

#if EEZ_OPTION_GUI_ANIMATIONS
#include <eez/gui/animation.h>
#endif

#include <eez/gui/font.h>
#include <eez/gui/geometry.h>
#include <eez/gui/image.h>
#include <eez/gui/raster.h>

static const int CURSOR_WIDTH = 2;

namespace eez {
namespace gui {
namespace display {

#define TRANSPARENT_COLOR_INDEX 0xFFFF

extern VideoBuffer g_renderBuffer;

void init();

void turnOn();
void turnOff();
bool isOn();

void onThemeChanged();
void clearScreenTransparent();
void updateBrightness();

void update();

#if EEZ_OPTION_GUI_ANIMATIONS
// Starts the animation from the screen as it is presented now (the old
// buffer) to the screen drawn from now on (the new buffer). An animation in
// progress ends first.
void animate(Buffer startBuffer, void (*callback)(float t, VideoBuffer bufferOld, VideoBuffer bufferNew, VideoBuffer bufferDst), float duration = -1);

// The id of the animation in progress, 0 if there is none: it tells if the
// animation is still the one that was started (every animate gives a new id).
uint32_t getActiveAnimationId();

// The time (millis, never 0) when the first frame of the animation in progress
// was drawn, 0 before that and when no animation is in progress. An animation
// run by the clock starts then, not when it was started: it can take long to
// draw the new screen for the first time.
uint32_t getAnimationFirstFrameTime();

// The animation in progress is not run by the clock anymore: every display
// update draws it at the position set last (0: the start, 1: the end, which
// finishes it), e.g. a page that follows the finger. ending: the animation
// gets to its end soon. A screenshot waits for the end of such an animation,
// as of one run by the clock. An animation held at a position can stay for
// long: the screenshot is of its frame, where the screenshot has its own
// buffer (with SDL), elsewhere it waits too.
void setAnimationPosition(float position, bool ending = false);

// Ends the animation in progress without its end: the next display update
// presents the screen as it is drawn then.
void cancelAnimation();
#endif

void beginRendering();
int beginBufferRendering();
void endBufferRendering(int bufferIndex, int x, int y, int width, int height, bool withShadow, uint8_t opacity, int xOffset, int yOffset, gui::Rect *backdrop);
void endRendering();

// The background of the render buffer currently drawn into (call it right after
// beginBufferRendering) is what is below it, i.e. the render buffers drawn before
// it composed in the same way as in endRendering, plus its own backdrop and
// shadow (withShadow and backdrop as passed to endBufferRendering; the shadow
// shows in the rounded corners of the page). Used by the page with transparent
// background. Returns true if the background changed since the previous frame,
// so the whole buffer must be drawn again (never on a display with full
// redraw, where a change below draws the whole frame again).
bool setBufferBackgroundBelow(int x, int y, int width, int height, gui::Rect *backdrop, bool withShadow = false);
// draws the background set with setBufferBackgroundBelow (does nothing if not set)
void drawBufferBackground(int x1, int y1, int x2, int y2);

// All drawing to the render buffer is clipped to the clip rectangle, which is
// the whole display by default (x2 and y2 are inclusive).
struct ClipRect {
    int x1;
    int y1;
    int x2;
    int y2;
};
// Sets the clip rectangle to the intersection of the current clip rectangle and
// the given rectangle. Returns the previous clip rectangle, which must be restored
// with restoreClipRect.
ClipRect intersectClipRect(int x, int y, int width, int height);
void restoreClipRect(const ClipRect &previousClipRect);
const ClipRect &getClipRect();

// The rectangle (inclusive) of the current buffer is drawn into directly (not
// with the drawing functions): it is added to the damage, inside the clip
// rectangle.
void addDamageRect(int x1, int y1, int x2, int y2);

VideoBuffer getBufferPointer();

#if defined(__EMSCRIPTEN__)
// Emscripten has no window, the web page draws the frames: the last finished
// frame (DISPLAY_WIDTH x DISPLAY_HEIGHT pixels, RGBA) and counter, which is
// incremented with every new frame. nullptr before the first frame. The frame
// is not drawn into until the frame after the next one is started.
VideoBuffer getPresentedFrame(uint32_t &counter);
#endif

// True while the widgets are updated only to find out if something changed
// (display with full redraw, see update): the drawing functions draw nothing.
// Code that draws directly into the buffer must not draw then.
bool isDryRun();

// The RGB pixels (3 bytes each) of the frame of the device app context,
// getScreenshotWidth() x getScreenshotHeight(). Valid until releaseScreenshot.
const uint8_t *takeScreenshot();
int getScreenshotWidth();
int getScreenshotHeight();
void releaseScreenshot();

#ifdef GUI_CALC_FPS
extern bool g_calcFpsEnabled;
extern bool g_drawFpsGraphEnabled;
extern uint32_t g_fpsAvg;
void drawFpsGraph(int x, int y, int w, int h, const Style *style);
#endif

inline int getDisplayWidth() { return DISPLAY_WIDTH; }
inline int getDisplayHeight() { return DISPLAY_HEIGHT;  }

#if DISPLAY_BPP == 16
typedef uint16_t Color;
#else
typedef uint32_t Color;
#endif

// The color with its alpha (theme colors of assets with 32-bit colors can have
// one; RGB565 colors have alpha 255). TRANSPARENT_COLOR_INDEX is 0, a fully
// transparent color.
Color getColorFromIndex(uint16_t colorIndex);

// False for TRANSPARENT_COLOR_INDEX and for a color with alpha: what is below
// a background in such a color must be drawn first, the color is blended over
// it.
bool isColorOpaque(uint16_t colorIndex);

// True for TRANSPARENT_COLOR_INDEX and for a color with alpha 0.
bool isColorTransparent(uint16_t colorIndex);

struct ColorRGBA {
	uint8_t r, g, b, a;
};
void getColorRGBAFromIndex(uint16_t color, ColorRGBA *colorRGBA);

// The color with the index as the widgets of the assets have it (an index of
// external colors is one of these assets, e.g. of a module), in the theme
// themeIndex of the main assets (the first theme if there is no such theme),
// as stored, without the transformColor hook: for the colors shown outside
// the display, e.g. in a file. False if the index has no color
// (TRANSPARENT_COLOR_INDEX, out of range).
bool getThemeColorRGBA(Assets *assets, uint16_t colorIndex, int themeIndex, ColorRGBA *colorRGBA);

// get foreground color
Color getColor();

// set foreground color by index
void setColor(uint16_t colorIndex);

// set foreground color by value
void setColor(uint8_t r, uint8_t g, uint8_t b);
void setColorByValue(Color color);

// Runtime colors: color indexes RUNTIME_COLOR_INDEX_FIRST ..
// RUNTIME_COLOR_INDEX_FIRST + NUM_RUNTIME_COLORS - 1 with the opaque colors
// the application sets (transparent until set), e.g. the colors of the traces
// read from a file. An index works everywhere a color index of the main
// assets does (the transformColor hook doesn't change it).
static const uint16_t RUNTIME_COLOR_INDEX_FIRST = 0x7000;
static const int NUM_RUNTIME_COLORS = 64;
// the color index of runtime color i (0 .. NUM_RUNTIME_COLORS - 1)
uint16_t setRuntimeColor(int i, uint8_t r, uint8_t g, uint8_t b);

Color getBackColor();

// set background color by index
void setBackColor(uint16_t colorIndex);

// set background color by value
void setBackColor(uint8_t r, uint8_t g, uint8_t b);

uint8_t setOpacity(uint8_t opacity);
uint8_t getOpacity();

void getPixel(int x, int y, uint8_t *r, uint8_t *g, uint8_t *b);

// these are the basic drawing operations
void startPixelsDraw();
void drawPixel(int x, int y);
void drawPixel(int x, int y, uint8_t opacity);
void endPixelsDraw();
void fillRect(int x1, int y1, int x2, int y2);
void bitBlt(int x1, int y1, int x2, int y2, int x, int y);
void drawBitmap(Image *image, int x, int y);

// used by animation
void fillRect(void *dst, int x1, int y1, int x2, int y2);
void bitBlt(void *src, int x1, int y1, int x2, int y2);
void bitBlt(void *src, void *dst, int x1, int y1, int x2, int y2);
void bitBlt(void *src, void *dst, int sx, int sy, int sw, int sh, int dx, int dy, uint8_t opacity); // also used for buffer rendering (see endRendering)

// used by ThorVG
void bitBlt(void *src, int srcBpp, uint32_t srcLineOffset, uint16_t *dst, int x, int y, int width, int height);

// these are implemented by calling basic drawing operations
void drawHLine(int x, int y, int l);
void drawVLine(int x, int y, int l);
void drawRect(int x1, int y1, int x2, int y2);
void drawFocusFrame(int x, int y, int w, int h);

// Antialiased drawing (see raster.h), with the current opacity, clipped to the
// clip rectangle.

// Rectangle with rounded corners (see raster::roundedRect): the line in the
// foreground color if drawLine, the fill in the background color if fill. The
// optional clip rectangle (inclusive) limits the drawing further.
void fillRoundedRect(
	int x1, int y1, int x2, int y2,
	int lineWidth,
	int rtlx, int rtly, int rtrx, int rtry,
	int rbrx, int rbry, int rblx, int rbly,
	bool drawLine, bool fill,
	int clip_x1 = INT_MIN, int clip_y1 = INT_MIN, int clip_x2 = INT_MAX, int clip_y2 = INT_MAX
);

void fillRoundedRect(
	int x1, int y1, int x2, int y2,
	int lineWidth,
	int r,
	bool drawLine, bool fill,
	int clip_x1 = INT_MIN, int clip_y1 = INT_MIN, int clip_x2 = INT_MAX, int clip_y2 = INT_MAX
);

// fillRoundedRect with a line of its own width on each side (see
// raster::roundedRectSides). lineColors: the color index of each side (top,
// right, bottom, left; TRANSPARENT_COLOR_INDEX: no line there), nullptr: the
// current color everywhere.
void fillRoundedRectSides(
	int x1, int y1, int x2, int y2,
	int lineWidthTop, int lineWidthRight, int lineWidthBottom, int lineWidthLeft,
	int rtlx, int rtly, int rtrx, int rtry,
	int rbrx, int rbry, int rblx, int rbly,
	bool drawLine, bool fill,
	const uint16_t *lineColors = nullptr
);

// Keeps the corners of a box with rounded corners: what is drawn between
// beginRoundedClip and endRoundedClip outside of the rounded corners of the box
// left, top, right, bottom (pixel edges, right and bottom exclusive) with the
// radii (rtlx, rtly, rtrx, rtry, rbrx, rbry, rblx, rbly) is undone, the
// antialiased edge in part. The pairs nest. Only on displays with a 32-bit
// buffer, elsewhere it does nothing.
// The corners are blended with what is in them at beginRoundedClip: the
// background of the box, which is drawn before its content.
struct RoundedClip {
	float left, top, right, bottom;
	float radii[8];

	// set by beginRoundedClip
	int level; // -1: not active
	void *buffer;
};
void beginRoundedClip(RoundedClip &clip);
void endRoundedClip(RoundedClip &clip);

// only the line of the rectangle with rounded corners, in the foreground color,
// with any line width and radii (see raster::roundedRect)
void strokeRoundedRect(int x1, int y1, int x2, int y2, float lineWidth, const float radii[8]);

// only the line of the rectangle with rounded corners, in the foreground color
void drawRoundedRect(
	int x1, int y1, int x2, int y2,
	int lineWidth,
	int rtlx, int rtly, int rtrx, int rtry,
	int rbrx, int rbry, int rblx, int rbly
);

using Path = raster::Path;

// fills the path in the foreground color
void fillPath(const Path &path);

// line through the points of the path, with round joins and caps, in the
// foreground color
void strokePath(const Path &path, float lineWidth);

// line through the points (x and y of each point), as strokePath
void drawPolyline(const float *points, int numPoints, float lineWidth);

void drawStr(const char *text, int textLength, int x, int y, int clip_x1, int clip_y1, int clip_x2, int clip_y2, gui::font::Font &font, int cursorPosition, int startFontIndex = 0);
int getCharIndexAtPosition(int xPos, const char *text, int textLength, int x, int y, int clip_x1, int clip_y1, int clip_x2,int clip_y2, gui::font::Font &font);
int getCursorXPosition(int cursorPosition, const char *text, int textLength, int x, int y, int clip_x1, int clip_y1, int clip_x2,int clip_y2, gui::font::Font &font);
int8_t measureGlyph(int32_t encoding, gui::font::Font &font);
int measureStr(const char *text, int textLength, gui::font::Font &font, int max_width = 0, int startFontIndex = 0);
// the height of the glyphs of the text above the baseline (of the highest one),
// 0 if no glyph has pixels
int measureStrInkAbove(const char *text, int textLength, gui::font::Font &font);
int getFontIndexAtEnd(const char *text, int textLength, int fontIndex);

// The gap between the groups of digits of a number ("0.123 45"): one character
// in the text, laid out as an empty space of getDigitGroupGapWidth pixels, in
// every font (no font has a glyph for it).
static const char DIGIT_GROUP_GAP_CHAR = '\x1F';
int getDigitGroupGapWidth(gui::font::Font &font);

// Puts DIGIT_GROUP_GAP_CHAR after every three decimals of the first number in
// the text (size: the room of the text with the NUL): "0.12345 A" becomes
// "0.123 45 A". A number with four decimals or less is not changed, so no
// decimal is alone after a gap.
void groupDecimals(char *text, size_t size);

// Decodes the UTF-8 character at text into codePoint and returns the text after
// it. At the terminating NUL codePoint is 0 and text is returned. A byte that
// doesn't start a valid UTF-8 sequence, also a sequence cut short by the NUL, is
// U+FFFD and one byte long, so the decoding never steps over the NUL.
const char *decodeUtf8(const char *text, int32_t &codePoint);

// Returns the text after the character at text, as decodeUtf8, but a font tag
// that starts a font (see drawStr) is one character with its font index.
const char *skipChar(const char *text);

enum DisplayState {
    OFF,
    TURNING_ON,
    ON,
    TURNING_OFF
};

extern DisplayState g_displayState;

void markRenderBufferDirty(void);
// render buffer is dirty if something was drawn since the last clear
bool isRenderBufferDirty(void);
void clearRenderBufferDirty(void);

} // namespace display
} // namespace gui
} // namespace eez
