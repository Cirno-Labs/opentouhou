#include "tests/gfx_recorder.h"
#include "tests/host_fake.h"
#include "tests/random_reference.h"
#include "tests/scene_test.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th07/fakes/fake.h"
#include "tests/th07/th07_anm_builder.h"
#include "tests/th07/th07_data.h"
#include "th07/anm.h"
#include "th07/ascii.h"
#include "th07/buttons.h"
#include "th07/enemy.h"
#include "th07/files.h"
#include "th07/gui.h"
#include "th07/player.h"
#include "th07/playfield.h"
#include "th07/progress.h"
#include "th07/replay.h"
#include "th07/saves.h"
#include "th07/scene.h"
#include "th07/scenes/scores.h"
#include "th07/session.h"
#include "th07/settings.h"
#include "th07/sound.h"

#include "core/base/memory.h"
#include "core/image.h"
#include "core/io/file.h"
#include "core/io/writer.h"
#include "stg/chain.h"
#include "stg/random.h"
#include "stg/replay_files.h"

#include <string.h>

static const TH07_DATA_FILE m_Version = { "th07_0100b.ver", "0100b" };
static char *m_Directory;
static BUTTONS_SAMPLE m_Input;
static int32_t m_Sounds[SOUND_EFFECT_COUNT];

// Writes result00.anm: each of the screen's sprites shows its sprite and
// waits, from the start and after any interrupt.
static void M_WriteAnm(void)
{
    ANM_BUILDER builder;
    AnmBuilder_Init(&builder);
    ANM_BUILDER_ANM *const anm = AnmBuilder_Add(&builder, 32, 32, "@");
    for (int32_t i = 0; i <= 0x10; i++) {
        AnmBuilder_AddSprite(anm, i, 0.0f, 0.0f, 16.0f, 16.0f);
    }
    const uint32_t any = (uint32_t)-1;
    const uint32_t sprite = 0;
    for (int32_t i = 0; i < 0x29; i++) {
        const int32_t s = AnmBuilder_BeginScript(anm, i);
        AnmBuilder_Instr(anm, s, 21, 0, 0, &any, 1);
        AnmBuilder_Instr(anm, s, 3, 0, 0, &sprite, 1);
        AnmBuilder_Instr(anm, s, 20, 0, 0, nullptr, 0);
        AnmBuilder_End(anm, s);
    }
    AnmBuilder_WriteFile(&builder, m_Directory, "data/result00.anm");
    AnmBuilder_WriteFile(&builder, m_Directory, "data/title01.anm");
}

static void M_WriteImage(const char *const name)
{
    IMAGE image = Image_Create(4, 4, &g_HeapAllocator);
    WRITER writer;
    Writer_OpenBuffer(&writer, &g_HeapAllocator, nullptr);
    Image_EncodePng(&image, &writer);
    size_t size;
    uint8_t *const bytes = Writer_TakeBuffer(&writer, &size);
    Result_Ignore(Writer_Close(&writer));
    Th07Data_WriteFile(m_Directory, name, bytes, size);
    Allocator_Free(&g_HeapAllocator, bytes, size);
    Image_Free(&image);
}

// Gives the pads no input: the driver reads them for shoot to focus.
static void M_ClearPads(void)
{
    const BUTTONS_SAMPLE none = {};
    FakeHost_SetDeviceInput(INPUT_DEVICE_GAMEPAD, &none, sizeof(none));
    FakeHost_SetDeviceInput(INPUT_DEVICE_JOYSTICK, &none, sizeof(none));
}

// Registers the scene driver, which stays at boot until a scene begins.
static void M_RegisterScenes(void)
{
    CHECK(Result_Log(Scene_Register(), LOG_LEVEL_ERROR));
    SceneTest_SwitchTo(&g_SceneFlow, SCENE_NONE);
}

