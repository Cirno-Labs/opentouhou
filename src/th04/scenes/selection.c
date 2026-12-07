#include "th04/scenes/selection.h"

#include "th04/assets/loaders/pictures.h"
#include "th04/assets/state.h"
#include "th04/audio.h"
#include "th04/display/draw.h"
#include "th04/display/fade.h"
#include "th04/display/video.h"
#include "th04/high_scores.h"
#include "th04/input.h"
#include "th04/session.h"
#include "th04/wait.h"

#include "core/base/assert.h"
#include "pc98/zun/palette.h"

#include <string.h>

typedef enum {
    SELECTION_CHARACTER_FADE,
    SELECTION_SHOT_FADE,
    SELECTION_POLL,
    SELECTION_DELAY,
    SELECTION_SYNC_FIRST,
    SELECTION_SYNC_SECOND,
    SELECTION_LEAVE,
    SELECTION_COMPLETE,
} SELECTION_PHASE;

static const CLIP m_Screen = {
    .left = 0,
    .top = 0,
    .right = VIDEO_WIDTH - 1,
    .bottom = VIDEO_HEIGHT - 1,
};

typedef struct {
    bool complete;
    bool cancelled;
    CHARACTER character;
    SHOT_TYPE shot;
} SELECTION_EVENTS;

static struct {
    const SELECTION_ASSETS *assets;
    const SPRITE_BANK *portraits;
    FADE fade;
    WAIT wait;
    SELECTION_PHASE phase;
    CHARACTER character;
    SHOT_TYPE shot;
    uint8_t snapshots[2][4000];
    uint8_t cleared[2][5];
    bool selectable[2][2];
    uint16_t keys;
    uint8_t previous;
    bool shot_page;
    bool cancelled;
} m_Selection;

static int16_t M_PortraitLeft(const CHARACTER character)
{
    return character == CHARACTER_REIMU ? 48 : 336;
}

static void M_Text(
    const FONTS_TEXT *const text, const int16_t left, const int16_t top,
    const uint8_t color, const uint8_t effect)
{
    Draw_Text(
        text->glyphs, text->count, left, top, color, effect, 16,
        g_Session->options.fix_bold_text);
}

static void M_Snapshot(const CHARACTER character, const bool restore)
{
    const int16_t left = M_PortraitLeft(character) - 8;
    size_t at = 0;
    for (int16_t y = 44; y < 296; y++) {
        const int16_t width = y < 52 ? 256 : 8;
        for (int16_t x = 0; x < width; x++) {
            const uint32_t index = y * VIDEO_WIDTH + left + x;
            if (restore) {
                Video_WritePixel(
                    index, 0, m_Selection.snapshots[character][at]);
            } else {
                m_Selection.snapshots[character][at] =
                    g_Video->pages[g_Video->drawing_page][index];
            }
            at++;
        }
    }
    ASSERT(at == sizeof(m_Selection.snapshots[character]));
}

static void M_Shadow(const int16_t left, const int16_t top)
{
    Draw_BoxFill(&m_Screen, left + 256, top + 8, left + 263, top + 243, 1);
    Draw_BoxFill(&m_Screen, left + 8, top + 244, left + 263, top + 251, 1);
}

static void M_CharacterTitles(void)
{
    for (int i = 0; i < 2; i++) {
        const CHARACTER character =
            i == 0 ? m_Selection.character : 1 - m_Selection.character;
        const uint8_t color = i == 0 ? 15 : 3;
        for (int line = 0; line < 2; line++) {
            M_Text(
                &m_Selection.assets->character_titles[character][line],
                M_PortraitLeft(character) + 40, 320 + line * 32, color, 2);
        }
    }
}

static void M_CharacterPicture(void)
{
    const CHARACTER character = m_Selection.character;
    const CHARACTER other = 1 - character;
    const int16_t left = M_PortraitLeft(character) - 8;
    const int16_t other_left = M_PortraitLeft(other);
    Draw_OpaqueSprite(m_Selection.portraits, character, left, 44);
    M_Snapshot(other, true);
    Draw_OpaqueSprite(m_Selection.portraits, other, other_left, 52);
    for (int16_t y = 0; y < 244; y++) {
        for (int16_t x = y & 1; x < 256; x += 2) {
            Draw_Pixel(other_left + x, 52 + y, 1);
        }
    }
    M_Shadow(left, 44);
    M_CharacterTitles();
}

static void M_ShotTitles(void)
{
    const int rank =
        g_Session->stage == STAGE_EXTRA ? 4 : g_Session->options.rank;
    for (int i = 0; i < 2; i++) {
        const SHOT_TYPE shot = i == 0 ? m_Selection.shot : 1 - m_Selection.shot;
        const int16_t top = 316 + shot * 24;
        if ((m_Selection.cleared[m_Selection.character][rank] & (1u << shot))
            != 0) {
            M_Text(&m_Selection.assets->cleared, 312, top, 15, 0);
        }
        M_Text(
            &m_Selection.assets->shot_titles[m_Selection.character][shot], 328,
            top, i == 0 ? 15 : 3, 2);
    }
}

