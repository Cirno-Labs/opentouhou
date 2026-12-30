#include "tests/test.h"
#include "tests/th10/th10_menu_setup.h"
#include "th10/anm.h"
#include "th10/ascii.h"
#include "th10/menu.h"
#include "th10/player.h"
#include "th10/progress.h"
#include "th10/saves.h"
#include "th10/scene.h"
#include "th10/scenes/gameplay.h"
#include "th10/scenes/scores.h"
#include "th10/session.h"
#include "th10/sound.h"
#include "th10/strings.h"

#include "core/base/hook.h"
#include "core/base/log.h"
#include "core/host.h"
#include "core/vfs.h"

#include <string.h>

#define M_ENTRY_START 0
// The calcs that the select takes from the last press to the stage.
#define M_LAUNCH_TICKS 120
// Bounds the calcs from the stage's start to the player's last death.
#define M_DEATH_TICKS 600
// Counts the calcs from the press on a row to the last calc of the game
// over: the rows close 12 calcs after the press, and the original's main
// task switches to the row's scene as the calc after that begins.
#define M_LEAVE_TICKS 13
// Outlasts each wait of the game over and the score entry: before ok,
// before the score entry opens, before it takes a name, and before the
// game over leaves.
#define M_WAIT_TICKS 13

static const BUTTONS_SAMPLE m_Shoot = { .shoot = true };
static const BUTTONS_SAMPLE m_Bomb = { .bomb = true };
static const BUTTONS_SAMPLE m_Up = { .up = true };
static const BUTTONS_SAMPLE m_Down = { .down = true };
static const BUTTONS_SAMPLE m_Left = { .left = true };

// Starts Reimu A on Easy from the title, takes all lives but the last,
// runs into shots until the game over opens and puts points on the score.
static void M_StartGameOver(const char *const case_name, const int32_t points)
{
    MenuSetup_Start(case_name);
    MenuSetup_OpenMenu();
    MenuSetup_Choose(M_ENTRY_START);
    MenuSetup_Press(m_Up);
    MenuSetup_PressTo(m_Shoot, MENU_SCREEN_CHARACTER);
    MenuSetup_PressTo(m_Shoot, MENU_SCREEN_SHOT_TYPE);
    MenuSetup_Press(m_Shoot);
    for (int32_t i = 0; i < M_LAUNCH_TICKS && !Scene_IsOpen(SCENE_GAMEPLAY);
         i++) {
        MenuSetup_Run(1);
    }
    CHECK(Scene_IsOpen(SCENE_GAMEPLAY));
    Session_LoseLife();
    Session_LoseLife();
    for (int32_t i = 0; i < M_DEATH_TICKS && !Scene_IsOpen(SCENE_GAME_OVER);
         i++) {
        Player_CheckHit(g_Player->pos, (VEC3) { 8.0f, 8.0f, 0.0f });
        MenuSetup_Run(1);
    }
    CHECK(Scene_IsOpen(SCENE_GAME_OVER));
    // Adds the points only now: in play, a score that reaches an extend
    // gives a life.
    Session_AddScore(points);
    MenuSetup_Run(M_WAIT_TICKS);
    MenuSetup_Press(m_Shoot);
    MenuSetup_Run(2 * M_WAIT_TICKS);
}

// Tells whether a VM of the secondary list runs the capture, the copy of
// the play area behind the game over.
static bool M_HasCapture(void)
{
    const ANM_SCRIPT *const script =
        &Anm_GetFile(ASCII_CAPTURE_SLOT)->scripts[0];
    const ANM_VM *vm = Anm_GetLayer(ANM_LAYER_SECONDARY);
    for (; vm != nullptr; vm = vm->next_in_layer) {
        if (vm->script == script) {
            return true;
        }
    }
    return false;
}

// Returns the queued string that shows text, or nullptr.
static const ASCII_STRING *M_FindString(const char *const text)
{
    for (int32_t i = 0; i < g_AsciiText->string_count; i++) {
        if (strcmp(g_AsciiText->strings[i].text, text) == 0) {
            return &g_AsciiText->strings[i];
        }
    }
    return nullptr;
}

