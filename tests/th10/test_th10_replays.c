#include "tests/test.h"
#include "tests/th10/th10_menu_setup.h"
#include "th10/anm.h"
#include "th10/ascii.h"
#include "th10/menu.h"
#include "th10/player.h"
#include "th10/replay.h"
#include "th10/saves.h"
#include "th10/scene.h"
#include "th10/session.h"

#include "core/base/log.h"
#include "core/base/memory.h"
#include "core/host.h"
#include "core/io/writer.h"
#include "core/vfs.h"
#include "stg/replay_files.h"

#include <string.h>

#define M_ENTRY_REPLAY 3
// Names the replay menu's phase that lists the slots.
#define M_PHASE_SLOTS 2
// The calcs that the stage list waits before it takes input, and those
// from a stage's confirm to the launch.
#define M_STAGE_INPUT_CALCS 15
#define M_LAUNCH_CALCS 40
// The inputs of the replay that the walk plays.
#define M_WALK_INPUTS 50
// Outlast the 120 calcs of invulnerability at the start and the death.
#define M_DEATH_INPUTS 600
#define M_SUMMARY_SIZE 0x64
#define M_STAGE_RECORD_SIZE 0x1c4

static const BUTTONS_SAMPLE m_Shoot = { .shoot = true };
static const BUTTONS_SAMPLE m_Bomb = { .bomb = true };
static const BUTTONS_SAMPLE m_Up = { .up = true };
static const BUTTONS_SAMPLE m_Down = { .down = true };

static void M_OpenReplays(const char *const case_name)
{
    MenuSetup_Start(case_name);
    MenuSetup_OpenMenu();
    MenuSetup_Choose(M_ENTRY_REPLAY);
    CHECK_EQ_INT(g_Menu->screen, MENU_SCREEN_REPLAYS);
}

TEST(the_slots_wrap_and_an_empty_slot_ignores_confirm)
{
    M_OpenReplays("empty");
    CHECK(!Saves_GetSlot(0)->valid);
    CHECK_EQ_INT(g_Menu->cursor.selection, 0);
    MenuSetup_Press(m_Up);
    CHECK_EQ_INT(g_Menu->cursor.selection, SAVED_REPLAY_SLOT_COUNT - 1);
    MenuSetup_Press(m_Down);
    MenuSetup_Press(m_Down);
    CHECK_EQ_INT(g_Menu->cursor.selection, 1);
    MenuSetup_Press(m_Shoot);
    MenuSetup_Run(20);
    CHECK_EQ_INT(g_Menu->screen, MENU_SCREEN_REPLAYS);
    CHECK_EQ_INT(g_Menu->phase, M_PHASE_SLOTS);
    MenuSetup_Stop();
}

TEST(cancel_returns_to_the_replay_entry)
{
    M_OpenReplays("cancel");
    MenuSetup_PressTo(m_Bomb, MENU_SCREEN_MAIN);
    CHECK_EQ_INT(g_Menu->cursor.selection, M_ENTRY_REPLAY);
    MenuSetup_Stop();
}

static void M_PutI32(uint8_t *const at, const int32_t value)
{
    memcpy(at, &value, sizeof(value));
}

// Writes a replay of stage 2 for Reimu A on Hard, of count inputs that
// hold shoot, starting with lives, into the user's slot 3.
static void M_WriteWalkReplay(const int32_t count, const int32_t lives)
{
    const int32_t fps_count = (count + 29) / 30;
    const size_t inputs_size = (size_t)count * REPLAY_INPUT_SIZE;
    const size_t size =
        M_SUMMARY_SIZE + M_STAGE_RECORD_SIZE + inputs_size + fps_count;
    uint8_t *const body = Mem_AllocZ(size);
    memcpy(body, "WALK    ", 8);
    M_PutI32(body + 0x4c, 1);
    M_PutI32(body + 0x50, CHARACTER_REIMU);
    M_PutI32(body + 0x54, 0);
    M_PutI32(body + 0x58, DIFFICULTY_HARD);
    M_PutI32(body + 0x5c, STAGE_2);
    uint8_t *const record = body + M_SUMMARY_SIZE;
    const int16_t number = STAGE_2;
    memcpy(record, &number, sizeof(number));
    M_PutI32(record + 0x4, count);
    M_PutI32(record + 0x8, (int32_t)inputs_size + fps_count);
    M_PutI32(record + 0xc, 4321);
    M_PutI32(record + 0x14, 60000);
    M_PutI32(record + 0x1c, lives);
    uint8_t *const inputs = record + M_STAGE_RECORD_SIZE;
    for (int32_t i = 0; i < count; i++) {
        const uint16_t input[3] = { BUTTONS_MASK_shoot, 0, 0 };
        memcpy(inputs + (size_t)i * REPLAY_INPUT_SIZE, input, sizeof(input));
    }
    memset(inputs + inputs_size, 60, (size_t)fps_count);
    REPLAY_FILE file = {};
    file.body = body;
    file.body_size = size;
    WRITER writer;
    Writer_OpenBuffer(&writer, &g_HeapAllocator, nullptr);
    CHECK(Result_Log(Replay_Write(&writer, &file), LOG_LEVEL_ERROR));
    const size_t written = Writer_Tell(&writer);
    size_t capacity = 0;
    uint8_t *const data = Writer_TakeBuffer(&writer, &capacity);
    CHECK(Result_Ignore(Writer_Close(&writer)));
    CHECK(Result_Log(
        Vfs_Write(Host_GetUserFiles(), "replay/th10_03.rpy", data, written),
        LOG_LEVEL_ERROR));
    Allocator_Free(&g_HeapAllocator, data, capacity);
    Mem_Free(body);
}

