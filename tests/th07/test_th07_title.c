#include "tests/chain_probe.h"
#include "tests/gfx_recorder.h"
#include "tests/host_fake.h"
#include "tests/scene_test.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/test_engine_file.h"
#include "tests/test_fonts.h"
#include "tests/test_strings.h"
#include "tests/th07/fakes/fake.h"
#include "tests/th07/th07_anm_builder.h"
#include "tests/th07/th07_data.h"
#include "th07/anm.h"
#include "th07/ascii.h"
#include "th07/buttons.h"
#include "th07/engine_config.h"
#include "th07/playfield.h"
#include "th07/progress.h"
#include "th07/replay.h"
#include "th07/saves.h"
#include "th07/scene.h"
#include "th07/scenes/title.h"
#include "th07/session.h"
#include "th07/settings.h"
#include "th07/sound.h"
#include "th07/strings.h"

#include "core/base/memory.h"
#include "core/image.h"
#include "core/io/file.h"
#include "core/io/writer.h"
#include "stg/chain.h"
#include "stg/replay_files.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#define M_PLAIN_SIZE 0x54
#define M_HEADER_SIZE 0xe8
#define M_STAGE_SIZE 0x2c
#define M_MAX_SIZE 0x1000
#define M_IDLE_TEST_FRAMES 900

static const TH07_DATA_FILE m_Version = { "th07_0100b.ver", "0100b" };
static const BUTTONS_SAMPLE m_NoInput;
static const BUTTONS_SAMPLE m_Shoot = { .shoot = true };
static const BUTTONS_SAMPLE m_Bomb = { .bomb = true };
static const BUTTONS_SAMPLE m_Up = { .up = true };
static const BUTTONS_SAMPLE m_Down = { .down = true };
static const BUTTONS_SAMPLE m_Left = { .left = true };
static const BUTTONS_SAMPLE m_Right = { .right = true };

// Shows the title's sprite on the help lines, so that their text renders.
static ANM_INSTR m_HelpInstrs[] = {
    { .opcode = 3, .args = { { .i = 0x900 } } },
    { .opcode = -1 },
};

static ANM_SCRIPT m_HelpScript = { m_HelpInstrs, 2, 0 };
static char *m_Directory;

static void M_PutU32(uint8_t *const b, const size_t offset, const uint32_t v)
{
    for (int32_t i = 0; i < 4; i++) {
        b[offset + (size_t)i] = (uint8_t)(v >> (8 * i));
    }
}

// Returns a replay of shot, difficulty and slowdown with one frame in each
// slot of slots, from 1 to 7, as SaveReplay writes it, in *size bytes.
static uint8_t *M_Replay(
    const uint8_t shot, const uint8_t difficulty, const uint32_t slots,
    const float slowdown, size_t *const size)
{
    uint8_t plain[M_MAX_SIZE] = {};
    memcpy(plain, "T7RP", 4);
    plain[4] = 0x00;
    plain[5] = 0x11;
    plain[0xc] = 0x5a;
    plain[0xd] = 0xc3;
    plain[0x54] = 0x99;
    plain[0x55] = 0x62;
    plain[0x56] = shot;
    plain[0x57] = difficulty;
    memcpy(plain + 0x58, "11/15", 6);
    memcpy(plain + 0x5e, "TEST", 5);
    memcpy(plain + 0xcc, &slowdown, sizeof(slowdown));
    memcpy(plain + 0xe0, "0100b", 6);
    size_t end = M_HEADER_SIZE;
    for (int32_t slot = 1; slot <= 7; slot++) {
        if ((slots >> slot & 1) != 0) {
            M_PutU32(plain, 0x1c + 4 * (size_t)(slot - 1), (uint32_t)end);
            M_PutU32(plain, end, (uint32_t)slot * 100);
            end += M_STAGE_SIZE + 4;
        }
    }
    for (int32_t slot = 1; slot <= 7; slot++) {
        if ((slots >> slot & 1) != 0) {
            M_PutU32(plain, 0x38 + 4 * (size_t)(slot - 1), (uint32_t)end);
            plain[end++] = 0;
        }
    }
    // Packs every byte after the plain ones as an LZSS literal.
    uint8_t *const file = Mem_AllocZ(M_MAX_SIZE * 2);
    memcpy(file, plain, M_PLAIN_SIZE);
    uint32_t bit = 0;
    uint8_t *const packed = file + M_PLAIN_SIZE;
    for (size_t i = M_PLAIN_SIZE; i <= end; i++) {
        const uint32_t value = i < end ? 0x100u | plain[i] : 0;
        const int32_t count = i < end ? 9 : 14;
        for (int32_t b = count - 1; b >= 0; b--) {
            if ((value >> b & 1) != 0) {
                packed[bit / 8] |= (uint8_t)(0x80 >> (bit % 8));
            }
            bit++;
        }
    }
    *size = M_PLAIN_SIZE + bit / 8;
    M_PutU32(file, 0x10, (uint32_t)end);
    M_PutU32(file, 0x14, bit / 8);
    M_PutU32(file, 0x18, (uint32_t)(end - M_PLAIN_SIZE));
    uint32_t checksum = 0x3f000318;
    for (size_t i = 0xd; i < *size; i++) {
        checksum += file[i];
    }
    M_PutU32(file, 8, checksum);
    uint8_t key = file[0xd];
    for (size_t i = 0x10; i < *size; i++) {
        file[i] = (uint8_t)(file[i] + key);
        key = (uint8_t)(key + 7);
    }
    return file;
}

static void M_WriteReplay(
    const char *const name, const uint8_t shot, const uint8_t difficulty,
    const uint32_t slots)
{
    size_t size;
    uint8_t *const bytes = M_Replay(shot, difficulty, slots, 0.0f, &size);
    Th07Data_WriteFile(m_Directory, name, bytes, size);
    Mem_Free(bytes);
}

