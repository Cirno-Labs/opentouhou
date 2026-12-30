#include "tests/gfx_recorder.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th11/th11_anm_builder.h"
#include "tests/th11/th11_data.h"
#include "th11/game_time.h"
#include "th11/menu.h"
#include "th11/random.h"

#include "core/base/memory.h"

#include <limits.h>

static const TH11_DATA_FILE m_Version = { "th11_0100a.ver", "0100a" };
static ANM_BUILDER m_Builder;
static char *m_Directory;

static void M_BeginWithCount(const int32_t count)
{
    AnmBuilder_Init(&m_Builder);
    ANM_BUILDER_ANM *anm = nullptr;
    for (int32_t i = 0; i < count; i++) {
        if (i % ANM_BUILDER_MAX_SCRIPTS == 0) {
            anm = AnmBuilder_Add(&m_Builder, 16, 16, "@");
        }
        const int32_t script = AnmBuilder_BeginScript(anm, i);
        const uint32_t random_args[] = { 10000, 1000 };
        AnmBuilder_Instr(anm, script, 40, 0, 1, random_args, 2);
        AnmBuilder_Instr(anm, script, 1, 100, 0, nullptr, 0);
        const uint32_t interrupt = 1;
        AnmBuilder_Instr(anm, script, 64, 0, 0, &interrupt, 1);
        AnmBuilder_Instr(anm, script, 1, 0, 0, nullptr, 0);
        AnmBuilder_End(anm, script);
    }
    m_Directory = TestDir_Prepare("menu");
    Th11Data_WriteArchive(m_Directory, &m_Version, 1);
    AnmBuilder_WriteFile(&m_Builder, m_Directory, "menu.anm");
    GfxRecorder_Start();
    CHECK(Result_Log(Th11Data_Mount(m_Directory), LOG_LEVEL_ERROR));
    GameTime_Resume();
    Random_Seed(4);
    Random_SeedEffects(7);
    Anm_Init(&g_HeapAllocator);
    CHECK(Result_Log(Anm_Load(MENU_ANM_SLOT, "menu.anm"), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Menu_Init(), LOG_LEVEL_ERROR));
}

static void M_Begin(void)
{
    M_BeginWithCount(3);
}

static void M_End(void)
{
    Menu_Shutdown();
    Anm_Shutdown();
    Th11Data_Unmount();
    GfxRecorder_Stop();
    Mem_Free(m_Directory);
}

TEST(init_preserves_native_four_cursor_defaults_and_independence)
{
    M_Begin();
    for (int32_t i = 0; i < MENU_CURSOR_COUNT; i++) {
        const MENU_CURSOR *const cursor = &g_Menu->cursors[i];
        CHECK_EQ_INT(cursor->count, 0);
        CHECK_EQ_INT(cursor->selection, 0);
        CHECK_EQ_INT(cursor->depth, 0);
        CHECK_EQ_INT(cursor->disabled_count, 0);
        CHECK(cursor->clamp == (i != MENU_CURSOR_PRIMARY));
        Menu_Select(i, 8 + i);
        CHECK_EQ_INT(g_Menu->cursors[i].selection, 8 + i);
        Menu_SetCount(i, 4 + i);
        Menu_Select(i, 99);
        CHECK_EQ_INT(g_Menu->cursors[i].selection, 3 + i);
        Menu_Select(i, -1);
        CHECK_EQ_INT(g_Menu->cursors[i].selection, 0);
    }
    CHECK_EQ_INT(g_Menu->timer.previous, 0);
    CHECK_EQ_INT(g_Menu->timer.current, 0);
    M_End();
}

TEST(screen_and_phase_changes_use_minus_one_before_tail_advancement)
{
    M_Begin();
    Menu_SetScreen(MENU_SCREEN_PARTNER);
    CHECK_EQ_INT(g_Menu->screen, MENU_SCREEN_PARTNER);
    CHECK_EQ_INT(g_Menu->phase, 0);
    CHECK_EQ_INT(g_Menu->timer.previous, -2);
    CHECK_EQ_INT(g_Menu->timer.current, -1);
    CHECK(g_Menu->timer.elapsed == -1.0f);
    Menu_EndScreen();
    CHECK(g_Menu->ran);
    CHECK_EQ_INT(g_Menu->timer.current, 0);
    Menu_BeginCalc();
    CHECK(!g_Menu->ran);
    CHECK_EQ_INT(g_Menu->timer.current, 0);
    Menu_SetPhase(3);
    GameTime_SlowDown(0.25f);
    Menu_EndScreen();
    CHECK_EQ_INT(g_Menu->phase, 3);
    CHECK_EQ_INT(g_Menu->timer.previous, -1);
    CHECK(g_Menu->timer.elapsed == -0.75f);
    CHECK_EQ_INT(g_Menu->timer.current, 0);
    Menu_BeginCalc();
    Menu_EndScreen();
    CHECK(g_Menu->timer.elapsed == -0.5f);
    GameTime_Resume();
    M_End();
}

