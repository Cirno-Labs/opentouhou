#include "tests/gfx_recorder.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th095/th095_anm_builder.h"
#include "tests/th095/th095_data.h"
#include "th095/anm.h"
#include "th095/ascii.h"
#include "th095/game_time.h"
#include "th095/loading.h"

#include "core/base/assert.h"
#include "core/base/memory.h"
#include "stg/chain.h"

static const TH095_DATA_FILE m_Version = { "th095_0102a.ver", "0102a" };
static char *m_Directory;

// Writes an ANM file of one sprite whose scripts show it and stop.
static void M_WriteAnm(const char *const name, const int32_t scripts)
{
    ANM_BUILDER builder;
    AnmBuilder_Init(&builder);
    ANM_BUILDER_ANM *const anm = AnmBuilder_Add(&builder, 64, 64, "@");
    AnmBuilder_AddSprite(anm, 0, 0.0f, 0.0f, 16.0f, 16.0f);
    for (int32_t i = 0; i < scripts; i++) {
        const int32_t script = AnmBuilder_BeginScript(anm, i);
        const uint32_t args[1] = { 0 };
        AnmBuilder_Instr(anm, script, 3, 0, 0, args, 1);
        AnmBuilder_Instr(anm, script, 63, 0, 0, args, 0);
        AnmBuilder_End(anm, script);
    }
    AnmBuilder_WriteFile(&builder, m_Directory, name);
}

static void M_Setup(const char *const case_name)
{
    m_Directory = TestDir_Prepare(case_name);
    Th095Data_WriteArchive(m_Directory, &m_Version, 1);
    M_WriteAnm("nowloading.anm", 3);
    M_WriteAnm("text.anm", 1);
    M_WriteAnm("ascii.anm", 1);
    M_WriteAnm("capture.anm", 1);
    GfxRecorder_Start();
    CHECK(Result_Log(Th095Data_Mount(m_Directory), LOG_LEVEL_ERROR));
    GameTime_Resume();
    Chain_Init();
    Anm_Init(&g_HeapAllocator);
}

static void M_Teardown(void)
{
    Chain_Shutdown();
    Anm_Shutdown();
    Th095Data_Unmount();
    GfxRecorder_Stop();
    Mem_Free(m_Directory);
}

// Lists the VMs in their layers and returns those of layer 0 in list
// order, up to count, and their number.
static int32_t M_Sprites(ANM_VM **const out, const int32_t count)
{
    Anm_Update();
    int32_t n = 0;
    for (ANM_VM *vm = Anm_GetLayer(0); vm != nullptr; vm = vm->next_in_layer) {
        if (n < count) {
            out[n] = vm;
        }
        n++;
    }
    return n;
}

TEST(start_shows_the_three_sprites_at_the_corner)
{
    M_Setup("start");
    CHECK(Result_Log(Loading_Register(), LOG_LEVEL_ERROR));
    ANM_VM *sprites[3];
    ASSERT(M_Sprites(sprites, 3) == 3);
    for (int32_t i = 0; i < 3; i++) {
        CHECK_EQ_INT(sprites[i]->script_index, i);
        CHECK(sprites[i]->pos_offset.x == 500.0f);
        CHECK(sprites[i]->pos_offset.y == 440.0f);
    }
    CHECK(Anm_GetFile(0) != nullptr);
    CHECK(Anm_GetFile(ASCII_SLOT) != nullptr);
    M_Teardown();
}

TEST(hide_sends_the_fade_out_once)
{
    M_Setup("hide");
    CHECK(Result_Log(Loading_Register(), LOG_LEVEL_ERROR));
    ANM_VM *sprites[3];
    ASSERT(M_Sprites(sprites, 3) == 3);
    Loading_StopSprites();
    for (int32_t i = 0; i < 3; i++) {
        CHECK_EQ_INT(sprites[i]->pending_interrupt, 1);
        sprites[i]->pending_interrupt = 0;
    }
    Loading_StopSprites();
    for (int32_t i = 0; i < 3; i++) {
        CHECK_EQ_INT(sprites[i]->pending_interrupt, 0);
    }
    M_Teardown();
}
