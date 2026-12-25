#include "core/text/font.h"

#include "core/base/log.h"
#include "core/base/memory.h"
#include "core/base/utils.h"
#include "core/text/cff_hints.h"
#include "core/text/ligatures.h"

#include <SDL3_ttf/SDL_ttf.h>
#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_DRIVER_H
#include FT_MODULE_H
#include FT_TRUETYPE_TABLES_H
#include FT_TRUETYPE_TAGS_H
#include <limits.h>
#include <math.h>
#include <string.h>

typedef enum {
    M_LINK_EM,
    M_LINK_DEFAULT,
    M_LINK_CELL,
} M_LINK_KIND;

struct FONT {
    TTF_Font *font;
    // The em size for each pixel of cell height.
    float cell_scale;
    // The cell height that the font was last sized to, and whether its em
    // size was rounded to whole pixels.
    float pixel_height;
    bool rounded;
    // The unrounded em for linear advances, and whether GDI fits them.
    float cell_em;
    bool fitted_advances;
    // usWinAscent over usWinAscent + usWinDescent, or 0 without them.
    float ascent_share;
    void *raster_face;
    // The ligatures that GDI's drawing forms, or nullptr without a GSUB
    // table.
    TEXT_LIGATURES *ligatures;
    // The stem hints of a CFF table, or nullptr without one that reads.
    TEXT_CFF_HINTS *cff_hints;
    bool native_bold;
    int32_t bold_advance_adjust;
    // The font that gives the code points font lacks, or nullptr, and
    // how GDI sizes that link.
    FONT *fallback;
    M_LINK_KIND link_kind;
};

// The ascent of Microsoft Sans Serif, which owns GDI's default font links,
// at the cell heights 1 to 127: tmAscent as GDI sizes it from its VDMX
// table.
static const uint8_t m_DefaultLinkAscents[] = {
    2,  2,  2,  3,  4,  5,  6,  7,  7,  7,  7,  10,  11,  11,  13,  13,
    14, 15, 15, 16, 16, 18, 18, 19, 20, 21, 21, 21,  23,  25,  26,  26,
    27, 27, 29, 29, 29, 31, 32, 33, 33, 35, 35, 36,  36,  37,  38,  39,
    39, 39, 41, 42, 43, 44, 44, 44, 46, 47, 48, 48,  49,  49,  51,  52,
    53, 53, 54, 54, 56, 57, 58, 58, 59, 60, 61, 62,  62,  63,  64,  64,
    66, 67, 67, 67, 69, 70, 71, 71, 72, 73, 74, 75,  76,  76,  77,  78,
    79, 80, 80, 80, 82, 83, 83, 85, 85, 85, 87, 88,  89,  89,  90,  90,
    92, 93, 94, 94, 95, 96, 97, 98, 98, 99, 99, 101, 101, 103, 103,
};

// The em size at which GDI realizes Microsoft Sans Serif, the font that
// owns Windows' default link list, at the cell heights 1 to 127
// (tmHeight - tmInternalLeading for lfHeight = cell). It comes from that
// font's hinting, so it is measured on Windows rather than computed.
static const uint8_t m_SansSerifEms[] = {
    2,   2,   3,   3,   4,   5,   6,   7,  8,   8,   8,   9,   10,  11,  12,
    13,  14,  15,  15,  16,  17,  18,  18, 19,  20,  22,  22,  22,  23,  26,
    27,  28,  29,  29,  31,  30,  32,  33, 34,  36,  36,  37,  37,  38,  39,
    40,  41,  42,  42,  42,  43,  44,  46, 47,  48,  48,  49,  50,  51,  52,
    53,  53,  54,  56,  57,  57,  58,  59, 60,  61,  62,  63,  64,  65,  66,
    67,  67,  68,  69,  70,  71,  72,  73, 73,  74,  76,  77,  77,  78,  79,
    80,  81,  82,  82,  83,  85,  86,  87, 87,  87,  88,  90,  91,  92,  93,
    93,  94,  95,  97,  97,  98,  98,  99, 101, 102, 102, 103, 104, 105, 106,
    107, 108, 108, 109, 110, 111, 112,
};