static void M_Setup(const char *const case_name)
{
    m_Directory = TestDir_Prepare(case_name);
    Th07Data_WriteArchive(m_Directory, &m_Version, 1);
    Th07Data_WriteMusic(m_Directory, nullptr, 0);
    const char *const dirs[] = { "data", "data/result" };
    for (int32_t i = 0; i < 2; i++) {
        char *const dir = TestDir_Join(m_Directory, dirs[i]);
        CHECK(Result_Log(File_MakeDir(dir), LOG_LEVEL_ERROR));
        Mem_Free(dir);
    }
    M_WriteAnm();
    M_WriteImage("data/result/result.jpg");
    CHECK(Result_Log(Th07Data_Mount(m_Directory), LOG_LEVEL_ERROR));
    GfxRecorder_Start();
    Anm_Init(&g_HeapAllocator);
    Chain_Init();
    Playfield_Reset();
    Session_Reset();
    Saves_Load();
    Progress_LoadPlayStats();
    Saves_SetDate("12/24");
    Saves_ResetFrames();
    Random_Seed(0x1357);
    Buttons_Clear();
    Buttons_ClearPlay();
    memset(&m_Input, 0, sizeof(m_Input));
    memset(m_Sounds, 0, sizeof(m_Sounds));
    fake_GuiState.msg.script = -1;
    M_ClearPads();
    M_RegisterScenes();
}

static void M_Teardown(void)
{
    Chain_Shutdown();
    Replay_Discard();
    Ascii_Reset();
    Saves_Free();
    ReplayFiles_Clear();
    Anm_Shutdown();
    GfxRecorder_Stop();
    Th07Data_Unmount();
    Mem_Free(m_Directory);
}

static void M_Tick(void)
{
    Sound_Reset();
    Gfx_BeginTick((GFX_COLOR) {});
    Chain_RunDraw();
    Gfx_EndTick();
    Ascii_Reset();
    Buttons_Latch(&m_Input);
    Chain_RunCalc();
    for (int32_t i = 0; i < SOUND_QUEUE_SIZE; i++) {
        const int32_t sound = g_SoundEvents->queue[i];
        if (sound >= 0 && sound < SOUND_EFFECT_COUNT) {
            m_Sounds[sound]++;
        }
    }
}

static void M_Run(const int32_t ticks)
{
    for (int32_t i = 0; i < ticks; i++) {
        M_Tick();
    }
}

// Holds input down for one tick, then releases it for one tick.
static void M_Press(const BUTTONS_SAMPLE input)
{
    m_Input = input;
    M_Tick();
    memset(&m_Input, 0, sizeof(m_Input));
    M_Tick();
}

static void M_PressTimes(const BUTTONS_SAMPLE input, const int32_t times)
{
    for (int32_t i = 0; i < times; i++) {
        M_Press(input);
    }
}

static RANDOM_STATE M_After(const int32_t draws_128, const int32_t draws_256)
{
    RANDOM_STATE rng = *g_Random;
    for (int32_t i = 0; i < draws_128; i++) {
        RandomReference_U16InRange(&rng, 128);
    }
    for (int32_t i = 0; i < draws_256; i++) {
        RandomReference_U16InRange(&rng, 256);
    }
    return rng;
}

static void M_LoadSaved(HIGH_SCORE_LIST *const list, const int32_t shot)
{
    memset(list, 0, sizeof(*list));
    Saves_LoadHighScores(
        Saves_GetScoreFile(), list, shot, g_Session->run.difficulty);
}

static void M_StartGame(const uint32_t score)
{
    Session_SetCharacter(1);
    Session_SetShotType(0);
    Session_SetShotIndex(2);
    Session_SetDifficulty(2);
    Session_SetStage(4);
    SESSION session = *g_Session;
    session.run.start_lives = (uint8_t)g_Settings->lives;
    session.score.value = score;
    session.score.shown = score;
    Session_Restore(&session);
    Progress_Reset();
    Progress_LoadPlayStats();
}

// Waits through the statistics to the replay prompt.
static void M_PassStatistics(void)
{
    M_Run(95);
    M_Press((BUTTONS_SAMPLE) { .shoot = true });
    M_Run(110);
}

