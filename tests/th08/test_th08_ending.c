#include "tests/gfx_recorder.h"
#include "tests/host_fake.h"
#include "tests/patch_builder.h"
#include "tests/scene_test.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th08/th08_anm_builder.h"
#include "tests/th08/th08_data.h"
#include "th08/anm.h"
#include "th08/ascii.h"
#include "th08/buttons.h"
#include "th08/data.h"
#include "th08/game_time.h"
#include "th08/menu.h"
#include "th08/progress.h"
#include "th08/replay.h"
#include "th08/saves.h"
#include "th08/scene.h"
#include "th08/scenes/ending.h"
#include "th08/scenes/scores.h"
#include "th08/session.h"
#include "th08/settings.h"
#include "th08/sound.h"

#include "core/base/memory.h"
#include "core/host.h"
#include "core/host/null.h"
#include "core/image.h"
#include "core/io/file.h"
#include "core/io/reader.h"
#include "core/io/writer.h"
#include "core/patch.h"
#include "core/vfs.h"
#include "stg/chain.h"
#include "stg/replay_files.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define M_TEXT_SCRIPTS 0x21
#define M_ANM_SPRITES 0x21

static const TH08_DATA_FILE m_Version = { "th08_0100d.ver", "0100d" };
static const BUTTONS_SAMPLE m_NoInput;
static const BUTTONS_SAMPLE m_Shoot = { .shoot = true };
static const BUTTONS_SAMPLE m_Skip = { .skip = true };
static char *m_Directory;
static char m_Music[64];
static float m_Fade;

static ENDING_SCRIPT M_Script(const char *const text, const size_t size)
{
    ENDING_SCRIPT script;
    Ending_LoadScript(text, size, &script);
    return script;
}

TEST(a_text_line_converts_from_cp932_as_a_whole)
{
    const char text[] = "\x89\x69\x96\xe9\r\n"; // 永夜
    ENDING_SCRIPT script = M_Script(text, sizeof(text) - 1);
    CHECK_EQ_STR(Ending_GetScriptLine(&script, 0), "永夜");
    Ending_FreeScript(&script);
}

TEST(a_command_line_has_no_text)
{
    const char text[] = "@c255\0\r\nAB\r\n";
    ENDING_SCRIPT script = M_Script(text, sizeof(text) - 1);
    CHECK(Ending_GetScriptLine(&script, 0) == nullptr);
    CHECK_EQ_STR(Ending_GetScriptLine(&script, 8), "AB");
    Ending_FreeScript(&script);
}

TEST(a_line_cut_by_the_end_of_the_data_still_converts)
{
    const char text[] = "AB";
    ENDING_SCRIPT script = M_Script(text, sizeof(text) - 1);
    CHECK_EQ_STR(Ending_GetScriptLine(&script, 0), "AB");
    Ending_FreeScript(&script);
}

static void M_WriteScript(
    const char *const name, const char *const text, const size_t size)
{
    Th08Data_WriteFile(m_Directory, name, text, size);
}

#define M_SCRIPT(name_, text_) M_WriteScript(name_, text_, sizeof(text_) - 1)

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

// Writes name with count scripts, each of which waits, after it shows
// sprite 0 when shows holds.
static void M_WriteAnm(
    const char *const name, const int32_t count, const bool shows)
{
    static ANM_BUILDER builder;
    AnmBuilder_Init(&builder);
    ANM_BUILDER_ANM *const anm = AnmBuilder_Add(&builder, 32, 16, "@");
    for (int32_t i = 0; i < M_ANM_SPRITES; i++) {
        AnmBuilder_AddSprite(anm, i, 0.0f, 0.0f, 16.0f, 16.0f);
    }
    const uint32_t sprite = 0;
    for (int32_t i = 0; i < count; i++) {
        const int32_t s = AnmBuilder_BeginScript(anm, i);
        if (shows) {
            AnmBuilder_Instr(anm, s, 3, 0, 0, &sprite, 1);
        }
        AnmBuilder_Instr(anm, s, 20, 10000, 0, nullptr, 0);
        AnmBuilder_End(anm, s);
    }
    AnmBuilder_WriteFile(&builder, m_Directory, name);
}

