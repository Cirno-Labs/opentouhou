#include "tests/gfx_recorder.h"
#include "tests/host_fake.h"
#include "tests/random_reference.h"
#include "tests/scene_test.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/test_engine_file.h"
#include "tests/test_fonts.h"
#include "tests/test_strings.h"
#include "tests/th06/anm_builder.h"
#include "tests/th06/fakes/fake.h"
#include "tests/th06/th06_data.h"
#include "th06/anm.h"
#include "th06/ascii.h"
#include "th06/buttons.h"
#include "th06/data.h"
#include "th06/engine_config.h"
#include "th06/game_time.h"
#include "th06/playfield.h"
#include "th06/progress.h"
#include "th06/replay.h"
#include "th06/saves.h"
#include "th06/scene.h"
#include "th06/scenes/scores.h"
#include "th06/session.h"
#include "th06/sound.h"

#include "core/base/memory.h"
#include "core/host.h"
#include "core/image.h"
#include "core/io/file.h"
#include "core/io/writer.h"
#include "core/mods.h"
#include "core/vfs.h"
#include "stg/chain.h"
#include "stg/random.h"

#include <string.h>

static char *m_Directory;
static BUTTONS_SAMPLE m_Input;
static int32_t m_Sounds[SOUND_EFFECT_COUNT];

// Writes an ANM file whose scripts each show its one sprite on their
// second frame, also after any interrupt, and then wait.
static void M_WriteAnm(const char *const name, const int32_t scripts)
{
    ANM_BUILDER builder;
    AnmBuilder_Init(&builder, 32, 32);
    builder.blank_texture = true;
    AnmBuilder_AddSprite(&builder, 0, 0.0f, 0.0f, 16.0f, 16.0f);
    const uint32_t sprite = 0;
    const uint32_t any = (uint32_t)-1;
    for (int32_t i = 0; i < scripts; i++) {
        const int32_t script = AnmBuilder_BeginScript(&builder, i);
        AnmBuilder_Instr(&builder, script, 0, 22, &any, 1);
        AnmBuilder_Instr(&builder, script, 1, 1, &sprite, 1);
        AnmBuilder_Instr(&builder, script, 10000, 15, nullptr, 0);
    }
    uint8_t bytes[ANM_BUILDER_MAX_SIZE];
    const size_t size = AnmBuilder_Build(&builder, bytes);
    Th06Data_WriteFile(m_Directory, name, bytes, size);
}

static void M_WriteData(const char *const case_name)
{
    m_Directory = TestDir_Prepare(case_name);
    Th06Data_WriteArchives(m_Directory, -1);
    char *const data = TestDir_Join(m_Directory, "data/result");
    CHECK(Result_Log(File_MakeDir(data), LOG_LEVEL_ERROR));
    Mem_Free(data);
    M_WriteAnm("data/result00.anm", 8);
    M_WriteAnm("data/result01.anm", 7);
    M_WriteAnm("data/result02.anm", 22);
    M_WriteAnm("data/result03.anm", 1);
    IMAGE image = Image_Create(4, 4, &g_HeapAllocator);
    WRITER writer;
    Writer_OpenBuffer(&writer, &g_HeapAllocator, nullptr);
    Image_EncodePng(&image, &writer);
    size_t size;
    uint8_t *const bytes = Writer_TakeBuffer(&writer, &size);
    Result_Ignore(Writer_Close(&writer));
    Th06Data_WriteFile(m_Directory, "data/result/result.jpg", bytes, size);
    Allocator_Free(&g_HeapAllocator, bytes, size);
    Image_Free(&image);
}

static void M_Start(void)
{
    CHECK(Result_Log(Th06Data_Mount(m_Directory), LOG_LEVEL_ERROR));
    GfxRecorder_Start();
    Anm_Init(&g_HeapAllocator);
    Chain_Init();
    GameTime_Freeze(false);
    Playfield_Reset();
    Session_Reset();
    Saves_Load();
    Random_Seed(0x1357);
    Buttons_Clear();
    memset(&m_Input, 0, sizeof(m_Input));
    memset(&fake_Gui, 0, sizeof(fake_Gui));
    memset(m_Sounds, 0, sizeof(m_Sounds));
    CHECK(Result_Log(Scene_Register(), LOG_LEVEL_ERROR));
}

