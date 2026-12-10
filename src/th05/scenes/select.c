#include "th05/scenes/select.h"

#include "th05/assets/state.h"
#include "th05/audio.h"
#include "th05/display/draw.h"
#include "th05/display/fade.h"
#include "th05/display/video.h"
#include "th05/high_scores.h"
#include "th05/input.h"
#include "th05/session.h"
#include "th05/wait.h"

#include "core/base/assert.h"
#include "pc98/zun/palette.h"

#include <string.h>

// Places the four pictures in a two by two grid: a move across toggles
// bit 0 of the character, a move up or down bit 1.

#define M_PICTURE_WIDTH 224
#define M_PICTURE_HEIGHT 160
#define M_RAISE 8
#define M_CLEARED_LEFT (M_PICTURE_WIDTH - 64)
#define M_CLEARED_TOP (M_PICTURE_HEIGHT - 16)

typedef enum {
    SELECT_FADE,
    SELECT_POLL,
    SELECT_DELAY,
    SELECT_SYNC_FIRST,
    SELECT_SYNC_SECOND,
    SELECT_LEAVE,
    SELECT_COMPLETE,
} SELECT_PHASE;

typedef struct {
    int16_t left;
    int16_t top;
} POINT;

typedef struct {
    bool complete;
    bool cancelled;
    CHARACTER character;
} SELECT_EVENTS;

static const CLIP m_Screen = {
    .left = 0,
    .top = 0,
    .right = VIDEO_WIDTH - 1,
    .bottom = VIDEO_HEIGHT - 1,
};

static const POINT m_Pictures[CHARACTER_COUNT] = {
    [CHARACTER_REIMU] = { .left = 16, .top = 48 },
    [CHARACTER_MARISA] = { .left = 272, .top = 48 },
    [CHARACTER_MIMA] = { .left = 160, .top = 224 },
    [CHARACTER_YUUKA] = { .left = 400, .top = 224 },
};

static struct {
    const SELECT_ASSETS *assets;
    FADE fade;
    WAIT wait;
    SELECT_PHASE phase;
    CHARACTER character;
    uint8_t rank;
    bool cleared[CHARACTER_COUNT];
    bool selectable[CHARACTER_COUNT];
    uint16_t keys;
    uint8_t previous;
    // The moves of this poll still to draw: bit 0 across, bit 1 vertical.
    uint8_t moves;
    bool cancelled;
} m_Select;

// Copies a rectangle back from the background in whole 16-dot words, as
// bgimage_put_rect_16 does.
static void M_Restore(
    const int16_t left, const int16_t top, const int16_t width,
    const int16_t height)
{
    const int16_t first = left & ~15;
    const int16_t offset = left & 15;
    const int16_t words = (offset + width) / 16 + (offset != 0 ? 1 : 0);
    const uint8_t *const pixels = m_Select.assets->background.pixels;
    for (int16_t y = top; y < top + height; y++) {
        for (int16_t x = first; x < first + words * 16; x++) {
            const uint32_t index = y * VIDEO_WIDTH + x;
            Video_WritePixel(index, 0, pixels[index]);
        }
    }
}

static void M_Darken(const POINT *const at)
{
    for (int16_t y = 0; y < M_PICTURE_HEIGHT; y++) {
        for (int16_t x = y & 1; x < M_PICTURE_WIDTH; x += 2) {
            Draw_Pixel(at->left + x, at->top + y, 1);
        }
    }
}

