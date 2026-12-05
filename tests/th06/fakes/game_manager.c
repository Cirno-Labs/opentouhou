// Implements th06/game_manager.h without the gameplay: counts registers
// and removes in fake_GameManager, with run.stage_cleared at each.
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
