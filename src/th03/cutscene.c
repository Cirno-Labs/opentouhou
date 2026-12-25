#include "th03/cutscene.h"

#include "th03/audio.h"
#include "th03/display/draw.h"
#include "th03/display/video.h"
#include "th03/settings.h"

#include "core/base/assert.h"
#include "pc98/zun/glyphs.h"
#include "pc98/zun/palette.h"

#include <string.h>

#define CUTSCENE_BOX_LEFT 80
#define CUTSCENE_BOX_TOP 320
#define CUTSCENE_BOX_RIGHT 560
#define CUTSCENE_BOX_BOTTOM 384
#define CUTSCENE_NAME_LEFT 144

typedef enum {
    CUTSCENE_RUN,
    CUTSCENE_DELAYING,
    CUTSCENE_RELEASING,
    CUTSCENE_PRESSING,
    CUTSCENE_WAITING_OK,
    CUTSCENE_WAITING_MEASURE,
    CUTSCENE_FADING,
    CUTSCENE_DONE,
} CUTSCENE_PHASE;

typedef enum {
    CUTSCENE_AFTER_NONE,
    CUTSCENE_AFTER_CLEAR,
    CUTSCENE_AFTER_GLYPH,
    CUTSCENE_AFTER_TONE,
    CUTSCENE_AFTER_MASK,
    CUTSCENE_AFTER_SHAKE,
    CUTSCENE_AFTER_SPEEDUP,
} CUTSCENE_AFTER;

typedef struct {
    const CUTSCENE_SCRIPT *script;
    const PI_IMAGE *picture;
    WAIT wait;
    PALETTE_FADE fade;
    VSYNC_WAIT edge;
    CUTSCENE_PHASE phase;
    CUTSCENE_AFTER after;
    int32_t command;
    int16_t x;
    int16_t y;
    uint16_t interval;
    uint16_t timeout;
    uint16_t elapsed;
    uint16_t step;
    uint16_t last;
    uint16_t mask_delay;
    uint16_t tone;
    uint16_t keys;
    uint8_t quarter;
    uint8_t color;
    uint8_t weight;
    uint8_t speedup;
    bool fast;
    bool measure_key;
    bool confirm_held;
    uint8_t box[480 * 64];
} CUTSCENE;

static CUTSCENE m_Cutscene;
static const uint16_t m_Masks[4][4] = {
    { 0, 0x1111, 0, 0x4444 },
    { 0x8888, 0x1111, 0x2222, 0x4444 },
    { 0xaaaa, 0x5555, 0xaaaa, 0x5555 },
    { 0xeeee, 0x7777, 0xbbbb, 0xdddd },
};

static const CLIP m_Screen = { 0, 0, 639, 399 };
static const TEXT_GLYPH m_WideCell = { .advance = 16 };

// Returns the cell that the pen moves past for command: the glyph of a
// glyph command, and a 16-pixel cell for gaiji.
static const TEXT_GLYPH *M_GetCell(const CUTSCENE_COMMAND *const command)
{
    return command->kind == CUTSCENE_GLYPH ? &command->data.glyph : &m_WideCell;
}

static void M_Snapshot(void)
{
    for (size_t row = 0; row < 64; row++) {
        memcpy(
            m_Cutscene.box + row * 480,
            g_Video->pages[0] + (320 + row) * 640 + 80, 480);
    }
}

static void M_Restore(const uint8_t page)
{
    Video_AccessPage(page);
    const PI_IMAGE box = {
        .width = 480,
        .height = 64,
        .pixels = m_Cutscene.box,
    };
    Draw_Picture(&box, 80, 320, false);
}

static void M_ClearText(void)
{
    m_Cutscene.x = CUTSCENE_BOX_LEFT;
    m_Cutscene.y = CUTSCENE_BOX_TOP;
    M_Restore(1);
    M_Restore(0);
}

static void M_Delay(const uint16_t frames, const CUTSCENE_AFTER after)
{
    Wait_Delay(&m_Cutscene.wait, frames);
    if (frames == 0) {
        return;
    }
    m_Cutscene.after = after;
    m_Cutscene.phase = CUTSCENE_DELAYING;
}

