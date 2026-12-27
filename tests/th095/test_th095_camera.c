#include "tests/gfx_recorder.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th095/th095_data.h"
#include "tests/th095/th095_player_data.h"
#include "th095/anm.h"
#include "th095/buttons.h"
#include "th095/game_time.h"
#include "th095/photo/print.h"
#include "th095/player.h"
#include "th095/render.h"
#include "th095/session.h"

#include "core/base/memory.h"
#include "core/gfx.h"
#include "stg/chain.h"

#include <math.h>

static const TH095_DATA_FILE m_Version = { "th095_0102a.ver", "0102a" };
static char *m_Directory;

static const BUTTONS_SAMPLE m_Still = {};
static const BUTTONS_SAMPLE m_Photo = { .photo = true };
static const BUTTONS_SAMPLE m_PhotoRight = { .photo = true, .right = true };
static const BUTTONS_SAMPLE m_PhotoAim = { .photo = true, .aim = true };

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
    Session_Reset();
    Session_StartScene();
    CHECK(Result_Log(PhotoPrint_Register(), LOG_LEVEL_ERROR));
    CHECK(Result_Log(PlayerCamera_Register(), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Player_Register(), LOG_LEVEL_ERROR));
}

static void M_Teardown(void)
{
    Player_Remove();
    PlayerCamera_Remove();
    PhotoPrint_Remove();
    Chain_Shutdown();
    Anm_Shutdown();
    Th095Data_Unmount();
    GfxRecorder_Stop();
    GameTime_Resume();
    Mem_Free(m_Directory);
}

// Runs calcs with input held.
static void M_Run(const int32_t calcs, const BUTTONS_SAMPLE *const input)
{
    for (int32_t i = 0; i < calcs; i++) {
        Buttons_Latch(input);
        Buttons_Update();
        Buttons_TakeLive();
        Chain_RunCalc();
    }
}

// Draws a frame and returns the alpha of the shutter's flash, or -1 if it
// is not drawn.
static int M_FlashAlpha(void)
{
    Gfx_BeginTick((GFX_COLOR) {});
    Chain_RunDraw();
    Gfx_EndTick();
    for (int32_t i = 0; i < GfxRecorder_QuadCount(); i++) {
        const GFX_VERTEX *const vertex = &GfxRecorder_Quad(i)->vertices[0];
        if (vertex->color.red == 0xff && vertex->color.green == 0xaf
            && vertex->color.blue == 0xcf) {
            return vertex->color.alpha;
        }
    }
    return -1;
}

// Updates the list of photo.anm's VMs and returns whether one runs
// script.
static bool M_IsRunning(const int32_t script)
{
    Anm_Update();
    for (int32_t layer = 0; layer < ANM_LAYER_COUNT; layer++) {
        const ANM_VM *vm = Anm_GetLayer(layer);
        for (; vm != nullptr; vm = vm->next_in_layer) {
            if (vm->file == PHOTO_PRINT_ANM_SLOT
                && vm->script_index == script) {
                return true;
            }
        }
    }
    return false;
}

// Runs Aya's entry, then charges the camera to full.
static void M_ChargeFully(void)
{
    M_Run(61, &m_Still);
    M_Run(400, &m_Still);
    CHECK(g_PlayerCamera->charge == 1.0f);
}

TEST(the_camera_starts_tracking_at_half_charge)
{
    M_Setup("register");
    CHECK_EQ_INT(g_PlayerCamera->state, PLAYER_CAMERA_TRACKING);
    CHECK(g_PlayerCamera->charge == 0.5f);
    CHECK(
        g_PlayerCamera->finder_pos.x == 0.0f
        && g_PlayerCamera->finder_pos.y == 400.0f);
    CHECK_EQ_INT(g_PhotoPrint->shutter, PHOTO_PRINT_SHUTTER_CLOSED);
    CHECK(M_IsRunning(0x16));
    CHECK(M_IsRunning(0x17));
    M_Teardown();
}

TEST(without_a_target_the_viewfinder_leads_above_aya)
{
    M_Setup("no_target");
    M_Run(300, &m_Still);
    const VEC3 aya = g_Player->pos;
    CHECK(fabsf(g_PlayerCamera->finder_pos.x - aya.x) < 0.5f);
    CHECK(fabsf(g_PlayerCamera->finder_pos.y - (aya.y - 64.0f)) < 0.5f);
    M_Teardown();
}

