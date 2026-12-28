#include "th01/hud.h"

#include "th01/assets/loaders/font_assets.h"
#include "th01/display/sprite.h"
#include "th01/display/text.h"
#include "th01/session.h"
#include "th01/settings.h"
#include "th01/strings.h"

#include "core/base/assert.h"
#include "core/base/memory.h"
#include "core/base/utils.h"

#include <string.h>

#define HUD_RESOURCE_CAPACITY 32

typedef struct {
    uint8_t *lives;
    uint8_t *bombs;
    uint8_t *numbers;
    uint8_t *stage;
    uint8_t *timer;
    uint32_t score_previous;
    uint32_t high_previous;
    int16_t combo_previous;
    int16_t max_previous;
    uint8_t maximum_combo;
    bool force_numbers;
    const GRF *mask;
    const PTN *sprites;
    const FONTS_TEXT *font;
} HUD;

static HUD m_Hud;

static const char m_HudCodePoints[] =
    " !\"#$%&'()*+,-./"
    "0123456789:;<=>?@ABCDEFGHIJKLMNOPQRSTUVWXYZ[\\]^_`"
    "abcdefghijklmnopqrstuvwxyz{|}~"
    "０１２３４５６７８９";

static const STRING m_Difficulties[] = {
    STRING_HUD_DIFFICULTY_EASY,
    STRING_HUD_DIFFICULTY_NORMAL,
    STRING_HUD_DIFFICULTY_HARD,
    STRING_HUD_DIFFICULTY_LUNATIC,
};

static const char *const m_Numerals[] = {
    "０", "１", "２", "３", "４", "５", "６", "７", "８", "９",
};

static void M_DrawText(
    const char *const text, const int32_t left, const int32_t top,
    const uint8_t color, const bool maximum)
{
    const DRAW_TEXT_STYLE style = {
        .weight = maximum ? DRAW_TEXT_BOLD : DRAW_TEXT_BLACK,
    };
    Draw_Text(
        m_Hud.font, text, left, top, color, &style, g_Settings->fix_bold_text);
}

static void M_Snap(uint8_t *const pixels, const int32_t left, const int32_t top)
{
    Video_Read(
        g_Video->drawing_page, (GFX_RECT) { left, top, 16, 16 }, pixels, 16);
}

static void M_Put(
    const uint8_t *const pixels, const int32_t left, const int32_t top)
{
    const VIDEO_IMAGE image = {
        .pixels = pixels,
        .width = 16,
        .height = 16,
        .stride = 16,
        .key = -1,
    };
    Video_Blit(&image, (GFX_RECT) { 0, 0, 16, 16 }, left, top);
}

static void M_Copy(const int32_t left, const int32_t top, const int32_t width)
{
    Video_CopyRect(0, left, top, width / 16 * 16, 16, 1, left, top);
    Video_AccessPage(0);
}

static int64_t M_Signed32(const uint32_t value)
{
    return value <= INT32_MAX ? value : (int64_t)value - INT64_C(4294967296);
}

static void M_Number(
    const int32_t bank, const int32_t count, const uint32_t value,
    const uint32_t previous, const bool signed_current)
{
    const int32_t left = bank < 2 ? 256 : 400;
    const int32_t top = bank % 2 == 0 ? 0 : 16;
    uint8_t *const bg = m_Hud.numbers + bank * 7 * 256;
    uint32_t divisor = count == 7 ? 1000000 : 10;
    {
        for (int32_t i = 0; i < count; i++, divisor /= 10) {
            const int64_t current = signed_current ? M_Signed32(value) : value;
            if (m_Hud.force_numbers
                || current / divisor % 10
                    != M_Signed32(previous) / divisor % 10) {
                for (int32_t page = 1; page >= 0; page--) {
                    Video_AccessPage(page);
                    M_Put(bg + i * 256, left + i * 16, top);
                }
            }
        }
    }
    for (int32_t page = 1; page >= 0; page--) {
        Video_AccessPage(page);
        divisor = count == 7 ? 1000000 : 10;
        const uint32_t text_previous = m_Hud.force_numbers ? 0 : previous;
        for (int32_t i = 0; i < count; i++, divisor /= 10) {
            const uint32_t digit = value / divisor % 10;
            if (text_previous == 0 || digit != text_previous / divisor % 10) {
                M_DrawText(
                    m_Numerals[digit], left + i * 16, top, 7, bank % 2 == 0);
            }
        }
    }
}

