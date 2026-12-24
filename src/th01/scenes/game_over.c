#include "th01/scenes/game_over.h"

#include "th01/assets/state.h"
#include "th01/audio.h"
#include "th01/display/draw.h"
#include "th01/display/sprite.h"
#include "th01/display/video.h"
#include "th01/extend.h"
#include "th01/gameplay.h"
#include "th01/input.h"
#include "th01/item_pool.h"
#include "th01/orb.h"
#include "th01/pellet_pool.h"
#include "th01/player.h"
#include "th01/score.h"
#include "th01/session.h"
#include "th01/shot_pool.h"
#include "th01/stage.h"
#include "th01/strings.h"
#include "th01/wait.h"

#include "pc98/zun/random.h"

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
    memcpy(g_Video->pages[to], g_Video->pages[from], VIDEO_PAGE_SIZE);
}

static void M_Menu(void)
{
    Video_CopyDoubled(288, 200, 0, m_GameOver.selection == 0 ? 16 : 48, 48, 16);
    Video_CopyDoubled(288, 232, 0, m_GameOver.selection == 0 ? 64 : 32, 48, 16);
}

static void M_BeginContinue(void)
{
    Video_AccessPage(1);
    M_CopyPage(1, 0);
    const STRING lines[] = {
        STRING_GAME_OVER_CONTINUE, STRING_GAME_OVER_YES,    STRING_GAME_OVER_NO,
        STRING_GAME_OVER_YES_DIM,  STRING_GAME_OVER_NO_DIM,
    };
    for (int32_t i = 0; i < 5; i++) {
        const char *const line = g_Strings[lines[i]];
        Gameplay_Draw(line, 0, i * 16, i < 3 ? 7 : 1, DRAW_TEXT_BOLD, true);
    }
    Video_AccessPage(0);
    Video_CopyDoubled(160, 64, 0, 0, 144, 16);
    m_GameOver.selection = 0;
    M_Menu();
    Input_ClearGame();
    Session_Continue(g_Score->value);
    // Restores the resident's lives; the live count stays until the re-exec.
    Session_ResetResidentLives();
    PelletPool_SpeedLower(-2, -5);
    m_GameOver.continue_frame = 0;
    m_GameOver.locked = g_Session->settings.fix_debouncing;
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

static bool M_ContinueDelay(void)
{
    if (!Wait_DelayReady(1)) {
        return false;
    }
    const bool confirm = g_Input->ok || g_Input->shot;
    m_GameOver.locked &= confirm;
    if (confirm && !m_GameOver.locked) {
        if (m_GameOver.selection == 0) {
            Gameplay_Continue();
            Scene_Notify(SCENE_EVENT_DONE);
            return false;
        }
        Player_ClearHit();
        Input_Consume(INPUT_PRESS_PAUSE);
        Audio_StopSong();
        Gameplay_Quit();
        Scene_Notify(SCENE_EVENT_DONE);
        return false;
    }
    if (m_GameOver.continue_frame > 3000 || g_Input->paused) {
        Player_ClearHit();
        Input_Consume(INPUT_PRESS_PAUSE);
        if (m_GameOver.continue_frame > 3000) {
            Audio_StopSong();
        }
        Gameplay_Quit();
        Scene_Notify(SCENE_EVENT_DONE);
        return false;
    }
    if (g_Input->up) {
        m_GameOver.selection = 0;
        M_Menu();
    }
    if (g_Input->down) {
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
        if (!Wait_EdgeReady(&m_GameOver.wait)) {
            return false;
        }
        M_Animate();
        m_GameOver.phase = M_ANIMATION_DELAY;
        return true;
    case M_ANIMATION_DELAY:
        if (!Wait_DelayReady(m_GameOver.frame / 6)) {
            return false;
        }
        m_GameOver.frame++;
        Wait_BeginEdge(&m_GameOver.wait);
        m_GameOver.phase = m_GameOver.frame < 16 ? M_ANIMATION : M_FINISH;
        return true;
    case M_FINISH:
        if (!Wait_EdgeReady(&m_GameOver.wait)) {
            return false;
        }
        Video_SetScroll(0);
        Player_SetBombs(1);
        ShotPool_EraseAndReset();
        PelletPool_EraseAndResetMoving();
        Extend_Reset(0);
        Gameplay_SyncSession();
        m_GameOver.phase = M_SCORING;
        Scene_Notify(SCENE_EVENT_ENTER_SCORE);
        return false;
    case M_SCORING:
        return false;
    case M_CONTINUE:
        Gameplay_Sense(g_InputSample);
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
    ItemPool_Reset();
    Orb_Put(Gameplay_StageSprites(), g_Orb->left, g_Orb->top, 0);
    const int16_t image = Random_U15() % 8 == 0 ? 23 : 22;
    Sprite_PtnPut(
        &g_Assets->gameplay.miko, image, -1, g_Player->left, PLAYER_TOP);
    for (int32_t i = 0; i < 5; i++) {
        m_GameOver.left[i] = g_Player->left;
        m_GameOver.top[i] = PLAYER_TOP;
        m_GameOver.clipped[i] = false;
    }
    M_CopyPage(0, 1);
    m_GameOver.frame = 0;
    Wait_BeginEdge(&m_GameOver.wait);
    m_GameOver.phase = M_ANIMATION;
    while (M_Step()) {}
    return OK;
}

// Enters Continue in the tick name entry pops.
static void M_Update(void)
{
    if (m_GameOver.phase == M_SCORING) {
        M_BeginContinue();
    }
    while (M_Step()) {}
}

const SCENE_STRATEGY g_SceneGameOver = {
    .begin = M_Begin,
    .update = M_Update,
};