static void M_Setup(const char *const case_name)
{
    TestEngineFile_Load(EngineConfig_Load, "{}");
    M_WriteData(case_name);
    M_Start();
}

static void M_Teardown(void)
{
    Chain_Shutdown();
    Replay_Discard();
    Ascii_Reset();
    Saves_Free();
    Anm_Shutdown();
    GfxRecorder_Stop();
    Th06Data_Unmount();
    Mem_Free(m_Directory);
}

static void M_CountSounds(void)
{
    for (int32_t i = 0; i < SOUND_QUEUE_SIZE; i++) {
        const int32_t sound = g_SoundEvents->queue[i];
        if (sound >= 0 && sound < SOUND_EFFECT_COUNT) {
            m_Sounds[sound]++;
        }
    }
    Sound_Reset();
}

// Runs one tick: the draw chain, then the calc chain, as Game_Tick does.
static void M_Tick(void)
{
    Gfx_BeginTick((GFX_COLOR) {});
    Chain_RunDraw();
    Gfx_EndTick();
    Ascii_Reset();
    Buttons_Latch(&m_Input);
    Chain_RunCalc();
    M_CountSounds();
}

static void M_Run(const int32_t ticks)
{
    for (int32_t i = 0; i < ticks; i++) {
        M_Tick();
    }
}

// Begins scene from boot in a tick that also runs its first calc.
static void M_Begin(const SCENE scene)
{
    SceneTest_SwitchTo(&g_SceneFlow, scene);
    M_Tick();
    CHECK_EQ_INT(SceneTest_Bottom(), scene);
}

// Holds input down for one tick, then releases it for one tick.
static void M_Press(const BUTTONS_SAMPLE input)
{
    m_Input = input;
    M_Tick();
    memset(&m_Input, 0, sizeof(m_Input));
    M_Tick();
}

static RANDOM_STATE M_After(const int32_t draws)
{
    RANDOM_STATE rng = *g_Random;
    for (int32_t i = 0; i < draws; i++) {
        RandomReference_U16InRange(&rng, 256);
    }
    return rng;
}

static void M_LoadSaved(
    HIGH_SCORE_LIST *const list, const int32_t shot, const int32_t difficulty)
{
    *list = (HIGH_SCORE_LIST) {};
    Saves_LoadHighScores(Saves_GetScoreFile(), list, shot, difficulty);
}

static void M_StartGame(const uint32_t score)
{
    Session_SetCharacter(1);
    Session_SetShotType(0);
    Session_SetDifficulty(2);
    Session_SetStage(4);
    SESSION session = *g_Session;
    session.score.value = score;
    session.score.shown = score;
    Session_Restore(&session);
    Progress_LoadTitleProgress();
}

// Waits through the statistics and leaves from the replay prompt.
static void M_LeaveAfterStatistics(void)
{
    M_Run(95);
    M_Press((BUTTONS_SAMPLE) { .shoot = true });
    M_Run(110);
    M_Press((BUTTONS_SAMPLE) { .bomb = true });
    M_Run(61);
}

TEST(practice_records_a_better_score_and_leaves_at_once)
{
    M_Setup("practice");
    Session_SetPractice(true);
    Session_SetCharacter(1);
    Session_SetShotType(0);
    Session_SetStage(3);
    Session_SetDifficulty(1);
    SESSION session = *g_Session;
    session.score.value = 777;
    Session_Restore(&session);
    Progress_LoadTitleProgress();
    Progress_KeepPracticeScore(2, 2, 1, 500);
    const RANDOM_STATE expected = M_After(2);
    M_Begin(SCENE_SCORE_ENTRY);
    CHECK(Anm_GetScript(0x100) == nullptr);
    CHECK_EQ_INT(g_Progress->practice[2][2][1].score, 777);
    CHECK_EQ_INT(g_Random->seed, expected.seed);
    M_Tick();
    CHECK_EQ_INT(SceneTest_Bottom(), SCENE_TITLE);
    PRACTICE_SCORE practice[4][6][4];
    Saves_LoadPractice(Saves_GetScoreFile(), practice);
    CHECK_EQ_INT(practice[2][2][1].score, 777);
    M_Teardown();
}

