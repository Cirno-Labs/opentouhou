#include "tests/test.h"
#include "th06/anm.h"
#include "th06/ascii.h"
#include "th06/buttons.h"
#include "th06/game_manager.h"
#include "th06/scenes/pause.h"

#include "core/base/color.h"
#include "core/base/log.h"

#include <string.h>

static ASCII_TEXT m_AsciiText;
const ASCII_TEXT *const g_AsciiText = &m_AsciiText;
GAME_MANAGER g_GameManager;

static SCENE m_Requested;
static int32_t m_PopCount;
static uint32_t m_ShownAtRequest;
static bool m_ContinueAtRequest;
static int32_t m_StepCount;
static ANM_VM *m_Steps[16];
static int32_t m_StartCount;
static ANM_VM *m_StartVms[8];
static int32_t m_StartScripts[8];
static int32_t m_SetSprite;

static void M_Reset(void)
{
    memset(&m_AsciiText, 0, sizeof(m_AsciiText));
    memset(&g_GameManager, 0, sizeof(g_GameManager));
    memset(&g_Buttons, 0, sizeof(g_Buttons));
    m_Requested = SCENE_NONE;
    m_PopCount = 0;
    m_ShownAtRequest = 0;
    m_ContinueAtRequest = false;
    m_StepCount = 0;
    m_StartCount = 0;
    m_SetSprite = -1;
}

static void M_ClearStepCount(void)
{
    m_StepCount = 0;
}

void Scene_Pop(void)
{
    m_PopCount++;
}

void Scene_Request(const SCENE scene)
{
    m_Requested = scene;
    m_ShownAtRequest = g_GameManager.score.shown;
    m_ContinueAtRequest = g_GameManager.mode.in_continue_menu;
}

void Anm_StartScript(ANM_VM *const vm, const int32_t script)
{
    m_StartVms[m_StartCount] = vm;
    m_StartScripts[m_StartCount++] = script;
    vm->script_index = (int16_t)script;
}

bool Anm_Step(ANM_VM *const vm)
{
    m_Steps[m_StepCount++ % 16] = vm;
    return false;
}

void Anm_SetSprite(ANM_VM *const vm, const int32_t sprite)
{
    m_SetSprite = sprite;
    vm->sprite = (int16_t)sprite;
}

#define M_HIGHLIGHT COLOR_ARGB(0xff, 0xff, 0x80, 0x80)
#define M_DIM COLOR_ARGB(0x80, 0x80, 0x80, 0x80)

static CHAIN_STATUS M_Update(const uint16_t word)
{
    g_Buttons.word = word;
    const CHAIN_STATUS status = g_ScenePause.update();
    g_Buttons.word = 0;
    return status;
}

static void M_UpdateFrames(const int32_t count)
{
    for (int32_t i = 0; i < count; i++) {
        M_Update(0);
    }
}

// Opens the pause menu from the frame it pauses, with its background, and
// returns its sprites; their state counts one frame.
static ANM_VM *M_OpenPause(void)
{
    M_Reset();
    m_AsciiText.capture_background = true;
    CHECK(Result_Log(g_ScenePause.begin(SCENE_GAMEPLAY), LOG_LEVEL_ERROR));
    g_GameManager.mode.paused = 2;
    CHECK_EQ_INT(M_Update(0), CHAIN_CONTINUE);
    return m_StartVms[0];
}

static void M_ShowSprites(ANM_VM *const sprites, const int32_t count)
{
    for (int32_t i = 0; i < count; i++) {
        sprites[i].shown = true;
    }
}

// Opens the pause menu and chooses quit, which asks yes or no, at no.
static ANM_VM *M_OpenQuitQuestion(void)
{
    ANM_VM *const sprites = M_OpenPause();
    M_UpdateFrames(3);
    M_Update(BUTTONS_MASK_down);
    M_Update(BUTTONS_MASK_shoot);
    CHECK_EQ_INT(sprites[2].color, M_HIGHLIGHT);
    return sprites;
}

TEST(pause_starts_all_lines_and_falls_through_to_resume)
{
    M_Reset();
    CHECK(Result_Log(g_ScenePause.begin(SCENE_GAMEPLAY), LOG_LEVEL_ERROR));
    g_GameManager.mode.paused = 1;
    CHECK_EQ_INT(M_Update(0), CHAIN_CONTINUE);
    CHECK_EQ_INT(m_StartCount, 6);
    CHECK_EQ_INT(m_StepCount, 6);
    ANM_VM *const sprites = m_StartVms[0];
    for (int32_t i = 0; i < 6; i++) {
        CHECK(m_StartVms[i] == &sprites[i]);
        CHECK_EQ_INT(m_StartScripts[i], i + 2);
        CHECK_EQ_INT(sprites[i].pending_interrupt, i < 3 ? 1 : 0);
        CHECK(m_Steps[i] == &sprites[i]);
    }
    CHECK_EQ_INT(sprites[1].color, M_HIGHLIGHT);
    CHECK(sprites[1].scale_x == 1.7f);
    CHECK(sprites[1].pos_offset.x == -4.0f);
}

