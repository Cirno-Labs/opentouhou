#include "th05/scenes/high_scores.h"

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
#include "pc98/zun/bfnt.h"
#include "pc98/zun/palette.h"
#include "pc98/zun/pi.h"

#include <string.h>

// The lists of Reimu and Marisa side by side, Mima's and Yuuka's below,
// for one rank at a time; left and right switch the rank, any other key
// leaves. Each place draws its name, score and stage in gaiji and SCNUM
// digits; the rank's HI_M label sits in the bottom right corner.

#define M_NAME_LEFT 8
#define M_COLUMN_WIDTH 320
#define M_SCORE_LEFT 150
#define M_STAGE_LEFT 286
#define M_TABLE_TOP 88
#define M_TABLE2_TOP 224
#define M_RANK_LEFT 496
#define M_RANK_TOP 376
// The original's sprite numbers: SCNUM's ten digits, its ten unused
// patterns, then HI_M's labels.
#define M_LABELS 20

typedef enum {
    SCORES_START,
    SCORES_ENTRY_OUT,
    SCORES_ENTRY_IN,
    SCORES_POLL,
    SCORES_LEFT_IN,
    SCORES_RIGHT_IN,
    SCORES_EXIT_OUT,
    SCORES_EXIT_IN,
    SCORES_RELEASE,
    SCORES_COMPLETE,
} SCORES_PHASE;

static struct {
    const HIGH_SCORES_ASSETS *assets;
    const PI_IMAGE *menu_background;
    const TEXT_GLYPH *gaiji;
    const BFNT *numerals;
    const BFNT *labels;
    WAIT wait;
    FADE fade;
    SCORES_PHASE phase;
    uint16_t keys;
    uint8_t configured_rank;
    uint8_t rank;
    bool failed;
} m_Scores;

static void M_Pattern(const int16_t left, const int16_t top, const int image)
{
    if (image >= 0 && image < 10) {
        Draw_Pattern(m_Scores.numerals, (uint16_t)image, left, top);
    } else if (image >= M_LABELS && image < M_LABELS + 10) {
        Draw_Pattern(m_Scores.labels, (uint16_t)(image - M_LABELS), left, top);
    }
}

static void M_Gaiji(
    const uint8_t *const glyphs, const size_t count, const int16_t left,
    const int16_t top, const uint8_t color)
{
    Draw_GaijiString(m_Scores.gaiji, left + 2, top + 2, 16, glyphs, count, 14);
    Draw_GaijiString(m_Scores.gaiji, left, top, 16, glyphs, count, color);
}

// Draws a place of the list that HighScores_LoadList decoded: the name, the
// score with a ninth digit left of it from a binary top byte, and the stage.
static RESULT M_Place(const CHARACTER character, const uint8_t place)
{
    const HIGH_SCORE_LIST *const list = &g_HighScores->first;
    const int16_t left = M_NAME_LEFT + (character & 1) * M_COLUMN_WIDTH;
    const int16_t table = (character & 2) == 0 ? M_TABLE_TOP : M_TABLE2_TOP;
    const int16_t top = place == 0 ? table : table + 8 + place * 16;
    uint8_t name[HIGH_SCORE_LIST_BYTES];
    size_t length;
    MUST(Saves_GetName(list, place, name, &length));
    M_Gaiji(name, length, left, top, place == 0 ? 7 : 2);
    int16_t x = left + M_SCORE_LEFT;
    const int first = (int)list->scores[place][7] - HIGH_SCORE_GAIJI_ZERO;
    if (first >= 10) {
        M_Pattern(x - 16, top, first / 10);
    }
    M_Pattern(x, top, first % 10);
    for (int digit = 6; digit >= 0; digit--) {
        x += 16;
        M_Pattern(
            x, top, (int)list->scores[place][digit] - HIGH_SCORE_GAIJI_ZERO);
    }
    uint8_t stage = list->stages[place];
    if (stage == 0xff) {
        stage = 0xef;
    }
    M_Gaiji(&stage, 1, left + M_STAGE_LEFT, top, 7);
    return OK;
}