// Draws a character's picture raised with its shadow, or flat and
// darkened over the background.
static void M_Put(const CHARACTER character, const bool darkened)
{
    const SELECT_ASSETS *const assets = m_Select.assets;
    const POINT *const at = &m_Pictures[character];
    const SPRITE_BANK *const picture = m_Select.selectable[character]
        ? &assets->portraits[character]
        : &assets->locked;
    const int16_t raise = darkened ? 0 : M_RAISE;
    const int16_t left = at->left - raise;
    const int16_t top = at->top - raise;
    if (darkened) {
        M_Restore(left - M_RAISE, top - M_RAISE, M_PICTURE_WIDTH, M_RAISE);
        M_Restore(left - M_RAISE, top, M_RAISE, M_PICTURE_HEIGHT);
    }
    Draw_OpaqueSprite(picture, 0, left, top);
    if (!darkened) {
        const int16_t right = at->left + M_PICTURE_WIDTH - 1;
        const int16_t bottom = at->top + M_PICTURE_HEIGHT - 1;
        Draw_BoxFill(&m_Screen, right - 7, at->top, right, bottom - 8, 1);
        Draw_BoxFill(&m_Screen, at->left, bottom - 7, right, bottom, 1);
    }
    if (m_Select.cleared[character]) {
        Draw_Sprite(
            &assets->cleared, 0, left + M_CLEARED_LEFT, top + M_CLEARED_TOP);
    }
    if (darkened) {
        M_Darken(at);
    }
}

static void M_Leave(const bool cancelled)
{
    m_Select.cancelled = cancelled;
    m_Select.phase = SELECT_LEAVE;
    Fade_Begin(&m_Select.fade, PALETTE_FADE_TO_BLACK, 1);
}

static void M_Actions(void)
{
    const uint16_t keys = m_Select.keys;
    if ((keys & (GAME_KEY_OK | GAME_KEY_SHOT)) != 0
        && m_Select.selectable[m_Select.character]) {
        Audio_ForceEffect(AUDIO_EFFECT_ITEM);
        Session_ChooseSelection(m_Select.character);
        M_Leave(false);
        return;
    }
    if ((keys & GAME_KEY_CANCEL) != 0) {
        M_Leave(true);
        return;
    }
    m_Select.previous = (uint8_t)keys;
    m_Select.phase = SELECT_DELAY;
    Wait_Delay(&m_Select.wait, 1);
}

// Draws the next move of this poll on the hidden page and syncs the pages,
// then takes the poll's actions once no move is left.
static void M_NextMove(void)
{
    if (m_Select.moves == 0) {
        M_Actions();
        return;
    }
    const uint8_t move = (m_Select.moves & 1) != 0 ? 1 : 2;
    m_Select.moves &= (uint8_t)~move;
    Audio_ForceEffect(AUDIO_EFFECT_SHOT);
    Video_AccessPage(1);
    M_Put(m_Select.character, true);
    m_Select.character = (CHARACTER)(m_Select.character ^ move);
    M_Put(m_Select.character, false);
    m_Select.phase = SELECT_SYNC_FIRST;
    Wait_Delay(&m_Select.wait, 1);
}

static void M_Poll(const INPUT_SAMPLE *const sample)
{
    Input_KeepSample(sample);
    m_Select.keys = g_Input->actions;
    if (m_Select.previous != 0) {
        if (m_Select.keys == 0) {
            m_Select.previous = 0;
        }
        m_Select.phase = SELECT_DELAY;
        Wait_Delay(&m_Select.wait, 1);
        return;
    }
    const uint16_t keys = m_Select.keys;
    const bool across = (keys & (GAME_KEY_LEFT | GAME_KEY_RIGHT)) != 0;
    const bool vertical = (keys & (GAME_KEY_UP | GAME_KEY_DOWN)) != 0;
    m_Select.moves = (uint8_t)((across ? 1 : 0) | (vertical ? 2 : 0));
    M_NextMove();
}

