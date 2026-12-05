#include "th03/scenes/selection.h"

#include "th03/assets/loaders/pictures.h"
#include "th03/assets/state.h"
#include "th03/audio.h"
#include "th03/display/draw.h"
#include "th03/display/palette.h"
#include "th03/display/text.h"
#include "th03/display/video.h"
#include "th03/program.h"
#include "th03/session.h"

#include "core/base/assert.h"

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
    SELECTION_LOAD_WAIT,
    SELECTION_PLAYER_WAIT,
    SELECTION_RENDER,
    SELECTION_INPUT,
    SELECTION_CONFIRM,
    SELECTION_FLIP,
    SELECTION_COMPLETE,
    SELECTION_CANCELLED,
} SELECTION_PHASE;

typedef struct {
    M_KIND kind;
    SELECTION_PHASE phase;
    uint8_t selected[2];
    bool confirmed[2];
    bool locked[2];
    uint8_t active_player;
    uint8_t available;
    uint8_t cycle;
    uint8_t trails;
    uint16_t fade;
    const SELECTION_ASSETS *assets;
    const TEXT_GLYPH *gaiji;
    SESSION *session;
    WAIT_CLOCK *clock;
    PALETTE_FADE flash;
    INPUT_FRAME input;
    uint64_t flash_edge;
    uint8_t player;
    uint8_t palette;
    uint8_t shown;
    bool updating_player;
} SELECTION;

static SELECTION m_Selection;
static const CLIP m_Screen = { 0, 0, VIDEO_WIDTH - 1, VIDEO_HEIGHT - 1 };
static const uint8_t m_Stats[9][3] = {
    { 3, 1, 5 }, { 4, 4, 2 }, { 3, 4, 3 }, { 2, 3, 1 }, { 4, 1, 4 },
    { 2, 2, 5 }, { 4, 5, 1 }, { 5, 2, 4 }, { 5, 5, 3 },
};

static RESULT M_Sprites(
    VFS *const files, const char *const path, const ALLOCATOR *const allocator,
    const uint16_t width, const uint16_t height, const uint16_t count,
    SPRITE_BANK *const out)
{
    READER reader;
    MUST(Vfs_Open(files, path, VFS_STREAM, &reader));
    const RESULT result = Sprites_LoadCdg(&reader, allocator, out);
    Reader_Close(&reader);
    MUST(result);
    FAIL_IF(
        out->width != width || out->height != height || out->count != count,
        "Invalid selection sprite geometry: %s", path);
    return OK;
}

RESULT Selection_Load(
    VFS *const files, const ALLOCATOR *const allocator,
    SELECTION_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    READER reader;
    MUST(Pictures_LoadPalette(files, "TLSL.RGB", out->palette));
    MUST(Vfs_Open(files, "CHNAME.BFT", VFS_STREAM, &reader));
    const RESULT result = Bfnt_Load(&reader, allocator, &out->names);
    Reader_Close(&reader);
    MUST(result);
    FAIL_IF(
        out->names.width != 64 || out->names.height != 16
            || out->names.count != 18 || out->names.bits_per_pixel != 4,
        "Invalid selection name patterns");
    for (size_t i = 0; i < 9; i++) {
        char path[16];
        snprintf(path, sizeof(path), "%02uSL.CD2", (unsigned)i * 2);
        MUST(
            M_Sprites(files, path, allocator, 192, 192, 2, &out->portraits[i]));
    }
    MUST(M_Sprites(files, "99SL.CDG", allocator, 192, 192, 1, &out->question));
    MUST(M_Sprites(files, "SLWIN.CDG", allocator, 128, 64, 1, &out->stats));
    MUST(M_Sprites(files, "SLEX.CDG", allocator, 64, 64, 1, &out->extra));
    MUST(M_Sprites(files, "SLEX.CD2", allocator, 32, 44, 9, &out->extras));
    return OK;
}

static void M_Curve(
    const uint8_t offset_x, const uint8_t offset_y, const int16_t radius,
    const int16_t frequency_x, const int16_t frequency_y, const uint8_t color)
{
    for (int32_t base = 0; base < 256; base++) {
        const uint8_t x =
            (uint8_t)(Math16_Wrap((uint8_t)(base + offset_x) * frequency_x)
                      / 256);
        const uint8_t y =
            (uint8_t)(Math16_Wrap((uint8_t)(base + offset_y) * frequency_y)
                      / 256);
        Draw_Pixel(
            Math16_PolarX(320, radius, x), Math16_PolarY(200, radius, y),
            color);
    }
}

static void M_CurvePair(
    const int16_t offset, const int16_t triangle, const uint8_t color)
{
    const int16_t cycle = m_Selection.cycle;
    M_Curve(
        (uint8_t)(cycle - offset * 2), (uint8_t)(cycle * 2 - offset * 4), 220,
        256 + triangle, 512 + triangle * 2, color);
    M_Curve(
        (uint8_t)(-cycle + offset * 2), (uint8_t)((cycle - offset * 2) / 2),
        120, 256 + triangle * 2, 256 + triangle, color);
}