// Moves from the first glyph to the end mark: up, then left.
static void M_GoToEndMark(void)
{
    M_Press((BUTTONS_SAMPLE) { .up = true });
    M_Press((BUTTONS_SAMPLE) { .left = true });
}

// Names the score "A" and ends the name.
static void M_EnterName(void)
{
    M_Run(31);
    M_Press((BUTTONS_SAMPLE) { .shoot = true });
    M_GoToEndMark();
    M_Press((BUTTONS_SAMPLE) { .shoot = true });
}

TEST(the_browser_leaves_from_its_last_item_and_saves_the_score)
{
    M_Setup("leave");
    SceneTest_SwitchTo(&g_SceneFlow, SCENE_SCORE_BROWSE);
    M_Run(21);
    M_Press((BUTTONS_SAMPLE) { .bomb = true });
    CHECK_EQ_INT(SceneTest_Bottom(), SCENE_SCORE_BROWSE);
    M_Press((BUTTONS_SAMPLE) { .bomb = true });
    M_Run(58);
    const RANDOM_STATE expected = M_After(0, 2);
    M_Tick();
    CHECK(memcmp(g_Random, &expected, sizeof(expected)) == 0);
    CHECK_EQ_INT(SceneTest_Bottom(), SCENE_SCORE_BROWSE);
    M_Tick();
    CHECK_EQ_INT(SceneTest_Bottom(), SCENE_TITLE);
    CHECK(Saves_GetScoreFile()->data != nullptr);
    M_Teardown();
}

// Returns the run time of the play statistics in milliseconds.
static uint64_t M_RunMilliseconds(void)
{
    const PLAY_STATS *const stats = &g_Progress->play_stats;
    const uint64_t minutes =
        (uint64_t)stats->run_hours * 60 + stats->run_minutes;
    const uint64_t seconds = minutes * 60 + stats->run_seconds;
    return seconds * 1000 + stats->run_milliseconds;
}

// From item 1, five downs reach the play statistics while Phantasm is
// closed, which the cursor skips, and the spell cards while it is open.
TEST(the_menu_skips_phantasm_while_it_is_closed)
{
    M_Setup("phantasm");
    SceneTest_SwitchTo(&g_SceneFlow, SCENE_SCORE_BROWSE);
    M_Run(21);
    M_PressTimes((BUTTONS_SAMPLE) { .down = true }, 5);
    // Measures the run time from now, so that each step below shows what
    // the scene added.
    Progress_AddRunTime();
    const uint64_t before = M_RunMilliseconds();
    g_FakeHost.wall_clock += 20;
    M_Press((BUTTONS_SAMPLE) { .shoot = true });
    M_Run(2);
    CHECK_EQ_INT(M_RunMilliseconds() - before, 20);
    g_FakeHost.wall_clock += 100;
    M_Run(100);
    M_Press((BUTTONS_SAMPLE) { .shoot = true });
    CHECK_EQ_INT(M_RunMilliseconds() - before, 120);
    g_FakeHost.wall_clock += 50;
    M_Run(45);
    M_Press((BUTTONS_SAMPLE) { .bomb = true });
    M_Press((BUTTONS_SAMPLE) { .bomb = true });
    M_Run(61);
    CHECK_EQ_INT(SceneTest_Bottom(), SCENE_TITLE);
    CHECK_EQ_INT(M_RunMilliseconds() - before, 120);
    M_Teardown();
}