static void M_Key(const uint16_t timeout, const CUTSCENE_AFTER after)
{
    m_Cutscene.after = after;
    m_Cutscene.phase = CUTSCENE_RELEASING;
    m_Cutscene.timeout = timeout == 9999 ? 0 : timeout;
    m_Cutscene.elapsed = 0;
    Wait_Cancel(&m_Cutscene.wait);
}

static void M_GlyphDelay(const uint16_t keys)
{
    if (m_Cutscene.fast) {
        return;
    }
    if (keys == 0) {
        M_Delay(m_Cutscene.interval, CUTSCENE_AFTER_NONE);
    } else {
        const uint16_t frames = m_Cutscene.interval / 3;
        if ((m_Cutscene.speedup & 1) != 0 || frames != 0) {
            M_Delay(frames == 0 ? 1 : frames, CUTSCENE_AFTER_SPEEDUP);
        } else {
            m_Cutscene.speedup++;
        }
    }
}

// Returns the width of the word that starts at the command first of
// script, in pixels: the glyphs that Glyphs_ExtendWord takes, past color
// changes and delays.
static int32_t M_GetWordWidth(
    const CUTSCENE_SCRIPT *const script, const int32_t first)
{
    int32_t width = 0;
    for (int32_t i = first; i < script->count; i++) {
        const CUTSCENE_COMMAND *const command = &script->commands[i];
        const CUTSCENE_COMMAND_KIND kind = command->kind;
        if (kind == CUTSCENE_GLYPH) {
            if (!Glyphs_ExtendWord(&width, M_GetCell(command))) {
                break;
            }
        } else if (kind != CUTSCENE_COLOR && kind != CUTSCENE_DELAY) {
            break;
        }
    }
    return width;
}

// Moves the pen past the glyph or gaiji command just drawn, to the next
// row at the right edge or when the word that follows does not fit before
// the edge.
static bool M_Advance(const CUTSCENE_COMMAND *const command)
{
    const TEXT_GLYPH *const cell = M_GetCell(command);
    m_Cutscene.x += cell->advance;
    const int32_t word = M_GetWordWidth(m_Cutscene.script, m_Cutscene.command);
    const bool wrap = Glyphs_ShouldWrapAfter(
        cell, m_Cutscene.x, word, CUTSCENE_NAME_LEFT, CUTSCENE_BOX_RIGHT);
    if (m_Cutscene.x < CUTSCENE_BOX_RIGHT && !wrap) {
        return false;
    }
    m_Cutscene.y += 16;
    m_Cutscene.x = CUTSCENE_NAME_LEFT;
    if (m_Cutscene.y < CUTSCENE_BOX_BOTTOM) {
        return false;
    }
    if (!m_Cutscene.fast) {
        const bool glyph = command->kind == CUTSCENE_GLYPH;
        M_Key(0, glyph ? CUTSCENE_AFTER_GLYPH : CUTSCENE_AFTER_CLEAR);
        return true;
    }
    M_ClearText();
    return false;
}

static void M_Quarter(const uint8_t quarter, const int16_t mask)
{
    Video_AccessPage(0);
    if (quarter >= 4) {
        Draw_BoxFill(&m_Screen, 160, 64, 479, 263, 0);
    } else {
        ASSERT(m_Cutscene.picture != nullptr);
        const PI_IMAGE *const image = m_Cutscene.picture;
        const size_t left = (quarter & 1) * 320;
        const size_t top = (quarter >> 1) * 200;
        for (size_t y = 0; y < 200; y++) {
            for (size_t x = 0; x < 320; x++) {
                if (mask < 0
                    || (m_Masks[mask][y & 3] & (0x80 >> (x & 7))) != 0) {
                    Draw_Pixel(
                        160 + x, 64 + y,
                        image->pixels[(top + y) * 640 + left + x]);
                }
            }
        }
    }
    Video_AccessPage(1);
    Video_CopyRect(0, 160, 64, 320, 200, 160, 64);
    Video_AccessPage(0);
    Video_ShowPage(0);
}

