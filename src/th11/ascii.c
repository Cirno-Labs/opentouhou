#include "th11/ascii.h"

#include "th11/chain.h"
#include "th11/render.h"

#include "core/base/color.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#define M_TEXT_SLOT 0
#define M_CALC_PRIORITY 4
#define M_DRAW_PRIORITY 66
#define M_OVERLAY_DRAW_PRIORITY 43
#define M_FPS_DRAW_PRIORITY 59
#define M_GLYPH_ADVANCE 9

static ASCII_TEXT m_Text;
const ASCII_TEXT *const g_AsciiText = &m_Text;

static CHAIN_ELEM m_CalcElem;
static CHAIN_ELEM m_DrawElem;
static CHAIN_ELEM m_OverlayDrawElem;
static CHAIN_ELEM m_FpsDrawElem;
static const VEC3 m_FpsPos = { 588.0f, 470.0f, 0.0f };

static void M_Delete(void *const arg)
{
    m_Text.registered = false;
    m_Text.active = false;
    Chain_Remove(&m_CalcElem);
    Chain_Remove(&m_DrawElem);
    Chain_Remove(&m_OverlayDrawElem);
    Chain_Remove(&m_FpsDrawElem);
    Anm_Remove(&m_Text.loading_sprite);
    Anm_InitVm(&m_Text.glyph);
    Anm_Free(ASCII_SLOT);
    Anm_Free(M_TEXT_SLOT);
    m_Text.string_count = 0;
}

static CHAIN_STATUS M_Calc(void *const arg)
{
    int32_t count = 0;
    for (int32_t i = 0; i < m_Text.string_count; i++) {
        ASCII_STRING *const string = &m_Text.strings[i];
        string->remaining_frames =
            (int32_t)((uint32_t)string->remaining_frames - 1u);
        if (string->remaining_frames >= 0) {
            if (count != i) {
                m_Text.strings[count] = *string;
            }
            count++;
        }
    }
    m_Text.string_count = count;
    m_Text.update_count++;
    return CHAIN_CONTINUE;
}

static void M_SelectStage(
    const ASCII_STRING *const string, bool *const in_play_area)
{
    if (*in_play_area == string->in_play_area) {
        return;
    }
    *in_play_area = string->in_play_area;
    Gfx_Flush();
    Render_SelectPerspective(
        *in_play_area ? RENDER_STAGE_PLAY_AREA : RENDER_STAGE_SCREEN);
}

static int32_t M_NumberSprite(const uint8_t c)
{
    switch (c) {
    case '/':
        return 237;
    case '+':
        return 238;
    case '-':
        return 239;
    case '*':
        return 240;
    case '%':
        return 241;
    case '$':
        return 260;
    case '.':
        return 242;
    default:
        return (int32_t)c + 0xb3;
    }
}

static int32_t M_RateSprite(const uint8_t c)
{
    switch (c) {
    case '/':
        return 253;
    case '.':
        return 254;
    case 's':
        return 255;
    default:
        return (int32_t)c + 0xc3;
    }
}

static void M_DrawGlyph(const uint32_t color, const uint32_t part)
{
    m_Text.glyph.color = color;
    ANM_DRAW draw = *Render_GetDraw();
    draw.part = part;
    Anm_DrawSprite(&m_Text.glyph, &draw);
}

