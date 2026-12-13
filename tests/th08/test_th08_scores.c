#include "tests/gfx_recorder.h"
#include "tests/host_fake.h"
#include "tests/random_reference.h"
#include "tests/scene_test.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th08/th08_anm_builder.h"
#include "tests/th08/th08_data.h"
#include "tests/th08/th08_notes.h"
#include "th08/anm.h"
#include "th08/ascii.h"
#include "th08/buttons.h"
#include "th08/game_time.h"
#include "th08/menu.h"
#include "th08/progress.h"
#include "th08/replay.h"
#include "th08/saves.h"
#include "th08/scene.h"
#include "th08/scenes/scores.h"
#include "th08/session.h"
#include "th08/settings.h"
#include "th08/sound.h"

#include "core/base/memory.h"
#include "core/base/string.h"
#include "core/image.h"
#include "core/io/file.h"
#include "core/io/reader.h"
#include "core/io/writer.h"
#include "stg/chain.h"
#include "stg/random.h"
#include "stg/replay_files.h"

#include <string.h>

#define M_SPRITE_OP 3
#define M_STOP_OP 20
#define M_ANM_SPRITES 0x21
#define M_SCORE 5000000
// Brings the name entry from its first calc to the first that takes input.
#define M_NAME_FRAMES 11

static const TH08_DATA_FILE m_Version = { "th08_0100d.ver", "0100d" };
static const BUTTONS_SAMPLE m_NoInput;
static const BUTTONS_SAMPLE m_Shoot = { .shoot = true };
static const BUTTONS_SAMPLE m_Bomb = { .bomb = true };
static const BUTTONS_SAMPLE m_Menu = { .menu = true };
static const BUTTONS_SAMPLE m_Up = { .up = true };
static const BUTTONS_SAMPLE m_Down = { .down = true };
static const BUTTONS_SAMPLE m_Left = { .left = true };
static const BUTTONS_SAMPLE m_Right = { .right = true };
static char *m_Directory;
static int32_t m_Sounds[SOUND_EFFECT_COUNT];

static void M_MakeDir(const char *const name)
{
    char *const dir = TestDir_Join(m_Directory, name);
    CHECK(Result_Log(File_MakeDir(dir), LOG_LEVEL_ERROR));
    Mem_Free(dir);
}

static void M_WriteImage(const char *const name)
{
    IMAGE image = Image_Create(4, 4, &g_HeapAllocator);
    WRITER writer;
    Writer_OpenBuffer(&writer, &g_HeapAllocator, nullptr);
    Image_EncodePng(&image, &writer);
    size_t size = 0;
    uint8_t *const bytes = Writer_TakeBuffer(&writer, &size);
    Result_Ignore(Writer_Close(&writer));
    Th08Data_WriteFile(m_Directory, name, bytes, size);
    Allocator_Free(&g_HeapAllocator, bytes, size);
    Image_Free(&image);
}

// Writes name with count scripts, split into a chain of ANMs as the
// builder holds ANM_BUILDER_MAX_SCRIPTS each. Each ANM has M_ANM_SPRITES
// sprites, and each script shows the first sprite of its ANM and waits,
// from the start and after any interrupt.
static void M_WriteAnm(const char *const name, const int32_t count)
{
    static ANM_BUILDER builder;
    AnmBuilder_Init(&builder);
    const uint32_t any = (uint32_t)-1;
    for (int32_t first = 0; first < count; first += ANM_BUILDER_MAX_SCRIPTS) {
        ANM_BUILDER_ANM *const anm = AnmBuilder_Add(&builder, 32, 16, "@");
        const int32_t k = first / ANM_BUILDER_MAX_SCRIPTS;
        for (int32_t i = 0; i < M_ANM_SPRITES; i++) {
            AnmBuilder_AddSprite(
                anm, M_ANM_SPRITES * k + i, 0.0f, 0.0f, 16.0f, 16.0f);
        }
        const uint32_t sprite = (uint32_t)(M_ANM_SPRITES * k);
        for (int32_t i = first;
             i < count && i < first + ANM_BUILDER_MAX_SCRIPTS; i++) {
            const int32_t s = AnmBuilder_BeginScript(anm, i);
            AnmBuilder_Instr(anm, s, 21, 0, 0, &any, 1);
            AnmBuilder_Instr(anm, s, M_SPRITE_OP, 0, 0, &sprite, 1);
            AnmBuilder_Instr(anm, s, M_STOP_OP, 0, 0, nullptr, 0);
            AnmBuilder_End(anm, s);
        }
    }
    AnmBuilder_WriteFile(&builder, m_Directory, name);
}

