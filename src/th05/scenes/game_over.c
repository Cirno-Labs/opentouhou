#include "th05/scenes/game_over.h"

#include "th05/assets/state.h"
#include "th05/audio.h"
#include "th05/display/fade.h"
#include "th05/display/text.h"
#include "th05/gameplay.h"
#include "th05/high_scores.h"
#include "th05/hud.h"
#include "th05/input.h"
#include "th05/item_pool.h"
#include "th05/score.h"
#include "th05/session.h"
#include "th05/shot_pool.h"
#include "th05/transition.h"
#include "th05/wait.h"

#include "core/base/assert.h"
#include "pc98/zun/palette.h"

#include <string.h>

// MAIN's Game Over: the playfield fades behind gaiji cells, a bold G slides
// in and the title appears, then the continue menu offers the run's three
// credits. A continue enters the score as a Continue entry in turbo mode and
// resets resources and score; a refusal hands the run to MAINE.

typedef enum {
    GAME_OVER_START,
    GAME_OVER_INITIAL_OUT,
    GAME_OVER_INITIAL_IN,
    GAME_OVER_SLIDE_IN,
    GAME_OVER_SLIDE_OUT,
    GAME_OVER_RELEASE,
    GAME_OVER_PRESS,
    GAME_OVER_MENU,
    GAME_OVER_FINAL_OUT,
    GAME_OVER_FINAL_IN,
    GAME_OVER_BLACKOUT,
    GAME_OVER_COMPLETE,
} GAME_OVER_PHASE;

static const uint8_t m_Title[] = {
    0xb0, 0xaa, 0xb6, 0xae, 0xb8, 0xbf, 0xae, 0xbb,
};

static const uint8_t m_Question[] = {
    0xac, 0xb8, 0xb7, 0xbd, 0xb2, 0xb7, 0xbe, 0xae, 8,
};

static const uint8_t m_Yes[] = { 0xc2, 0xae, 0xbc };
static const uint8_t m_No[] = { 0xb7, 0xb8 };
static const uint8_t m_Credit[] = { 0xac, 0xbb, 0xae, 0xad, 0xb2, 0xbd };

typedef enum {
    GAME_OVER_WAIT,
    GAME_OVER_CONTINUE,
    GAME_OVER_SCORE,
} GAME_OVER_RESULT;

static struct {
    const GAME_OVER_ASSETS *assets;
    WAIT wait;
    FADE fade;
    VSYNC_WAIT edge;
    VSYNC_WAIT frame_edge;
    INPUT_SAMPLE frame_sample;
    INPUT_SAMPLE previous_sample;
    GAME_OVER_PHASE phase;
    GAME_OVER_RESULT result;
    uint16_t previous_input;
    int16_t slide;
    uint8_t frame;
    uint8_t selected;
    bool erase;
    bool continued;
    bool failed;
} m_GameOver;

static void M_Delay(void)
{
    Wait_Delay(&m_GameOver.wait, 1);
}

static void M_FadeCells(void)
{
    if (m_GameOver.frame == 0 || m_GameOver.frame % 4 != 0) {
        return;
    }
    for (int16_t row = 1; row < 24; row++) {
        for (int16_t column = 4; column < 52; column += 2) {
            Text_PutGaiji(
                column, row, (uint8_t)(0x40 - m_GameOver.frame / 4),
                TEXT_BLACK);
        }
    }
}

static void M_Labels(void)
{
    Text_PutGaijiText(
        24, 13, m_Yes, sizeof(m_Yes),
        m_GameOver.selected == 0 ? TEXT_GREEN | TEXT_REVERSE : TEXT_WHITE);
    Text_PutGaijiText(
        25, 15, m_No, sizeof(m_No),
        m_GameOver.selected != 0 ? TEXT_GREEN | TEXT_REVERSE : TEXT_WHITE);
}

static void M_FinalOut(void)
{
    m_GameOver.frame = 32;
    m_GameOver.phase = GAME_OVER_FINAL_OUT;
}

// Notes each new host frame's sample and keeps the one before it.
static void M_TrackFrame(const INPUT_SAMPLE *const sample)
{
    if (sample->frame_microseconds
        == m_GameOver.frame_sample.frame_microseconds) {
        return;
    }
    m_GameOver.previous_sample = m_GameOver.frame_sample;
    m_GameOver.frame_sample = *sample;
    Wait_BeginEdge(&m_GameOver.frame_edge);
}

