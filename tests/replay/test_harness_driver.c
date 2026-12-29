#include "replay/harness/backend.h"
#include "replay/harness/frame_ring.h"
#include "tests/harness_game.h"
#include "tests/test.h"
#include "tests/test_dir.h"

#include "core/archive/formats/zip.h"
#include "core/base/memory.h"
#include "core/base/string.h"
#include "core/base/utils.h"
#include "core/io/file.h"
#include "core/io/reader.h"
#include "core/io/writer.h"
#include "core/vfs.h"

#include <stdio.h>
#include <string.h>

#define M_ARENA_SIZE (1024 * 1024)

typedef struct {
    uint32_t frame;
    uint32_t score;
    uint32_t bias;
    // Gives the first byte of every screenshot.
    uint8_t shade;
    // Holds the frames that start with a full repaint, one bit each.
    uint32_t repaints;
    // Holds, by frame, the calcs that the other lockstep run skipped
    // before it.
    uint32_t skipped_calcs[10];
    // Holds, by frame, the calcs that the game skips in it.
    uint32_t skips[10];
    // Gives a frame whose audio event the game leaves out.
    uint32_t mute_frame;
} M_GAME;

static void M_Sample(void *const context, uint32_t *const row)
{
    const M_GAME *const game = context;
    row[0] = game->score;
    row[1] = (uint32_t)-1;
    row[2] = game->frame;
    row[3] = game->bias;
    row[4] = 2;
}

// Asks for a sound effect on frames 2 and 3, and for a track on frame 5.
static size_t M_Audio(
    void *const context, AUDIO_EVENT *const out, const size_t max)
{
    const M_GAME *const game = context;
    if (max == 0) {
        return 0;
    }
    if ((game->frame == 2 || game->frame == 3)
        && game->frame != game->mute_frame) {
        out[0] = (AUDIO_EVENT) { .kind = AUDIO_EVENT_EFFECT, .arg = 9 };
        return 1;
    }
    if (game->frame == 5 && game->mute_frame != 5) {
        out[0] = (AUDIO_EVENT) { .kind = AUDIO_EVENT_MUSIC_PLAY };
        AudioEvents_TrackName("bgm/th_x.wav", out[0].track);
        return 1;
    }
    return 0;
}

static bool M_Idle(void *const context)
{
    const M_GAME *const game = context;
    return game->frame >= 8;
}

static void M_Seed(void *const context)
{
}

// Marks the next frame, since the driver asks at the end of the frame before
// the repainted one.
static void M_RequestFullRepaint(void *const context)
{
    M_GAME *const game = context;
    game->repaints |= 1u << (game->frame + 1);
}

// Runs the fake game under driver, one calc per frame, and returns how
// the run ended. A person holds shoot from frame 2 to 4 and quits after
// frame 9.
static void M_RunSkippedCalcs(void *const context, const uint32_t calcs)
{
    M_GAME *const game = context;
    game->skipped_calcs[game->frame] += calcs;
}

static bool M_RunOn(
    const PORT *const port, const RUN *const run, const char *const backend)
{
    DRIVER *driver;
    CHECK(Result_Ignore(Driver_Open(port, run, backend, &driver)));
    M_GAME *const game = port->context;
    M_GAME start = {
        .bias = game->bias,
        .shade = game->shade,
        .mute_frame = game->mute_frame,
    };
    memcpy(start.skips, game->skips, sizeof(start.skips));
    *game = start;
    IMAGE screen = Image_Create(4, 2, &g_HeapAllocator);
    screen.pixels[0] = game->shade;
    while (!Driver_Done(driver) && game->frame < 10) {
        CHECK(Result_Ignore(Driver_StartFrame(driver)));
        const uint32_t held = game->frame >= 2 && game->frame < 5 ? 0x1 : 0;
        game->score += Driver_Buttons(driver, held);
        for (uint32_t i = 0; i < game->skips[game->frame]; i++) {
            Driver_SkipCalc(driver);
        }
        Driver_EndCalc(driver);
        Driver_Fps(driver, (FPS) { game->frame >= 3, 60.0f });
        CHECK(Result_Ignore(Driver_EndFrame(
            driver, Driver_WantsShot(driver) ? &screen : nullptr)));
        game->frame++;
    }
    Image_Free(&screen);
    bool differs = true;
    CHECK(Result_Ignore(Driver_Close(driver, true, &differs)));
    return differs;
}

static bool M_Run(const PORT *const port, const RUN *const run)
{
    return M_RunOn(port, run, "native");
}

static char *M_ReadText(const char *const dir, const char *const name)
{
    char *const path = TestDir_Join(dir, name);
    READER reader;
    char *text = nullptr;
    if (Result_Ignore(Reader_OpenFile(&reader, path))) {
        const size_t size = Reader_Remaining(&reader);
        text = Mem_AllocZ(size + 1);
        Reader_ReadBytes(&reader, text, size);
        Reader_Close(&reader);
    }
    Mem_Free(path);
    return text;
}

// Returns the size that the case at path lists for its entry name, 0
// when it has none.
static size_t M_EntrySize(const char *const path, const char *const name)
{
    READER file;
    ARCHIVE *archive;
    if (!Result_Ignore(Reader_OpenFile(&file, path))
        || !Result_Ignore(
            Archive_Open(&g_ZipFormat, &file, &g_HeapAllocator, &archive))) {
        return 0;
    }
    const ARCHIVE_ENTRY *const entry = Archive_Find(archive, name);
    const size_t size = entry == nullptr ? 0 : ArchiveEntry_GetSize(entry);
    Archive_Close(archive);
    return size;
}

static char *M_ReadEntry(const char *const path, const char *const name)
{
    READER file;
    ARCHIVE *archive;
    if (!Result_Ignore(Reader_OpenFile(&file, path))
        || !Result_Ignore(
            Archive_Open(&g_ZipFormat, &file, &g_HeapAllocator, &archive))) {
        return nullptr;
    }
    char *text = nullptr;
    const ARCHIVE_ENTRY *const entry = Archive_Find(archive, name);
    uint8_t *data;
    if (entry != nullptr
        && Result_Ignore(Archive_Read(archive, entry, &data))) {
        const size_t size = ArchiveEntry_GetSize(entry);
        text = Mem_AllocZ(size + 1);
        memcpy(text, data, size);
        Allocator_Free(&g_HeapAllocator, data, size);
    }
    Archive_Close(archive);
    return text;
}

static void M_WriteText(
    const char *const dir, const char *const name, const char *const text)
{
    CHECK(Result_Ignore(File_MakeDir(dir)));
    char *const path = TestDir_Join(dir, name);
    WRITER writer;
    CHECK(Result_Ignore(Writer_OpenFile(&writer, path)));
    Writer_WriteBytes(&writer, text, strlen(text));
    CHECK(Result_Ignore(Writer_Close(&writer)));
    Mem_Free(path);
}

TEST(a_live_capture_records_the_held_buttons)
{
    char *const root = TestDir_Prepare("driver_live");
    char *const out_dir = TestDir_Join(root, "out");
    char *const case_path = TestDir_Join(root, "live.othtc");
    M_GAME game = {};
    const PORT port = {
        .game = &g_TestGame,
        .context = &game,
        .sample = M_Sample,
        .idle = M_Idle,
        .seed = M_Seed,
    };
    const RUN capture = {
        .role = RUN_CAPTURE,
        .zip_level = 2,
        .game_dir = root,
        .case_path = case_path,
        .out_dir = out_dir,
        .live = true,
    };
    CHECK(!M_Run(&port, &capture));
    char *const inputs = M_ReadEntry(case_path, "inputs.txt");
    CHECK_EQ_STR(inputs, "input 2 shoot\ninput 5 none\nfps 3 60\n");
    Mem_Free(inputs);
    Mem_Free(case_path);
    Mem_Free(out_dir);
    Mem_Free(root);
}

