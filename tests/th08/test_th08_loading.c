#include "tests/gfx_recorder.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th08/th08_anm_builder.h"
#include "tests/th08/th08_data.h"
#include "th08/anm.h"
#include "th08/loading.h"

#include "core/base/memory.h"
#include "stg/chain.h"

#define M_OP_DELETE 1
#define M_OP_SPRITE 3
#define M_OP_STOP 20
#define M_OP_LABEL 21

static char *m_Directory;

// Writes nowloading.anm: scripts 0 to 2 show sprite 0 until interrupt 1
// deletes them.
static void M_WriteAnm(void)
{
    ANM_BUILDER builder;
    AnmBuilder_Init(&builder);
    ANM_BUILDER_ANM *const anm = AnmBuilder_Add(&builder, 64, 64, "@");
    AnmBuilder_AddSprite(anm, 0, 0.0f, 0.0f, 32.0f, 32.0f);
    const uint32_t sprite = 0;
    const uint32_t interrupt = 1;
    for (int32_t id = 0; id < 3; id++) {
        const int32_t script = AnmBuilder_BeginScript(anm, id);
        AnmBuilder_Instr(anm, script, M_OP_SPRITE, 0, 0, &sprite, 1);
        AnmBuilder_Instr(anm, script, M_OP_STOP, 0, 0, nullptr, 0);
        AnmBuilder_Instr(anm, script, M_OP_LABEL, 0, 0, &interrupt, 1);
        AnmBuilder_Instr(anm, script, M_OP_DELETE, 0, 0, nullptr, 0);
        AnmBuilder_End(anm, script);
    }
    AnmBuilder_WriteFile(&builder, m_Directory, "nowloading.anm");
}

static void M_Setup(const char *const case_name)
{
    GfxRecorder_Start();
    m_Directory = TestDir_Prepare(case_name);
    M_WriteAnm();
    Th08Data_OpenFiles(m_Directory);
    Anm_Init(&g_HeapAllocator);
    Chain_Init();
    CHECK(Result_Log(Loading_Register(), LOG_LEVEL_ERROR));
    Loading_Start((VEC3) { 500.0f, 440.0f, 0.0f });
}

static void M_Teardown(void)
{
    Chain_Shutdown();
    Anm_Shutdown();
    Th08Data_Unmount();
    GfxRecorder_Stop();
    Mem_Free(m_Directory);
}

// Draws a frame and returns the quads that the sprites drew.
static int32_t M_DrawnQuads(void)
{
    Gfx_BeginTick((GFX_COLOR) {});
    Chain_RunDraw();
    Gfx_EndTick();
    return GfxRecorder_QuadCount();
}

TEST(the_sprites_show_through_a_load)
{
    M_Setup("load");
    Loading_RunLoadCalcs(3);
    CHECK_EQ_INT(M_DrawnQuads(), 3);
    Loading_Step();
    CHECK_EQ_INT(M_DrawnQuads(), 3);
    M_Teardown();
}

TEST(a_stop_before_a_load_ends_takes_its_last_calc)
{
    M_Setup("stop_before");
    Loading_Stop();
    Loading_RunLoadCalcs(3);
    CHECK_EQ_INT(M_DrawnQuads(), 0);
    M_Teardown();
}

// The title stops them after its info screens, which the original shows
// before its load starts.
TEST(a_stop_later_in_the_calc_of_a_load_takes_its_last_calc)
{
    M_Setup("stop_after");
    Loading_RunLoadCalcs(3);
    Loading_Stop();
    CHECK_EQ_INT(M_DrawnQuads(), 0);
    M_Teardown();
}

TEST(a_stop_in_a_later_calc_takes_the_next_step)
{
    M_Setup("stop_later");
    Loading_RunLoadCalcs(3);
    Loading_Step();
    Loading_Stop();
    CHECK_EQ_INT(M_DrawnQuads(), 3);
    Loading_Step();
    CHECK_EQ_INT(M_DrawnQuads(), 0);
    M_Teardown();
}
