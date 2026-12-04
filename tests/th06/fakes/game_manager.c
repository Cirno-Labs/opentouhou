// Implements th06/game_manager.h without the gameplay: counts registers
// and removes in fake_GameManager, with run.stage_cleared at each, and
// reads the records as the real one does.
#include "th06/game_manager.h"

#include "tests/th06/fakes/fake.h"
#include "th06/game_time.h"
#include "th06/playfield.h"
#include "th06/session.h"

#include <string.h>

GAME_MANAGER g_GameManager;
FAKE_GAME_MANAGER fake_GameManager;

void GameManager_Reset(GAME_MANAGER *const gm)
{
    memset(gm, 0, sizeof(*gm));
    GameTime_Freeze(false);
    Playfield_Reset();
}

bool GameManager_IsExtraUnlocked(const int32_t character, const int32_t shot)
{
    const CLEAR_RECORD *const clear =
        &g_GameManager.records.clears[character * 2 + shot];
    return clear->without_continues[1] == 99
        || clear->without_continues[2] == 99
        || clear->without_continues[3] == 99;
}

bool GameManager_IsAnyExtraUnlocked(void)
{
    return GameManager_IsExtraUnlocked(0, 0)
        || GameManager_IsExtraUnlocked(0, 1)
        || GameManager_IsExtraUnlocked(1, 0)
        || GameManager_IsExtraUnlocked(1, 1);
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
