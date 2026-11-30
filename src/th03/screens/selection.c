#include "th03/screens/selection.h"

#include "th03/audio.h"
#include "th03/display/draw.h"
#include "th03/display/palette.h"
#include "th03/display/text.h"
#include "th03/display/video.h"

#include "core/base/assert.h"

#include <string.h>

typedef struct {
    SELECTION_VIEW view;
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
    const int16_t cycle = m_Selection.view.cycle;
    M_Curve(
        (uint8_t)(cycle - offset * 2), (uint8_t)(cycle * 2 - offset * 4), 220,
        256 + triangle, 512 + triangle * 2, color);
    M_Curve(
        (uint8_t)(-cycle + offset * 2), (uint8_t)((cycle - offset * 2) / 2),
        120, 256 + triangle * 2, 256 + triangle, color);
}

static void M_Cursor(const uint8_t player)
{
    const SELECTION_VIEW *const view = &m_Selection.view;
    const int16_t left = 240 + player * 128;
    const int16_t top = 128 + view->selected[player] * 20;
    const uint8_t color = view->confirmed[player] ? 15 : player == 0 ? 8 : 10;
    for (uint8_t row = 0; row < 2; row++) {
        Draw_Text(
            &m_Selection.gaiji[0x12 + player * 4 + row * 2], 2, left,
            top + row * 16, color);
    }
}

