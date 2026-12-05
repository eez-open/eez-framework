/*
 * eez-framework
 *
 * MIT License
 * Copyright 2024 Envox d.o.o.
 * Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the “Software”), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:
 * The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.
 * THE SOFTWARE IS PROVIDED “AS IS”, WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
 */

#include <eez/conf-internal.h>

#include <assert.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>

#include <eez/core/alloc.h>
#include <eez/core/os.h>
#include <eez/core/memory.h>
#include <eez/core/debug.h>
#include <eez/core/assets.h>
#include <eez/gui/vector_font.h>
#include <eez/flow/flow.h>

#if EEZ_FOR_LVGL_LZ4_OPTION
#include <eez/libs/lz4/lz4.h>
#endif

#if EEZ_OPTION_GUI
#include <eez/gui/gui.h>
#include <eez/gui/widget.h>
using namespace eez::gui;
#endif

#if OPTION_SCPI
#include <scpi/scpi.h>
#else
#define SCPI_ERROR_OUT_OF_DEVICE_MEMORY -321
#define SCPI_ERROR_INVALID_BLOCK_DATA -161
#endif

namespace eez {

Assets *g_mainAssets;
bool g_mainAssetsAreMutable;

////////////////////////////////////////////////////////////////////////////////

void fixOffsets(Assets *assets);

bool decompressAssetsData(const uint8_t *assetsData, uint32_t assetsDataSize, Assets *decompressedAssets, uint32_t maxDecompressedAssetsSize, int *err) {
#if EEZ_FOR_LVGL_LZ4_OPTION
	uint32_t compressedDataOffset;
	uint32_t decompressedSize;

	// the header with the compressed assets tag and at least one byte of
	// compressed data
	if (assetsDataSize <= sizeof(Header) || ((const Header *)assetsData)->tag != HEADER_TAG_COMPRESSED) {
		if (err) {
			*err = SCPI_ERROR_INVALID_BLOCK_DATA;
		}
		return false;
	}

	auto header = (Header *)assetsData;

	compressedDataOffset = sizeof(Header);
	decompressedSize = header->decompressedSize;

// disable warning: offsetof within non-standard-layout type ... is conditionally-supported [-Winvalid-offsetof]
#ifdef __GNUC__
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Winvalid-offsetof"
#endif

	auto decompressedDataOffset = offsetof(Assets, settings);

#ifdef __GNUC__
#pragma GCC diagnostic pop
#endif

	// compared without the sum, which can overflow a 32-bit size_t; LZ4 takes
	// the size as an int
	if (maxDecompressedAssetsSize < decompressedDataOffset || decompressedSize > maxDecompressedAssetsSize - decompressedDataOffset || decompressedSize > INT_MAX) {
		if (err) {
			*err = SCPI_ERROR_OUT_OF_DEVICE_MEMORY;
		}
		return false;
	}

	decompressedAssets->projectMajorVersion = header->projectMajorVersion;
	decompressedAssets->projectMinorVersion = header->projectMinorVersion;
	decompressedAssets->assetsType = header->assetsType;

	int compressedSize = (int)(assetsDataSize - compressedDataOffset);

    int decompressResult = LZ4_decompress_safe(
		(const char *)(assetsData + compressedDataOffset),
		(char *)decompressedAssets + decompressedDataOffset,
		compressedSize,
		decompressedSize
	);

	if (decompressResult != (int)decompressedSize) {
		if (err) {
			*err = SCPI_ERROR_INVALID_BLOCK_DATA;
		}
		return false;
	}
	return true;
#else
    EEZ_UNUSED(assetsData);
    EEZ_UNUSED(assetsDataSize);
    EEZ_UNUSED(decompressedAssets);
    EEZ_UNUSED(maxDecompressedAssetsSize);
    if (err) {
        *err = -1;
    }
    return false;
#endif
}

static void allocMemoryForDecompressedAssets(const uint8_t *assetsData, uint32_t assetsDataSize, uint8_t *&decompressedAssetsMemoryBuffer, uint32_t &decompressedAssetsMemoryBufferSize) {
    EEZ_UNUSED(assetsDataSize);

// disable warning: offsetof within non-standard-layout type ... is conditionally-supported [-Winvalid-offsetof]
#ifdef __GNUC__
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Winvalid-offsetof"
#endif

	auto decompressedDataOffset = offsetof(Assets, settings);

#ifdef __GNUC__
#pragma GCC diagnostic pop
#endif

    auto header = (Header *)assetsData;
    assert (header->tag == HEADER_TAG_COMPRESSED);
    uint32_t decompressedSize = header->decompressedSize;

    decompressedAssetsMemoryBufferSize = (uint32_t)(decompressedDataOffset + decompressedSize);

    decompressedAssetsMemoryBuffer = (uint8_t *)eez::alloc(decompressedAssetsMemoryBufferSize, 0x587da194);
    if (decompressedAssetsMemoryBuffer) {
        // the fields before the settings are not in the compressed data
        memset(decompressedAssetsMemoryBuffer, 0, decompressedDataOffset);
    }
}

void loadMainAssets(const uint8_t *assets, uint32_t assetsSize) {
#if EEZ_OPTION_GUI && EEZ_OPTION_GUI_VECTOR_FONTS
    // the cached vector fonts are of the previous assets
    gui::vector_font::reset();
#endif

    auto header = (Header *)assets;
    if (header->tag == HEADER_TAG) {
		// assets are stored inside ROM as uncompressed data,
		// so we don't need to allocate memory from RAM.
		// Also, see initGlobalVariables.
        g_mainAssets = (Assets *)(assets + sizeof(uint32_t)/* skip HEADER_TAG*/);
		g_mainAssetsAreMutable = false;
    } else {
        // a buffer of the size of the decompressed assets
        uint8_t *decompressedAssetsBuffer = nullptr;
        uint32_t decompressedAssetsBufferSize = 0;
        allocMemoryForDecompressedAssets(assets, assetsSize, decompressedAssetsBuffer, decompressedAssetsBufferSize);
        assert(decompressedAssetsBuffer);
        g_mainAssets = (Assets *)decompressedAssetsBuffer;
		g_mainAssetsAreMutable = true;
        g_mainAssets->external = false;
        auto decompressedSize = decompressAssetsData(assets, assetsSize, g_mainAssets, decompressedAssetsBufferSize, nullptr);
        assert(decompressedSize);
    }
}

////////////////////////////////////////////////////////////////////////////////

#if EEZ_OPTION_GUI

// the page of the assets (the page id counts from 1), nullptr for no assets or
// a page id out of the range of their pages (e.g. EEZ_PAGE_ID_NONE of the
// default resolveExternalPage hook)
static const gui::PageAsset *getAssetsPage(Assets *assets, int pageId) {
	if (assets == nullptr || pageId <= 0 || pageId > (int)assets->pages.count) {
		return nullptr;
	}
	return assets->pages[pageId - 1];
}

const gui::PageAsset* getPageAsset(int pageId) {
	if (pageId > 0) {
		return getAssetsPage(g_mainAssets, pageId);
	} else if (pageId < 0) {
		Assets* assets = nullptr;
		int externalPageId = g_hooks.resolveExternalPage(pageId, &assets);
		return getAssetsPage(assets, externalPageId);
	}
	return nullptr;
}

const gui::PageAsset *getPageAsset(int pageId, WidgetCursor& widgetCursor) {
	if (pageId > 0) {
		auto page = getAssetsPage(g_mainAssets, pageId);
		if (page) {
		    widgetCursor.assets = g_mainAssets;
			widgetCursor.flowState = flow::getPageFlowState(g_mainAssets, pageId - 1, widgetCursor);
		}
		return page;
	} else if (pageId < 0) {
		Assets* assets = widgetCursor.assets;
		int externalPageId = g_hooks.resolveExternalPage(pageId, &assets);
		auto page = getAssetsPage(assets, externalPageId);
		if (page) {
			widgetCursor.assets = assets;
			widgetCursor.flowState = flow::getPageFlowState(assets, externalPageId - 1, widgetCursor);
		}
		return page;
    }
	return nullptr;
}

const gui::Style *getStyleNoVariant(int styleID) {
	if (styleID > 0) {
		if (styleID <= (int)g_mainAssets->styles.count) {
			return g_mainAssets->styles[styleID - 1];
		}
	} else if (styleID < 0) {
		auto assets = g_widgetCursor.assets;
		int id = -styleID - 1;
		if (assets != nullptr && assets != g_mainAssets && id < (int)assets->styles.count) {
			return assets->styles[id];
		}
	}
	// no style with the id
	return g_mainAssets->styles[EEZ_STYLE_ID_DEFAULT - 1];
}

static int g_styleVariant;

int setStyleVariant(int variant) {
    int previous = g_styleVariant;
    g_styleVariant = variant;
    return previous;
}

int getStyleVariant() {
    return g_styleVariant;
}

const gui::Style *getStyle(int styleID) {
    const gui::Style *style = getStyleNoVariant(styleID);
    if (g_styleVariant > 0) {
        int variantStyleID = gui::getVariantStyleId(style, g_styleVariant);
        if (variantStyleID != 0) {
            return getStyleNoVariant(variantStyleID);
        }
    }
    return style;
}

const gui::FontData *getFontData(int fontID) {
	if (fontID > 0) {
		if (fontID > (int)g_mainAssets->fonts.count) {
			return nullptr;
		}
		return g_mainAssets->fonts[fontID - 1];
	} else if (fontID < 0) {
		auto assets = g_widgetCursor.assets;
		int id = -fontID - 1;
		if (assets == nullptr || assets == g_mainAssets || id >= (int)assets->fonts.count) {
			return nullptr;
		}
		return assets->fonts[id];

	}
	return nullptr;
}

const gui::Bitmap *getBitmap(int bitmapID) {
	if (bitmapID > 0) {
		if (bitmapID > (int)g_mainAssets->bitmaps.count) {
			return nullptr;
		}
		return g_mainAssets->bitmaps[bitmapID - 1];
	} else if (bitmapID < 0) {
		auto assets = g_widgetCursor.assets;
		int id = -bitmapID - 1;
		if (assets == nullptr || assets == g_mainAssets || id >= (int)assets->bitmaps.count) {
			return nullptr;
		}
		return assets->bitmaps[id];		
	}
	return nullptr;
}

const int getBitmapIdByName(const char *bitmapName) {
    for (uint32_t i = 0; i < g_mainAssets->bitmaps.count; i++) {
		if (strcmp(g_mainAssets->bitmaps[i]->name, bitmapName) == 0) {
            return i + 1;
        }
	}
    return 0;
}

#endif // EEZ_OPTION_GUI

int getThemesCount() {
	return (int)g_mainAssets->colorsDefinition->themes.count;
}

static Theme *getTheme(int i) {
    if (i < 0 || i >= (int)g_mainAssets->colorsDefinition->themes.count) {
        return nullptr;
    }
    return g_mainAssets->colorsDefinition->themes[i];
}

const char *getThemeName(int i) {
    auto theme = getTheme(i);
    if (!theme) {
	    return "";
    }
    return static_cast<const char *>(theme->name);
}

uint32_t getThemeColorsCount(int themeIndex) {
    auto theme = getTheme(themeIndex);
    if (!theme) {
	    return 0;
    }
	return theme->colors.count;
}

const void *getThemeColors(int themeIndex) {
    auto theme = getTheme(themeIndex);
    if (!theme) {
	    return nullptr;
    }
	return theme->colors.items;
}

const void *getColors() {
	return g_mainAssets->colorsDefinition->colors.items;
}

#if EEZ_OPTION_GUI

const char *getActionName(const WidgetCursor &widgetCursor, int16_t actionId) {
	if (actionId == 0) {
		return nullptr;
	}

	if (!widgetCursor.assets) {
		return "";
	}

	// a negative id (a user action) is the same action
	int index = (actionId < 0 ? -actionId : actionId) - 1;
	if (index >= (int)widgetCursor.assets->actionNames.count) {
		// no name, e.g. the main assets don't have the action names
		return "";
	}

	return widgetCursor.assets->actionNames[index];
}

int16_t getDataIdFromName(const WidgetCursor &widgetCursor, const char *name) {
	if (!widgetCursor.assets) {
		return 0;
	}

	for (uint32_t i = 0; i < widgetCursor.assets->variableNames.count; i++) {
		if (strcmp(widgetCursor.assets->variableNames[i], name) == 0) {
			return -((int16_t)i + 1);
		}
	}
	return 0;
}

#endif // EEZ_OPTION_GUI

} // namespace eez
