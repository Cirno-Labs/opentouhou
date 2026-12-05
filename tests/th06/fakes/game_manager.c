// Implements th06/game_manager.h without the gameplay: counts registers
// and removes in fake_GameManager, with run.stage_cleared at each,
// and shows fake_GameManager.state through g_GameManager.
#include "th06/game_manager.h"

#include "tests/test.h"
#include "tests/th06/fakes/fake.h"
#include "th06/game_time.h"
#include "th06/playfield.h"
#include "th06/session.h"

#include <string.h>

FAKE_GAME_MANAGER fake_GameManager;

const GAME_MANAGER *const g_GameManager = &fake_GameManager.state;

void GameManager_Reset(void)
{
    memset(&fake_GameManager.state, 0, sizeof(fake_GameManager.state));
    GameTime_Freeze(false);
    Playfield_Reset();
}

RESULT GameManager_Register(void)
{
    fake_GameManager.register_count++;
    fake_GameManager.register_next_stage = g_Session->run.stage_cleared;
    return fake_GameManager.on_register != nullptr
        ? fake_GameManager.on_register()
        : OK;
}

void GameManager_Remove(void)
{
    fake_GameManager.remove_count++;
    fake_GameManager.remove_next_stage = g_Session->run.stage_cleared;
}

void GameManager_OpenContinueMenu(void)
{
    fake_GameManager.state.mode.in_continue_menu = true;
}

void GameManager_CloseContinueMenu(void)
{
    fake_GameManager.state.mode.in_continue_menu = false;
}

void GameManager_ClosePause(void)
{
    fake_GameManager.state.mode.pause = GAME_MANAGER_PAUSE_NONE;
}

RESULT GameManager_SetReplay(const char *const path)
{
    const size_t size = strlen(path) + 1;
    FAIL_IF(
        size > sizeof(fake_GameManager.state.mode.replay_path),
        "replay path is too long");
    memcpy(fake_GameManager.state.mode.replay_path, path, size);
    return OK;
}

void GameManager_StartDemo(const char *const path, const int32_t fade_frame)
{
    CHECK(IS_OK(GameManager_SetReplay(path)));
    fake_GameManager.state.mode.demo_frames = 0;
    fake_GameManager.state.mode.demo_fade_frame = fade_frame;
}
