// Implements th11/replay.h: no replay runs, and the stage records answer
// from fake_Replay. Files neither load nor save.
#include "th11/replay.h"

#include "tests/th11/fakes/fake.h"

#include <string.h>

REPLAY fake_ReplayState;
FAKE_REPLAY fake_Replay;
const REPLAY *const g_Replay = &fake_ReplayState;

void Replay_GetCalendar(const int64_t date, REPLAY_CALENDAR *const out)
{
    memset(out, 0, sizeof(*out));
}

RESULT Replay_Load(READER *const reader, REPLAY_FILE **const out)
{
    *out = nullptr;
    return FAIL("the fake loads no replay");
}

void Replay_Free(REPLAY_FILE *const file)
{
}

void Replay_Summarize(const REPLAY_FILE *const file, REPLAY_SUMMARY *const out)
{
    memset(out, 0, sizeof(*out));
}

RESULT Replay_Write(WRITER *const writer, const REPLAY_FILE *const file)
{
    return FAIL("the fake writes no replay");
}

RESULT Replay_Register(
    const REPLAY_MODE mode, const char *const path,
    const REPLAY_GAME *const game, const bool new_run)
{
    return FAIL("the fake runs no replay");
}

RESULT Replay_SetGame(const REPLAY_GAME *const game)
{
    return OK;
}

RESULT Replay_StartStage(PLAYER_MOVEMENT *const movement, const bool new_run)
{
    return FAIL("the fake runs no replay");
}

uint8_t *Replay_GetRecordingStage(void)
{
    return fake_Replay.recording_stage;
}

const uint8_t *Replay_GetReplayedStage(void)
{
    return fake_Replay.replayed_stage;
}

void Replay_SetPaused(const bool paused)
{
}

void Replay_EnableAuxiliary(void)
{
}

void Replay_StopRecording(void)
{
}

void Replay_PrepareSave(const int64_t date, const int32_t completion)
{
}

RESULT Replay_Save(WRITER *const writer, const REPLAY_SAVE_INFO *const info)
{
    return FAIL("the fake saves no replay");
}

void Replay_Discard(void)
{
}