// Holds focus through the sequence: three ups, two cheats, two downs and
// three quits. The calc after it marks every stage cleared.
TEST(the_unlock_sequence_on_hard_marks_every_stage_cleared)
{
    M_Setup("unlock");
    SceneTest_SwitchTo(&g_SceneFlow, SCENE_SCORE_BROWSE);
    M_Run(21);
    M_Press((BUTTONS_SAMPLE) { .down = true });
    M_Press((BUTTONS_SAMPLE) { .shoot = true });
    M_Run(31);
    const BUTTONS_SAMPLE steps[] = {
        { .focus = true, .up = true },    { .focus = true, .up = true },
        { .focus = true, .up = true },    { .focus = true, .cheat = true },
        { .focus = true, .cheat = true }, { .focus = true, .down = true },
        { .focus = true, .down = true },  { .focus = true, .quit = true },
        { .focus = true, .quit = true },  { .focus = true, .quit = true },
    };
    const BUTTONS_SAMPLE focus = { .focus = true };
    for (int32_t i = 0; i < 10; i++) {
        CHECK(g_Progress->clears[3].no_continues[5] != 99);
        m_Input = steps[i];
        M_Tick();
        m_Input = focus;
        M_Tick();
    }
    for (int32_t shot = 0; shot < SCORE_SHOT_COUNT; shot++) {
        for (int32_t d = 0; d < SCORE_DIFFICULTY_COUNT; d++) {
            CHECK_EQ_INT(g_Progress->clears[shot].no_continues[d], 99);
            CHECK_EQ_INT(g_Progress->clears[shot].with_continues[d], 99);
        }
    }
    CHECK_EQ_INT(m_Sounds[SOUND_EFFECT_EXTEND], 1);
    M_Teardown();
}

TEST(name_entry_saves_the_named_score_and_the_last_name)
{
    M_Setup("name");
    M_StartGame(5000000);
    SESSION session = *g_Session;
    session.stats.continues_used = 2;
    Session_Restore(&session);
    SceneTest_SwitchTo(&g_SceneFlow, SCENE_SCORE_ENTRY);
    M_EnterName();
    M_PassStatistics();
    M_Press((BUTTONS_SAMPLE) { .bomb = true });
    M_Run(61);
    CHECK_EQ_INT(SceneTest_Bottom(), SCENE_TITLE);
    HIGH_SCORE_LIST list;
    M_LoadSaved(&list, 2);
    CHECK_EQ_INT(list.count, 1);
    const HIGH_SCORE *const entry = &list.entries[0];
    CHECK_EQ_INT(entry->score, 5000000);
    CHECK_EQ_INT(entry->stage, 4);
    CHECK_EQ_INT(entry->continues_used, 2);
    CHECK(memcmp(entry->name, "A       ", 9) == 0);
    CHECK(memcmp(entry->date, "12/24", 6) == 0);
    LAST_NAME last_name = {};
    CHECK(Saves_LoadLastName(Saves_GetScoreFile(), &last_name));
    CHECK(memcmp(last_name.name, "A       ", 9) == 0);
    M_Teardown();
}

TEST(erasing_blanks_the_byte_before_the_cursor_and_at_it)
{
    M_Setup("erase");
    M_StartGame(5000000);
    Session_MarkCleared();
    SceneTest_SwitchTo(&g_SceneFlow, SCENE_SCORE_ENTRY);
    M_Run(31);
    M_PressTimes((BUTTONS_SAMPLE) { .shoot = true }, 3);
    M_Press((BUTTONS_SAMPLE) { .bomb = true });
    M_GoToEndMark();
    M_Press((BUTTONS_SAMPLE) { .shoot = true });
    M_PassStatistics();
    M_Press((BUTTONS_SAMPLE) { .bomb = true });
    M_Run(61);
    HIGH_SCORE_LIST list;
    M_LoadSaved(&list, 2);
    CHECK_EQ_INT(list.entries[0].stage, 99);
    CHECK(memcmp(list.entries[0].name, "AA      ", 9) == 0);
    M_Teardown();
}

// The menu key also counts as the cancel key, which erases, before it ends
// the name.
TEST(the_menu_key_erases_the_last_byte_and_ends_the_name)
{
    M_Setup("menu_key");
    M_StartGame(5000000);
    SceneTest_SwitchTo(&g_SceneFlow, SCENE_SCORE_ENTRY);
    M_Run(31);
    M_PressTimes((BUTTONS_SAMPLE) { .shoot = true }, 2);
    M_Press((BUTTONS_SAMPLE) { .menu = true });
    M_PassStatistics();
    M_Press((BUTTONS_SAMPLE) { .bomb = true });
    M_Run(61);
    HIGH_SCORE_LIST list;
    M_LoadSaved(&list, 2);
    CHECK(memcmp(list.entries[0].name, "A       ", 9) == 0);
    M_Teardown();
}