static void M_Render(void)
{
    SELECTION_VIEW *const view = &m_Selection.view;
    const SELECTION_ASSETS *const assets = m_Selection.assets;
    const int16_t triangle =
        view->cycle < 128 ? view->cycle : 256 - view->cycle;
    M_CurvePair(0, triangle, 6);
    const uint8_t half = (view->trails + 1) / 2;
    for (uint8_t i = 1; i <= view->trails; i++) {
        M_CurvePair(i, triangle, i <= half ? 5 : 1);
    }
    view->cycle = (uint8_t)(view->cycle + 2u);
    const uint8_t players = view->kind == SELECTION_STORY ? 1 : 2;
    for (uint8_t player = 0; player < players; player++) {
        const int16_t left = player == 0 ? 32 : 416;
        const uint8_t character = view->selected[player];
        const uint8_t palette = view->confirmed[player]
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
    for (uint8_t i = 0; i < view->available; i++) {
        Draw_Pattern(&assets->names, i * 2, 256, 136 + i * 20);
        Draw_Pattern(&assets->names, i * 2 + 1, 320, 136 + i * 20);
    }
    M_Cursor(0);
    if (view->kind == SELECTION_TWO_PLAYER
        || (view->kind == SELECTION_VERSUS_CPU && view->confirmed[0])) {
        M_Cursor(1);
    }
}

static uint16_t M_Keys(void)
{
    return m_Selection.view.kind == SELECTION_TWO_PLAYER
        ? m_Selection.input.players[m_Selection.player]
        : m_Selection.input.single;
}

static void M_BeginFlash(void)
{
    SELECTION_VIEW *const view = &m_Selection.view;
    m_Selection.session->paletted[m_Selection.player] =
        view->selected[m_Selection.player] * 2 + 1 + m_Selection.palette;
    Palette_BeginFade(&m_Selection.flash, PALETTE_WHITE_IN, 1);
    m_Selection.flash_edge = m_Selection.clock->edges;
    view->phase = SELECTION_CONFIRM;
}

static void M_FinishFlash(void)
{
    SELECTION_VIEW *const view = &m_Selection.view;
    const uint8_t player = m_Selection.player;
    SESSION *const session = m_Selection.session;
    if (view->confirmed[1 - player]
        && session->paletted[0] == session->paletted[1]) {
        session->paletted[player] += m_Selection.palette == 0 ? 1 : -1;
    }
    if (view->confirmed[1 - player]) {
        view->fade = 0;
    }
    view->confirmed[player] = view->locked[player] = true;
    m_Selection.palette++;
    view->phase = SELECTION_INPUT;
}

static bool M_UpdatePlayer(void)
{
    SELECTION_VIEW *const view = &m_Selection.view;
    const uint8_t player = m_Selection.player;
    const uint16_t keys = M_Keys();
    if (!m_Selection.updating_player) {
        if (view->confirmed[player]) {
            return true;
        }
        if (view->locked[player]) {
            if (keys == 0) {
                view->locked[player] = false;
            }
            return true;
        }
        if ((keys & GAME_KEY_UP) != 0) {
            view->selected[player] = view->selected[player] == 0
                ? view->available - 1
                : view->selected[player] - 1;
            view->locked[player] = true;
        }
        if ((keys & GAME_KEY_DOWN) != 0) {
            view->selected[player] =
                view->selected[player] + 1 >= view->available
                ? 0
                : view->selected[player] + 1;
            view->locked[player] = true;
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

void Selection_Begin(
    const SELECTION_ASSETS *const assets, const TEXT_GLYPH gaiji[256],
    SESSION *const session, WAIT_CLOCK *const clock, const SELECTION_KIND kind)
{
    ASSERT(kind >= SELECTION_STORY && kind <= SELECTION_TWO_PLAYER);
    const uint8_t cycle = m_Selection.view.cycle;
    const bool locked[2] = { m_Selection.view.locked[0],
                             m_Selection.view.locked[1] };
    Selection_Init();
    m_Selection.view.cycle = cycle;
    memcpy(m_Selection.view.locked, locked, sizeof(locked));
    m_Selection.assets = assets;
    m_Selection.gaiji = gaiji;
    m_Selection.session = session;
    m_Selection.clock = clock;
    m_Selection.view.kind = kind;
    Audio_SwitchSong(MUSIC_SELECT);
    m_Selection.view.available = session->characters_unlocked ? 9 : 7;
    m_Selection.view.trails = 8;
    for (uint8_t i = 0; i < 2; i++) {
        const int32_t character = Session_Character(session->paletted[i]);
        m_Selection.view.selected[i] = character < 0 ? 0 : (uint8_t)character;
    }
    if (kind == SELECTION_STORY) {
        m_Selection.view.selected[0] = 0;
        m_Selection.view.confirmed[1] = true;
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

SELECTION_VIEW Selection_GetView(void)
{
    return m_Selection.view;
}

SELECTION_EVENTS Selection_Update(const INPUT_FRAME *const input)
{
    SELECTION_EVENTS events = {};
    SELECTION_VIEW *const view = &m_Selection.view;
    while (true) {
        switch (view->phase) {
        case SELECTION_LOAD_WAIT:
            if (m_Selection.clock->count1 < 30) {
                return events;
            }
            if (view->kind == SELECTION_TWO_PLAYER) {
                Wait_ResetFrame(m_Selection.clock);
                view->phase = SELECTION_PLAYER_WAIT;
                return events;
            }
            view->phase = SELECTION_PLAYER_WAIT;
            break;
        case SELECTION_PLAYER_WAIT:
            if (view->kind == SELECTION_TWO_PLAYER
                && m_Selection.clock->count1 < 16) {
                return events;
            }
            view->phase = SELECTION_RENDER;
            break;
        case SELECTION_RENDER:
            M_Render();
            m_Selection.input = *input;
            if (view->kind != SELECTION_TWO_PLAYER) {
                m_Selection.input.single |= input->players[0];
            }
            events.sensed = true;
            m_Selection.player = view->active_player;
            view->phase = SELECTION_INPUT;
            break;
        case SELECTION_INPUT:
            if (!M_UpdatePlayer()) {
                return events;
            }
            if (view->kind == SELECTION_TWO_PLAYER && m_Selection.player == 0) {
                m_Selection.player = 1;
                break;
            }
            if ((m_Selection.input.single & GAME_KEY_CANCEL) != 0) {
                Video_AccessPage(0);
                Video_Clear();
                Video_ShowPage(0);
                Text_Clear(TEXT_WHITE);
                Audio_StopSong();
                view->phase = SELECTION_CANCELLED;
                break;
            }
            if (view->kind == SELECTION_VERSUS_CPU && view->active_player == 0
                && view->confirmed[0] && view->fade > 12) {
                view->active_player = 1;
                view->fade = 0;
                view->phase = SELECTION_RENDER;
                break;
            }
            if (view->confirmed[0] && view->confirmed[1]) {
                Text_Clear(TEXT_WHITE);
                if (view->fade >= 16) {
                    Palette_SetTone(200 - view->fade * 6);
                }
                if (view->fade > 32) {
                    view->phase = SELECTION_COMPLETE;
                    break;
                }
            }
            view->phase = SELECTION_FLIP;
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
            if (m_Selection.clock->count1 > 4 && view->trails > 1) {
                view->trails--;
            }
            Wait_ResetFrame(m_Selection.clock);
            Video_AccessPage(m_Selection.shown);
            m_Selection.shown ^= 1;
            Video_ShowPage(m_Selection.shown);
            Draw_BoxFill(&m_Screen, 0, 0, VIDEO_WIDTH - 1, VIDEO_HEIGHT - 1, 0);
            view->fade++;
            m_Selection.session->seed++;
            view->phase = SELECTION_RENDER;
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