static const HIGH_SCORE *M_GetBest(void)
{
    const SCORE_RECORD *const record = Progress_GetRecord(CHARACTER_REIMU, 0);
    return &record->high_scores[DIFFICULTY_EASY][0];
}

typedef struct {
    int32_t count;
    // Holds the path of the last request, nullptr for a stop.
    const char *last;
} M_MUSIC_LOG;

static void M_LogMusic(void *const arg, void *const data)
{
    M_MUSIC_LOG *const log = arg;
    log->count++;
    log->last = *(const char *const *)data;
}

TEST(the_game_over_music_starts_in_the_calc_of_the_last_death)
{
    MenuSetup_Start("game_over_music");
    MenuSetup_OpenMenu();
    MenuSetup_Choose(M_ENTRY_START);
    MenuSetup_Press(m_Up);
    MenuSetup_PressTo(m_Shoot, MENU_SCREEN_CHARACTER);
    MenuSetup_PressTo(m_Shoot, MENU_SCREEN_SHOT_TYPE);
    MenuSetup_Press(m_Shoot);
    for (int32_t i = 0; i < M_LAUNCH_TICKS && !Scene_IsOpen(SCENE_GAMEPLAY);
         i++) {
        MenuSetup_Run(1);
    }
    Session_LoseLife();
    Session_LoseLife();
    M_MUSIC_LOG log = {};
    CHECK(Result_Log(
        Hook_Subscribe(SOUND_EVENT_MUSIC, M_LogMusic, &log), LOG_LEVEL_ERROR));
    for (int32_t i = 0; i < M_DEATH_TICKS && !g_Player->out_of_lives; i++) {
        Player_CheckHit(g_Player->pos, (VEC3) { 8.0f, 8.0f, 0.0f });
        MenuSetup_Run(1);
    }
    CHECK_EQ_INT(log.count, 1);
    CHECK(log.last != nullptr && strcmp(log.last, "bgm/th10_17.wav") == 0);
    CHECK(!Scene_IsOpen(SCENE_GAME_OVER));
    MenuSetup_Run(1);
    CHECK(Scene_IsOpen(SCENE_GAME_OVER));
    CHECK_EQ_INT(log.count, 1);
    Hook_Unsubscribe(SOUND_EVENT_MUSIC, M_LogMusic, &log);
    MenuSetup_Stop();
}

TEST(a_score_off_the_list_offers_the_title_first)
{
    M_StartGameOver("game_over_title", 0);
    CHECK(!Scene_IsOpen(SCENE_SCORE_ENTRY));
    CHECK_EQ_INT(g_ScoresBoard->entry, -1);
    const int32_t calcs = g_Gameplay->timer.current;
    MenuSetup_Press(m_Shoot);
    CHECK_EQ_INT(g_Gameplay->timer.current, calcs);
    MenuSetup_Run(M_WAIT_TICKS);
    CHECK(!Scene_IsOpen(SCENE_GAMEPLAY));
    CHECK(Scene_IsOpen(SCENE_TITLE));
    MenuSetup_Stop();
}

TEST(a_ranking_score_takes_a_name_then_continues)
{
    M_StartGameOver("game_over_name", 50000000);
    CHECK(Scene_IsOpen(SCENE_SCORE_ENTRY));
    // The entry over the game draws its text in shadow.
    const ASCII_STRING *const header =
        M_FindString(g_Strings[STRING_NAME_ENTRY_HEADER]);
    CHECK(header != nullptr);
    CHECK(header->shadow);
    CHECK_EQ_INT(g_ScoresBoard->entry, 0);
    CHECK(M_GetBest()->score != 50000000);
    MenuSetup_Press(m_Shoot);
    MenuSetup_Press(m_Left);
    MenuSetup_Press(m_Up);
    MenuSetup_Press(m_Shoot);
    CHECK(!Scene_IsOpen(SCENE_SCORE_ENTRY));
    CHECK(memcmp(M_GetBest()->name, "A       ", 9) == 0);
    CHECK_EQ_INT(M_GetBest()->score, 50000000);
    CHECK_EQ_INT(M_GetBest()->stage, STAGE_1);
    CHECK(memcmp(g_Progress->settings.last_name, "A       ", 9) == 0);
    CHECK(Scene_IsOpen(SCENE_GAME_OVER));
    // Press runs two calcs: the press and the one after it.
    MenuSetup_Press(m_Shoot);
    MenuSetup_Run(M_LEAVE_TICKS - 2);
    CHECK(Scene_IsOpen(SCENE_GAME_OVER));
    MenuSetup_Run(1);
    CHECK(!Scene_IsOpen(SCENE_GAME_OVER));
    CHECK(Scene_IsOpen(SCENE_GAMEPLAY));
    CHECK_EQ_INT(g_Gameplay->timer.current, 1);
    // The capture fades out over the stage, by its script.
    CHECK(M_HasCapture());
    CHECK_EQ_INT(g_Session->player.lives, 2);
    CHECK_EQ_INT(g_Session->player.continues, 0);
    MenuSetup_Stop();
}