TEST(a_score_below_the_tenth_skips_the_name)
{
    M_Setup("low");
    M_StartGame(1);
    SceneTest_SwitchTo(&g_SceneFlow, SCENE_SCORE_ENTRY);
    M_Run(1);
    M_PassStatistics();
    M_Press((BUTTONS_SAMPLE) { .bomb = true });
    M_Run(61);
    CHECK_EQ_INT(SceneTest_Bottom(), SCENE_TITLE);
    HIGH_SCORE_LIST list;
    M_LoadSaved(&list, 2);
    CHECK_EQ_INT(list.count, 0);
    M_Teardown();
}

TEST(a_replayed_game_records_no_score_and_restores_its_spell_cards)
{
    M_Setup("replayed");
    M_StartGame(5000000);
    Progress_AddSpellCardAttempt(3, "X");
    Session_SetReplay(true);
    SceneTest_SwitchTo(&g_SceneFlow, SCENE_SCORE_ENTRY);
    M_Tick();
    CHECK_EQ_INT(g_Progress->spell_cards[3].attempts[6], 0);
    M_PassStatistics();
    M_Press((BUTTONS_SAMPLE) { .shoot = true });
    M_Run(61);
    CHECK_EQ_INT(SceneTest_Bottom(), SCENE_TITLE);
    CHECK(!Saves_GetSlot(0)->valid);
    HIGH_SCORE_LIST list;
    M_LoadSaved(&list, 2);
    CHECK_EQ_INT(list.count, 0);
    M_Teardown();
}

TEST(a_continued_game_cannot_save_its_replay)
{
    M_Setup("continued");
    M_StartGame(1);
    SESSION session = *g_Session;
    session.stats.continues_used = 1;
    Session_Restore(&session);
    SceneTest_SwitchTo(&g_SceneFlow, SCENE_SCORE_ENTRY);
    M_Run(1);
    M_PassStatistics();
    M_Press((BUTTONS_SAMPLE) { .shoot = true });
    M_Run(21);
    M_Press((BUTTONS_SAMPLE) { .shoot = true });
    M_Run(61);
    CHECK_EQ_INT(SceneTest_Bottom(), SCENE_TITLE);
    CHECK(!Saves_GetSlot(0)->valid);
    M_Teardown();
}

// Records 31 calcs of stage 1.
static void M_RecordStage(void)
{
    Session_SetStage(1);
    CHECK(Result_Log(
        Replay_Register(REPLAY_RECORD, "replay/th7_00.rpy"), LOG_LEVEL_ERROR));
    Session_SetPlaying(true);
    M_Run(31);
    Session_SetPlaying(false);
}

// Chooses slot 2.
static void M_SaveToSlot2(void)
{
    M_Press((BUTTONS_SAMPLE) { .shoot = true });
    M_Run(21);
    M_Press((BUTTONS_SAMPLE) { .down = true });
    M_Press((BUTTONS_SAMPLE) { .shoot = true });
}

static void M_EndReplayName(void)
{
    M_Run(31);
    M_GoToEndMark();
}

TEST(saving_a_replay_writes_a_slot_that_plays_back)
{
    M_Setup("replay");
    M_StartGame(5000000);
    Session_SetLives(5);
    M_RecordStage();
    SceneTest_SwitchTo(&g_SceneFlow, SCENE_SCORE_ENTRY);
    M_EnterName();
    M_PassStatistics();
    M_SaveToSlot2();
    M_EndReplayName();
    const RANDOM_STATE expected = M_After(1, 2);
    M_Press((BUTTONS_SAMPLE) { .shoot = true });
    CHECK(memcmp(g_Random, &expected, sizeof(expected)) == 0);
    M_Run(61);
    CHECK_EQ_INT(SceneTest_Bottom(), SCENE_TITLE);
    const SAVED_REPLAY *const slot = Saves_GetSlot(1);
    CHECK(slot->valid);
    CHECK_EQ_STR(slot->summary.name, "A       ");
    CHECK_EQ_STR(slot->summary.date, "12/24");
    CHECK_EQ_INT(slot->summary.shot, 2);
    CHECK_EQ_INT(slot->summary.difficulty, 2);
    CHECK_EQ_INT(slot->summary.score, 5000000);
    CHECK(slot->summary.stages[1]);
    Session_SetLives(0);
    Session_SetReplay(true);
    CHECK(
        Result_Log(Replay_Register(REPLAY_PLAY, slot->path), LOG_LEVEL_ERROR));
    CHECK_EQ_INT((int32_t)g_Session->player.lives, 5);
    M_Teardown();
}