TEST(a_capture_records_date_and_clock_and_replay_returns_them)
{
    char *const root = TestDir_Prepare("driver_date_clock");
    char *const capture_dir = TestDir_Join(root, "capture");
    char *const case_path = TestDir_Join(root, "test.othtc");
    char *const replay_dir = TestDir_Join(root, "replay");
    M_GAME game = {};
    const PORT port = {
        .game = &g_TestGame,
        .context = &game,
        .sample = M_Sample,
        .idle = M_Idle,
        .seed = M_Seed,
    };
    const RUN capture = {
        .role = RUN_CAPTURE,
        .zip_level = 2,
        .game_dir = root,
        .case_path = case_path,
        .out_dir = capture_dir,
        .live = true,
    };
    DRIVER *driver;
    CHECK(Result_Ignore(Driver_Open(&port, &capture, "native", &driver)));
    while (!Driver_Done(driver) && game.frame < 10) {
        Driver_Buttons(driver, 0);
        CHECK_EQ_INT(Driver_Date(driver, 20261127), 20261127);
        if (game.frame == 1) {
            Driver_RecordClock(driver, 7, 12345);
        }
        uint64_t microseconds;
        CHECK_EQ_INT(Driver_Clock(driver, 7, &microseconds), game.frame == 1);
        Driver_EndCalc(driver);
        CHECK(Result_Ignore(Driver_EndFrame(driver, nullptr)));
        game.frame++;
    }
    bool differs = true;
    CHECK(Result_Ignore(Driver_Close(driver, true, &differs)));
    CHECK(!differs);

    char *const inputs = M_ReadEntry(case_path, "inputs.txt");
    CHECK(
        inputs != nullptr && strstr(inputs, "date 0 2026-11-27\n") != nullptr);
    CHECK(inputs != nullptr && strstr(inputs, "clock 1 7 12345\n") != nullptr);
    Mem_Free(inputs);

    const RUN replay = {
        .role = RUN_REPLAY,
        .game_dir = root,
        .case_path = case_path,
        .out_dir = replay_dir,
    };
    M_GAME replay_game = {};
    const PORT replay_port = {
        .game = &g_TestGame,
        .context = &replay_game,
        .sample = M_Sample,
        .idle = M_Idle,
        .seed = M_Seed,
    };
    CHECK(Result_Ignore(Driver_Open(&replay_port, &replay, "native", &driver)));
    while (!Driver_Done(driver) && replay_game.frame < 10) {
        Driver_Buttons(driver, 0);
        CHECK_EQ_INT(Driver_Date(driver, 0), 20261127);
        uint64_t microseconds;
        CHECK_EQ_INT(
            Driver_Clock(driver, 7, &microseconds), replay_game.frame == 1);
        if (replay_game.frame == 1) {
            CHECK_EQ_INT(microseconds, 12345);
        }
        Driver_EndCalc(driver);
        CHECK(Result_Ignore(Driver_EndFrame(driver, nullptr)));
        replay_game.frame++;
    }
    CHECK(Result_Ignore(Driver_Close(driver, true, &differs)));
    CHECK(!differs);

    Mem_Free(replay_dir);
    Mem_Free(case_path);
    Mem_Free(capture_dir);
    Mem_Free(root);
}

// Gives the pad buttons that the pad test holds at frame: button 3 from
// frame 2 to 4.
static uint32_t M_HeldPad(const uint32_t frame)
{
    return frame >= 2 && frame < 5 ? 0x8u : 0u;
}

TEST(a_capture_records_pad_buttons_and_replay_returns_them)
{
    char *const root = TestDir_Prepare("driver_pad");
    char *const capture_dir = TestDir_Join(root, "capture");
    char *const case_path = TestDir_Join(root, "test.othtc");
    char *const replay_dir = TestDir_Join(root, "replay");
    M_GAME game = {};
    const PORT port = {
        .game = &g_TestGame,
        .context = &game,
        .sample = M_Sample,
        .idle = M_Idle,
        .seed = M_Seed,
    };
    const RUN capture = {
        .role = RUN_CAPTURE,
        .zip_level = 2,
        .game_dir = root,
        .case_path = case_path,
        .out_dir = capture_dir,
        .live = true,
    };
    DRIVER *driver;
    CHECK(Result_Ignore(Driver_Open(&port, &capture, "native", &driver)));
    while (!Driver_Done(driver) && game.frame < 10) {
        Driver_Buttons(driver, 0);
        const uint32_t held = M_HeldPad(game.frame);
        CHECK_EQ_INT(Driver_PadButtons(driver, held), held);
        Driver_EndCalc(driver);
        CHECK(Result_Ignore(Driver_EndFrame(driver, nullptr)));
        game.frame++;
    }
    bool differs = true;
    CHECK(Result_Ignore(Driver_Close(driver, true, &differs)));
    CHECK(!differs);

    char *const inputs = M_ReadEntry(case_path, "inputs.txt");
    CHECK(
        inputs != nullptr
        && strstr(inputs, "pad 2 3\npad 5 none\n") != nullptr);
    Mem_Free(inputs);

    const RUN replay = {
        .role = RUN_REPLAY,
        .game_dir = root,
        .case_path = case_path,
        .out_dir = replay_dir,
    };
    M_GAME replay_game = {};
    const PORT replay_port = {
        .game = &g_TestGame,
        .context = &replay_game,
        .sample = M_Sample,
        .idle = M_Idle,
        .seed = M_Seed,
    };
    CHECK(Result_Ignore(Driver_Open(&replay_port, &replay, "native", &driver)));
    while (!Driver_Done(driver) && replay_game.frame < 10) {
        Driver_Buttons(driver, 0);
        CHECK_EQ_INT(
            Driver_PadButtons(driver, 0x1), M_HeldPad(replay_game.frame));
        Driver_EndCalc(driver);
        CHECK(Result_Ignore(Driver_EndFrame(driver, nullptr)));
        replay_game.frame++;
    }
    CHECK(Result_Ignore(Driver_Close(driver, true, &differs)));
    CHECK(!differs);

    Mem_Free(replay_dir);
    Mem_Free(case_path);
    Mem_Free(capture_dir);
    Mem_Free(root);
}

// Gives the key that the key test's script holds at frame.
static uint16_t M_HeldKey(const uint32_t frame)
{
    static const uint16_t keys[] = { 0, 0x0c, 0x0c, 0, 0x28 };
    return frame < ARRAY_SIZE(keys) ? keys[frame] : 0;
}

TEST(a_capture_records_keys_and_replay_returns_them)
{
    char *const root = TestDir_Prepare("driver_key");
    char *const script = TestDir_Join(root, "inputs.txt");
    char *const capture_dir = TestDir_Join(root, "capture");
    char *const case_path = TestDir_Join(root, "test.othtc");
    char *const replay_dir = TestDir_Join(root, "replay");
    M_WriteText(
        root, "inputs.txt", "key 1 I\nkey 3 none\nkey 4 return\nkey 5 none\n");
    M_GAME game = {};
    const PORT port = {
        .game = &g_TestGame,
        .context = &game,
        .sample = M_Sample,
        .idle = M_Idle,
        .seed = M_Seed,
    };
    const RUN capture = {
        .role = RUN_CAPTURE,
        .zip_level = 2,
        .game_dir = root,
        .script = script,
        .case_path = case_path,
        .out_dir = capture_dir,
    };
    DRIVER *driver;
    CHECK(Result_Ignore(Driver_Open(&port, &capture, "native", &driver)));
    while (!Driver_Done(driver) && game.frame < 10) {
        Driver_Buttons(driver, 0);
        CHECK_EQ_INT(Driver_Key(driver), M_HeldKey(game.frame));
        Driver_EndCalc(driver);
        CHECK(Result_Ignore(Driver_EndFrame(driver, nullptr)));
        game.frame++;
    }
    bool differs = true;
    CHECK(Result_Ignore(Driver_Close(driver, true, &differs)));
    CHECK(!differs);

    char *const inputs = M_ReadEntry(case_path, "inputs.txt");
    CHECK(
        inputs != nullptr
        && strstr(inputs, "key 1 i\nkey 3 none\nkey 4 return\nkey 5 none\n")
            != nullptr);
    Mem_Free(inputs);

    const RUN replay = {
        .role = RUN_REPLAY,
        .game_dir = root,
        .case_path = case_path,
        .out_dir = replay_dir,
    };
    M_GAME replay_game = {};
    const PORT replay_port = {
        .game = &g_TestGame,
        .context = &replay_game,
        .sample = M_Sample,
        .idle = M_Idle,
        .seed = M_Seed,
    };
    CHECK(Result_Ignore(Driver_Open(&replay_port, &replay, "native", &driver)));
    while (!Driver_Done(driver) && replay_game.frame < 10) {
        Driver_Buttons(driver, 0);
        CHECK_EQ_INT(Driver_Key(driver), M_HeldKey(replay_game.frame));
        Driver_EndCalc(driver);
        CHECK(Result_Ignore(Driver_EndFrame(driver, nullptr)));
        replay_game.frame++;
    }
    CHECK(Result_Ignore(Driver_Close(driver, true, &differs)));
    CHECK(!differs);

    Mem_Free(replay_dir);
    Mem_Free(case_path);
    Mem_Free(capture_dir);
    Mem_Free(script);
    Mem_Free(root);
}