static void M_Masked(void)
{
    while (m_Cutscene.step < 4) {
        M_Quarter(m_Cutscene.quarter, m_Cutscene.step++);
        if (!m_Cutscene.fast) {
            M_Delay(m_Cutscene.mask_delay, CUTSCENE_AFTER_MASK);
            if (m_Cutscene.mask_delay != 0) {
                return;
            }
        }
    }
    M_Quarter(m_Cutscene.quarter, -1);
}

static void M_Shake(void)
{
    while (m_Cutscene.step <= m_Cutscene.last) {
        Video_ScrollUp((m_Cutscene.step++ & 1) != 0 ? 4 : 396);
        if (!m_Cutscene.fast) {
            M_Delay(1, CUTSCENE_AFTER_SHAKE);
            return;
        }
    }
    Video_ScrollUp(0);
}

static void M_After(const uint16_t keys)
{
    const CUTSCENE_AFTER after = m_Cutscene.after;
    m_Cutscene.after = CUTSCENE_AFTER_NONE;
    m_Cutscene.phase = CUTSCENE_RUN;
    switch (after) {
    case CUTSCENE_AFTER_NONE:
        break;
    case CUTSCENE_AFTER_CLEAR:
        M_ClearText();
        break;
    case CUTSCENE_AFTER_GLYPH:
        M_ClearText();
        M_GlyphDelay(keys);
        break;
    case CUTSCENE_AFTER_TONE:
        Palette_SetTone(m_Cutscene.tone);
        break;
    case CUTSCENE_AFTER_MASK:
        M_Masked();
        break;
    case CUTSCENE_AFTER_SHAKE:
        M_Shake();
        break;
    case CUTSCENE_AFTER_SPEEDUP:
        m_Cutscene.speedup++;
        break;
    }
}

static void M_Fade(const PALETTE_FADE_KIND kind, const uint16_t speed)
{
    m_Cutscene.phase = CUTSCENE_FADING;
    Wait_BeginEdge(&m_Cutscene.edge);
    Palette_BeginFade(&m_Cutscene.fade, kind, speed);
}