TEST(the_viewfinder_turns_around_aya_toward_the_target)
{
    M_Setup("target");
    M_Run(60, &m_Still);
    const VEC3 target = { g_Player->pos.x + 100.0f, g_Player->pos.y, 0.0f };
    PlayerCamera_SetTarget(&target);
    M_Run(300, &m_Still);
    // Aya settles after the target is set: the viewfinder sits on the line
    // from where she is to the target.
    const VEC3 aya = g_Player->pos;
    const float dx = g_PlayerCamera->finder_pos.x - aya.x;
    const float dy = g_PlayerCamera->finder_pos.y - aya.y;
    const float slope = (target.y - aya.y) / (target.x - aya.x);
    CHECK(dx > 46.0f && dx < 49.0f);
    CHECK(fabsf(dy - dx * slope) < 0.05f);
    PlayerCamera_SetTarget(nullptr);
    M_Run(60, &m_Still);
    CHECK(fabsf(g_PlayerCamera->finder_pos.x - aya.x) < 0.5f);
    CHECK(fabsf(g_PlayerCamera->finder_pos.y - (aya.y - 64.0f)) < 0.5f);
    M_Teardown();
}

TEST(the_charge_ramps_up_once_aya_is_alive)
{
    M_Setup("charge");
    M_Run(60, &m_Still);
    CHECK(g_PlayerCamera->charge == 0.5f);
    M_Run(1, &m_Still);
    CHECK(g_PlayerCamera->charge == 0.5f + 0.000625f);
    M_Run(1, &m_Still);
    const float second = 1.0f / 800.0f / 60.0f + 0.000625f;
    CHECK(g_PlayerCamera->charge == 0.5f + 0.000625f + second);
    M_Teardown();
}

TEST(the_charge_ramps_for_60_frames_then_cruises)
{
    M_Setup("ramp");
    M_Run(60, &m_Still);
    float charge = g_PlayerCamera->charge;
    for (int32_t frame = 0; frame < 60; frame++) {
        const float rate = (float)frame * 1.0f / 800.0f / 60.0f;
        charge += (rate + 0.000625f) * 1.0f;
    }
    M_Run(60, &m_Still);
    CHECK(g_PlayerCamera->charge == charge);
    M_Run(1, &m_Still);
    CHECK(g_PlayerCamera->charge == charge + 0.001875f);
    M_Teardown();
}

TEST(the_viewfinder_eases_to_64_above_aya)
{
    M_Setup("tracking");
    M_Run(61, &m_Still);
    CHECK(g_PlayerCamera->finder_pos.y == (336.0f - 400.0f) * 0.4f + 400.0f);
    M_Run(100, &m_Still);
    CHECK(fabsf(g_PlayerCamera->finder_pos.y - 336.0f) < 0.001f);
    M_Teardown();
}

TEST(the_charge_shows_once_the_camera_is_60_frames_old)
{
    M_Setup("charge_ui");
    M_Run(61 + 59, &m_Still);
    CHECK(!M_IsRunning(0x20));
    M_Run(1, &m_Still);
    CHECK(M_IsRunning(0x20));
    CHECK(!M_IsRunning(0x1f));
    M_Teardown();
}

TEST(photo_and_aim_held_for_5_frames_ramp_the_faster_charge)
{
    M_Setup("focus");
    M_Run(61, &m_Still);
    M_Run(4, &m_PhotoAim);
    float charge = g_PlayerCamera->charge;
    // From the 5th frame the ramp grows over 70 frames, then cruises.
    for (int32_t frames = 5; frames <= 72; frames++) {
        float rate = 0.005f;
        if (frames < 70) {
            const float ramp = (float)frames * 3.0f / 800.0f;
            rate = ramp / 70.0f + 0.00125f;
        }
        charge += rate * 1.0f;
        M_Run(1, &m_PhotoAim);
        CHECK(g_PlayerCamera->charge == charge);
    }
    M_Run(200, &m_PhotoAim);
    CHECK(g_PlayerCamera->charge == 1.0f);
    M_Teardown();
}

TEST(photo_at_full_charge_aims_the_viewfinder_and_slows_the_game)
{
    M_Setup("aim");
    M_ChargeFully();
    const float y = g_PlayerCamera->finder_pos.y;
    M_Run(1, &m_Photo);
    CHECK_EQ_INT(g_PlayerCamera->state, PLAYER_CAMERA_CHARGING);
    CHECK(M_IsRunning(0x1c)); // the viewfinder's middle
    CHECK(GameTime_GetSpeed() == 0.25f);
    M_Run(1, &m_PhotoRight);
    CHECK(g_PlayerCamera->finder_pos.x == 3.3f);
    CHECK(g_Player->pos.x == 0.0f);
    CHECK(g_PlayerCamera->finder_pos.y == y);
    M_Teardown();
}