TEST(practice_keeps_a_better_stored_score)
{
    M_Setup("practice_worse");
    Session_SetPractice(true);
    Session_SetStage(1);
    SESSION session = *g_Session;
    session.score.value = 400;
    Session_Restore(&session);
    Progress_KeepPracticeScore(0, 0, 0, 500);
    M_Begin(SCENE_SCORE_ENTRY);
    CHECK_EQ_INT(g_Progress->practice[0][0][0].score, 500);
    M_Teardown();
}

TEST(the_browser_loads_the_records_and_a_game_keeps_its_own)
{
    M_Setup("records");
    Progress_MarkCleared(2, 3, true);
    M_Begin(SCENE_SCORE_ENTRY);
    CHECK_EQ_INT(g_Progress->clears[2].with_continues[3], 99);
    Chain_Shutdown();
    Chain_Init();
    CHECK(Result_Log(Scene_Register(), LOG_LEVEL_ERROR));
    Saves_Load();
    M_Begin(SCENE_SCORE_BROWSE);
    CHECK_EQ_INT(g_Progress->clears[2].with_continues[3], 1);
    M_Teardown();
}

TEST(name_entry_saves_the_named_score)
{
    M_Setup("name");
    M_StartGame(5000000);
    M_Begin(SCENE_SCORE_ENTRY);
    M_Run(30);
    M_Press((BUTTONS_SAMPLE) { .shoot = true });
    M_Press((BUTTONS_SAMPLE) { .right = true });
    M_Press((BUTTONS_SAMPLE) { .shoot = true });
    M_Press((BUTTONS_SAMPLE) { .menu = true });
    M_LeaveAfterStatistics();
    M_Tick();
    CHECK_EQ_INT(SceneTest_Bottom(), SCENE_TITLE);
    HIGH_SCORE_LIST list;
    M_LoadSaved(&list, 2, 2);
    CHECK_EQ_INT(list.count, 1);
    CHECK_EQ_INT(list.entries[0].score, 5000000);
    CHECK_EQ_INT(list.entries[0].stage, 4);
    CHECK(memcmp(list.entries[0].name, "AB      ", 9) == 0);
    M_Teardown();
}

TEST(a_cleared_game_stores_stage_99)
{
    M_Setup("cleared");
    M_StartGame(5000000);
    SESSION session = *g_Session;
    session.run.game_cleared = true;
    Session_Restore(&session);
    M_Begin(SCENE_SCORE_ENTRY);
    M_Run(30);
    M_Press((BUTTONS_SAMPLE) { .menu = true });
    M_LeaveAfterStatistics();
    HIGH_SCORE_LIST list;
    M_LoadSaved(&list, 2, 2);
    CHECK_EQ_INT(list.entries[0].stage, 99);
    M_Teardown();
}

// Erasing writes a space where the cursor was before it moves back, so
// the last byte typed stays.
TEST(erasing_keeps_the_byte_before_the_cursor)
{
    M_Setup("erase");
    M_StartGame(5000000);
    M_Begin(SCENE_SCORE_ENTRY);
    M_Run(30);
    M_Press((BUTTONS_SAMPLE) { .shoot = true });
    M_Press((BUTTONS_SAMPLE) { .shoot = true });
    M_Press((BUTTONS_SAMPLE) { .bomb = true });
    M_Press((BUTTONS_SAMPLE) { .right = true });
    M_Press((BUTTONS_SAMPLE) { .shoot = true });
    M_Press((BUTTONS_SAMPLE) { .menu = true });
    M_LeaveAfterStatistics();
    HIGH_SCORE_LIST list;
    M_LoadSaved(&list, 2, 2);
    CHECK(memcmp(list.entries[0].name, "AB      ", 9) == 0);
    M_Teardown();
}