// Writes each ending as a script that plays music named after it and
// ends.
static void M_WriteEndings(void)
{
    const char *const *const tables[] = {
        g_EndingBadPaths,
        g_EndingFinalAPaths,
        g_EndingFinalBPaths,
    };
    for (size_t t = 0; t < 3; t++) {
        for (int32_t i = 0; i < SHOT_TYPE_COUNT; i++) {
            const char *const name = tables[t][i];
            char text[64] = {};
            const int length =
                snprintf(text, sizeof(text), "@m%s\r\n@z\r\n", name);
            text[2 + strlen(name)] = '\0';
            M_WriteScript(name, text, (size_t)length);
        }
    }
}

// Writes the ending's files and those of the score entry it goes to.
static void M_WriteData(const char *const case_name)
{
    m_Directory = TestDir_Prepare(case_name);
    Th08Data_WriteArchive(m_Directory, &m_Version, 1);
    Th08Data_WriteMusic(m_Directory, nullptr, 0);
    M_MakeDir("result");
    M_MakeDir("replay");
    M_WriteImage("result/result.jpg");
    M_WriteAnm("staff01.anm", 2, true);
    M_WriteAnm("title01.anm", 1, true);
    M_WriteAnm("result00.anm", 1, true);
    M_WriteAnm("resulttext.anm", 0x10, true);
    M_WriteAnm("text.anm", M_TEXT_SCRIPTS, false);
    M_WriteEndings();
}

// Sets the run that reaches the ending: character on difficulty 1,
// cleared at stage when cleared holds, with continues continues.
static void M_SetRun(
    const int32_t character, const bool cleared, const int32_t stage,
    const int32_t continues)
{
    Session_Reset();
    Session_SetCharacter((uint8_t)character);
    Session_SetDifficulty(1);
    Session_SetStage(stage);
    if (cleared) {
        Session_MarkCleared();
    }
    SESSION session = *g_Session;
    session.stats.continues_used = (uint8_t)continues;
    Session_Restore(&session);
}

static void M_Setup(const char *const case_name)
{
    M_WriteData(case_name);
    CHECK(Result_Log(Th08Data_Mount(m_Directory), LOG_LEVEL_ERROR));
    GfxRecorder_Start();
    GameTime_Resume();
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
    m_Music[0] = '\0';
    m_Fade = 0.0f;
    M_SetRun(SHOT_TYPE_BARRIER_TEAM, true, STAGE_6A, 0);
    Anm_Init(&g_HeapAllocator);
    Chain_Init();
    CHECK(Result_Log(Anm_Load(0, "text.anm", 0x700), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Scene_Register(), LOG_LEVEL_ERROR));
    SceneTest_StartAt(&g_SceneFlow, SCENE_NONE);
}

// Ends the scenes, as a quit does, and starts the chain again.
static void M_Restart(void)
{
    Chain_Shutdown();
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
    if (g_SoundEvents->music == SOUND_MUSIC_PLAY) {
        memcpy(m_Music, g_SoundEvents->music_path, sizeof(m_Music) - 1);
    }
    if (g_SoundEvents->fade == SOUND_FADE_OUT) {
        m_Fade = g_SoundEvents->fade_seconds;
    }
}

// Begins the ending in a tick that also runs its first calc.
static void M_BeginEnding(void)
{
    SceneTest_StartAt(&g_SceneFlow, SCENE_ENDING);
    M_Tick(m_NoInput);
    CHECK_EQ_INT(SceneTest_Bottom(), SCENE_ENDING);
}