TEST(cursor_moves_wrap_or_clamp_and_skip_disabled_entries)
{
    M_Begin();
    Menu_SetCount(MENU_CURSOR_PRIMARY, 5);
    Menu_MoveCursorBy(MENU_CURSOR_PRIMARY, -1);
    CHECK_EQ_INT(g_Menu->cursors[MENU_CURSOR_PRIMARY].selection, 4);
    Menu_Disable(MENU_CURSOR_PRIMARY, 0);
    Menu_Disable(MENU_CURSOR_PRIMARY, 1);
    Menu_MoveCursorBy(MENU_CURSOR_PRIMARY, 1);
    CHECK_EQ_INT(g_Menu->cursors[MENU_CURSOR_PRIMARY].selection, 2);
    Menu_MoveCursorBy(MENU_CURSOR_PRIMARY, 12);
    CHECK_EQ_INT(g_Menu->cursors[MENU_CURSOR_PRIMARY].selection, 4);
    Menu_SetCount(MENU_CURSOR_SECONDARY, 5);
    Menu_MoveCursorBy(MENU_CURSOR_SECONDARY, -1);
    CHECK_EQ_INT(g_Menu->cursors[MENU_CURSOR_SECONDARY].selection, 0);
    Menu_MoveCursorBy(MENU_CURSOR_SECONDARY, 9);
    CHECK_EQ_INT(g_Menu->cursors[MENU_CURSOR_SECONDARY].selection, 4);
    Menu_SetClamp(MENU_CURSOR_SECONDARY, false);
    Menu_MoveCursorBy(MENU_CURSOR_SECONDARY, 1);
    CHECK_EQ_INT(g_Menu->cursors[MENU_CURSOR_SECONDARY].selection, 0);
    M_End();
}

TEST(push_and_pop_restore_each_cursor_and_saturate_the_stack)
{
    M_Begin();
    for (int32_t kind = 0; kind < MENU_CURSOR_COUNT; kind++) {
        for (int32_t i = 0; i < MENU_CURSOR_DEPTH + 2; i++) {
            Menu_SetCount(kind, i + 2);
            Menu_Select(kind, i + 1);
            Menu_Disable(kind, i);
            Menu_Push(kind);
            CHECK_EQ_INT(g_Menu->cursors[kind].disabled_count, 0);
        }
        CHECK_EQ_INT(g_Menu->cursors[kind].depth, 15);
        Menu_Disable(kind, 0);
        Menu_Pop(kind);
        CHECK_EQ_INT(g_Menu->cursors[kind].selection, 15);
        CHECK_EQ_INT(g_Menu->cursors[kind].count, 16);
        CHECK_EQ_INT(g_Menu->cursors[kind].disabled_count, 0);
        for (int32_t i = 0; i < MENU_CURSOR_DEPTH + 2; i++) {
            Menu_Pop(kind);
        }
        CHECK_EQ_INT(g_Menu->cursors[kind].depth, 0);
        CHECK_EQ_INT(g_Menu->cursors[kind].selection, 1);
        CHECK_EQ_INT(g_Menu->cursors[kind].count, 2);
    }
    M_End();
}

TEST(malformed_navigation_is_bounded_and_addition_wraps_as_unsigned)
{
    M_Begin();
    Menu_Select(MENU_CURSOR_PRIMARY, INT32_MAX);
    Menu_SetCount(MENU_CURSOR_PRIMARY, 5);
    Menu_MoveCursorBy(MENU_CURSOR_PRIMARY, 1);
    CHECK_EQ_INT(g_Menu->cursors[MENU_CURSOR_PRIMARY].selection, 2);
    for (int32_t i = 0; i < 20; i++) {
        Menu_Disable(MENU_CURSOR_PRIMARY, i % 5);
    }
    CHECK_EQ_INT(g_Menu->cursors[MENU_CURSOR_PRIMARY].disabled_count, 16);
    Menu_MoveCursorBy(MENU_CURSOR_PRIMARY, 1);
    Menu_MoveCursorBy(MENU_CURSOR_PRIMARY, 0);
    Menu_SetClamp(MENU_CURSOR_PRIMARY, true);
    Menu_MoveCursorBy(MENU_CURSOR_PRIMARY, INT32_MAX);
    Menu_SetCount(MENU_CURSOR_SECONDARY, INT32_MIN);
    Menu_Select(MENU_CURSOR_SECONDARY, 0);
    Menu_MoveCursorBy(MENU_CURSOR_SECONDARY, 1);
    CHECK_EQ_INT(g_Menu->cursors[MENU_CURSOR_SECONDARY].selection, 0);
    Menu_SetCount(MENU_CURSOR_COUNT, 99);
    Menu_Select(-1, 99);
    Menu_Disable(-1, 0);
    Menu_SetClamp(-1, true);
    Menu_MoveCursorBy(-1, 1);
    Menu_Push(-1);
    Menu_Pop(-1);
    M_End();
}

