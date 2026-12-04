#include "th02/scenes/game_over.h"

#include "th02/display/palette.h"
#include "th02/display/text.h"
#include "th02/game_manager.h"
#include "th02/hud.h"
#include "th02/input.h"
#include "th02/player.h"
#include "th02/program.h"
#include "th02/scenes/scores.h"
#include "th02/score.h"
#include "th02/wait.h"

#include "core/base/assert.h"

#include <string.h>

typedef enum {
    GAME_OVER_WAIT,
    GAME_OVER_NAME,
    GAME_OVER_RESUME,
    GAME_OVER_EXIT,
} GAME_OVER_RESULT;

typedef enum {
    GAME_OVER_ANIMATE,
    GAME_OVER_DELAY,
    GAME_OVER_KEY,
    GAME_OVER_REGISTER,
    GAME_OVER_CHOICE,
    GAME_OVER_DONE,
    GAME_OVER_COVER,
    GAME_OVER_REVEAL,
} GAME_OVER_PHASE;

typedef struct {
    const SESSION *session;
    WAIT wait;
    GAME_OVER_PHASE phase;
    GAME_OVER_RESULT result;
    uint8_t row;
    uint8_t input_state;
    bool yes;
    HUD_WIPE wipe;
} GAME_OVER;

static const char m_GameOverText[] = "GAMEOVER";
static const char m_Continue[] = "CONTINUE";
static const char m_Yes[] = "YES";
static const char m_No[] = "NO";
static const char m_Credit[] = "CREDIT";

static GAME_OVER m_GameOver;

static void M_Blank(const uint16_t x, const uint16_t y)
{
    const TEXT_CHARACTER space = { .code = ' ' };
    for (uint16_t i = 0; i < 16; i++) {
        Text_PutCharacter(x + i, y, &space, TRAM_WHITE);
    }
}

static void M_Animate(void)
{
    const uint16_t i = m_GameOver.row;
    const TEXT_GAIJI text = Text_ToGaiji(m_GameOverText);
    M_Blank(18, i + 1);
    Text_PutGaijiString(18, i, text.glyphs, TRAM_WHITE);
    M_Blank(18, 23 - i);
    Text_PutGaijiString(18, 24 - i, text.glyphs, TRAM_WHITE);
    M_Blank(29 - i, 12);
    Text_PutGaijiString(30 - i, 12, text.glyphs, TRAM_WHITE);
    M_Blank(i + 7, 12);
    Text_PutGaijiString(i + 6, 12, text.glyphs, TRAM_WHITE);
    Wait_Delay(&m_GameOver.wait, 1);
}

static void M_Choices(void)
{
    Text_PutGaijiString(
        24, 14, Text_ToGaiji(m_Yes).glyphs,
        m_GameOver.yes ? (TRAM_WHITE | TRAM_REVERSE) : TRAM_WHITE);
    Text_PutGaijiString(
        25, 15, Text_ToGaiji(m_No).glyphs,
        m_GameOver.yes ? TRAM_WHITE : (TRAM_WHITE | TRAM_REVERSE));
}

static void M_Clear(void)
{
    memset(&m_GameOver, 0, sizeof(m_GameOver));
}

static RESULT M_Init(void)
{
    M_Clear();
    return OK;
}

static void M_Start(const SESSION *const session)
{
    M_Clear();
    m_GameOver.session = session;
    m_GameOver.row = 21;
    m_GameOver.phase = GAME_OVER_COVER;
    Hud_BeginWipe(&m_GameOver.wipe, true);
}

// Shows the continue prompt after registration, except in Extra or after
// three credits.
static void M_Resume(void)
{
    ASSERT(m_GameOver.phase == GAME_OVER_REGISTER);
    Hud_WipePlayfield();
    if (m_GameOver.session->continues_used >= 3
        || m_GameOver.session->rank >= SESSION_EXTRA_RANK) {
        m_GameOver.phase = GAME_OVER_DONE;
        m_GameOver.result = GAME_OVER_EXIT;
        return;
    }
    Text_PutGaijiString(18, 12, Text_ToGaiji(m_Continue).glyphs, TRAM_WHITE);
    Text_PutGaiji(34, 12, GAIJI_QUESTION, TRAM_WHITE);
    m_GameOver.yes = true;
    M_Choices();
    Text_PutGaijiString(18, 20, Text_ToGaiji(m_Credit).glyphs, TRAM_GREEN);
    Text_PutGaiji(
        32, 20, GAIJI_DIGIT_0 + 3 - m_GameOver.session->continues_used,
        TRAM_GREEN);
    m_GameOver.phase = GAME_OVER_CHOICE;
    m_GameOver.result = GAME_OVER_WAIT;
    Wait_Cancel(&m_GameOver.wait);
}