static void M_CharacterBegin(void)
{
    m_Selection.shot_page = false;
    Palette_SetTone(0);
    Video_AccessPage(1);
    Video_ShowPage(0);
    Palette_Import(m_Selection.assets->background.palette);
    Palette_Show();
    Draw_Picture(&m_Selection.assets->background, 0, 0, UINT16_MAX);
    M_Snapshot(CHARACTER_REIMU, false);
    M_Snapshot(CHARACTER_MARISA, false);
    for (CHARACTER character = CHARACTER_REIMU; character < CHARACTER_COUNT;
         character++) {
        const int16_t left = M_PortraitLeft(character) + 32;
        Draw_RoundBoxFill(&m_Screen, left + 8, 320, left + 200, 384, 8, 1);
        Draw_RoundBoxFill(&m_Screen, left, 312, left + 192, 376, 8, 2);
    }
    M_CharacterPicture();
    Video_CopyPage(0);
    m_Selection.phase = SELECTION_CHARACTER_FADE;
    Fade_Begin(&m_Selection.fade, PALETTE_FADE_FROM_BLACK, 1);
}

static void M_ShotBegin(void)
{
    m_Selection.shot_page = true;
    Video_AccessPage(1);
    Palette_SetTone(200);
    Draw_Picture(&m_Selection.assets->background, 0, 0, UINT16_MAX);
    Draw_OpaqueSprite(m_Selection.portraits, m_Selection.character, 184, 44);
    M_Shadow(184, 44);
    for (int i = 0; i < 2; i++) {
        const int16_t top = 320 + i * 24;
        Draw_RoundBoxFill(&m_Screen, 328, top, 519, top + 23, 8, 1);
    }
    Draw_RoundBoxFill(&m_Screen, 136, 320, 327, 343, 8, 1);
    for (int i = 0; i < 2; i++) {
        const int16_t top = 312 + i * 24;
        Draw_RoundBoxFill(&m_Screen, 320, top, 512, top + 23, 8, 2);
    }
    Draw_RoundBoxFill(&m_Screen, 128, 312, 319, 335, 8, 2);
    M_Text(&m_Selection.assets->choose, 152, 316, 3, 2);
    M_ShotTitles();
    Video_CopyPage(0);
    m_Selection.phase = SELECTION_SHOT_FADE;
    Fade_Begin(&m_Selection.fade, PALETTE_FADE_FROM_WHITE, 1);
}

static void M_Leave(const bool cancelled)
{
    m_Selection.cancelled = cancelled;
    m_Selection.phase = SELECTION_LEAVE;
    Fade_Begin(&m_Selection.fade, PALETTE_FADE_TO_BLACK, 1);
}

static void M_Actions(void)
{
    if ((m_Selection.keys & (GAME_KEY_OK | GAME_KEY_SHOT)) != 0) {
        Audio_ForceEffect(AUDIO_EFFECT_ITEM);
        if (m_Selection.shot_page) {
            Session_ChooseSelection(m_Selection.character, m_Selection.shot);
            M_Leave(false);
        } else {
            m_Selection.shot =
                m_Selection.selectable[m_Selection.character][SHOT_A] //
                ? SHOT_A
                : SHOT_B;
            M_ShotBegin();
        }
        return;
    }
    if ((m_Selection.keys & GAME_KEY_CANCEL) != 0) {
        if (m_Selection.shot_page) {
            M_CharacterBegin();
        } else {
            M_Leave(true);
        }
        return;
    }
    m_Selection.previous = (uint8_t)m_Selection.keys;
    m_Selection.phase = SELECTION_DELAY;
    Wait_Delay(&m_Selection.wait, 1);
}

static void M_Poll(const INPUT_SAMPLE *const sample)
{
    Input_KeepSample(sample);
    m_Selection.keys = g_Input->actions;
    if (m_Selection.previous != 0) {
        if (m_Selection.keys == 0) {
            m_Selection.previous = 0;
        }
        m_Selection.phase = SELECTION_DELAY;
        Wait_Delay(&m_Selection.wait, 1);
        return;
    }
    const uint16_t direction = m_Selection.shot_page
        ? GAME_KEY_UP | GAME_KEY_DOWN
        : GAME_KEY_LEFT | GAME_KEY_RIGHT;
    if ((m_Selection.keys & direction) == 0) {
        M_Actions();
        return;
    }
    if (m_Selection.shot_page) {
        const SHOT_TYPE shot = 1 - m_Selection.shot;
        if (m_Selection.selectable[m_Selection.character][shot]) {
            m_Selection.shot = shot;
        }
        Video_AccessPage(1);
        M_ShotTitles();
    } else {
        Audio_ForceEffect(AUDIO_EFFECT_SHOT);
        const CHARACTER character = 1 - m_Selection.character;
        if (m_Selection.selectable[character][SHOT_A]
            || m_Selection.selectable[character][SHOT_B]) {
            m_Selection.character = character;
        }
        Video_AccessPage(1);
        M_CharacterPicture();
    }
    m_Selection.phase = SELECTION_SYNC_FIRST;
    Wait_Delay(&m_Selection.wait, 1);
}

