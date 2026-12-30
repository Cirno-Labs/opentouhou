#include "tests/chain_probe.h"
#include "tests/gfx_recorder.h"
#include "tests/test.h"
#include "tests/th09/th09_menu_setup.h"
#include "th09/ascii.h"
#include "th09/gui.h"
#include "th09/menu.h"
#include "th09/progress.h"
#include "th09/replay.h"
#include "th09/saves.h"
#include "th09/scene.h"
#include "th09/session.h"
#include "th09/sound.h"

#include "core/base/hook.h"
#include "core/base/log.h"
#include "core/gfx.h"
#include "stg/replay_files.h"

#include <string.h>

static const BUTTONS_SAMPLE m_Shoot = { .shoot = true };
static const BUTTONS_SAMPLE m_Bomb = { .bomb = true };
static const BUTTONS_SAMPLE m_Left = { .left = true };
static const BUTTONS_SAMPLE m_Down = { .down = true };

static void M_Start(const char *const name, const bool match)
{
    MenuSetup_Start(name);
    Saves_SetDate("26/12/19");
    MenuSetup_Run(1);
    Session_SetMode(match ? SESSION_MODE_MATCH : SESSION_MODE_STORY);
    Session_SetDifficulty(DIFFICULTY_NORMAL);
    Session_SetRound(0);
    const SCENE_EVENT_START_ARGS start = { .kind = SCENE_EVENT_START_GAME };
    Scene_NotifyWith(SCENE_EVENT_START, &start, sizeof(start));
    MenuSetup_Run(1);
    CHECK(Scene_IsOpen(SCENE_GAMEPLAY));
    Session_AddScore(SIDE_P1, 2000000);
    MenuSetup_Run(35);
}

static void M_OpenScore(void)
{
    Scene_Notify(SCENE_EVENT_SCORE_ENTRY);
    MenuSetup_Run(20);
    CHECK(Scene_IsOpen(SCENE_SCORE_ENTRY));
    CHECK(!g_Session->run.playing);
}

static void M_Stop(void)
{
    MenuSetup_Stop();
    ReplayFiles_Clear();
}

TEST(a_clear_enters_its_score_in_the_first_title_calc)
{
    M_Start("score_first_calc", false);
    const char ending[] = "@z\r\n";
    MenuSetup_WriteFile("end00.end", ending, sizeof(ending) - 1);
    MenuSetup_Remount();
    Scene_Notify(SCENE_EVENT_GAME_CLEAR);
    MenuSetup_Run(2);
    CHECK(Scene_IsOpen(SCENE_TITLE));
    CHECK(Scene_IsOpen(SCENE_SCORE_ENTRY));
    const HIGH_SCORE *const score =
        &g_Progress->high_scores[DIFFICULTY_NORMAL][CHARACTER_REIMU].entries[0];
    CHECK_EQ_INT(score->score, 200000);
    Gfx_BeginTick((GFX_COLOR) {});
    Chain_RunDraw();
    Gfx_EndTick();
    bool early_cursor = false;
    for (int32_t i = 0; i < g_AsciiText->string_count; i++) {
        const ASCII_STRING *const string = &g_AsciiText->strings[i];
        if (strcmp(string->text, "_") == 0 && string->pos.x == 394.0f
            && string->pos.y == 96.0f) {
            CHECK_EQ_INT(string->color, 0x08fff0ef);
            early_cursor = true;
        }
        CHECK((uint8_t)string->text[0] != 0x80);
    }
    CHECK(early_cursor);
    Ascii_Reset();
    MenuSetup_Run(8);
    Gfx_BeginTick((GFX_COLOR) {});
    Chain_RunDraw();
    Gfx_EndTick();
    bool found = false;
    bool found_cursor = false;
    bool found_heading = false;
    for (int32_t i = 0; i < g_AsciiText->string_count; i++) {
        const ASCII_STRING *const string = &g_AsciiText->strings[i];
        if ((uint8_t)string->text[0] == 0x80 && string->text[1] == 0) {
            uint32_t scale;
            memcpy(&scale, &string->scale_x, sizeof(scale));
            // Original's phase 9: the first name-entry draw after loading.
            CHECK_EQ_INT(scale, 0x3fb66667);
            found = true;
        }
        if (strcmp(string->text, "_") == 0 && string->pos.x == 394.0f
            && string->pos.y == 96.0f) {
            CHECK_EQ_INT(string->color, 0x4cfff0ef);
            found_cursor = true;
        }
        if (string->pos.x == 102.0f && string->pos.y == 80.0f) {
            CHECK_EQ_INT(string->color, 0x4c808080);
            found_heading = true;
        }
    }
    CHECK(found);
    CHECK(found_cursor);
    CHECK(found_heading);
    M_Stop();
}