TEST(letting_go_of_photo_takes_it_and_holds_play_until_the_shutter_ends)
{
    M_Setup("take");
    PlayerCamera_SetPhotoLimit(2);
    M_ChargeFully();
    M_Run(3, &m_Photo);
    M_Run(1, &m_Still);
    CHECK_EQ_INT(g_PlayerCamera->state, PLAYER_CAMERA_CAPTURED);
    CHECK_EQ_INT(g_PlayerCamera->photos_taken, 1);
    CHECK(g_PlayerCamera->charge == 0.0f);
    CHECK(GameTime_GetSpeed() == 1.0f);
    // Aya alone in the frame: a score, but no scoring photo.
    const uint32_t self = PHOTO_SCORE_SELF | PHOTO_SCORE_NO_BULLETS;
    CHECK_EQ_INT(g_PlayerCamera->photo.flags, self);
    CHECK_EQ_INT(g_PlayerCamera->photo.score, 120);
    CHECK_EQ_INT(g_PlayerCamera->photos, 0);
    CHECK_EQ_INT(g_PhotoPrint->shutter, PHOTO_PRINT_SHUTTER_OPEN);
    CHECK(Anm_IsPhotoCapturing());
    CHECK(!PhotoPrint_IsCaptureFrame());
    const int32_t aya_frames = g_Player->state_timer.current;
    M_Run(1, &m_Still);
    CHECK_EQ_INT(g_PhotoPrint->shutter, PHOTO_PRINT_SHUTTER_OPEN);
    CHECK(PhotoPrint_IsCaptureFrame());
    M_Run(1, &m_Still);
    CHECK_EQ_INT(g_PhotoPrint->shutter, PHOTO_PRINT_SHUTTER_SHOWING);
    CHECK(!Anm_IsPhotoCapturing());
    CHECK(!PhotoPrint_IsCaptureFrame());
    CHECK(Anm_IsPhotoHeld());
    CHECK_EQ_INT(M_FlashAlpha(), -1);
    // The flash starts on the shutter's second frame, drawn from the next.
    M_Run(2, &m_Still);
    CHECK_EQ_INT(M_FlashAlpha(), 0xc0);
    M_Run(31, &m_Still);
    CHECK_EQ_INT(g_PhotoPrint->shutter, PHOTO_PRINT_SHUTTER_SHOWING);
    CHECK_EQ_INT(g_Player->state_timer.current, aya_frames);
    M_Run(1, &m_Still);
    CHECK_EQ_INT(g_PhotoPrint->shutter, PHOTO_PRINT_SHUTTER_CLOSED);
    CHECK_EQ_INT(g_Player->state_timer.current, aya_frames + 1);
    CHECK_EQ_INT(g_Session->score, 0);
    M_Teardown();
}

TEST(the_last_photo_disables_the_camera_and_stops_aya)
{
    M_Setup("last");
    M_ChargeFully();
    M_Run(1, &m_Photo);
    M_Run(1, &m_Still);
    CHECK_EQ_INT(g_PlayerCamera->state, PLAYER_CAMERA_DISABLED);
    CHECK_EQ_INT(g_Player->state, PLAYER_PHOTOS_DONE);
    CHECK(g_PlayerCamera->charge == 0.0f);
    M_Teardown();
}

TEST(a_charge_that_runs_out_takes_a_blank_photo_and_gives_half_back)
{
    M_Setup("blank");
    PlayerCamera_SetPhotoLimit(2);
    M_ChargeFully();
    for (int32_t i = 0;
         i < 400 && g_PlayerCamera->state != PLAYER_CAMERA_CAPTURED; i++) {
        M_Run(1, &m_Photo);
    }
    CHECK_EQ_INT(g_PlayerCamera->state, PLAYER_CAMERA_CAPTURED);
    CHECK(g_PlayerCamera->charge == 0.5f);
    CHECK_EQ_INT(g_PlayerCamera->photos_taken, 0);
    CHECK_EQ_INT(g_PhotoPrint->shutter, PHOTO_PRINT_SHUTTER_OPEN);
    M_Run(4, &m_Still);
    CHECK_EQ_INT(g_PhotoPrint->shutter, PHOTO_PRINT_SHUTTER_SHOWING);
    CHECK_EQ_INT(M_FlashAlpha(), -1);
    M_Teardown();
}
