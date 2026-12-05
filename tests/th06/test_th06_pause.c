#include "tests/test.h"
#include "tests/th06/fakes/fake.h"
#include "th06/anm.h"
#include "th06/ascii.h"
#include "th06/buttons.h"
#include "th06/game_manager.h"
#include "th06/playfield.h"
#include "th06/scenes/pause.h"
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
static int32_t m_StepCount;
static ANM_VM *m_Steps[16];
static int32_t m_StartCount;
static ANM_VM *m_StartVms[8];
static int32_t m_StartScripts[8];

static void M_Reset(void)
{
    memset(&m_AsciiText, 0, sizeof(m_AsciiText));
    GameManager_Reset();
    Session_Reset();
    Buttons_Clear();
    m_Requested = M_NO_EVENT;
    m_PopCount = 0;
    m_ShownAtRequest = 0;
    m_StepCount = 0;
    m_StartCount = 0;
}

static void M_ClearStepCount(void)
{
    m_StepCount = 0;
}

void Scene_NotifyWith(
    const SCENE_EVENT event, const void *const payload, const size_t size)
{
    if (event == SCENE_EVENT_RESUME_GAME) {
        m_PopCount++;
        return;
    }
    m_Requested = event;
    m_ShownAtRequest = g_Session->score.shown;
}

void Scene_Notify(const SCENE_EVENT event)
{
    Scene_NotifyWith(event, nullptr, 0);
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

#define M_HIGHLIGHT COLOR_ARGB(0xff, 0xff, 0x80, 0x80)
#define M_DIM COLOR_ARGB(0x80, 0x80, 0x80, 0x80)

static CHAIN_STATUS M_Update(const uint16_t word)
{
    const BUTTONS_SAMPLE held = Buttons_FromWord(word);
    Buttons_Clear();
    Buttons_Latch(&held);
    Buttons_Update();
    const CHAIN_STATUS status = g_ScenePause.update();
    Buttons_Clear();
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
    fake_GameManager.state.mode.pause = GAME_MANAGER_PAUSE_OPEN;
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
    fake_GameManager.state.mode.pause = GAME_MANAGER_PAUSE_OPENING;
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
    CHECK_EQ_INT(g_GameManager->mode.pause, GAME_MANAGER_PAUSE_OPEN);
    M_ClearStepCount();
    M_Update(0);
    CHECK_EQ_INT(m_PopCount, 1);
    CHECK_EQ_INT(g_GameManager->mode.pause, GAME_MANAGER_PAUSE_NONE);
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
    CHECK_EQ_INT(m_Requested, M_NO_EVENT);
    M_ClearStepCount();
    M_Update(0);
    CHECK_EQ_INT(m_PopCount, 1);
    CHECK_EQ_INT(m_Requested, SCENE_EVENT_ABORT_GAME);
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
    CHECK_EQ_INT(m_Requested, M_NO_EVENT);
    M_Update(0);
    CHECK_EQ_INT(m_PopCount, 1);
    CHECK_EQ_INT(m_Requested, SCENE_EVENT_ABORT_GAME);
}

TEST(pause_draw_truncates_the_play_area_into_the_viewport)
{
    M_OpenPause();
    Playfield_SetArea((PLAY_RECT) { 40.75f, 16.25f, 383.5f, 447.5f });
    Playfield_SetFixedCamera();
    g_ScenePause.draw();
    CHECK(g_Playfield->viewport.x == 40.0f);
    CHECK(g_Playfield->viewport.width == 383.0f);
    CHECK(g_Playfield->viewport.min_z == 0.0f);
}