// Returns the number of ticks with input until the score entry runs after
// the ending.
static int32_t M_TicksToEnd(const BUTTONS_SAMPLE input, const int32_t limit)
{
    for (int32_t i = 1; i <= limit; i++) {
        M_Tick(input);
        if (SceneTest_Bottom() == SCENE_SCORE_ENTRY) {
            return i;
        }
    }
    return -1;
}

static void M_CheckScript(
    const int32_t character, const bool cleared, const int32_t stage,
    const char *const music)
{
    M_Setup("pick");
    M_SetRun(character, cleared, stage, 0);
    M_BeginEnding();
    CHECK_EQ_INT(M_TicksToEnd(m_NoInput, 5), 1);
    CHECK_EQ_STR(m_Music, music);
    M_Teardown();
}

TEST(the_character_and_the_final_pick_the_ending)
{
    M_CheckScript(SHOT_TYPE_BARRIER_TEAM, true, STAGE_6A, "end00b.wav");
    M_CheckScript(SHOT_TYPE_MAGIC_TEAM, true, STAGE_6B, "end01c.wav");
    M_CheckScript(SHOT_TYPE_SCARLET_TEAM, false, STAGE_6A, "end02a.wav");
    M_CheckScript(SHOT_TYPE_GHOST_TEAM, true, STAGE_6A, "end03b.wav");
    M_CheckScript(SHOT_TYPE_YUKARI, true, STAGE_6B, "end00c.wav");
    M_CheckScript(SHOT_TYPE_ALICE, false, STAGE_5, "end01a.wav");
    M_CheckScript(SHOT_TYPE_SAKUYA, true, STAGE_6A, "end02b.wav");
    M_CheckScript(SHOT_TYPE_YUYUKO, true, STAGE_6B, "end03c.wav");
}

TEST(a_clear_records_its_final_with_and_without_continues)
{
    M_Setup("clear");
    M_SCRIPT(
        "end01c.end",
        "@w10\0"
        "0\0\r\n@z\r\n");
    M_SetRun(SHOT_TYPE_MARISA, true, STAGE_6B, 0);
    M_BeginEnding();
    CHECK(g_AsciiText->hide_frame_rate);
    const CLEARS *const clears = &g_Progress->clears[SHOT_TYPE_MARISA];
    CHECK_EQ_INT(clears->no_continues[1], CLEAR_FINAL_B);
    CHECK_EQ_INT(clears->with_continues[1], CLEAR_FINAL_B);
    CHECK_EQ_INT(g_Progress->play_stats.counts[1].clears, 1);
    M_Restart();
    CHECK(!g_AsciiText->hide_frame_rate);
    M_SetRun(SHOT_TYPE_MARISA, true, STAGE_6A, 2);
    M_BeginEnding();
    CHECK_EQ_INT(clears->no_continues[1], CLEAR_FINAL_B);
    CHECK_EQ_INT(clears->with_continues[1], CLEAR_FINAL_B | CLEAR_FINAL_A);
    CHECK_EQ_INT(g_Progress->play_stats.counts[1].clears, 2);
    M_Teardown();
}

TEST(a_bad_ending_records_no_clear)
{
    M_Setup("bad");
    M_SetRun(SHOT_TYPE_REIMU, false, STAGE_6A, 1);
    M_BeginEnding();
    const CLEARS *const clears = &g_Progress->clears[SHOT_TYPE_REIMU];
    CHECK_EQ_INT(clears->no_continues[1], 0);
    CHECK_EQ_INT(clears->with_continues[1], 0);
    CHECK_EQ_INT(g_Progress->play_stats.counts[1].clears, 0);
    M_Teardown();
}

static void M_Run(const char *const text, const size_t size)
{
    M_WriteScript("end00b.end", text, size);
}

#define M_RUN(text_) M_Run(text_, sizeof(text_) - 1)

