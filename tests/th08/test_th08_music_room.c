#include "tests/chain_probe.h"
#include "tests/gfx_recorder.h"
#include "tests/host_fake.h"
#include "tests/scene_test.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th08/th08_anm_builder.h"
#include "tests/th08/th08_data.h"
#include "th08/anm.h"
#include "th08/ascii.h"
#include "th08/buttons.h"
#include "th08/game_time.h"
#include "th08/progress.h"
#include "th08/scene.h"
#include "th08/scenes/music_room.h"
#include "th08/settings.h"
#include "th08/sound.h"

#include "core/audio.h"
#include "core/audio/backend.h"
#include "core/base/color.h"
#include "core/base/memory.h"
#include "core/base/string.h"
#include "core/image.h"
#include "core/io/file.h"
#include "core/io/reader.h"
#include "core/io/writer.h"
#include "stg/chain.h"

#include <SDL3/SDL.h>
#include <math.h>
#include <string.h>

#define M_SPRITE_OP 3
#define M_COLOR_OP 9
#define M_STOP_OP 20
#define M_LABEL_OP 21
#define M_RATE 48000
#define M_MUSIC_FRAMES 16
#define M_WAIT_MILLISECONDS 5000
#define M_COMMENT_PARTS 0x200

static const TH08_DATA_FILE m_Version = { "th08_0100d.ver", "0100d" };
static MUSIC_ROOM_TUNE m_Tunes[MUSIC_ROOM_TUNE_COUNT];
static char *m_Directory;
static BUTTONS_SAMPLE m_Input;

static int32_t M_Parse(const char *const text)
{
    READER reader;
    Reader_OpenBuffer(&reader, text, strlen(text), nullptr);
    int32_t count = -1;
    memset(m_Tunes, 0xcc, sizeof(m_Tunes));
    CHECK(Result_Log(
        MusicRoom_ReadComments(&reader, m_Tunes, &count), LOG_LEVEL_ERROR));
    return count;
}

TEST(the_comment_rows_start_after_the_title)
{
    const int32_t count = M_Parse(
        "@bgm/"
        "th08_01.mid\r\nTitle\r\n1\r\n2\r\n3\r\n4\r\n5\r\n6\r\n7\r\n8\r\n");
    CHECK_EQ_INT(count, 1);
    CHECK_EQ_STR(m_Tunes[0].path, "bgm/th08_01.mid");
    CHECK_EQ_STR(m_Tunes[0].title, "Title");
    CHECK_EQ_STR(m_Tunes[0].comment[0], "1");
    CHECK_EQ_STR(m_Tunes[0].comment[6], "7");
}

TEST(an_at_sign_starts_the_next_tune)
{
    const int32_t count =
        M_Parse("junk\n@a.mid\nA\n\nx\n@b.mid\nB\n\ny\n\nz\n");
    CHECK_EQ_INT(count, 2);
    CHECK_EQ_STR(m_Tunes[0].comment[0], "x");
    CHECK_EQ_STR(m_Tunes[0].comment[1], "");
    CHECK_EQ_STR(m_Tunes[1].path, "b.mid");
    CHECK_EQ_STR(m_Tunes[1].comment[0], "y");
    CHECK_EQ_STR(m_Tunes[1].comment[1], "z");
}

TEST(text_that_is_utf8_loads_as_utf8)
{
    const int32_t count =
        M_Parse("@a.mid\nTitle \xe2\x99\xaa\nComment \xe2\x99\xaa\n");
    CHECK_EQ_INT(count, 1);
    CHECK_EQ_STR(m_Tunes[0].title, "Title \xe2\x99\xaa");
    CHECK_EQ_STR(m_Tunes[0].comment[0], "Comment \xe2\x99\xaa");
}

TEST(a_tune_cut_by_the_end_of_the_data_counts)
{
    CHECK_EQ_INT(M_Parse("@a.mid\nTit"), 1);
    CHECK_EQ_STR(m_Tunes[0].title, "Tit");
    CHECK_EQ_INT(M_Parse("no tunes\n"), 0);
}

