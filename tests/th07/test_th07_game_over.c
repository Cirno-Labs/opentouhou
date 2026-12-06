#include "tests/gfx_recorder.h"
#include "tests/shell_fake.h"
#include "tests/test.h"
#include "tests/th07/fakes/fake.h"
#include "th07/anm.h"
#include "th07/ascii.h"
#include "th07/buttons.h"
#include "th07/game_time.h"
#include "th07/player.h"
#include "th07/playfield.h"
#include "th07/progress.h"
#include "th07/scene.h"
#include "th07/scenes/game_over.h"
#include "th07/session.h"
#include "th07/sound.h"

#include "core/base/color.h"
#include "core/base/memory.h"
#include "core/gfx.h"
#include "stg/random.h"

#include <string.h>

#define I(x) { .i = (x) }
#define INSTR(op_, mask_, ...)                                                 \
    {                                                                          \
        .opcode = (op_), .param_mask = (mask_), .args = { __VA_ARGS__ }        \
    }
#define M_UP 0x10
#define M_SHOOT 0x1
#define M_HIGHLIGHT COLOR_ARGB(0xff, 0xff, 0x80, 0x80)
#define M_DIM COLOR_ARGB(0x80, 0x80, 0x80, 0x80)

// Shows sprite 0, then sprite 1 or 2 after interrupt 1 or 2, so a quad's
// width tells the last interrupt of its sprite: 16, 4 or 6.
static ANM_INSTR m_Instrs[] = {
    INSTR(3, 0, I(0)), INSTR(20, 0), INSTR(21, 0, I(1)),
    INSTR(3, 0, I(1)), INSTR(20, 0), INSTR(21, 0, I(2)),
    INSTR(3, 0, I(2)), INSTR(20, 0), INSTR(-1, 0),
};

static ANM_SCRIPT m_Script = { m_Instrs, 9, 0 };

static void M_SetSpriteWidth(const int32_t index, const float width)
{
    ANM_SPRITE sprite = *Anm_GetSpriteEntry(index);
    sprite.width = width;
    Anm_SetSpriteEntry(index, &sprite);
}

static void M_Setup(void)
{
    Playfield_Reset();
    Session_Reset();
    Progress_Reset();
    memset(&fake_PlayerState, 0, sizeof(fake_PlayerState));
    memset(&fake_Scene, 0, sizeof(fake_Scene));
    FakeShell_Reset();
    g_FakeShell.wall_clock = 5000;
    Sound_Reset();
    GameTime_Resume();
    GfxRecorder_Start();
    Anm_Init(&g_HeapAllocator);
    CHECK(IS_OK(Anm_LoadEmptyTexture(0, 256, 256, ANM_TEXTURE_RGBA8)));
    const ANM_SPRITE sprite = {
        .x1 = 16.0f,
        .y1 = 8.0f,
        .texture_width = 256.0f,
        .texture_height = 256.0f,
        .width = 16.0f,
        .height = 8.0f,
        .scale_x = 1.0f,
        .scale_y = 1.0f,
    };
    for (int32_t i = 0; i < 0x120; i++) {
        Anm_SetSpriteEntry(i, &sprite);
    }
    M_SetSpriteWidth(1, 4.0f);
    M_SetSpriteWidth(2, 6.0f);
    for (int32_t i = 0x108; i <= 0x10c; i++) {
        Anm_SetScriptEntry(i, &m_Script);
    }
    Anm_SetScriptEntry(0x724, &m_Script);
    memset(&fake_Ascii, 0, sizeof(fake_Ascii));
    Buttons_Clear();
    Buttons_ClearPlay();
    Session_SetMaxContinues(3);
    Session_SetStage(1);
    // The sprites sit at the origin, which a full-screen area keeps in view.
    fake_Playfield.area = (PLAY_RECT) { 0.0f, 0.0f, 640.0f, 480.0f };
}

static void M_Teardown(void)
{
    Anm_Shutdown();
    Result_Ignore(Anm_DoPendingCopy());
    GfxRecorder_Stop();
}