TEST(a_capture_replays_to_a_match)
{
    char *const root = TestDir_Prepare("driver");
    char *const script_dir = TestDir_Join(root, "script");
    char *const script = TestDir_Join(script_dir, "inputs.txt");
    char *const stage_dir = TestDir_Join(root, "stage");
    char *const slot = TestDir_Join(stage_dir, "slot.bin");
    char *const score_file = TestDir_Join(stage_dir, "score.dat");
    char *const capture_dir = TestDir_Join(root, "capture");
    char *const case_path = TestDir_Join(root, "test.othtc");
    char *const replay_dir = TestDir_Join(root, "replay");
    M_WriteText(script_dir, "inputs.txt", "input 2 shoot\ninput 5 none\n");
    M_WriteText(stage_dir, "score.dat", "score");
    M_WriteText(stage_dir, "slot.bin", "staged");
    M_GAME game = {};
    const PORT port = {
        .game = &g_TestGame,
        .context = &game,
        .sample = M_Sample,
        .idle = M_Idle,
        .seed = M_Seed,
    };
    RUN capture = {
        .role = RUN_CAPTURE,
        .zip_level = 2,
        .game_dir = root,
        .script = script,
        .case_path = case_path,
        .out_dir = capture_dir,
        .files = { { slot, "save/slot.bin" }, { score_file, "score.dat" } },
        .file_count = 2,
        .note = "test",
    };
    Array_Create(&capture.shots.frames, &g_HeapAllocator);
    Array_Append(&capture.shots.frames, 1u);
    capture.shots.every = 4;
    CHECK(!M_Run(&port, &capture));
    char *const inputs = M_ReadEntry(case_path, "inputs.txt");
    CHECK_EQ_STR(inputs, "input 2 shoot\ninput 5 none\nfps 3 60\n");
    char *const manifest = M_ReadEntry(case_path, "case.ini");
    CHECK(manifest != nullptr && strstr(manifest, "frames = 8") != nullptr);
    CHECK(
        manifest != nullptr
        && strstr(manifest, "1 = stage files/slot.bin -> save/slot.bin")
            != nullptr);
    char *const file = M_ReadEntry(case_path, "files/slot.bin");
    CHECK_EQ_STR(file, "staged");
    char *const score = M_ReadEntry(case_path, "files/score.dat");
    CHECK_EQ_STR(score, "score");

    RUN replay = {
        .role = RUN_REPLAY,
        .game_dir = root,
        .case_path = case_path,
        .out_dir = replay_dir,
        .against_dir = capture_dir,
    };
    Array_Create(&replay.shots.frames, &g_HeapAllocator);
    Array_Append(&replay.shots.frames, 1u);
    replay.shots.every = 4;
    CHECK(!M_Run(&port, &replay));
    char *const report = M_ReadText(replay_dir, "report.ini");
    CHECK(report != nullptr && strstr(report, "[difference]") == nullptr);
    CHECK(report != nullptr && strstr(report, "shots = 3") != nullptr);
    CHECK(
        report != nullptr && strstr(report, "different_shots = 0") != nullptr);
    char *const shot = TestDir_Join(replay_dir, "shots/000004.png");
    CHECK(File_Exists(shot));

    replay.against_dir = nullptr;
    game.bias = 1;
    CHECK(M_Run(&port, &replay));
    Mem_Free(report);
    char *const different = M_ReadText(replay_dir, "report.ini");
    CHECK_EQ_STR(
        different,
        "[report]\n"
        "frames = 8\n"
        "rows = 8\n"
        "shots = 3\n"
        "different_choices = 0\n"
        "\n"
        "[difference]\n"
        "row = 0\n"
        "frame = 0\n"
        "running_hash = expected 1, actual 0\n"
        "\n"
        "[check]\n"
        "row = 7\n"
        "bullets = expected 00000000, actual 00000001\n");

    Array_Free(&replay.shots.frames);
    Array_Free(&capture.shots.frames);
    Mem_Free(different);
    Mem_Free(score);
    Mem_Free(shot);
    Mem_Free(file);
    Mem_Free(manifest);
    Mem_Free(inputs);
    Mem_Free(replay_dir);
    Mem_Free(case_path);
    Mem_Free(capture_dir);
    Mem_Free(score_file);
    Mem_Free(slot);
    Mem_Free(stage_dir);
    Mem_Free(script);
    Mem_Free(script_dir);
    Mem_Free(root);
}

TEST(a_replay_compares_the_audio_events)
{
    char *const root = TestDir_Prepare("driver");
    char *const script_dir = TestDir_Join(root, "script");
    char *const script = TestDir_Join(script_dir, "inputs.txt");
    char *const case_path = TestDir_Join(root, "test.othtc");
    char *const silent_path = TestDir_Join(root, "silent.othtc");
    char *const capture_dir = TestDir_Join(root, "capture");
    char *const replay_dir = TestDir_Join(root, "replay");
    M_WriteText(script_dir, "inputs.txt", "input 2 shoot\ninput 5 none\n");
    M_GAME game = { .mute_frame = UINT32_MAX };
    PORT port = {
        .game = &g_TestGame,
        .context = &game,
        .sample = M_Sample,
        .idle = M_Idle,
        .seed = M_Seed,
    };
    RUN capture = {
        .role = RUN_CAPTURE,
        .game_dir = root,
        .script = script,
        .case_path = silent_path,
        .out_dir = capture_dir,
    };
    CHECK(!M_Run(&port, &capture));
    CHECK_EQ_INT(M_EntrySize(silent_path, "audio.txt"), 0);
    char *silent = M_ReadEntry(silent_path, "audio.txt");
    CHECK(silent == nullptr);
    port.audio = M_Audio;
    capture.case_path = case_path;
    CHECK(!M_Run(&port, &capture));
    char *const audio = M_ReadEntry(case_path, "audio.txt");
    CHECK_EQ_STR(audio, "2 effect 9\n3 effect 9\n5 play th_x\n");

    RUN replay = {
        .role = RUN_REPLAY,
        .game_dir = root,
        .case_path = case_path,
        .out_dir = replay_dir,
    };
    CHECK(!M_Run(&port, &replay));
    char *report = M_ReadText(replay_dir, "report.ini");
    CHECK(report != nullptr && strstr(report, "audio_events = 3\n") != nullptr);
    CHECK(report != nullptr && strstr(report, "audio_first_diff") == nullptr);
    char *const written = M_ReadText(replay_dir, "audio.txt");
    CHECK_EQ_STR(written, audio);
    Mem_Free(report);

    game.mute_frame = 2;
    CHECK(M_Run(&port, &replay));
    report = M_ReadText(replay_dir, "report.ini");
    CHECK(
        report != nullptr
        && strstr(
               report,
               "audio_first_diff = expected 2 effect 9, actual 3 effect 9\n")
            != nullptr);
    Mem_Free(report);

    // A case without audio.txt compares no events.
    replay.case_path = silent_path;
    CHECK(!M_Run(&port, &replay));
    report = M_ReadText(replay_dir, "report.ini");
    CHECK(report != nullptr && strstr(report, "audio_events = 2\n") != nullptr);
    Mem_Free(report);

    // A port without audio ignores the case's events.
    port.audio = nullptr;
    replay.case_path = case_path;
    CHECK(!M_Run(&port, &replay));
    report = M_ReadText(replay_dir, "report.ini");
    CHECK(report != nullptr && strstr(report, "audio_events") == nullptr);
    Mem_Free(report);

    Mem_Free(written);
    Mem_Free(audio);
    Mem_Free(silent);
    Mem_Free(replay_dir);
    Mem_Free(capture_dir);
    Mem_Free(silent_path);
    Mem_Free(case_path);
    Mem_Free(script);
    Mem_Free(script_dir);
    Mem_Free(root);
}

TEST(a_replay_that_lacks_the_last_audio_event_differs)
{
    char *const root = TestDir_Prepare("driver");
    char *const script_dir = TestDir_Join(root, "script");
    char *const script = TestDir_Join(script_dir, "inputs.txt");
    char *const case_path = TestDir_Join(root, "test.othtc");
    char *const capture_dir = TestDir_Join(root, "capture");
    char *const replay_dir = TestDir_Join(root, "replay");
    M_WriteText(script_dir, "inputs.txt", "input 2 shoot\ninput 5 none\n");
    M_GAME game = { .mute_frame = UINT32_MAX };
    const PORT port = {
        .game = &g_TestGame,
        .context = &game,
        .sample = M_Sample,
        .idle = M_Idle,
        .seed = M_Seed,
        .audio = M_Audio,
    };
    const RUN capture = {
        .role = RUN_CAPTURE,
        .game_dir = root,
        .script = script,
        .case_path = case_path,
        .out_dir = capture_dir,
    };
    CHECK(!M_Run(&port, &capture));
    game.mute_frame = 5;
    const RUN replay = {
        .role = RUN_REPLAY,
        .game_dir = root,
        .case_path = case_path,
        .out_dir = replay_dir,
    };
    CHECK(M_Run(&port, &replay));
    char *const report = M_ReadText(replay_dir, "report.ini");
    CHECK(
        report != nullptr
        && strstr(
               report, "audio_first_diff = expected 5 play th_x, actual none\n")
            != nullptr);
    Mem_Free(report);
    Mem_Free(replay_dir);
    Mem_Free(capture_dir);
    Mem_Free(case_path);
    Mem_Free(script);
    Mem_Free(script_dir);
    Mem_Free(root);
}

TEST(a_staged_path_must_stay_below_the_game_directory)
{
    char *const root = TestDir_Prepare("driver_stage");
    char *const out_dir = TestDir_Join(root, "out");
    char *const script = TestDir_Join(root, "inputs.txt");
    M_WriteText(root, "inputs.txt", "frames 1\n");
    M_GAME game = {};
    const PORT port = { .game = &g_TestGame, .context = &game };
    const char *const paths[] = { "../x", "Save/x", "save//x" };
    for (size_t i = 0; i < ARRAY_SIZE(paths); i++) {
        const RUN capture = {
            .role = RUN_CAPTURE,
            .zip_level = 2,
            .game_dir = root,
            .script = script,
            .case_path = out_dir,
            .out_dir = out_dir,
            .files = { { script, paths[i] } },
            .file_count = 1,
        };
        DRIVER *driver;
        CHECK(!Result_Ignore(Driver_Open(&port, &capture, "native", &driver)));
    }
    Mem_Free(script);
    Mem_Free(out_dir);
    Mem_Free(root);
}

