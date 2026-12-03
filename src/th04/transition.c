#include "th04/transition.h"

#include "th04/background.h"
#include "th04/display/draw.h"
#include "th04/display/text.h"

#include "core/base/assert.h"
#include "pc98/zun/math16.h"

#include <string.h>

static TRANSITION m_Transition;
static const TEXT_GLYPH m_Space = { .selector = ' ', .advance = 8 };
static const uint8_t m_DemoPlay[9] = {
    0xad, 0xae, 0xb6, 0xb8, 2, 0xb9, 0xb5, 0xaa, 0xc2,
};

static const char *const m_StageTitles[] = {
    "幻野　～ Phantom Land ",
    "幻夜　～ Phantom Night",
    "枯渇　～ Lake of Blood",
    "冥幽　～ Darkness ",
    "夢幻　～ Dream of Frail Girl",
    "幻想　～ Phantasmagoria ",
    "追撃　～ Raspberry Trap ",
    "すばらしい君に静かな暝りを　～ Puckish Angel",
};

static const char *const m_BgmTitles[] = {
    "Witching Dream",
    "Selene's light",
    "装飾戦　～ Decoration Battle",
    "Break the Sabbath",
    "紅響曲　～ Scarlet Phoneme",
    "BAD Apple!!",
    "霊戦　～ Perdition crisis ",
    "アリスマエステラ",
    "星の器　～ Casket of Star ",
    "Lotus Love",
    "眠れる恐怖　～ Sleeping Terror",
    "Dream Land",
    "幽夢　～ Inanimate Dream ",
    "禁じざるをえない遊戯 ",
    "メイド幻想　～ Icemilk Magic ",
    "かわいい悪魔　～ Innocence",
    "少女綺想曲　～ Capriccio ",
};

static const char m_BlankRow[] =
    "                                                ";
static const TEXT_GLYPH m_Overhang = { .selector = 0x2020, .advance = 16 };
static const uint8_t m_StageNumber[] = {
    0xbc, 0xbd, 0xaa, 0xb0, 0xae, 2, 0xa1, 0,
};

static const uint8_t m_FinalStage[] = {
    0xaf, 0xb2, 0xb7, 0xaa, 0xb5, 2, 0xbc, 0xbd, 0xaa, 0xb0, 0xae,
};

static const uint8_t m_ExtraStage[] = {
    0xae, 0xc1, 0xbd, 0xbb, 0xaa, 2, 0xbc, 0xbd, 0xaa, 0xb0, 0xae,
};

static const uint8_t m_PopupLabels[4][8] = {
    { 0x40, 0x41, 0x42, 0x43, 0x44, 0x45, 0x46, 0x47 },
    { 0x48, 0x49, 0x4a, 0x4b, 0x4c },
    { 0x58, 0x59, 0x5a, 0x5b },
    { 0x50, 0x51, 0x52, 0x53, 0x54, 0x55, 0x56, 0x57 },
};

static const uint8_t m_PopupLengths[] = { 8, 5, 4, 8 };
static struct {
    const TRANSITION_ASSETS *assets;
    STAGE stage;
    CHARACTER character;
    uint8_t title_frame;
    uint8_t boss_frame;
    uint8_t cel;
    uint8_t stage_title;
    uint8_t bgm_title;
    uint8_t stage_number[8];
    int16_t stage_length;
    int16_t bgm_length;
    int16_t boss_length;
    uint8_t popup_frame;
    uint8_t requested;
    uint8_t current;
    uint8_t shift[9];
    int16_t length;
    int16_t left;
    int16_t destination;
    uint32_t bonus;
    bool reached;
    bool popup_active;
} m_Overlay;

const TRANSITION *const g_Transition = &m_Transition;

static RESULT M_ReadPrefix(
    VFS *const files, const char *const path, void *const out,
    const size_t size)
{
    READER reader;
    MUST(Vfs_Open(files, path, VFS_STREAM, &reader));
    Reader_ReadBytes(&reader, out, size);
    Reader_Close(&reader);
    return Reader_Result(&reader);
}

static uint8_t M_Width(const FONTS_TEXT *const text)
{
    unsigned width = 0;
    for (int32_t i = 0; i < text->count; i++) {
        width += text->glyphs[i].advance / 8;
    }
    ASSERT(width <= UINT8_MAX);
    return (uint8_t)width;
}

