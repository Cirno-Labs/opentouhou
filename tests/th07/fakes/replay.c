// Implements th07/replay.h: records the marked events in fake_Replay,
// answers which stages it holds and shows its playback from there, and
// reads or writes no file.
#include "th07/replay.h"

#include "tests/th07/fakes/fake.h"

FAKE_REPLAY fake_Replay;

const REPLAY_PLAYBACK *const g_ReplayPlayback = &fake_Replay.playback;

RESULT Replay_Read(READER *const reader, REPLAY_FILE **const out)
{
    return FAIL("fake replay");
}

RESULT Replay_Write(
    const REPLAY_FILE *const file, WRITER *const writer,
    const uint8_t random[3])
{
    return FAIL("fake replay");
}

void Replay_Free(REPLAY_FILE *const file)
{
}

void Replay_Summarize(const REPLAY_FILE *const file, REPLAY_SUMMARY *const out)
{
    *out = (REPLAY_SUMMARY) {};
}

RESULT Replay_Register(const REPLAY_MODE mode, const char *const path)
{
    return fake_Replay.on_register != nullptr
        ? fake_Replay.on_register(mode, path)
        : OK;
}

void Replay_EndStage(void)
{
    if (fake_Replay.on_end_stage != nullptr) {
        fake_Replay.on_end_stage();
    }
}

RESULT Replay_Save(WRITER *const writer, const REPLAY_SAVE_INFO *const info)
{
    return OK;
}

void Replay_Discard(void)
{
}

void Replay_MarkEvent(const REPLAY_EVENT event)
{
    fake_Replay.events |= event;
    fake_Replay.event_count++;
}

RESULT Replay_ResaveIfScoreChanged(WRITER *const writer)
{
    fake_Replay.resave_count++;
    return OK;
}

void Replay_TakeLiveButtons(void)
{
}

void Replay_MarkPause(void)
{
    fake_Replay.pause_marks++;
}

void Replay_Reset(void)
{
    fake_Replay.playback = (REPLAY_PLAYBACK) { .fps = 60 };
}

void Replay_SetSpeed(const REPLAY_SPEED speed)
{
    fake_Replay.playback.speed = speed;
}

bool Replay_HasStage(const int32_t stage)
{
    return fake_Replay.has_stage[stage];
}
