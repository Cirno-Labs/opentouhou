#include "tests/gfx_recorder.h"
#include "tests/shell_fake.h"
#include "tests/test.h"
#include "tests/th07/fakes/fake.h"
#include "th07/anm.h"
#include "th07/ascii.h"
#include "th07/buttons.h"
#include "th07/game_manager.h"
#include "th07/game_time.h"
#include "th07/gui.h"
#include "th07/playfield.h"
#include "th07/progress.h"
#include "th07/scene.h"
#include "th07/scenes/pause.h"
#include "th07/session.h"
#include "th07/sound.h"

#include "core/base/color.h"
#include "core/base/memory.h"
#include "core/gfx.h"

#include <string.h>

#define I(x) { .i = (x) }
#define INSTR(op_, mask_, ...)                                                 \
    {                                                                          \
        .opcode = (op_), .param_mask = (mask_), .args = { __VA_ARGS__ }        \
    }
#define M_UP 0x10
#define M_DOWN 0x20
#define M_SHOOT 0x1
#define M_MENU 0x8
#define M_QUIT 0x200
#define M_RETRY 0x4000
#define M_HIGHLIGHT COLOR_ARGB(0xff, 0xff, 0x80, 0x80)
#define M_DIM COLOR_ARGB(0x80, 0x80, 0x80, 0x80)
#define M_PAUSE_DIM COLOR_ARGB(0x80, 0x30, 0x30, 0x30)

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

// Sets up the menu's world, drawing to the recorder when renderer is set.
static void M_SetUpWith(const bool renderer)
{
    GameManager_Reset();
    Session_Reset();
    Progress_Reset();
    memset(&fake_GuiState, 0, sizeof(fake_GuiState));
    memset(&fake_Scene, 0, sizeof(fake_Scene));
    FakeShell_Reset();
    g_FakeShell.wall_clock = 5000;
    Sound_Reset();
    GameTime_Resume();
    if (renderer) {
        GfxRecorder_Start();
    }
    Anm_Init(&g_HeapAllocator);
    if (renderer) {
        CHECK(IS_OK(Anm_LoadEmptyTexture(0, 256, 256, ANM_TEXTURE_RGBA8)));
    }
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
    for (int32_t i = 0xfe; i <= 0x107; i++) {
        Anm_SetScriptEntry(i, &m_Script);
    }
    Anm_SetScriptEntry(0x724, &m_Script);
    memset(&fake_Ascii, 0, sizeof(fake_Ascii));
    Buttons_Clear();
    Buttons_ClearPlay();
    fake_GameManager.state.mode.pause = GAME_MANAGER_PAUSE_OPEN;
    Session_SetStage(1);
    // The sprites sit at the origin, which a full-screen area keeps in view.
    fake_Playfield.area = (PLAY_RECT) { 0.0f, 0.0f, 640.0f, 480.0f };
}

static void M_Setup(void)
{
    M_SetUpWith(true);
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
    const BUTTONS_SAMPLE held = Buttons_FromWord(mask);
    Buttons_Clear();
    Buttons_Latch(&held);
    Buttons_Update(false);
    return g_ScenePause.update();
}

static void M_Wait(const int32_t count)
{
    for (int32_t i = 0; i < count; i++) {
        M_Update(0);
    }
}