TEST(a_ninth_byte_replaces_the_eighth)
{
    M_Setup("ninth");
    M_StartGame(5000000);
    M_Begin(SCENE_SCORE_ENTRY);
    M_Run(30);
    for (int32_t i = 0; i < 8; i++) {
        M_Press((BUTTONS_SAMPLE) { .shoot = true });
    }
    M_Press((BUTTONS_SAMPLE) { .up = true });
    M_Press((BUTTONS_SAMPLE) { .shoot = true });
    M_Press((BUTTONS_SAMPLE) { .bomb = true });
    M_Press((BUTTONS_SAMPLE) { .menu = true });
    M_LeaveAfterStatistics();
    HIGH_SCORE_LIST list;
    M_LoadSaved(&list, 2, 2);
    CHECK(memcmp(list.entries[0].name, "AAAAAAA ", 9) == 0);
    M_Teardown();
}

TEST(a_score_below_the_tenth_skips_the_name)
{
    M_Setup("low");
    M_StartGame(1);
    M_Begin(SCENE_SCORE_ENTRY);
    M_Run(30);
    M_Press((BUTTONS_SAMPLE) { .shoot = true });
    M_LeaveAfterStatistics();
    M_Tick();
    CHECK_EQ_INT(SceneTest_Bottom(), SCENE_TITLE);
    HIGH_SCORE_LIST list;
    M_LoadSaved(&list, 2, 2);
    CHECK_EQ_INT(list.count, 0);
    M_Teardown();
}

TEST(a_continued_game_cannot_save_its_replay)
{
    M_Setup("continued");
    M_StartGame(5000000);
    SESSION session = *g_Session;
    session.stats.continues_used = 1;
    Session_Restore(&session);
    M_Begin(SCENE_SCORE_ENTRY);
    M_Run(30);
    M_Press((BUTTONS_SAMPLE) { .menu = true });
    M_Run(95);
    M_Press((BUTTONS_SAMPLE) { .shoot = true });
    M_Run(110);
    CHECK(SceneTest_Bottom() != SCENE_TITLE);
    M_Press((BUTTONS_SAMPLE) { .shoot = true });
    M_Run(61);
    M_Tick();
    CHECK_EQ_INT(SceneTest_Bottom(), SCENE_TITLE);
    CHECK(!Saves_GetSlot(0)->valid);
    M_Teardown();
}

// Enters the name "A" and goes to the replay slots: the second, which the
// next shot saves to.
static void M_GoToSecondReplaySlot(void)
{
    M_Begin(SCENE_SCORE_ENTRY);
    M_Run(30);
    M_Press((BUTTONS_SAMPLE) { .shoot = true });
    M_Press((BUTTONS_SAMPLE) { .menu = true });
    M_Run(95);
    M_Press((BUTTONS_SAMPLE) { .shoot = true });
    M_Run(110);
    M_Press((BUTTONS_SAMPLE) { .shoot = true });
    M_Run(21);
    M_Press((BUTTONS_SAMPLE) { .down = true });
    M_Press((BUTTONS_SAMPLE) { .shoot = true });
    M_Run(31);
    M_Press((BUTTONS_SAMPLE) { .up = true });
    M_Press((BUTTONS_SAMPLE) { .left = true });
}

TEST(saving_a_replay_writes_the_slot_and_draws_six_values)
{
    M_Setup("replay");
    M_StartGame(5000000);
    Session_SetStage(1);
    Session_SetLives(5);
    CHECK(Result_Log(Replay_Register(REPLAY_RECORD, nullptr), LOG_LEVEL_ERROR));
    Saves_SetDate("12/24/26");
    M_GoToSecondReplaySlot();
    RANDOM_STATE expected = *g_Random;
    RandomReference_U16InRange(&expected, 128);
    for (int32_t i = 0; i < 5; i++) {
        RandomReference_U16InRange(&expected, 256);
    }
    M_Press((BUTTONS_SAMPLE) { .shoot = true });
    M_Run(61);
    M_Tick();
    CHECK_EQ_INT(SceneTest_Bottom(), SCENE_TITLE);
    CHECK_EQ_INT(g_Random->seed, expected.seed);
    const SAVED_REPLAY *const slot = Saves_GetSlot(1);
    CHECK(slot->valid);
    CHECK(memcmp(slot->name, "A       ", 9) == 0);
    CHECK_EQ_STR(slot->summary.date, "12/24/26");
    CHECK_EQ_INT(slot->summary.shot, 2);
    CHECK_EQ_INT(slot->summary.score, 5000000);
    Session_SetLives(0);
    Session_SetReplay(true);
    CHECK(
        Result_Log(Replay_Register(REPLAY_PLAY, slot->path), LOG_LEVEL_ERROR));
    CHECK_EQ_INT(g_Session->player.lives, 5);
    CHECK_EQ_INT(g_Session->run.character, 1);
    Replay_Discard();
    M_Teardown();
}

