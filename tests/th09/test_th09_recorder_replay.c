#include "replay/recorder.h"
#include "tests/test.h"
#include "th09/buttons.h"
#include "th09/main.h"
#include "th09/replay.h"
#include "th09/session.h"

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
    char *args[] = { "th09record" };
    CHECK_EQ_INT(RecorderProgram_Main(1, args), 0);
    REPLAY_FRAME p1[] = {
        { BUTTONS_MASK_menu | BUTTONS_MASK_shoot },
        { BUTTONS_MASK_left },
        { BUTTONS_MASK_menu },
    };
    REPLAY_FRAME p2[] = { { BUTTONS_MASK_bomb }, {}, {} };
    REPLAY_FRAME shared[] = {
        { BUTTONS_MASK_menu | BUTTONS_MASK_skip },
        { BUTTONS_MASK_right },
        { BUTTONS_MASK_menu },
    };
    REPLAY_ROUND round = {
        .streams = {
            [SIDE_P1] = { .lives = 3, .frames = p1, .frame_count = 3 },
            [SIDE_P2] = { .cpu = 1, .frames = p2, .frame_count = 3 },
            [SIDE_SHARED] = { .frames = shared, .frame_count = 3 },
        },
    };
    REPLAY_FILE file = {
        .saved = 1,
        .mode = SESSION_MODE_STORY,
        .version_letter = 'a',
        .sub_version = 0x150,
        .format_version = 30,
        .rounds = { &round },
    };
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
    CHECK_EQ_INT(
        loaded.stages[0].presses[0], BUTTONS_MASK_shoot | BUTTONS_MASK_skip);
    CHECK_EQ_INT(
        loaded.stages[0].presses[1], BUTTONS_MASK_left | BUTTONS_MASK_right);
    CHECK_EQ_INT(loaded.stages[0].presses[2], 0);
    Arena_Free(&arena);
    Mem_Free(data);
}
