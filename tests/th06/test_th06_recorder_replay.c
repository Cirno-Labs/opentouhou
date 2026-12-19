#include "replay/recorder.h"
#include "tests/test.h"
#include "th06/buttons.h"
#include "th06/main.h"
#include "th06/replay.h"
#include "th06/session.h"

#include "core/base/arena.h"
#include "core/base/memory.h"
#include "core/io/writer.h"

int RecorderProgram_Main(int argc, char **argv);
static RECORDER_GAME m_Game;

int Recorder_Main(const RECORDER_GAME *const game, const int argc, char **argv)
{
    m_Game = *game;
    return 0;
}

const GAME_DESC g_GameDesc;

TEST(recorded_pause_inputs_do_not_pause_live_authoring)
{
    char *args[] = { "th06record" };
    CHECK_EQ_INT(RecorderProgram_Main(1, args), 0);
    REPLAY_FRAME frames[] = {
        { 0, 0 },
        { 0, BUTTONS_MASK_menu | BUTTONS_MASK_shoot },
        { 2, BUTTONS_MASK_menu | BUTTONS_MASK_left | BUTTONS_MASK_skip },
        { 9999999, 0 },
    };
    REPLAY_STAGE stage = { .lives = 3, .frames = frames, .frame_count = 4 };
    REPLAY_FILE file = { .stages = { [1] = &stage } };
    const REPLAY_SAVE_INFO info = { "Test", "12/19/26", 60.0f, 60.0f };
    CHECK(Result_Log(Replay_Prepare(&info, &file), LOG_LEVEL_ERROR));
    WRITER writer;
    Writer_OpenBuffer(&writer, &g_HeapAllocator, nullptr);
    CHECK(Result_Log(Replay_Write(&writer, &file), LOG_LEVEL_ERROR));
    size_t size;
    uint8_t *const data = Writer_TakeBuffer(&writer, &size);
    CHECK(Result_Log(Writer_Close(&writer), LOG_LEVEL_ERROR));
    ARENA arena;
    Arena_Create(&arena, "recorder replay", 4096);
    RECORDER_REPLAY loaded = { .lives = -1 };
    CHECK(Result_Log(
        m_Game.replay->load(data, size, &arena, &loaded), LOG_LEVEL_ERROR));
    CHECK(loaded.stages[0].present);
    CHECK_EQ_INT(loaded.stages[0].count, 3);
    CHECK_EQ_INT(loaded.stages[0].presses[0], BUTTONS_MASK_shoot);
    CHECK_EQ_INT(loaded.stages[0].presses[1], BUTTONS_MASK_shoot);
    CHECK_EQ_INT(
        loaded.stages[0].presses[2], BUTTONS_MASK_left | BUTTONS_MASK_skip);
    Arena_Free(&arena);
    Mem_Free(data);
}