static void M_Cursor(const uint8_t player)
{
    const SELECTION *const state = &m_Selection;
    const int16_t left = 240 + player * 128;
    const int16_t top = 128 + state->selected[player] * 20;
    const uint8_t color = state->confirmed[player] ? 15 : player == 0 ? 8 : 10;
    for (uint8_t row = 0; row < 2; row++) {
        Draw_Text(
            &m_Selection.gaiji[0x12 + player * 4 + row * 2], 2, left,
            top + row * 16, color);
    }
}

static void M_Render(void)
{
    SELECTION *const state = &m_Selection;
    const SELECTION_ASSETS *const assets = m_Selection.assets;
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
            ? (m_Selection.session->paletted[player] - 1) & 1
            : 0;
        Draw_Sprite(
            &assets->portraits[character], palette, left, 96, true,
            player != 0);
        Draw_Sprite(&assets->stats, 0, left, 304, false, false);
        for (uint8_t stat = 0; stat < 3; stat++) {
            for (int16_t star = 5; star > m_Stats[character][stat]; star--) {
                const int16_t x = left + 108 - (5 - star) * 11;
                const int16_t y = 315 + stat * 16;
                Draw_BoxFill(&m_Screen, x, y, x + 8, y + 15, 14);
            }
        }
        Draw_Sprite(&assets->extra, 0, left + 128, 304, false, false);
        Draw_Sprite(&assets->extras, character, left + 144, 316, false, false);
    }
    if (players == 1) {
        Draw_Sprite(&assets->question, 0, 416, 96, true, false);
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
    return m_Selection.kind == M_TWO_PLAYER
        ? m_Selection.input.players[m_Selection.player]
        : m_Selection.input.single;
}

static void M_BeginFlash(void)
{
    SELECTION *const state = &m_Selection;
    m_Selection.session->paletted[m_Selection.player] =
        state->selected[m_Selection.player] * 2 + 1 + m_Selection.palette;
    Palette_BeginFade(&m_Selection.flash, PALETTE_WHITE_IN, 1);
    m_Selection.flash_edge = m_Selection.clock->edges;
    state->phase = SELECTION_CONFIRM;
}

static void M_FinishFlash(void)
{
    SELECTION *const state = &m_Selection;
    const uint8_t player = m_Selection.player;
    SESSION *const session = m_Selection.session;
    if (state->confirmed[1 - player]
        && session->paletted[0] == session->paletted[1]) {
        Session_SwitchPalette(session, player, m_Selection.palette);
    }
    if (state->confirmed[1 - player]) {
        state->fade = 0;
    }
    state->confirmed[player] = state->locked[player] = true;
    m_Selection.palette++;
    state->phase = SELECTION_INPUT;
}

static bool M_UpdatePlayer(void)
{
    SELECTION *const state = &m_Selection;
    const uint8_t player = m_Selection.player;
    const uint16_t keys = M_Keys();
    if (!m_Selection.updating_player) {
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
        m_Selection.palette = 0;
        m_Selection.updating_player = true;
    }
    while (m_Selection.palette < 2) {
        const uint16_t bit =
            m_Selection.palette == 0 ? GAME_KEY_SHOT : GAME_KEY_BOMB;
        if ((keys & bit) != 0) {
            M_BeginFlash();
            return false;
        }
        m_Selection.palette++;
    }
    m_Selection.updating_player = false;
    return true;
}

void Selection_Init(void)
{
    memset(&m_Selection, 0, sizeof(m_Selection));
}