// Opens the menu as gameplay does, then runs its first calc.
static CHAIN_STATUS M_Open(void)
{
    Pause_Reset();
    CHECK(Result_Log(g_ScenePause.begin(SCENE_GAMEPLAY), LOG_LEVEL_ERROR));
    return M_Update(0);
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
    g_ScenePause.draw();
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

// Opens the pause menu and waits until it takes input.
static void M_OpenReady(void)
{
    CHECK_EQ_INT(M_Open(), CHAIN_CONTINUE);
    M_Wait(3);
}

TEST(pause_opens_ten_lines_and_runs_resume_at_once)
{
    M_Setup();
    Session_SetDifficulty(2);
    M_SetSpriteWidth(0x10f, 10.0f);
    CHECK_EQ_INT(M_Open(), CHAIN_CONTINUE);
    CHECK_EQ_INT(M_Draw(), 8);
    for (int32_t i = 0; i < 7; i++) {
        CHECK(M_Width(i) == (i < 4 ? 4.0f : 16.0f));
    }
    CHECK(M_Width(7) == 10.0f);
    CHECK_EQ_INT(M_Color(1), COLOR_WHITE);
    CHECK_EQ_INT(M_Color(2), M_PAUSE_DIM);
    CHECK_EQ_INT(M_Color(3), M_PAUSE_DIM);
    CHECK(Anm_SetPendingCopy(4, (GFX_RECT) {}, (GFX_RECT) {}));
    M_Teardown();
}

TEST(pause_keeps_the_practice_and_score_lines_when_they_apply)
{
    M_Setup();
    Session_SetPractice(true);
    Session_SetScoreDisabled(true);
    M_Open();
    CHECK_EQ_INT(M_Draw(), 10);
    M_Teardown();
}

TEST(pause_navigation_waits_four_frames_and_wraps_through_retry)
{
    M_Setup();
    M_Open();
    M_Wait(2);
    M_Update(M_UP);
    CHECK(!M_Queued(SOUND_PLAYER_SHOT));
    M_Update(M_UP);
    CHECK(M_Queued(SOUND_PLAYER_SHOT));
    M_Update(0);
    M_Draw();
    CHECK_EQ_INT(M_Color(3), COLOR_WHITE);
    M_Update(M_UP);
    M_Update(0);
    M_Draw();
    CHECK_EQ_INT(M_Color(2), COLOR_WHITE);
    M_Update(M_DOWN);
    M_Update(M_DOWN);
    M_Update(0);
    M_Draw();
    CHECK_EQ_INT(M_Color(1), COLOR_WHITE);
    M_Update(M_UP | M_DOWN);
    M_Update(0);
    M_Draw();
    CHECK_EQ_INT(M_Color(2), COLOR_WHITE);
    M_Teardown();
}

TEST(pause_in_a_replay_skips_and_freezes_retry)
{
    M_Setup();
    Session_SetReplay(true);
    M_OpenReady();
    M_Draw();
    CHECK(M_Width(2) == 4.0f);
    CHECK(M_Width(3) == 16.0f);
    M_Update(M_UP);
    M_Update(0);
    M_Draw();
    CHECK_EQ_INT(M_Color(2), COLOR_WHITE);
    M_Update(M_DOWN);
    M_Update(0);
    M_Draw();
    CHECK_EQ_INT(M_Color(1), COLOR_WHITE);
    M_Update(M_RETRY);
    CHECK(!M_Queued(SOUND_OK));
    M_Teardown();
}

TEST(pause_resume_closes_after_twenty_frames)
{
    M_Setup();
    M_OpenReady();
    CHECK_EQ_INT(M_Update(M_SHOOT), CHAIN_CONTINUE);
    CHECK(M_Queued(SOUND_OK));
    M_Draw();
    for (int32_t i = 0; i < 4; i++) {
        CHECK(M_Width(i) == 6.0f);
    }
    M_Wait(19);
    CHECK_EQ_INT(g_GameManager->mode.pause, GAME_MANAGER_PAUSE_OPEN);
    M_Update(0);
    CHECK_EQ_INT(fake_Scene.pop_count, 1);
    CHECK_EQ_INT(g_GameManager->mode.pause, GAME_MANAGER_PAUSE_NONE);
    CHECK_EQ_INT(g_SoundEvents->pause, SOUND_RESUME_MUSIC);
    // The play clock restarted at 5000.
    const uint32_t played = g_Progress->play_stats.play_seconds;
    g_FakeShell.wall_clock = 6000;
    Progress_AddPlayTime();
    CHECK_EQ_INT(g_Progress->play_stats.play_seconds, played + 1);
    CHECK_EQ_INT(fake_Scene.request_count, 0);
    fake_GameManager.state.mode.pause = GAME_MANAGER_PAUSE_OPENING;
    CHECK_EQ_INT(M_Draw(), 0);
    M_Teardown();
}

// Resumes from the pause menu and returns the pause event of the calc
// that closes it.
static SOUND_PAUSE_CHANGE M_Resume(void)
{
    M_OpenReady();
    M_Update(M_SHOOT);
    M_Wait(19);
    M_Update(0);
    return g_SoundEvents->pause;
}

TEST(pause_resume_keeps_stage_6_music_off_for_300_frames)
{
    M_Setup();
    Session_SetStage(6);
    fake_GuiState.frames = 299;
    CHECK(M_Resume() != SOUND_RESUME_MUSIC);
    fake_GameManager.state.mode.pause = GAME_MANAGER_PAUSE_OPEN;
    fake_GuiState.frames = 300;
    CHECK_EQ_INT(M_Resume(), SOUND_RESUME_MUSIC);
    M_Teardown();
}

TEST(pause_quit_confirms_and_requests_the_title)
{
    M_Setup();
    M_OpenReady();
    M_Update(M_DOWN);
    M_Update(M_SHOOT);
    CHECK(M_Queued(SOUND_OK));
    M_Draw();
    for (int32_t i = 4; i < 7; i++) {
        CHECK(M_Width(i) == 4.0f);
    }
    M_Wait(3);
    M_Draw();
    CHECK_EQ_INT(M_Color(5), M_DIM);
    CHECK_EQ_INT(M_Color(6), M_HIGHLIGHT);
    M_Update(M_UP);
    CHECK(M_Queued(SOUND_PLAYER_SHOT));
    M_Update(M_SHOOT);
    CHECK(M_Queued(SOUND_OK));
    M_Draw();
    CHECK_EQ_INT(M_Color(5), M_HIGHLIGHT);
    M_Wait(19);
    CHECK_EQ_INT(fake_Scene.request_count, 0);
    M_Update(0);
    CHECK_EQ_INT(fake_Scene.last_request, SCENE_EVENT_ABORT_GAME);
    CHECK_EQ_INT(g_GameManager->mode.pause, GAME_MANAGER_PAUSE_NONE);
    CHECK(g_SoundEvents->pause != SOUND_RESUME_MUSIC);
    M_Teardown();
}

TEST(pause_retry_confirms_and_requests_a_retry)
{
    M_Setup();
    M_OpenReady();
    M_Update(M_UP);
    M_Update(M_SHOOT);
    M_Wait(3);
    M_Update(M_SHOOT);
    M_Update(0);
    M_Draw();
    CHECK_EQ_INT(M_Color(3), COLOR_WHITE);
    M_Wait(2);
    M_Update(M_SHOOT);
    M_Wait(3);
    M_Update(M_DOWN);
    M_Update(M_SHOOT);
    M_Wait(19);
    CHECK_EQ_INT(fake_Scene.request_count, 0);
    M_Update(0);
    CHECK_EQ_INT(fake_Scene.last_request, SCENE_EVENT_RETRY);
    M_Teardown();
}

TEST(pause_menu_quit_and_retry_buttons_act_at_once)
{
    M_Setup();
    M_Open();
    M_Update(M_MENU);
    CHECK(M_Queued(SOUND_OK));
    CHECK_EQ_INT(M_Draw(), 8);
    for (int32_t i = 0; i < 8; i++) {
        CHECK(M_Width(i) == 6.0f);
    }
    M_Update(M_QUIT);
    CHECK(M_Queued(SOUND_OK));
    M_Update(M_RETRY);
    CHECK(!M_Queued(SOUND_OK));
    M_Wait(19);
    CHECK_EQ_INT(fake_Scene.last_request, SCENE_EVENT_ABORT_GAME);
    M_Teardown();
}

TEST(pause_retry_pressed_again_restarts_its_wait)
{
    M_Setup();
    M_Open();
    M_Update(M_RETRY);
    M_Wait(9);
    M_Update(M_RETRY);
    M_Wait(19);
    CHECK_EQ_INT(fake_Scene.request_count, 0);
    M_Update(0);
    CHECK_EQ_INT(fake_Scene.last_request, SCENE_EVENT_RETRY);
    M_Teardown();
}

static uint32_t M_TexturePixel(const int32_t x, const int32_t y)
{
    const IMAGE *const image = GfxRecorder_TextureImage(Anm_GetTexture(4));
    const uint8_t *const pixel = &image->pixels[(y * image->width + x) * 4];
    return (uint32_t)pixel[0] << 24 | (uint32_t)pixel[1] << 16
        | (uint32_t)pixel[2] << 8 | pixel[3];
}

TEST(pause_capture_copies_the_play_area_scaled_to_the_sprite)
{
    M_Setup();
    IMAGE screen = Image_Create(640, 480, &g_HeapAllocator);
    for (int32_t y = 0; y < 480; y++) {
        for (int32_t x = 0; x < 640; x++) {
            const bool play_area = x >= 32 && x < 416 && y >= 16 && y < 464;
            const uint32_t rgba = play_area ? 0xff0000ffu : 0x0000ffffu;
            for (int32_t c = 0; c < 4; c++) {
                screen.pixels[(y * 640 + x) * 4 + c] =
                    (uint8_t)(rgba >> (24 - c * 8));
            }
        }
    }
    GfxRecorder_SetScreen(&screen);
    Image_Free(&screen);
    CHECK(IS_OK(Anm_LoadEmptyTexture(4, 512, 512, ANM_TEXTURE_RGBA8)));
    fake_Ascii.state.capture_background = true;
    ANM_SPRITE sprite = *Anm_GetSpriteEntry(0);
    sprite.x0 = 3.0f;
    sprite.y0 = 5.0f;
    sprite.width = 400.0f;
    sprite.height = 500.0f;
    Anm_SetSpriteEntry(0, &sprite);
    CHECK_EQ_INT(M_Open(), CHAIN_CONTINUE);
    CHECK(IS_OK(Anm_DoPendingCopy()));
    CHECK_EQ_INT(GfxRecorder_ReadCount(), 1);
    CHECK_EQ_INT(M_TexturePixel(3, 5), 0xff0000ff);
    CHECK_EQ_INT(M_TexturePixel(502, 5), 0xff0000ff);
    CHECK_EQ_INT(M_TexturePixel(3, 404), 0xff0000ff);
    CHECK_EQ_INT(M_TexturePixel(502, 404), 0xff0000ff);
    CHECK_EQ_INT(M_TexturePixel(2, 5), 0);
    CHECK_EQ_INT(M_TexturePixel(503, 5), 0);
    CHECK_EQ_INT(M_TexturePixel(3, 4), 0);
    CHECK_EQ_INT(M_TexturePixel(3, 405), 0);
    CHECK_EQ_INT(M_Draw(), 9);
    const GFX_VERTEX *const corners = GfxRecorder_Quad(0)->vertices;
    // The 400 x 500 background centers on the play area's corner.
    CHECK(corners[0].position.x == 32.0f - 200.0f);
    CHECK(corners[0].position.y == 16.0f - 250.0f);
    M_Teardown();
}

TEST(pause_retries_opening_while_a_copy_is_pending)
{
    M_Setup();
    fake_Ascii.state.capture_background = true;
    CHECK(Anm_SetPendingCopy(4, (GFX_RECT) {}, (GFX_RECT) {}));
    M_Open();
    // The sprites wait unstepped, so none has taken its interrupt.
    CHECK_EQ_INT(M_Draw(), 8);
    CHECK(M_Width(0) == 16.0f);
    Result_Ignore(Anm_DoPendingCopy());
    M_Update(0);
    M_Draw();
    CHECK(M_Width(1) == 4.0f);
    M_Teardown();
}

TEST(pause_without_a_renderer_opens_with_no_copy)
{
    M_SetUpWith(false);
    fake_Ascii.state.capture_background = true;
    M_Open();
    CHECK(Anm_SetPendingCopy(4, (GFX_RECT) {}, (GFX_RECT) {}));
    Anm_Shutdown();
    Result_Ignore(Anm_DoPendingCopy());
}