// A failed capture writes no case; a replay cut short, as when its game
// quits, keeps the rows that it ran, with their difference from the case.
TEST(a_failed_run_keeps_only_a_replays_rows)
{
    char *const root = TestDir_Prepare("driver_failed");
    char *const out_dir = TestDir_Join(root, "out");
    char *const case_path = TestDir_Join(root, "failed.othtc");
    char *const script = TestDir_Join(root, "inputs.txt");
    M_WriteText(root, "inputs.txt", "frames 3\n");
    M_GAME game = {};
    const PORT port = {
        .game = &g_TestGame,
        .context = &game,
        .sample = M_Sample,
        .idle = M_Idle,
        .seed = M_Seed,
    };
    const RUN capture = {
        .role = RUN_CAPTURE,
        .zip_level = 2,
        .game_dir = root,
        .script = script,
        .case_path = case_path,
        .out_dir = out_dir,
    };
    DRIVER *driver;
    CHECK(Result_Ignore(Driver_Open(&port, &capture, "native", &driver)));
    Driver_EndCalc(driver);
    CHECK(Result_Ignore(Driver_EndFrame(driver, nullptr)));
    bool differs = true;
    CHECK(Result_Ignore(Driver_Close(driver, false, &differs)));
    CHECK(!differs);
    CHECK(!File_Exists(case_path));
    CHECK(!M_Run(&port, &capture));
    const RUN replay = {
        .role = RUN_REPLAY,
        .game_dir = root,
        .case_path = case_path,
        .out_dir = out_dir,
    };
    CHECK(Result_Ignore(Driver_Open(&port, &replay, "native", &driver)));
    game = (M_GAME) {};
    for (int i = 0; i < 2; i++) {
        Driver_EndCalc(driver);
        CHECK(Result_Ignore(Driver_EndFrame(driver, nullptr)));
        game.frame++;
    }
    differs = false;
    CHECK(Result_Ignore(Driver_Close(driver, false, &differs)));
    CHECK(differs);
    char *const state = TestDir_Join(out_dir, "state.bin");
    CHECK(File_Exists(state));
    char *const report = M_ReadText(out_dir, "report.ini");
    CHECK(report != nullptr && strstr(report, "rows = 2\n") != nullptr);
    const char *const missing =
        "[difference]\nrow = 2\nframe = 2\nmissing = actual\n";
    CHECK(report != nullptr && strstr(report, missing) != nullptr);
    Mem_Free(report);
    Mem_Free(state);
    Mem_Free(script);
    Mem_Free(case_path);
    Mem_Free(out_dir);
    Mem_Free(root);
}

TEST(the_port_files_lie_beneath_the_staged_ones)
{
    char *const root = TestDir_Prepare("driver_port_files");
    char *const out_dir = TestDir_Join(root, "out");
    char *const script = TestDir_Join(root, "inputs.txt");
    M_WriteText(root, "inputs.txt", "frames 1\n");
    static const STAGED_FILE files[] = {
        { "game.cfg", (const uint8_t *)"port", 4 },
        { "other.cfg", (const uint8_t *)"other", 5 },
    };
    M_GAME game = {};
    const PORT port = {
        .game = &g_TestGame,
        .context = &game,
        .files = files,
        .file_count = ARRAY_SIZE(files),
    };
    const RUN capture = {
        .role = RUN_CAPTURE,
        .zip_level = 2,
        .game_dir = root,
        .script = script,
        .case_path = out_dir,
        .out_dir = out_dir,
        .files = { { script, "game.cfg" } },
        .file_count = 1,
    };
    DRIVER *driver;
    CHECK(Result_Ignore(Driver_Open(&port, &capture, "native", &driver)));
    VFS *const vfs = Vfs_Create(&g_HeapAllocator);
    Driver_MountStaged(driver, vfs);
    READER file;
    CHECK(Result_Ignore(Vfs_Open(vfs, "game.cfg", VFS_IN_MEMORY, &file)));
    CHECK_EQ_INT(Reader_Remaining(&file), 9);
    Reader_Close(&file);
    CHECK(Result_Ignore(Vfs_Open(vfs, "other.cfg", VFS_IN_MEMORY, &file)));
    CHECK_EQ_INT(Reader_Remaining(&file), 5);
    Reader_Close(&file);
    Vfs_Destroy(vfs);
    bool differs;
    Result_Ignore(Driver_Close(driver, false, &differs));
    Mem_Free(script);
    Mem_Free(out_dir);
    Mem_Free(root);
}

TEST(the_overlay_serves_the_staged_files_and_takes_the_writes)
{
    char *const root = TestDir_Prepare("driver_overlay");
    char *const out_dir = TestDir_Join(root, "out");
    char *const work = TestDir_Join(out_dir, "work");
    char *const script = TestDir_Join(root, "inputs.txt");
    M_WriteText(root, "inputs.txt", "frames 1\n");
    M_GAME game = {};
    const PORT port = { .game = &g_TestGame, .context = &game };
    const RUN capture = {
        .role = RUN_CAPTURE,
        .zip_level = 2,
        .game_dir = root,
        .script = script,
        .case_path = out_dir,
        .out_dir = out_dir,
        .files = { { script, "save/a/x.txt" } },
        .file_count = 1,
    };
    DRIVER *driver;
    CHECK(Result_Ignore(Driver_Open(&port, &capture, "native", &driver)));
    size_t count;
    const STAGED_FILE *const staged = Driver_Staged(driver, &count);
    CHECK_EQ_INT(count, 1);
    CHECK_EQ_STR(staged[0].path, "save/a/x.txt");
    VFS *const vfs = Vfs_Create(&g_HeapAllocator);
    Driver_MountStaged(driver, vfs);
    CHECK(Result_Ignore(Driver_MountWork(driver, vfs)));
    READER file;
    CHECK(Result_Ignore(Vfs_Open(vfs, "Save/A/X.txt", VFS_IN_MEMORY, &file)));
    CHECK_EQ_INT(Reader_Remaining(&file), 9);
    Reader_Close(&file);
    CHECK(Result_Ignore(Vfs_Write(vfs, "save/y.txt", "y", 1)));
    Vfs_Destroy(vfs);
    char *const written = M_ReadText(work, "save/y.txt");
    CHECK_EQ_STR(written, "y");
    bool differs;
    Result_Ignore(Driver_Close(driver, true, &differs));
    Mem_Free(written);
    Mem_Free(script);
    Mem_Free(work);
    Mem_Free(out_dir);
    Mem_Free(root);
}

// Parses args, which end at nullptr, into run.
static bool M_Parse(char **const args, ARENA *const arena, RUN *const run)
{
    int argc = 0;
    while (args[argc] != nullptr) {
        argc++;
    }
    bool help;
    return Result_Ignore(Run_Parse("test", argc, args, arena, run, &help));
}

TEST(a_command_line_gives_every_option)
{
    char *args[] = {
        "test",       "capture", "/c.othtc", "--data",     "/g",
        "--out",      "/o",      "--script", "/s.txt",     "--file",
        "/x/a=b.rpy", "--file",  "/y=c/d",   "--headless", nullptr,
    };
    ARENA arena;
    Arena_Create(&arena, "test", M_ARENA_SIZE);
    RUN run;
    CHECK(M_Parse(args, &arena, &run));
    CHECK_EQ_INT(run.role, RUN_CAPTURE);
    CHECK(run.headless);
    CHECK_EQ_STR(run.game_dir, "/g");
    CHECK_EQ_STR(run.case_path, "/c.othtc");
    CHECK_EQ_INT(run.file_count, 2);
    CHECK_EQ_STR(run.files[0].file, "/x/a");
    CHECK_EQ_STR(run.files[0].path, "b.rpy");
    CHECK_EQ_STR(run.files[1].path, "c/d");
    char *replay[] = {
        "test", "replay",  "/c.othtc",          "--data", "/g", "--out",
        "/o",   "--shots", "100,200,every:600", nullptr,
    };
    CHECK(M_Parse(replay, &arena, &run));
    CHECK_EQ_INT(run.role, RUN_REPLAY);
    CHECK(run.against_dir == nullptr);
    CHECK_EQ_INT(run.shots.frames.count, 2);
    CHECK_EQ_INT(run.shots.every, 600);
    Arena_Free(&arena);
}

TEST(a_run_dumps_the_draws_of_one_frame_on_request)
{
    char *args[] = {
        "test", "replay", "/c.othtc", "--data", "/g", "--out", "/o", nullptr,
    };
    char *dump[] = {
        "test",  "replay", "/c.othtc",     "--data", "/g",
        "--out", "/o",     "--dump-draws", "0",      nullptr,
    };
    ARENA arena;
    Arena_Create(&arena, "test", M_ARENA_SIZE);
    RUN run = {};
    CHECK(M_Parse(args, &arena, &run));
    CHECK(!run.dump_draws);
    CHECK(M_Parse(dump, &arena, &run));
    CHECK(run.dump_draws);
    CHECK_EQ_INT(run.dump_frame, 0);
    Arena_Free(&arena);
}

TEST(fast_capture_requires_a_script)
{
    char *args[] = {
        "test",     "capture", "/c.othtc", "--data",  "/g",  "--out", "/o",
        "--script", "/s.txt",  "--fast",   "--shots", "100", nullptr,
    };
    ARENA arena;
    Arena_Create(&arena, "test", M_ARENA_SIZE);
    RUN run = {};
    CHECK(M_Parse(args, &arena, &run));
    CHECK_EQ_INT(run.role, RUN_CAPTURE);
    CHECK(run.fast);
    CHECK_EQ_INT(run.shots.frames.count, 1);
    char *live[] = {
        "test",  "capture", "/c.othtc", "--data", "/g",
        "--out", "/o",      "--live",   "--fast", nullptr,
    };
    CHECK(!M_Parse(live, &arena, &run));
    Arena_Free(&arena);
}

