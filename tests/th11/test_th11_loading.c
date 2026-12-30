#include "tests/gfx_recorder.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th11/th11_data.h"
#include "tests/th11/th11_loading.h"
#include "th11/anm.h"
#include "th11/ascii.h"
#include "th11/chain.h"
#include "th11/game_time.h"
#include "th11/loading.h"
#include "th11/random.h"
#include "th11/render.h"

#include "core/base/memory.h"
#include "core/io/file.h"

#include <string.h>

static const TH11_DATA_FILE m_Version = { "th11_0100a.ver", "0100a" };

static const char *const m_Files[] = {
    "text.anm", "sig.anm", "ascii.anm", "front.anm", "bullet.anm",
};

static const int32_t m_Slots[] = { 0, 1, 2, 5, 6 };

static char *m_Directory;
static bool m_BeforeCalc;
static bool m_AfterCalc;
static int32_t m_BeforeDraw;
static int32_t m_AfterDraw;

static void M_Setup(const char *const name)
{
    m_Directory = TestDir_Prepare(name);
    Th11Data_WriteArchive(m_Directory, &m_Version, 1);
    Th11Loading_WriteFiles(m_Directory);
    GfxRecorder_Start();
    CHECK(Result_Log(Th11Data_Mount(m_Directory), LOG_LEVEL_ERROR));
    GameTime_Resume();
    Chain_Init();
    Anm_Init(&g_HeapAllocator);
    Random_Seed(0x1234);
    Random_SeedEffects(0x5678);
    Render_Reset();
    CHECK(Result_Ignore(Render_Register()));
}

static void M_Teardown(void)
{
    Chain_Shutdown();
    Render_Shutdown();
    Anm_Shutdown();
    Th11Data_Unmount();
    GfxRecorder_Stop();
    Mem_Free(m_Directory);
}

static void M_Draw(void)
{
    Gfx_BeginTick((GFX_COLOR) {});
    Chain_RunDraw();
    Gfx_EndTick();
}

static void M_Frame(void)
{
    CHECK_EQ_INT(Chain_RunCalc(), CHAIN_RUN_CONTINUE);
    M_Draw();
}

static ANM_VM *M_Find(const int32_t file, const int32_t script)
{
    for (ANM_VM *vm = Anm_GetLayer(22); vm != nullptr; vm = vm->next_in_layer) {
        if (vm->file == file && vm->script_index == script) {
            return vm;
        }
    }
    return nullptr;
}

