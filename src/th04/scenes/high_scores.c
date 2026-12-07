#include "th04/scenes/high_scores.h"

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
#include "pc98/zun/bfnt.h"
#include "pc98/zun/palette.h"
#include "pc98/zun/pi.h"

#include <string.h>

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
        Draw_Pattern(m_Scores.numerals, image, left, top);
    } else if (image >= 10 && image < 20) {
        Draw_Pattern(m_Scores.labels, image - 10, left, top);
    }
}

static void M_Gaiji(
    const uint8_t *const glyphs, const size_t count, const int16_t left,
    const int16_t top, const uint8_t color)
{
    Draw_Gaiji(m_Scores.gaiji, glyphs, count, left + 2, top + 2, 16, 14);
    Draw_Gaiji(m_Scores.gaiji, glyphs, count, left, top, 16, color);
}

static const HIGH_SCORE_LIST *M_List(const int column)
{
    return column == 0 ? &g_HighScores->first : &g_HighScores->second;
}

static RESULT M_Render(void)
{
    for (int page = 1; page >= 0; page--) {
        Video_AccessPage(page);
        Palette_Import(m_Scores.assets->background.palette);
        Palette_Show();
        Draw_Picture(&m_Scores.assets->background, 0, 0, UINT16_MAX);
    }
    for (uint8_t place = 0; place < HIGH_SCORE_LIST_SIZE; place++) {
        const int16_t top = place == 0 ? 96 : 112 + place * 16;
        for (CHARACTER character = CHARACTER_REIMU; character < CHARACTER_COUNT;
             character++) {
            uint8_t name[HIGH_SCORE_LIST_BYTES];
            size_t length;
            MUST(Saves_GetName(M_List(character), place, name, &length));
            M_Gaiji(
                name, length, character == CHARACTER_REIMU ? 8 : 320, top,
                place == 0 ? 7 : 2);
        }
        for (int column = 0; column < 2; column++) {
            const int first = (int)M_List(column)->scores[place][7] - 0xa0;
            if (first >= 10) {
                M_Pattern(column == 0 ? 140 : 448, top, first / 10);
            }
        }
        for (int digit = 7; digit >= 0; digit--) {
            for (int column = 0; column < 2; column++) {
                int image = (int)M_List(column)->scores[place][digit] - 0xa0;
                if (digit == 7) {
                    image %= 10;
                }
                M_Pattern(
                    (column == 0 ? 156 : 464) + (7 - digit) * 16, top, image);
            }
        }
        for (int column = 0; column < 2; column++) {
            uint8_t glyph = M_List(column)->stages[place];
            if (glyph == 0xff) {
                glyph = 0xef;
            }
            M_Gaiji(&glyph, 1, column == 0 ? 292 : 600, top, 7);
        }
    }
    M_Pattern(496, 376, 10 + m_Scores.rank * 2);
    M_Pattern(560, 376, 11 + m_Scores.rank * 2);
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
    HighScores_LoadRanking(m_Scores.rank);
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

static RESULT M_Release(const INPUT_SAMPLE *const sample)
{
    if (m_Scores.keys != 0) {
        M_Poll(sample, SCORES_RELEASE);
        return OK;
    }
    Audio_StopSong();
    MUST(Audio_LoadSong(MUSIC_OP));
    Audio_StartSong();
    m_Scores.phase = SCORES_COMPLETE;
    return OK;
}

static void M_ExitOut(void)
{
    Video_AccessPage(1);
    Palette_Import(m_Scores.menu_background->palette);
    Palette_Show();
    Draw_Picture(m_Scores.menu_background, 0, 0, UINT16_MAX);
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
            MUST(Audio_LoadSong(MUSIC_NAME));
            Audio_StartSong();
            Audio_FadeSong(-128);
            M_Fade(SCORES_ENTRY_OUT, PALETTE_FADE_TO_BLACK);
            break;
        case SCORES_ENTRY_OUT:
            m_Scores.rank = m_Scores.configured_rank;
            HighScores_LoadRanking(m_Scores.rank);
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
            MUST(M_Release(sample));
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
// ranking sections through HighScores; recreation may write the user score
// file.
// Preserves the sampled mask across both directional fades. Stops names at
// a NUL within their packed section and fails if none exists. Ignores sprite
// indices outside the twenty owned SUPER patterns. Requires End on failure.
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