static void M_Setup(const char *const case_name)
{
    m_Directory = TestDir_Prepare(case_name);
    Th08Data_WriteArchive(m_Directory, &m_Version, 1);
    Th08Data_WriteMusic(m_Directory, nullptr, 0);
    M_MakeDir("title");
    M_MakeDir("result");
    M_MakeDir("replay");
    M_WriteImage("title/title00.png");
    M_WriteImage("title/select00.png");
    M_WriteImage("title/info00.jpg");
    M_WriteImage("title/info02.jpg");
    M_WriteImage("result/result.jpg");
    M_WriteAnm("title01.anm", MENU_SPRITE_COUNT);
    M_WriteAnm("result00.anm", SCORES_SPRITE_COUNT);
    M_WriteAnm("resulttext.anm", 0x10);
    M_WriteAnm("text.anm", ANM_BUILDER_MAX_SCRIPTS + 1);
    CHECK(Result_Log(Th08Data_Mount(m_Directory), LOG_LEVEL_ERROR));
    GfxRecorder_Start();
    GameTime_Resume();
    Session_Reset();
    Progress_Reset();
    FakeHost_Reset();
    for (int32_t device = 0; device < INPUT_DEVICE_COUNT; device++) {
        FakeHost_SetDeviceInput(
            (INPUT_DEVICE)device, &m_NoInput, sizeof(m_NoInput));
    }
    Settings_Reset();
    Buttons_Clear();
    Buttons_ClearPlay();
    Sound_Reset();
    Replay_Reset();
    Saves_Load();
    Progress_LoadPlayStats();
    Saves_SetDate("12/24");
    Saves_ResetFrames();
    Random_Seed(0x1357);
    memset(m_Sounds, 0, sizeof(m_Sounds));
    Anm_Init(&g_HeapAllocator);
    Chain_Init();
    CHECK(Result_Log(Anm_Load(0, "text.anm", 0x700), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Scene_Register(), LOG_LEVEL_ERROR));
    SceneTest_StartAt(&g_SceneFlow, SCENE_NONE);
}

static void M_Teardown(void)
{
    Chain_Shutdown();
    Replay_Discard();
    Ascii_Reset();
    Anm_Shutdown();
    Saves_Free();
    ReplayFiles_Clear();
    GfxRecorder_Stop();
    Th08Data_Unmount();
    Mem_Free(m_Directory);
}

static void M_Tick(const BUTTONS_SAMPLE input)
{
    Sound_Reset();
    Buttons_Latch(&input);
    Gfx_BeginTick((GFX_COLOR) {});
    Chain_RunDraw();
    Gfx_EndTick();
    Ascii_Reset();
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
        M_Tick(m_NoInput);
    }
}

// Holds input down for one tick, then releases it for one tick.
static void M_Press(const BUTTONS_SAMPLE input)
{
    M_Tick(input);
    M_Tick(m_NoInput);
}

static void M_PressTimes(const BUTTONS_SAMPLE input, const int32_t times)
{
    for (int32_t i = 0; i < times; i++) {
        M_Press(input);
    }
}

// Returns the gameplay RNG after draws_128 draws below 128, then draws_256
// below 256.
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