static void M_Command(
    const CUTSCENE_COMMAND *const op, const uint16_t keys, bool *const confirm)
{
    switch (op->kind) {
    case CUTSCENE_GLYPH:
        for (int32_t page = 1; page >= 0; page--) {
            Video_AccessPage(page);
            Draw_Text(
                &op->data.glyph, 1, m_Cutscene.x, m_Cutscene.y,
                m_Cutscene.color | (m_Cutscene.weight << 4));
        }
        if (!M_Advance(op)) {
            M_GlyphDelay(keys);
        }
        break;
    case CUTSCENE_LINE:
        m_Cutscene.y += 16;
        m_Cutscene.x = CUTSCENE_BOX_LEFT;
        if (m_Cutscene.y < CUTSCENE_BOX_BOTTOM) {
            break;
        }
        [[fallthrough]];
    case CUTSCENE_PAGE:
        if (m_Cutscene.fast) {
            M_ClearText();
        } else {
            M_Key(op->value, CUTSCENE_AFTER_CLEAR);
        }
        break;
    case CUTSCENE_CLEAR_TEXT:
        M_ClearText();
        break;
    case CUTSCENE_COLOR:
        m_Cutscene.color = (uint8_t)op->value;
        break;
    case CUTSCENE_WEIGHT:
        if (op->value < 4) {
            m_Cutscene.weight = (uint8_t)op->value;
        }
        break;
    case CUTSCENE_DELAY:
        if (!m_Cutscene.fast) {
            M_Delay(op->value, CUTSCENE_AFTER_NONE);
        }
        break;
    case CUTSCENE_WAIT_OK:
        if (!m_Cutscene.fast) {
            Wait_Delay(&m_Cutscene.wait, op->value);
            if (op->value != 0) {
                if (!*confirm) {
                    m_Cutscene.phase = CUTSCENE_WAITING_OK;
                } else if (g_Settings->fix_debouncing) {
                    *confirm = false;
                }
            }
        }
        break;
    case CUTSCENE_MEASURE:
    case CUTSCENE_MEASURE_OK:
        if (!m_Cutscene.fast) {
            m_Cutscene.phase = CUTSCENE_WAITING_MEASURE;
            m_Cutscene.measure_key = op->kind == CUTSCENE_MEASURE_OK;
            Wait_Measure(
                &m_Cutscene.wait, op->value, Audio_IsMusicOn(), op->second);
        }
        break;
    case CUTSCENE_INTERVAL:
        m_Cutscene.interval = op->value;
        break;
    case CUTSCENE_SHOW_PAGE:
        Video_ShowPage(op->value & 1);
        break;
    case CUTSCENE_TONE:
        m_Cutscene.tone = op->value;
        if (m_Cutscene.fast) {
            Palette_SetTone(op->value);
        } else {
            M_Delay(1, CUTSCENE_AFTER_TONE);
        }
        break;
    case CUTSCENE_BLACK_IN:
        M_Fade(PALETTE_FADE_FROM_BLACK, op->value);
        break;
    case CUTSCENE_BLACK_OUT:
        M_Fade(PALETTE_FADE_TO_BLACK, op->value);
        break;
    case CUTSCENE_WHITE_IN:
        M_Fade(PALETTE_FADE_FROM_WHITE, op->value);
        break;
    case CUTSCENE_WHITE_OUT:
        M_Fade(PALETTE_FADE_TO_WHITE, op->value);
        break;
    case CUTSCENE_MUSIC_FADE:
        Audio_FadeSong((int8_t)op->value);
        break;
    case CUTSCENE_GAIJI:
        for (int32_t page = 1; page >= 0; page--) {
            Video_AccessPage(page);
            Draw_Text(
                op->data.gaiji[page], 1, m_Cutscene.x, m_Cutscene.y,
                m_Cutscene.color & 15);
        }
        M_Advance(op);
        break;
    case CUTSCENE_SHAKE:
        m_Cutscene.last = op->value;
        m_Cutscene.step = 0;
        M_Shake();
        break;
    case CUTSCENE_KEY:
        if (!m_Cutscene.fast) {
            M_Key(0, CUTSCENE_AFTER_NONE);
        }
        break;
    case CUTSCENE_CLEAR:
        Video_AccessPage(1);
        Video_Clear();
        Video_AccessPage(0);
        Video_Clear();
        break;
    case CUTSCENE_PICTURE_SELECT:
        m_Cutscene.picture = op->data.picture;
        break;
    case CUTSCENE_PICTURE_SHOW:
    case CUTSCENE_PICTURE_KEEP_PALETTE:
        ASSERT(m_Cutscene.picture != nullptr);
        if (op->kind == CUTSCENE_PICTURE_SHOW) {
            Palette_Import(m_Cutscene.picture->palette);
            Palette_Show();
        }
        Video_AccessPage(1);
        Draw_Picture(m_Cutscene.picture, 0, 0, false);
        Video_CopyPage(0);
        M_Snapshot();
        break;
    case CUTSCENE_PICTURE_RELEASE:
        m_Cutscene.picture = nullptr;
        break;
    case CUTSCENE_PICTURE_PALETTE:
        ASSERT(m_Cutscene.picture != nullptr);
        Palette_Import(m_Cutscene.picture->palette);
        Palette_Show();
        break;
    case CUTSCENE_QUARTER:
        M_Quarter(op->value, -1);
        break;
    case CUTSCENE_MASKED_QUARTER:
        m_Cutscene.quarter = op->value;
        m_Cutscene.step = 0;
        m_Cutscene.mask_delay = op->second;
        M_Masked();
        break;
    case CUTSCENE_MUSIC_STOP:
        Audio_StopSong();
        break;
    case CUTSCENE_MUSIC_START:
        Audio_StartSong();
        break;
    case CUTSCENE_MUSIC_SWITCH:
        Audio_SwitchSong(op->data.song);
        break;
    case CUTSCENE_EFFECT:
        Audio_PlayEffectNow(op->value);
        break;
    case CUTSCENE_END:
        M_Restore(0);
        m_Cutscene.phase = CUTSCENE_DONE;
        break;
    }
}