TEST(a_line_wait_ends_early_with_skip_after_the_same_clear)
{
    M_Setup("wait");
    M_RUN(
        "@w10\0"
        "0\0\r\n@z\r\n");
    M_BeginEnding();
    CHECK_EQ_INT(M_TicksToEnd(m_Skip, 20), 12);
    M_Restart();
    M_SetRun(SHOT_TYPE_BARRIER_TEAM, true, STAGE_6A, 0);
    M_BeginEnding();
    CHECK_EQ_INT(M_TicksToEnd(m_Skip, 20), 2);
    M_Teardown();
}

TEST(skip_runs_up_to_nine_times_a_calc)
{
    M_Setup("nine");
    M_RUN(
        "@w10\0"
        "0\0\r\n@z\r\n");
    M_BeginEnding();
    M_Restart();
    M_SetRun(SHOT_TYPE_BARRIER_TEAM, true, STAGE_6A, 0);
    M_RUN(
        "@w1\0"
        "1\0\r\n@w1\0"
        "1\0\r\n@w1\0"
        "1\0\r\n@w1\0"
        "1\0\r\n@w1\0"
        "1\0\r\n@w1\0"
        "1\0\r\n@w1\0"
        "1\0\r\n@w1\0"
        "1\0\r\n@w1\0"
        "1\0\r\n@w1\0"
        "1\0\r\n@z\r\n");
    M_BeginEnding();
    CHECK_EQ_INT(M_TicksToEnd(m_Skip, 20), 4);
    M_Teardown();
}

TEST(a_loaded_script_skips_after_any_shot_cleared_final_a)
{
    M_Setup("load");
    M_RUN(
        "@w10\0"
        "0\0\r\n@z\r\n");
    M_BeginEnding();
    M_Restart();
    M_SetRun(SHOT_TYPE_GHOST_TEAM, true, STAGE_6A, 0);
    M_SCRIPT(
        "end03b.end",
        "@w10\0"
        "0\0\r\n@Fnext.end\0\r\n");
    M_SCRIPT(
        "next.end",
        "@w10\0"
        "0\0\r\n@msecond.mid\0\r\n@z\r\n");
    Th08Data_Unmount();
    CHECK(Result_Log(Th08Data_Mount(m_Directory), LOG_LEVEL_ERROR));
    M_BeginEnding();
    CHECK_EQ_INT(M_TicksToEnd(m_Skip, 10), -1);
    CHECK_EQ_INT(M_TicksToEnd(m_Skip, 10), 2);
    CHECK_EQ_STR(m_Music, "second.wav");
    M_Teardown();
}

TEST(the_minimum_frames_hold_a_wait_against_confirm)
{
    M_Setup("minimum");
    M_RUN(
        "@w10\0"
        "3\0\r\n@z\r\n");
    M_BeginEnding();
    M_Tick(m_Shoot);
    M_Tick(m_NoInput);
    CHECK(SceneTest_Bottom() != SCENE_SCORE_ENTRY);
    M_Tick(m_NoInput);
    M_Tick(m_Shoot);
    M_Tick(m_NoInput);
    CHECK(SceneTest_Bottom() != SCENE_SCORE_ENTRY);
    M_Tick(m_NoInput);
    CHECK_EQ_INT(SceneTest_Bottom(), SCENE_SCORE_ENTRY);
    M_Teardown();
}

TEST(a_text_line_holds_only_its_fast_delay_against_confirm)
{
    M_Setup("fast_minimum");
    M_RUN(
        "@s10\0"
        "0\0\r\nHello, world.\r\n@z\r\n");
    M_BeginEnding();
    M_Tick(m_Shoot);
    CHECK_EQ_INT(M_TicksToEnd(m_NoInput, 20), 2);
    M_Teardown();
}

TEST(a_text_line_waits_the_line_delay)
{
    M_Setup("text");
    M_RUN("Hello, world.\r\n@z\r\n");
    M_BeginEnding();
    CHECK_EQ_INT(M_TicksToEnd(m_NoInput, 20), 10);
    M_Teardown();
}