TEST(the_list_holds_31_tunes)
{
    char *text = Str_Dup("");
    for (int32_t i = 0; i < 32; i++) {
        char *const next = Str_Format("%s@%d.mid\nT\n\nx\n", text, i);
        Mem_Free(text);
        text = next;
    }
    CHECK_EQ_INT(M_Parse(text), 31);
    CHECK_EQ_STR(m_Tunes[30].path, "30.mid");
    Mem_Free(text);
}

// Writes a script for id that shows sprite 0, white at interrupt 1 and
// gray at interrupt 2.
static void M_AddTitleScript(ANM_BUILDER_ANM *const anm, const int32_t id)
{
    const int32_t s = AnmBuilder_BeginScript(anm, id);
    const uint32_t sprite = 0;
    const uint32_t white[3] = { 0xff, 0xff, 0xff };
    const uint32_t gray[3] = { 0x80, 0x80, 0x80 };
    const uint32_t selected = 1;
    const uint32_t unselected = 2;
    AnmBuilder_Instr(anm, s, M_SPRITE_OP, 0, 0, &sprite, 1);
    AnmBuilder_Instr(anm, s, M_STOP_OP, 0, 0, nullptr, 0);
    AnmBuilder_Instr(anm, s, M_LABEL_OP, 0, 0, &selected, 1);
    AnmBuilder_Instr(anm, s, M_COLOR_OP, 0, 0, white, 3);
    AnmBuilder_Instr(anm, s, M_STOP_OP, 0, 0, nullptr, 0);
    AnmBuilder_Instr(anm, s, M_LABEL_OP, 0, 0, &unselected, 1);
    AnmBuilder_Instr(anm, s, M_COLOR_OP, 0, 0, gray, 3);
    AnmBuilder_Instr(anm, s, M_STOP_OP, 0, 0, nullptr, 0);
    AnmBuilder_End(anm, s);
}

// Writes a script for id that shows sprite 0 and never changes.
static void M_AddPlainScript(ANM_BUILDER_ANM *const anm, const int32_t id)
{
    const int32_t s = AnmBuilder_BeginScript(anm, id);
    const uint32_t sprite = 0;
    AnmBuilder_Instr(anm, s, M_SPRITE_OP, 0, 0, &sprite, 1);
    AnmBuilder_Instr(anm, s, M_STOP_OP, 0, 0, nullptr, 0);
    AnmBuilder_End(anm, s);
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
    Th08Data_WriteFile(m_Directory, name, bytes, size);
    Allocator_Free(&g_HeapAllocator, bytes, size);
    Image_Free(&image);
}

// Writes bgm/thbgm.fmt with th08_00.wav, the music's M_MUSIC_FRAMES
// frames of 16-bit stereo, looping whole.
static void M_WriteBgmList(void)
{
    WRITER writer;
    Writer_OpenBuffer(&writer, &g_HeapAllocator, nullptr);
    const char *const names[2] = { "th08_00.wav", "" };
    for (int32_t i = 0; i < 2; i++) {
        char name[16] = {};
        memcpy(name, names[i], strlen(names[i]));
        const uint32_t size = i == 0 ? M_MUSIC_FRAMES * 4 : 0;
        Writer_WriteBytes(&writer, name, sizeof(name));
        Writer_WriteU32(&writer, 16);
        Writer_WriteU32(&writer, size);
        Writer_WriteI32(&writer, 0);
        Writer_WriteI32(&writer, (int32_t)size);
        Writer_WriteU16(&writer, 1);
        Writer_WriteU16(&writer, 2);
        Writer_WriteU32(&writer, M_RATE);
        Writer_WriteU32(&writer, M_RATE * 4);
        Writer_WriteU16(&writer, 4);
        Writer_WriteU16(&writer, 16);
        Writer_WriteU16(&writer, 0);
        Writer_WriteU16(&writer, 0);
    }
    size_t size;
    uint8_t *const bytes = Writer_TakeBuffer(&writer, &size);
    Result_Ignore(Writer_Close(&writer));
    Th08Data_WriteFile(m_Directory, "bgm/thbgm.fmt", bytes, size);
    Allocator_Free(&g_HeapAllocator, bytes, size);
}

