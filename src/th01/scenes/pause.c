#include "th01/scenes/pause.h"

#include "th01/game_manager.h"
#include "th01/input.h"
#include "th01/palette.h"
#include "th01/player.h"
#include "th01/program.h"
#include "th01/sprite.h"
#include "th01/vsync_irq.h"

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
    GameManager_Draw(
        quit ? "本当に終了しちゃうの？" : "ＰＡＵＳＥ", quit ? 224 : 272, 128,
        7, GAME_TEXT_BLACK, false);
    GameManager_Draw(
        quit ? "　うそですぅ　　はいっ" : "　再開　　終了", quit ? 224 : 256,
        144, 7, GAME_TEXT_BLACK, false);
    GameManager_Draw("●", quit ? 224 : 256, 144, 7, GAME_TEXT_NORMAL, false);
    m_Pause.selection = 0;
    GameInput_ResetMenu();
    m_Pause.waiting = false;
}

static void M_Resume(void)
{
    Palette_Set(&g_Palette, &g_StagePalette);
    GameInput_ResetGame();
    Sprite_Restore16(232, 128, 176, 32);
    GameManager_Resume();
    Scene_Pop();
}

static void M_Quit(void)
{
    GameManager_SyncSession();
    GameManager_Quit();
    Scene_Pop();
}

static bool M_Poll(const bool quit)
{
    while (true) {
        if (m_Pause.waiting && !VSyncIrq_DelayReady(1)) {
            return false;
        }
        m_Pause.waiting = false;
        if (g_GameInput->paused) {
            GameManager_Sense(g_Tick->raw);
            if (g_Player->is_hit) {
                M_Quit();
                return false;
            }
            if (g_GameInput->horizontal == GAME_INPUT_LEFT
                || g_GameInput->horizontal == GAME_INPUT_RIGHT) {
                const int32_t left = quit ? 224 : 256;
                const int32_t second = quit ? 336 : 320;
                const bool select_second =
                    g_GameInput->horizontal == GAME_INPUT_RIGHT;
                Sprite_Restore16(
                    (int16_t)(select_second ? left : second), 144, 16, 16);
                GameManager_Draw(
                    "●", select_second ? second : left, 144, 7,
                    GAME_TEXT_NORMAL, false);
                m_Pause.selection = select_second;
            }
            if (!g_GameInput->shot && !g_GameInput->ok) {
                m_Pause.waiting = true;
                if (!VSyncIrq_DelayReady(1)) {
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
        if (!VSyncIrq_DelayReady(20)) {
            return false;
        }
        GameInput_ResetMenu();
        if (m_Pause.selection != 0 && g_GameInput->paused) {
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
    PALETTE dark = g_Palette.saved;
    for (int32_t i = 0; i < 16; i++) {
        if (i == 7) {
            continue;
        }
        for (int32_t c = 0; c < 3; c++) {
            dark.colors[i][c] = (int8_t)(dark.colors[i][c] * 40 / 100);
        }
    }
    Palette_Set(&g_Palette, &dark);
    m_Pause.phase = M_MENU;
    while (M_Step()) {}
    return OK;
}

static void M_Update(void)
{
    if (g_Tick->reference_edge) {
        VSyncIrq_Edge();
    }
    while (M_Step()) {}
}

const SCENE_STRATEGY g_ScenePause = {
    .begin = M_Begin,
    .update = M_Update,
};