static void M_Format(char *const text, uint16_t value, const int32_t width)
{
    uint16_t divisor = width == 4 ? 1000 : 10;
    bool started = false;
    for (int32_t i = 0; i < width; i++, divisor /= 10) {
        started |= value / divisor != 0;
        text[i] = started ? (char)('0' + value / divisor) : ' ';
        value %= divisor;
    }
    text[width] = '\0';
}

static void M_Resource(
    const bool bomb, const int16_t count, const int16_t previous,
    const bool initial)
{
    ASSERT(count >= 0 && count <= HUD_RESOURCE_CAPACITY);
    ASSERT(previous >= 0 && previous <= HUD_RESOURCE_CAPACITY);
    uint8_t *const bg = bomb ? m_Hud.bombs : m_Hud.lives;
    const int32_t row = bomb ? 16 : 0;
    const int32_t first = initial ? 0 : MIN(count, previous);
    for (int32_t i = first;
         i < (initial || count >= previous ? count : previous); i++) {
        const int32_t left = 128 + (bomb ? i : i % 6) * 16;
        const int32_t top = bomb ? 16 : i / 6 * 16;
        if (!initial && count < previous) {
            for (int32_t page = 1; page >= 0; page--) {
                Video_AccessPage(page);
                M_Put(bg + i * 256, left, top);
            }
        } else {
            M_Snap(bg + i * 256, left, top);
            if (!initial) {
                Video_AccessPage(0);
            }
            Sprite_PtnPut(
                m_Hud.sprites, 0, bomb ? 1 : 0, (int16_t)left, (int16_t)top);
        }
    }
    if (initial || count > previous) {
        M_Copy(128, row, count * 16);
    }
}

RESULT Hud_LoadFont(
    const TEXT_FONT *const font, const ALLOCATOR *const allocator,
    FONTS_TEXT *const out)
{
    return FontAssets_LoadGameText(font, m_HudCodePoints, allocator, out);
}

RESULT Hud_ValidateAssets(
    const GRF *const mask, const PTN *const sprites,
    const FONTS_TEXT *const font)
{
    if (mask->coverage == nullptr || sprites->count < 1
        || sprites->pixels == nullptr) {
        return FAIL("HUD requires a mask and stage icons");
    }
    for (uint32_t cp = 0xff10; cp <= 0xff19; cp++) {
        const TEXT_GLYPH *const glyph = FontAssets_FindGlyph(font, cp);
        if (glyph == nullptr || glyph->width != 16) {
            return FAIL("HUD requires fullwidth numerals");
        }
    }
    for (const char *p = m_HudCodePoints; *p != '\0' && (uint8_t)*p < 128;
         p++) {
        const TEXT_GLYPH *const glyph =
            FontAssets_FindGlyph(font, (uint32_t)(uint8_t)*p);
        if (glyph == nullptr || glyph->width != 8) {
            return FAIL("HUD requires ASCII glyphs");
        }
    }
    return OK;
}

void Hud_Init(const ALLOCATOR *const allocator)
{
    memset(&m_Hud, 0, sizeof(m_Hud));
    uint8_t *const storage =
        Allocator_AllocZ(allocator, (HUD_RESOURCE_CAPACITY * 2 + 28 + 3) * 256);
    m_Hud.lives = storage;
    m_Hud.bombs = storage + HUD_RESOURCE_CAPACITY * 256;
    m_Hud.numbers = m_Hud.bombs + HUD_RESOURCE_CAPACITY * 256;
    m_Hud.stage = m_Hud.numbers + 28 * 256;
    m_Hud.timer = m_Hud.stage + 256;
}

