#include "tests/gfx_recorder.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th095/th095_anm_builder.h"
#include "tests/th095/th095_data.h"
#include "tests/th095/th095_player_data.h"
#include "th095/anm.h"
#include "th095/ascii.h"
#include "th095/buttons.h"
#include "th095/game_time.h"
#include "th095/gui.h"
#include "th095/photo/print.h"
#include "th095/player.h"
#include "th095/progress.h"
#include "th095/render.h"
#include "th095/session.h"

#include "core/base/memory.h"
#include "core/gfx.h"
#include "stg/chain.h"

#include <math.h>
#include <string.h>

static const TH095_DATA_FILE m_Version = { "th095_0102a.ver", "0102a" };
static const BUTTONS_SAMPLE m_Still = {};
static const BUTTONS_SAMPLE m_Up = { .up = true };

// front.anm's scripts: the frame, the timer, the stars, the music titles
// and the demo caption. The frame's four sides show sprite
// M_SPRITE_RESTART on interrupt 2, and the music titles show sprite
// M_SPRITE_TITLE.
#define M_FRONT_SCRIPTS 19
#define M_FRONT_SPRITES 16
#define M_SCRIPT_FRAME 0
#define M_FRAME_SIDES 4
#define M_SCRIPT_MUSIC_TITLE 13
#define M_MUSIC_TITLES 5
#define M_SPRITE_RESTART 14
#define M_SPRITE_TITLE 15
#define M_DIGIT_0 4
// The timer's scripts, from the hundreds on, place its sprites 10 pixels
// apart from x 300 on, at y 8; on interrupt 7 they turn green.
#define M_SCRIPT_TIMER 4
#define M_TIMER_SPRITES 6
#define M_TIMER_X 300.0f
#define M_TIMER_ADVANCE 10.0f
#define M_TIMER_Y 8.0f
#define M_TIMER_HUNDREDS 0
#define M_TIMER_TENS 1
#define M_TIMER_ONES 2
#define M_TIMER_TENTHS 4
#define M_TIMER_HUNDREDTHS 5

static char *m_Directory;

static uint32_t M_FloatBits(const float value)
{
    uint32_t bits;
    memcpy(&bits, &value, sizeof(bits));
    return bits;
}

// Writes front.anm: each script shows sprite 0 and holds, the timer's at
// their places. Each sprite takes its own cell of 8 by 8, so that a
// quad's uv names its sprite.
static void M_WriteFront(void)
{
    ANM_BUILDER builder;
    AnmBuilder_Init(&builder);
    ANM_BUILDER_ANM *const anm = AnmBuilder_Add(&builder, 64, 64, "@");
    for (int32_t i = 0; i < M_FRONT_SPRITES; i++) {
        const float x = (float)(i % 8 * 8);
        const float y = (float)(i / 8 * 8);
        AnmBuilder_AddSprite(anm, i, x, y, 8.0f, 8.0f);
    }
    const uint32_t args[1] = { 0 };
    const uint32_t warning[1] = { 7 };
    const uint32_t green[3] = { 0x00, 0xff, 0x00 };
    const uint32_t restart[1] = { 2 };
    const uint32_t restart_sprite[1] = { M_SPRITE_RESTART };
    const uint32_t title_sprite[1] = { M_SPRITE_TITLE };
    for (int32_t i = 0; i < M_FRONT_SCRIPTS; i++) {
        const int32_t script = AnmBuilder_BeginScript(anm, i);
        const int32_t title = i - M_SCRIPT_MUSIC_TITLE;
        const bool is_title = title >= 0 && title < M_MUSIC_TITLES;
        AnmBuilder_Instr(
            anm, script, 3, 0, 0, is_title ? title_sprite : args, 1);
        if (i - M_SCRIPT_FRAME < M_FRAME_SIDES) {
            AnmBuilder_Instr(anm, script, 63, 0, 0, args, 0);
            AnmBuilder_Instr(anm, script, 64, 0, 0, restart, 1);
            AnmBuilder_Instr(anm, script, 3, 0, 0, restart_sprite, 1);
        }
        const int32_t timer = i - M_SCRIPT_TIMER;
        if (timer >= 0 && timer < M_TIMER_SPRITES) {
            const float x = M_TIMER_X + (float)timer * M_TIMER_ADVANCE;
            const uint32_t pos[3] = {
                M_FloatBits(x),
                M_FloatBits(M_TIMER_Y),
                0,
            };
            AnmBuilder_Instr(anm, script, 48, 0, 0, pos, 3);
            AnmBuilder_Instr(anm, script, 63, 0, 0, args, 0);
            AnmBuilder_Instr(anm, script, 64, 0, 0, warning, 1);
            AnmBuilder_Instr(anm, script, 52, 0, 0, green, 3);
        }
        AnmBuilder_Instr(anm, script, 63, 0, 0, args, 0);
        AnmBuilder_End(anm, script);
    }
    AnmBuilder_WriteFile(&builder, m_Directory, "front.anm");
}

