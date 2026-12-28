#include "th03/scenes/select.h"

#include "th03/assets/loaders/pictures.h"
#include "th03/assets/loaders/select.h"
#include "th03/assets/state.h"
#include "th03/audio.h"
#include "th03/display/draw.h"
#include "th03/display/text.h"
#include "th03/display/video.h"
#include "th03/input.h"
#include "th03/session.h"
#include "th03/settings.h"
#include "th03/wait.h"

#include "core/base/assert.h"
#include "pc98/zun/palette.h"

#include <stdio.h>
#include <string.h>

typedef enum {
    M_STORY,
    M_VERSUS_CPU,
    M_TWO_PLAYER,
} M_KIND;

typedef struct {
    bool sensed;
    bool complete;
    bool cancelled;
} M_EVENTS;

typedef enum {
    SELECT_LOAD_WAIT,
    SELECT_PLAYER_WAIT,
    SELECT_RENDER,
    SELECT_INPUT,
    SELECT_CONFIRM,
    SELECT_FLIP,
    SELECT_COMPLETE,
    SELECT_CANCELLED,
} SELECT_PHASE;

typedef struct {
    M_KIND kind;
    SELECT_PHASE phase;
    uint8_t selected[2];
    bool confirmed[2];
    bool locked[2];
    uint8_t active_player;
    uint8_t available;
    uint8_t cycle;
    uint8_t trails;
    uint16_t fade;
    const SELECT_ASSETS *assets;
    const TEXT_GLYPH *gaiji;
    PALETTE_FADE flash;
    INPUT_FRAME input;
    VSYNC_WAIT flash_edge;
    uint8_t player;
    uint8_t palette;
    uint8_t shown;
    bool updating_player;
} SELECT;

static SELECT m_Select;
static const CLIP m_Screen = { 0, 0, VIDEO_WIDTH - 1, VIDEO_HEIGHT - 1 };
static const uint8_t m_Stats[9][3] = {
    { 3, 1, 5 }, { 4, 4, 2 }, { 3, 4, 3 }, { 2, 3, 1 }, { 4, 1, 4 },
    { 2, 2, 5 }, { 4, 5, 1 }, { 5, 2, 4 }, { 5, 5, 3 },
};

static void M_Curve(
    const uint8_t offset_x, const uint8_t offset_y, const int16_t radius,
    const int16_t frequency_x, const int16_t frequency_y, const uint8_t color)
{
    for (int32_t base = 0; base < 256; base++) {
        const int16_t wave_x =
            Math16_Wrap((uint8_t)(base + offset_x) * frequency_x);
        const uint8_t x = (uint8_t)(wave_x / 256);
        const int16_t wave_y =
            Math16_Wrap((uint8_t)(base + offset_y) * frequency_y);
        const uint8_t y = (uint8_t)(wave_y / 256);
        Draw_Pixel(
            Math16_PolarX(320, radius, x), Math16_PolarY(200, radius, y),
            color);
    }
}

static void M_CurvePair(
    const int16_t offset, const int16_t triangle, const uint8_t color)
{
    const int16_t cycle = m_Select.cycle;
    M_Curve(
        (uint8_t)(cycle - offset * 2), (uint8_t)(cycle * 2 - offset * 4), 220,
        256 + triangle, 512 + triangle * 2, color);
    M_Curve(
        (uint8_t)(-cycle + offset * 2), (uint8_t)((cycle - offset * 2) / 2),
        120, 256 + triangle * 2, 256 + triangle, color);
}

static void M_Cursor(const uint8_t player)
{
    const SELECT *const state = &m_Select;
    const int16_t left = 240 + player * 128;
    const int16_t top = 128 + state->selected[player] * 20;
    const uint8_t color = state->confirmed[player] ? 15 : player == 0 ? 8 : 10;
    for (uint8_t row = 0; row < 2; row++) {
        Draw_Text(
            &m_Select.gaiji[0x12 + player * 4 + row * 2], 2, left,
            top + row * 16, color, g_Settings->fix_bold_text);
    }
}