TEST(music_fades_over_its_seconds)
{
    M_Setup("fade_music");
    M_RUN("@M3\0\r\n@z\r\n");
    M_BeginEnding();
    M_TicksToEnd(m_NoInput, 5);
    CHECK(m_Fade == 3.0f);
    M_Teardown();
}

TEST(a_staff_picture_shows_its_sprite)
{
    M_Setup("staff");
    M_RUN(
        "@a0\0"
        "1\0"
        "0\0\r\n@r100\0"
        "100\0\r\n");
    M_BeginEnding();
    M_Tick(m_NoInput);
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 1);
    M_Teardown();
}

TEST(a_fade_out_holds_its_last_color)
{
    M_Setup("fade");
    M_RUN(
        "@1"
        "2\0\r\n@r100\0"
        "100\0\r\n");
    M_BeginEnding();
    uint8_t alphas[4] = {};
    for (int32_t i = 1; i < 4; i++) {
        M_Tick(m_NoInput);
        const int32_t count = GfxRecorder_QuadCount();
        alphas[i] = count > 0
            ? GfxRecorder_Quad(count - 1)->vertices[0].color.alpha
            : 0;
    }
    CHECK_EQ_INT(alphas[1], 0);
    CHECK_EQ_INT(alphas[2], 127);
    CHECK_EQ_INT(alphas[3], 255);
    M_Teardown();
}

TEST(a_script_without_its_end_command_ends_at_its_last_byte)
{
    M_Setup("no_end");
    M_RUN("@c255\0\r\n");
    M_BeginEnding();
    CHECK_EQ_INT(M_TicksToEnd(m_NoInput, 5), 1);
    M_Teardown();
}

TEST(an_unknown_command_letter_is_skipped)
{
    M_Setup("unknown");
    M_RUN("@q123\0\r\n@z\r\n");
    M_BeginEnding();
    CHECK_EQ_INT(M_TicksToEnd(m_NoInput, 5), 1);
    M_Teardown();
}

TEST(a_jdiff_patched_line_shows_as_translated)
{
    M_Setup("patched");
    M_RUN(
        "@s0\0"
        "0\0\r\n"
        "original\r\n@z\r\n");
    char *const patches = TestDir_Join(m_Directory, "patches");
    PatchBuilder_AddPatch(patches, "a/lang", "{}");
    PatchBuilder_Write(
        patches, "a/lang/th08/end00b.end.jdiff",
        "{'0': {lines: ['A translated line.']}}");
    PATCH_STACK *stack = nullptr;
    CHECK(Result_Log(
        Patch_OpenStack(patches, "th08", &g_PatchGame, nullptr, &stack),
        LOG_LEVEL_ERROR));
    Mem_Free(patches);
    Data_SetPatches(stack);
    M_BeginEnding();
    CHECK_EQ_INT(M_TicksToEnd(m_NoInput, 5), 2);
    M_Teardown();
    Patch_CloseStack(stack);
}

// Retail data

static bool M_Exists(const char *const path)
{
    READER reader;
    if (!Result_Ignore(
            Vfs_Open(Host_GetFiles(), path, VFS_IN_MEMORY, &reader))) {
        return false;
    }
    Reader_Close(&reader);
    return true;
}

static ENDING_SCRIPT M_LoadRetail(const char *const path)
{
    ENDING_SCRIPT script = {};
    READER reader;
    CHECK(Result_Log(
        Vfs_Open(Host_GetFiles(), path, VFS_IN_MEMORY, &reader),
        LOG_LEVEL_ERROR));
    const size_t size = Reader_Remaining(&reader);
    uint8_t *const data = Reader_ReadAlloc(&reader, size, &g_HeapAllocator);
    CHECK(Result_Log(Reader_Result(&reader), LOG_LEVEL_ERROR));
    Reader_Close(&reader);
    Ending_LoadScript(data, size, &script);
    Allocator_Free(&g_HeapAllocator, data, size);
    return script;
}