// Registers Aya, her camera and the interface for level 2 scene 3, in a
// restarted run if restarted.
static void M_SetupRun(const char *const case_name, const bool restarted)
{
    m_Directory = TestDir_Prepare(case_name);
    Th095Data_WriteArchive(m_Directory, &m_Version, 1);
    Th095PlayerData_Write(m_Directory, TH095_PLAYER_SHT_SIZE);
    M_WriteFront();
    GfxRecorder_Start();
    CHECK(Result_Log(Th095Data_Mount(m_Directory), LOG_LEVEL_ERROR));
    GameTime_Resume();
    Chain_Init();
    Anm_Init(&g_HeapAllocator);
    Render_Reset();
    Progress_Reset();
    Session_Reset();
    Session_SetScene(1, 2);
    Session_StartScene();
    Session_SetRestarted(restarted);
    CHECK(Result_Log(PlayerCamera_Load(), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Player_Load(), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Gui_Load(), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Gui_Register(), LOG_LEVEL_ERROR));
    CHECK(Result_Log(PlayerCamera_Register(), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Player_Register(nullptr), LOG_LEVEL_ERROR));
}

static void M_Setup(const char *const case_name)
{
    M_SetupRun(case_name, false);
}

static void M_Teardown(void)
{
    Gui_Remove();
    Player_Remove();
    PlayerCamera_Remove();
    Chain_Shutdown();
    Anm_Shutdown();
    Th095Data_Unmount();
    GfxRecorder_Stop();
    GameTime_Resume();
    Mem_Free(m_Directory);
}

static void M_Run(const int32_t calcs, const BUTTONS_SAMPLE *const input)
{
    for (int32_t i = 0; i < calcs; i++) {
        Buttons_Latch(input);
        Buttons_Update();
        Buttons_TakeLive();
        Chain_RunCalc();
    }
}

// Draws a frame and returns the quad of the timer's sprite, or nullptr if
// it is not drawn.
static const GFX_RECORDED_QUAD *M_DrawTimer(const int32_t timer)
{
    Gfx_BeginTick((GFX_COLOR) {});
    Chain_RunDraw();
    Gfx_EndTick();
    const float x = M_TIMER_X + (float)timer * M_TIMER_ADVANCE;
    for (int32_t i = 0; i < GfxRecorder_QuadCount(); i++) {
        const GFX_RECORDED_QUAD *const quad = GfxRecorder_Quad(i);
        const GFX_VERTEX *const v = quad->vertices;
        const float middle_x = (v[0].position.x + v[1].position.x) / 2.0f;
        const float middle_y = (v[0].position.y + v[2].position.y) / 2.0f;
        const float dy = middle_y - M_TIMER_Y;
        if (fabsf(middle_x - x) <= 0.5f && fabsf(dy) <= 0.5f) {
            return quad;
        }
    }
    return nullptr;
}

// Draws a frame and returns the sprite of the timer's quad, from its cell
// of 8 by 8, or -1 if it is not drawn.
static int32_t M_TimerSprite(const int32_t timer)
{
    const GFX_RECORDED_QUAD *const quad = M_DrawTimer(timer);
    if (quad == nullptr) {
        return -1;
    }
    const VEC2 uv = quad->vertices[0].uv;
    return (int32_t)(uv.y * 8.0f + 0.25f) * 8 + (int32_t)(uv.x * 8.0f + 0.25f);
}

// Draws a frame and returns the color of the timer's quad, all zero if it
// is not drawn.
static GFX_COLOR M_TimerColor(const int32_t timer)
{
    const GFX_RECORDED_QUAD *const quad = M_DrawTimer(timer);
    return quad != nullptr ? quad->vertices[0].color : (GFX_COLOR) {};
}