// Sets up a game of the Scarlet team on Hard that ended on stage 4B.
static void M_StartGame(const uint32_t score)
{
    Session_SetCharacter(SHOT_TYPE_SCARLET_TEAM);
    Session_SetShotIndex(SHOT_TYPE_SCARLET_TEAM);
    Session_SetDifficulty(DIFFICULTY_HARD);
    Session_SetStage(STAGE_4B);
    SESSION session = *g_Session;
    session.run.start_lives = (uint8_t)g_Settings->lives;
    session.score.value = score;
    session.score.shown = score;
    Session_Restore(&session);
}

static void M_SetContinues(const uint8_t continues)
{
    SESSION session = *g_Session;
    session.stats.continues_used = continues;
    Session_Restore(&session);
}

static void M_OpenEntry(void)
{
    SceneTest_StartAt(&g_SceneFlow, SCENE_SCORE_ENTRY);
    M_Run(M_NAME_FRAMES);
}

// Moves from the first glyph to the end mark: up, then left.
static void M_GoToEndMark(void)
{
    M_Press(m_Up);
    M_Press(m_Left);
}

// Names the score "A" and ends the name.
static void M_EnterName(void)
{
    M_Press(m_Shoot);
    M_GoToEndMark();
    M_Press(m_Shoot);
}

// Waits through the run's statistics to the replay prompt, which then
// takes input.
static void M_PassStatistics(void)
{
    M_Run(91);
    M_Press(m_Shoot);
    M_Run(40);
}

// Leaves the replay prompt with cancel and runs until the title begins.
static void M_LeaveToTitle(void)
{
    M_Press(m_Bomb);
    M_Run(20);
    CHECK_EQ_INT(SceneTest_Bottom(), SCENE_TITLE);
}

TEST(the_browser_quits_from_its_last_item_and_saves_the_score)
{
    M_Setup("quit");
    SceneTest_StartAt(&g_SceneFlow, SCENE_SCORE_BROWSE);
    M_Run(21);
    M_Press(m_Bomb);
    CHECK_EQ_INT(SceneTest_Bottom(), SCENE_SCORE_BROWSE);
    M_Press(m_Bomb);
    M_Run(18);
    CHECK(Saves_GetScoreFile()->data == nullptr);
    const RANDOM_STATE expected = M_After(0, 2);
    M_Run(1);
    CHECK(memcmp(g_Random, &expected, sizeof(expected)) == 0);
    CHECK(Saves_GetScoreFile()->data != nullptr);
    CHECK_EQ_INT(SceneTest_Bottom(), SCENE_SCORE_BROWSE);
    M_Run(1);
    CHECK_EQ_INT(SceneTest_Bottom(), SCENE_TITLE);
    M_Teardown();
}

// Holds focus on the difficulties of the scores through the sequence:
// four rights, a left, two cheats and three quits. The next calc with
// focus held marks every stage cleared.
TEST(the_unlock_sequence_marks_every_stage_cleared)
{
    M_Setup("unlock");
    SceneTest_StartAt(&g_SceneFlow, SCENE_SCORE_BROWSE);
    M_Run(21);
    M_Press(m_Shoot);
    const BUTTONS_SAMPLE steps[] = {
        { .focus = true, .right = true }, { .focus = true, .right = true },
        { .focus = true, .right = true }, { .focus = true, .right = true },
        { .focus = true, .left = true },  { .focus = true, .cheat = true },
        { .focus = true, .cheat = true }, { .focus = true, .quit = true },
        { .focus = true, .quit = true },  { .focus = true, .quit = true },
    };
    const BUTTONS_SAMPLE focus = { .focus = true };
    for (int32_t i = 0; i < 10; i++) {
        M_Tick(steps[i]);
        M_Tick(focus);
    }
    CHECK_EQ_INT(g_Progress->clears[0].no_continues[0], 0xffff);
    CHECK_EQ_INT(g_Progress->clears[SCORE_ALL_SHOTS].with_continues[4], 0xffff);
    CHECK_EQ_INT(m_Sounds[SOUND_EFFECT_EXTEND], 1);
    M_Teardown();
}

