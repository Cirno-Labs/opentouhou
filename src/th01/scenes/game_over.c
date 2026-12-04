#include "th01/scenes/game_over.h"

#include "th01/assets.h"
#include "th01/extend.h"
#include "th01/game_manager.h"
#include "th01/input.h"
#include "th01/items.h"
#include "th01/orb.h"
#include "th01/pellets.h"
#include "th01/player.h"
#include "th01/program.h"
#include "th01/rng.h"
#include "th01/scale2x.h"
#include "th01/shots.h"
#include "th01/sound.h"
#include "th01/sprite.h"
#include "th01/stage.h"
#include "th01/video.h"
#include "th01/vsync_irq.h"

#include "pc98/zun/master_rng.h"

#include <string.h>

typedef enum {
    M_ANIMATION,
    M_ANIMATION_DELAY,
    M_FINISH,
    M_SCORING,
    M_CONTINUE,
    M_CONTINUE_DELAY,
} M_PHASE;

static struct {
    M_PHASE phase;
    VSYNC_WAIT wait;
    uint8_t frame;
    int16_t left[5];
    int16_t top[5];
    bool clipped[5];
    uint8_t selection;
    uint16_t continue_frame;
    // Ignores confirm until released, with fix_debouncing.
    bool locked;
} m_GameOver;

static void M_CopyPage(const int32_t from, const int32_t to)
{
    memcpy(g_Video.pages[to], g_Video.pages[from], VIDEO_PAGE_SIZE);
}

static void M_Menu(void)
{
    Scale2x_Copy(288, 200, 0, m_GameOver.selection == 0 ? 16 : 48, 48, 16);
    Scale2x_Copy(288, 232, 0, m_GameOver.selection == 0 ? 64 : 32, 48, 16);
}

static void M_BeginContinue(void)
{
    Video_SelectDrawingPage(1);
    M_CopyPage(1, 0);
    const char *const lines[] = {
        "ｃｏｎｔｉｎｕｅ？　　　  ",
        "Ｙｅｓ　　  　",
        "Ｎｏ　　  　 ",
        "Ｙｅｓ　　　  ",
        "Ｎｏ　　　   ",
    };
    for (int32_t i = 0; i < 5; i++) {
        GameManager_Draw(
            lines[i], 0, i * 16, i < 3 ? 7 : 1, GAME_TEXT_BOLD, true);
    }
    Video_SelectDrawingPage(0);
    Scale2x_Copy(160, 64, 0, 0, 144, 16);
    m_GameOver.selection = 0;
    M_Menu();
    GameInput_ResetGame();
    Session_CountContinue();
    if (g_Session.highest_score < g_Stage.score) {
        g_Session.highest_score = g_Stage.score;
    }
    g_Session.score = 0;
    // Restores the resident's lives; the live count stays until the re-exec.
    Extend_SyncResidentLives(g_Session.settings.lives_extra + 2);
    Pellets_SpeedLower(-2, -5);
    m_GameOver.continue_frame = 0;
    m_GameOver.locked = g_Session.settings.fix_debouncing;
    m_GameOver.phase = M_CONTINUE;
}

static void M_Animate(void)
{
    const PTN *const miko = &g_Assets->gameplay.miko;
    Video_SetScroll((int16_t)(400 - m_GameOver.frame % 2 * 8));
    const int32_t frame = m_GameOver.frame;
    // Model the clipped-flag overread through the adjacent top and left
    // arrays. The caller's nonzero saved BP suppresses frame 15.
    const bool restore = frame < 5 //
        ? !m_GameOver.clipped[frame]
        : frame < 10 //
            ? m_GameOver.top[frame - 5] == 0
            : frame < 15 //
                ? m_GameOver.left[frame - 10] == 0
                : false;
    if (restore) {
        for (int32_t i = 0; i < 5; i++) {
            Sprite_Restore16(m_GameOver.left[i], PLAYER_TOP, 32, 32);
        }
    }
    m_GameOver.left[0] -= 8;
    m_GameOver.left[1] -= 8;
    m_GameOver.left[3] += 8;
    m_GameOver.left[4] += 8;
    m_GameOver.top[1] -= 8;
    m_GameOver.top[2] -= 8;
    m_GameOver.top[3] -= 8;
    for (int32_t i = 0; i < 5; i++) {
        if (m_GameOver.left[i] >= 608 || m_GameOver.left[i] < 0) {
            m_GameOver.clipped[i] = true;
        }
        if (!m_GameOver.clipped[i]) {
            Sprite_PtnPut(
                miko, 20 + m_GameOver.frame % 2, -1, m_GameOver.left[i],
                m_GameOver.top[i]);
        }
    }
}