static RESULT M_Load(
    VFS *const files, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, TRANSITION_ASSETS *const out)
{
    MUST(M_ReadPrefix(files, "main/TXT.BB", out->masks.bytes, 2048));
    MUST(M_ReadPrefix(files, "main/TXT2.BB", out->masks.bytes[16], 1024));
    for (size_t i = 0; i < ARRAY_SIZE(m_StageTitles); i++) {
        MUST(Fonts_LoadText(
            font, m_StageTitles[i], allocator, &out->stage_titles[i]));
        out->stage_widths[i] = M_Width(&out->stage_titles[i]);
    }
    for (size_t i = 0; i < ARRAY_SIZE(m_BgmTitles); i++) {
        MUST(Fonts_LoadText(
            font, m_BgmTitles[i], allocator, &out->bgm_titles[i]));
        out->bgm_widths[i] = M_Width(&out->bgm_titles[i]);
    }
    return Fonts_LoadText(font, m_BlankRow, allocator, &out->blank_row);
}

static void M_Put(
    const int16_t column, const int16_t row, const uint8_t *const glyphs,
    const size_t limit)
{
    size_t count = 0;
    while (count < limit && glyphs[count] != 0) {
        count++;
    }
    Text_PutGaijiText(column, row, glyphs, count, TEXT_WHITE);
}

static void M_Fill(const uint16_t attribute)
{
    for (int16_t row = 1; row < 24; row++) {
        for (int16_t column = 4; column < 52; column++) {
            Text_PutGlyph(column, row, &m_Space, attribute);
        }
    }
}

static void M_Fade(void)
{
    const uint8_t time = m_Transition.overlay_time;
    if (time == 0 || time % 8 != 0) {
        return;
    }
    const uint8_t glyph = (uint8_t)(64 - time / 8);
    for (int16_t row = 1; row < 24; row++) {
        for (int16_t column = 4; column < 52; column += 2) {
            Text_PutGaiji(column, row, glyph, TEXT_BLACK);
        }
    }
}

static void M_Dissolve(
    const int16_t column, int16_t top, const int16_t length,
    const uint8_t color, const bool scroll_active)
{
    ASSERT(m_Overlay.assets != nullptr && m_Overlay.cel < 24);
    int16_t left = Math16_Wrap((column - 1) * 8);
    const int16_t right = Math16_Wrap((column - 1 + length) * 8);
    if (scroll_active) {
        top = Math16_Wrap(top + g_Background->scroll_line);
    }
    if (top < 0) {
        top += 400;
    } else if (top >= 400) {
        top -= 400;
    }
    while (left < right) {
        Draw_DissolveMask(
            m_Overlay.assets->masks.bytes[m_Overlay.cel], left, top, color);
        left = Math16_Wrap(left + 16);
    }
}

static void M_TitleMasks(const bool boss, const bool scroll_active)
{
    const int16_t length = boss ? m_Overlay.boss_length : m_Overlay.bgm_length;
    if (!boss) {
        const bool final = m_Overlay.stage >= STAGE_SIX;
        M_Dissolve(final ? 17 : 21, 168, final ? 22 : 14, 11, scroll_active);
    }
    M_Dissolve(48 - length, 360, 2, 11, scroll_active);
    M_Dissolve(51 - length, 360, length, 15, scroll_active);
    if (!boss) {
        M_Dissolve(
            28 - m_Overlay.stage_length / 2, 200, m_Overlay.stage_length, 15,
            scroll_active);
    }
}

static void M_TitleText(const bool boss)
{
    if (!boss) {
        m_Overlay.stage_number[6] = 0xa1 + m_Overlay.stage;
        if (m_Overlay.stage >= STAGE_SIX) {
            Text_PutGaijiText(
                17, 11,
                m_Overlay.stage == STAGE_SIX ? m_FinalStage : m_ExtraStage, 11,
                TEXT_YELLOW);
        } else {
            Text_PutGaijiText(21, 11, m_Overlay.stage_number, 7, TEXT_YELLOW);
        }
        Text_PutText(
            28 - m_Overlay.stage_length / 2, 13,
            &m_Overlay.assets->stage_titles[m_Overlay.stage_title], TEXT_WHITE);
    }
    const int16_t length = boss ? m_Overlay.boss_length : m_Overlay.bgm_length;
    Text_PutGaiji(48 - length, 23, 3, TEXT_YELLOW);
    Text_PutText(
        51 - length, 23, &m_Overlay.assets->bgm_titles[m_Overlay.bgm_title],
        TEXT_WHITE);
}