// Steps input_wait_for_change(0) after the title, as the dialogue's key wait
// does: spins while a key is held, then senses after each VSync edge until
// one is pressed. Neither restarts count1, so the VSyncs pile up in it. The
// spin sees a frame's keys only once that frame's VSync came, and the
// previous frame's keys before. Reports whether a key was pressed.
static bool M_InputWait(const INPUT_SAMPLE *const sample)
{
    if (m_GameOver.phase == GAME_OVER_RELEASE) {
        const bool synced = Wait_EdgeReady(&m_GameOver.frame_edge);
        Input_KeepSample(synced ? sample : &m_GameOver.previous_sample);
        if (g_Input->actions != 0) {
            return false;
        }
        m_GameOver.phase = GAME_OVER_PRESS;
    } else {
        Input_KeepSample(sample);
        if (g_Input->actions != 0) {
            return true;
        }
    }
    Wait_BeginEdge(&m_GameOver.edge);
    return false;
}

static void M_Menu(void)
{
    const uint8_t credits = (uint8_t)(3 - g_Score->digits[0]);
    if (g_Session->stage == STAGE_EXTRA || credits == 0) {
        M_FinalOut();
        return;
    }
    Text_PutGaijiText(19, 10, m_Question, sizeof(m_Question), TEXT_WHITE);
    M_Labels();
    Text_PutGaijiText(19, 22, m_Credit, sizeof(m_Credit), TEXT_GREEN);
    Text_PutGaiji(33, 22, (uint8_t)(0xa0 + credits), TEXT_GREEN);
    m_GameOver.previous_input = 1;
    m_GameOver.phase = GAME_OVER_MENU;
}

static RESULT M_Continue(void)
{
    const SESSION *const session = g_Session;
    HighScores_SaveContinue(
        session->character, (uint8_t)session->options.rank, session->stage,
        session->options.turbo, g_Score->digits);
    ShotPool_SetPower(1);
    ItemPool_ResetDream();
    Session_SetResources(session->credit_lives, session->credit_bombs);
    ShotPool_RefreshLevel();
    Hud_DrawLives(session->lives);
    Hud_DrawBombs(session->bombs);
    Score_Continue();
    Hud_DrawScores(g_Score->digits, g_Score->high_score);
    m_GameOver.continued = true;
    return OK;
}

static RESULT M_Update(const INPUT_SAMPLE *const sample)
{
    while (true) {
        if (!Wait_Ready(&m_GameOver.wait)) {
            return OK;
        }
        m_GameOver.wait.kind = WAIT_READY;
        switch (m_GameOver.phase) {
        case GAME_OVER_START:
            m_GameOver.frame = 32;
            m_GameOver.phase = GAME_OVER_INITIAL_OUT;
            break;
        case GAME_OVER_INITIAL_OUT:
        case GAME_OVER_FINAL_OUT:
            if (m_GameOver.frame != 0) {
                m_GameOver.frame--;
                M_FadeCells();
                M_Delay();
                return OK;
            }
            Transition_CoverText();
            Transition_StopOverlay();
            if (m_GameOver.phase == GAME_OVER_INITIAL_OUT) {
                Palette_SetTone(50);
                m_GameOver.phase = GAME_OVER_INITIAL_IN;
            } else if (m_GameOver.continued) {
                Palette_SetTone(100);
                m_GameOver.phase = GAME_OVER_FINAL_IN;
            } else {
                Session_PrepareScore();
                Audio_FadeSong(4);
                Fade_Begin(&m_GameOver.fade, PALETTE_FADE_TO_BLACK, 4);
                m_GameOver.phase = GAME_OVER_BLACKOUT;
            }
            break;
        case GAME_OVER_INITIAL_IN:
        case GAME_OVER_FINAL_IN:
            if (m_GameOver.frame < 36) {
                M_FadeCells();
                m_GameOver.frame++;
                M_Delay();
                return OK;
            }
            Transition_ClearText();
            Transition_StopOverlay();
            if (m_GameOver.phase == GAME_OVER_FINAL_IN) {
                Transition_ClearText();
                m_GameOver.result = GAME_OVER_CONTINUE;
                m_GameOver.phase = GAME_OVER_COMPLETE;
            } else {
                m_GameOver.slide = 50;
                m_GameOver.phase = GAME_OVER_SLIDE_IN;
            }
            break;
        case GAME_OVER_SLIDE_IN:
        case GAME_OVER_SLIDE_OUT:
            if (m_GameOver.erase) {
                Text_PutText(
                    m_GameOver.slide, 12, &m_GameOver.assets->erase,
                    TEXT_WHITE);
                m_GameOver.erase = false;
                m_GameOver.slide +=
                    m_GameOver.phase == GAME_OVER_SLIDE_IN ? -2 : 2;
            }
            if (m_GameOver.phase == GAME_OVER_SLIDE_IN
                && m_GameOver.slide <= 8) {
                m_GameOver.phase = GAME_OVER_SLIDE_OUT;
                break;
            }
            if (m_GameOver.phase == GAME_OVER_SLIDE_OUT
                && m_GameOver.slide >= 20) {
                Text_PutGaijiText(20, 12, m_Title, sizeof(m_Title), TEXT_WHITE);
                m_GameOver.phase = GAME_OVER_RELEASE;
                break;
            }
            Text_PutGaiji(m_GameOver.slide, 12, m_Title[0], TEXT_WHITE);
            m_GameOver.erase = true;
            M_Delay();
            return OK;
        case GAME_OVER_RELEASE:
        case GAME_OVER_PRESS:
            if (m_GameOver.phase == GAME_OVER_PRESS
                && !Wait_EdgeReady(&m_GameOver.edge)) {
                return OK;
            }
            if (!M_InputWait(sample)) {
                if (m_GameOver.phase == GAME_OVER_RELEASE) {
                    return OK;
                }
                break;
            }
            Transition_ClearText();
            M_Menu();
            if (m_GameOver.phase == GAME_OVER_MENU) {
                Input_KeepSample(sample);
            }
            break;
        case GAME_OVER_MENU: {
            Input_Accumulate(sample);
            const uint16_t keys = g_Input->actions;
            bool confirmed = false;
            if (m_GameOver.previous_input == 0) {
                m_GameOver.previous_input = keys;
                if ((keys & (GAME_KEY_UP | GAME_KEY_DOWN)) != 0) {
                    m_GameOver.selected = 1 - m_GameOver.selected;
                    M_Labels();
                }
                if ((keys & GAME_KEY_CANCEL) != 0) {
                    m_GameOver.selected = 1;
                    confirmed = true;
                } else if ((keys & (GAME_KEY_SHOT | GAME_KEY_OK)) != 0) {
                    confirmed = true;
                }
            } else {
                m_GameOver.previous_input = keys;
            }
            if (confirmed) {
                if (m_GameOver.selected == 0) {
                    MUST(M_Continue());
                }
                M_FinalOut();
            } else {
                Input_KeepSample(sample);
                M_Delay();
                return OK;
            }
            break;
        }
        case GAME_OVER_BLACKOUT:
            if (!Fade_Update(&m_GameOver.fade)) {
                return OK;
            }
            m_GameOver.result = GAME_OVER_SCORE;
            m_GameOver.phase = GAME_OVER_COMPLETE;
            break;
        case GAME_OVER_COMPLETE:
            return OK;
        }
    }
}