TEST(pause_capture_starts_and_steps_the_background)
{
    M_OpenPause();
    CHECK_EQ_INT(m_StartCount, 7);
    CHECK_EQ_INT(m_StartScripts[6], 0x718);
    const ANM_VM *const background = m_StartVms[6];
    CHECK_EQ_INT(m_StepCount, 7);
    CHECK(m_Steps[6] == background);
    CHECK(background->pos.x == 32.0f);
    CHECK(background->pos.y == 16.0f);
}

TEST(pause_resume_waits_four_frames_for_selection_and_twenty_to_close)
{
    ANM_VM *const sprites = M_OpenPause();
    ANM_VM *const background = m_StartVms[6];
    M_UpdateFrames(2);
    M_Update(BUTTONS_MASK_shoot);
    CHECK_EQ_INT(sprites[0].pending_interrupt, 1);
    M_Update(BUTTONS_MASK_shoot);
    CHECK_EQ_INT(background->pending_interrupt, 1);
    for (int32_t i = 0; i < 3; i++) {
        CHECK_EQ_INT(sprites[i].pending_interrupt, 2);
    }
    M_ShowSprites(sprites, 6);
    M_UpdateFrames(19);
    CHECK_EQ_INT(g_GameManager.mode.paused, 2);
    M_ClearStepCount();
    M_Update(0);
    CHECK_EQ_INT(m_PopCount, 1);
    CHECK_EQ_INT(g_GameManager.mode.paused, 0);
    CHECK_EQ_INT(m_StepCount, 7);
    for (int32_t i = 0; i < 6; i++) {
        CHECK(!sprites[i].shown);
    }
}

TEST(pause_quit_overrides_resume_and_waits_twenty_frames)
{
    ANM_VM *const sprites = M_OpenPause();
    const ANM_VM *const background = m_StartVms[6];
    M_ShowSprites(sprites, 6);
    sprites[4].shown = false;
    M_Update(BUTTONS_MASK_menu | BUTTONS_MASK_quit);
    CHECK_EQ_INT(sprites[0].pending_interrupt, 2);
    CHECK_EQ_INT(sprites[4].pending_interrupt, 0);
    CHECK_EQ_INT(background->pending_interrupt, 1);
    M_UpdateFrames(19);
    CHECK_EQ_INT(m_Requested, SCENE_NONE);
    M_ClearStepCount();
    M_Update(0);
    CHECK_EQ_INT(m_PopCount, 1);
    CHECK_EQ_INT(m_Requested, SCENE_TITLE);
    CHECK_EQ_INT(m_StepCount, 7);
}

TEST(pause_quit_confirmation_can_return_to_the_quit_choice)
{
    ANM_VM *const sprites = M_OpenQuitQuestion();
    for (int32_t i = 0; i < 6; i++) {
        CHECK_EQ_INT(sprites[i].pending_interrupt, i < 3 ? 2 : 1);
    }
    M_Update(BUTTONS_MASK_shoot);
    CHECK_EQ_INT(sprites[3].pending_interrupt, 1);
    M_UpdateFrames(2);
    CHECK_EQ_INT(sprites[5].color, M_HIGHLIGHT);
    M_Update(BUTTONS_MASK_shoot);
    for (int32_t i = 0; i < 6; i++) {
        CHECK_EQ_INT(sprites[i].pending_interrupt, i < 3 ? 1 : 2);
    }
    M_Update(0);
    CHECK_EQ_INT(sprites[2].color, M_HIGHLIGHT);
}

TEST(pause_quit_confirmation_can_select_yes)
{
    ANM_VM *const sprites = M_OpenQuitQuestion();
    M_UpdateFrames(3);
    M_Update(BUTTONS_MASK_down);
    M_Update(BUTTONS_MASK_shoot);
    CHECK_EQ_INT(sprites[4].color, M_HIGHLIGHT);
    for (int32_t i = 3; i < 6; i++) {
        CHECK_EQ_INT(sprites[i].pending_interrupt, 2);
    }
    M_UpdateFrames(19);
    CHECK_EQ_INT(m_Requested, SCENE_NONE);
    M_Update(0);
    CHECK_EQ_INT(m_PopCount, 1);
    CHECK_EQ_INT(m_Requested, SCENE_TITLE);
}