// Writes thbgm.dat with M_MUSIC_FRAMES frames of 1000 on the left.
static void M_WriteMusic(void)
{
    int16_t pcm[M_MUSIC_FRAMES * 2] = {};
    for (int32_t i = 0; i < M_MUSIC_FRAMES; i++) {
        pcm[i * 2] = 1000;
    }
    Th08Data_WriteMusic(m_Directory, pcm, sizeof(pcm));
    M_WriteBgmList();
}

static void M_MakeDir(const char *const name)
{
    char *const dir = TestDir_Join(m_Directory, name);
    CHECK(Result_Log(File_MakeDir(dir), LOG_LEVEL_ERROR));
    Mem_Free(dir);
}

static void M_WriteData(const char *const case_name, const int32_t tunes)
{
    m_Directory = TestDir_Prepare(case_name);
    M_MakeDir("result");
    M_MakeDir("bgm");
    M_WriteImage("result/music.jpg");
    M_WriteMusic();

    static ANM_BUILDER builder;
    AnmBuilder_Init(&builder);
    ANM_BUILDER_ANM *anm = AnmBuilder_Add(&builder, 16, 16, "@");
    AnmBuilder_AddSprite(anm, 0, 0.0f, 0.0f, 16.0f, 16.0f);
    M_AddPlainScript(anm, 0);
    for (int32_t i = 0; i < MUSIC_ROOM_TUNE_COUNT; i++) {
        M_AddTitleScript(anm, i + 1);
    }
    AnmBuilder_WriteFile(&builder, m_Directory, "music00.anm");

    AnmBuilder_Init(&builder);
    anm = AnmBuilder_Add(&builder, 16, 16, "@");
    AnmBuilder_AddSprite(anm, 0, 0.0f, 0.0f, 16.0f, 16.0f);
    for (int32_t i = 0; i < 0x12; i++) {
        M_AddPlainScript(anm, i);
    }
    AnmBuilder_WriteFile(&builder, m_Directory, "text.anm");

    char *text = Str_Dup("");
    for (int32_t i = 0; i < tunes; i++) {
        char *const next = Str_Format(
            "%s@bgm/th08_%.2d.mid\r\nTune %d\r\n\r\nComment\r\n", text, i, i);
        Mem_Free(text);
        text = next;
    }
    const TH08_DATA_FILE files[2] = {
        m_Version,
        { "musiccmt.txt", text },
    };
    Th08Data_WriteArchive(m_Directory, files, 2);
    Mem_Free(text);
}

// Gives the pads no input: the driver reads them for shoot to focus.
static void M_ClearPads(void)
{
    const BUTTONS_SAMPLE none = {};
    FakeHost_SetDeviceInput(INPUT_DEVICE_GAMEPAD, &none, sizeof(none));
    FakeHost_SetDeviceInput(INPUT_DEVICE_JOYSTICK, &none, sizeof(none));
}

static void M_Setup(const char *const case_name, const int32_t tunes)
{
    M_WriteData(case_name, tunes);
    CHECK(Result_Log(Th08Data_Mount(m_Directory), LOG_LEVEL_ERROR));
    GfxRecorder_Start();
    GameTime_Resume();
    Anm_Init(&g_HeapAllocator);
    Chain_Init();
    CHECK(Result_Log(Anm_Load(0, "text.anm", 0x700), LOG_LEVEL_ERROR));
    Buttons_Clear();
    Buttons_ClearPlay();
    memset(&m_Input, 0, sizeof(m_Input));
    Sound_Reset();
    Progress_Reset();
    M_ClearPads();
    CHECK(Result_Log(Scene_Register(), LOG_LEVEL_ERROR));
    SceneTest_SwitchTo(&g_SceneFlow, SCENE_MUSIC_ROOM);
}