// Runs a calc of the menu with mask newly pressed, and keeps only its
// sound events.
static CHAIN_STATUS M_Update(const uint16_t mask)
{
    Sound_Reset();
    const BUTTONS_SAMPLE held = Buttons_DecodeWord(mask);
    Buttons_Clear();
    Buttons_Latch(&held);
    // No pad holds shoot, so the shoot_focuses setting adds no focus.
    const BUTTONS_SAMPLE no_pad = {};
    FakeShell_SetDeviceInput(INPUT_DEVICE_GAMEPAD, &no_pad, sizeof(no_pad));
    FakeShell_SetDeviceInput(INPUT_DEVICE_JOYSTICK, &no_pad, sizeof(no_pad));
    Buttons_Update();
    return g_SceneGameOver.update();
}

// Opens the menu as the player does, then runs its first calc.
static void M_Open(void)
{
    GameOver_Reset();
    Session_SetOutOfLives(true);
    CHECK(Result_Log(g_SceneGameOver.begin(SCENE_GAMEPLAY), LOG_LEVEL_ERROR));
    CHECK_EQ_INT(M_Update(0), CHAIN_CONTINUE);
}

static bool M_Queued(const int32_t sound)
{
    for (int32_t i = 0; i < SOUND_QUEUE_SIZE; i++) {
        if (g_SoundEvents->queue[i] == sound) {
            return true;
        }
    }
    return false;
}

// Draws the menu and returns the number of quads, one per shown sprite.
static int32_t M_Draw(void)
{
    Gfx_BeginTick((GFX_COLOR) {});
    g_SceneGameOver.draw();
    Gfx_EndTick();
    return GfxRecorder_QuadCount();
}

static float M_Width(const int32_t quad)
{
    const GFX_VERTEX *const vertices = GfxRecorder_Quad(quad)->vertices;
    return vertices[1].position.x - vertices[0].position.x;
}

static uint32_t M_Color(const int32_t quad)
{
    const GFX_COLOR color = GfxRecorder_Quad(quad)->vertices[0].color;
    return COLOR_ARGB(color.alpha, color.red, color.green, color.blue);
}

TEST(game_over_leaves_at_once_when_it_cannot_continue)
{
    M_Setup();
    SESSION session = *g_Session;
    session.score.value = 1234;
    Session_Restore(&session);
    Session_SetPractice(true);
    M_Open();
    CHECK_EQ_INT(fake_Scene.done_count, 1);
    CHECK(!g_Session->run.out_of_lives);
    CHECK_EQ_INT(fake_Scene.last_request, SCENE_EVENT_ENTER_SCORE);
    CHECK_EQ_INT(g_Session->score.shown, 1234);
    Session_SetPractice(false);
    Session_SetReplay(true);
    M_Update(0);
    CHECK_EQ_INT(fake_Scene.last_request, SCENE_EVENT_REPLAY_END);
    Session_SetReplay(false);
    session = *g_Session;
    session.stats.continues_used = 3;
    Session_Restore(&session);
    M_Update(0);
    CHECK_EQ_INT(fake_Scene.last_request, SCENE_EVENT_ENTER_SCORE);
    session = *g_Session;
    session.stats.continues_used = 0;
    Session_Restore(&session);
    Session_SetDifficulty(DIFFICULTY_PHANTASM);
    fake_Scene.last_request = (SCENE_EVENT)-1;
    M_Update(0);
    CHECK_EQ_INT(fake_Scene.last_request, SCENE_EVENT_ENTER_SCORE);
    CHECK_EQ_INT(fake_Scene.done_count, 4);
    M_Teardown();
}

TEST(game_over_opens_on_give_up_after_a_frame_of_continue)
{
    M_Setup();
    SESSION session = *g_Session;
    session.stats.continues_used = 1;
    Session_Restore(&session);
    M_Open();
    CHECK_EQ_INT(g_SoundEvents->pause, SOUND_PAUSE_MUSIC);
    CHECK_EQ_INT(g_Progress->play_stats.play_seconds, 5);
    // The counter shows first, then the five sprites.
    CHECK_EQ_INT(M_Draw(), 6);
    for (int32_t i = 1; i < 6; i++) {
        CHECK(M_Width(i) == 4.0f);
    }
    CHECK_EQ_INT(M_Color(3), M_HIGHLIGHT);
    CHECK_EQ_INT(M_Color(4), M_DIM);
    M_Update(0);
    M_Draw();
    CHECK_EQ_INT(M_Color(4), M_HIGHLIGHT);
    CHECK_EQ_INT(fake_Scene.done_count, 0);
    M_Teardown();
}