static FT_Library m_Library;
static bool m_Initialized;

static RESULT M_InitFaces(void)
{
    FAIL_IF(
        FT_Init_FreeType(&m_Library) != 0,
        "Cannot initialize glyph rasterizer");
    // GDI runs a font's hinting instructions in both directions, as
    // FreeType's version 35 interpreter does.
    const FT_UInt version = TT_INTERPRETER_VERSION_35;
    const FT_Error hinting =
        FT_Property_Set(m_Library, "truetype", "interpreter-version", &version);
    if (hinting != 0) {
        LOG_WARNING("Cannot hint glyphs as GDI does: error %d", hinting);
    }
    return OK;
}

static void M_ShutdownFaces(void)
{
    if (m_Library != nullptr) {
        FT_Done_FreeType(m_Library);
        m_Library = nullptr;
    }
}

static RESULT M_SetFaceSize(void *const handle, const float em)
{
    const uint32_t pixels = (uint32_t)fmaxf(1.0f, roundf(em));
    FAIL_IF(
        FT_Set_Pixel_Sizes(handle, 0, pixels) != 0,
        "Cannot set glyph raster size");
    return OK;
}

static bool M_HasTable(void *const handle, const FT_ULong tag)
{
    FT_ULong length = 0;
    return FT_Load_Sfnt_Table(handle, tag, 0, nullptr, &length) == 0
        && length != 0;
}

static RESULT M_LoadLigatures(void *const handle, TEXT_LIGATURES **const out)
{
    *out = nullptr;
    FT_ULong length = 0;
    if (FT_Load_Sfnt_Table(handle, TTAG_GSUB, 0, nullptr, &length) != 0
        || length == 0) {
        return OK;
    }
    uint8_t *const table = Mem_Alloc(length);
    RESULT result = OK;
    if (FT_Load_Sfnt_Table(handle, TTAG_GSUB, 0, table, &length) != 0) {
        result = FAIL("Cannot read the font's GSUB table");
    } else {
        result = TextLigatures_Load(table, length, out);
    }
    Mem_Free(table);
    return result;
}

static RESULT M_LoadCffHints(void *const handle, TEXT_CFF_HINTS **const out)
{
    *out = nullptr;
    FT_ULong length = 0;
    if (FT_Load_Sfnt_Table(handle, TTAG_CFF, 0, nullptr, &length) != 0
        || length == 0) {
        return OK;
    }
    uint8_t *const table = Mem_Alloc(length);
    RESULT result = OK;
    if (FT_Load_Sfnt_Table(handle, TTAG_CFF, 0, table, &length) != 0) {
        result = FAIL("Cannot read the font's CFF table");
    } else {
        result = TextCffHints_Load(table, length, out);
    }
    Mem_Free(table);
    return result;
}

static RESULT M_OpenFace(
    const uint8_t *const data, const size_t size, const int32_t face_index,
    const float em, void **const out)
{
    *out = nullptr;
    FAIL_IF(size > LONG_MAX, "Font data exceeds the rasterizer limit");
    FT_Face face;
    FAIL_IF(
        FT_New_Memory_Face(m_Library, data, (FT_Long)size, face_index, &face)
            != 0,
        "Cannot open glyph rasterizer font");
    const RESULT result = M_SetFaceSize(face, em);
    if (!IS_OK(result)) {
        FT_Done_Face(face);
        return result;
    }
    *out = face;
    return OK;
}

static void M_CloseFace(void *const face)
{
    if (face != nullptr) {
        FT_Done_Face(face);
    }
}

// Reads a big-endian number of bytes bytes.
static uint32_t M_ReadBe(const uint8_t *const data, const int32_t bytes)
{
    uint32_t value = 0;
    for (int32_t i = 0; i < bytes; i++) {
        value = value << 8 | data[i];
    }
    return value;
}

