// Implements th06/game_manager.h without the gameplay: counts registers
// and removes in fake_GameManager, with the scene requested at each.
#include "th06/game_manager.h"

#include "tests/th06/fakes/fake.h"
#include "th06/anm.h"

GAME_MANAGER g_GameManager;
FAKE_GAME_MANAGER fake_GameManager;

void GameManager_Reset(GAME_MANAGER *const gm)
{
    *gm = (GAME_MANAGER) {};
    gm->play_area = (PLAY_RECT) { 32.0f, 16.0f, 384.0f, 448.0f };
}

bool GameManager_IsInPlayArea(
    const float x, const float y, const float width, const float height)
{
    return true;
}

bool GameManager_IsExtraUnlocked(const int32_t character, const int32_t shot)
{
    return false;
}

bool GameManager_IsAnyExtraUnlocked(void)
{
    return false;
}

void GameManager_AddRank(const int32_t amount)
{
}

void GameManager_SubRank(const int32_t amount)
{
}

RESULT GameManager_Register(void)
{
    fake_GameManager.register_count++;
    fake_GameManager.register_scene = Scene_GetRequested();
    return OK;
}

void GameManager_Remove(void)
{
    fake_GameManager.remove_count++;
    fake_GameManager.remove_scene = Scene_GetRequested();
}

void GameManager_SetUpCamera(const float extra_far)
{
}

void GameManager_SetUpFixedCamera(const float extra_far)
{
}

ANM_DRAW GameManager_GetDrawContext(void)
{
    return (ANM_DRAW) {};
}

ANM_DRAW GameManager_GetScreenDrawContext(void)
{
    return (ANM_DRAW) {};
}