TEST(practice_continue_exits_before_replay_and_copies_score_before_request)
{
    M_Reset();
    CHECK(Result_Log(g_ScenePause.begin(SCENE_GAMEPLAY), LOG_LEVEL_ERROR));
    g_GameManager.mode.in_practice = true;
    g_GameManager.mode.in_replay = true;
    g_GameManager.mode.in_continue_menu = true;
    g_GameManager.score.value = 77;
    g_GameManager.score.shown = 12;
    M_Update(0);
    CHECK_EQ_INT(m_PopCount, 1);
    CHECK_EQ_INT(m_Requested, SCENE_SCORE_ENTRY);
    CHECK_EQ_INT(m_ShownAtRequest, 77);
    CHECK(!m_ContinueAtRequest);
    CHECK_EQ_INT(m_StepCount, 0);
}

TEST(replay_continue_requests_replay_end_before_copying_score)
{
    M_Reset();
    CHECK(Result_Log(g_ScenePause.begin(SCENE_GAMEPLAY), LOG_LEVEL_ERROR));
    g_GameManager.mode.in_replay = true;
    g_GameManager.mode.in_continue_menu = true;
    g_GameManager.score.value = 77;
    g_GameManager.score.shown = 12;
    M_Update(0);
    CHECK_EQ_INT(m_PopCount, 1);
    CHECK_EQ_INT(m_Requested, SCENE_TITLE_REPLAYS);
    CHECK_EQ_INT(m_ShownAtRequest, 12);
    CHECK_EQ_INT(g_GameManager.score.shown, 77);
    CHECK(!m_ContinueAtRequest);
    CHECK_EQ_INT(m_StepCount, 0);
}

TEST(extra_and_three_used_continues_go_to_results)
{
    for (int32_t scenario = 0; scenario < 2; scenario++) {
        M_Reset();
        CHECK(Result_Log(g_ScenePause.begin(SCENE_GAMEPLAY), LOG_LEVEL_ERROR));
        g_GameManager.mode.in_continue_menu = true;
        g_GameManager.run.difficulty = scenario == 0 ? 4 : 1;
        g_GameManager.stats.continues_used = scenario == 0 ? 0 : 3;
        g_GameManager.score.value = 123;
        M_Update(0);
        CHECK_EQ_INT(m_PopCount, 1);
        CHECK_EQ_INT(m_Requested, SCENE_SCORE_ENTRY);
        CHECK_EQ_INT(g_GameManager.score.shown, 123);
        CHECK_EQ_INT(m_StepCount, 0);
        CHECK(!g_GameManager.mode.in_continue_menu);
    }
}

// Opens the continue menu, with its background, and returns its sprites.
static ANM_VM *M_OpenContinue(void)
{
    M_Reset();
    m_AsciiText.capture_background = true;
    CHECK(Result_Log(g_ScenePause.begin(SCENE_GAMEPLAY), LOG_LEVEL_ERROR));
    g_GameManager.mode.in_continue_menu = true;
    CHECK_EQ_INT(M_Update(0), CHAIN_CONTINUE);
    return m_StartVms[0];
}

TEST(continue_starts_at_no_but_uses_the_yes_visuals_once)
{
    ANM_VM *const sprites = M_OpenContinue();
    CHECK_EQ_INT(m_StartCount, 5);
    CHECK_EQ_INT(m_StartScripts[0], 8);
    CHECK_EQ_INT(m_StartScripts[1], 9);
    CHECK_EQ_INT(m_StartScripts[2], 6);
    CHECK_EQ_INT(m_StartScripts[3], 7);
    CHECK_EQ_INT(sprites[2].color, M_HIGHLIGHT);
    CHECK_EQ_INT(sprites[3].color, M_DIM);
    CHECK_EQ_INT(m_StepCount, 5);
    M_Update(0);
    CHECK_EQ_INT(sprites[2].color, M_DIM);
    CHECK_EQ_INT(sprites[3].color, M_HIGHLIGHT);
}

TEST(continue_no_waits_thirty_frames)
{
    ANM_VM *const sprites = M_OpenContinue();
    M_UpdateFrames(27);
    M_Update(BUTTONS_MASK_shoot);
    M_Update(BUTTONS_MASK_shoot);
    CHECK_EQ_INT(sprites[0].pending_interrupt, 1);
    M_Update(BUTTONS_MASK_shoot);
    for (int32_t i = 0; i < 4; i++) {
        CHECK_EQ_INT(sprites[i].pending_interrupt, 2);
    }
}

