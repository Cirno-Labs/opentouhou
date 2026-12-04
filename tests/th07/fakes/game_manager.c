// Implements th07/game_manager.h without the gameplay: counts registers
// and removes in fake_GameManager, with mode.next_stage and mode.retry at
// each, and answers the unlock queries from it.
#include "th07/game_manager.h"

#include "tests/th07/fakes/fake.h"
#include "th07/anm.h"
#include "th07/scene.h"

GAME_MANAGER g_GameManager;
FAKE_GAME_MANAGER fake_GameManager;

void GameManager_Reset(GAME_MANAGER *const gm)
{
    *gm = (GAME_MANAGER) {};
}

bool GameManager_IsInPlayArea(
    const float x, const float y, const float width, const float height)
{
    return false;
}

ANM_DRAW GameManager_GetDrawContext(void)
{
    return (ANM_DRAW) {};
}

bool GameManager_IsExtraUnlocked(const int32_t shot)
{
    return fake_GameManager.extra_unlocked[shot];
}

bool GameManager_IsAnyExtraUnlocked(void)
{
    for (int32_t shot = 0; shot < 6; shot++) {
        if (fake_GameManager.extra_unlocked[shot]) {
            return true;
        }
    }
    return false;
}

bool GameManager_IsPhantasmUnlocked(const int32_t shot)
{
    return fake_GameManager.phantasm_unlocked[shot];
}

bool GameManager_IsAnyPhantasmUnlocked(void)
{
    for (int32_t shot = 0; shot < 6; shot++) {
        if (fake_GameManager.phantasm_unlocked[shot]) {
            return true;
        }
    }
    return false;
}

void GameManager_AddScore(const int32_t points)
{
}

void GameManager_AddLives(const int32_t lives)
{
}

void GameManager_AddBombs(const int32_t bombs)
{
}

void GameManager_AddPower(const int32_t power)
{
}

void GameManager_AddDeaths(const int32_t deaths)
{
}

void GameManager_AddBombsUsed(const int32_t bombs)
{
}

void GameManager_DrawChecksumKeys(void)
{
}

void GameManager_DrawLifeChecksumKeys(void)
{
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
    fake_GameManager.register_next_stage = g_GameManager.mode.next_stage;
    fake_GameManager.register_retry = g_GameManager.mode.retry;
    return fake_GameManager.on_register != nullptr
        ? fake_GameManager.on_register()
        : OK;
}

void GameManager_Remove(void)
{
    fake_GameManager.remove_count++;
    fake_GameManager.remove_next_stage = g_GameManager.mode.next_stage;
}

void GameManager_AddCherry(const int32_t amount)
{
}

void GameManager_AddCherryNoPlus(const int32_t amount)
{
}

void GameManager_AddCherryQuiet(const int32_t amount)
{
}

void GameManager_RaiseCherryMax(const int32_t amount)
{
}

void GameManager_SubCherry(const int32_t amount)
{
}