TEST(a_replay_against_another_run_differs_by_its_shots)
{
    char *const root = TestDir_Prepare("driver_against");
    char *const script = TestDir_Join(root, "inputs.txt");
    char *const case_path = TestDir_Join(root, "against.othtc");
    char *const capture_dir = TestDir_Join(root, "capture");
    char *const first = TestDir_Join(root, "first");
    char *const second = TestDir_Join(root, "second");
    M_WriteText(root, "inputs.txt", "input 2 shoot\ninput 5 none\n");
    M_GAME game = {};
    const PORT port = {
        .game = &g_TestGame,
        .context = &game,
        .sample = M_Sample,
        .idle = M_Idle,
        .seed = M_Seed,
    };
    const RUN capture = {
        .role = RUN_CAPTURE,
        .zip_level = 2,
        .game_dir = root,
        .script = script,
        .case_path = case_path,
        .out_dir = capture_dir,
    };
    CHECK(!M_Run(&port, &capture));
    char *args[] = {
        "test", "replay",  case_path, "--data",    root, "--out",
        first,  "--shots", "1,4",     "--against", "",   nullptr,
    };
    ARENA arena;
    Arena_Create(&arena, "test", M_ARENA_SIZE);
    RUN replay;
    args[9] = nullptr;
    CHECK(M_Parse(args, &arena, &replay));
    CHECK(!M_Run(&port, &replay));

    args[6] = second;
    args[9] = "--against";
    args[10] = first;
    CHECK(M_Parse(args, &arena, &replay));
    CHECK(!M_Run(&port, &replay));
    char *const same = M_ReadText(second, "report.ini");
    CHECK(same != nullptr && strstr(same, "different_shots = 0") != nullptr);

    game.shade = 1;
    CHECK(M_Run(&port, &replay));
    char *const report = M_ReadText(second, "report.ini");
    CHECK(report != nullptr && strstr(report, "[difference]") == nullptr);
    CHECK(
        report != nullptr && strstr(report, "different_shots = 2") != nullptr);
    char *const xor = TestDir_Join(second, "xor/000004.png");
    CHECK(File_Exists(xor));

    Mem_Free(xor);
    Mem_Free(report);
    Mem_Free(same);
    Arena_Free(&arena);
    Mem_Free(second);
    Mem_Free(first);
    Mem_Free(capture_dir);
    Mem_Free(case_path);
    Mem_Free(script);
    Mem_Free(root);
}

TEST(a_lockstep_replay_reports_the_pairs_that_differ)
{
    char *const root = TestDir_Prepare("driver_lockstep");
    char *const script = TestDir_Join(root, "inputs.txt");
    char *const case_path = TestDir_Join(root, "lockstep.othtc");
    char *const capture_dir = TestDir_Join(root, "capture");
    char *const native_dir = TestDir_Join(root, "native");
    char *const retail_dir = TestDir_Join(root, "retail");
    char *const ring_path = TestDir_Join(root, "ring.bin");
    M_WriteText(root, "inputs.txt", "input 2 shoot\ninput 5 none\n");
    M_GAME game = {};
    const PORT port = {
        .game = &g_TestGame,
        .context = &game,
        .sample = M_Sample,
        .idle = M_Idle,
        .seed = M_Seed,
        .run_skipped_calcs = M_RunSkippedCalcs,
    };
    const RUN capture = {
        .role = RUN_CAPTURE,
        .game_dir = root,
        .script = script,
        .case_path = case_path,
        .out_dir = capture_dir,
    };
    CHECK(!M_Run(&port, &capture));
    // Publishes a full ring whose frame 2 differs by 9 in one channel and
    // frame 3 by 1, which the tolerance takes as equal, and whose frame 1
    // follows 7 skipped calcs.
    const FRAME_RING_LIMITS limits = { .start_ms = 1000, .stall_ms = 1000 };
    FRAME_RING *writer;
    CHECK(Result_Ignore(
        FrameRing_Open(ring_path, FRAME_RING_WRITER, 4, 2, limits, &writer)));
    IMAGE frame = Image_Create(4, 2, &g_HeapAllocator);
    const uint8_t marks[] = { 0, 0, 9, 1 };
    for (size_t i = 0; i < ARRAY_SIZE(marks); i++) {
        frame.pixels[5] = marks[i];
        const uint32_t skipped_calcs = i == 1 ? 7 : 0;
        bool ended = true;
        const RESULT published =
            FrameRing_Publish(writer, &frame, skipped_calcs, &ended);
        CHECK(Result_Ignore(published) && !ended);
    }
    Image_Free(&frame);
    char *args[] = {
        "test",     "replay",          case_path, "--data",  root,
        "--out",    native_dir,        "--ring",  ring_path, "--ring-out",
        retail_dir, "--stop-at-first", nullptr,
    };
    ARENA arena;
    Arena_Create(&arena, "test", M_ARENA_SIZE);
    RUN replay;
    CHECK(M_Parse(args, &arena, &replay));
    CHECK(M_Run(&port, &replay));
    FrameRing_Close(writer, true);
    CHECK_EQ_INT(game.skipped_calcs[0], 0);
    CHECK_EQ_INT(game.skipped_calcs[1], 7);
    CHECK_EQ_INT(game.skipped_calcs[2], 0);
    char *const report = M_ReadText(native_dir, "report.ini");
    CHECK(report != nullptr);
    const char *const lines[] = {
        "[lockstep]\ntolerance = 1\nframes = 3\ndifferent_frames = 1\n"
        "first_different_frame = 2\nwritten_pairs = 1\nmax_delta = 9\n"
        "different_pixels = 1\n"
        "box = 1,0,2,1\n",
    };
    CHECK(report != nullptr && strstr(report, lines[0]) != nullptr);
    char *const tsv = M_ReadText(native_dir, "shots.tsv");
    CHECK_EQ_STR(
        tsv, "frame\tdifferent_pixels\tmax_delta\ttotal_delta\n2\t1\t9\t9\n");
    char *const frames = M_ReadText(native_dir, "frames.tsv");
    CHECK_EQ_STR(
        frames,
        "frame\tdifferent_pixels\tmax_delta\ttotal_delta\tleft\ttop\tright"
        "\tbottom\n2\t1\t9\t9\t1\t0\t2\t1\n");
    char *const theirs = TestDir_Join(retail_dir, "shots/000002.png");
    CHECK(File_Exists(theirs));

    Mem_Free(theirs);
    Mem_Free(frames);
    Mem_Free(tsv);
    Mem_Free(report);
    Arena_Free(&arena);
    Mem_Free(ring_path);
    Mem_Free(retail_dir);
    Mem_Free(native_dir);
    Mem_Free(capture_dir);
    Mem_Free(case_path);
    Mem_Free(script);
    Mem_Free(root);
}

TEST(a_sampled_lockstep_replay_compares_and_draws_only_its_frames)
{
    char *const root = TestDir_Prepare("driver_lockstep_sample");
    char *const script = TestDir_Join(root, "inputs.txt");
    char *const case_path = TestDir_Join(root, "lockstep.othtc");
    char *const capture_dir = TestDir_Join(root, "capture");
    char *const native_dir = TestDir_Join(root, "native");
    char *const ring_path = TestDir_Join(root, "ring.bin");
    M_WriteText(root, "inputs.txt", "input 2 shoot\ninput 5 none\n");
    M_GAME game = {};
    const PORT port = {
        .game = &g_TestGame,
        .context = &game,
        .sample = M_Sample,
        .idle = M_Idle,
        .seed = M_Seed,
        .request_full_repaint = M_RequestFullRepaint,
    };
    const RUN capture = {
        .role = RUN_CAPTURE,
        .game_dir = root,
        .script = script,
        .case_path = case_path,
        .out_dir = capture_dir,
    };
    CHECK(!M_Run(&port, &capture));
    // Publishes only the sampled frames 2 and 5, the second off by 9.
    const FRAME_RING_LIMITS limits = { .start_ms = 1000, .stall_ms = 1000 };
    FRAME_RING *writer;
    CHECK(Result_Ignore(
        FrameRing_Open(ring_path, FRAME_RING_WRITER, 4, 2, limits, &writer)));
    IMAGE frame = Image_Create(4, 2, &g_HeapAllocator);
    const uint8_t marks[] = { 0, 9 };
    for (size_t i = 0; i < ARRAY_SIZE(marks); i++) {
        frame.pixels[5] = marks[i];
        bool ended = true;
        CHECK(
            Result_Ignore(FrameRing_Publish(writer, &frame, 0, &ended))
            && !ended);
    }
    Image_Free(&frame);
    char *args[] = {
        "test",   "replay",  case_path, "--data", root,     "--out", native_dir,
        "--ring", ring_path, "--shots", "2,5",    "--fast", nullptr,
    };
    ARENA arena;
    Arena_Create(&arena, "test", M_ARENA_SIZE);
    RUN replay;
    CHECK(M_Parse(args, &arena, &replay));
    CHECK(M_Run(&port, &replay));
    FrameRing_Close(writer, true);
    // Draws only frames 1, 2, 4 and 5, from a full repaint at 1 and 4.
    CHECK_EQ_INT(game.repaints, 0x12);
    char *const report = M_ReadText(native_dir, "report.ini");
    const char *const lines =
        "frames = 2\nsample = 2,5\ndifferent_frames = 1\n"
        "first_different_frame = 5\n";
    CHECK(report != nullptr && strstr(report, lines) != nullptr);
    char *const frames = M_ReadText(native_dir, "frames.tsv");
    CHECK_EQ_STR(
        frames,
        "frame\tdifferent_pixels\tmax_delta\ttotal_delta\tleft\ttop\tright"
        "\tbottom\n5\t1\t9\t9\t1\t0\t2\t1\n");

    Mem_Free(frames);
    Mem_Free(report);
    Arena_Free(&arena);
    Mem_Free(ring_path);
    Mem_Free(native_dir);
    Mem_Free(capture_dir);
    Mem_Free(case_path);
    Mem_Free(script);
    Mem_Free(root);
}

