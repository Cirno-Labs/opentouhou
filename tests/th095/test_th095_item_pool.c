#include "tests/gfx_recorder.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th095/th095_data.h"
#include "tests/th095/th095_player_data.h"
#include "th095/anm.h"
#include "th095/buttons.h"
#include "th095/game_time.h"
#include "th095/item_pool.h"
#include "th095/player.h"
#include "th095/render.h"

#include "core/base/color.h"
#include "core/base/memory.h"
#include "stg/chain.h"

static const TH095_DATA_FILE m_Version = { "th095_0102a.ver", "0102a" };
static const BUTTONS_SAMPLE m_Still = {};

static char *m_Directory;

// Loads Aya's files, whose bullet.anm the items draw from, and registers
// Aya and the pool.
static void M_Setup(const char *const case_name)
{
    m_Directory = TestDir_Prepare(case_name);
    Th095Data_WriteArchive(m_Directory, &m_Version, 1);
    Th095PlayerData_Write(m_Directory, TH095_PLAYER_SHT_SIZE);
    GfxRecorder_Start();
    CHECK(Result_Log(Th095Data_Mount(m_Directory), LOG_LEVEL_ERROR));
    GameTime_Resume();
    Chain_Init();
    Anm_Init(&g_HeapAllocator);
    Render_Reset();
    CHECK(Result_Log(PlayerCamera_Load(), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Player_Load(), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Player_Register(nullptr), LOG_LEVEL_ERROR));
    CHECK(Result_Log(ItemPool_Register(), LOG_LEVEL_ERROR));
}

static void M_Teardown(void)
{
    ItemPool_Remove();
    Player_Remove();
    Chain_Shutdown();
    Anm_Shutdown();
    Th095Data_Unmount();
    GfxRecorder_Stop();
    GameTime_Resume();
    Mem_Free(m_Directory);
}

static void M_Run(const int32_t calcs)
{
    for (int32_t i = 0; i < calcs; i++) {
        Buttons_Latch(&m_Still);
        Buttons_Update();
        Buttons_TakeLive();
        Chain_RunCalc();
    }
}

TEST(an_item_waits_hidden_then_flies_out_slowing)
{
    M_Setup("fly");
    ItemPool_Spawn(
        (VEC3) { 0.0f, 100.0f, 0.0f }, COLOR_ARGB(0xff, 0xff, 0x00, 0x00));
    const ITEM *const item = &g_ItemPool->items[0];
    CHECK(item->active);
    CHECK(item->vm.color == COLOR_ARGB(0xff, 0xff, 0x00, 0x00));
    CHECK(item->velocity.x >= -1.0f && item->velocity.x <= 1.0f);
    CHECK(item->velocity.y >= 2.0f && item->velocity.y <= 4.0f);
    M_Run(4);
    CHECK(item->pos.x == 0.0f && item->pos.y == 100.0f);
    M_Run(1);
    const float share = 16.0f;
    CHECK(item->pos.y == 100.0f + share * item->velocity.y / 20.0f);
    M_Teardown();
}

TEST(items_wait_while_a_photo_is_taken_and_fly_while_it_shows)
{
    M_Setup("photo");
    ItemPool_Spawn((VEC3) { 0.0f, 100.0f, 0.0f }, COLOR_WHITE);
    const ITEM *const item = &g_ItemPool->items[0];
    Anm_SetPhotoHold(true);
    Anm_SetPhotoCapturing(true);
    M_Run(8);
    CHECK(item->timer.current == 0);
    Anm_SetPhotoCapturing(false);
    M_Run(8);
    CHECK(item->timer.current == 8);
    CHECK(item->pos.y > 100.0f);
    Anm_SetPhotoHold(false);
    M_Teardown();
}

TEST(items_wait_through_a_photo_transition)
{
    M_Setup("transition");
    ItemPool_Spawn((VEC3) { 0.0f, 100.0f, 0.0f }, COLOR_WHITE);
    const ITEM *const item = &g_ItemPool->items[0];
    Anm_SetPhotoTransition(true);
    M_Run(8);
    CHECK(item->timer.current == 0);
    Anm_SetPhotoTransition(false);
    M_Run(8);
    CHECK(item->timer.current == 8);
    M_Teardown();
}

TEST(an_item_homes_in_on_aya_and_her_item_box_collects_it)
{
    M_Setup("home");
    // Aya enters for 60 frames, which the camera does not charge in.
    ItemPool_Spawn(
        Vec3_Add(g_Player->pos, (VEC3) { 0.0f, -40.0f, 0.0f }), COLOR_WHITE);
    const float charge = g_PlayerCamera->charge;
    int32_t calcs = 0;
    while (g_ItemPool->items[0].active && calcs < 59) {
        M_Run(1);
        calcs++;
    }
    CHECK(!g_ItemPool->items[0].active);
    CHECK(g_PlayerCamera->charge == charge + 0.004f);
    M_Teardown();
}

TEST(a_full_pool_drops_nothing)
{
    M_Setup("full");
    for (int32_t i = 0; i < ITEM_COUNT + 1; i++) {
        ItemPool_Spawn((VEC3) { 0.0f, 100.0f, 0.0f }, COLOR_WHITE);
    }
    for (int32_t i = 0; i < ITEM_COUNT; i++) {
        CHECK(g_ItemPool->items[i].active);
    }
    M_Teardown();
}