// Borrows the suspended MAIN owners and assets until End. Extra and a run
// without credits skip Continue.
static void M_Begin(const GAME_OVER_ASSETS *const assets)
{
    ASSERT(m_GameOver.assets == nullptr);
    memset(&m_GameOver, 0, sizeof(m_GameOver));
    m_GameOver.assets = assets;
}

// Drains ready work through the next original wait or route. Saves Continue
// before resetting its resources and score. CONTINUE resumes the same MAIN
// call; SCORE replaces MAIN. Retains preceding effects on
// failure and permits only End. The parent services resident audio time.
static RESULT M_Step(
    const INPUT_SAMPLE *const sample, GAME_OVER_RESULT *const result)
{
    ASSERT(m_GameOver.assets != nullptr);
    *result = GAME_OVER_WAIT;
    FAIL_IF(m_GameOver.failed, "Game Over requires End after failure");
    const RESULT status = M_Update(sample);
    m_GameOver.failed = !IS_OK(status);
    *result = m_GameOver.result;
    return status;
}

// Drops borrows without erasing text or changing actors, input or clocks.
static void M_End(void)
{
    memset(&m_GameOver, 0, sizeof(m_GameOver));
}

static void M_SceneUpdate(void)
{
    M_TrackFrame(g_InputSample);
    GAME_OVER_RESULT result;
    if (!Result_Log(M_Step(g_InputSample, &result), LOG_LEVEL_ERROR)) {
        Scene_Notify(SCENE_EVENT_SHUTDOWN);
        return;
    }
    if (result == GAME_OVER_CONTINUE) {
        Scene_Notify(SCENE_EVENT_CONTINUE);
        Gameplay_ResumeGameOver();
    } else if (result == GAME_OVER_SCORE) {
        Scene_Notify(SCENE_EVENT_RUN_OVER);
    }
}

static RESULT M_SceneBegin(const SCENE from)
{
    M_Begin(&g_Assets->game_over);
    m_GameOver.frame_sample = *g_InputSample;
    m_GameOver.previous_sample = *g_InputSample;
    Wait_BeginEdge(&m_GameOver.frame_edge);
    M_SceneUpdate();
    return OK;
}

static void M_SceneEnd(const SCENE next)
{
    M_End();
}

const SCENE_STRATEGY g_SceneGameOver = {
    .begin = M_SceneBegin,
    .update = M_SceneUpdate,
    .end = M_SceneEnd,
};