static void M_DrawStrings(const bool overlay)
{
    ANM_VM *const glyph = &m_Text.glyph;
    glyph->visible = true;
    glyph->anchor_x = ANM_ANCHOR_START;
    glyph->anchor_y = ANM_ANCHOR_START;
    glyph->draw_mode = ANM_DRAW_MODE_UNROTATED;
    bool in_play_area = true;
    for (int32_t i = 0; i < m_Text.string_count; i++) {
        const ASCII_STRING *const string = &m_Text.strings[i];
        if (string->overlay != overlay) {
            continue;
        }
        glyph->pos = string->pos;
        glyph->scale_x = string->scale_x;
        glyph->scale_y = string->scale_y;
        glyph->scale_changed = true;
        glyph->presentation_generation = string->presentation_generation;
        glyph->point_filter = false;
        float advance = 7.0f * string->scale_x;
        float line_height;
        switch (string->font) {
        case ASCII_FONT_SMALL:
            line_height = 9.0f;
            break;
        case ASCII_FONT_NUMBER:
            line_height = 10.0f;
            break;
        case ASCII_FONT_RATE:
            advance = (float)((double)string->scale_x * 12.0);
            line_height = 16.0f;
            break;
        default:
            advance = (float)m_Text.glyph_advance * string->scale_x;
            line_height = 14.0f;
            glyph->point_filter = string->scale_x != 1.0f;
            break;
        }
        M_SelectStage(string, &in_play_area);
        for (int32_t n = 0; string->text[n] != '\0'; n++) {
            const uint8_t c = (uint8_t)string->text[n];
            if (c == '\n') {
                glyph->pos.y += string->scale_y * line_height;
                glyph->pos.x = string->pos.x;
                continue;
            }
            if (c == ' ') {
                glyph->pos.x += advance;
                continue;
            }
            int32_t sprite;
            switch (string->font) {
            case ASCII_FONT_SMALL:
                sprite = (int32_t)c + 0x42;
                break;
            case ASCII_FONT_NUMBER:
                sprite = M_NumberSprite(c);
                advance =
                    (float)((double)string->scale_x * (c == '.' ? 4.0 : 7.0));
                break;
            case ASCII_FONT_RATE:
                sprite = M_RateSprite(c);
                break;
            default:
                sprite = (int32_t)c - 0x20;
                break;
            }
            Anm_SetSprite(glyph, sprite);
            glyph->scale_changed = true;
            glyph->presentation_generation = string->presentation_generation;
            if (string->shadow) {
                glyph->pos.x = (float)((double)glyph->pos.x + 2.0);
                glyph->pos.y = (float)((double)glyph->pos.y + 2.0);
                M_DrawGlyph((string->color >> 25) << 24, (uint32_t)n * 2);
                glyph->pos.x = (float)((double)glyph->pos.x - 2.0);
                glyph->pos.y = (float)((double)glyph->pos.y - 2.0);
            }
            M_DrawGlyph(string->color, (uint32_t)n * 2 + 1);
            glyph->pos.x += advance;
        }
    }
    if (in_play_area) {
        Gfx_Flush();
        Render_SelectPerspective(RENDER_STAGE_SCREEN);
    }
}

