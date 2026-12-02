// Implements th07/screens/result/saves.h and the saves part of its
// private.h: hands replay files to fake_ResultSaves and keeps no saves.
#include "tests/th07/fakes/fake.h"
#include "th07/screens/result/private.h"
#include "th07/screens/result/saves.h"

#include "core/base/memory.h"

FAKE_RESULT_SAVES fake_ResultSaves;

static SAVED_REPLAY m_Slot;
static RESULT_SCREEN_CLOCK m_Clock;

const SCORE_FILE *ResultSaves_GetScoreFile(void)
{
    return nullptr;
}

void ResultSaves_PutScoreFile(uint8_t *const data, const size_t size)
{
    Allocator_Free(&g_HeapAllocator, data, size);
}

const SAVED_REPLAY *ResultSaves_GetSlot(const int32_t slot)
{
    return &m_Slot;
}

const RESULT_SCREEN_CLOCK *ResultSaves_GetClock(void)
{
    return &m_Clock;
}

bool ResultSaves_RefusesReplays(void)
{
    return false;
}

void ResultScreen_OpenSaves(void)
{
}

RESULT ResultScreen_WriteSaves(void)
{
    return OK;
}

void ResultScreen_CloseSaves(void)
{
}

void ResultScreen_PutReplayFile(
    const char *const path, uint8_t *const data, const size_t size)
{
    if (fake_ResultSaves.on_put_replay_file != nullptr) {
        fake_ResultSaves.on_put_replay_file(path, data, size);
    } else {
        Allocator_Free(&g_HeapAllocator, data, size);
    }
}

void ResultScreen_RequestReplayScan(void)
{
}

void ResultScreen_ScanReplays(void)
{
}

int32_t ResultScreen_GetReplayScan(void)
{
    return 0;
}

int32_t ResultScreen_ListReplays(SAVED_REPLAY out[SAVED_REPLAY_COUNT])
{
    return 0;
}

char *ResultScreen_GetSlotPath(const int32_t slot)
{
    return nullptr;
}

void ResultScreen_SetDate(const char *const date)
{
}

void ResultScreen_CountFrames(const float tick_rate)
{
}

void ResultScreen_ResetFrames(void)
{
}

void ResultScreen_RefuseReplays(const bool refuse)
{
}