// Leaves to gameplay, which goes on in this tick.
static void M_Leave(void (*const next)(void))
{
    next();
    Scene_Pop();
}

static bool M_ContinueDelay(void)
{
    if (!VSyncIrq_DelayReady(1)) {
        return false;
    }
    const bool confirm = g_GameInput->ok || g_GameInput->shot;
    m_GameOver.locked &= confirm;
    if (confirm && !m_GameOver.locked) {
        if (m_GameOver.selection == 0) {
            M_Leave(GameManager_Continue);
            return false;
        }
        Player_ClearHit();
        GameInput_Consume(GAME_INPUT_PRESS_PAUSE);
        Sound_Stop();
        M_Leave(GameManager_Quit);
        return false;
    }
    if (m_GameOver.continue_frame > 3000 || g_GameInput->paused) {
        Player_ClearHit();
        GameInput_Consume(GAME_INPUT_PRESS_PAUSE);
        if (m_GameOver.continue_frame > 3000) {
            Sound_Stop();
        }
        M_Leave(GameManager_Quit);
        return false;
    }
    if (g_GameInput->up) {
        m_GameOver.selection = 0;
        M_Menu();
    }
    if (g_GameInput->down) {
        m_GameOver.selection = 1;
        M_Menu();
    }
    m_GameOver.phase = M_CONTINUE;
    return true;
}

// Runs one step and returns whether the tick goes on in Game Over.
static bool M_Step(void)
{
    switch (m_GameOver.phase) {
    case M_ANIMATION:
        if (!VSyncIrq_WaitReady(&m_GameOver.wait)) {
            return false;
        }
        M_Animate();
        m_GameOver.phase = M_ANIMATION_DELAY;
        return true;
    case M_ANIMATION_DELAY:
        if (!VSyncIrq_DelayReady(m_GameOver.frame / 6)) {
            return false;
        }
        m_GameOver.frame++;
        VSyncIrq_BeginWait(&m_GameOver.wait);
        m_GameOver.phase = m_GameOver.frame < 16 ? M_ANIMATION : M_FINISH;
        return true;
    case M_FINISH:
        if (!VSyncIrq_WaitReady(&m_GameOver.wait)) {
            return false;
        }
        Video_SetScroll(0);
        Player_SetBombs(1);
        Shots_EraseAndReset();
        Pellets_EraseAndResetMoving();
        Extend_Reset();
        GameManager_SyncSession();
        m_GameOver.phase = M_SCORING;
        Scene_Push(SCENE_SCORE_ENTRY);
        return false;
    case M_SCORING:
        return false;
    case M_CONTINUE:
        GameManager_Sense(g_Tick->raw);
        m_GameOver.continue_frame++;
        m_GameOver.phase = M_CONTINUE_DELAY;
        return true;
    case M_CONTINUE_DELAY:
        return M_ContinueDelay();
    }
    return false;
}

static RESULT M_Begin(const SCENE from)
{
    Items_Reset();
    Orb_Put(GameManager_StageSprites(), g_Orb->left, g_Orb->top, 0);
    const int16_t image = MasterRng_Next(&g_Rng) % 8 == 0 ? 23 : 22;
    Sprite_PtnPut(
        &g_Assets->gameplay.miko, image, -1, g_Player->left, PLAYER_TOP);
    for (int32_t i = 0; i < 5; i++) {
        m_GameOver.left[i] = g_Player->left;
        m_GameOver.top[i] = PLAYER_TOP;
        m_GameOver.clipped[i] = false;
    }
    M_CopyPage(0, 1);
    m_GameOver.frame = 0;
    VSyncIrq_BeginWait(&m_GameOver.wait);
    m_GameOver.phase = M_ANIMATION;
    while (M_Step()) {}
    return OK;
}

// Enters Continue in the tick score registration pops, which took the edge.
static void M_Update(void)
{
    if (m_GameOver.phase == M_SCORING) {
        M_BeginContinue();
    } else if (g_Tick->reference_edge) {
        VSyncIrq_Edge();
    }
    while (M_Step()) {}
}

const SCENE_STRATEGY g_SceneGameOver = {
    .begin = M_Begin,
    .update = M_Update,
};