TEST(name_entry_saves_the_named_score_and_the_last_name)
{
    M_Setup("name");
    M_StartGame(M_SCORE);
    M_SetContinues(2);
    M_OpenEntry();
    M_EnterName();
    M_PassStatistics();
    M_LeaveToTitle();
    HIGH_SCORE_LIST list;
    M_LoadSaved(&list, SHOT_TYPE_SCARLET_TEAM);
    CHECK_EQ_INT(list.count, 1);
    const HIGH_SCORE *const entry = &list.entries[0];
    CHECK_EQ_INT(entry->score, M_SCORE);
    CHECK_EQ_INT(entry->stage, STAGE_4B);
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
    M_StartGame(M_SCORE);
    Session_MarkCleared();
    M_OpenEntry();
    M_PressTimes(m_Shoot, 3);
    M_Press(m_Bomb);
    M_GoToEndMark();
    M_Press(m_Shoot);
    M_PassStatistics();
    M_LeaveToTitle();
    HIGH_SCORE_LIST list;
    M_LoadSaved(&list, SHOT_TYPE_SCARLET_TEAM);
    CHECK_EQ_INT(list.entries[0].stage, 99);
    CHECK(memcmp(list.entries[0].name, "AA      ", 9) == 0);
    M_Teardown();
}

// The menu key also counts as the cancel key, which erases, before it ends
// the name.
TEST(the_menu_key_erases_the_last_byte_and_ends_the_name)
{
    M_Setup("menu_key");
    M_StartGame(M_SCORE);
    M_OpenEntry();
    M_PressTimes(m_Shoot, 2);
    M_Press(m_Menu);
    M_PassStatistics();
    M_LeaveToTitle();
    HIGH_SCORE_LIST list;
    M_LoadSaved(&list, SHOT_TYPE_SCARLET_TEAM);
    CHECK(memcmp(list.entries[0].name, "A       ", 9) == 0);
    M_Teardown();
}

TEST(a_score_below_the_tenth_skips_the_name)
{
    M_Setup("low");
    M_StartGame(1);
    SceneTest_StartAt(&g_SceneFlow, SCENE_SCORE_ENTRY);
    M_Run(1);
    M_PassStatistics();
    M_LeaveToTitle();
    HIGH_SCORE_LIST list;
    M_LoadSaved(&list, SHOT_TYPE_SCARLET_TEAM);
    CHECK_EQ_INT(list.count, 0);
    M_Teardown();
}

TEST(a_replayed_game_records_no_score_and_restores_its_spell_cards)
{
    M_Setup("replayed");
    M_StartGame(M_SCORE);
    Progress_LoadGameProgress();
    Progress_AddSpellCardAttempt(3, "X", "Y");
    Session_SetReplay(true);
    SceneTest_StartAt(&g_SceneFlow, SCENE_SCORE_ENTRY);
    M_Run(1);
    CHECK_EQ_INT(g_Progress->spell_cards[3].attempts[SCORE_ALL_SHOTS], 0);
    M_PassStatistics();
    M_Press(m_Shoot);
    M_Run(20);
    CHECK_EQ_INT(SceneTest_Bottom(), SCENE_TITLE);
    CHECK(!Saves_GetSlot(0)->valid);
    HIGH_SCORE_LIST list;
    M_LoadSaved(&list, SHOT_TYPE_SCARLET_TEAM);
    CHECK_EQ_INT(list.count, 0);
    M_Teardown();
}

TEST(a_continued_game_cannot_save_its_replay)
{
    M_Setup("continued");
    M_StartGame(1);
    M_SetContinues(1);
    SceneTest_StartAt(&g_SceneFlow, SCENE_SCORE_ENTRY);
    M_Run(1);
    M_PassStatistics();
    M_Press(m_Shoot);
    M_Run(20);
    CHECK_EQ_INT(SceneTest_Bottom(), SCENE_TITLE);
    CHECK(!Saves_GetSlot(0)->valid);
    M_Teardown();
}