// Borrows assets and SL portraits until End. Copies
// clear flags. Requires Session_PrepareSelection and two 256 by 244 COLORS
// portraits. Derives Extra from the prepared stage.
// Starts with a closed input gate, matching enabled original sound effects.
// With effects off, the original uses an uninitialized stack byte; this
// deterministic replacement requires release before the first action.
static void M_Begin(
    const SELECTION_ASSETS *const assets, const SPRITE_BANK *const portraits,
    const uint8_t cleared[2][5])
{
    const SESSION *const session = g_Session;
    ASSERT(m_Selection.assets == nullptr);
    ASSERT(session->program == PROGRAM_OPENING);
    ASSERT(session->stage == STAGE_ONE || session->stage == STAGE_EXTRA);
    ASSERT(session->options.rank >= 0 && session->options.rank < 4);
    ASSERT(portraits->width == 256 && portraits->height == 244);
    ASSERT(portraits->count >= 2 && portraits->layout == CDG_COLORS);
    memset(&m_Selection, 0, sizeof(m_Selection));
    m_Selection.assets = assets;
    m_Selection.portraits = portraits;
    m_Selection.previous = 9;
    memcpy(m_Selection.cleared, cleared, sizeof(m_Selection.cleared));
    for (size_t character = 0; character < 2; character++) {
        for (size_t shot = 0; shot < 2; shot++) {
            bool selectable = session->stage != STAGE_EXTRA;
            for (size_t rank = 1; rank < 4; rank++) {
                selectable |= (cleared[character][rank] & (1u << shot)) != 0;
            }
            m_Selection.selectable[character][shot] = selectable;
        }
    }
    m_Selection.character = m_Selection.selectable[CHARACTER_REIMU][SHOT_A]
            || m_Selection.selectable[CHARACTER_REIMU][SHOT_B]
        ? CHARACTER_REIMU
        : CHARACTER_MARISA;
    M_CharacterBegin();
}

// Drains ready work through the next original wait or completion. Samples
// only at input requests and preserves the raw mask across page swaps.
// Publishes the loadout before the final fade without replacing OP.
static SELECTION_EVENTS M_Update(const INPUT_SAMPLE *const sample)
{
    ASSERT(m_Selection.assets != nullptr);
    while (true) {
        switch (m_Selection.phase) {
        case SELECTION_CHARACTER_FADE:
        case SELECTION_SHOT_FADE:
        case SELECTION_LEAVE:
            if (!Fade_Update(&m_Selection.fade)) {
                goto waiting;
            }
            m_Selection.phase = m_Selection.phase == SELECTION_LEAVE
                ? SELECTION_COMPLETE
                : SELECTION_POLL;
            break;
        case SELECTION_POLL:
            M_Poll(sample);
            break;
        case SELECTION_DELAY:
            if (!Wait_Ready(&m_Selection.wait)) {
                goto waiting;
            }
            m_Selection.phase = SELECTION_POLL;
            break;
        case SELECTION_SYNC_FIRST:
            if (!Wait_Ready(&m_Selection.wait)) {
                goto waiting;
            }
            Video_ShowPage(1);
            Video_CopyPage(0);
            Wait_Delay(&m_Selection.wait, 1);
            m_Selection.phase = SELECTION_SYNC_SECOND;
            break;
        case SELECTION_SYNC_SECOND:
            if (!Wait_Ready(&m_Selection.wait)) {
                goto waiting;
            }
            Video_ShowPage(0);
            if (m_Selection.shot_page) {
                Audio_ForceEffect(AUDIO_EFFECT_SHOT);
            }
            M_Actions();
            break;
        case SELECTION_COMPLETE:
            goto waiting;
        }
    }
waiting:
    return (SELECTION_EVENTS) {
        .complete = m_Selection.phase == SELECTION_COMPLETE,
        .cancelled = m_Selection.cancelled,
        .character = m_Selection.character,
        .shot = m_Selection.shot,
    };
}

static void M_End(void)
{
    memset(&m_Selection, 0, sizeof(m_Selection));
}

static void M_SceneUpdate(void)
{
    const SELECTION_EVENTS result = M_Update(g_InputSample);
    if (result.complete) {
        Scene_Notify(result.cancelled ? SCENE_EVENT_DONE : SCENE_EVENT_START);
    }
}

static RESULT M_SceneBegin(const SCENE from)
{
    M_Begin(
        &g_Assets->selection, &g_Assets->opening.menu.picture,
        g_HighScores->cleared);
    M_SceneUpdate();
    return OK;
}

static void M_SceneEnd(const SCENE next)
{
    M_End();
}

const SCENE_STRATEGY g_SceneSelection = {
    .begin = M_SceneBegin,
    .update = M_SceneUpdate,
    .end = M_SceneEnd,
};