// Plays the replay in slot 3 from its only stage, Stage 2.
static void M_PlayWalkReplay(void)
{
    MenuSetup_OpenMenu();
    MenuSetup_Choose(M_ENTRY_REPLAY);
    CHECK(Saves_GetSlot(2)->valid);
    MenuSetup_Press(m_Down);
    MenuSetup_Press(m_Down);
    MenuSetup_Press(m_Shoot);
    MenuSetup_Run(M_STAGE_INPUT_CALCS);
    // The cursor opens on Stage 2, the only stage held.
    CHECK_EQ_INT(g_Menu->cursor.selection, STAGE_2 - 1);
    MenuSetup_Press(m_Shoot);
    for (int32_t i = 0; i < M_LAUNCH_CALCS && !Scene_IsOpen(SCENE_GAMEPLAY);
         i++) {
        MenuSetup_Run(1);
    }
    CHECK(Scene_IsOpen(SCENE_GAMEPLAY));
}

TEST(a_replay_plays_from_its_stage_and_returns_to_its_slot)
{
    MenuSetup_Start("play");
    M_WriteWalkReplay(M_WALK_INPUTS, 5);
    M_PlayWalkReplay();
    CHECK(g_Session->run.in_replay);
    CHECK_EQ_INT(g_Session->run.stage, STAGE_2);
    CHECK_EQ_INT(g_Session->run.character, CHARACTER_REIMU);
    CHECK_EQ_INT(g_Session->run.shot_type, 0);
    CHECK_EQ_INT(g_Session->run.difficulty, DIFFICULTY_HARD);
    CHECK_EQ_INT(g_Session->score.value, 4321);
    CHECK_EQ_INT(g_Session->faith.value, 60000);
    CHECK_EQ_INT(g_Session->player.lives, 5);
    MenuSetup_Run(1);
    CHECK_EQ_INT(g_PlayButtons->word, BUTTONS_MASK_shoot);
    int32_t ticks = 0;
    while (Scene_IsOpen(SCENE_GAMEPLAY) && ticks < M_WALK_INPUTS + 10) {
        MenuSetup_Run(1);
        ticks++;
    }
    CHECK(!Scene_IsOpen(SCENE_GAMEPLAY));
    CHECK(ticks > M_WALK_INPUTS / 2);
    ticks = 0;
    while ((g_Menu->screen != MENU_SCREEN_REPLAYS
            || g_Menu->phase != M_PHASE_SLOTS)
           && ticks < 600) {
        MenuSetup_Run(1);
        ticks++;
    }
    CHECK_EQ_INT(g_Menu->screen, MENU_SCREEN_REPLAYS);
    CHECK_EQ_INT(g_Menu->phase, M_PHASE_SLOTS);
    CHECK(!g_Session->run.in_replay);
    CHECK_EQ_INT(g_Menu->cursor.selection, 2);
    MenuSetup_PressTo(m_Bomb, MENU_SCREEN_MAIN);
    CHECK_EQ_INT(g_Menu->cursor.selection, M_ENTRY_REPLAY);
    MenuSetup_Stop();
    ReplayFiles_Clear();
}

// Plays a replay without lives, whose player is hit until it is out of
// lives.
static void M_PlayOutOfLives(const char *const name)
{
    MenuSetup_Start(name);
    M_WriteWalkReplay(M_DEATH_INPUTS, 0);
    M_PlayWalkReplay();
    for (int32_t i = 0; i < M_DEATH_INPUTS && !g_Player->out_of_lives; i++) {
        Player_CheckHit(g_Player->pos, (VEC3) { 8.0f, 8.0f, 0.0f });
        MenuSetup_Run(1);
    }
    CHECK(g_Player->out_of_lives);
}

TEST(a_replay_out_of_lives_leaves_on_the_next_calc)
{
    M_PlayOutOfLives("out_of_lives");
    CHECK(Scene_IsOpen(SCENE_GAMEPLAY));
    MenuSetup_Run(1);
    CHECK(!Scene_IsOpen(SCENE_GAMEPLAY));
    MenuSetup_Stop();
    ReplayFiles_Clear();
}

TEST(the_title_after_a_game_shows_the_loading_sprite_for_a_calc)
{
    M_PlayOutOfLives("title_held");
    MenuSetup_Run(1);
    CHECK(Scene_IsOpen(SCENE_TITLE));
    CHECK_EQ_INT(g_Menu->screen, MENU_SCREEN_ENTER);
    CHECK(Anm_Find(g_AsciiText->loading_sprite) != nullptr);
    MenuSetup_Run(1);
    CHECK_EQ_INT(g_Menu->screen, MENU_SCREEN_REPLAYS);
    CHECK_EQ_INT(g_AsciiText->loading_sprite, 0);
    MenuSetup_Stop();
    ReplayFiles_Clear();
}