// Counts the music pieces asked for since it was cleared.
static int32_t m_Plays;

static void M_CountPlay(void *const arg, void *const data)
{
    const char *const *const path = data;
    if (*path != nullptr) {
        m_Plays++;
    }
}

TEST(the_score_entry_opens_without_the_title_piece)
{
    M_Start("score_no_piece", false);
    m_Plays = 0;
    CHECK(Result_Log(
        Hook_Subscribe(SOUND_EVENT_MUSIC, M_CountPlay, nullptr),
        LOG_LEVEL_ERROR));
    M_OpenScore();
    Hook_Unsubscribe(SOUND_EVENT_MUSIC, M_CountPlay, nullptr);
    CHECK_EQ_INT(m_Plays, 0);
    M_Stop();
}

TEST(a_live_story_enters_its_score_then_refuses_a_replay_save)
{
    M_Start("score_entry_refuse", false);
    M_OpenScore();
    const HIGH_SCORE *const score =
        &g_Progress->high_scores[DIFFICULTY_NORMAL][CHARACTER_REIMU].entries[0];
    CHECK_EQ_INT(score->score, 200000);
    CHECK_EQ_STR(score->date, "26/12/19");
    MenuSetup_Press(m_Left);
    MenuSetup_Press(m_Shoot);
    CHECK_EQ_INT(score->name[0], ' ');
    MenuSetup_Press((BUTTONS_SAMPLE) { .right = true });
    MenuSetup_Press(m_Shoot);
    MenuSetup_Run(12);
    CHECK(Scene_IsOpen(SCENE_SCORE_ENTRY));
    CHECK(!Saves_GetSlot(0)->valid);
    MenuSetup_Press(m_Bomb);
    MenuSetup_Press(m_Shoot);
    MenuSetup_Run(2);
    CHECK(!Scene_IsOpen(SCENE_SCORE_ENTRY));
    CHECK(Scene_IsOpen(SCENE_TITLE));
    CHECK(!Saves_GetSlot(0)->valid);
    M_Stop();
}

TEST(a_match_saves_a_recording_and_confirms_before_overwriting)
{
    M_Start("save_match", true);
    M_OpenScore();
    Gfx_BeginTick((GFX_COLOR) {});
    Chain_RunDraw();
    Gfx_EndTick();
    CHECK_EQ_INT(g_AsciiText->string_count, SAVED_REPLAY_SLOT_COUNT);
    CHECK(g_AsciiText->strings[0].pos.x == 32.0f);
    CHECK(g_AsciiText->strings[0].pos.y == 90.0f);
    MenuSetup_Press(m_Shoot);
    MenuSetup_Run(12);
    CHECK(!Saves_GetSlot(0)->valid);
    MenuSetup_Press(m_Shoot);
    MenuSetup_Run(2);
    CHECK(Saves_GetSlot(0)->valid);
    CHECK(Saves_GetSlot(0)->summary.rounds[SESSION_MATCH_ROUND]);
    CHECK_EQ_STR(Saves_GetSlot(0)->summary.date, "26/12/19");
    CHECK(Result_Log(Saves_Write(), LOG_LEVEL_ERROR));
    CHECK(!Scene_IsOpen(SCENE_SCORE_ENTRY));
    // Start another live match and choose the existing slot.
    const SCENE_EVENT_START_ARGS start = { .kind = SCENE_EVENT_START_GAME };
    Scene_NotifyWith(SCENE_EVENT_START, &start, sizeof(start));
    MenuSetup_Run(35);
    M_OpenScore();
    MenuSetup_Press(m_Shoot);
    MenuSetup_Run(12);
    MenuSetup_Press(m_Shoot);
    CHECK(Scene_IsOpen(SCENE_SCORE_ENTRY));
    MenuSetup_Run(12);
    MenuSetup_Press(m_Bomb);
    MenuSetup_Run(8);
    CHECK(Scene_IsOpen(SCENE_SCORE_ENTRY));
    MenuSetup_Press(m_Bomb);
    MenuSetup_Press(m_Bomb);
    MenuSetup_Press(m_Shoot);
    MenuSetup_Run(2);
    CHECK(!Scene_IsOpen(SCENE_SCORE_ENTRY));
    M_Stop();
}