// Returns the em size for each pixel of cell height: units per em of the
// head table over usWinAscent + usWinDescent of the OS/2 table, and gives
// the share of the cell above the baseline, usWinAscent over the same sum.
// Returns 1 and gives 0 when the data lacks either table. A collection
// uses its first font, as the font of face_index.
static float M_CellScale(
    const uint8_t *const data, const size_t size, const int32_t face_index,
    float *const ascent_share)
{
    *ascent_share = 0.0f;
    size_t base = 0;
    if (size >= 16 && memcmp(data, "ttcf", 4) == 0) {
        const size_t entry = 12 + (size_t)face_index * 4;
        if (face_index >= (int32_t)M_ReadBe(data + 8, 4) || entry + 4 > size) {
            return 1.0f;
        }
        base = M_ReadBe(data + entry, 4);
    }
    if (base > size || size - base < 12) {
        return 1.0f;
    }
    const uint32_t count = M_ReadBe(data + base + 4, 2);
    uint32_t units = 0;
    uint32_t cell = 0;
    uint32_t ascent = 0;
    for (uint32_t i = 0; i < count; i++) {
        const size_t record = base + 12 + (size_t)i * 16;
        if (record + 16 > size) {
            break;
        }
        const size_t offset = M_ReadBe(data + record + 8, 4);
        const size_t length = M_ReadBe(data + record + 12, 4);
        if (offset > size || length > size - offset) {
            continue;
        }
        if (memcmp(data + record, "head", 4) == 0 && length >= 20) {
            units = M_ReadBe(data + offset + 18, 2);
        } else if (memcmp(data + record, "OS/2", 4) == 0 && length >= 78) {
            ascent = M_ReadBe(data + offset + 74, 2);
            cell = ascent + M_ReadBe(data + offset + 76, 2);
        }
    }
    if (units != 0 && cell != 0) {
        *ascent_share = (float)ascent / (float)cell;
    }
    return units != 0 && cell != 0 ? (float)units / (float)cell : 1.0f;
}

// Keeps GDI's one-pixel advance for synthetic bold instead of SDL_ttf's
// size-dependent overhang.
static RESULT M_UpdateBoldAdvance(FONT *const font)
{
    font->bold_advance_adjust = 0;
    if (font->native_bold) {
        return OK;
    }
    const TTF_FontStyleFlags previous = TTF_GetFontStyle(font->font);
    int regular;
    int bold;
    TTF_SetFontStyle(font->font, TTF_STYLE_NORMAL);
    const bool measured_regular = TTF_GetGlyphMetrics(
        font->font, ' ', nullptr, nullptr, nullptr, nullptr, &regular);
    TTF_SetFontStyle(font->font, TTF_STYLE_BOLD);
    const bool measured_bold = TTF_GetGlyphMetrics(
        font->font, ' ', nullptr, nullptr, nullptr, nullptr, &bold);
    TTF_SetFontStyle(font->font, previous);
    FAIL_IF(
        !measured_regular || !measured_bold, "Cannot measure bold advance: %s",
        SDL_GetError());
    font->bold_advance_adjust = regular + 1 - bold;
    return OK;
}

static RESULT M_SetEm(FONT *const font, const float em)
{
    if (TTF_GetFontSize(font->font) != em) {
        FAIL_IF(
            !TTF_SetFontSize(font->font, em), "Cannot resize font: %s",
            SDL_GetError());
        MUST(M_SetFaceSize(font->raster_face, em));
        MUST(M_UpdateBoldAdvance(font));
    }
    return OK;
}

// The em size at which GDI links the fonts on its default list to a font
// whose cell height is cell. RFONTOBJ::ComputeEUDCLogfont takes the em of
// the font that owns the list, Microsoft Sans Serif, and then moves ems 11
// and 13 up to 12 and 15.
static int32_t M_DefaultLinkEm(const int32_t cell)
{
    const int32_t count = (int32_t)ARRAY_SIZE(m_SansSerifEms);
    int32_t em = (int32_t)roundf((float)cell * 2048.0f / 2318.0f);
    if (cell <= count) {
        em = m_SansSerifEms[cell - 1];
    }
    if (em == 11 && cell > 11) {
        return 12;
    }
    if (em == 13 && cell > 14) {
        return 15;
    }
    return em;
}