static void M_Titles(const bool boss, const bool scroll_active)
{
    ASSERT(m_Overlay.assets != nullptr);
    uint8_t *const frame =
        boss ? &m_Overlay.boss_frame : &m_Overlay.title_frame;
    if (*frame >= 192) {
        if (*frame == 192) {
            Transition_ClearText();
            m_Overlay.cel = 0;
        } else if ((*frame & 1) == 0) {
            m_Overlay.cel++;
        }
        if (m_Overlay.cel >= 16) {
            if ((*frame & 1) != 0) {
                Transition_StopOverlay();
                *frame = 0;
                if (!boss) {
                    m_Overlay.cel = 0;
                }
                return;
            }
        } else {
            M_TitleMasks(boss, scroll_active);
        }
    } else {
        if (*frame == 0) {
            m_Overlay.cel = 16;
            if (boss) {
                m_Overlay.boss_length =
                    m_Overlay.assets->bgm_widths[m_Overlay.bgm_title];
            } else {
                m_Overlay.stage_title = m_Overlay.stage + 1;
                m_Overlay.bgm_title = m_Overlay.stage * 2 + 1;
                if (m_Overlay.stage == STAGE_ONE
                    && m_Overlay.character == CHARACTER_REIMU) {
                    m_Overlay.stage_title = 0;
                    m_Overlay.bgm_title = 0;
                }
                m_Overlay.stage_length =
                    m_Overlay.assets->stage_widths[m_Overlay.stage_title];
                m_Overlay.bgm_length =
                    m_Overlay.assets->bgm_widths[m_Overlay.bgm_title];
            }
        }
        if (m_Overlay.cel >= 16) {
            if (m_Overlay.cel == 22) {
                M_TitleText(boss);
            }
            M_TitleMasks(boss, scroll_active);
            if (*frame != 0 && (*frame & 3) == 0 && ++m_Overlay.cel >= 24) {
                m_Overlay.cel = 0;
            }
        }
    }
    (*frame)++;
}

static void M_WipeRow(const int16_t row)
{
    Text_PutText(4, row, &m_Overlay.assets->blank_row, TEXT_WHITE);
}

static void M_Bonus(void)
{
    uint8_t glyphs[8];
    uint32_t points = m_Overlay.bonus;
    uint32_t divisor = 1000000;
    bool started = false;
    for (size_t i = 0; i < 6; i++) {
        const uint32_t digit = points / divisor;
        points %= divisor;
        divisor /= 10;
        started = started || digit != 0;
        glyphs[i] = started ? (uint8_t)(0xa0 + digit) : 2;
    }
    glyphs[6] = (uint8_t)(0xa0 + points);
    glyphs[7] = 0xa0;
    M_Put(28, 2, glyphs, ARRAY_SIZE(glyphs));
}

RESULT Transition_Load(
    VFS *const files, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, TRANSITION_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    const RESULT result = M_Load(files, font, allocator, out);
    if (!IS_OK(result)) {
        Transition_Free(out, allocator);
    }
    return result;
}

void Transition_Free(
    TRANSITION_ASSETS *const assets, const ALLOCATOR *const allocator)
{
    ASSERT(m_Overlay.assets != assets);
    for (size_t i = 0; i < ARRAY_SIZE(assets->stage_titles); i++) {
        Fonts_FreeText(&assets->stage_titles[i], allocator);
    }
    for (size_t i = 0; i < ARRAY_SIZE(assets->bgm_titles); i++) {
        Fonts_FreeText(&assets->bgm_titles[i], allocator);
    }
    Fonts_FreeText(&assets->blank_row, allocator);
    memset(assets, 0, sizeof(*assets));
}

void Transition_Begin(void)
{
    memset(&m_Transition, 0, sizeof(m_Transition));
    memset(&m_Overlay, 0, sizeof(m_Overlay));
    memcpy(m_Overlay.stage_number, m_StageNumber, sizeof(m_StageNumber));
    m_Transition.overlay = OVERLAY_ENTER;
}

void Transition_End(void)
{
    memset(&m_Transition, 0, sizeof(m_Transition));
    memset(&m_Overlay, 0, sizeof(m_Overlay));
}

void Transition_StartStage(
    const TRANSITION_ASSETS *const assets, const STAGE stage,
    const CHARACTER character)
{
    ASSERT(assets != nullptr);
    ASSERT(stage >= STAGE_ONE && stage <= STAGE_EXTRA);
    ASSERT(character >= 0 && character < CHARACTER_COUNT);
    m_Overlay.assets = assets;
    m_Overlay.stage = stage;
    m_Overlay.character = character;
    m_Overlay.popup_active = false;
    m_Transition.overlay = OVERLAY_ENTER;
}

