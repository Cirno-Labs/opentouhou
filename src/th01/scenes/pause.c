#include "th01/scenes/pause.h"

#include "th01/display/colors.h"
#include "th01/display/draw.h"
#include "th01/display/sprite.h"
#include "th01/gameplay.h"
#include "th01/input.h"
#include "th01/player.h"
#include "th01/session.h"
#include "th01/strings.h"
#include "th01/wait.h"

typedef enum {
    M_MENU,
    M_DELAY,
    M_QUIT_CONFIRM,
} M_PHASE;

static struct {
    M_PHASE phase;
    uint8_t selection;
    bool waiting;
} m_Pause;

static void M_Draw(const bool quit)
{
    const STRING title = quit ? STRING_PAUSE_QUIT_PROMPT : STRING_PAUSE_TITLE;
    const STRING menu = quit ? STRING_PAUSE_QUIT_MENU : STRING_PAUSE_MENU;
    Gameplay_Draw(
        g_Strings[title], quit ? 224 : 272, 128, 7, DRAW_TEXT_BLACK, false);
    Gameplay_Draw(
        g_Strings[menu], quit ? 224 : 256, 144, 7, DRAW_TEXT_BLACK, false);
    Gameplay_Draw("●", quit ? 224 : 256, 144, 7, DRAW_TEXT_NORMAL, false);
    m_Pause.selection = 0;
    Input_ClearMenu();
    m_Pause.waiting = false;
}

static void M_Resume(void)
{
    Colors_Set(g_StageColors);
    Input_ClearGame();
    Sprite_Restore16(232, 128, 176, 32);
    Scene_Notify(SCENE_EVENT_RESUME_GAME);
}

static void M_Quit(void)
{
    Gameplay_SyncSession();
    Gameplay_Quit();
    Scene_Notify(SCENE_EVENT_ABORT_GAME);
}

static bool M_Poll(const bool quit)
{
    while (true) {
        if (m_Pause.waiting && !Wait_DelayReady(1)) {
            return false;
        }
        m_Pause.waiting = false;
        if (g_Input->paused) {
            Gameplay_Sense(g_InputSample);
            if (g_Player->is_hit) {
                M_Quit();
                return false;
            }
            if (g_Input->horizontal == INPUT_LEFT
                || g_Input->horizontal == INPUT_RIGHT) {
                const int32_t left = quit ? 224 : 256;
                const int32_t second = quit ? 336 : 320;
                const bool select_second = g_Input->horizontal == INPUT_RIGHT;
                Sprite_Restore16(
                    (int16_t)(select_second ? left : second), 144, 16, 16);
                Gameplay_Draw(
                    "●", select_second ? second : left, 144, 7,
                    DRAW_TEXT_NORMAL, false);
                m_Pause.selection = select_second;
            }
            if (!g_Input->shot && !g_Input->ok) {
                m_Pause.waiting = true;
                if (!Wait_DelayReady(1)) {
                    return false;
                }
                m_Pause.waiting = false;
                continue;
            }
        }
        if (!quit) {
            Sprite_Restore16(276, 128, 80, 16);
            Sprite_Restore16(256, 144, 112, 16);
            m_Pause.phase = M_DELAY;
            return true;
        }
        if (m_Pause.selection != 0) {
            Session_CountContinue();
            M_Quit();
        } else {
            M_Resume();
        }
        return false;
    }
}

// Runs one step and returns whether the tick goes on in the pause.
static bool M_Step(void)
{
    switch (m_Pause.phase) {
    case M_MENU:
        return M_Poll(false);
    case M_DELAY:
        if (!Wait_DelayReady(20)) {
            return false;
        }
        Input_ClearMenu();
        if (m_Pause.selection != 0 && g_Input->paused) {
            M_Draw(true);
            m_Pause.phase = M_QUIT_CONFIRM;
            return true;
        }
        M_Resume();
        return false;
    case M_QUIT_CONFIRM:
        return M_Poll(true);
    }
    return false;
}

static RESULT M_Begin(const SCENE from)
{
    M_Draw(false);
    COLORS dark = g_Colors->saved;
    for (int32_t i = 0; i < 16; i++) {
        if (i == 7) {
            continue;
        }
        for (int32_t c = 0; c < 3; c++) {
            dark.colors[i][c] = (int8_t)(dark.colors[i][c] * 40 / 100);
        }
    }
    Colors_Set(&dark);
    m_Pause.phase = M_MENU;
    while (M_Step()) {}
    return OK;
}

static void M_Update(void)
{
    while (M_Step()) {}
}

const SCENE_STRATEGY g_ScenePause = {
    .begin = M_Begin,
    .update = M_Update,
};