// Mounts a patch that replaces a stage script over the game's files, as the
// host mounts mods.
static void M_MountGameplayPatch(void)
{
    const FOLDERS folders = {
        .mode = FOLDERS_PORTABLE,
        .program_dir = m_Directory,
    };
    char *dir = nullptr;
    CHECK(Result_Log(Mods_GetDir(&folders, &dir), LOG_LEVEL_ERROR));
    char *const patch = TestDir_Join(dir, "a/gameplay");
    char *const game_dir = TestDir_Join(patch, "th06");
    CHECK(Result_Log(File_MakeDir(game_dir), LOG_LEVEL_ERROR));
    char *const patch_js = TestDir_Join(patch, "patch.js");
    TestDir_Write(patch_js, "{}", 2);
    char *const ecl = TestDir_Join(game_dir, "ecldata1.ecl");
    TestDir_Write(ecl, "ECL", 3);
    Mem_Free(ecl);
    Mem_Free(patch_js);
    Mem_Free(game_dir);
    Mem_Free(patch);
    Mem_Free(dir);
    INI *settings = nullptr;
    CHECK(Result_Log(
        Ini_Parse("", 0, &g_HeapAllocator, &settings), LOG_LEVEL_ERROR));
    VFS *const files = Host_GetFiles();
    VFS_SOURCE *source = nullptr;
    const RESULT opened = Mods_Open("th06", &folders, settings, files, &source);
    CHECK(Result_Log(opened, LOG_LEVEL_ERROR));
    Ini_Free(settings);
    CHECK(source != nullptr);
    Vfs_MountSource(files, "", source, 100);
}

TEST(a_replay_saves_while_a_gameplay_patch_is_mounted)
{
    M_Setup("patched_replay");
    M_MountGameplayPatch();
    M_StartGame(5000000);
    CHECK(Result_Log(Replay_Register(REPLAY_RECORD, nullptr), LOG_LEVEL_ERROR));
    M_GoToSecondReplaySlot();
    M_Press((BUTTONS_SAMPLE) { .shoot = true });
    M_Run(61);
    M_Tick();
    CHECK_EQ_INT(SceneTest_Bottom(), SCENE_TITLE);
    CHECK(Saves_GetSlot(1)->valid);
    M_Teardown();
}

TEST(the_unlock_sequence_marks_every_game_cleared)
{
    M_Setup("unlock");
    M_StartGame(0);
    M_Begin(SCENE_SCORE_BROWSE);
    M_Run(20);
    for (int32_t i = 0; i < 3; i++) {
        M_Press((BUTTONS_SAMPLE) { .down = true });
    }
    M_Press((BUTTONS_SAMPLE) { .shoot = true });
    const BUTTONS_SAMPLE keys[] = {
        { .focus = true, .unlock_start = true },
        { .focus = true },
        { .focus = true, .unlock_start = true },
        { .focus = true },
        { .focus = true, .unlock_start = true },
        { .focus = true },
        { .focus = true, .unlock_start = true },
        { .focus = true },
        { .focus = true, .unlock_start = true },
        { .focus = true, .quit = true },
        { .focus = true },
        { .focus = true, .quit = true },
        { .focus = true, .unlock_end = true },
        { .focus = true },
        { .focus = true, .unlock_end = true },
        { .focus = true },
        { .focus = true, .unlock_end = true },
    };
    for (size_t i = 0; i < sizeof(keys) / sizeof(keys[0]); i++) {
        m_Input = keys[i];
        M_Tick();
    }
    CHECK_EQ_INT(g_Progress->clears[3].with_continues[4], 1);
    memset(&m_Input, 0, sizeof(m_Input));
    m_Input.focus = true;
    M_Tick();
    CHECK_EQ_INT(g_Progress->clears[3].with_continues[4], 99);
    CHECK_EQ_INT(g_Progress->clears[0].without_continues[0], 99);
    CHECK_EQ_INT(m_Sounds[SOUND_EFFECT_EXTEND], 1);
    M_Teardown();
}

