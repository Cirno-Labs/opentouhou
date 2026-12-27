#include "tests/gfx_recorder.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th095/th095_data.h"
#include "tests/th095/th095_player_data.h"
#include "th095/anm.h"
#include "th095/ascii.h"
#include "th095/buttons.h"
#include "th095/game_time.h"
#include "th095/photo/print.h"
#include "th095/player.h"
#include "th095/progress.h"
#include "th095/render.h"
#include "th095/session.h"

#include "core/base/memory.h"
#include "stg/chain.h"

static const TH095_DATA_FILE m_Version = { "th095_0102a.ver", "0102a" };
static const BUTTONS_SAMPLE m_Still = {};

static char *m_Directory;

// Registers Aya and the print; Aya enters over 61 calcs.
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
    Progress_Reset();
    Session_Reset();
    Session_StartScene();
    CHECK(Result_Log(PlayerCamera_Load(), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Player_Load(), LOG_LEVEL_ERROR));
    CHECK(Result_Log(PhotoPrint_Register(), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Player_Register(), LOG_LEVEL_ERROR));
}

static void M_Teardown(void)
{
    PhotoPrint_Remove();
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
        Chain_RunCalc();
    }
}

static PHOTO_SCORE M_Photo(const int32_t score, const uint32_t flags)
{
    return (PHOTO_SCORE) {
        .score = score,
        .distance_rate = 1.7f,
        .flags = flags,
    };
}

// Updates the VM lists and returns the first VM of file running script,
// or nullptr.
static const ANM_VM *M_FindScript(const int32_t file, const int32_t script)
{
    Anm_Update();
    for (int32_t layer = 0; layer < ANM_LAYER_COUNT; layer++) {
        const ANM_VM *vm = Anm_GetLayer(layer);
        for (; vm != nullptr; vm = vm->next_in_layer) {
            if (vm->file == file && vm->script_index == script) {
                return vm;
            }
        }
    }
    return nullptr;
}

TEST(the_print_shows_on_the_first_frame_and_play_goes_on_after_the_last)
{
    M_Setup("print");
    M_Run(61);
    const PHOTO_SCORE photo = M_Photo(500, PHOTO_SCORE_TARGET);
    PhotoPrint_Show(1, (VEC3) { 0.0f, 200.0f, 0.0f }, 80, 60, &photo);
    M_Run(1);
    CHECK(M_FindScript(PHOTO_PRINT_ANM_SLOT, 2) == nullptr);
    CHECK(PhotoPrint_IsCaptureFrame());
    CHECK(g_AsciiText->hides_late_strings);
    M_Run(1);
    CHECK(!g_AsciiText->hides_late_strings);
    const ANM_VM *const print = M_FindScript(PHOTO_PRINT_ANM_SLOT, 2);
    CHECK(print != nullptr);
    CHECK(print->sprite_width == 80.0f);
    CHECK(print->sprite_height == 60.0f);
    CHECK(print->pos_offset.x == 320.0f);
    CHECK_EQ_INT(g_PhotoPrint->shutter, PHOTO_PRINT_SHUTTER_SHOWING);
    M_Run(34);
    CHECK_EQ_INT(g_PhotoPrint->shutter, PHOTO_PRINT_SHUTTER_CLOSED);
    CHECK_EQ_INT(g_Session->score, 500);
    M_Teardown();
}

TEST(a_blank_photo_prints_64_by_48_outside_the_album)
{
    M_Setup("blank");
    M_Run(61);
    const PHOTO_SCORE photo = {};
    const int32_t slot = PHOTO_PRINT_UNNUMBERED;
    PhotoPrint_Show(slot, (VEC3) { 0.0f, 200.0f, 0.0f }, 0, 0, &photo);
    M_Run(2);
    const ANM_VM *const print = M_FindScript(PHOTO_PRINT_ANM_SLOT, 2 * slot);
    CHECK(print != nullptr);
    CHECK(print->sprite_width == 64.0f);
    CHECK(print->sprite_height == 48.0f);
    M_Teardown();
}