void Hud_Load(
    const GRF *const mask, const PTN *const sprites,
    const FONTS_TEXT *const font)
{
    m_Hud.mask = mask;
    m_Hud.sprites = sprites;
    m_Hud.font = font;
}

void Hud_Reset(void)
{
    const HUD storage = m_Hud;
    memset(&m_Hud, 0, sizeof(m_Hud));
    m_Hud.lives = storage.lives;
    m_Hud.bombs = storage.bombs;
    m_Hud.numbers = storage.numbers;
    m_Hud.stage = storage.stage;
    m_Hud.timer = storage.timer;
    m_Hud.mask = storage.mask;
    m_Hud.sprites = storage.sprites;
    m_Hud.font = storage.font;
}

void Hud_PutMask(void)
{
    const VIDEO_MASK mask = { m_Hud.mask->coverage, 640, 66, 640 };
    for (int32_t page = 1; page >= 0; page--) {
        Video_AccessPage(page);
        Video_Mask(&mask, (GFX_RECT) { 0, 0, 640, 66 }, 0, 0, 10);
    }
}

static void M_SnapResources(const int16_t bombs)
{
    M_Resource(false, g_Session->lives, 0, true);
    M_Resource(true, bombs, 0, true);
}

void Hud_LivesPut(const int16_t previous)
{
    M_Resource(false, g_Session->lives, previous, false);
}

void Hud_BombsPut(const int16_t bombs, const int16_t previous)
{
    M_Resource(true, bombs, previous, false);
}

void Hud_ScoreAndCombo(const uint32_t score, const int16_t combo)
{
    for (int32_t page = 1; page >= 0; page--) {
        Video_AccessPage(page);
        for (int32_t bank = 1; bank <= 3; bank += 2) {
            const int32_t count = bank == 1 ? 7 : 2;
            const uint32_t value = bank == 1 ? score : (uint32_t)(int32_t)combo;
            const uint32_t previous = bank == 1
                ? m_Hud.score_previous
                : (uint32_t)(int32_t)m_Hud.combo_previous;
            const int32_t left = bank == 1 ? 256 : 400;
            uint32_t divisor = bank == 1 ? 1000000 : 10;
            for (int32_t i = 0; i < count; i++, divisor /= 10) {
                const int64_t current = bank == 1 ? (int64_t)value : combo;
                if (m_Hud.force_numbers
                    || current / divisor % 10
                        != M_Signed32(previous) / divisor % 10) {
                    M_Put(
                        m_Hud.numbers + (bank * 7 + i) * 256, left + i * 16,
                        16);
                }
            }
            divisor = bank == 1 ? 1000000 : 10;
            const uint32_t text_previous = m_Hud.force_numbers ? 0 : previous;
            for (int32_t i = 0; i < count; i++, divisor /= 10) {
                const uint32_t digit = value / divisor % 10;
                if (text_previous == 0
                    || digit != text_previous / divisor % 10) {
                    M_DrawText(m_Numerals[digit], left + i * 16, 16, 7, false);
                }
            }
        }
    }
    m_Hud.score_previous = score;
    m_Hud.combo_previous = combo;
    if (g_Session->high_score < score) {
        M_Number(0, 7, score, m_Hud.high_previous, false);
        m_Hud.high_previous = score;
        Session_RaiseHighScore(score);
    }
    if (m_Hud.maximum_combo < combo) {
        m_Hud.maximum_combo = (uint8_t)combo;
        M_Number(
            2, 2, (uint32_t)(int32_t)combo,
            (uint32_t)(int32_t)m_Hud.max_previous, true);
        m_Hud.max_previous = combo;
    }
}

void Hud_SnapStage(void)
{
    ASSERT((g_Session->stage_id + 1) <= 99);
    M_Snap(m_Hud.stage, 608, 32);
    char text[3];
    M_Format(text, (g_Session->stage_id + 1), 2);
    M_DrawText(text, 608, 32, 7, true);
    M_Copy(608, 32, 16);
}