TEST(a_wrong_key_restarts_the_unlock_sequence)
{
    M_Setup("unlock_wrong");
    M_StartGame(0);
    M_Begin(SCENE_SCORE_BROWSE);
    M_Run(20);
    for (int32_t i = 0; i < 3; i++) {
        M_Press((BUTTONS_SAMPLE) { .down = true });
    }
    M_Press((BUTTONS_SAMPLE) { .shoot = true });
    for (int32_t i = 0; i < 11; i++) {
        memset(&m_Input, 0, sizeof(m_Input));
        m_Input.focus = true;
        m_Input.unlock_start = i < 5;
        m_Input.quit = i == 5 || i == 7;
        m_Input.menu = i == 6;
        m_Input.unlock_end = i >= 8;
        M_Tick();
        memset(&m_Input, 0, sizeof(m_Input));
        m_Input.focus = true;
        M_Tick();
    }
    M_Tick();
    CHECK_EQ_INT(g_Progress->clears[3].with_continues[4], 1);
    M_Teardown();
}

TEST(the_browser_leaves_from_its_last_entry)
{
    M_Setup("browser");
    M_StartGame(0);
    M_Begin(SCENE_SCORE_BROWSE);
    M_Run(20);
    M_Press((BUTTONS_SAMPLE) { .bomb = true });
    M_Press((BUTTONS_SAMPLE) { .shoot = true });
    CHECK_EQ_INT(m_Sounds[SOUND_EFFECT_CANCEL], 2);
    M_Run(55);
    CHECK(SceneTest_Bottom() != SCENE_TITLE);
    const RANDOM_STATE expected = M_After(2);
    M_Tick();
    M_Tick();
    CHECK_EQ_INT(SceneTest_Bottom(), SCENE_TITLE);
    CHECK_EQ_INT(g_Random->seed, expected.seed);
    M_Teardown();
}

// Every calc steps all 38 sprites, so each shows on its second frame.
TEST(the_screen_steps_and_draws_every_sprite)
{
    M_Setup("draw");
    M_StartGame(5000000);
    M_Begin(SCENE_SCORE_ENTRY);
    M_Tick();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 39);
    M_Teardown();
}

TEST(the_results_menu_preserves_precolored_artwork)
{
    M_Setup("menu_colors");
    M_Begin(SCENE_SCORE_BROWSE);
    M_Run(2);
    int32_t found = 0;
    for (int32_t i = 0; i < GfxRecorder_QuadCount(); i++) {
        const uint64_t id = GfxRecorder_QuadId(i);
        const uint32_t part = (uint32_t)id;
        if (id == 0 || (part != 0 && part != 1 && part != 2 && part != 0x25)) {
            continue;
        }
        const GFX_RECORDED_QUAD *const quad = GfxRecorder_Quad(i);
        CHECK_EQ_INT(quad->vertices[0].color.red, 255);
        CHECK_EQ_INT(quad->vertices[0].color.green, 255);
        CHECK_EQ_INT(quad->vertices[0].color.blue, 255);
        CHECK_EQ_INT(quad->vertices[0].color.alpha, part == 1 ? 0xb0 : 0xff);
        found++;
    }
    CHECK_EQ_INT(found, 4);
    M_Teardown();
}

TEST(the_unlock_sequence_needs_focus_or_skip_held)
{
    M_Setup("unlock_held");
    M_StartGame(0);
    M_Begin(SCENE_SCORE_BROWSE);
    M_Run(20);
    for (int32_t i = 0; i < 3; i++) {
        M_Press((BUTTONS_SAMPLE) { .down = true });
    }
    M_Press((BUTTONS_SAMPLE) { .shoot = true });
    for (int32_t i = 0; i < 10; i++) {
        M_Press((BUTTONS_SAMPLE) {
            .unlock_start = i < 5,
            .quit = i == 5 || i == 6,
            .unlock_end = i >= 7,
        });
    }
    M_Tick();
    CHECK_EQ_INT(g_Progress->clears[3].with_continues[4], 1);
    M_Teardown();
}