// Records 31 calcs of stage 1.
static void M_RecordStage(void)
{
    Session_SetStage(STAGE_1);
    CHECK(Result_Log(
        Replay_Register(REPLAY_RECORD, "replay/th8_00.rpy"), LOG_LEVEL_ERROR));
    Session_SetPlaying(true);
    M_Run(31);
    Session_SetPlaying(false);
}

// Opens the slots from the replay prompt and chooses slot 2, which opens
// the name of the replay.
static void M_SaveToSlot2(void)
{
    M_Press(m_Shoot);
    M_Run(21);
    M_Press(m_Down);
    M_Press(m_Shoot);
    M_Run(31);
}

TEST(saving_a_replay_writes_a_slot_that_replay_load_reads_back)
{
    M_Setup("replay");
    M_StartGame(M_SCORE);
    M_RecordStage();
    M_OpenEntry();
    M_EnterName();
    M_PassStatistics();
    M_SaveToSlot2();
    M_GoToEndMark();
    const RANDOM_STATE expected = M_After(1, 2);
    M_Press(m_Shoot);
    CHECK(memcmp(g_Random, &expected, sizeof(expected)) == 0);
    M_Run(20);
    CHECK_EQ_INT(SceneTest_Bottom(), SCENE_TITLE);
    const SAVED_REPLAY *const slot = Saves_GetSlot(1);
    CHECK(slot->valid);
    CHECK_EQ_STR(slot->summary.name, "A       ");
    CHECK_EQ_STR(slot->summary.date, "12/24");
    CHECK_EQ_INT(slot->summary.shot, SHOT_TYPE_SCARLET_TEAM);
    CHECK_EQ_INT(slot->summary.difficulty, DIFFICULTY_HARD);
    CHECK_EQ_INT(slot->summary.score, M_SCORE);
    CHECK(slot->summary.stages[STAGE_1]);
    size_t size = 0;
    const uint8_t *const data = ReplayFiles_Find(slot->path, &size);
    CHECK(data != nullptr);
    READER reader;
    Reader_OpenBuffer(&reader, data, size, nullptr);
    REPLAY_FILE *file = nullptr;
    CHECK(Result_Log(Replay_Load(&reader, &file), LOG_LEVEL_ERROR));
    Reader_Close(&reader);
    CHECK(file != nullptr && file->stages[STAGE_1] != nullptr);
    Replay_Free(file);
    M_Teardown();
}

// Saves the recording into slot 2 as the replay save menu does.
static void M_PutSlot2(void)
{
    char *const path = Saves_GetSlotPath(1);
    const REPLAY_SAVE_INFO info = { .name = "B", .date = "12/23" };
    WRITER writer;
    Writer_OpenBuffer(&writer, &g_HeapAllocator, path);
    CHECK(Result_Log(Replay_Save(&writer, &info), LOG_LEVEL_ERROR));
    size_t size = 0;
    uint8_t *const data = Writer_TakeBuffer(&writer, &size);
    Result_Ignore(Writer_Close(&writer));
    Saves_PutReplayFile(path, data, size);
    Mem_Free(path);
}