// Returns the argument at *at, a NUL-ended string, and moves *at past it
// and the NULs after it.
static const char *M_NextArg(const ENDING_SCRIPT *const script, size_t *at)
{
    const char *const arg = (const char *)&script->data[*at];
    while (*at < script->size && script->data[*at] != '\0') {
        (*at)++;
    }
    while (*at < script->size && script->data[*at] == '\0') {
        (*at)++;
    }
    return arg;
}

// Checks the command at at: a letter that the ending runs, the files that
// it names and the staff sprites that it shows. Returns the path that "@F"
// loads, or nullptr.
static const char *M_CheckCommand(
    const ENDING_SCRIPT *const script, const size_t at, const char *path)
{
    const char letter = (char)script->data[at + 1];
    if (letter == '\0' || strchr("baVvFRmMscrw0123z", letter) == nullptr) {
        printf("%s: @%c is no command\n", path, letter);
        CHECK(false);
        return nullptr;
    }
    size_t next = at + 2;
    const char *const arg = M_NextArg(script, &next);
    if ((letter == 'b' || letter == 'F') && !M_Exists(arg)) {
        printf("%s: @%c%s is missing\n", path, letter, arg);
        CHECK(false);
        return nullptr;
    }
    if (letter == 'a') {
        M_NextArg(script, &next);
        const int32_t sprite = atoi(M_NextArg(script, &next));
        const ANM_SPRITE *const entry = Anm_GetSpriteEntry(sprite + 0x900);
        CHECK(entry != nullptr && entry->slot == 0x18);
    }
    return letter == 'F' ? arg : nullptr;
}

// Checks every line of the script at path, and of the scripts that "@F"
// loads up to depth scripts deep: each command as M_CheckCommand does,
// and each text line converts. Returns the number of lines.
static int32_t M_CheckRetail(const char *const path, const int32_t depth)
{
    ENDING_SCRIPT script = M_LoadRetail(path);
    int32_t lines = 0;
    for (size_t at = 0; at + 1 < script.size; at++) {
        const uint8_t before = at > 0 ? script.data[at - 1] : '\n';
        const uint8_t c = script.data[at];
        if ((before != '\n' && before != '\r') || c == '\n' || c == '\r'
            || c == '\0') {
            continue;
        }
        lines++;
        if (c != '@') {
            CHECK(Ending_GetScriptLine(&script, at) != nullptr);
            continue;
        }
        const char *const loads = M_CheckCommand(&script, at, path);
        if (loads != nullptr && depth > 0) {
            lines += M_CheckRetail(loads, depth - 1);
        }
    }
    Ending_FreeScript(&script);
    return lines;
}

// Reads every ending script of the retail data in $TH08_DATA, or skips
// when it is unset.
TEST(every_retail_ending_script_parses)
{
    const char *const dir = getenv("TH08_DATA");
    if (dir == nullptr || dir[0] == '\0') {
        TEST_SKIP("TH08_DATA names no folder of th08 1.00d");
    }
    CHECK(Result_Log(NullHost_OpenFiles(dir, nullptr), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Data_Mount(), LOG_LEVEL_ERROR));
    GfxRecorder_Start();
    Anm_Init(&g_HeapAllocator);
    const RESULT staff = Anm_Load(0x18, "staff01.anm", 0x900);
    CHECK(Result_Log(staff, LOG_LEVEL_ERROR));
    const char *const *const tables[] = {
        g_EndingBadPaths,
        g_EndingFinalAPaths,
        g_EndingFinalBPaths,
    };
    for (size_t t = 0; t < 3; t++) {
        for (int32_t i = 0; i < 4; i++) {
            const int32_t lines = M_CheckRetail(tables[t][i], 4);
            CHECK(lines > 0);
        }
    }
    Anm_Shutdown();
    GfxRecorder_Stop();
    NullHost_CloseFiles();
}