void Hud_PutStage(void)
{
    ASSERT(
        g_Session->settings.difficulty >= DIFFICULTY_EASY
        && g_Session->settings.difficulty <= DIFFICULTY_LUNATIC
        && (g_Session->stage_id + 1) <= 99);
    char text[3];
    M_Format(text, (g_Session->stage_id + 1), 2);
    const char *const difficulty =
        g_Strings[m_Difficulties[g_Session->settings.difficulty]];
    int32_t length = 0;
    while (difficulty[length] != '\0') {
        length++;
    }
    for (int32_t page = 1; page >= 0; page--) {
        Video_AccessPage(page);
        M_DrawText(difficulty, 600 - length * 4, 48, 7, true);
        M_Put(m_Hud.stage, 608, 32);
        M_DrawText(text, 608, 32, 7, true);
    }
}

// Snapshots the number backgrounds on first_stage, else restores the combo;
// resets the displayed combo and copies the rows to page 1.
static void M_SnapNumbers(const bool first_stage, const uint32_t score)
{
    for (int32_t bank = 1; bank >= 0; bank--) {
        if (first_stage) {
            Video_AccessPage(1);
            for (int32_t i = 0; i < 7; i++) {
                M_Snap(
                    m_Hud.numbers + (bank * 7 + i) * 256, 256 + i * 16,
                    bank * 16);
            }
            Video_AccessPage(0);
            const uint32_t value = bank == 1 ? score : g_Session->high_score;
            uint32_t divisor = 1000000;
            for (int32_t i = 0; i < 7; i++, divisor /= 10) {
                M_DrawText(
                    m_Numerals[value / divisor % 10], 256 + i * 16, bank * 16,
                    7, bank == 0);
            }
            Video_AccessPage(1);
        }
        for (int32_t i = 0; i < 2; i++) {
            uint8_t *const bg = m_Hud.numbers + ((bank + 2) * 7 + i) * 256;
            if (first_stage) {
                M_Snap(bg, 400 + i * 16, bank * 16);
            } else {
                M_Put(bg, 400 + i * 16, bank * 16);
            }
        }
        if (first_stage || bank == 1) {
            Video_AccessPage(0);
        }
        for (int32_t i = 0; i < 2; i++) {
            M_DrawText(m_Numerals[0], 400 + i * 16, bank * 16, 7, bank == 0);
        }
    }
    M_Copy(256, 0, 176);
    M_Copy(256, 16, 176);
    m_Hud.maximum_combo = 0;
}

// Preserves the duplicate first-quarter snapshot at x=512 for both halves.
static void M_SnapTimer(const uint16_t time)
{
    M_Snap(m_Hud.timer, 512, 0);
    M_Snap(m_Hud.timer + 256, 512, 0);
    char text[5];
    M_Format(text, time, 4);
    for (int32_t page = 1; page >= 0; page--) {
        Video_AccessPage(page);
        M_DrawText(text, 512, 0, 7, true);
    }
}

void Hud_PutTimer(const uint16_t time)
{
    char text[5];
    M_Format(text, time, 4);
    for (int32_t page = 1; page >= 0; page--) {
        Video_AccessPage(page);
        M_Put(m_Hud.timer, 512, 0);
        M_Put(m_Hud.timer + 256, 528, 0);
        M_DrawText(text, 512, 0, time < 200 ? 10 : 7, true);
    }
}

void Hud_Redraw(
    const bool first_stage, const int16_t bombs, const uint16_t time,
    const uint32_t score, const int16_t combo)
{
    if (first_stage) {
        M_SnapResources(bombs);
        Hud_SnapStage();
        M_SnapTimer(time);
    }
    Hud_PutStage();
    m_Hud.maximum_combo = 0;
    M_SnapNumbers(first_stage, score);
    Hud_PutTimer(time);
    m_Hud.force_numbers = true;
    Hud_ScoreAndCombo(score, combo);
    m_Hud.force_numbers = false;
}

