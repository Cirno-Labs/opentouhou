#include "th10/ascii.h"

#include "th10/render.h"

#include "core/base/color.h"
#include "stg/chain.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#define M_TEXT_SLOT 0
#define M_CALC_PRIORITY 4
#define M_DRAW_PRIORITY 0x30
#define M_LATE_DRAW_PRIORITY 0x26
#define M_FPS_DRAW_PRIORITY 0x2f
#define M_LOADING_END_INTERRUPT 1
#define M_GLYPH_ADVANCE 9
#define M_LINE_HEIGHT 14.0f
#define M_SMALL_ADVANCE 7.0f
#define M_SMALL_LINE_HEIGHT 9.0f
#define M_CAPTURE_SCRIPT 0 // capture.anm's copy of the play area
#define M_SHADOW_OFFSET 2.0f

static ASCII_TEXT m_Text;
const ASCII_TEXT *const g_AsciiText = &m_Text;

static CHAIN_ELEM m_CalcElem;
static CHAIN_ELEM m_DrawElem;
static CHAIN_ELEM m_LateDrawElem;
static CHAIN_ELEM m_FpsDrawElem;

// The frame rate counter's place, and the rates below which it turns blue
// and then pale blue.
static const VEC3 m_FpsPos = { 590.0f, 470.0f, 0.0f };
#define M_FPS_LOW 30.0f
#define M_FPS_FAIR 40.0f

static CHAIN_STATUS M_Calc(void *const arg)
{
    ASCII_TEXT *const text = arg;
    if (!text->active) {
        return CHAIN_CONTINUE;
    }
    text->string_count = 0;
    text->late_string_count = 0;
    text->update_count++;
    return CHAIN_CONTINUE;
}

// Selects the render stage of string, if it differs from the one that
// in_play_area says is selected.
static void M_SelectStage(
    const ASCII_STRING *const string, bool *const in_play_area)
{
    if (*in_play_area == string->in_play_area) {
        return;
    }
    *in_play_area = string->in_play_area;
    Render_Select(*in_play_area ? RENDER_STAGE_PLAY_AREA : RENDER_STAGE_SCREEN);
}

static void M_DrawGlyph(
    ASCII_TEXT *const text, const int32_t sprite, const uint32_t color)
{
    ANM_VM *const glyph = &text->glyph;
    Anm_SetSprite(glyph, sprite);
    glyph->color = color;
    Anm_DrawSprite(glyph, Render_GetDraw());
}

// Draws strings, count of them, glyph by glyph. A '\n' starts a new line;
// a ' ' only advances. Selects the screen's render stage again at the end
// when the last string was in the play area, as the original does.
static void M_DrawStrings(
    ASCII_TEXT *const text, const ASCII_STRING *const strings,
    const int32_t count, const bool rounded_when_unscaled)
{
    ANM_VM *const glyph = &text->glyph;
    glyph->visible = true;
    glyph->anchor_x = ANM_ANCHOR_START;
    glyph->anchor_y = ANM_ANCHOR_START;
    bool in_play_area = true;
    for (int32_t i = 0; i < count; i++) {
        const ASCII_STRING *const string = &strings[i];
        glyph->pos = string->pos;
        glyph->scale_x = string->scale_x;
        glyph->scale_y = string->scale_y;
        glyph->scale_changed = true;
        const bool small = string->font == ASCII_FONT_SMALL;
        const float advance = small
            ? M_SMALL_ADVANCE
            : (float)text->glyph_advance * string->scale_x;
        const float line_height = small ? M_SMALL_LINE_HEIGHT : M_LINE_HEIGHT;
        M_SelectStage(string, &in_play_area);
        const bool rounded = !rounded_when_unscaled || glyph->scale_x == 1.0f;
        glyph->draw_mode = rounded //
            ? ANM_DRAW_MODE_UNROTATED
            : ANM_DRAW_MODE_UNROTATED_NO_ROUND;
        for (const char *c = string->text; *c != '\0'; c++) {
            if (*c == '\n') {
                glyph->pos.y += line_height * string->scale_y;
                glyph->pos.x = string->pos.x;
                continue;
            }
            if (*c != ' ') {
                const int32_t sprite = (int32_t)string->font * ASCII_FONT_GLYPHS
                    + (uint8_t)*c - ' ';
                if (string->shadow) {
                    const uint32_t alpha = (string->color >> 24) / 2;
                    glyph->pos.x += M_SHADOW_OFFSET;
                    glyph->pos.y += M_SHADOW_OFFSET;
                    M_DrawGlyph(text, sprite, alpha << 24);
                    glyph->pos.x -= M_SHADOW_OFFSET;
                    glyph->pos.y -= M_SHADOW_OFFSET;
                }
                M_DrawGlyph(text, sprite, string->color);
            }
            glyph->pos.x += advance;
        }
    }
    if (in_play_area) {
        Render_Select(RENDER_STAGE_SCREEN);
    }
}

