#include "tests/test.h"
#include "th06/anm.h"
#include "th06/ascii.h"
#include "th06/buttons.h"
#include "th06/game_time.h"
#include "th06/gui.h"
#include "th06/playfield.h"
#include "th06/scenes/game_over.h"
#include "th06/session.h"

#include "core/base/color.h"
#include "core/base/log.h"

#include <string.h>

// Marks that no scene event was notified.
#define M_NO_EVENT ((SCENE_EVENT) - 1)

static ASCII_TEXT m_AsciiText;
const ASCII_TEXT *const g_AsciiText = &m_AsciiText;

static SCENE_EVENT m_Requested;
static int32_t m_PopCount;
static uint32_t m_ShownAtRequest;
static bool m_ContinueAtRequest;
static int32_t m_StepCount;
static ANM_VM *m_Steps[16];
static int32_t m_StartCount;
static ANM_VM *m_StartVms[8];
static int32_t m_StartScripts[8];
static int32_t m_SetSprite;
static uint32_t m_RedrawnValues; // a bit per GUI_HUD_VALUE

static void M_Reset(void)
{
    memset(&m_AsciiText, 0, sizeof(m_AsciiText));
    GameTime_Freeze(false);
    Playfield_Reset();
    Session_Reset();
    Buttons_Clear();
    m_Requested = M_NO_EVENT;
    m_RedrawnValues = 0;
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

void Scene_NotifyWith(
    const SCENE_EVENT event, const void *const payload, const size_t size)
{
    if (event == SCENE_EVENT_DONE) {
        m_PopCount++;
        return;
    }
    m_Requested = event;
    m_ShownAtRequest = g_Session->score.shown;
    m_ContinueAtRequest = g_Session->run.out_of_lives;
}

void Scene_Notify(const SCENE_EVENT event)
{
    Scene_NotifyWith(event, nullptr, 0);
}

// Shows no scene open: the test runs no driver.
bool Scene_IsOpen(const SCENE scene)
{
    return false;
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

void Gui_RedrawHudValue(const GUI_HUD_VALUE value)
{
    m_RedrawnValues |= 1u << value;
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
    const BUTTONS_SAMPLE held = Buttons_DecodeWord(word);
    Buttons_Clear();
    Buttons_Latch(&held);
    Buttons_Update();
    const CHAIN_STATUS status = g_SceneGameOver.update();
    Buttons_Clear();
    return status;
}

static void M_UpdateFrames(const int32_t count)
{
    for (int32_t i = 0; i < count; i++) {
        M_Update(0);
    }
}

TEST(practice_continue_exits_before_replay_and_copies_score_before_request)
{
    M_Reset();
    CHECK(Result_Log(g_SceneGameOver.begin(SCENE_GAMEPLAY), LOG_LEVEL_ERROR));
    Session_SetPractice(true);
    Session_SetReplay(true);
    Session_SetOutOfLives(true);
    SESSION session = *g_Session;
    session.score.value = 77;
    session.score.shown = 12;
    Session_Restore(&session);
    M_Update(0);
    CHECK_EQ_INT(m_PopCount, 1);
    CHECK_EQ_INT(m_Requested, SCENE_EVENT_ENTER_SCORE);
    CHECK_EQ_INT(m_ShownAtRequest, 77);
    CHECK(!m_ContinueAtRequest);
    CHECK_EQ_INT(m_StepCount, 0);
}

TEST(replay_continue_requests_replay_end_before_copying_score)
{
    M_Reset();
    CHECK(Result_Log(g_SceneGameOver.begin(SCENE_GAMEPLAY), LOG_LEVEL_ERROR));
    Session_SetReplay(true);
    Session_SetOutOfLives(true);
    SESSION session = *g_Session;
    session.score.value = 77;
    session.score.shown = 12;
    Session_Restore(&session);
    M_Update(0);
    CHECK_EQ_INT(m_PopCount, 1);
    CHECK_EQ_INT(m_Requested, SCENE_EVENT_REPLAY_END);
    CHECK_EQ_INT(m_ShownAtRequest, 12);
    CHECK_EQ_INT(g_Session->score.shown, 77);
    CHECK(!m_ContinueAtRequest);
    CHECK_EQ_INT(m_StepCount, 0);
}

TEST(extra_and_three_used_continues_go_to_results)
{
    for (int32_t scenario = 0; scenario < 2; scenario++) {
        M_Reset();
        CHECK(
            Result_Log(g_SceneGameOver.begin(SCENE_GAMEPLAY), LOG_LEVEL_ERROR));
        Session_SetOutOfLives(true);
        Session_SetDifficulty(scenario == 0 ? 4 : 1);
        SESSION session = *g_Session;
        session.stats.continues_used = scenario == 0 ? 0 : 3;
        session.score.value = 123;
        Session_Restore(&session);
        M_Update(0);
        CHECK_EQ_INT(m_PopCount, 1);
        CHECK_EQ_INT(m_Requested, SCENE_EVENT_ENTER_SCORE);
        CHECK_EQ_INT(g_Session->score.shown, 123);
        CHECK_EQ_INT(m_StepCount, 0);
        CHECK(!g_Session->run.out_of_lives);
    }
}

// Opens the continue menu, with its background, and returns its sprites.
static ANM_VM *M_OpenContinue(void)
{
    M_Reset();
    m_AsciiText.capture_background = true;
    CHECK(Result_Log(g_SceneGameOver.begin(SCENE_GAMEPLAY), LOG_LEVEL_ERROR));
    Session_SetOutOfLives(true);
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
    M_OpenContinue();
    const ANM_VM *const background = m_StartVms[4];
    M_UpdateFrames(29);
    M_Update(BUTTONS_MASK_up);
    M_Update(BUTTONS_MASK_shoot);
    CHECK_EQ_INT(background->pending_interrupt, 1);
    SESSION session = *g_Session;
    session.run.start_lives = 4;
    session.run.start_bombs = 3;
    session.stats.continues_used = 1;
    session.score.value = 123456;
    session.score.shown = 100000;
    session.score.step = 120;
    session.score.next_extend = 3;
    session.player.graze = 88;
    session.player.point_items = 99;
    Session_Restore(&session);
    Session_SetPower(128);
    session = *g_Session;
    session.player.graze_total = 1234;
    session.player.point_items_total = 999;
    Session_Restore(&session);
    Session_SetRank(18);
    M_UpdateFrames(29);
    CHECK(g_Session->run.out_of_lives);
    CHECK_EQ_INT(g_Session->stats.continues_used, 1);
    M_ClearStepCount();
    M_Update(0);
    CHECK_EQ_INT(m_PopCount, 1);
    CHECK_EQ_INT(m_StepCount, 0);
    CHECK(!g_Session->run.out_of_lives);
    CHECK_EQ_INT(g_Session->stats.continues_used, 2);
    CHECK_EQ_INT(g_Session->score.value, 2);
    CHECK_EQ_INT(g_Session->score.shown, 2);
    CHECK_EQ_INT(g_Session->score.step, 0);
    CHECK_EQ_INT(g_Session->score.next_extend, 0);
    CHECK_EQ_INT(g_Session->player.lives, 4);
    CHECK_EQ_INT(g_Session->player.bombs, 3);
    CHECK_EQ_INT(g_Session->player.graze, 0);
    CHECK_EQ_INT(g_Session->player.point_items, 0);
    CHECK_EQ_INT(g_Session->player.power, 0);
    CHECK_EQ_INT(g_Session->player.graze_total, 1234);
    CHECK_EQ_INT(g_Session->player.point_items_total, 999);
    CHECK_EQ_INT(g_Session->rank.value, 18);
    CHECK_EQ_INT(m_RedrawnValues, (1u << GUI_HUD_VALUE_COUNT) - 1);
    CHECK_EQ_INT(m_Requested, M_NO_EVENT);
}

TEST(giving_up_finishes_after_twenty_frames_without_stepping)
{
    M_OpenContinue();
    M_UpdateFrames(29);
    M_Update(BUTTONS_MASK_shoot);
    SESSION session = *g_Session;
    session.score.value = 456;
    Session_Restore(&session);
    M_UpdateFrames(19);
    CHECK_EQ_INT(m_Requested, M_NO_EVENT);
    M_ClearStepCount();
    M_Update(0);
    CHECK_EQ_INT(m_PopCount, 1);
    CHECK_EQ_INT(m_Requested, SCENE_EVENT_ENTER_SCORE);
    CHECK_EQ_INT(m_StepCount, 0);
    CHECK_EQ_INT(g_Session->score.shown, 456);
    CHECK(!g_Session->run.out_of_lives);
}

TEST(menu_draws_preserve_viewport_depth_and_copy_the_continue_digit)
{
    ANM_VM *const sprites = M_OpenContinue();
    m_AsciiText.capture_background = false;
    Playfield_SetArea((PLAY_RECT) { 32.75f, 16.25f, 383.5f, 447.5f });
    Playfield_SetFixedCamera();
    SESSION session = *g_Session;
    session.stats.continues_used = 2;
    Session_Restore(&session);
    sprites[1].pos.x = 100.0f;
    sprites[1].scale_x = 1.5f;
    g_SceneGameOver.draw();
    CHECK(g_Playfield->viewport.x == 32.0f);
    CHECK(g_Playfield->viewport.y == 16.0f);
    CHECK(g_Playfield->viewport.width == 383.0f);
    CHECK(g_Playfield->viewport.height == 447.0f);
    CHECK(g_Playfield->viewport.min_z == 0.0f);
    CHECK(g_Playfield->viewport.max_z == 0.5f);
    CHECK(sprites[4].pos.x == 112.0f);
    CHECK_EQ_INT(m_SetSprite, 0x1c);
}