void Hud_PutMessage(const char *const text)
{
    const size_t size = strlen(text);
    const TEXT_GLYPH **const glyphs = Mem_AllocArr(size + 1, sizeof(*glyphs));
    int32_t count = 0;
    for (size_t offset = 0; offset < size;) {
        uint32_t code_point;
        const char *const next = text + offset;
        const size_t length =
            FontAssets_DecodeChar(next, size - offset, &code_point);
        if (length == 0) {
            break;
        }
        offset += length;
        const TEXT_GLYPH *const glyph =
            FontAssets_FindGlyph(m_Hud.font, code_point);
        if (glyph != nullptr) {
            glyphs[count++] = glyph;
        }
    }
    Text_PutLine16(glyphs, count, TEXT_RED, TEXT_BLACK);
    Mem_Free(glyphs);
}

#define HUD_HP_CAPACITY 32

typedef struct {
    uint8_t *backgrounds;
    uint16_t first_redwhite;
    uint16_t first_white;
} HUD_HP;

static HUD_HP m_Health;

static void M_SnapHpPoint(const int16_t point)
{
    Video_Read(
        g_Video->drawing_page, (GFX_RECT) { 128 + point * 16, 48, 16, 16 },
        m_Health.backgrounds + point * 256, 16);
}

static void M_HpPoint(const int16_t point, const int16_t section_point)
{
    const int32_t left = 128 + point * 8;
    for (int32_t y = 48; y < 63; y++) {
        for (int32_t page = 1; page >= 0; page--) {
            Video_AccessPage(page);
            for (int32_t x = 0; x < 7; x++) {
                const uint8_t color = section_point < m_Health.first_redwhite //
                    ? 10
                    : section_point >= m_Health.first_white //
                        ? 7
                        : x % 2 == 0 //
                            ? 10
                            : 7;
                Video_Pixel(left + x, y, color);
            }
        }
    }
}

void Hud_InitHp(const ALLOCATOR *const allocator)
{
    memset(&m_Health, 0, sizeof(m_Health));
    m_Health.backgrounds = Allocator_AllocZ(allocator, HUD_HP_CAPACITY * 256);
}

void Hud_BeginHp(const uint16_t first_redwhite, const uint16_t first_white)
{
    m_Health.first_redwhite = first_redwhite;
    m_Health.first_white = first_white;
}

void Hud_ResetHp(void)
{
    m_Health.first_redwhite = 0;
    m_Health.first_white = 0;
}

void Hud_RerenderHp(const int16_t total)
{
    if (total < 0 || total > HUD_HP_CAPACITY) {
        return;
    }
    for (int16_t i = 0; i < total; i++) {
        M_SnapHpPoint(i);
        M_HpPoint(i, i);
    }
}

void Hud_DecrementHp(const int16_t new_hp)
{
    if (new_hp < 0 || new_hp > HUD_HP_CAPACITY) {
        return;
    }
    const VIDEO_IMAGE image = {
        .pixels = m_Health.backgrounds + new_hp / 2 * 256,
        .width = 16,
        .height = 16,
        .stride = 16,
        .key = -1,
    };
    for (int32_t page = 1; page >= 0; page--) {
        Video_AccessPage(page);
        Video_Blit(
            &image, (GFX_RECT) { 0, 0, 16, 16 }, 128 + new_hp / 2 * 16, 48);
    }
    if (new_hp % 2 != 0) {
        M_HpPoint((int16_t)(new_hp - 1), new_hp);
    }
}

bool Hud_IncrementHp(const int16_t total, const int16_t current)
{
    if (total < 0 || total > HUD_HP_CAPACITY || current < 0
        || current >= HUD_HP_CAPACITY) {
        return false;
    }
    M_SnapHpPoint(current);
    M_HpPoint(current, current);
    return total - 1 == current;
}