void Transition_StartBossTitle(const uint8_t bgm_title)
{
    ASSERT(m_Overlay.assets != nullptr);
    ASSERT(bgm_title < ARRAY_SIZE(m_BgmTitles));
    m_Overlay.bgm_title = bgm_title;
    m_Transition.overlay = OVERLAY_BOSS_TITLES;
}

void Transition_StopOverlay(void)
{
    m_Transition.overlay = OVERLAY_NONE;
}

void Transition_ClearText(void)
{
    M_Fill(TEXT_WHITE);
}

void Transition_CoverText(void)
{
    M_Fill(TEXT_BLACK | TEXT_REVERSE);
}

void Transition_StartLeave(void)
{
    m_Transition.overlay = OVERLAY_LEAVE;
}

OVERLAY_EVENT Transition_UpdateOverlay(
    const bool demo, const bool scroll_active)
{
    if (m_Transition.overlay == OVERLAY_ENTER) {
        if (m_Transition.overlay_time >= 72) {
            M_Fill(TEXT_WHITE);
            m_Transition.overlay = demo ? OVERLAY_NONE : OVERLAY_TITLES;
            m_Overlay.title_frame = 0;
            if (demo) {
                Text_PutGaijiText(
                    18, 12, m_DemoPlay, ARRAY_SIZE(m_DemoPlay),
                    TEXT_YELLOW | TEXT_BLINK);
            }
            return demo ? OVERLAY_START_DEMO : OVERLAY_START_TITLES;
        }
        M_Fade();
        m_Transition.overlay_time++;
    } else if (m_Transition.overlay == OVERLAY_LEAVE) {
        if (m_Transition.overlay_time == 0) {
            M_Fill(TEXT_BLACK | TEXT_REVERSE);
            m_Transition.overlay = OVERLAY_NONE;
        } else {
            m_Transition.overlay_time--;
            M_Fade();
        }
    } else if (m_Transition.overlay == OVERLAY_TITLES) {
        M_Titles(false, scroll_active);
    } else if (m_Transition.overlay == OVERLAY_BOSS_TITLES) {
        M_Titles(true, scroll_active);
    }
    return OVERLAY_NO_EVENT;
}

void Transition_InvalidateTitles(void)
{
    const uint8_t frame =
        (uint8_t)(m_Overlay.title_frame + m_Overlay.boss_frame);
    if (frame != 0 && (frame <= 34 || frame >= 192)) {
        Background_Invalidate((MATH16_VECTOR) { 3072, 168 * 16 }, 384, 32);
        Background_Invalidate((MATH16_VECTOR) { 3072, 200 * 16 }, 384, 32);
        Background_Invalidate((MATH16_VECTOR) { 3072, 360 * 16 }, 384, 32);
    }
}

void Transition_ShowPopup(const TRANSITION_POPUP popup)
{
    ASSERT(popup >= 0 && popup < ARRAY_SIZE(m_PopupLabels));
    m_Overlay.requested = popup;
    m_Overlay.popup_active = true;
}

void Transition_SetBonus(const uint32_t points)
{
    m_Overlay.bonus = points;
}