// Borrows assets until End and copies the clear flags. Requires
// Session_PrepareSelection, which sets Extra, and in Extra a playable
// character. Normal starts on Reimu with every character selectable;
// Extra on the first playable one, showing the others locked.
// Starts with a closed input gate as th04's selection does.
static void M_Begin(
    const SELECT_ASSETS *const assets, const HIGH_SCORES *const scores)
{
    const SESSION *const session = g_Session;
    const bool extra = session->stage == STAGE_EXTRA;
    ASSERT(m_Select.assets == nullptr);
    ASSERT(session->stage == STAGE_ONE || extra);
    ASSERT(session->options.rank >= 0 && session->options.rank < 4);
    memset(&m_Select, 0, sizeof(m_Select));
    m_Select.assets = assets;
    m_Select.previous = 9;
    m_Select.rank = extra ? 4 : (uint8_t)session->options.rank;
    m_Select.character = CHARACTER_COUNT;
    for (CHARACTER character = CHARACTER_REIMU; character < CHARACTER_COUNT;
         character++) {
        const bool selectable = !extra || scores->extra_playable[character];
        m_Select.selectable[character] = selectable;
        m_Select.cleared[character] = scores->cleared[character][m_Select.rank];
        if (selectable && m_Select.character == CHARACTER_COUNT) {
            m_Select.character = character;
        }
    }
    ASSERT(m_Select.character != CHARACTER_COUNT);
    Palette_SetTone(0);
    Video_AccessPage(1);
    Palette_Import(assets->background.palette);
    Palette_Show();
    Draw_Picture(&assets->background, 0, 0);
    Video_CopyPage(0);
    Video_AccessPage(1);
    Video_ShowPage(0);
    for (CHARACTER character = CHARACTER_REIMU; character < CHARACTER_COUNT;
         character++) {
        M_Put(character, character != m_Select.character);
    }
    Video_CopyPage(0);
    m_Select.phase = SELECT_FADE;
    Fade_Begin(&m_Select.fade, PALETTE_FADE_FROM_BLACK, 1);
}

// Drains ready work through the next original wait or completion. Samples
// only at input requests and keeps the raw mask across page syncs.
// Publishes the character before the final fade without replacing OP.
static SELECT_EVENTS M_Update(const INPUT_SAMPLE *const sample)
{
    ASSERT(m_Select.assets != nullptr);
    while (true) {
        switch (m_Select.phase) {
        case SELECT_FADE:
        case SELECT_LEAVE:
            if (!Fade_Update(&m_Select.fade)) {
                goto waiting;
            }
            m_Select.phase =
                m_Select.phase == SELECT_LEAVE ? SELECT_COMPLETE : SELECT_POLL;
            break;
        case SELECT_POLL:
            M_Poll(sample);
            break;
        case SELECT_DELAY:
            if (!Wait_Ready(&m_Select.wait)) {
                goto waiting;
            }
            m_Select.phase = SELECT_POLL;
            break;
        case SELECT_SYNC_FIRST:
            if (!Wait_Ready(&m_Select.wait)) {
                goto waiting;
            }
            Video_ShowPage(1);
            Video_CopyPage(0);
            Wait_Delay(&m_Select.wait, 1);
            m_Select.phase = SELECT_SYNC_SECOND;
            break;
        case SELECT_SYNC_SECOND:
            if (!Wait_Ready(&m_Select.wait)) {
                goto waiting;
            }
            Video_ShowPage(0);
            M_NextMove();
            break;
        case SELECT_COMPLETE:
            goto waiting;
        }
    }
waiting:
    return (SELECT_EVENTS) {
        .complete = m_Select.phase == SELECT_COMPLETE,
        .cancelled = m_Select.cancelled,
        .character = m_Select.character,
    };
}

static void M_End(void)
{
    memset(&m_Select, 0, sizeof(m_Select));
}

static void M_SceneUpdate(void)
{
    const SELECT_EVENTS result = M_Update(g_InputSample);
    if (!result.complete) {
        return;
    }
    if (result.cancelled) {
        Scene_Notify(SCENE_EVENT_DONE);
        return;
    }
    if (g_Session->stage == STAGE_EXTRA) {
        Session_BeginExtra(result.character);
    } else {
        Session_BeginNormal(result.character);
    }
    Scene_Notify(SCENE_EVENT_START);
}

static RESULT M_SceneBegin(const SCENE from)
{
    M_Begin(&g_Assets->selection, g_HighScores);
    M_SceneUpdate();
    return OK;
}

static void M_SceneEnd(const SCENE next)
{
    M_End();
}

const SCENE_STRATEGY g_SceneSelect = {
    .begin = M_SceneBegin,
    .update = M_SceneUpdate,
    .end = M_SceneEnd,
};