static void M_Render(void)
{
    SELECT *const state = &m_Select;
    const SELECT_ASSETS *const assets = m_Select.assets;
    const int16_t triangle =
        state->cycle < 128 ? state->cycle : 256 - state->cycle;
    M_CurvePair(0, triangle, 6);
    const uint8_t half = (state->trails + 1) / 2;
    for (uint8_t i = 1; i <= state->trails; i++) {
        M_CurvePair(i, triangle, i <= half ? 5 : 1);
    }
    state->cycle = (uint8_t)(state->cycle + 2u);
    const uint8_t players = state->kind == M_STORY ? 1 : 2;
    for (uint8_t player = 0; player < players; player++) {
        const int16_t left = player == 0 ? 32 : 416;
        const uint8_t character = state->selected[player];
        const uint8_t palette = state->confirmed[player]
            ? (g_Session->paletted[player] - 1) & 1
            : 0;
        if (player == 0) {
            Draw_Sprite(&assets->portraits[character], palette, left, 96);
        } else {
            Draw_FlippedSprite(
                &assets->portraits[character], palette, left, 96);
        }
        Draw_OpaqueSprite(&assets->stats, 0, left, 304);
        for (uint8_t stat = 0; stat < 3; stat++) {
            for (int16_t star = 5; star > m_Stats[character][stat]; star--) {
                const int16_t x = left + 108 - (5 - star) * 11;
                const int16_t y = 315 + stat * 16;
                Draw_BoxFill(&m_Screen, x, y, x + 8, y + 15, 14);
            }
        }
        Draw_OpaqueSprite(&assets->extra, 0, left + 128, 304);
        Draw_OpaqueSprite(&assets->extras, character, left + 144, 316);
    }
    if (players == 1) {
        Draw_Sprite(&assets->question, 0, 416, 96);
    }
    for (uint8_t i = 0; i < state->available; i++) {
        Draw_Pattern(&assets->names, i * 2, 256, 136 + i * 20);
        Draw_Pattern(&assets->names, i * 2 + 1, 320, 136 + i * 20);
    }
    M_Cursor(0);
    if (state->kind == M_TWO_PLAYER
        || (state->kind == M_VERSUS_CPU && state->confirmed[0])) {
        M_Cursor(1);
    }
}

static uint16_t M_Keys(void)
{
    return m_Select.kind == M_TWO_PLAYER
        ? m_Select.input.players[m_Select.player]
        : m_Select.input.single;
}

static void M_BeginFlash(void)
{
    SELECT *const state = &m_Select;
    Session_SelectCharacter(
        m_Select.player,
        (uint8_t)(state->selected[m_Select.player] * 2 + 1 + m_Select.palette));
    Palette_BeginFade(&m_Select.flash, PALETTE_FADE_FROM_WHITE, 1);
    Wait_BeginEdge(&m_Select.flash_edge);
    state->phase = SELECT_CONFIRM;
}

static void M_FinishFlash(void)
{
    SELECT *const state = &m_Select;
    const uint8_t player = m_Select.player;
    if (state->confirmed[1 - player]
        && g_Session->paletted[0] == g_Session->paletted[1]) {
        Session_SwitchPalette(player, m_Select.palette);
    }
    if (state->confirmed[1 - player]) {
        state->fade = 0;
    }
    state->confirmed[player] = state->locked[player] = true;
    m_Select.palette++;
    state->phase = SELECT_INPUT;
}

static bool M_UpdatePlayer(void)
{
    SELECT *const state = &m_Select;
    const uint8_t player = m_Select.player;
    const uint16_t keys = M_Keys();
    if (!m_Select.updating_player) {
        if (state->confirmed[player]) {
            return true;
        }
        if (state->locked[player]) {
            if (keys == 0) {
                state->locked[player] = false;
            }
            return true;
        }
        if ((keys & GAME_KEY_UP) != 0) {
            state->selected[player] = state->selected[player] == 0
                ? state->available - 1
                : state->selected[player] - 1;
            state->locked[player] = true;
        }
        if ((keys & GAME_KEY_DOWN) != 0) {
            state->selected[player] =
                state->selected[player] + 1 >= state->available
                ? 0
                : state->selected[player] + 1;
            state->locked[player] = true;
        }
        m_Select.palette = 0;
        m_Select.updating_player = true;
    }
    while (m_Select.palette < 2) {
        const uint16_t bit =
            m_Select.palette == 0 ? GAME_KEY_SHOT : GAME_KEY_BOMB;
        if ((keys & bit) != 0) {
            M_BeginFlash();
            return false;
        }
        m_Select.palette++;
    }
    m_Select.updating_player = false;
    return true;
}

void Select_Init(void)
{
    memset(&m_Select, 0, sizeof(m_Select));
}

static void M_Start(
    const SELECT_ASSETS *const assets, const TEXT_GLYPH gaiji[256],
    const M_KIND kind)
{
    ASSERT(kind >= M_STORY && kind <= M_TWO_PLAYER);
    const uint8_t cycle = m_Select.cycle;
    const bool locked[2] = { m_Select.locked[0], m_Select.locked[1] };
    Select_Init();
    m_Select.cycle = cycle;
    memcpy(m_Select.locked, locked, sizeof(locked));
    m_Select.assets = assets;
    m_Select.gaiji = gaiji;
    m_Select.kind = kind;
    Audio_SwitchSong(MUSIC_SELECT);
    m_Select.available =
        g_Session->characters_unlocked ? CHARACTER_COUNT : CHARACTER_CHIYURI;
    m_Select.trails = 8;
    for (uint8_t i = 0; i < 2; i++) {
        const int32_t character = Session_GetCharacter(g_Session->paletted[i]);
        m_Select.selected[i] = character < 0 ? 0 : (uint8_t)character;
        m_Select.locked[i] |= g_Session->options.fix_debouncing;
    }
    if (kind == M_STORY) {
        m_Select.selected[0] = 0;
        m_Select.confirmed[1] = true;
    }
    Video_SetMode(VIDEO_400_LINES);
    Video_AccessPage(0);
    Video_Clear();
    Video_AccessPage(1);
    Video_Clear();
    Video_ShowPage(0);
    Text_Clear(TEXT_WHITE);
    Palette_Import(assets->palette);
    Palette_Show();
    Wait_ResetFrame();
}