static void M_Teardown(void)
{
    Chain_Shutdown();
    Ascii_Reset();
    Anm_Shutdown();
    GfxRecorder_Stop();
    Th08Data_Unmount();
    Sound_Reset();
    Mem_Free(m_Directory);
}

// Runs one tick and keeps its sound events until the next tick.
static void M_Tick(const BUTTONS_SAMPLE input)
{
    Sound_Reset();
    m_Input = input;
    Gfx_BeginTick((GFX_COLOR) {});
    Chain_RunDraw();
    Gfx_EndTick();
    Ascii_Reset();
    Buttons_Latch(&m_Input);
    Chain_RunCalc();
}

static void M_Run(const int32_t ticks)
{
    for (int32_t i = 0; i < ticks; i++) {
        M_Tick((BUTTONS_SAMPLE) {});
    }
}

static void M_Press(const BUTTONS_SAMPLE input)
{
    M_Tick(input);
    M_Tick((BUTTONS_SAMPLE) {});
}

static const BUTTONS_SAMPLE m_Shoot = { .shoot = true };
static const BUTTONS_SAMPLE m_Down = { .down = true };

static bool M_Plays(const char *const path)
{
    return g_SoundEvents->music == SOUND_MUSIC_PLAY
        && strcmp(g_SoundEvents->music_path, path) == 0;
}

// Counts the comment rows that the last tick drew.
static int32_t M_CommentRows(void)
{
    int32_t rows = 0;
    for (int32_t i = 0; i < GfxRecorder_QuadCount(); i++) {
        const uint64_t id = GfxRecorder_QuadId(i);
        const uint32_t part = (uint32_t)id;
        rows += id != 0 && part >= M_COMMENT_PARTS
            && part < M_COMMENT_PARTS + MUSIC_ROOM_COMMENT_ROWS;
    }
    return rows;
}

// Returns whether the last tick drew the first comment row of the tune
// that plays.
static bool M_DrewNowPlaying(void)
{
    for (int32_t i = 0; i < GfxRecorder_QuadCount(); i++) {
        const uint64_t id = GfxRecorder_QuadId(i);
        if (id != 0
            && (uint32_t)id == M_COMMENT_PARTS + MUSIC_ROOM_COMMENT_ROWS) {
            return true;
        }
    }
    return false;
}

TEST(the_list_takes_input_after_the_intro)
{
    M_Setup("intro", 3);
    M_Run(8);
    M_Tick(m_Shoot);
    CHECK(g_SoundEvents->music == SOUND_MUSIC_KEEP);
    M_Run(2);
    M_Tick(m_Shoot);
    CHECK(M_Plays("bgm/th08_00.wav"));
    M_Teardown();
}

TEST(up_from_the_first_tune_plays_the_last)
{
    M_Setup("wrap", 12);
    M_Run(10);
    M_Press((BUTTONS_SAMPLE) { .up = true });
    M_Tick(m_Shoot);
    CHECK(M_Plays("bgm/th08_11.wav"));
    M_Teardown();
}

TEST(the_list_scrolls_ten_rows_and_wraps_down)
{
    M_Setup("scroll", 12);
    M_Run(10);
    for (int32_t i = 0; i < 11; i++) {
        M_Press(m_Down);
    }
    M_Tick(m_Shoot);
    CHECK(M_Plays("bgm/th08_11.wav"));
    M_Tick((BUTTONS_SAMPLE) {});
    M_Press(m_Down);
    M_Tick(m_Shoot);
    CHECK(M_Plays("bgm/th08_00.wav"));
    M_Teardown();
}