static void M_KeepDemo(
    const int32_t index, const uint8_t shot, const uint8_t difficulty,
    const uint32_t slots)
{
    size_t size;
    uint8_t *const bytes = M_Replay(shot, difficulty, slots, 0.0f, &size);
    ReplayFiles_Add(Title_GetDemoPath(index), bytes, size);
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

static void M_Setup(const char *const case_name)
{
    m_Directory = TestDir_Prepare(case_name);
    Th07Data_WriteArchive(m_Directory, &m_Version, 1);
    Th07Data_WriteMusic(m_Directory, nullptr, 0);
    const char *const dirs[] = {
        "data",
        "data/title",
        "data/result",
        "replay",
    };
    for (size_t i = 0; i < sizeof(dirs) / sizeof(dirs[0]); i++) {
        char *const dir = TestDir_Join(m_Directory, dirs[i]);
        CHECK(Result_Log(File_MakeDir(dir), LOG_LEVEL_ERROR));
        Mem_Free(dir);
    }
    ANM_BUILDER builder;
    AnmBuilder_Init(&builder);
    ANM_BUILDER_ANM *const anm = AnmBuilder_Add(&builder, 32, 32, "@");
    AnmBuilder_AddSprite(anm, 0, 0.0f, 0.0f, 16.0f, 16.0f);
    AnmBuilder_WriteFile(&builder, m_Directory, "data/title01.anm");
    AnmBuilder_WriteFile(&builder, m_Directory, "data/result00.anm");
    M_WriteImage("data/title/title00.jpg");
    M_WriteImage("data/title/select00.jpg");
    M_WriteImage("data/title/phantasm.jpg");
    M_WriteImage("data/result/result.jpg");
    CHECK(Result_Log(Th07Data_Mount(m_Directory), LOG_LEVEL_ERROR));
    GfxRecorder_Start();
    Playfield_Reset();
    Session_Reset();
    memset(&fake_Gameplay, 0, sizeof(fake_Gameplay));
    Progress_Reset();
    Replay_Reset();
    FakeHost_Reset();
    for (int32_t device = 0; device < INPUT_DEVICE_COUNT; device++) {
        FakeHost_SetDeviceInput(
            (INPUT_DEVICE)device, &m_NoInput, sizeof(m_NoInput));
    }
    Settings_Reset();
    Buttons_Clear();
    Buttons_ClearPlay();
    Sound_Reset();
    Anm_Init(&g_HeapAllocator);
    Anm_SetScriptEntry(0x706, &m_HelpScript);
    Chain_Init();
    CHECK(Result_Log(Scene_Register(), LOG_LEVEL_ERROR));
}

static void M_OpenSaves(void)
{
    Saves_Load();
}

// Opens the saves, loads the records, lets set change them and writes them
// to the score file, which the title loads when it is added.
static void M_SaveRecords(void (*const set)(void))
{
    static HIGH_SCORE_LIST lists[SCORE_DIFFICULTY_COUNT][SCORE_SHOT_COUNT];
    M_OpenSaves();
    Progress_LoadTitleProgress();
    Progress_LoadPlayStats();
    set();
    Saves_LoadHighScoreLists(Saves_GetScoreFile(), lists);
    LAST_NAME last_name;
    Saves_LoadLastName(Saves_GetScoreFile(), &last_name);
    Progress_SaveHighScoreLists(lists, &last_name);
}

static void M_Teardown(void)
{
    Chain_Shutdown();
    Anm_Shutdown();
    Saves_Free();
    ReplayFiles_Clear();
    GfxRecorder_Stop();
    Th07Data_Unmount();
    Mem_Free(m_Directory);
}

static CHAIN_RUN M_Tick(const BUTTONS_SAMPLE input)
{
    Sound_Reset();
    Buttons_Latch(&input);
    Gfx_BeginTick((GFX_COLOR) {});
    Chain_RunDraw();
    Gfx_EndTick();
    const CHAIN_RUN run = Chain_RunCalc();
    Saves_ScanReplays();
    return run;
}

static void M_Run(const int32_t ticks)
{
    for (int32_t i = 0; i < ticks; i++) {
        M_Tick(m_NoInput);
    }
}

static void M_Press(const BUTTONS_SAMPLE input)
{
    M_Tick(input);
    M_Tick(m_NoInput);
}

// Brings the title up once with Phantasm closed, then switches to
// gameplay.
static void M_LeaveTitleWithPhantasmClosed(void)
{
    M_Tick(m_NoInput);
    CHECK_EQ_INT(SceneTest_Bottom(), SCENE_TITLE);
    SceneTest_SwitchTo(&g_SceneFlow, SCENE_GAMEPLAY);
    M_Tick(m_NoInput);
    CHECK_EQ_INT(SceneTest_Bottom(), SCENE_GAMEPLAY);
}

static void M_PressTimes(const BUTTONS_SAMPLE input, const int32_t times)
{
    for (int32_t i = 0; i < times; i++) {
        M_Press(input);
    }
}

static bool M_TitleAdded(void)
{
    for (const CHAIN_ELEM *elem = ChainProbe_GetCalc()->next; elem != nullptr;
         elem = elem->next) {
        if (elem->priority == 3) {
            return true;
        }
    }
    return false;
}

static int M_FadeCount(void)
{
    int count = 0;
    for (const CHAIN_ELEM *elem = ChainProbe_GetDraw()->next; elem != nullptr;
         elem = elem->next) {
        count += elem->priority == 17;
    }
    return count;
}

// Boots to the title menu and waits until it takes input.
static void M_OpenTitle(void)
{
    M_Run(10);
}

// Confirms the title menu entry at the cursor, then the difficulty,
// character and shot selects.
static void M_ConfirmSelects(void)
{
    M_Press(m_Shoot);
    M_Run(30);
    M_Press(m_Shoot);
    M_Run(30);
    M_Press(m_Shoot);
    M_Run(30);
    M_Tick(m_Shoot);
}

// Runs the calc that takes the title's request, and returns whether it
// went to gameplay.
static bool M_PlayRequested(void)
{
    M_Tick(m_NoInput);
    return SceneTest_Bottom() == SCENE_GAMEPLAY && !M_TitleAdded();
}

TEST(start_sets_up_a_game_from_the_selects)
{
    M_Setup("start");
    M_OpenTitle();
    M_ConfirmSelects();
    CHECK_EQ_INT(g_SoundEvents->music, SOUND_MUSIC_STOP);
    CHECK(M_PlayRequested());
    CHECK_EQ_INT(g_Session->run.difficulty, 1);
    CHECK_EQ_INT(g_Session->run.character, 0);
    CHECK_EQ_INT(g_Session->run.shot_type, 0);
    CHECK_EQ_INT(g_Session->run.stage, 0);
    CHECK(!g_Session->run.in_replay);
    CHECK(!g_Session->run.in_practice);
    M_Tick(m_NoInput);
    CHECK_EQ_INT(fake_Gameplay.register_count, 1);
    M_Teardown();
}

TEST(the_selects_choose_difficulty_character_and_shot)
{
    M_Setup("choose");
    M_OpenTitle();
    M_Press(m_Shoot);
    M_Run(30);
    M_PressTimes(m_Down, 2);
    M_Press(m_Shoot);
    M_Run(30);
    M_Press(m_Left);
    M_Press(m_Shoot);
    M_Run(30);
    M_Press(m_Down);
    M_Press(m_Shoot);
    CHECK(M_PlayRequested());
    CHECK_EQ_INT(g_Session->run.difficulty, 3);
    CHECK_EQ_INT(g_Session->run.character, 2);
    CHECK_EQ_INT(g_Session->run.shot_type, 1);
    CHECK_EQ_INT(g_Settings->difficulty, 3);
    M_Teardown();
}

TEST(a_cancel_goes_back_one_select_and_keeps_the_choice)
{
    M_Setup("cancel");
    M_OpenTitle();
    M_Press(m_Shoot);
    M_Run(30);
    M_Press(m_Down);
    M_Press(m_Shoot);
    M_Run(30);
    M_Press(m_Right);
    M_Press(m_Bomb);
    CHECK_EQ_INT(g_Session->run.character, 1);
    M_Run(30);
    M_Press(m_Bomb);
    M_Run(30);
    CHECK_EQ_INT(g_Settings->difficulty, 2);
    M_Run(10);
    M_ConfirmSelects();
    CHECK(M_PlayRequested());
    CHECK_EQ_INT(g_Session->run.difficulty, 2);
    CHECK_EQ_INT(g_Session->run.character, 1);
    M_Teardown();
}

TEST(the_cursor_skips_a_locked_extra_start)
{
    M_Setup("extra_locked");
    M_OpenTitle();
    M_Press(m_Down);
    M_Press(m_Shoot);
    CHECK(g_Session->run.in_practice);
    M_Teardown();
}

TEST(extra_starts_at_stage_seven_with_an_open_shot)
{
    M_Setup("extra");
    M_OpenTitle();
    Progress_MarkCleared(3, 0, false);
    M_Press(m_Down);
    M_ConfirmSelects();
    CHECK(M_PlayRequested());
    CHECK_EQ_INT(g_Session->run.difficulty, 4);
    CHECK_EQ_INT(g_Session->run.stage, 6);
    CHECK_EQ_INT(g_Session->run.character, 1);
    CHECK_EQ_INT(g_Session->run.shot_type, 1);
    CHECK_EQ_INT(g_Settings->difficulty, 4);
    M_Teardown();
}

static void M_OpenPhantasm(void)
{
    Progress_MarkCleared(4, 0, false);
    Progress_MarkCleared(4, 5, false);
}

TEST(phantasm_opens_with_sixty_cards_and_starts_at_stage_eight)
{
    M_Setup("phantasm");
    M_OpenTitle();
    M_OpenPhantasm();
    M_Press(m_Down);
    M_Press(m_Shoot);
    M_Run(30);
    M_Press(m_Down);
    M_Press(m_Shoot);
    M_Run(30);
    M_Press(m_Shoot);
    M_Run(30);
    M_Press(m_Shoot);
    CHECK(M_PlayRequested());
    CHECK_EQ_INT(g_Session->run.difficulty, 5);
    CHECK_EQ_INT(g_Session->run.stage, 7);
    CHECK_EQ_INT(g_Session->run.character, 2);
    CHECK_EQ_INT(g_Session->run.shot_type, 0);
    M_Teardown();
}

TEST(practice_lists_the_cleared_stages)
{
    M_Setup("practice");
    M_OpenTitle();
    // Shot 0 reaches stage 4 on Easy.
    const SESSION session = *g_Session;
    Session_SetShotIndex(0);
    Session_SetDifficulty(0);
    Session_SetStage(4);
    Progress_MarkStageReached();
    Session_Restore(&session);
    M_Press(m_Down);
    M_Press(m_Shoot);
    M_Run(30);
    M_Press(m_Up);
    M_Press(m_Shoot);
    M_Run(30);
    M_Press(m_Shoot);
    M_Run(30);
    M_Press(m_Shoot);
    M_Run(30);
    M_Press(m_Up);
    M_Press(m_Shoot);
    CHECK(M_PlayRequested());
    CHECK(g_Session->run.in_practice);
    CHECK_EQ_INT(g_Session->run.difficulty, 0);
    CHECK_EQ_INT(g_Session->run.stage, 2);
    M_Teardown();
}

TEST(a_whole_clear_opens_six_practice_stages)
{
    M_Setup("practice_all");
    M_OpenTitle();
    Progress_MarkCleared(0, 1, true);
    M_Press(m_Down);
    M_ConfirmSelects();
    M_Run(30);
    M_Press(m_Up);
    M_Press(m_Shoot);
    CHECK(M_PlayRequested());
    CHECK_EQ_INT(g_Session->run.stage, 5);
    M_Teardown();
}

static void M_SetNormalClears(void)
{
    Progress_MarkCleared(0, 1, true);
}

TEST(the_title_goes_back_to_the_practice_stage_after_a_practice)
{
    M_Setup("practice_back");
    M_SaveRecords(M_SetNormalClears);
    Session_SetPractice(true);
    Session_SetStage(4);
    M_Tick(m_NoInput);
    CHECK(!g_Session->run.in_practice);
    M_Run(4);
    CHECK(g_Session->run.in_practice);
    M_Run(30);
    M_Press(m_Shoot);
    CHECK(M_PlayRequested());
    CHECK_EQ_INT(g_Session->run.stage, 3);
    M_Teardown();
}

// Opens the replay menu from the title and waits for its list.
static void M_OpenReplays(void)
{
    M_OpenSaves();
    M_OpenTitle();
    M_PressTimes(m_Down, 2);
    M_Press(m_Shoot);
    M_Run(30);
    M_Run(10);
}

TEST(the_replay_menu_starts_a_stage_with_the_playback_choice)
{
    M_Setup("replay");
    M_WriteReplay("replay/th7_03.rpy", 3, 2, 1 << 2 | 1 << 4);
    M_OpenReplays();
    M_Press(m_Shoot);
    M_Press(m_Down);
    M_Press(m_Shoot);
    M_PressTimes(m_Down, 2);
    M_Press(m_Shoot);
    CHECK(M_PlayRequested());
    CHECK(g_Session->run.in_replay);
    CHECK_EQ_INT(g_ReplayPlayback->speed, REPLAY_SPEED_FAST);
    CHECK_EQ_INT(g_Session->run.stage, 3);
    CHECK_EQ_INT(g_Session->run.difficulty, 2);
    CHECK_EQ_INT(g_Session->run.character, 1);
    CHECK_EQ_INT(g_Session->run.shot_type, 1);
    CHECK_EQ_INT(g_Session->run.shot_index, 3);
    CHECK(
        strstr(fake_Gameplay.start.replay_path, "replay/th7_03.rpy")
        != nullptr);
    M_Teardown();
}

TEST(replay_stage_slowdown_keeps_the_original_indeterminate_text)
{
    for (int32_t indeterminate = 0; indeterminate <= 1; indeterminate++) {
        M_Setup(indeterminate ? "slowdown_nan" : "slowdown_finite");
        const float slowdown = indeterminate ? copysignf(NAN, -1.0f) : 0.0f;
        size_t size;
        uint8_t *const bytes = M_Replay(3, 2, 1 << 2, slowdown, &size);
        Th07Data_WriteFile(m_Directory, "replay/th7_01.rpy", bytes, size);
        Mem_Free(bytes);
        M_OpenReplays();
        M_Press(m_Shoot);
        M_Run(40);
        Ascii_Reset();
        Gfx_BeginTick((GFX_COLOR) {});
        Chain_RunDraw();
        Gfx_EndTick();
        int32_t found = 0;
        for (int32_t i = 0; i < g_AsciiText->string_count; i++) {
            const ASCII_STRING *const string = &g_AsciiText->strings[i];
            if (strchr(string->text, '%') != nullptr) {
                CHECK_EQ_STR(
                    string->text,
                    indeterminate ? "       -nan%" : "       0.000%");
                found++;
            }
        }
        CHECK_EQ_INT(found, 1);
        M_Teardown();
    }
}

TEST(the_replay_menu_starts_at_the_first_stage_and_skips_missing_ones)
{
    M_Setup("replay_stage");
    M_WriteReplay("replay/th7_01.rpy", 0, 0, 1 << 3 | 1 << 6);
    M_OpenReplays();
    M_Press(m_Shoot);
    M_Press(m_Shoot);
    M_Press(m_Shoot);
    CHECK_EQ_INT(g_Session->run.stage, 2);
    CHECK_EQ_INT(g_ReplayPlayback->speed, REPLAY_SPEED_NORMAL);
    M_Teardown();
    M_Setup("replay_stage_up");
    M_WriteReplay("replay/th7_01.rpy", 0, 0, 1 << 3 | 1 << 6);
    M_OpenReplays();
    M_Press(m_Shoot);
    M_Press(m_Up);
    M_Press(m_Shoot);
    M_Press(m_Up);
    M_Press(m_Shoot);
    CHECK_EQ_INT(g_Session->run.stage, 5);
    CHECK_EQ_INT(g_ReplayPlayback->speed, REPLAY_SPEED_FAST);
    M_Teardown();
}

TEST(a_phantasm_replay_starts_at_stage_eight)
{
    M_Setup("replay_phantasm");
    M_WriteReplay("replay/th7_01.rpy", 4, 5, 1 << 7);
    M_OpenReplays();
    M_PressTimes(m_Shoot, 3);
    CHECK_EQ_INT(g_Session->run.stage, 7);
    CHECK_EQ_INT(g_Session->run.difficulty, 5);
    M_Teardown();
}

TEST(the_replay_menu_pages_by_fifteen)
{
    M_Setup("replay_pages");
    for (int32_t i = 1; i <= 17; i++) {
        char name[32];
        snprintf(name, sizeof(name), "replay/th7_ud%04d.rpy", i);
        M_WriteReplay(name, (uint8_t)(i % 6), 1, 1 << 1);
    }
    M_WriteReplay("replay/th7_02.rpy", 0, 1, 1 << 1);
    M_OpenReplays();
    M_Press(m_Right);
    M_PressTimes(m_Shoot, 3);
    CHECK(strstr(fake_Gameplay.start.replay_path, "th7_ud0015") != nullptr);
    M_Teardown();
    M_Setup("replay_pages_left");
    for (int32_t i = 1; i <= 17; i++) {
        char name[32];
        snprintf(name, sizeof(name), "replay/th7_ud%04d.rpy", i);
        M_WriteReplay(name, (uint8_t)(i % 6), 1, 1 << 1);
    }
    M_OpenReplays();
    M_Press(m_Left);
    M_PressTimes(m_Shoot, 3);
    CHECK(strstr(fake_Gameplay.start.replay_path, "th7_ud0003") != nullptr);
    M_Teardown();
}

TEST(the_replay_menu_waits_ten_calcs_and_cancels_back)
{
    M_Setup("replay_cancel");
    M_WriteReplay("replay/th7_01.rpy", 0, 0, 1 << 1);
    M_OpenSaves();
    M_OpenTitle();
    M_PressTimes(m_Down, 2);
    M_Press(m_Shoot);
    M_Run(30);
    M_Run(8);
    M_PressTimes(m_Shoot, 3);
    CHECK(M_TitleAdded());
    M_Press(m_Bomb);
    M_Press(m_Bomb);
    M_Press(m_Bomb);
    M_Run(40);
    M_Press(m_Shoot);
    M_Run(40);
    M_PressTimes(m_Shoot, 3);
    CHECK(M_PlayRequested());
    M_Teardown();
}

TEST(a_replay_menu_after_a_replay_opens_at_once)
{
    M_Setup("replay_back");
    M_WriteReplay("replay/th7_01.rpy", 0, 0, 1 << 1);
    M_OpenSaves();
    Session_SetReplay(true);
    Session_SetCharacter(2);
    Session_SetShotIndex(5);
    M_Tick(m_NoInput);
    CHECK(!g_Session->run.in_replay);
    CHECK_EQ_INT(g_Session->run.character, 0);
    CHECK_EQ_INT(g_Session->run.shot_index, 0);
    M_Run(40);
    M_PressTimes(m_Shoot, 3);
    CHECK(M_PlayRequested());
    M_Teardown();
}

// Opens the options from the title, ready for input.
static void M_OpenOptions(void)
{
    M_OpenTitle();
    M_PressTimes(m_Up, 2);
    M_Press(m_Shoot);
    M_Run(30);
    M_Run(4);
}

TEST(the_options_change_the_settings_and_the_window_mode)
{
    M_Setup("options");
    M_OpenOptions();
    M_Press(m_Right);
    CHECK_EQ_INT(g_Settings->lives, 3);
    M_Press(m_Down);
    M_Press(m_Left);
    CHECK_EQ_INT(g_Settings->color, SETTINGS_COLOR_16);
    M_Press(m_Down);
    M_Tick(m_Left);
    CHECK_EQ_INT(g_SoundEvents->music, SOUND_MUSIC_PLAY);
    CHECK_EQ_INT(g_Settings->music, 0);
    M_Tick(m_NoInput);
    M_Press(m_Down);
    M_Press(m_Right);
    CHECK(!g_Settings->sound);
    M_Press(m_Down);
    M_Press(m_Right);
    CHECK_EQ_INT(g_FakeHost.request_count, 0);
    M_Press(m_Down);
    M_Press(m_Left);
    CHECK(g_Settings->slowdown);
    M_Press(m_Bomb);
    M_Press(m_Bomb);
    CHECK_EQ_INT(g_FakeHost.request_count, 1);
    CHECK_EQ_INT(g_FakeHost.requests[0].kind, 'f');
    CHECK_EQ_INT(g_FakeHost.requests[0].action, 1);
    M_Run(10);
    M_Press(m_Shoot);
    M_Run(30);
    M_Run(4);
    M_PressTimes(m_Down, 6);
    M_Press(m_Shoot);
    CHECK_EQ_INT(g_Settings->lives, 2);
    CHECK_EQ_INT(g_Settings->music, SETTINGS_MUSIC_WAVE);
    CHECK(g_Settings->sound);
    CHECK(!g_Settings->slowdown);
    CHECK_EQ_INT(g_Settings->color, SETTINGS_COLOR_16);
    M_Teardown();
}

TEST(the_options_close_after_an_idle_minute)
{
    M_Setup("options_idle");
    M_OpenOptions();
    M_Run(3600 - 6);
    CHECK_EQ_INT(g_SoundEvents->queue[0], -1);
    M_Run(1);
    CHECK_EQ_INT(g_SoundEvents->queue[0], SOUND_EFFECT_CANCEL);
    M_Teardown();
}

static INPUT_BINDING M_Binding(const char *const name)
{
    INPUT_BINDING binding;
    CHECK(Input_BindingFromName(name, &binding));
    return binding;
}

static void M_Bind(const BUTTONS_ACTION action, const char *const name)
{
    g_FakeHost.bindings[0][action][g_FakeHost.binding_counts[0][action]++] =
        M_Binding(name);
}

static void M_OpenKeyConfig(void)
{
    M_Bind(BUTTONS_ACTION_shoot, "south");
    M_Bind(BUTTONS_ACTION_focus, "west");
    M_Bind(BUTTONS_ACTION_bomb, "east");
    M_OpenOptions();
    M_PressTimes(m_Down, 7);
    M_Press(m_Shoot);
}

TEST(the_key_config_swaps_a_pressed_button_with_its_row)
{
    M_Setup("keys");
    M_OpenKeyConfig();
    g_FakeHost.pad_pending = true;
    g_FakeHost.pad_press = M_Binding("west");
    M_Tick(m_NoInput);
    CHECK_EQ_INT(g_SoundEvents->queue[0], SOUND_EFFECT_OK);
    M_PressTimes(m_Up, 1);
    M_Press(m_Shoot);
    CHECK_EQ_INT(g_FakeHost.request_count, 4);
    CHECK_EQ_INT(g_FakeHost.requests[0].kind, 'u');
    CHECK_EQ_INT(g_FakeHost.requests[0].action, BUTTONS_ACTION_shoot);
    CHECK_EQ_INT(g_FakeHost.requests[1].kind, 'b');
    CHECK_EQ_INT(g_FakeHost.requests[1].action, BUTTONS_ACTION_shoot);
    CHECK(
        g_FakeHost.requests[1].binding.codes[0] == M_Binding("west").codes[0]);
    CHECK_EQ_INT(g_FakeHost.requests[3].kind, 'b');
    CHECK_EQ_INT(g_FakeHost.requests[3].action, BUTTONS_ACTION_focus);
    CHECK(
        g_FakeHost.requests[3].binding.codes[0] == M_Binding("south").codes[0]);
    M_Teardown();
}

TEST(a_joystick_button_swaps_with_the_row_of_its_number)
{
    // joy_button_2 shows as 2, the number of the default west.
    M_Setup("keys_joystick");
    M_OpenKeyConfig();
    g_FakeHost.pad_pending = true;
    g_FakeHost.pad_press = M_Binding("joy_button_2");
    M_Tick(m_NoInput);
    CHECK_EQ_INT(g_SoundEvents->queue[0], SOUND_EFFECT_OK);
    M_PressTimes(m_Up, 1);
    M_Press(m_Shoot);
    CHECK_EQ_INT(g_FakeHost.request_count, 4);
    CHECK_EQ_INT(g_FakeHost.requests[1].action, BUTTONS_ACTION_shoot);
    CHECK(
        g_FakeHost.requests[1].binding.codes[0]
        == M_Binding("joy_button_2").codes[0]);
    CHECK_EQ_INT(g_FakeHost.requests[3].action, BUTTONS_ACTION_focus);
    CHECK(
        g_FakeHost.requests[3].binding.codes[0] == M_Binding("south").codes[0]);
    M_Teardown();
}

TEST(the_key_config_toggles_shoot_focus_and_restores_defaults)
{
    M_Setup("keys_focus");
    M_OpenKeyConfig();
    M_PressTimes(m_Down, 9);
    M_Press(m_Right);
    CHECK(!g_Settings->shoot_focuses);
    M_Press((BUTTONS_SAMPLE) { .left = true, .right = true });
    CHECK(!g_Settings->shoot_focuses);
    M_Press(m_Left);
    CHECK(g_Settings->shoot_focuses);
    M_Press(m_Left);
    M_Press(m_Down);
    M_Press(m_Shoot);
    CHECK(g_Settings->shoot_focuses);
    M_Press(m_Down);
    M_Press(m_Shoot);
    CHECK_EQ_INT(g_FakeHost.requests[0].kind, 'r');
    M_Teardown();
}

TEST(the_demo_starts_after_nine_hundred_idle_calcs_and_cycles)
{
    M_Setup("demo");
    M_KeepDemo(0, 2, 3, 1 << 4);
    M_KeepDemo(1, 1, 0, 1 << 1);
    M_KeepDemo(2, 5, 4, 1 << 7);
    const int32_t stages[] = { 3, 0, 6, 3 };
    const int32_t fades[] = { 8100, 7020, 4620 };
    for (int32_t round = 0; round < 4; round++) {
        M_Run(M_IDLE_TEST_FRAMES);
        CHECK(M_TitleAdded());
        M_Tick(m_NoInput);
        CHECK(M_PlayRequested());
        CHECK(g_Session->run.in_demo);
        CHECK(g_Session->run.in_replay);
        CHECK_EQ_INT(g_Session->run.stage, stages[round]);
        CHECK_EQ_STR(
            fake_Gameplay.start.replay_path, Title_GetDemoPath(round % 3));
        CHECK_EQ_INT(fake_Gameplay.start.demo_fade_frame, fades[round % 3]);
        M_Tick(m_NoInput);
        SceneTest_SwitchTo(&g_SceneFlow, SCENE_TITLE);
    }
    CHECK_EQ_INT(g_Session->run.difficulty, 3);
    CHECK_EQ_INT(g_Session->run.shot_index, 2);
    M_Teardown();
}

TEST(input_holds_the_demo_off_and_a_missing_demo_waits_again)
{
    M_Setup("demo_missing");
    M_Run(800);
    M_Press(m_Down);
    M_Run(M_IDLE_TEST_FRAMES);
    CHECK(M_TitleAdded());
    M_Run(1);
    CHECK(M_TitleAdded());
    CHECK_EQ_STR(fake_Gameplay.start.replay_path, "");
    M_KeepDemo(1, 0, 0, 1 << 1);
    M_Run(M_IDLE_TEST_FRAMES - 1);
    CHECK(M_TitleAdded());
    M_Run(1);
    CHECK(M_PlayRequested());
    CHECK_EQ_STR(fake_Gameplay.start.replay_path, Title_GetDemoPath(1));
    M_Teardown();
}

TEST(the_phantasm_splash_shows_once_for_nine_hundred_calcs)
{
    M_Setup("splash");
    M_LeaveTitleWithPhantasmClosed();
    M_SaveRecords(M_OpenPhantasm);
    SceneTest_SwitchTo(&g_SceneFlow, SCENE_TITLE);
    M_Run(899);
    CHECK(Title_IsSplashing());
    CHECK_EQ_INT(g_SoundEvents->music, SOUND_MUSIC_KEEP);
    M_Tick(m_NoInput);
    CHECK(!Title_IsSplashing());
    CHECK_EQ_INT(g_SoundEvents->music, SOUND_MUSIC_PLAY);
    M_Teardown();
    M_Setup("splash_open");
    M_SaveRecords(M_OpenPhantasm);
    M_Tick(m_NoInput);
    CHECK(!Title_IsSplashing());
    CHECK_EQ_INT(g_SoundEvents->music, SOUND_MUSIC_PLAY);
    M_Teardown();
}

TEST(a_held_key_cuts_the_splash_short_at_the_120th_calc)
{
    M_Setup("splash_skip");
    M_LeaveTitleWithPhantasmClosed();
    M_SaveRecords(M_OpenPhantasm);
    SceneTest_SwitchTo(&g_SceneFlow, SCENE_TITLE);
    for (int32_t i = 0; i < 120; i++) {
        M_Tick(m_Bomb);
    }
    CHECK_EQ_INT(g_SoundEvents->queue[0], -1);
    M_Tick(m_Bomb);
    CHECK_EQ_INT(g_SoundEvents->queue[0], SOUND_EFFECT_OK);
    M_Run(58);
    CHECK_EQ_INT(g_SoundEvents->music, SOUND_MUSIC_KEEP);
    M_Tick(m_NoInput);
    CHECK_EQ_INT(g_SoundEvents->music, SOUND_MUSIC_PLAY);
    M_Teardown();
}

TEST(the_title_music_keeps_playing_back_from_the_scores)
{
    M_Setup("scores");
    M_Tick(m_NoInput);
    CHECK_EQ_INT(g_SoundEvents->music, SOUND_MUSIC_PLAY);
    CHECK_EQ_STR(g_SoundEvents->music_path, "bgm/th07_01.wav");
    M_Run(9);
    M_PressTimes(m_Down, 3);
    M_Press(m_Shoot);
    M_Tick(m_NoInput);
    CHECK_EQ_INT(SceneTest_Bottom(), SCENE_SCORE_BROWSE);
    M_Run(21);
    M_Press(m_Bomb);
    M_Press(m_Bomb);
    for (int32_t i = 0; i < 100 && SceneTest_Bottom() != SCENE_TITLE; i++) {
        M_Tick(m_NoInput);
    }
    CHECK_EQ_INT(SceneTest_Bottom(), SCENE_TITLE);
    CHECK_EQ_INT(g_SoundEvents->music, SOUND_MUSIC_KEEP);
    CHECK(M_TitleAdded());
    CHECK_EQ_INT(M_FadeCount(), 1);
    M_Teardown();
}

TEST(quit_leaves_sixty_calcs_after_the_choice)
{
    M_Setup("quit");
    M_OpenTitle();
    M_Press(m_Bomb);
    M_Tick(m_Shoot);
    M_Run(59);
    CHECK(M_TitleAdded());
    M_Run(1);
    CHECK(!M_TitleAdded());
    CHECK_EQ_INT(Chain_RunCalc(), CHAIN_RUN_QUIT);
    M_Teardown();
}

TEST(options_render_the_translated_help)
{
    M_Setup("translated_option_help");
    TestEngineFile_Load(
        EngineConfig_Load,
        "{text_layout: {"
        "  byte_grid_advance: false, measure_at_sprite_scale: false,"
        "}}");
    TestStrings_Load("[strings]\nHELP_OPTION_QUIT =\n");
    TestFonts_UseBuiltin();
    CHECK(Result_Log(Anm_InitText(nullptr), LOG_LEVEL_ERROR));
    M_OpenOptions();
    const IMAGE *const image = GfxRecorder_TextureImage(Anm_GetTexture(0x20));
    CHECK(image != nullptr);
    for (int32_t i = 0; i < image->width * image->height; i++) {
        CHECK_EQ_INT(image->pixels[(size_t)i * 4 + 3], 0);
    }
    M_Teardown();
    Anm_ShutdownText();
    TestStrings_Load(nullptr);
    EngineConfig_Free();
}

// The title remains registered beneath Options throughout a live change.
static const CHAIN_ELEM *M_TitleCalc(void)
{
    for (const CHAIN_ELEM *elem = ChainProbe_GetCalc()->next; elem != nullptr;
         elem = elem->next) {
        if (elem->priority == 3) {
            return elem;
        }
    }
    return nullptr;
}

static void M_LivePress(const BUTTONS_SAMPLE input)
{
    CHECK_EQ_INT(M_Tick(input), CHAIN_RUN_CONTINUE);
    CHECK_EQ_INT(M_Tick(m_NoInput), CHAIN_RUN_CONTINUE);
}

TEST(window_options_keep_the_title_and_game_state_alive)
{
    for (int32_t fullscreen = 0; fullscreen <= 1; fullscreen++) {
        M_Setup(fullscreen ? "window_live_fullscreen" : "window_live_windowed");
        g_FakeHost.fullscreen = fullscreen != 0;
        M_OpenOptions();
        Session_AddScore(12345);
        Progress_MarkCleared(1, 2, false);
        const SESSION session = *g_Session;
        const PROGRESS progress = *g_Progress;
        const CHAIN_ELEM *const title = M_TitleCalc();
        CHECK(title != nullptr);
        for (int32_t row = 0; row < 4; row++) {
            M_LivePress(m_Down);
        }
        M_LivePress(m_Right);
        CHECK_EQ_INT(g_FakeHost.request_count, 0);
        CHECK(M_TitleCalc() == title);
        const SETTINGS chosen_settings = *g_Settings;
        // Cancel first selects Quit, then closes Options through its own edge.
        M_LivePress(m_Bomb);
        M_LivePress(m_Bomb);
        for (int32_t i = 0; i < 40; i++) {
            CHECK_EQ_INT(M_Tick(m_NoInput), CHAIN_RUN_CONTINUE);
        }
        CHECK_EQ_INT(SceneTest_Top(), SCENE_TITLE);
        CHECK(M_TitleCalc() == title);
        CHECK_EQ_INT(g_FakeHost.request_count, 1);
        CHECK_EQ_INT(g_FakeHost.requests[0].kind, 'f');
        CHECK_EQ_INT(g_FakeHost.requests[0].action, fullscreen == 0);
        CHECK(
            memcmp(g_Settings, &chosen_settings, sizeof(chosen_settings)) == 0);
        CHECK(memcmp(g_Session, &session, sizeof(session)) == 0);
        CHECK(memcmp(g_Progress, &progress, sizeof(progress)) == 0);
        M_Teardown();
    }
}

TEST(color_options_keep_the_title_and_game_state_alive)
{
    for (int32_t fullscreen = 0; fullscreen <= 1; fullscreen++) {
        M_Setup(fullscreen ? "color_live_fullscreen" : "color_live_windowed");
        g_FakeHost.fullscreen = fullscreen != 0;
        M_OpenOptions();
        Session_AddScore(12345);
        Progress_MarkCleared(1, 2, false);
        const SESSION session = *g_Session;
        const PROGRESS progress = *g_Progress;
        const CHAIN_ELEM *const title = M_TitleCalc();
        CHECK(title != nullptr);
        M_LivePress(m_Down);
        M_LivePress(m_Right);
        CHECK_EQ_INT(g_Settings->color, SETTINGS_COLOR_16);
        CHECK_EQ_INT(g_FakeHost.request_count, 0);
        CHECK(M_TitleCalc() == title);
        const SETTINGS chosen_settings = *g_Settings;
        // Cancel first selects Quit, then closes Options through its own edge.
        M_LivePress(m_Bomb);
        M_LivePress(m_Bomb);
        for (int32_t i = 0; i < 40; i++) {
            CHECK_EQ_INT(M_Tick(m_NoInput), CHAIN_RUN_CONTINUE);
        }
        CHECK_EQ_INT(SceneTest_Top(), SCENE_TITLE);
        CHECK(M_TitleCalc() == title);
        CHECK_EQ_INT(g_FakeHost.request_count, 0);
        CHECK_EQ_INT(g_Settings->color, SETTINGS_COLOR_16);
        CHECK(
            memcmp(g_Settings, &chosen_settings, sizeof(chosen_settings)) == 0);
        CHECK(memcmp(g_Session, &session, sizeof(session)) == 0);
        CHECK(memcmp(g_Progress, &progress, sizeof(progress)) == 0);
        M_Teardown();
    }
}

TEST(defaults_options_keep_the_title_and_game_state_alive)
{
    for (int32_t fullscreen = 0; fullscreen <= 1; fullscreen++) {
        M_Setup(
            fullscreen ? "defaults_live_fullscreen" : "defaults_live_windowed");
        g_FakeHost.fullscreen = fullscreen != 0;
        SETTINGS settings = *g_Settings;
        settings.color = SETTINGS_COLOR_16;
        settings.lives = 1;
        settings.music = SETTINGS_MUSIC_OFF;
        settings.sound = false;
        Settings_Set(&settings);
        M_OpenOptions();
        Session_AddScore(12345);
        Progress_MarkCleared(1, 2, false);
        const SESSION session = *g_Session;
        const PROGRESS progress = *g_Progress;
        const CHAIN_ELEM *const title = M_TitleCalc();
        CHECK(title != nullptr);
        for (int32_t row = 0; row < 4; row++) {
            M_LivePress(m_Down);
        }
        M_LivePress(m_Right);
        for (int32_t row = 4; row < 6; row++) {
            M_LivePress(m_Down);
        }
        M_LivePress(m_Shoot);
        CHECK_EQ_INT(g_Settings->lives, 2);
        CHECK_EQ_INT(g_Settings->music, SETTINGS_MUSIC_WAVE);
        CHECK(g_Settings->sound);
        CHECK_EQ_INT(g_FakeHost.request_count, 0);
        CHECK(M_TitleCalc() == title);
        const SETTINGS chosen_settings = *g_Settings;
        // Cancel first selects Quit, then closes Options through its own edge.
        M_LivePress(m_Bomb);
        M_LivePress(m_Bomb);
        for (int32_t i = 0; i < 40; i++) {
            CHECK_EQ_INT(M_Tick(m_NoInput), CHAIN_RUN_CONTINUE);
        }
        CHECK_EQ_INT(SceneTest_Top(), SCENE_TITLE);
        CHECK(M_TitleCalc() == title);
        CHECK_EQ_INT(g_FakeHost.request_count, 1);
        CHECK_EQ_INT(g_FakeHost.requests[0].kind, 'f');
        CHECK_EQ_INT(g_FakeHost.requests[0].action, fullscreen == 0);
        CHECK_EQ_INT(g_Settings->color, SETTINGS_COLOR_16);
        CHECK(
            memcmp(g_Settings, &chosen_settings, sizeof(chosen_settings)) == 0);
        CHECK(memcmp(g_Session, &session, sizeof(session)) == 0);
        CHECK(memcmp(g_Progress, &progress, sizeof(progress)) == 0);
        M_Teardown();
    }
}