// Layout config

// Lays text out as translations do: the text of "text_layout" and
// "draw_layout" and the rows of "scores_layout".
static void M_SetLayout(void)
{
    TestEngineFile_Load(
        EngineConfig_Load,
        "{text_layout: {"
        "  byte_grid_advance: false, surface_width: 1024, source_trim: 0,"
        "  source_height: 32, shade_surface_width: true,"
        "}, draw_layout: {scale_3d_quads_by_texture_size: false},"
        "scores_layout: {"
        "  shot_name_align: 'left', entry_columns: true, capture_x: 472,"
        "}}");
}

// Sets up as M_Setup does, with text.anm holding the 16 text rows of the
// screen, 256 x 16 each, and the text font. With layout, lays text out
// by M_SetLayout.
static void M_SetupText(const char *const case_name, const bool layout)
{
    if (layout) {
        M_SetLayout();
    } else {
        TestEngineFile_Load(EngineConfig_Load, "{}");
    }
    M_WriteData(case_name);
    ANM_BUILDER builder;
    AnmBuilder_Init(&builder, 256, 256);
    for (int32_t i = 0; i < 16; i++) {
        AnmBuilder_AddSprite(&builder, 8 + i, 0.0f, 16.0f * i, 256.0f, 16.0f);
    }
    uint8_t bytes[ANM_BUILDER_MAX_SIZE];
    const size_t size = AnmBuilder_Build(&builder, bytes);
    Th06Data_WriteFile(m_Directory, "data/text.anm", bytes, size);
    M_Start();
    CHECK(Result_Log(Anm_Load(0, "data/text.anm", 0x700), LOG_LEVEL_ERROR));
    CHECK(Result_Log(
        Anm_CreateTexture(0, 256, 256, ANM_TEXTURE_RGBA8), LOG_LEVEL_ERROR));
    TestFonts_UseBuiltin();
    CHECK(Result_Log(Anm_InitText(nullptr), LOG_LEVEL_ERROR));
}

static void M_TeardownText(void)
{
    M_Teardown();
    Anm_ShutdownText();
    EngineConfig_Free();
}

// Returns the leftmost column of text row row that text drew into, or -1.
static int32_t M_LeftmostDrawn(const int32_t row)
{
    const IMAGE *const image = GfxRecorder_TextureImage(Anm_GetTexture(0));
    int32_t leftmost = -1;
    for (int32_t y = row * 16; y < row * 16 + 16; y++) {
        for (int32_t x = 0; x < image->width; x++) {
            const size_t at = ((size_t)y * (size_t)image->width + (size_t)x);
            if (image->pixels[at * 4 + 3] != 0
                && (leftmost < 0 || x < leftmost)) {
                leftmost = x;
            }
        }
    }
    return leftmost;
}

TEST(the_shot_names_are_centered_in_their_rows)
{
    M_SetupText("shot_names_centered", false);
    M_StartGame(5000000);
    M_Begin(SCENE_SCORE_ENTRY);
    M_Tick();
    CHECK(M_LeftmostDrawn(0) > 32);
    CHECK(M_LeftmostDrawn(1) > 32);
    M_TeardownText();
}

TEST(shot_name_align_left_puts_the_shot_names_at_the_left_of_their_rows)
{
    M_SetupText("shot_names_left", true);
    M_StartGame(5000000);
    M_Begin(SCENE_SCORE_ENTRY);
    M_Tick();
    CHECK(M_LeftmostDrawn(0) >= 0 && M_LeftmostDrawn(0) < 4);
    CHECK(M_LeftmostDrawn(1) >= 0 && M_LeftmostDrawn(1) < 4);
    M_TeardownText();
}