TEST(skip_fades_the_music_out_and_retry_plays_it_again)
{
    M_Setup("skip_retry", 3);
    M_Run(10);
    M_Press(m_Down);
    M_Press(m_Shoot);
    M_Press(m_Down);
    M_Tick((BUTTONS_SAMPLE) { .skip = true });
    CHECK(g_SoundEvents->fade == SOUND_FADE_OUT);
    CHECK(g_SoundEvents->fade_seconds == 8.0f);
    M_Tick((BUTTONS_SAMPLE) {});
    M_Tick((BUTTONS_SAMPLE) { .retry = true });
    CHECK(M_Plays("bgm/th08_01.wav"));
    M_Teardown();
}

TEST(cancel_leaves_after_a_confirm_in_the_same_calc)
{
    M_Setup("cancel", 3);
    M_Run(10);
    M_Tick((BUTTONS_SAMPLE) { .shoot = true, .bomb = true });
    CHECK(M_Plays("bgm/th08_00.wav"));
    CHECK(
        ChainProbe_GetCalc()->next != nullptr
        && ChainProbe_GetCalc()->next->next == nullptr);
    M_Teardown();
}

TEST(a_comment_shows_a_row_a_frame_and_hides_from_unheard_tunes)
{
    M_Setup("comment", 3);
    Progress_MarkBgmHeard(1);
    // The tune that plays shows its comment, heard or not.
    M_Run(15);
    CHECK_EQ_INT(M_CommentRows(), 0);
    M_Run(1);
    CHECK_EQ_INT(M_CommentRows(), 1);
    M_Press(m_Down);
    M_Run(12);
    CHECK_EQ_INT(M_CommentRows(), 1);
    M_Press(m_Down);
    M_Run(5);
    CHECK_EQ_INT(M_CommentRows(), 1);
    M_Run(1);
    CHECK_EQ_INT(M_CommentRows(), 2);
    M_Run(5);
    CHECK_EQ_INT(M_CommentRows(), MUSIC_ROOM_COMMENT_ROWS);
    M_Teardown();
}

TEST(confirm_shows_the_tune_that_plays)
{
    M_Setup("now_playing", 3);
    M_Run(10);
    CHECK(!M_DrewNowPlaying());
    M_Press(m_Shoot);
    CHECK(M_DrewNowPlaying());
    M_Teardown();
}

static float M_Mix(void)
{
    float output[2];
    const Uint64 deadline = SDL_GetTicks() + M_WAIT_MILLISECONDS;
    while (!AudioBackend_Mix(output, 1)) {
        if (SDL_GetTicks() >= deadline) {
            TEST_FAIL("audio mixer did not acquire its state lock");
            return 0.0f;
        }
        SDL_Delay(1);
    }
    return output[0];
}

// Updates the player until the music mixes a frame, and returns it.
static float M_StartMusic(void)
{
    const Uint64 deadline = SDL_GetTicks() + M_WAIT_MILLISECONDS;
    while (SDL_GetTicks() < deadline) {
        Sound_Update();
        const float output = M_Mix();
        if (output != 0.0f) {
            return output;
        }
        SDL_Delay(1);
    }
    TEST_FAIL("the music did not start");
    return 0.0f;
}

TEST(confirm_plays_the_tune_from_thbgm)
{
    M_Setup("plays", 1);
    CHECK(Result_Log(Audio_Init(), LOG_LEVEL_ERROR));
    SETTINGS settings = *g_Settings;
    settings.music = SETTINGS_MUSIC_WAVE;
    settings.bgm_volume = 100;
    Settings_Set(&settings);
    // Fails for the missing sound effect files, which leaves the music.
    Result_Ignore(Sound_Init());
    M_Run(10);
    M_Tick(m_Shoot);
    const float mixed = M_StartMusic();
    CHECK(fabsf(mixed - 1000.0f / 32768.0f) < 0.00002f);
    Sound_Shutdown();
    Audio_Shutdown();
    M_Teardown();
}