void Transition_UpdatePopup(void)
{
    if (!m_Overlay.popup_active) {
        return;
    }
    ASSERT(m_Overlay.assets != nullptr);
    if (m_Overlay.requested != m_Overlay.current
        && m_Overlay.popup_frame >= 64) {
        M_WipeRow(2);
        M_WipeRow(23);
        m_Overlay.popup_frame = 0;
    }
    if (m_Overlay.popup_frame == 0) {
        m_Overlay.current = m_Overlay.requested;
        memset(m_Overlay.shift, 2, 8);
        m_Overlay.length = m_PopupLengths[m_Overlay.current];
        m_Overlay.shift[m_Overlay.length] = 0;
        m_Overlay.left = 52 - m_Overlay.length * 2;
        m_Overlay.destination = m_Overlay.requested == TRANSITION_POPUP_BONUS
            ? 16
            : 28 - m_Overlay.length;
        m_Overlay.reached = false;
    }
    if (m_Overlay.popup_frame >= 128) {
        M_WipeRow(2);
        m_Overlay.popup_frame = 0;
        m_Overlay.popup_active = false;
        return;
    }
    const uint8_t *const label = m_PopupLabels[m_Overlay.current];
    if (m_Overlay.popup_frame < m_Overlay.length - 1) {
        for (int16_t i = 0; i < m_Overlay.length - 1; i++) {
            m_Overlay.shift[i] = m_Overlay.shift[i + 1];
        }
        m_Overlay.shift[m_Overlay.length - 1] = label[m_Overlay.popup_frame];
        M_Put(m_Overlay.left, 2, m_Overlay.shift, m_Overlay.length);
    } else if (m_Overlay.left > m_Overlay.destination) {
        M_Put(m_Overlay.left, 2, label, m_Overlay.length);
        const int16_t right = m_Overlay.left + m_Overlay.length * 2;
        if (right <= 50) {
            Text_PutGlyph(right, 2, &m_Overhang, TEXT_WHITE);
        }
        m_Overlay.left -= 2;
    } else {
        if (!m_Overlay.reached) {
            m_Overlay.reached = true;
            M_WipeRow(2);
        }
        M_Put(m_Overlay.destination, 2, label, m_Overlay.length);
        if (m_Overlay.current == TRANSITION_POPUP_BONUS) {
            M_Bonus();
        }
    }
    m_Overlay.popup_frame++;
}

void Transition_BeginDeparture(const DEPARTURE_ROUTE route)
{
    ASSERT(route >= DEPARTURE_ORDINARY && route <= DEPARTURE_EXTRA_FINAL);
    m_Transition.route = route;
    m_Transition.departure_frame = 0;
    m_Transition.departure = DEPARTURE_RUNNING;
}

TRANSITION_STEP Transition_UpdateDeparture(void)
{
    TRANSITION_STEP step = {};
    if (m_Transition.departure == DEPARTURE_IDLE
        || m_Transition.departure == DEPARTURE_ENDED
        || m_Transition.departure == DEPARTURE_DIALOGUE
        || m_Transition.departure == DEPARTURE_DELAY) {
        return step;
    }
    if (m_Transition.departure == DEPARTURE_RESUMING_DELAY) {
        m_Transition.departure = DEPARTURE_RUNNING;
        m_Transition.departure_frame =
            Math16_Wrap(m_Transition.departure_frame + 1);
        step.reset_homing = true;
        return step;
    }
    if (m_Transition.departure == DEPARTURE_RESUMING_DIALOGUE) {
        m_Transition.departure = DEPARTURE_RUNNING;
        step.event = m_Transition.route == DEPARTURE_EXTRA_FINAL
            ? TRANSITION_ALL_CLEAR
            : TRANSITION_BONUS;
        step.reset_homing = m_Transition.route != DEPARTURE_EXTRA_FINAL;
        m_Transition.departure_frame =
            Math16_Wrap(m_Transition.departure_frame + 1);
        return step;
    }
    step.set_tone = true;
    step.tone = 60;
    if (m_Transition.departure_frame == 0) {
        step.add_graze = true;
        if (m_Transition.route != DEPARTURE_FINAL) {
            step.event = TRANSITION_DIALOGUE;
            m_Transition.departure = DEPARTURE_DIALOGUE;
            return step;
        }
        step.event = TRANSITION_ALL_CLEAR;
    } else if (m_Transition.departure_frame == 416) {
        if (m_Transition.route != DEPARTURE_ORDINARY) {
            step.event = m_Transition.route == DEPARTURE_FINAL
                ? TRANSITION_END_GAME
                : TRANSITION_END_EXTRA;
            m_Transition.departure = DEPARTURE_ENDED;
            return step;
        }
        Transition_StartLeave();
        step.event = TRANSITION_FADE;
    } else if (m_Transition.departure_frame == 488) {
        step.event = TRANSITION_NEXT_STAGE;
        m_Transition.departure = DEPARTURE_DELAY;
        return step;
    }
    m_Transition.departure_frame =
        Math16_Wrap(m_Transition.departure_frame + 1);
    step.reset_homing = true;
    return step;
}

void Transition_ResumeDeparture(void)
{
    ASSERT(
        m_Transition.departure == DEPARTURE_DIALOGUE
        || m_Transition.departure == DEPARTURE_DELAY);
    m_Transition.departure = m_Transition.departure == DEPARTURE_DELAY
        ? DEPARTURE_RESUMING_DELAY
        : DEPARTURE_RESUMING_DIALOGUE;
}
