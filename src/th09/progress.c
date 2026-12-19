#include "th09/progress.h"

#include "core/base/assert.h"
#include "core/host.h"

#include <string.h>

#define M_PLAY_STATS_MAGIC 0x54534c50
#define M_PLAY_STATS_SIZE 0x1fc
#define M_PLAY_STATS_VERSION 3
#define M_MAX_COUNT 999999
// The characters open from the start, in matches and in the story.
#define M_FIRST_OPEN_COUNT 5
// The difficulties whose clears Progress_GetClears or's together.
#define M_MAIN_DIFFICULTY_COUNT 4

static PROGRESS m_Progress;
const PROGRESS *const g_Progress = &m_Progress;

// Hold the wall clock milliseconds that the play and run times measure
// from. Zero measures from the wall clock's start. The run time is at
// zero at first, so it counts from the wall clock's start, which comes as
// the program starts.
static uint64_t m_PlayStart;
static uint64_t m_RunStart;

// Returns the milliseconds from start to now, and sets start to now.
static uint64_t M_Measure(uint64_t *const start, const uint64_t now)
{
    const uint64_t elapsed = now - *start;
    *start = now;
    return elapsed;
}

// Adds delta milliseconds to hours, minutes, seconds and milliseconds, the
// same way for the run time and the played time.
static void M_AddElapsed(
    uint32_t *const hours, uint32_t *const minutes, uint32_t *const seconds,
    uint32_t *const milliseconds, uint64_t delta)
{
    *hours += (uint32_t)(delta / 3600000);
    delta %= 3600000;
    *minutes += (uint32_t)(delta / 60000);
    delta %= 60000;
    *seconds += (uint32_t)(delta / 1000);
    delta %= 1000;
    *milliseconds += (uint32_t)delta;
    if (*milliseconds >= 1000) {
        *seconds += *milliseconds / 1000;
        *milliseconds %= 1000;
    }
    if (*seconds >= 60) {
        *minutes += *seconds / 60;
        *seconds %= 60;
    }
    if (*minutes >= 60) {
        *hours += *minutes / 60;
        *minutes %= 60;
    }
}

static void M_CountUp(int32_t *const count)
{
    if (*count < M_MAX_COUNT) {
        *count = *count + 1;
    }
}

static void M_ResetPlayStats(PLAY_STATS *const stats)
{
    memset(stats, 0, sizeof(*stats));
    stats->header.magic = M_PLAY_STATS_MAGIC;
    stats->header.size = M_PLAY_STATS_SIZE;
    stats->header.size2 = M_PLAY_STATS_SIZE;
    stats->header.version = M_PLAY_STATS_VERSION;
    stats->bgm_heard[0] = 1;
    for (int32_t i = 0; i < M_FIRST_OPEN_COUNT; i++) {
        stats->versus_open[i] = 1;
        stats->story_open[i] = 1;
    }
}

static void M_CheckCharacter(const int32_t character)
{
    ASSERT(character >= 0 && character < SCORE_CHARACTER_COUNT);
}

void Progress_Reset(void)
{
    memset(&m_Progress, 0, sizeof(m_Progress));
    m_PlayStart = 0;
}

void Progress_Load(void)
{
    const SCORE_FILE *const file = Saves_GetScoreFile();
    Saves_LoadHighScoreLists(file, m_Progress.high_scores);
    Saves_LoadLastName(file, &m_Progress.last_name);
    M_ResetPlayStats(&m_Progress.play_stats);
    Saves_LoadPlayStats(file, &m_Progress.play_stats);
}

void Progress_Save(void)
{
    Progress_AddRunTime();
    const SAVES_PROGRESS progress = {
        .last_name = &m_Progress.last_name,
        .play_stats = &m_Progress.play_stats,
    };
    Saves_PutHighScoreLists(m_Progress.high_scores, &progress);
}