// Sizes the fallbacks of font as GDI's font linking sizes the linked
// fonts: to font's em size em, their own cell size, or for the default
// list to the em that only font's cell height decides.
static RESULT M_SetLinked(
    FONT *const font, const float em, const float pixel_height,
    const bool rounded)
{
    const int32_t cell = (int32_t)roundf(pixel_height);
    const FONT *parent = font;
    float parent_em = em;
    for (FONT *f = font->fallback; f != nullptr; f = f->fallback) {
        float linked = parent_em;
        float cell_em = linked;
        if (parent->link_kind == M_LINK_CELL) {
            cell_em = pixel_height * f->cell_scale;
            linked = rounded ? fmaxf(1.0f, roundf(cell_em)) : cell_em;
        } else if (parent->link_kind == M_LINK_DEFAULT) {
            linked = em;
            if (rounded && cell >= 1) {
                linked = (float)M_DefaultLinkEm(cell);
            }
            cell_em = linked;
        }
        MUST(M_SetEm(f, linked));
        f->cell_em = cell_em;
        f->pixel_height = pixel_height;
        f->rounded = rounded;
        parent = f;
        parent_em = linked;
    }
    return OK;
}

// Sizes font to pixel_height by its own cell metrics. With rounded,
// rounds each em size to whole pixels. Each fallback uses the sizing
// of its own link.
static RESULT M_SetCell(
    FONT *const font, const float pixel_height, const bool rounded)
{
    float em = pixel_height * font->cell_scale;
    if (rounded) {
        em = roundf(em);
        if (em < 1.0f) {
            em = 1.0f;
        }
    }
    MUST(M_SetEm(font, em));
    font->cell_em = pixel_height * font->cell_scale;
    font->pixel_height = pixel_height;
    font->rounded = rounded;
    return M_SetLinked(font, em, pixel_height, rounded);
}

RESULT Font_Init(void)
{
    if (!m_Initialized) {
        FAIL_IF(!TTF_Init(), "Cannot initialize fonts: %s", SDL_GetError());
        const RESULT raster = M_InitFaces();
        if (!IS_OK(raster)) {
            TTF_Quit();
            return raster;
        }
        m_Initialized = true;
    }
    return OK;
}

void Font_Shutdown(void)
{
    if (m_Initialized) {
        M_ShutdownFaces();
        TTF_Quit();
        m_Initialized = false;
    }
}