TEST(a_match_result_holds_gameplay_and_offers_the_save_flow)
{
    M_Start("match_result_save", true);
    Gui_CountRoundWin(SIDE_P1);
    Gui_ScoreRoundBonus();
    MenuSetup_Run(5);
    CHECK(g_Session->run.paused);
    const uint32_t frames = g_Session->run.frames;
    MenuSetup_Press(m_Down);
    MenuSetup_Press(m_Down);
    MenuSetup_Press(m_Shoot);
    CHECK_EQ_INT(g_Session->run.frames, frames);
    MenuSetup_Run(42);
    CHECK_EQ_INT(g_Session->run.frames, frames);
    CHECK(!g_Session->run.playing);
    CHECK(!g_Session->run.paused);
    CHECK(Scene_IsOpen(SCENE_SCORE_ENTRY));
    MenuSetup_Press(m_Shoot);
    MenuSetup_Run(12);
    MenuSetup_Press(m_Shoot);
    MenuSetup_Run(2);
    CHECK(Saves_GetSlot(0)->valid);
    CHECK(!Scene_IsOpen(SCENE_SCORE_ENTRY));
    M_Stop();
}

TEST(a_finished_match_replay_leaves_at_the_next_display_frame)
{
    M_Start("match_replay_return", true);
    Session_SetReplay(true);
    Gui_CountRoundWin(SIDE_P1);
    Gui_ScoreRoundBonus();
    MenuSetup_Run(1);
    CHECK(Scene_IsOpen(SCENE_GAMEPLAY));
    const uint32_t frames = g_Session->run.frames;
    CHECK_EQ_INT(Chain_RunCalc(), CHAIN_RUN_CONTINUE);
    CHECK(Scene_IsOpen(SCENE_GAMEPLAY));
    CHECK_EQ_INT(g_Session->run.frames, frames);
    MenuSetup_Run(1);
    CHECK(!Scene_IsOpen(SCENE_GAMEPLAY));
    CHECK(Scene_IsOpen(SCENE_TITLE));
    M_Stop();
}

TEST(a_continued_story_names_its_score_without_offering_a_replay)
{
    M_Start("continued_score", false);
    Session_Continue(3);
    Session_AddScore(SIDE_P1, 2000000);
    M_OpenScore();
    const HIGH_SCORE *const score =
        &g_Progress->high_scores[DIFFICULTY_NORMAL][CHARACTER_REIMU].entries[0];
    CHECK_EQ_INT(score->continues_used, 1);
    MenuSetup_Press(m_Shoot);
    MenuSetup_Run(3);
    CHECK(!Scene_IsOpen(SCENE_SCORE_ENTRY));
    CHECK(!Saves_GetSlot(0)->valid);
    M_Stop();
}

TEST(an_extra_score_returns_to_the_story_entry)
{
    M_Start("extra_score_return", false);
    Progress_OpenExtra(CHARACTER_KOMACHI);
    Session_SetMode(SESSION_MODE_EXTRA);
    Session_SetDifficulty(DIFFICULTY_EXTRA);
    M_OpenScore();
    MenuSetup_Press(m_Shoot);
    MenuSetup_Run(12);
    MenuSetup_Press(m_Bomb);
    MenuSetup_Press(m_Shoot);
    MenuSetup_Run(20);
    CHECK(!Scene_IsOpen(SCENE_SCORE_ENTRY));
    CHECK(Scene_IsOpen(SCENE_TITLE));
    CHECK_EQ_INT(g_Menu->help, 0);
    MenuSetup_Press(m_Shoot);
    MenuSetup_Run(10);
    CHECK(Scene_IsOpen(SCENE_SELECT));
    CHECK_EQ_INT(g_Menu->cursor, 0);
    M_Stop();
}
