// Implements th06/game_manager.h without the gameplay: counts registers
// and removes in fake_GameManager, with mode.next_stage at each, and
// reads the records and the camera as the real one does.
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
    return fake_GameManager.on_register != nullptr
        ? fake_GameManager.on_register()
        : OK;
}

void GameManager_Remove(void)
{
    fake_GameManager.remove_count++;
    fake_GameManager.remove_next_stage = g_GameManager.mode.next_stage;
}

void GameManager_SetUpCamera(const float extra_far)
{
}

void GameManager_SetUpFixedCamera(const float extra_far)
{
}

ANM_DRAW GameManager_GetDrawContext(void)
{
    ANM_DRAW draw = Anm_GetScreenDraw();
    draw.view = (GFX_VIEW) {
        .view = g_GameManager.camera.view,
        .projection = g_GameManager.camera.projection,
        .viewport = g_GameManager.camera.viewport,
        .id = ANM_VIEW_CAMERA,
    };
    return draw;
}

ANM_DRAW GameManager_GetScreenDrawContext(void)
{
    ANM_DRAW draw = Anm_GetScreenDraw();
    draw.view =
        Anm_GetScreenView(g_GameManager.camera.viewport, ANM_VIEW_PLAY_AREA);
    return draw;
}