// Writes the stored frame of a 4x2 screen whose byte 5 is mark.
static void M_WriteStored(
    const char *const dir, const uint32_t frame, const uint8_t mark)
{
    IMAGE image = Image_Create(4, 2, &g_HeapAllocator);
    image.pixels[5] = mark;
    char *const path = Compare_ShotPath(&g_HeapAllocator, dir, "shots", frame);
    WRITER writer;
    CHECK(Result_Ignore(Writer_OpenFile(&writer, path)));
    Image_EncodePng(&image, &writer);
    CHECK(Result_Ignore(Writer_Close(&writer)));
    Mem_Free(path);
    Image_Free(&image);
}

TEST(a_stored_replay_compares_with_the_stored_frames)
{
    char *const root = TestDir_Prepare("driver_stored");
    char *const script = TestDir_Join(root, "inputs.txt");
    char *const case_path = TestDir_Join(root, "stored.othtc");
    char *const capture_dir = TestDir_Join(root, "capture");
    char *const stored_dir = TestDir_Join(root, "stored");
    char *const stored_shots = TestDir_Join(stored_dir, "shots");
    char *const native_dir = TestDir_Join(root, "native");
    char *const retail_dir = TestDir_Join(root, "retail");
    M_WriteText(root, "inputs.txt", "input 2 shoot\ninput 5 none\n");
    M_GAME game = {};
    const PORT port = {
        .game = &g_TestGame,
        .context = &game,
        .sample = M_Sample,
        .idle = M_Idle,
        .seed = M_Seed,
    };
    const RUN capture = {
        .role = RUN_CAPTURE,
        .game_dir = root,
        .script = script,
        .case_path = case_path,
        .out_dir = capture_dir,
    };
    CHECK(!M_Run(&port, &capture));
    // Stores frames 2 and 5, the second off by 9.
    CHECK(Result_Ignore(File_MakeDir(stored_dir)));
    CHECK(Result_Ignore(File_MakeDir(stored_shots)));
    M_WriteStored(stored_dir, 2, 0);
    M_WriteStored(stored_dir, 5, 9);
    char *args[] = {
        "test",     "replay",   case_path,  "--data",   root,
        "--out",    native_dir, "--stored", stored_dir, "--ring-out",
        retail_dir, "--shots",  "2,5",      "--fast",   nullptr,
    };
    ARENA arena;
    Arena_Create(&arena, "test", M_ARENA_SIZE);
    RUN replay;
    CHECK(M_Parse(args, &arena, &replay));
    CHECK(M_Run(&port, &replay));
    char *const report = M_ReadText(native_dir, "report.ini");
    const char *const lines =
        "frames = 2\nsample = 2,5\ndifferent_frames = 1\n"
        "first_different_frame = 5\n";
    CHECK(report != nullptr && strstr(report, lines) != nullptr);
    char *const frames = M_ReadText(native_dir, "frames.tsv");
    CHECK_EQ_STR(
        frames,
        "frame\tdifferent_pixels\tmax_delta\ttotal_delta\tleft\ttop\tright"
        "\tbottom\n5\t1\t9\t9\t1\t0\t2\t1\n");
    char *const theirs = TestDir_Join(retail_dir, "shots/000005.png");
    CHECK(File_Exists(theirs));

    Mem_Free(theirs);
    Mem_Free(frames);
    Mem_Free(report);
    Arena_Free(&arena);
    Mem_Free(retail_dir);
    Mem_Free(native_dir);
    Mem_Free(stored_shots);
    Mem_Free(stored_dir);
    Mem_Free(capture_dir);
    Mem_Free(case_path);
    Mem_Free(script);
    Mem_Free(root);
}

TEST(a_replay_writes_its_skipped_calcs_and_a_native_one_runs_them)
{
    char *const root = TestDir_Prepare("driver_calcs");
    char *const script = TestDir_Join(root, "inputs.txt");
    char *const case_path = TestDir_Join(root, "calcs.othtc");
    char *const capture_dir = TestDir_Join(root, "capture");
    char *const retail_dir = TestDir_Join(root, "retail");
    char *const native_dir = TestDir_Join(root, "native");
    char *const calcs_path = TestDir_Join(root, "calcs.txt");
    M_WriteText(root, "inputs.txt", "input 2 shoot\ninput 5 none\n");
    M_GAME game = {};
    const PORT port = {
        .game = &g_TestGame,
        .context = &game,
        .sample = M_Sample,
        .idle = M_Idle,
        .seed = M_Seed,
        .run_skipped_calcs = M_RunSkippedCalcs,
    };
    const RUN capture = {
        .role = RUN_CAPTURE,
        .game_dir = root,
        .script = script,
        .case_path = case_path,
        .out_dir = capture_dir,
    };
    CHECK(!M_Run(&port, &capture));
    char *retail_args[] = {
        "test",  "replay",   case_path, "--data",   root,
        "--out", retail_dir, "--calcs", calcs_path, nullptr,
    };
    ARENA arena;
    Arena_Create(&arena, "test", M_ARENA_SIZE);
    RUN retail;
    CHECK(M_Parse(retail_args, &arena, &retail));
    game.skips[1] = 3;
    game.skips[4] = 2;
    CHECK(!M_RunOn(&port, &retail, "retail"));
    char *const calcs = M_ReadText(root, "calcs.txt");
    CHECK_EQ_STR(calcs, "# frame calcs\n1 3\n4 2\n");
    char *native_args[] = {
        "test",  "replay",   case_path, "--data",   root,
        "--out", native_dir, "--calcs", calcs_path, nullptr,
    };
    RUN native;
    CHECK(M_Parse(native_args, &arena, &native));
    memset(game.skips, 0, sizeof(game.skips));
    CHECK(!M_Run(&port, &native));
    const uint32_t expected[10] = { [1] = 3, [4] = 2 };
    for (size_t i = 0; i < ARRAY_SIZE(expected); i++) {
        CHECK_EQ_INT(game.skipped_calcs[i], expected[i]);
    }

    Mem_Free(calcs);
    Arena_Free(&arena);
    Mem_Free(calcs_path);
    Mem_Free(native_dir);
    Mem_Free(retail_dir);
    Mem_Free(capture_dir);
    Mem_Free(case_path);
    Mem_Free(script);
    Mem_Free(root);
}

TEST(a_command_line_must_fit_its_role)
{
    char *missing[] = { "test", "capture", "/c", "--data", "/g", nullptr };
    char *no_script[] = {
        "test", "capture", "/c", "--data", "/g", "--out", "/o", nullptr,
    };
    char *live_replay[] = {
        "test",  "replay", "/c",     "--data", "/g",
        "--out", "/o",     "--live", nullptr,
    };
    char *headless_live[] = {
        "test",  "capture", "/c",     "--data",     "/g",
        "--out", "/o",      "--live", "--headless", nullptr,
    };
    char *capture_fast[] = {
        "test",  "capture", "/c",     "--data", "/g",
        "--out", "/o",      "--live", "--fast", nullptr,
    };
    char *bad_file[] = {
        "test", "capture", "/c",     "--data", "/g",    "--out",
        "/o",   "--live",  "--file", "x",      nullptr,
    };
    char **const lines[] = {
        missing, no_script, live_replay, headless_live, capture_fast, bad_file,
    };
    for (size_t i = 0; i < ARRAY_SIZE(lines); i++) {
        ARENA arena;
        Arena_Create(&arena, "test", M_ARENA_SIZE);
        RUN run;
        CHECK(!M_Parse(lines[i], &arena, &run));
        Arena_Free(&arena);
    }
}

TEST(a_case_of_another_version_fails)
{
    char *const root = TestDir_Prepare("driver_reject");
    char *const script_dir = TestDir_Join(root, "script");
    char *const script = TestDir_Join(script_dir, "inputs.txt");
    char *const capture_dir = TestDir_Join(root, "capture");
    char *const case_path = TestDir_Join(root, "test.othtc");
    char *const replay_dir = TestDir_Join(root, "replay");
    M_WriteText(script_dir, "inputs.txt", "frames 2\n");
    HARNESS_GAME other = g_TestGame;
    other.version = "0.9";
    M_GAME game = {};
    PORT port = {
        .game = &other,
        .context = &game,
        .sample = M_Sample,
        .idle = M_Idle,
        .seed = M_Seed,
    };
    const RUN capture = {
        .role = RUN_CAPTURE,
        .zip_level = 2,
        .game_dir = root,
        .script = script,
        .case_path = case_path,
        .out_dir = capture_dir,
    };
    CHECK(!M_Run(&port, &capture));

    port.game = &g_TestGame;
    const RUN replay = {
        .role = RUN_REPLAY,
        .game_dir = root,
        .case_path = case_path,
        .out_dir = replay_dir,
    };
    DRIVER *driver;
    CHECK(!Result_Ignore(Driver_Open(&port, &replay, "native", &driver)));
    Mem_Free(replay_dir);
    Mem_Free(case_path);
    Mem_Free(capture_dir);
    Mem_Free(script);
    Mem_Free(script_dir);
    Mem_Free(root);
}