static RESULT M_Render(void)
{
    for (int page = 1; page >= 0; page--) {
        Video_AccessPage(page);
        Palette_Import(m_Scores.assets->background.palette);
        Palette_Show();
        Draw_Picture(&m_Scores.assets->background, 0, 0);
    }
    for (CHARACTER character = CHARACTER_REIMU; character < CHARACTER_COUNT;
         character++) {
        HighScores_LoadList(character, m_Scores.rank);
        for (uint8_t place = 0; place < HIGH_SCORE_LIST_SIZE; place++) {
            MUST(M_Place(character, place));
        }
    }
    M_Pattern(M_RANK_LEFT, M_RANK_TOP, M_LABELS + m_Scores.rank * 2);
    M_Pattern(M_RANK_LEFT + 64, M_RANK_TOP, M_LABELS + m_Scores.rank * 2 + 1);
    return OK;
}

static void M_Fade(const SCORES_PHASE phase, const PALETTE_FADE_KIND kind)
{
    m_Scores.phase = phase;
    Fade_Begin(&m_Scores.fade, kind, 1);
}

static void M_Poll(const INPUT_SAMPLE *const sample, const SCORES_PHASE phase)
{
    Input_KeepSample(sample);
    m_Scores.keys = g_Input->actions;
    Wait_Delay(&m_Scores.wait, 1);
    m_Scores.phase = phase;
}

static RESULT M_Browse(const SCORES_PHASE phase)
{
    Palette_SetTone(0);
    MUST(M_Render());
    M_Fade(phase, PALETTE_FADE_FROM_BLACK);
    return OK;
}

static RESULT M_Right(const INPUT_SAMPLE *const sample)
{
    if ((m_Scores.keys & GAME_KEY_RIGHT) != 0 && m_Scores.rank < 4) {
        m_Scores.rank++;
        MUST(M_Browse(SCORES_RIGHT_IN));
    } else {
        M_Poll(sample, SCORES_POLL);
    }
    return OK;
}

static bool M_Fading(void)
{
    switch (m_Scores.phase) {
    case SCORES_ENTRY_OUT:
    case SCORES_ENTRY_IN:
    case SCORES_LEFT_IN:
    case SCORES_RIGHT_IN:
    case SCORES_EXIT_OUT:
    case SCORES_EXIT_IN:
        return true;
    default:
        return false;
    }
}

static RESULT M_Choose(const INPUT_SAMPLE *const sample)
{
    const uint16_t leave = GAME_KEY_OK | GAME_KEY_SHOT | GAME_KEY_CANCEL;
    if ((m_Scores.keys & leave) != 0) {
        Audio_FadeSong(1);
        M_Fade(SCORES_EXIT_OUT, PALETTE_FADE_TO_BLACK);
    } else if ((m_Scores.keys & GAME_KEY_LEFT) != 0 && m_Scores.rank > 0) {
        m_Scores.rank--;
        MUST(M_Browse(SCORES_LEFT_IN));
    } else {
        MUST(M_Right(sample));
    }
    return OK;
}

static void M_Release(const INPUT_SAMPLE *const sample)
{
    if (m_Scores.keys != 0) {
        M_Poll(sample, SCORES_RELEASE);
        return;
    }
    Audio_StopSong();
    Audio_LoadSong(MUSIC_OP);
    Audio_StartSong();
    m_Scores.phase = SCORES_COMPLETE;
}

static void M_ExitOut(void)
{
    Video_AccessPage(1);
    Palette_Import(m_Scores.menu_background->palette);
    Palette_Show();
    Draw_Picture(m_Scores.menu_background, 0, 0);
    Video_CopyPage(0);
    M_Fade(SCORES_EXIT_IN, PALETTE_FADE_FROM_BLACK);
}