static void M_Start(
    const SELECTION_ASSETS *const assets, const TEXT_GLYPH gaiji[256],
    SESSION *const session, WAIT_CLOCK *const clock, const M_KIND kind)
{
    ASSERT(kind >= M_STORY && kind <= M_TWO_PLAYER);
    const uint8_t cycle = m_Selection.cycle;
    const bool locked[2] = { m_Selection.locked[0], m_Selection.locked[1] };
    Selection_Init();
    m_Selection.cycle = cycle;
    memcpy(m_Selection.locked, locked, sizeof(locked));
    m_Selection.assets = assets;
    m_Selection.gaiji = gaiji;
    m_Selection.session = session;
    m_Selection.clock = clock;
    m_Selection.kind = kind;
    Audio_SwitchSong(MUSIC_SELECT);
    m_Selection.available =
        session->characters_unlocked ? CHARACTER_COUNT : CHARACTER_CHIYURI;
    m_Selection.trails = 8;
    for (uint8_t i = 0; i < 2; i++) {
        const int32_t character = Session_GetCharacter(session->paletted[i]);
        m_Selection.selected[i] = character < 0 ? 0 : (uint8_t)character;
        m_Selection.locked[i] |= session->options.fix_debouncing;
    }
    if (kind == M_STORY) {
        m_Selection.selected[0] = 0;
        m_Selection.confirmed[1] = true;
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
    Wait_ResetFrame(clock);
}

static M_EVENTS M_Step(const INPUT_FRAME *const input)
{
    M_EVENTS events = {};
    SELECTION *const state = &m_Selection;
    while (true) {
        switch (state->phase) {
        case SELECTION_LOAD_WAIT:
            if (m_Selection.clock->count1 < 30) {
                return events;
            }
            if (state->kind == M_TWO_PLAYER) {
                Wait_ResetFrame(m_Selection.clock);
                state->phase = SELECTION_PLAYER_WAIT;
                return events;
            }
            state->phase = SELECTION_PLAYER_WAIT;
            break;
        case SELECTION_PLAYER_WAIT:
            if (state->kind == M_TWO_PLAYER && m_Selection.clock->count1 < 16) {
                return events;
            }
            state->phase = SELECTION_RENDER;
            break;
        case SELECTION_RENDER:
            M_Render();
            m_Selection.input = *input;
            if (state->kind != M_TWO_PLAYER) {
                m_Selection.input.single |= input->players[0];
            }
            events.sensed = true;
            m_Selection.player = state->active_player;
            state->phase = SELECTION_INPUT;
            break;
        case SELECTION_INPUT:
            if (!M_UpdatePlayer()) {
                return events;
            }
            if (state->kind == M_TWO_PLAYER && m_Selection.player == 0) {
                m_Selection.player = 1;
                break;
            }
            if ((m_Selection.input.single & GAME_KEY_CANCEL) != 0) {
                Video_AccessPage(0);
                Video_Clear();
                Video_ShowPage(0);
                Text_Clear(TEXT_WHITE);
                Audio_StopSong();
                state->phase = SELECTION_CANCELLED;
                break;
            }
            if (state->kind == M_VERSUS_CPU && state->active_player == 0
                && state->confirmed[0] && state->fade > 12) {
                state->active_player = 1;
                state->locked[1] |= state->session->options.fix_debouncing;
                state->fade = 0;
                state->phase = SELECTION_RENDER;
                break;
            }
            if (state->confirmed[0] && state->confirmed[1]) {
                Text_Clear(TEXT_WHITE);
                if (state->fade >= 16) {
                    Palette_SetTone(200 - state->fade * 6);
                }
                if (state->fade > 32) {
                    state->phase = SELECTION_COMPLETE;
                    break;
                }
            }
            state->phase = SELECTION_FLIP;
            break;
        case SELECTION_CONFIRM:
            if (m_Selection.flash_edge == m_Selection.clock->edges) {
                return events;
            }
            m_Selection.flash_edge = m_Selection.clock->edges;
            if (!Palette_FadeVSync(&m_Selection.flash)) {
                return events;
            }
            M_FinishFlash();
            break;
        case SELECTION_FLIP:
            if (m_Selection.clock->count1 < 3) {
                return events;
            }
            if (m_Selection.clock->count1 > 4 && state->trails > 1) {
                state->trails--;
            }
            Wait_ResetFrame(m_Selection.clock);
            Video_AccessPage(m_Selection.shown);
            m_Selection.shown ^= 1;
            Video_ShowPage(m_Selection.shown);
            Draw_BoxFill(&m_Screen, 0, 0, VIDEO_WIDTH - 1, VIDEO_HEIGHT - 1, 0);
            state->fade++;
            Session_AdvanceSeed(m_Selection.session);
            state->phase = SELECTION_RENDER;
            break;
        case SELECTION_COMPLETE:
            events.complete = true;
            return events;
        case SELECTION_CANCELLED:
            events.cancelled = true;
            return events;
        }
    }
}

static void M_Update(void)
{
    const bool interface_input = m_Selection.kind != M_TWO_PLAYER;
    const M_EVENTS events = M_Step(g_Input);
    if (events.complete) {
        Scene_Request(SCENE_STAGE_INTRO);
        return;
    }
    if (events.sensed) {
        Input_Keep(g_Input, interface_input);
    }
    if (events.cancelled) {
        Session_CancelVersus(&g_Program.run.session);
        Scene_Request(SCENE_TITLE);
    }
}

static RESULT M_Begin(const SCENE from)
{
    SESSION *const session = &g_Program.run.session;
    Program_Enter(from);
    M_Start(
        &g_Assets->selection, g_Assets->title.gaiji, session,
        &g_Program.run.clock,
        session->mode == SESSION_STORY //
            ? M_STORY
            : session->mode == SESSION_TWO_PLAYER //
                ? M_TWO_PLAYER
                : M_VERSUS_CPU);
    return OK;
}

const SCENE_STRATEGY g_SceneSelection = {
    .begin = M_Begin,
    .update = M_Update,
};