// Opens a run of role on case_path, from script for a capture, into out
// under root, and returns whether it opens and pins its clock.
static bool M_OpenPinned(
    const char *const root, const RUN_ROLE role, const char *const script,
    const char *const case_path, const bool flag, bool *const pinned)
{
    char *const out = TestDir_Join(root, "open");
    M_GAME game = {};
    const PORT port = {
        .game = &g_TestGame,
        .context = &game,
        .sample = M_Sample,
        .idle = M_Idle,
        .seed = M_Seed,
    };
    const RUN run = {
        .role = role,
        .game_dir = root,
        .script = script,
        .case_path = case_path,
        .out_dir = out,
        .pinned_clock = flag,
    };
    DRIVER *driver;
    const bool opened =
        Result_Ignore(Driver_Open(&port, &run, "dosbox", &driver));
    if (opened) {
        *pinned = Driver_IsClockPinned(driver);
        bool differs;
        CHECK(Result_Ignore(Driver_Close(driver, false, &differs)));
    }
    Mem_Free(out);
    return opened;
}

TEST(a_case_keeps_its_clock_and_replays_on_it)
{
    char *const root = TestDir_Prepare("driver_clock");
    char *const script_dir = TestDir_Join(root, "script");
    char *const plain = TestDir_Join(script_dir, "plain.txt");
    char *const emulated = TestDir_Join(script_dir, "emulated.txt");
    char *const pinned_script = TestDir_Join(script_dir, "pinned.txt");
    char *const plain_case = TestDir_Join(root, "plain.othtc");
    char *const pinned_case = TestDir_Join(root, "pinned.othtc");
    char *const capture_dir = TestDir_Join(root, "capture");
    char *const pinned_dir = TestDir_Join(root, "pinned");
    M_WriteText(script_dir, "plain.txt", "frames 2\n");
    M_WriteText(script_dir, "emulated.txt", "backend clock emulated\n");
    M_WriteText(script_dir, "pinned.txt", "backend clock pinned\nframes 2\n");
    M_GAME game = {};
    const PORT port = {
        .game = &g_TestGame,
        .context = &game,
        .sample = M_Sample,
        .idle = M_Idle,
        .seed = M_Seed,
    };
    RUN capture = {
        .role = RUN_CAPTURE,
        .zip_level = 2,
        .game_dir = root,
        .script = plain,
        .case_path = plain_case,
        .out_dir = capture_dir,
    };
    CHECK(!M_Run(&port, &capture));
    char *text = M_ReadEntry(plain_case, "case.ini");
    CHECK(strstr(text, "[backend]") == nullptr);
    Mem_Free(text);
    capture.case_path = pinned_case;
    capture.pinned_clock = true;
    capture.out_dir = pinned_dir;
    CHECK(!M_Run(&port, &capture));
    text = M_ReadEntry(pinned_case, "case.ini");
    CHECK(strstr(text, "[backend]\nclock = pinned\n") != nullptr);
    Mem_Free(text);

    bool pinned = false;
    CHECK(M_OpenPinned(root, RUN_REPLAY, nullptr, pinned_case, false, &pinned));
    CHECK(pinned);
    CHECK(M_OpenPinned(root, RUN_REPLAY, nullptr, pinned_case, true, &pinned));
    CHECK(pinned);
    CHECK(M_OpenPinned(root, RUN_REPLAY, nullptr, plain_case, false, &pinned));
    CHECK(!pinned);
    CHECK(!M_OpenPinned(root, RUN_REPLAY, nullptr, plain_case, true, &pinned));
    CHECK(M_OpenPinned(
        root, RUN_CAPTURE, pinned_script, plain_case, false, &pinned));
    CHECK(pinned);
    CHECK(
        !M_OpenPinned(root, RUN_CAPTURE, emulated, plain_case, true, &pinned));
    Mem_Free(pinned_dir);
    Mem_Free(capture_dir);
    Mem_Free(pinned_case);
    Mem_Free(plain_case);
    Mem_Free(pinned_script);
    Mem_Free(emulated);
    Mem_Free(plain);
    Mem_Free(script_dir);
    Mem_Free(root);
}

// Opens a replay of case_path with mods and patches_dir, and returns
// whether it opens, with its mods in out.
static bool M_OpenMods(
    const char *const root, const char *const case_path, const char *const mods,
    const char *const patches_dir, char out[BACKEND_MODS_SIZE])
{
    char *const out_dir = TestDir_Join(root, "open");
    M_GAME game = {};
    const PORT port = {
        .game = &g_TestGame,
        .context = &game,
        .sample = M_Sample,
        .idle = M_Idle,
        .seed = M_Seed,
    };
    const RUN run = {
        .role = RUN_REPLAY,
        .game_dir = root,
        .case_path = case_path,
        .out_dir = out_dir,
        .mods = mods,
        .patches_dir = patches_dir,
    };
    DRIVER *driver;
    const bool opened =
        Result_Ignore(Driver_Open(&port, &run, "native", &driver));
    if (opened) {
        snprintf(out, BACKEND_MODS_SIZE, "%s", Driver_Mods(driver));
        bool differs;
        CHECK(Result_Ignore(Driver_Close(driver, false, &differs)));
    }
    Mem_Free(out_dir);
    return opened;
}

TEST(a_case_keeps_its_mods_and_needs_their_folder)
{
    char *const root = TestDir_Prepare("driver_mods");
    char *const script = TestDir_Join(root, "plain.txt");
    char *const case_path = TestDir_Join(root, "mods.othtc");
    char *const capture_dir = TestDir_Join(root, "capture");
    M_WriteText(root, "plain.txt", "frames 2\n");
    M_GAME game = {};
    const PORT port = {
        .game = &g_TestGame,
        .context = &game,
        .sample = M_Sample,
        .idle = M_Idle,
        .seed = M_Seed,
    };
    const RUN capture = {
        .role = RUN_CAPTURE,
        .zip_level = 2,
        .game_dir = root,
        .script = script,
        .case_path = case_path,
        .out_dir = capture_dir,
        .mods = "en",
        .patches_dir = root,
    };
    CHECK(!M_Run(&port, &capture));
    char *const text = M_ReadEntry(case_path, "case.ini");
    CHECK(strstr(text, "[backend]\npatches = en\n") != nullptr);
    Mem_Free(text);

    char mods[BACKEND_MODS_SIZE] = "";
    CHECK(!M_OpenMods(root, case_path, nullptr, nullptr, mods));
    CHECK(M_OpenMods(root, case_path, nullptr, root, mods));
    CHECK_EQ_STR(mods, "en");
    CHECK(M_OpenMods(root, case_path, "en", root, mods));
    CHECK(!M_OpenMods(root, case_path, "de", root, mods));
    Mem_Free(capture_dir);
    Mem_Free(case_path);
    Mem_Free(script);
    Mem_Free(root);
}

// Returns whether run opens.
static bool M_Opens(const RUN *const run)
{
    M_GAME game = {};
    const PORT port = {
        .game = &g_TestGame,
        .context = &game,
        .sample = M_Sample,
        .idle = M_Idle,
        .seed = M_Seed,
    };
    DRIVER *driver;
    const bool opened =
        Result_Ignore(Driver_Open(&port, run, "native", &driver));
    if (opened) {
        bool differs;
        CHECK(Result_Ignore(Driver_Close(driver, false, &differs)));
    }
    return opened;
}

TEST(a_case_keeps_its_cycles_and_runs_only_at_them)
{
    char *const root = TestDir_Prepare("driver_cycles");
    char *const script = TestDir_Join(root, "fast.txt");
    char *const case_path = TestDir_Join(root, "fast.othtc");
    char *const capture_dir = TestDir_Join(root, "capture");
    char *const replay_dir = TestDir_Join(root, "replay");
    M_WriteText(root, "fast.txt", "frames 2\nbackend cycles 1000000\n");
    M_GAME game = {};
    const PORT port = {
        .game = &g_TestGame,
        .context = &game,
        .sample = M_Sample,
        .idle = M_Idle,
        .seed = M_Seed,
    };
    RUN capture = {
        .role = RUN_CAPTURE,
        .zip_level = 2,
        .game_dir = root,
        .script = script,
        .case_path = case_path,
        .out_dir = capture_dir,
    };
    CHECK(!M_Opens(&capture));
    capture.cycles = "1000000";
    CHECK(!M_Run(&port, &capture));
    char *const text = M_ReadEntry(case_path, "case.ini");
    CHECK(strstr(text, "[backend]\ncycles = 1000000\n") != nullptr);
    Mem_Free(text);

    RUN replay = {
        .role = RUN_REPLAY,
        .game_dir = root,
        .case_path = case_path,
        .out_dir = replay_dir,
    };
    CHECK(!M_Opens(&replay));
    replay.cycles = "100000";
    CHECK(!M_Opens(&replay));
    replay.cycles = "1000000";
    CHECK(M_Opens(&replay));
    Mem_Free(replay_dir);
    Mem_Free(capture_dir);
    Mem_Free(case_path);
    Mem_Free(script);
    Mem_Free(root);
}