static M_EVENTS M_Step(const INPUT_FRAME *const input)
{
    M_EVENTS events = {};
    SELECT *const state = &m_Select;
    while (true) {
        switch (state->phase) {
        case SELECT_LOAD_WAIT:
            if (Wait_Frames() < 30) {
                return events;
            }
            if (state->kind == M_TWO_PLAYER) {
                Wait_ResetFrame();
                state->phase = SELECT_PLAYER_WAIT;
                return events;
            }
            state->phase = SELECT_PLAYER_WAIT;
            break;
        case SELECT_PLAYER_WAIT:
            if (state->kind == M_TWO_PLAYER && Wait_Frames() < 16) {
                return events;
            }
            state->phase = SELECT_RENDER;
            break;
        case SELECT_RENDER:
            M_Render();
            m_Select.input = *input;
            if (state->kind != M_TWO_PLAYER) {
                m_Select.input.single |= input->players[0];
            }
            events.sensed = true;
            m_Select.player = state->active_player;
            state->phase = SELECT_INPUT;
            break;
        case SELECT_INPUT:
            if (!M_UpdatePlayer()) {
                return events;
            }
            if (state->kind == M_TWO_PLAYER && m_Select.player == 0) {
                m_Select.player = 1;
                break;
            }
            if ((m_Select.input.single & GAME_KEY_CANCEL) != 0) {
                Video_AccessPage(0);
                Video_Clear();
                Video_ShowPage(0);
                Text_Clear(TEXT_WHITE);
                Audio_StopSong();
                state->phase = SELECT_CANCELLED;
                break;
            }
            if (state->kind == M_VERSUS_CPU && state->active_player == 0
                && state->confirmed[0] && state->fade > 12) {
                state->active_player = 1;
                state->locked[1] |= g_Session->options.fix_debouncing;
                state->fade = 0;
                state->phase = SELECT_RENDER;
                break;
            }
            if (state->confirmed[0] && state->confirmed[1]) {
                Text_Clear(TEXT_WHITE);
                if (state->fade >= 16) {
                    Palette_SetTone(200 - state->fade * 6);
                }
                if (state->fade > 32) {
                    state->phase = SELECT_COMPLETE;
                    break;
                }
            }
            state->phase = SELECT_FLIP;
            break;
        case SELECT_CONFIRM:
            if (!Wait_EdgeReady(&m_Select.flash_edge)) {
                return events;
            }
            Wait_BeginEdge(&m_Select.flash_edge);
            if (!Palette_FadeVSync(&m_Select.flash)) {
                return events;
            }
            M_FinishFlash();
            break;
        case SELECT_FLIP:
            if (Wait_Frames() < 3) {
                return events;
            }
            if (Wait_Frames() > 4 && state->trails > 1) {
                state->trails--;
            }
            Wait_ResetFrame();
            Video_AccessPage(m_Select.shown);
            m_Select.shown ^= 1;
            Video_ShowPage(m_Select.shown);
            Draw_BoxFill(&m_Screen, 0, 0, VIDEO_WIDTH - 1, VIDEO_HEIGHT - 1, 0);
            state->fade++;
            Session_AdvanceSeed();
            state->phase = SELECT_RENDER;
            break;
        case SELECT_COMPLETE:
            events.complete = true;
            return events;
        case SELECT_CANCELLED:
            events.cancelled = true;
            return events;
        }
    }
}

static void M_Update(void)
{
    const bool interface_input = m_Select.kind != M_TWO_PLAYER;
    const M_EVENTS events = M_Step(g_Input);
    if (events.complete) {
        Scene_Notify(SCENE_EVENT_START);
        return;
    }
    if (events.sensed && interface_input) {
        Input_KeepMerged(g_Input);
    } else if (events.sensed) {
        Input_Keep(g_Input);
    }
    if (events.cancelled) {
        Session_CancelVersus();
        Scene_Notify(SCENE_EVENT_DONE);
    }
}

static RESULT M_Begin(const SCENE from)
{
    M_Start(
        &g_Assets->select, g_Assets->title.gaiji,
        g_Session->mode == SESSION_STORY //
            ? M_STORY
            : g_Session->mode == SESSION_TWO_PLAYER //
                ? M_TWO_PLAYER
                : M_VERSUS_CPU);
    return OK;
}

const SCENE_STRATEGY g_SceneSelect = {
    .begin = M_Begin,
    .update = M_Update,
};