TEST(a_used_slot_asks_before_it_is_overwritten)
{
    M_Setup("overwrite");
    M_StartGame(M_SCORE);
    M_RecordStage();
    M_PutSlot2();
    CHECK_EQ_INT(Saves_GetSlot(1)->summary.score, M_SCORE);
    M_RecordStage();
    SESSION session = *g_Session;
    session.score.value = 6000000;
    session.score.shown = 6000000;
    Session_Restore(&session);
    M_OpenEntry();
    M_EnterName();
    M_PassStatistics();
    M_Press(m_Shoot);
    M_Run(21);
    M_Press(m_Down);
    M_Press(m_Shoot);
    M_Run(21);
    M_Press(m_Right);
    M_Press(m_Shoot);
    CHECK_EQ_INT(Saves_GetSlot(1)->summary.score, M_SCORE);
    M_Run(21);
    M_Press(m_Shoot);
    M_Run(21);
    M_Press(m_Shoot);
    M_Run(31);
    M_GoToEndMark();
    M_Press(m_Shoot);
    M_Run(20);
    CHECK_EQ_INT(SceneTest_Bottom(), SCENE_TITLE);
    CHECK_EQ_INT(Saves_GetSlot(1)->summary.score, 6000000);
    M_Teardown();
}

TEST(practice_keeps_a_better_score_and_opens_the_replay_prompt)
{
    M_Setup("practice");
    M_StartGame(M_SCORE);
    Session_SetPractice(true);
    Session_SetDifficulty(DIFFICULTY_NORMAL);
    Progress_KeepPracticeScore(
        SHOT_TYPE_SCARLET_TEAM, STAGE_4B, DIFFICULTY_NORMAL, 4000000);
    Progress_KeepPracticeScore(
        SHOT_TYPE_SCARLET_TEAM, STAGE_4B, DIFFICULTY_HARD, 6000000);
    SceneTest_StartAt(&g_SceneFlow, SCENE_SCORE_ENTRY);
    M_Run(1);
    const PRACTICE_SCORES *const practice =
        &g_Progress->practice[SHOT_TYPE_SCARLET_TEAM];
    CHECK_EQ_INT(practice->scores[STAGE_4B][DIFFICULTY_NORMAL], M_SCORE);
    CHECK_EQ_INT(practice->scores[STAGE_4B][DIFFICULTY_HARD], 6000000);
    M_Run(12);
    M_LeaveToTitle();
    M_Teardown();
}

// Every calc steps the 72 sprites, so each shows from its first frame, over
// the background.
TEST(the_screen_steps_and_draws_every_sprite)
{
    M_Setup("draw");
    M_StartGame(M_SCORE);
    SceneTest_StartAt(&g_SceneFlow, SCENE_SCORE_ENTRY);
    M_Run(2);
    CHECK_EQ_INT(GfxRecorder_QuadCount(), SCORES_SPRITE_COUNT + 1);
    M_Teardown();
}

// Translations

// Browses to the first page of every spell card of every shot, with names
// as the "spell_names" of the engine config and cards 0 and 1 attempted in
// the saved score file, which the browser loads.
static void M_BrowseTranslatedSpellCards(
    const char *const case_name, const char *const names)
{
    M_Setup(case_name);
    char *const more = Str_Format("spell_names: %s", names);
    Th08Notes_Start(more);
    Mem_Free(more);
    Progress_AddSpellCardAttempt(0, "Name", "User");
    Progress_AddSpellCardAttempt(1, "Name", "User");
    Progress_Save();
    SceneTest_StartAt(&g_SceneFlow, SCENE_SCORE_BROWSE);
    M_Run(21);
    M_Press(m_Down);
    M_Press(m_Shoot);
    M_Run(20);
    M_Press(m_Shoot);
    M_Run(20);
    M_Press(m_Shoot);
    M_Run(20);
}

static void M_TeardownTranslated(void)
{
    M_Teardown();
    Th08Notes_Stop();
}

TEST(the_spell_cards_show_their_translated_names_with_their_notes)
{
    M_BrowseTranslatedSpellCards(
        "spell_translated", "{'1': 'Moon\\u0014A note'}");
    CHECK(Th08Notes_Shows());
    M_TeardownTranslated();
}

// Each name of the list hides the note: card 1 hides the note of card 0.
TEST(each_spell_card_name_hides_the_note)
{
    M_BrowseTranslatedSpellCards("spell_note", "{'0': 'Moon\\u0014A note'}");
    CHECK(!Th08Notes_Shows());
    M_TeardownTranslated();
}