// Runs eight frames and returns the ones that draw, one bit each.
static uint32_t M_DrawFrames(const PORT *const port, const RUN *const run)
{
    DRIVER *driver;
    CHECK(Result_Ignore(Driver_Open(port, run, "native", &driver)));
    M_GAME *const game = port->context;
    *game = (M_GAME) {};
    IMAGE screen = Image_Create(4, 2, &g_HeapAllocator);
    uint32_t draws = 0;
    while (!Driver_Done(driver) && game->frame < 8) {
        game->score += Driver_Buttons(driver, 0);
        Driver_EndCalc(driver);
        Driver_Fps(driver, (FPS) { game->frame >= 3, 60.0f });
        draws |= Driver_WantsDraw(driver) ? 1u << game->frame : 0;
        CHECK(Result_Ignore(Driver_EndFrame(
            driver, Driver_WantsShot(driver) ? &screen : nullptr)));
        game->frame++;
    }
    Image_Free(&screen);
    bool differs;
    CHECK(Result_Ignore(Driver_Close(driver, true, &differs)));
    CHECK(!differs);
    return draws;
}

// Replays the case with screenshots of shots and returns its draw mask.
static uint32_t M_Draws(
    const PORT *const port, const char *const case_path,
    const char *const out_dir, const bool headless, const bool fast,
    const uint32_t shots)
{
    RUN replay = {
        .role = RUN_REPLAY,
        .game_dir = out_dir,
        .case_path = case_path,
        .out_dir = out_dir,
        .headless = headless,
        .fast = fast,
    };
    Array_Create(&replay.shots.frames, &g_HeapAllocator);
    for (uint32_t frame = 0; frame < 32; frame++) {
        if ((shots >> frame & 1) != 0) {
            Array_Append(&replay.shots.frames, frame);
        }
    }
    const uint32_t draws = M_DrawFrames(port, &replay);
    Array_Free(&replay.shots.frames);
    return draws;
}

TEST(a_capture_draws_only_through_its_last_finite_shot)
{
    char *const root = TestDir_Prepare("driver_capture_draws");
    char *const script = TestDir_Join(root, "inputs.txt");
    char *const case_path = TestDir_Join(root, "draws.othtc");
    char *const out_dir = TestDir_Join(root, "out");
    M_WriteText(root, "inputs.txt", "frames 8\n");
    M_GAME game = {};
    const PORT port = {
        .game = &g_TestGame,
        .context = &game,
        .sample = M_Sample,
        .idle = M_Idle,
        .seed = M_Seed,
    };
    RUN capture = {
        .role = RUN_CAPTURE,
        .game_dir = root,
        .script = script,
        .case_path = case_path,
        .out_dir = out_dir,
    };
    Array_Create(&capture.shots.frames, &g_HeapAllocator);
    Array_Append(&capture.shots.frames, 1u);
    Array_Append(&capture.shots.frames, 4u);
    CHECK_EQ_INT(M_DrawFrames(&port, &capture), 0x1f);
    char *const manifest = M_ReadEntry(case_path, "case.ini");
    CHECK(manifest != nullptr && strstr(manifest, "frames = 8") != nullptr);
    CHECK(manifest != nullptr && strstr(manifest, "rows = 8") != nullptr);
    Mem_Free(manifest);
    capture.shots.every = 3;
    CHECK_EQ_INT(M_DrawFrames(&port, &capture), 0xff);
    capture.shots.every = 0;
    capture.live = true;
    capture.script = nullptr;
    CHECK_EQ_INT(M_DrawFrames(&port, &capture), 0xff);
    capture.live = false;
    capture.script = script;
    Array_Clear(&capture.shots.frames);
    CHECK_EQ_INT(M_DrawFrames(&port, &capture), 0xff);
    Array_Free(&capture.shots.frames);
    Mem_Free(out_dir);
    Mem_Free(case_path);
    Mem_Free(script);
    Mem_Free(root);
}

TEST(a_replay_draws_only_before_its_shots)
{
    char *const root = TestDir_Prepare("driver_draws");
    char *const script = TestDir_Join(root, "inputs.txt");
    char *const case_path = TestDir_Join(root, "draws.othtc");
    char *const out_dir = TestDir_Join(root, "out");
    M_WriteText(root, "inputs.txt", "input 2 shoot\ninput 5 none\n");
    M_GAME game = {};
    const PORT port = {
        .game = &g_TestGame,
        .context = &game,
        .sample = M_Sample,
        .idle = M_Idle,
        .seed = M_Seed,
        .request_full_repaint = M_RequestFullRepaint,
    };
    const RUN capture = {
        .role = RUN_CAPTURE,
        .zip_level = 2,
        .game_dir = root,
        .script = script,
        .case_path = case_path,
        .out_dir = out_dir,
    };
    CHECK(!M_Run(&port, &capture));
    CHECK_EQ_INT(M_Draws(&port, case_path, out_dir, false, false, 0), 0xff);
    CHECK_EQ_INT(game.repaints, 0);
    CHECK_EQ_INT(M_Draws(&port, case_path, out_dir, false, false, 0x10), 0x1f);
    CHECK_EQ_INT(game.repaints, 0);
    CHECK_EQ_INT(M_Draws(&port, case_path, out_dir, false, true, 0x10), 0x18);
    CHECK_EQ_INT(game.repaints, 0x08);
    CHECK_EQ_INT(M_Draws(&port, case_path, out_dir, false, true, 0x14), 0x1e);
    CHECK_EQ_INT(game.repaints, 0x02);
    CHECK_EQ_INT(M_Draws(&port, case_path, out_dir, true, false, 0), 0);
    Mem_Free(out_dir);
    Mem_Free(case_path);
    Mem_Free(script);
    Mem_Free(root);
}

TEST(a_shot_list_can_come_from_a_file)
{
    char *const root = TestDir_Prepare("driver_shots");
    M_WriteText(root, "shots.txt", "# shots\n2, 5\nevery:3 # tail\n");
    char *const path = TestDir_Join(root, "shots.txt");
    char *const spec = Str_Format("@%s", path);
    char *args[] = {
        "test",  "replay", "/c.othtc", "--data", "/g",
        "--out", "/o",     "--shots",  spec,     nullptr,
    };
    ARENA arena;
    Arena_Create(&arena, "test", M_ARENA_SIZE);
    RUN run;
    CHECK(M_Parse(args, &arena, &run));
    CHECK_EQ_INT(run.shots.frames.count, 2);
    CHECK_EQ_INT(run.shots.frames.items[0], 2);
    CHECK_EQ_INT(run.shots.frames.items[1], 5);
    CHECK_EQ_INT(run.shots.every, 3);
    Arena_Free(&arena);
    Mem_Free(spec);
    Mem_Free(path);
    Mem_Free(root);
}

TEST(a_capture_holds_a_chain_of_full_runs)
{
    // A change of all buttons every frame, with 250-letter names, writes
    // ~20 MiB of inputs.txt: more than the driver's old 64 MiB arena held.
    // A case that chains four full runs writes about 25 MiB.
    enum { M_FRAMES = 52000, M_NAME = 250 };
    char names[3][M_NAME + 1] = {};
    BINDING bindings[3];
    // Letters that do not repeat within a name keep deflate's searches
    // short, where a run of one letter makes them slow.
    uint32_t seed = 1;
    for (size_t i = 0; i < ARRAY_SIZE(bindings); i++) {
        for (size_t j = 0; j < M_NAME; j++) {
            seed = seed * 1103515245u + 12345u;
            names[i][j] = (char)('a' + (seed >> 16) % 26);
        }
        bindings[i] = g_TestGame.bindings[i];
        bindings[i].name = names[i];
    }
    HARNESS_GAME long_names = g_TestGame;
    long_names.bindings = bindings;
    char *const root = TestDir_Prepare("driver_long");
    char *const out_dir = TestDir_Join(root, "out");
    char *const case_path = TestDir_Join(root, "long.othtc");
    M_GAME game = {};
    const PORT port = {
        .game = &long_names,
        .context = &game,
        .sample = M_Sample,
        .idle = M_Idle,
        .seed = M_Seed,
    };
    const RUN capture = {
        .role = RUN_CAPTURE,
        .zip_level = 2,
        .game_dir = root,
        .case_path = case_path,
        .out_dir = out_dir,
        .live = true,
    };
    DRIVER *driver;
    CHECK(Result_Ignore(Driver_Open(&port, &capture, "native", &driver)));
    while (game.frame < M_FRAMES) {
        Driver_Buttons(driver, game.frame % 2 * 0x13);
        Driver_EndCalc(driver);
        CHECK(Result_Ignore(Driver_EndFrame(driver, nullptr)));
        game.frame++;
    }
    bool differs = true;
    CHECK(Result_Ignore(Driver_Close(driver, true, &differs)));
    CHECK(!differs);
    CHECK(M_EntrySize(case_path, "inputs.txt") > 18 * 1024 * 1024);
    Mem_Free(case_path);
    Mem_Free(out_dir);
    Mem_Free(root);
}