TEST(a_used_slot_asks_before_it_is_overwritten)
{
    M_Setup("overwrite");
    M_StartGame(5000000);
    M_RecordStage();
    SceneTest_SwitchTo(&g_SceneFlow, SCENE_SCORE_ENTRY);
    M_EnterName();
    M_PassStatistics();
    M_SaveToSlot2();
    M_EndReplayName();
    M_Press((BUTTONS_SAMPLE) { .shoot = true });
    M_Run(61);
    Chain_Shutdown();
    Chain_Init();
    M_RegisterScenes();
    M_RecordStage();
    SESSION session = *g_Session;
    session.score.value = 6000000;
    session.score.shown = 6000000;
    Session_Restore(&session);
    SceneTest_SwitchTo(&g_SceneFlow, SCENE_SCORE_ENTRY);
    M_EnterName();
    M_PassStatistics();
    M_SaveToSlot2();
    M_Run(21);
    M_Press((BUTTONS_SAMPLE) { .right = true });
    M_Press((BUTTONS_SAMPLE) { .shoot = true });
    M_Run(21);
    M_Press((BUTTONS_SAMPLE) { .shoot = true });
    M_Run(21);
    M_Press((BUTTONS_SAMPLE) { .shoot = true });
    // The name starts on the end mark once score.dat holds a last name.
    M_Run(31);
    M_Press((BUTTONS_SAMPLE) { .shoot = true });
    M_Run(61);
    CHECK_EQ_INT(Saves_GetSlot(1)->summary.score, 6000000);
    M_Teardown();
}

TEST(practice_records_a_better_score_and_opens_the_replay_prompt)
{
    M_Setup("practice");
    M_StartGame(5000000);
    Session_SetPractice(true);
    Session_SetStage(2);
    Session_SetDifficulty(1);
    Progress_KeepPracticeScore(2, 1, 1, 4000000);
    Progress_KeepPracticeScore(2, 1, 2, 10);
    SceneTest_SwitchTo(&g_SceneFlow, SCENE_SCORE_ENTRY);
    M_Tick();
    CHECK_EQ_INT(g_Progress->practice[2][1][1].score, 5000000);
    CHECK_EQ_INT(g_Progress->practice[2][1][2].score, 10);
    M_Run(80);
    M_Press((BUTTONS_SAMPLE) { .bomb = true });
    M_Run(61);
    CHECK_EQ_INT(SceneTest_Bottom(), SCENE_TITLE);
    M_Teardown();
}

TEST(practice_keeps_a_better_stored_score)
{
    M_Setup("practice_kept");
    M_StartGame(5000000);
    Session_SetPractice(true);
    Session_SetStage(2);
    Progress_KeepPracticeScore(2, 1, 2, 6000000);
    SceneTest_SwitchTo(&g_SceneFlow, SCENE_SCORE_ENTRY);
    M_Tick();
    CHECK_EQ_INT(g_Progress->practice[2][1][2].score, 6000000);
    M_Teardown();
}

// Every calc steps the 41 sprites, so each shows from its first frame, over
// the background.
TEST(the_screen_steps_and_draws_every_sprite)
{
    M_Setup("draw");
    M_StartGame(5000000);
    SceneTest_SwitchTo(&g_SceneFlow, SCENE_SCORE_ENTRY);
    M_Tick();
    M_Tick();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 0x29 + 1);
    M_Teardown();
}