void Cutscene_Begin(const CUTSCENE_SCRIPT *const script)
{
    memset(&m_Cutscene, 0, sizeof(m_Cutscene));
    m_Cutscene.script = script;
    m_Cutscene.x = CUTSCENE_BOX_LEFT;
    m_Cutscene.y = CUTSCENE_BOX_TOP;
    m_Cutscene.interval = 1;
    m_Cutscene.color = 15;
    m_Cutscene.weight = 2;
    m_Cutscene.confirm_held = g_Settings->fix_debouncing;
    Video_SetMode(VIDEO_400_LINES);
    Video_ScrollUp(0);
    M_Snapshot();
}

CUTSCENE_EVENTS Cutscene_Update(const INPUT_FRAME *const input)
{
    CUTSCENE_EVENTS events = {};
    const uint16_t keys = input->single | input->players[0];
    const bool held = (keys & (GAME_KEY_OK | GAME_KEY_SHOT)) != 0;
    bool confirm =
        held && (!g_Settings->fix_debouncing || !m_Cutscene.confirm_held);
    m_Cutscene.confirm_held = held;
    while (true) {
        switch (m_Cutscene.phase) {
        case CUTSCENE_RUN:
            ASSERT(m_Cutscene.command < m_Cutscene.script->count);
            events.sensed = true;
            m_Cutscene.keys = keys;
            m_Cutscene.fast = (keys & GAME_KEY_CANCEL) != 0;
            M_Command(
                &m_Cutscene.script->commands[m_Cutscene.command++], keys,
                &confirm);
            break;
        case CUTSCENE_DELAYING:
            if (!Wait_Ready(&m_Cutscene.wait)) {
                return events;
            }
            M_After(keys);
            break;
        case CUTSCENE_RELEASING:
        case CUTSCENE_PRESSING:
            if (!Wait_Ready(&m_Cutscene.wait)) {
                return events;
            }
            if (m_Cutscene.phase == CUTSCENE_PRESSING && m_Cutscene.timeout != 0
                && m_Cutscene.elapsed >= m_Cutscene.timeout) {
                M_After(m_Cutscene.keys);
                break;
            }
            events.sensed = true;
            m_Cutscene.keys = keys;
            if (m_Cutscene.phase == CUTSCENE_RELEASING) {
                if (keys != 0) {
                    Wait_Delay(&m_Cutscene.wait, 1);
                    return events;
                }
                m_Cutscene.phase = CUTSCENE_PRESSING;
            }
            if (keys != 0) {
                if (g_Settings->fix_debouncing) {
                    confirm = false;
                }
                M_After(keys);
            } else {
                m_Cutscene.elapsed++;
                Wait_Delay(&m_Cutscene.wait, 1);
                return events;
            }
            break;
        case CUTSCENE_WAITING_OK:
            events.sensed = true;
            if (!confirm && !Wait_Ready(&m_Cutscene.wait)) {
                return events;
            }
            if (g_Settings->fix_debouncing) {
                confirm = false;
            }
            M_After(keys);
            break;
        case CUTSCENE_WAITING_MEASURE:
            events.sensed |= m_Cutscene.measure_key;
            if (!(m_Cutscene.measure_key && confirm)
                && !Wait_MeasureReady(
                    &m_Cutscene.wait, Audio_GetSongMeasure())) {
                return events;
            }
            if (m_Cutscene.measure_key && g_Settings->fix_debouncing) {
                confirm = false;
            }
            M_After(keys);
            break;
        case CUTSCENE_FADING:
            if (!Wait_EdgeReady(&m_Cutscene.edge)) {
                return events;
            }
            Wait_BeginEdge(&m_Cutscene.edge);
            if (!Palette_FadeVSync(&m_Cutscene.fade)) {
                return events;
            }
            M_After(keys);
            break;
        case CUTSCENE_DONE:
            events.complete = true;
            return events;
        }
    }
}
