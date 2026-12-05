// Implements th07/game_manager.h without the gameplay: counts registers
// and removes in fake_GameManager, with run.stage_cleared and mode.retry at
// each.
#include "th07/game_manager.h"

#include "tests/th07/fakes/fake.h"
#include "th07/scene.h"
#include "th07/session.h"

GAME_MANAGER g_GameManager;
FAKE_GAME_MANAGER fake_GameManager;

void GameManager_Reset(GAME_MANAGER *const gm)
{
    *gm = (GAME_MANAGER) {};
}

RESULT GameManager_Register(void)
{
    fake_GameManager.register_count++;
    fake_GameManager.register_next_stage = g_Session->run.stage_cleared;
    fake_GameManager.register_retry = g_GameManager.mode.retry;
    return fake_GameManager.on_register != nullptr
        ? fake_GameManager.on_register()
        : OK;
}

void GameManager_Remove(void)
{
    fake_GameManager.remove_count++;
    fake_GameManager.remove_next_stage = g_Session->run.stage_cleared;
}
