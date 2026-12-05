// Implements th07/saves.h: reads empty score files, runs the hooks of
// fake_Saves, hands replay files to fake_Saves.on_put_replay_file and
// keeps no saves.
#include "th07/saves.h"

#include "tests/th07/fakes/fake.h"

#include "core/base/memory.h"

#include <SDL3/SDL.h>
#include <string.h>

FAKE_SAVES fake_Saves;

static SAVED_REPLAY m_Slot;
static SAVES_CLOCK m_Clock;

const SCORE_FILE *Saves_GetScoreFile(void)
{
    return nullptr;
}

void Saves_PutScoreFile(uint8_t *const data, const size_t size)
{
    Allocator_Free(&g_HeapAllocator, data, size);
}

const SAVED_REPLAY *Saves_GetSlot(const int32_t slot)
{
    return &m_Slot;
}

const SAVES_CLOCK *Saves_GetClock(void)
{
    return &m_Clock;
}

bool Saves_RefusesReplays(void)
{
    return false;
}

void Saves_Load(void)
{
}

RESULT Saves_Write(void)
{
    return OK;
}

void Saves_Free(void)
{
}

void Saves_PutReplayFile(
    const char *const path, uint8_t *const data, const size_t size)
{
    if (fake_Saves.on_put_replay_file != nullptr) {
        fake_Saves.on_put_replay_file(path, data, size);
    } else {
        Allocator_Free(&g_HeapAllocator, data, size);
    }
}

void Saves_RequestReplayScan(void)
{
}

void Saves_ScanReplays(void)
{
}

int32_t Saves_GetReplayScan(void)
{
    return 0;
}

int32_t Saves_ListReplays(SAVED_REPLAY out[SAVED_REPLAY_COUNT])
{
    return 0;
}

char *Saves_GetSlotPath(const int32_t slot)
{
    return nullptr;
}

void Saves_SetDate(const char *const date)
{
}

void Saves_CountFrames(const float tick_rate)
{
}

void Saves_ResetFrames(void)
{
}

void Saves_RefuseReplays(const bool refuse)
{
}

void Saves_LoadPlayStats(void)
{
}

RESULT Saves_ReadScoreFile(READER *const reader, SCORE_FILE *const out)
{
    memset(out, 0, sizeof(*out));
    return FAIL("the fake reads no score file");
}

void Saves_FreeScoreFile(SCORE_FILE *const file)
{
}

void Saves_InitScoreList(SCORE_LIST *const list, const int32_t difficulty)
{
    memset(list, 0, sizeof(*list));
}

int32_t Saves_InsertScore(SCORE_LIST *const list, const HIGH_SCORE *const entry)
{
    return SCORE_LIST_SIZE;
}

void Saves_LoadHighScores(
    const SCORE_FILE *const file, SCORE_LIST *const list, const int32_t shot,
    const int32_t difficulty)
{
}

uint32_t Saves_GetHighScore(
    const SCORE_FILE *const file, const int32_t shot, const int32_t difficulty,
    uint8_t *const continues)
{
    *continues = 0;
    if (fake_Saves.on_get_high_score != nullptr) {
        return fake_Saves.on_get_high_score(continues);
    }
    return SCORE_DEFAULT_HIGH_SCORE;
}

void Saves_LoadSpellCards(
    const SCORE_FILE *const file, SPELL_CARD_RECORD cards[SPELL_CARD_COUNT])
{
}

void Saves_LoadClears(
    const SCORE_FILE *const file, CLEAR_RECORD clears[SCORE_SHOT_COUNT])
{
}

void Saves_LoadPractice(
    const SCORE_FILE *const file,
    PRACTICE_RECORD practice[SCORE_SHOT_COUNT][SCORE_STAGE_COUNT]
                            [SCORE_PRACTICE_DIFFICULTY_COUNT])
{
}

bool Saves_CopyLastName(
    const SCORE_FILE *const file, LAST_NAME_RECORD *const name)
{
    return false;
}

void Saves_CopyPlayStats(
    const SCORE_FILE *const file, PLAY_STATS_RECORD *const stats)
{
}

void Saves_WriteScoreFile(
    WRITER *const writer, const SCORE_FILE *const previous,
    const SCORE_LIST lists[SCORE_DIFFICULTY_COUNT][SCORE_SHOT_COUNT],
    const SCORE_RECORDS *const records, const uint8_t key, const uint8_t random)
{
}

void Saves_LoadScoreLists(
    SCORE_LIST lists[SCORE_DIFFICULTY_COUNT][SCORE_SHOT_COUNT])
{
    if (fake_Saves.on_load_score_lists != nullptr) {
        fake_Saves.on_load_score_lists();
    }
}

bool Saves_LoadLastName(LAST_NAME_RECORD *const name)
{
    return false;
}

void Saves_SaveScoreLists(
    const SCORE_LIST lists[SCORE_DIFFICULTY_COUNT][SCORE_SHOT_COUNT],
    const SCORE_RECORDS *const records)
{
}