static GAME_OVER_RESULT M_Step(const uint16_t keys)
{
    while (true) {
        switch (m_GameOver.phase) {
        case GAME_OVER_COVER:
            if (!Hud_UpdateWipe(&m_GameOver.wipe)) {
                return GAME_OVER_WAIT;
            }
            Palette_SetTone(50);
            Hud_BeginWipe(&m_GameOver.wipe, false);
            m_GameOver.phase = GAME_OVER_REVEAL;
            return GAME_OVER_WAIT;
        case GAME_OVER_REVEAL:
            if (!Hud_UpdateWipe(&m_GameOver.wipe)) {
                return GAME_OVER_WAIT;
            }
            M_Animate();
            m_GameOver.phase = GAME_OVER_ANIMATE;
            return GAME_OVER_WAIT;
        case GAME_OVER_ANIMATE:
            if (!Wait_Ready(&m_GameOver.wait, nullptr, 0)) {
                return GAME_OVER_WAIT;
            }
            if (m_GameOver.row > 12) {
                m_GameOver.row--;
                M_Animate();
                return GAME_OVER_WAIT;
            }
            Wait_Delay(&m_GameOver.wait, 30);
            m_GameOver.phase = GAME_OVER_DELAY;
            return GAME_OVER_WAIT;
        case GAME_OVER_DELAY:
            if (!Wait_Ready(&m_GameOver.wait, nullptr, 0)) {
                return GAME_OVER_WAIT;
            }
            m_GameOver.phase = GAME_OVER_KEY;
            break;
        case GAME_OVER_KEY:
            if (keys == 0) {
                return GAME_OVER_WAIT;
            }
            Hud_WipePlayfield();
            m_GameOver.phase = GAME_OVER_REGISTER;
            return GAME_OVER_NAME;
        case GAME_OVER_REGISTER:
            return GAME_OVER_NAME;
        case GAME_OVER_CHOICE:
            if (!Wait_Ready(&m_GameOver.wait, nullptr, 0)) {
                return GAME_OVER_WAIT;
            }
            if (m_GameOver.input_state == 0 && keys == 0) {
                m_GameOver.input_state = 1;
            } else if (m_GameOver.input_state == 1 && keys != 0) {
                m_GameOver.input_state = 2;
            }
            if ((keys & GAME_KEY_UP) != 0) {
                m_GameOver.yes = true;
                M_Choices();
            }
            if ((keys & GAME_KEY_DOWN) != 0) {
                m_GameOver.yes = false;
                M_Choices();
            }
            if (m_GameOver.input_state == 2
                && (keys & (GAME_KEY_SHOT | GAME_KEY_OK | GAME_KEY_CANCEL))
                    != 0) {
                m_GameOver.yes &= (keys & GAME_KEY_CANCEL) == 0;
                m_GameOver.result =
                    m_GameOver.yes ? GAME_OVER_RESUME : GAME_OVER_EXIT;
                m_GameOver.phase = GAME_OVER_DONE;
                return m_GameOver.result;
            }
            Wait_Delay(&m_GameOver.wait, 1);
            return GAME_OVER_WAIT;
        case GAME_OVER_DONE:
            return m_GameOver.result;
        }
    }
}

static void M_Update(void)
{
    const GAME_OVER_RESULT result = M_Step(Input_Sense(g_Input));
    if (result == GAME_OVER_NAME) {
        Scene_Request(SCENE_SCORE_ENTRY);
    } else if (result == GAME_OVER_RESUME) {
        GameManager_EndCredit(true);
        Scene_Pop();
    } else if (result == GAME_OVER_EXIT) {
        GameManager_EndCredit(false);
        Scene_Request(SCENE_TITLE);
    }
}

// Resumes at the continue prompt back from the name entry.
static RESULT M_Begin(SCENE)
{
    g_Program.run.game_over = true;
    if (m_GameOver.phase == GAME_OVER_REGISTER) {
        M_Resume();
        M_Update();
        return OK;
    }
    SESSION *const session = &g_Program.run.session;
    Score_Commit();
    session->score =
        Scores_GetMainScore(g_Score->value, session->continues_used);
    session->lives = g_Score->lives;
    session->bombs = g_Score->bombs;
    session->start_power = (int8_t)g_Player->power;
    M_Start(session);
    return OK;
}

// Keeps the state for the return from the name entry.
static void M_End(const SCENE next)
{
    g_Program.run.game_over = false;
    if (next != SCENE_SCORE_ENTRY) {
        M_Clear();
    }
}

const SCENE_STRATEGY g_SceneGameOver = {
    .init = M_Init,
    .begin = M_Begin,
    .update = M_Update,
    .end = M_End,
};