TEST(sprite_map_uses_file_capacity_and_related_lookup)
{
    M_Begin();
    Menu_Spawn(-1);
    Menu_Spawn(3);
    CHECK(!Menu_IsShown(-1));
    CHECK(!Menu_IsShown(3));
    CHECK(Menu_FindChild(0, 0) == nullptr);
    Menu_Spawn(2);
    ANM_VM *const parent = Menu_FindChild(2, 2);
    CHECK(parent != nullptr);
    CHECK_EQ_INT(g_Random->generated, 0);
    CHECK_EQ_INT(g_EffectRandom->generated, 2);
    const ANM_ID child = Anm_SpawnChild(parent, ANM_SPAWN_PRIMARY_BACK, 1);
    CHECK(Menu_FindChild(2, 1) == Anm_Find(child));
    CHECK(Menu_FindChild(2, -1) == nullptr);
    CHECK(Menu_FindChild(2, 3) == nullptr);
    Anm_UpdatePrimary();
    CHECK(Anm_GetLayer(22) == parent);
    CHECK(Anm_GetLayer(22)->next_in_layer == Anm_Find(child));
    Menu_InterruptNow(2, 1);
    Anm_UpdatePrimary();
    CHECK(!Menu_IsShown(2));
    CHECK(Anm_Find(child) == nullptr);
    M_End();
}

TEST(release_defers_interrupt_and_forgets_parent_and_children)
{
    M_Begin();
    Menu_Spawn(0);
    ANM_VM *const parent = Menu_FindChild(0, 0);
    const ANM_ID child = Anm_SpawnChild(parent, ANM_SPAWN_PRIMARY_BACK, 1);
    Menu_Interrupt(0, 1);
    CHECK(Menu_IsShown(0));
    CHECK(Menu_FindChild(0, 1) == Anm_Find(child));
    Anm_UpdatePrimary();
    CHECK(!Menu_IsShown(0));
    CHECK(Anm_Find(child) == nullptr);
    Menu_Spawn(0);
    Menu_Release(0);
    CHECK(!Menu_IsShown(0));
    CHECK(Menu_FindChild(0, 0) == nullptr);
    Anm_UpdatePrimary();
    CHECK(Anm_GetLayer(22) == nullptr);
    M_End();
}

TEST(overwrite_keeps_old_vm_and_shutdown_keeps_caller_files)
{
    M_Begin();
    CHECK(Result_Log(Anm_Load(MENU_V_ANM_SLOT, "menu.anm"), LOG_LEVEL_ERROR));
    Menu_Spawn(0);
    ANM_VM *const old = Menu_FindChild(0, 0);
    Menu_Spawn(0);
    CHECK(Menu_FindChild(0, 0) != old);
    Menu_Shutdown();
    Menu_Shutdown();
    Anm_UpdatePrimary();
    CHECK(Anm_GetLayer(22) == old);
    CHECK(Anm_GetFile(MENU_ANM_SLOT) != nullptr);
    CHECK(Anm_GetFile(MENU_V_ANM_SLOT) != nullptr);
    CHECK(Result_Log(Menu_Init(), LOG_LEVEL_ERROR));
    CHECK(!Menu_IsShown(0));
    Menu_Spawn(1);
    CHECK(Result_Log(Menu_Init(), LOG_LEVEL_ERROR));
    Anm_UpdatePrimary();
    CHECK(Anm_GetLayer(22) == old);
    Menu_Shutdown();
    Anm_Free(MENU_ANM_SLOT);
    CHECK(!Result_Ignore(Menu_Init()));
    Menu_Shutdown();
    Anm_UpdatePrimary();
    CHECK(Anm_GetLayer(22) == nullptr);
    M_End();
}

TEST(sprite_capacity_follows_loaded_scripts_beyond_sibling_capacity)
{
    M_BeginWithCount(200);
    Menu_Spawn(199);
    CHECK(Menu_IsShown(199));
    CHECK(Menu_FindChild(199, 199) != nullptr);
    Menu_Spawn(200);
    CHECK(!Menu_IsShown(200));
    M_End();
}