static CHAIN_STATUS M_Draw(void *const arg)
{
    M_DrawStrings(false);
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_OverlayDraw(void *const arg)
{
    Gfx_Flush();
    M_DrawStrings(true);
    Gfx_Flush();
    Render_SelectPerspective(RENDER_STAGE_SCREEN);
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_DrawFps(void *const arg)
{
    if (!m_Text.shows_frame_rate || m_Text.hides_frame_rate) {
        return CHAIN_CONTINUE;
    }
    const float rate = m_Text.frame_rate;
    if (rate < 30.0f) {
        m_Text.color = COLOR_ARGB(0xff, 0x50, 0x50, 0xff);
    } else if (rate < 40.0f) {
        m_Text.color = COLOR_ARGB(0xff, 0xa0, 0xa0, 0xff);
    } else {
        m_Text.color = COLOR_WHITE;
    }
    Ascii_AddFormatSmall(m_FpsPos, "%2.1ffps", (double)rate + 0.05);
    m_Text.color = COLOR_WHITE;
    return CHAIN_CONTINUE;
}

static void M_Add(const VEC3 pos, const char *const text)
{
    if (m_Text.string_count >= ASCII_STRING_COUNT) {
        return;
    }
    ASCII_STRING *const string = &m_Text.strings[m_Text.string_count++];
    snprintf(string->text, sizeof(string->text), "%s", text);
    string->pos = pos;
    string->color = m_Text.color;
    string->scale_x = m_Text.scale_x;
    string->scale_y = m_Text.scale_y;
    string->in_play_area = m_Text.in_play_area;
    string->font = m_Text.font;
    string->shadow = m_Text.shadow;
    string->overlay = m_Text.overlay;
    string->remaining_frames = m_Text.lifetime;
    Anm_RenewPresentation(&m_Text.glyph);
    string->presentation_generation = m_Text.glyph.presentation_generation;
}

RESULT Ascii_Register(void)
{
    if (m_Text.registered) {
        Chain_Remove(&m_CalcElem);
    }
    // Registering again keeps a loading sprite that runs.
    const ANM_ID loading_sprite = m_Text.loading_sprite;
    memset(&m_Text, 0, sizeof(m_Text));
    m_Text.loading_sprite = loading_sprite;
    m_Text.color = COLOR_WHITE;
    m_Text.scale_x = 1.0f;
    m_Text.scale_y = 1.0f;
    m_Text.glyph_advance = M_GLYPH_ADVANCE;
    RESULT result = Anm_LoadCached(ASCII_SLOT, "ascii.anm");
    if (!IS_OK(result)) {
        M_Delete(nullptr);
        return result;
    }
    Anm_InitVm(&m_Text.glyph);
    m_Text.glyph.file = ASCII_SLOT;
    Anm_SetSprite(&m_Text.glyph, 0);
    Chain_InitElem(&m_CalcElem, M_Calc, nullptr);
    m_CalcElem.disabled = true;
    m_CalcElem.deleted = M_Delete;
    MUST(Chain_AddCalc(&m_CalcElem, M_CALC_PRIORITY));
    Chain_InitElem(&m_DrawElem, M_Draw, nullptr);
    m_DrawElem.disabled = true;
    MUST(Chain_AddDraw(&m_DrawElem, M_DRAW_PRIORITY));
    Chain_InitElem(&m_OverlayDrawElem, M_OverlayDraw, nullptr);
    m_OverlayDrawElem.disabled = true;
    MUST(Chain_AddDraw(&m_OverlayDrawElem, M_OVERLAY_DRAW_PRIORITY));
    Chain_InitElem(&m_FpsDrawElem, M_DrawFps, nullptr);
    MUST(Chain_AddDraw(&m_FpsDrawElem, M_FPS_DRAW_PRIORITY));
    m_Text.registered = true;
    return OK;
}

void Ascii_Remove(void)
{
    if (m_Text.registered) {
        Chain_Remove(&m_CalcElem);
    }
}

void Ascii_Activate(void)
{
    m_Text.active = m_Text.registered;
    m_CalcElem.disabled = !m_Text.active;
    m_DrawElem.disabled = !m_Text.active;
    m_OverlayDrawElem.disabled = !m_Text.active;
}

void Ascii_StartLoadingSprite(const int32_t script, const VEC3 pos)
{
    if (m_Text.loading_sprite == 0) {
        m_Text.loading_sprite =
            Anm_SpawnAt(ANM_SPAWN_PRIMARY_BACK, ASCII_SLOT, script, 22, pos);
    }
}

void Ascii_StopLoadingSprite(void)
{
    Anm_Interrupt(m_Text.loading_sprite, 1);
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

void Ascii_SetFont(const ASCII_FONT font)
{
    m_Text.font = font;
}

void Ascii_SetOverlay(const bool overlay)
{
    m_Text.overlay = overlay;
}

void Ascii_SetLifetime(const int32_t frames)
{
    m_Text.lifetime = frames;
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
    char text[ASCII_STRING_SIZE];
    va_list args;
    va_start(args, format);
    vsnprintf(text, sizeof(text), format, args);
    va_end(args);
    M_Add(pos, text);
}

void Ascii_AddFormatSmall(const VEC3 pos, const char *const format, ...)
{
    char text[ASCII_STRING_SIZE];
    va_list args;
    va_start(args, format);
    vsnprintf(text, sizeof(text), format, args);
    va_end(args);
    M_Add(pos, text);
    if (m_Text.string_count != 0) {
        m_Text.strings[m_Text.string_count - 1].font = ASCII_FONT_SMALL;
    }
}