static CHAIN_STATUS M_BeforeCalc(void *const arg)
{
    m_BeforeCalc = g_Loading->done;
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_AfterCalc(void *const arg)
{
    m_AfterCalc = g_Loading->done;
    CHECK_EQ_INT(g_AsciiText->update_count, 1);
    CHECK_EQ_INT(g_Random->generated, 6);
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_BeforeDraw(void *const arg)
{
    m_BeforeDraw = g_Loading->frames;
    CHECK_EQ_INT(g_Random->generated, 6);
    CHECK_EQ_INT(g_EffectRandom->generated, 0);
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_AfterDraw(void *const arg)
{
    m_AfterDraw = g_Loading->frames;
    CHECK_EQ_INT(g_Random->generated, 8);
    CHECK_EQ_INT(g_EffectRandom->generated, 2);
    return CHAIN_CONTINUE;
}

TEST(register_loads_the_five_source_slots_without_consuming_rng)
{
    M_Setup("slots");
    CHECK(Result_Ignore(Loading_Register()));
    for (size_t i = 0; i < sizeof(m_Slots) / sizeof(m_Slots[0]); i++) {
        CHECK(Anm_GetFile(m_Slots[i]) != nullptr);
    }
    CHECK(Anm_GetFile(7) == nullptr);
    CHECK(g_AsciiText->registered);
    CHECK(!g_AsciiText->active);
    CHECK(!g_Loading->done);
    CHECK_EQ_INT(g_Loading->frames, 0);
    CHECK_EQ_INT(g_Random->generated, 0);
    CHECK_EQ_INT(g_EffectRandom->generated, 0);
    M_Teardown();
}

TEST(first_calc_and_draw_run_at_their_source_priorities)
{
    M_Setup("priorities");
    CHECK(Result_Ignore(Loading_Register()));
    CHAIN_ELEM before_calc;
    CHAIN_ELEM after_calc;
    CHAIN_ELEM before_draw;
    CHAIN_ELEM after_draw;
    Chain_InitElem(&before_calc, M_BeforeCalc, nullptr);
    Chain_InitElem(&after_calc, M_AfterCalc, nullptr);
    Chain_InitElem(&before_draw, M_BeforeDraw, nullptr);
    Chain_InitElem(&after_draw, M_AfterDraw, nullptr);
    CHECK(Result_Ignore(Chain_AddCalc(&before_calc, 2)));
    CHECK(Result_Ignore(Chain_AddCalc(&after_calc, 5)));
    CHECK(Result_Ignore(Chain_AddDraw(&before_draw, 52)));
    CHECK(Result_Ignore(Chain_AddDraw(&after_draw, 54)));
    M_Frame();
    CHECK(!m_BeforeCalc && m_AfterCalc);
    CHECK_EQ_INT(m_BeforeDraw, 0);
    CHECK_EQ_INT(m_AfterDraw, 1);
    CHECK(M_Find(1, 0) == nullptr);
    CHECK(M_Find(2, 16) == nullptr);
    Chain_Remove(&before_calc);
    Chain_Remove(&after_calc);
    Chain_Remove(&before_draw);
    Chain_Remove(&after_draw);
    M_Frame();
    ANM_VM *const sig = M_Find(1, 0);
    ANM_VM *const overlay = M_Find(2, 16);
    CHECK(sig != nullptr && overlay != nullptr);
    if (sig != nullptr && overlay != nullptr) {
        CHECK(!sig->game_random);
        CHECK(overlay->game_random);
        CHECK(overlay->pos_offset.x == 480.0f);
        CHECK(overlay->pos_offset.y == 392.0f);
        CHECK_EQ_INT(overlay->layer, 22);
    }
    CHECK_EQ_INT(g_Random->generated, 8);
    CHECK_EQ_INT(g_EffectRandom->generated, 2);
    M_Teardown();
}

TEST(draw_count_reaches_180_without_restarting_sprites)
{
    M_Setup("frames");
    CHECK(Result_Ignore(Loading_Register()));
    for (int32_t i = 0; i < 179; i++) {
        M_Frame();
    }
    CHECK_EQ_INT(g_Loading->frames, 179);
    M_Frame();
    CHECK_EQ_INT(g_Loading->frames, 180);
    CHECK(M_Find(1, 0) != nullptr);
    CHECK(M_Find(2, 16) != nullptr);
    CHECK_EQ_INT(g_Random->generated, 8);
    CHECK_EQ_INT(g_EffectRandom->generated, 2);
    M_Teardown();
}

TEST(transition_signal_reaches_children_and_releases_only_its_id)
{
    M_Setup("signal");
    CHECK(Result_Ignore(Loading_Register()));
    M_Frame();
    M_Frame();
    ANM_VM *const overlay = M_Find(2, 16);
    CHECK(overlay != nullptr);
    if (overlay != nullptr) {
        const ANM_ID child_id =
            Anm_SpawnChild(overlay, ANM_SPAWN_PRIMARY_BACK, 16);
        ANM_VM *const child = Anm_Find(child_id);
        CHECK(child != nullptr);
        Ascii_StartLoadingSprite(16, (VEC3) { 1, 2, 0 });
        CHECK_EQ_INT(g_Random->generated, 8);
        CHECK_EQ_INT(g_EffectRandom->generated, 4);
        Ascii_StopLoadingSprite();
        CHECK_EQ_INT(overlay->pending_interrupt, 1);
        CHECK(child != nullptr && child->pending_interrupt == 1);
        CHECK(!overlay->removing);
        Ascii_StartLoadingSprite(16, (VEC3) { 10, 20, 0 });
        CHECK_EQ_INT(g_Random->generated, 10);
        CHECK_EQ_INT(overlay->pending_interrupt, 1);
    }
    M_Teardown();
}

TEST(remove_and_chain_shutdown_release_all_resources_and_callbacks)
{
    M_Setup("remove");
    CHECK(Result_Ignore(Loading_Register()));
    M_Frame();
    Loading_Remove();
    Loading_Remove();
    CHECK(!g_Loading->done);
    CHECK_EQ_INT(g_Loading->frames, 0);
    CHECK(!g_AsciiText->registered);
    for (size_t i = 0; i < sizeof(m_Slots) / sizeof(m_Slots[0]); i++) {
        CHECK(Anm_GetFile(m_Slots[i]) == nullptr);
    }
    M_Frame();
    CHECK_EQ_INT(g_Loading->frames, 0);
    CHECK(Result_Ignore(Loading_Register()));
    M_Frame();
    Chain_Shutdown();
    CHECK(!g_AsciiText->registered);
    CHECK(!g_Loading->done);
    for (size_t i = 0; i < sizeof(m_Slots) / sizeof(m_Slots[0]); i++) {
        CHECK(Anm_GetFile(m_Slots[i]) == nullptr);
    }
    M_Teardown();
}

TEST(each_missing_resource_cleans_up_partial_initialization)
{
    for (size_t i = 0; i < sizeof(m_Files) / sizeof(m_Files[0]); i++) {
        M_Setup(m_Files[i]);
        char *const path = TestDir_Join(m_Directory, m_Files[i]);
        CHECK(Result_Ignore(File_Remove(path)));
        Mem_Free(path);
        const RESULT result = Loading_Register();
        CHECK(!IS_OK(result));
        CHECK(strstr(result.message, m_Files[i]) != nullptr);
        Result_Ignore(result);
        CHECK(!g_Loading->done);
        CHECK(!g_AsciiText->registered);
        for (size_t n = 0; n < sizeof(m_Slots) / sizeof(m_Slots[0]); n++) {
            CHECK(Anm_GetFile(m_Slots[n]) == nullptr);
        }
        M_Frame();
        CHECK_EQ_INT(g_Loading->frames, 0);
        M_Teardown();
    }
}

TEST(paused_updates_do_not_activate_ascii_but_drawing_keeps_counting)
{
    M_Setup("paused");
    CHECK(Result_Ignore(Loading_Register()));
    Chain_SetPaused(true);
    M_Frame();
    CHECK(!g_Loading->done);
    CHECK(!g_AsciiText->active);
    CHECK_EQ_INT(g_Loading->frames, 1);
    Chain_SetPaused(false);
    M_Frame();
    CHECK(g_Loading->done);
    CHECK(g_AsciiText->active);
    CHECK_EQ_INT(g_Loading->frames, 2);
    M_Teardown();
}