// Opens the replay save from the game over's save row and runs until its
// slot list takes input.
static void M_OpenReplaySave(const char *const case_name)
{
    M_StartGameOver(case_name, 0);
    MenuSetup_Press(m_Up);
    MenuSetup_Press(m_Shoot);
    CHECK(Scene_IsOpen(SCENE_REPLAY_SAVE));
    MenuSetup_Run(M_WAIT_TICKS);
    CHECK_EQ_INT(g_ScoresBoard->save_step, SCORES_SAVE_SLOTS);
}

TEST(cancel_on_the_slot_list_returns_to_the_save_row)
{
    M_OpenReplaySave("replay_save_cancel");
    MenuSetup_Press(m_Bomb);
    CHECK(!Scene_IsOpen(SCENE_REPLAY_SAVE));
    CHECK(Scene_IsOpen(SCENE_GAME_OVER));
    MenuSetup_Press(m_Shoot);
    CHECK(Scene_IsOpen(SCENE_REPLAY_SAVE));
    MenuSetup_Stop();
}

TEST(a_named_replay_is_saved_into_its_slot)
{
    M_OpenReplaySave("replay_save_name");
    MenuSetup_Press(m_Down);
    MenuSetup_Press(m_Shoot);
    CHECK_EQ_INT(g_ScoresBoard->save_step, SCORES_SAVE_NAME);
    CHECK_EQ_INT(g_ScoresBoard->slot.selection, 1);
    MenuSetup_Run(M_WAIT_TICKS);
    MenuSetup_Press(m_Shoot);
    CHECK(memcmp(g_ScoresBoard->name, "A       ", 9) == 0);
    // Up from the first cell wraps to the last row, and left from its
    // first cell to end.
    MenuSetup_Press(m_Up);
    MenuSetup_Press(m_Left);
    CHECK_EQ_INT(g_ScoresBoard->cell, SCORES_END_CELL);
    MenuSetup_Press(m_Shoot);
    CHECK_EQ_INT(g_ScoresBoard->save_step, SCORES_SAVE_SLOTS);
    const SAVED_REPLAY *const slot = Saves_GetSlot(1);
    CHECK(slot->valid);
    CHECK(strncmp(slot->summary.name, "A", 1) == 0);
    CHECK_EQ_INT(slot->summary.character, CHARACTER_REIMU);
    CHECK(memcmp(g_Progress->settings.last_name, "A       ", 9) == 0);
    CHECK(Result_Log(Saves_Write(), LOG_LEVEL_ERROR));
    CHECK(Vfs_Exists(Host_GetUserFiles(), "replay/th10_02.rpy"));
    MenuSetup_Stop();
}

TEST(cancel_erases_the_name_then_returns_to_the_slot_list)
{
    M_OpenReplaySave("replay_save_erase");
    MenuSetup_Press(m_Shoot);
    MenuSetup_Run(M_WAIT_TICKS);
    MenuSetup_Press(m_Shoot);
    CHECK_EQ_INT(g_ScoresBoard->length, 1);
    MenuSetup_Press(m_Bomb);
    CHECK_EQ_INT(g_ScoresBoard->length, 0);
    CHECK_EQ_INT(g_ScoresBoard->save_step, SCORES_SAVE_NAME);
    MenuSetup_Press(m_Bomb);
    CHECK_EQ_INT(g_ScoresBoard->save_step, SCORES_SAVE_SLOTS);
    CHECK(!Saves_GetSlot(0)->valid);
    MenuSetup_Stop();
}