int32_t Progress_InsertHighScore(const HIGH_SCORE *const entry)
{
    M_CheckCharacter(entry->character);
    ASSERT(entry->difficulty < SCORE_DIFFICULTY_COUNT);
    HIGH_SCORE_LIST *const list =
        &m_Progress.high_scores[entry->difficulty][entry->character];
    return Saves_InsertHighScore(list, entry);
}

void Progress_CountClear(const int32_t character, const int32_t difficulty)
{
    M_CheckCharacter(character);
    ASSERT(difficulty >= 0 && difficulty < SCORE_DIFFICULTY_COUNT);
    M_CountUp(&m_Progress.play_stats.clears[character][difficulty]);
}

void Progress_CountMatchMet(const int32_t character)
{
    M_CheckCharacter(character);
    M_CountUp(&m_Progress.play_stats.clears[character][PLAY_STATS_MATCHES_MET]);
}

bool Progress_HasCleared(const int32_t character)
{
    M_CheckCharacter(character);
    const int32_t *const clears = m_Progress.play_stats.clears[character];
    for (int32_t i = 0; i < SCORE_DIFFICULTY_COUNT; i++) {
        if (clears[i] != 0) {
            return true;
        }
    }
    return false;
}

int32_t Progress_GetClears(const int32_t character, const int32_t difficulty)
{
    M_CheckCharacter(character);
    ASSERT(difficulty < PLAY_STATS_CLEAR_SLOT_COUNT);
    const int32_t *const clears = m_Progress.play_stats.clears[character];
    if (difficulty >= 0) {
        return clears[difficulty];
    }
    int32_t any = 0;
    for (int32_t i = 0; i < M_MAIN_DIFFICULTY_COUNT; i++) {
        any |= clears[i];
    }
    return any;
}

void Progress_OpenVersus(const int32_t character)
{
    M_CheckCharacter(character);
    m_Progress.play_stats.versus_open[character] = 1;
}

void Progress_OpenStory(const int32_t character)
{
    M_CheckCharacter(character);
    m_Progress.play_stats.story_open[character] = 1;
}

void Progress_OpenExtra(const int32_t character)
{
    M_CheckCharacter(character);
    m_Progress.play_stats.extra_open[character] = 1;
}

void Progress_MarkBgmHeard(const int32_t bgm)
{
    ASSERT(bgm >= 0 && bgm < PLAY_STATS_BGM_COUNT);
    m_Progress.play_stats.bgm_heard[bgm] = 1;
}

void Progress_AddRunTime(void)
{
    const uint64_t now = Host_GetWallClock();
    if (now < m_RunStart) {
        m_RunStart = now;
    }
    PLAY_STATS *const stats = &m_Progress.play_stats;
    M_AddElapsed(
        &stats->run_hours, &stats->run_minutes, &stats->run_seconds,
        &stats->run_milliseconds, M_Measure(&m_RunStart, now));
}

void Progress_StartPlayTime(void)
{
    m_PlayStart = Host_GetWallClock();
}

void Progress_AddPlayTime(void)
{
    const uint64_t now = Host_GetWallClock();
    if (now < m_PlayStart) {
        m_PlayStart = 0;
    }
    PLAY_STATS *const stats = &m_Progress.play_stats;
    M_AddElapsed(
        &stats->play_hours, &stats->play_minutes, &stats->play_seconds,
        &stats->play_milliseconds, M_Measure(&m_PlayStart, now));
}

void Progress_SetHighScoreName(
    const int32_t character, const int32_t difficulty, const int32_t rank,
    const uint8_t name[9])
{
    M_CheckCharacter(character);
    ASSERT(difficulty >= 0 && difficulty < SCORE_DIFFICULTY_COUNT);
    ASSERT(rank >= 0 && rank < HIGH_SCORE_LIST_SIZE);
    uint8_t *const target =
        m_Progress.high_scores[difficulty][character].entries[rank].name;
    memcpy(target, name, 8);
    target[8] = 0;
}

void Progress_SetLastName(const uint8_t name[9])
{
    memset(m_Progress.last_name.name, 0, sizeof(m_Progress.last_name.name));
    memcpy(m_Progress.last_name.name, name, 8);
}