RESULT Font_Open(
    const void *const data, const size_t size, const int32_t face_index,
    const float pixel_height, FONT **const out)
{
    *out = nullptr;
    FAIL_IF(!m_Initialized, "Fonts are not initialized");
    FAIL_IF(
        data == nullptr || face_index < 0 || !isfinite(pixel_height)
            || pixel_height <= 0.0f || pixel_height > 4096.0f,
        "Invalid font data or size");
    FAIL_IF(size == 0, "Empty font data");
    SDL_IOStream *const stream = SDL_IOFromConstMem(data, size);
    if (stream == nullptr) {
        return FAIL("Cannot open font data: %s", SDL_GetError());
    }
    float ascent_share;
    const float cell_scale = M_CellScale(data, size, face_index, &ascent_share);
    const SDL_PropertiesID props = SDL_CreateProperties();
    SDL_SetPointerProperty(
        props, TTF_PROP_FONT_CREATE_IOSTREAM_POINTER, stream);
    SDL_SetBooleanProperty(
        props, TTF_PROP_FONT_CREATE_IOSTREAM_AUTOCLOSE_BOOLEAN, true);
    SDL_SetFloatProperty(
        props, TTF_PROP_FONT_CREATE_SIZE_FLOAT, pixel_height * cell_scale);
    SDL_SetNumberProperty(props, TTF_PROP_FONT_CREATE_FACE_NUMBER, face_index);
    TTF_Font *const face = TTF_OpenFontWithProperties(props);
    SDL_DestroyProperties(props);
    if (face == nullptr) {
        return FAIL("Cannot open font: %s", SDL_GetError());
    }
    FONT *const font = Mem_AllocZ(sizeof(*font));
    font->font = face;
    font->cell_scale = cell_scale;
    font->pixel_height = pixel_height;
    font->cell_em = pixel_height * cell_scale;
    font->ascent_share = ascent_share;
    font->native_bold = (TTF_GetFontStyle(face) & TTF_STYLE_BOLD) != 0;
    const RESULT raster = M_OpenFace(
        data, size, face_index, TTF_GetFontSize(face), &font->raster_face);
    if (!IS_OK(raster)) {
        Font_Close(font);
        return raster;
    }
    const TT_Header *const head =
        FT_Get_Sfnt_Table(font->raster_face, ft_sfnt_head);
    font->fitted_advances = M_HasTable(font->raster_face, TTAG_fpgm)
        || M_HasTable(font->raster_face, TTAG_prep)
        || (head != nullptr && (head->Flags & 0x10) != 0);
    const RESULT ligatures =
        M_LoadLigatures(font->raster_face, &font->ligatures);
    if (!IS_OK(ligatures)) {
        Font_Close(font);
        return ligatures;
    }
    // A CFF table that cannot be read leaves the font without hints, and
    // its glyphs draw from FreeType's outline unhinted.
    Result_Log(
        M_LoadCffHints(font->raster_face, &font->cff_hints), LOG_LEVEL_WARNING);
    const RESULT metrics = M_UpdateBoldAdvance(font);
    if (!IS_OK(metrics)) {
        Font_Close(font);
        return metrics;
    }
    *out = font;
    return OK;
}

static RESULT M_SetSize(
    FONT *const font, const float pixel_height, const bool rounded)
{
    FAIL_IF(
        font == nullptr || !isfinite(pixel_height) || pixel_height <= 0.0f
            || pixel_height > 4096.0f,
        "Invalid font size");
    return M_SetCell(font, pixel_height, rounded);
}

float Font_GetEmSize(const FONT *const font)
{
    return TTF_GetFontSize(font->font);
}

RESULT Font_SetEmToCell(FONT *const font)
{
    FAIL_IF(font == nullptr, "Missing font");
    const float pixel_height = TTF_GetFontSize(font->font) / font->cell_scale;
    for (FONT *f = font; f != nullptr; f = f->fallback) {
        f->cell_scale = 1.0f;
    }
    return M_SetCell(font, pixel_height, false);
}

RESULT Font_SetSize(FONT *const font, const float pixel_height)
{
    return M_SetSize(font, pixel_height, false);
}

// Returns the Windows ascent of font in whole pixels, where GDI puts the
// baseline: the cell height's share above the baseline, rounded, even
// where GDI rounds the em size to fewer pixels. Needs a Windows ascent
// (ascent_share above 0).
static int32_t M_GetWindowsAscent(const FONT *const font)
{
    return (int32_t)roundf(font->pixel_height * font->ascent_share);
}

RESULT Font_SetSizeRounded(
    FONT *const font, const float pixel_height, int32_t *const offset_y)
{
    FAIL_IF(offset_y == nullptr, "Missing font baseline offset");
    *offset_y = 0;
    MUST(M_SetSize(font, pixel_height, true));
    if (font->ascent_share > 0.0f) {
        *offset_y = M_GetWindowsAscent(font) - TTF_GetFontAscent(font->font);
    }
    return OK;
}

