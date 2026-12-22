#include "tests/gfx_recorder.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th10/th10_anm_builder.h"
#include "tests/th10/th10_data.h"
#include "th10/anm.h"
#include "th10/ascii.h"
#include "th10/game_time.h"
#include "th10/loading.h"
#include "th10/render.h"

#include "core/base/memory.h"
#include "core/gfx.h"
#include "stg/chain.h"

#define M_SIG_SLOT 1
#define M_SIG_LAYER 15
#define M_FRONT_SLOT 6
#define M_BULLET_SLOT 7

static const TH10_DATA_FILE m_Version = { "th10_0100a.ver", "0100a" };

static const char *const m_Files[] = {
    "sig.anm",     "ascii.anm", "text.anm",
    "capture.anm", "front.anm", "bullet.anm",
};

static char *m_Directory;

// Writes each ANM file that the loading screen loads, all with scripts 0
// to 6 that show sprite 0.
static void M_WriteFiles(void)
{
    ANM_BUILDER builder;
    AnmBuilder_Init(&builder);
    ANM_BUILDER_ANM *const anm = AnmBuilder_Add(&builder, 64, 64, "@");
    AnmBuilder_AddSprite(anm, 0, 0.0f, 0.0f, 32.0f, 32.0f);
    const uint32_t args[1] = { 0 };
    for (int32_t id = 0; id <= 6; id++) {
        const int32_t script = AnmBuilder_BeginScript(anm, id);
        AnmBuilder_Instr(anm, script, 3, 0, 0, args, 1);
        AnmBuilder_Instr(anm, script, 63, 0, 0, args, 0);
        AnmBuilder_End(anm, script);
    }
    for (size_t i = 0; i < sizeof(m_Files) / sizeof(m_Files[0]); i++) {
        AnmBuilder_WriteFile(&builder, m_Directory, m_Files[i]);
    }
}

static void M_Setup(const char *const case_name)
{
    m_Directory = TestDir_Prepare(case_name);
    Th10Data_WriteArchive(m_Directory, &m_Version, 1);
    M_WriteFiles();
    GfxRecorder_Start();
    CHECK(Result_Log(Th10Data_Mount(m_Directory), LOG_LEVEL_ERROR));
    GameTime_Resume();
    Chain_Init();
    Anm_Init(&g_HeapAllocator);
    Render_Reset();
    // Without audio, the sounds fail to load with a warning.
    CHECK(Result_Log(Loading_Register(), LOG_LEVEL_ERROR));
}

static void M_Teardown(void)
{
    Chain_Shutdown();
    Anm_Shutdown();
    Th10Data_Unmount();
    GfxRecorder_Stop();
    Mem_Free(m_Directory);
}

static void M_Draw(void)
{
    Gfx_BeginTick((GFX_COLOR) {});
    Chain_RunDraw();
    Gfx_EndTick();
}

// Counts the VMs of the primary list that run a script of the file in
// slot on layer.
static int32_t M_CountVms(const int32_t slot, const int32_t layer)
{
    Anm_UpdatePrimary();
    int32_t count = 0;
    for (const ANM_VM *vm = Anm_GetLayer(layer); vm != nullptr;
         vm = vm->next_in_layer) {
        count += vm->file == slot;
    }
    return count;
}

TEST(register_loads_the_files_in_one_go)
{
    M_Setup("register");
    CHECK(Anm_GetFile(M_SIG_SLOT) != nullptr);
    CHECK(Anm_GetFile(ASCII_SLOT) != nullptr);
    CHECK(Anm_GetFile(ASCII_CAPTURE_SLOT) != nullptr);
    CHECK(Anm_GetFile(0) != nullptr);
    CHECK(Anm_GetFile(M_FRONT_SLOT) != nullptr);
    CHECK(Anm_GetFile(M_BULLET_SLOT) != nullptr);
    CHECK(!Loading_IsDone());
    CHECK(!g_AsciiText->active);
    CHECK_EQ_INT(Loading_GetFrames(), 0);
    M_Teardown();
}

TEST(the_calc_activates_the_ascii_elements_once)
{
    M_Setup("calc");
    Chain_RunCalc();
    CHECK(Loading_IsDone());
    CHECK(g_AsciiText->active);
    Chain_RunCalc();
    CHECK(Loading_IsDone());
    M_Teardown();
}

TEST(the_draw_starts_the_sprites_once_and_counts_its_frames)
{
    M_Setup("draw");
    M_Draw();
    CHECK_EQ_INT(Loading_GetFrames(), 1);
    CHECK_EQ_INT(M_CountVms(M_SIG_SLOT, M_SIG_LAYER), 1);
    const ANM_VM *const ascii = Anm_Find(g_AsciiText->loading_sprite);
    CHECK(ascii != nullptr);
    CHECK_EQ_INT(ascii->file, ASCII_SLOT);
    CHECK(ascii->pos.x == 480.0f && ascii->pos.y == 392.0f);
    const ANM_ID ascii_id = g_AsciiText->loading_sprite;
    for (int32_t i = 0; i < 4; i++) {
        M_Draw();
    }
    CHECK_EQ_INT(Loading_GetFrames(), 5);
    CHECK_EQ_INT(M_CountVms(M_SIG_SLOT, M_SIG_LAYER), 1);
    CHECK_EQ_INT(g_AsciiText->loading_sprite, ascii_id);
    M_Teardown();
}

TEST(freeing_sig_anm_removes_its_sprite)
{
    M_Setup("free_sig");
    M_Draw();
    CHECK_EQ_INT(M_CountVms(M_SIG_SLOT, M_SIG_LAYER), 1);
    Anm_Free(M_SIG_SLOT);
    M_Draw();
    CHECK_EQ_INT(M_CountVms(M_SIG_SLOT, M_SIG_LAYER), 0);
    M_Teardown();
}