static RESULT M_Update(const INPUT_SAMPLE *const sample)
{
    while (m_Scores.phase != SCORES_COMPLETE) {
        if (M_Fading() && !Fade_Update(&m_Scores.fade)) {
            return OK;
        }
        if ((m_Scores.phase == SCORES_POLL || m_Scores.phase == SCORES_RELEASE)
            && !Wait_Ready(&m_Scores.wait)) {
            return OK;
        }
        switch (m_Scores.phase) {
        case SCORES_START:
            Audio_StopSong();
            Audio_LoadSong(MUSIC_NAME);
            Audio_StartSong();
            Audio_FadeSong(-128);
            M_Fade(SCORES_ENTRY_OUT, PALETTE_FADE_TO_BLACK);
            break;
        case SCORES_ENTRY_OUT:
            m_Scores.rank = m_Scores.configured_rank;
            MUST(M_Render());
            M_Fade(SCORES_ENTRY_IN, PALETTE_FADE_FROM_BLACK);
            break;
        case SCORES_ENTRY_IN:
        case SCORES_RIGHT_IN:
            M_Poll(sample, SCORES_POLL);
            break;
        case SCORES_POLL:
            MUST(M_Choose(sample));
            break;
        case SCORES_LEFT_IN:
            MUST(M_Right(sample));
            break;
        case SCORES_EXIT_OUT:
            M_ExitOut();
            break;
        case SCORES_EXIT_IN:
            M_Poll(sample, SCORES_RELEASE);
            break;
        case SCORES_RELEASE:
            M_Release(sample);
            break;
        case SCORES_COMPLETE:
            break;
        }
    }
    return OK;
}

// Borrows pictures, OP gaiji and the SCNUM/HI_M banks until End. Starts at
// configured_rank after the entry blackout. Requires OP's active HighScores
// process and initialized sound, video and palette.
static void M_Begin(
    const HIGH_SCORES_ASSETS *const assets,
    const PI_IMAGE *const menu_background, const TEXT_GLYPH gaiji[256],
    const BFNT *const numerals, const BFNT *const labels,
    const uint8_t configured_rank)
{
    ASSERT(m_Scores.assets == nullptr);
    ASSERT(configured_rank < HIGH_SCORE_RANK_COUNT);
    ASSERT(
        numerals->width == 16 && numerals->height == 16
        && numerals->count >= 10);
    ASSERT(labels->width == 64 && labels->height == 16 && labels->count >= 10);
    memset(&m_Scores, 0, sizeof(m_Scores));
    m_Scores.assets = assets;
    m_Scores.menu_background = menu_background;
    m_Scores.gaiji = gaiji;
    m_Scores.numerals = numerals;
    m_Scores.labels = labels;
    m_Scores.configured_rank = configured_rank;
}

// Drains ready work through the next original wait or completion. Loads
// each character's list through HighScores; recreation queues a write of
// the user score file. Preserves the sampled mask across both directional
// fades. Stops names at a NUL within their packed section and fails if none
// exists. Skips the digits that the original draws from out-of-range
// sprite numbers. Requires End on failure.
static RESULT M_Step(const INPUT_SAMPLE *const sample, bool *const complete)
{
    ASSERT(m_Scores.assets != nullptr);
    *complete = false;
    FAIL_IF(m_Scores.failed, "Scores requires End after failure");
    const RESULT result = M_Update(sample);
    m_Scores.failed = !IS_OK(result);
    *complete = m_Scores.phase == SCORES_COMPLETE;
    return result;
}

static void M_End(void)
{
    memset(&m_Scores, 0, sizeof(m_Scores));
}

static void M_SceneUpdate(void)
{
    bool complete;
    if (!Result_Log(M_Step(g_InputSample, &complete), LOG_LEVEL_ERROR)) {
        Scene_Notify(SCENE_EVENT_SHUTDOWN);
    } else if (complete) {
        Scene_Notify(SCENE_EVENT_DONE);
    }
}

static RESULT M_SceneBegin(const SCENE from)
{
    M_Begin(
        &g_Assets->scores, &g_Assets->opening.title.background,
        g_Assets->opening.gaiji, &g_Assets->opening.score_numerals,
        &g_Assets->opening.score_labels, (uint8_t)g_Session->options.rank);
    M_SceneUpdate();
    return OK;
}

static void M_SceneEnd(const SCENE next)
{
    M_End();
}

const SCENE_STRATEGY g_SceneHighScores = {
    .begin = M_SceneBegin,
    .update = M_SceneUpdate,
    .end = M_SceneEnd,
};