static CHAIN_STATUS M_Draw(void *const arg)
{
    ASCII_TEXT *const text = arg;
    if (text->active) {
        M_DrawStrings(text, text->strings, text->string_count, false);
    }
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_LateDraw(void *const arg)
{
    ASCII_TEXT *const text = arg;
    if (text->active) {
        M_DrawStrings(text, text->late_strings, text->late_string_count, true);
    }
    return CHAIN_CONTINUE;
}

// Queues the frame rate in the small font, colored by how low it is.
static CHAIN_STATUS M_DrawFps(void *const arg)
{
    ASCII_TEXT *const text = arg;
    if (!text->active || !text->shows_frame_rate || text->hides_frame_rate) {
        return CHAIN_CONTINUE;
    }
    const float rate = text->frame_rate;
    if (rate < M_FPS_LOW) {
        text->color = COLOR_ARGB(0xff, 0x50, 0x50, 0xff);
    } else if (rate < M_FPS_FAIR) {
        text->color = COLOR_ARGB(0xff, 0xa0, 0xa0, 0xff);
    } else {
        text->color = COLOR_WHITE;
    }
    Ascii_AddFormatSmall(m_FpsPos, "%2.1ffps", (double)rate);
    text->color = COLOR_WHITE;
    return CHAIN_CONTINUE;
}

RESULT Ascii_Register(void)
{
    memset(&m_Text, 0, sizeof(m_Text));
    m_Text.color = COLOR_WHITE;
    m_Text.scale_x = 1.0f;
    m_Text.scale_y = 1.0f;
    m_Text.glyph_advance = M_GLYPH_ADVANCE;
    MUST(Anm_LoadCached(ASCII_SLOT, "ascii.anm"));
    MUST(Anm_LoadCached(M_TEXT_SLOT, "text.anm"));
    MUST(Anm_LoadCached(ASCII_CAPTURE_SLOT, "capture.anm"));
    Chain_InitElem(&m_CalcElem, M_Calc, &m_Text);
    MUST(Chain_AddCalc(&m_CalcElem, M_CALC_PRIORITY));
    Chain_InitElem(&m_DrawElem, M_Draw, &m_Text);
    MUST(Chain_AddDraw(&m_DrawElem, M_DRAW_PRIORITY));
    Chain_InitElem(&m_LateDrawElem, M_LateDraw, &m_Text);
    MUST(Chain_AddDraw(&m_LateDrawElem, M_LATE_DRAW_PRIORITY));
    Chain_InitElem(&m_FpsDrawElem, M_DrawFps, &m_Text);
    MUST(Chain_AddDraw(&m_FpsDrawElem, M_FPS_DRAW_PRIORITY));
    ANM_VM *const glyph = &m_Text.glyph;
    Anm_InitVm(glyph);
    glyph->file = ASCII_SLOT;
    Anm_SetSprite(glyph, 0);
    return OK;
}

void Ascii_Activate(void)
{
    m_Text.active = true;
}

void Ascii_StartLoadingSprite(const int32_t script, const VEC3 pos)
{
    if (Anm_Find(m_Text.loading_sprite) != nullptr) {
        return;
    }
    m_Text.loading_sprite =
        Anm_Spawn(ANM_SPAWN_PRIMARY_BACK, ASCII_SLOT, script, 0);
    ANM_VM *const vm = Anm_Find(m_Text.loading_sprite);
    if (vm != nullptr) {
        vm->pos = pos;
    }
}

void Ascii_StopLoadingSprite(void)
{
    Anm_Interrupt(m_Text.loading_sprite, M_LOADING_END_INTERRUPT);
    m_Text.loading_sprite = 0;
}

void Ascii_SetColor(const uint32_t color)
{
    m_Text.color = color;
}

void Ascii_SetScale(const float x, const float y)
{
    m_Text.scale_x = x;
    m_Text.scale_y = y;
}

void Ascii_SetInPlayArea(const bool in_play_area)
{
    m_Text.in_play_area = in_play_area;
}

void Ascii_SetShadow(const bool shadow)
{
    m_Text.shadow = shadow;
}

// Fills string with text, at pos, in what the next string takes.
static ASCII_STRING *M_Fill(
    ASCII_STRING *const string, const VEC3 pos, const char *const text)
{
    snprintf(string->text, sizeof(string->text), "%s", text);
    string->pos = pos;
    string->color = m_Text.color;
    string->scale_x = m_Text.scale_x;
    string->scale_y = m_Text.scale_y;
    string->in_play_area = m_Text.in_play_area;
    string->font = ASCII_FONT_NORMAL;
    string->shadow = false;
    return string;
}

// Queues text on the main queue; returns its string, or nullptr when the
// queue is full.
static ASCII_STRING *M_Add(const VEC3 pos, const char *const text)
{
    if (m_Text.string_count >= ASCII_STRING_COUNT) {
        return nullptr;
    }
    ASCII_STRING *const string =
        M_Fill(&m_Text.strings[m_Text.string_count++], pos, text);
    string->shadow = m_Text.shadow;
    return string;
}

void Ascii_SetFrameRate(const float rate)
{
    m_Text.frame_rate = rate;
    m_Text.shows_frame_rate = true;
}

void Ascii_HideFrameRate(const bool hidden)
{
    m_Text.hides_frame_rate = hidden;
}

void Ascii_AddString(const VEC3 pos, const char *const text)
{
    M_Add(pos, text);
}

void Ascii_AddFormat(const VEC3 pos, const char *const format, ...)
{
    char text[0x200];
    va_list args;
    va_start(args, format);
    vsnprintf(text, sizeof(text), format, args);
    va_end(args);
    M_Add(pos, text);
}

void Ascii_AddFormatSmall(const VEC3 pos, const char *const format, ...)
{
    char text[0x200];
    va_list args;
    va_start(args, format);
    vsnprintf(text, sizeof(text), format, args);
    va_end(args);
    ASCII_STRING *const string = M_Add(pos, text);
    if (string != nullptr) {
        string->font = ASCII_FONT_SMALL;
    }
}

void Ascii_AddLateString(const VEC3 pos, const char *const text)
{
    if (m_Text.late_string_count >= ASCII_LATE_STRING_COUNT) {
        return;
    }
    M_Fill(&m_Text.late_strings[m_Text.late_string_count++], pos, text);
}

ANM_ID Ascii_StartCapture(const int32_t layer)
{
    const ANM_ID capture = Anm_Spawn(
        ANM_SPAWN_SECONDARY_BACK, ASCII_CAPTURE_SLOT, M_CAPTURE_SCRIPT, layer);
    const ANM_VM *const vm = Anm_Find(capture);
    if (vm == nullptr || vm->sprite_data == nullptr) {
        return capture;
    }
    const ANM_SPRITE *const sprite = vm->sprite_data;
    const GFX_RECT source = { 32, 16, 384, 448 };
    const GFX_RECT dest = {
        (int32_t)sprite->x0,
        (int32_t)sprite->y0,
        (int32_t)sprite->width,
        (int32_t)sprite->height,
    };
    Anm_RequestScreenCopy(sprite->texture, source, dest);
    return capture;
}