static void M_AttachFallback(
    FONT *const font, FONT *const fallback, const M_LINK_KIND kind)
{
    font->link_kind = fallback != nullptr ? kind : M_LINK_EM;
    if (font->fallback != nullptr) {
        TTF_RemoveFallbackFont(font->font, font->fallback->font);
        Font_Close(font->fallback);
    }
    font->fallback = fallback;
    if (fallback == nullptr) {
        return;
    }
    Result_Log(
        M_SetLinked(
            font, TTF_GetFontSize(font->font), font->pixel_height,
            font->rounded),
        LOG_LEVEL_WARNING);
    if (!TTF_AddFallbackFont(font->font, fallback->font)) {
        LOG_WARNING("Cannot add a fallback font: %s", SDL_GetError());
    }
}

void Font_SetFallback(FONT *const font, FONT *const fallback)
{
    M_AttachFallback(font, fallback, M_LINK_EM);
}

void Font_SetDefaultFallback(FONT *const font, FONT *const fallback)
{
    M_AttachFallback(font, fallback, M_LINK_DEFAULT);
}

void Font_SetCellFallback(FONT *const font, FONT *const fallback)
{
    M_AttachFallback(font, fallback, M_LINK_CELL);
}

static int32_t M_DefaultDrop(const FONT *const font)
{
    if (font->ascent_share <= 0.0f) {
        return 0;
    }
    const int32_t ascent = M_GetWindowsAscent(font);
    const int32_t cell = (int32_t)roundf(font->pixel_height);
    const int32_t count = (int32_t)ARRAY_SIZE(m_DefaultLinkAscents);
    int32_t link_ascent = 0;
    if (cell >= 1 && cell <= count) {
        link_ascent = m_DefaultLinkAscents[cell - 1];
    } else {
        link_ascent = (int32_t)roundf((float)cell * 1888.0f / 2318.0f);
    }
    return (link_ascent > ascent) - (link_ascent < ascent);
}

static int32_t M_CellAscent(const FONT *const font)
{
    if (font->ascent_share > 0.0f) {
        return M_GetWindowsAscent(font);
    }
    return TTF_GetFontAscent(font->font);
}

int32_t Font_GetFallbackDrop(
    const FONT *const font, const FONT *const glyph_font)
{
    if (glyph_font == font) {
        return 0;
    }
    int32_t drop = 0;
    for (const FONT *parent = font; parent->fallback != nullptr;
         parent = parent->fallback) {
        const FONT *const linked = parent->fallback;
        if (parent->link_kind == M_LINK_CELL) {
            drop = M_CellAscent(linked) - M_CellAscent(font);
        } else if (parent->link_kind == M_LINK_DEFAULT) {
            drop = M_DefaultDrop(font);
        }
        if (linked == glyph_font) {
            return drop;
        }
    }
    return 0;
}

int32_t Font_GetCellBottom(const FONT *const font)
{
    if (font->ascent_share <= 0.0f) {
        return 0;
    }
    const int32_t cell = (int32_t)roundf(font->pixel_height);
    return TTF_GetFontAscent(font->font) - M_GetWindowsAscent(font) + cell;
}

void Font_Close(FONT *const font)
{
    if (font != nullptr) {
        M_CloseFace(font->raster_face);
        TextLigatures_Free(font->ligatures);
        TextCffHints_Free(font->cff_hints);
        TTF_CloseFont(font->font);
        Font_Close(font->fallback);
        Mem_Free(font);
    }
}

TTF_Font *Font_GetTtf(const FONT *const font)
{
    return font->font;
}

void *Font_GetRasterFace(const FONT *const font)
{
    return font->raster_face;
}

const TEXT_LIGATURES *Font_GetLigatures(const FONT *const font)
{
    return font->ligatures;
}

const TEXT_CFF_HINTS *Font_GetCffHints(const FONT *const font)
{
    return font->cff_hints;
}

float Font_GetAdvanceEm(const FONT *const font)
{
    return font->fitted_advances ? 0.0f : font->cell_em;
}

int32_t Font_GetBoldAdvanceAdjust(const FONT *const font)
{
    return font->bold_advance_adjust;
}

const FONT *Font_GetFallback(const FONT *const font)
{
    return font->fallback;
}