TEST(continuing_restores_start_resources_and_preserves_totals_and_rank)
{
    ANM_VM *const sprites = M_OpenContinue();
    const ANM_VM *const background = m_StartVms[4];
    M_UpdateFrames(29);
    M_Update(BUTTONS_MASK_up);
    M_Update(BUTTONS_MASK_shoot);
    CHECK_EQ_INT(background->pending_interrupt, 1);
    M_ShowSprites(sprites, 4);
    g_GameManager.run.start_lives = 4;
    g_GameManager.run.start_bombs = 3;
    g_GameManager.stats.continues_used = 1;
    g_GameManager.score.value = 123456;
    g_GameManager.score.shown = 100000;
    g_GameManager.score.step = 120;
    g_GameManager.score.next_extend = 3;
    g_GameManager.player.graze = 88;
    g_GameManager.player.point_items = 99;
    g_GameManager.player.power = 128;
    g_GameManager.player.graze_total = 1234;
    g_GameManager.player.point_items_total = 999;
    g_GameManager.rank.value = 18;
    M_UpdateFrames(29);
    CHECK(g_GameManager.mode.in_continue_menu);
    CHECK_EQ_INT(g_GameManager.stats.continues_used, 1);
    M_ClearStepCount();
    M_Update(0);
    CHECK_EQ_INT(m_PopCount, 1);
    CHECK_EQ_INT(m_StepCount, 0);
    CHECK(!g_GameManager.mode.in_continue_menu);
    CHECK_EQ_INT(g_GameManager.stats.continues_used, 2);
    CHECK_EQ_INT(g_GameManager.score.value, 2);
    CHECK_EQ_INT(g_GameManager.score.shown, 2);
    CHECK_EQ_INT(g_GameManager.score.step, 0);
    CHECK_EQ_INT(g_GameManager.score.next_extend, 0);
    CHECK_EQ_INT(g_GameManager.player.lives, 4);
    CHECK_EQ_INT(g_GameManager.player.bombs, 3);
    CHECK_EQ_INT(g_GameManager.player.graze, 0);
    CHECK_EQ_INT(g_GameManager.player.point_items, 0);
    CHECK_EQ_INT(g_GameManager.player.power, 0);
    CHECK_EQ_INT(g_GameManager.player.graze_total, 1234);
    CHECK_EQ_INT(g_GameManager.player.point_items_total, 999);
    CHECK_EQ_INT(g_GameManager.rank.value, 18);
    CHECK_EQ_INT(m_Requested, SCENE_NONE);
    for (int32_t i = 0; i < 4; i++) {
        CHECK(!sprites[i].shown);
    }
}

TEST(giving_up_finishes_after_twenty_frames_without_stepping)
{
    ANM_VM *const sprites = M_OpenContinue();
    M_UpdateFrames(29);
    M_Update(BUTTONS_MASK_shoot);
    M_ShowSprites(sprites, 4);
    g_GameManager.score.value = 456;
    M_UpdateFrames(19);
    CHECK_EQ_INT(m_Requested, SCENE_NONE);
    M_ClearStepCount();
    M_Update(0);
    CHECK_EQ_INT(m_PopCount, 1);
    CHECK_EQ_INT(m_Requested, SCENE_SCORE_ENTRY);
    CHECK_EQ_INT(m_StepCount, 0);
    CHECK_EQ_INT(g_GameManager.score.shown, 456);
    CHECK(!g_GameManager.mode.in_continue_menu);
}

TEST(menu_draws_preserve_viewport_depth_and_copy_the_continue_digit)
{
    ANM_VM *const sprites = M_OpenContinue();
    m_AsciiText.capture_background = false;
    g_GameManager.play_area = (PLAY_RECT) { 32.75f, 16.25f, 383.5f, 447.5f };
    g_GameManager.camera.viewport.min_z = 0.25f;
    g_GameManager.camera.viewport.max_z = 0.75f;
    g_GameManager.stats.continues_used = 2;
    sprites[1].pos.x = 100.0f;
    sprites[1].scale_x = 1.5f;
    g_ScenePause.draw();
    CHECK(g_GameManager.camera.viewport.x == 32.0f);
    CHECK(g_GameManager.camera.viewport.y == 16.0f);
    CHECK(g_GameManager.camera.viewport.width == 383.0f);
    CHECK(g_GameManager.camera.viewport.height == 447.0f);
    CHECK(g_GameManager.camera.viewport.min_z == 0.25f);
    CHECK(g_GameManager.camera.viewport.max_z == 0.75f);
    CHECK(sprites[4].pos.x == 112.0f);
    CHECK_EQ_INT(m_SetSprite, 0x1c);
    g_GameManager.mode.in_continue_menu = false;
    g_GameManager.play_area.x = 40.0f;
    g_ScenePause.draw();
    CHECK(g_GameManager.camera.viewport.x == 32.0f);
    g_GameManager.mode.paused = 2;
    g_ScenePause.draw();
    CHECK(g_GameManager.camera.viewport.x == 40.0f);
}