TEST(game_over_give_up_waits_thirty_frames_then_shows_the_result)
{
    M_Setup();
    SESSION session = *g_Session;
    session.score.value = 99;
    Session_Restore(&session);
    M_Open();
    for (int32_t i = 0; i < 29; i++) {
        M_Update(M_SHOOT);
        CHECK(!M_Queued(SOUND_OK));
    }
    M_Update(M_SHOOT);
    CHECK(M_Queued(SOUND_OK));
    for (int32_t i = 0; i < 19; i++) {
        M_Update(0);
    }
    CHECK_EQ_INT(fake_Scene.done_count, 0);
    M_Update(0);
    CHECK_EQ_INT(fake_Scene.done_count, 1);
    CHECK_EQ_INT(fake_Scene.last_request, SCENE_EVENT_ENTER_SCORE);
    CHECK(!g_Session->run.out_of_lives);
    CHECK_EQ_INT(g_Session->score.shown, 99);
    // The play clock restarted at 5000.
    const uint32_t played = g_Progress->play_stats.play_seconds;
    g_FakeShell.wall_clock = 6000;
    Progress_AddPlayTime();
    CHECK_EQ_INT(g_Progress->play_stats.play_seconds, played + 1);
    M_Teardown();
}

TEST(game_over_continue_resets_the_run_and_counts_the_continue)
{
    M_Setup();
    SESSION session = *g_Session;
    session.stats.continues_used = 1;
    session.score.value = 5000;
    session.score.step = 7;
    session.run.start_lives = 4;
    Session_Restore(&session);
    Session_SetDifficulty(2);
    Session_SetShotIndex(3);
    session = *g_Session;
    session.player.graze = 10;
    session.player.point_items = 11;
    session.player.point_items_total = 12;
    Session_Restore(&session);
    Session_SetPower(64.0f);
    session = *g_Session;
    session.player.extends = 2;
    session.cherry.offset = 321;
    session.cherry.value = 40000;
    Session_Restore(&session);
    fake_PlayerState.shot_type.bombs = 3.0f;
    M_Open();
    for (int32_t i = 0; i < 30; i++) {
        M_Update(0);
    }
    M_Update(M_UP);
    CHECK(M_Queued(SOUND_PLAYER_SHOT));
    const int32_t generated = g_Random->generated;
    M_Update(M_SHOOT);
    CHECK(M_Queued(SOUND_OK));
    for (int32_t i = 0; i < 30; i++) {
        M_Update(0);
    }
    CHECK_EQ_INT(fake_Scene.done_count, 1);
    CHECK(!g_Session->run.out_of_lives);
    CHECK_EQ_INT(g_Session->stats.continues_used, 2);
    CHECK_EQ_INT(g_Session->score.value, 2);
    CHECK_EQ_INT(g_Session->score.shown, 2);
    CHECK_EQ_INT(g_Session->score.step, 0);
    CHECK(g_Session->player.lives == 4.0f);
    CHECK(g_Session->player.bombs == 3.0f);
    CHECK_EQ_INT(g_Random->generated - generated, 8);
    CHECK_EQ_INT(g_Session->player.graze, 0);
    CHECK_EQ_INT(g_Session->player.point_items, 0);
    CHECK_EQ_INT(g_Session->player.point_items_total, 0);
    CHECK(g_Session->player.power == 0.0f);
    CHECK_EQ_INT(g_Session->player.extends, 0);
    CHECK_EQ_INT(g_Session->player.next_extend_items, 50);
    CHECK_EQ_INT(g_Session->cherry.value, 321);
    CHECK_EQ_INT(g_Progress->play_stats.counts[2].plays[0], 1);
    CHECK_EQ_INT(g_Progress->play_stats.counts[2].plays[4], 1);
    CHECK_EQ_INT(g_Progress->play_stats.counts[6].plays[4], 1);
    CHECK_EQ_INT(g_Progress->play_stats.counts[2].continues, 1);
    CHECK_EQ_INT(g_Progress->play_stats.counts[6].continues, 1);
    CHECK_EQ_INT(g_SoundEvents->pause, SOUND_RESUME_MUSIC);
    CHECK_EQ_INT(fake_Scene.request_count, 0);
    M_Teardown();
}