TEST(entry_columns_fit_ten_score_digits_into_nine_cells)
{
    M_SetupText("score_width", true);
    M_Begin(SCENE_SCORE_BROWSE);
    M_Run(20);
    M_Press((BUTTONS_SAMPLE) { .shoot = true });
    M_Run(22);
    Gfx_BeginTick((GFX_COLOR) {});
    Chain_RunDraw();
    Gfx_EndTick();
    int32_t found = 0;
    for (int32_t i = 0; i + 2 < g_AsciiText->string_count; i++) {
        const ASCII_STRING *const name = &g_AsciiText->strings[i];
        if (strcmp(name->text, "Nanashi ") != 0) {
            continue;
        }
        const ASCII_STRING *const score = &g_AsciiText->strings[i + 1];
        const ASCII_STRING *const stage = &g_AsciiText->strings[i + 2];
        CHECK_EQ_INT(strlen(score->text), 10);
        CHECK(score->scale_x == 0.9f);
        CHECK(score->scale_y == name->scale_y);
        CHECK(score->pos.x == name->pos.x + 126.0f);
        CHECK_EQ_STR(stage->text, "(1)");
        CHECK(stage->scale_x == name->scale_x);
        CHECK(stage->pos.x > score->pos.x + 125.9f);
        CHECK(stage->pos.x < score->pos.x + 126.1f);
        found++;
    }
    CHECK_EQ_INT(found, 20);
    M_TeardownText();
}

TEST(entry_columns_keep_the_clear_label_outside_a_ten_digit_score)
{
    M_SetupText("clear_score_width", true);
    M_StartGame(1234567890);
    SESSION session = *g_Session;
    session.run.game_cleared = true;
    Session_Restore(&session);
    TestStrings_Load("[strings]\nRESULT_CLEAR_LABEL = (Done)\n");
    M_Begin(SCENE_SCORE_ENTRY);
    M_Run(2);
    Gfx_BeginTick((GFX_COLOR) {});
    Chain_RunDraw();
    Gfx_EndTick();
    int32_t found = 0;
    for (int32_t i = 0; i + 1 < g_AsciiText->string_count; i++) {
        const ASCII_STRING *const score = &g_AsciiText->strings[i];
        if (strcmp(score->text, "1234567890") != 0) {
            continue;
        }
        const ASCII_STRING *const label = &g_AsciiText->strings[i + 1];
        CHECK(score->scale_x == 0.9f);
        CHECK_EQ_STR(label->text, "(Done)");
        CHECK(label->scale_x == 1.0f);
        CHECK(label->pos.x > score->pos.x + 125.9f);
        CHECK(label->pos.x < score->pos.x + 126.1f);
        found++;
    }
    CHECK_EQ_INT(found, 1);
    TestStrings_Load(nullptr);
    M_TeardownText();
}

// Opens the spell card page of the browser, four entries below Normal,
// draws it once, and returns how far right of its number the capture rate
// of the first card is drawn.
static float M_CaptureOffset(void)
{
    M_StartGame(0);
    M_Begin(SCENE_SCORE_BROWSE);
    M_Run(20);
    for (int32_t i = 0; i < 4; i++) {
        M_Press((BUTTONS_SAMPLE) { .down = true });
    }
    M_Press((BUTTONS_SAMPLE) { .shoot = true });
    M_Run(25);
    Gfx_BeginTick((GFX_COLOR) {});
    Chain_RunDraw();
    Gfx_EndTick();
    float number = -1.0f;
    float capture = -1.0f;
    for (int32_t i = 0; i < g_AsciiText->string_count; i++) {
        const ASCII_STRING *const string = &g_AsciiText->strings[i];
        if (strcmp(string->text, "No.01") == 0) {
            number = string->pos.x;
        } else if (
            number >= 0.0f && capture < 0.0f
            && strcmp(string->text, "  0/  0") == 0) {
            capture = string->pos.x;
        }
    }
    CHECK(number >= 0.0f && capture >= 0.0f);
    return capture - number;
}

TEST(the_capture_rates_are_368_pixels_right_of_the_numbers)
{
    M_SetupText("capture_retail", false);
    CHECK(M_CaptureOffset() == 368.0f);
    M_TeardownText();
}

TEST(capture_x_moves_the_capture_rates_472_pixels_right)
{
    M_SetupText("capture_x", true);
    CHECK(M_CaptureOffset() == 472.0f);
    M_TeardownText();
}