static int32_t M_Digit(const int32_t timer)
{
    return M_TimerSprite(timer) - M_DIGIT_0;
}

// Updates the VM lists and counts the VMs of front.anm that show sprite.
static int32_t M_CountSprite(const int32_t sprite)
{
    Anm_Update();
    int32_t count = 0;
    for (int32_t layer = 0; layer < ANM_LAYER_COUNT; layer++) {
        const ANM_VM *vm = Anm_GetLayer(layer);
        for (; vm != nullptr; vm = vm->next_in_layer) {
            const bool front = vm->file == PHOTO_PRINT_FRONT_SLOT;
            count += front && vm->sprite == sprite ? 1 : 0;
        }
    }
    return count;
}

static bool M_HasString(const char *const text)
{
    for (int32_t i = 0; i < g_AsciiText->late_string_count; i++) {
        if (strcmp(g_AsciiText->late_strings[i].text, text) == 0) {
            return true;
        }
    }
    return false;
}

TEST(the_timer_shows_the_seconds_left_with_two_decimals)
{
    M_Setup("timer");
    Session_SetTimeLimit(1234 * 60 / 100);
    M_Run(1, &m_Still);
    // 740 frames: 12.33 seconds.
    CHECK_EQ_INT(M_Digit(M_TIMER_HUNDREDS), 0);
    CHECK_EQ_INT(M_Digit(M_TIMER_TENS), 1);
    CHECK_EQ_INT(M_Digit(M_TIMER_ONES), 2);
    CHECK_EQ_INT(M_Digit(M_TIMER_TENTHS), 3);
    CHECK_EQ_INT(M_Digit(M_TIMER_HUNDREDTHS), 3);
    M_Teardown();
}

TEST(the_timer_stays_still_without_a_time_limit)
{
    M_Setup("no_limit");
    M_Run(2, &m_Still);
    // The script's own sprite stays.
    CHECK_EQ_INT(M_TimerSprite(M_TIMER_ONES), 0);
    M_Teardown();
}

TEST(the_timer_takes_its_interrupt_as_ten_seconds_are_left)
{
    M_Setup("warning");
    Session_SetTimeLimit(10 * 60 - 1);
    M_Run(1, &m_Still);
    CHECK_EQ_INT(M_TimerColor(M_TIMER_ONES).red, 0xff);
    // The sprites take the interrupt on their next step.
    M_Run(1, &m_Still);
    for (int32_t i = 0; i < M_TIMER_SPRITES; i++) {
        const GFX_COLOR color = M_TimerColor(i);
        CHECK_EQ_INT(color.red, 0x00);
        CHECK_EQ_INT(color.green, 0xff);
    }
    M_Teardown();
}

TEST(the_timer_fades_while_aya_is_near_the_top)
{
    M_Setup("fade");
    Session_SetTimeLimit(6000);
    M_Run(1, &m_Still);
    // Aya enters over 61 calcs, then flies up to the top.
    M_Run(61, &m_Still);
    CHECK_EQ_INT(M_TimerColor(0).alpha, 0xff);
    M_Run(80, &m_Up);
    CHECK(g_Player->pos.y < 64.0f);
    CHECK_EQ_INT(M_TimerColor(0).alpha, 0x40);
    M_Teardown();
}

TEST(the_text_rows_show_the_score_photos_and_scene)
{
    M_Setup("text");
    PlayerCamera_SetPhotoLimit(5);
    Session_AddScore(1230);
    Chain_RunDraw();
    CHECK(M_HasString("HiScore 0001230"));
    CHECK(M_HasString("  Score 0001230"));
    CHECK(M_HasString("Photo 00/05"));
    CHECK(M_HasString(" 2-3"));
    M_Teardown();
}

TEST(the_frame_shows_the_music_title_in_a_new_run)
{
    M_Setup("new_run");
    CHECK_EQ_INT(M_CountSprite(M_SPRITE_TITLE), 1);
    CHECK_EQ_INT(M_CountSprite(M_SPRITE_RESTART), 0);
    M_Teardown();
}

TEST(the_frame_shows_its_restart_in_a_restarted_run)
{
    M_SetupRun("restarted_run", true);
    CHECK_EQ_INT(M_CountSprite(M_SPRITE_TITLE), 0);
    CHECK_EQ_INT(M_CountSprite(M_SPRITE_RESTART), M_FRAME_SIDES);
    M_Teardown();
}
