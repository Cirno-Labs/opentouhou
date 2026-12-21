#include "stg/text_font.h"

#include "core/text/font_registry.h"

#define M_GOTHIC "ＭＳ ゴシック"
#define M_UI_GOTHIC "MS UI Gothic"
#define M_SYMBOL "Segoe UI Symbol"
#define M_FREE_GOTHIC "IPAGothic"
#define M_FREE_UI_GOTHIC "IPAPGothic"

// Opens family linked with fallback_family, or returns nullptr when family
// does not open. A missing fallback is left out.
static FONT *M_OpenLinked(
    const char *const family, const char *const fallback_family,
    const float pixel_height)
{
    FONT *font = nullptr;
    if (!Result_Ignore(FontRegistry_Open(family, pixel_height, &font))) {
        return nullptr;
    }
    FONT *fallback = nullptr;
    if (Result_Ignore(
            FontRegistry_Open(fallback_family, pixel_height, &fallback))) {
        Font_SetFallback(font, fallback);
    }
    return font;
}

// Names a font linked with its fallback, and the free fonts that stand in
// for both.
typedef struct {
    const char *family;
    const char *fallback_family;
    const char *free_family;
    const char *free_fallback_family;
} M_PAIR;

// ＭＳ ゴシック linked with MS UI Gothic: the default font.
static const M_PAIR m_Gothic = {
    .family = M_GOTHIC,
    .fallback_family = M_UI_GOTHIC,
    .free_family = M_FREE_GOTHIC,
    .free_fallback_family = M_FREE_UI_GOTHIC,
};

// MS UI Gothic linked with ＭＳ ゴシック: what GDI links a font to.
static const M_PAIR m_UiGothic = {
    .family = M_UI_GOTHIC,
    .fallback_family = M_GOTHIC,
    .free_family = M_FREE_UI_GOTHIC,
    .free_fallback_family = M_FREE_GOTHIC,
};

// Opens the pair's family linked with its fallback, else the free pair
// sized em to cell, or returns nullptr when neither opens.
static FONT *M_OpenPair(const M_PAIR *const pair, const float pixel_height)
{
    FONT *const font =
        M_OpenLinked(pair->family, pair->fallback_family, pixel_height);
    if (font != nullptr) {
        return font;
    }
    FONT *const free_font = M_OpenLinked(
        pair->free_family, pair->free_fallback_family, pixel_height);
    if (free_font != nullptr
        && !Result_Log(Font_SetEmToCell(free_font), LOG_LEVEL_WARNING)) {
        Font_Close(free_font);
        return nullptr;
    }
    return free_font;
}

RESULT TextFont_Open(
    const char *const family, const float pixel_height, FONT **const out)
{
    *out = nullptr;
    if (family != nullptr
        && Result_Log(
            FontRegistry_Open(family, pixel_height, out), LOG_LEVEL_WARNING)) {
        FONT *const fallback = M_OpenPair(&m_UiGothic, pixel_height);
        FONT *symbol = nullptr;
        if (Result_Ignore(FontRegistry_Open(M_SYMBOL, pixel_height, &symbol))) {
            Font_SetDefaultFallback(symbol, fallback);
            Font_SetCellFallback(*out, symbol);
        } else if (fallback != nullptr) {
            Font_SetDefaultFallback(*out, fallback);
        }
        return OK;
    }
    *out = M_OpenPair(&m_Gothic, pixel_height);
    FAIL_IF(
        *out == nullptr, "No font has the family %s or %s", M_GOTHIC,
        M_FREE_GOTHIC);
    return OK;
}
