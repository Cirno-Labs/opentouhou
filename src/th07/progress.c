#include "th07/progress.h"

#include "th07/session.h"

#include "core/base/assert.h"
#include "core/base/cp932.h"
#include "core/base/memory.h"
#include "core/base/string.h"
#include "core/host.h"

#include <string.h>

#define M_CLEAR 99
#define M_MAX_COUNT 9999
#define M_SPELL_CARD_SIZE 0x78
#define M_PHANTASM_CAPTURES 60
#define M_PLAY_STATS_MAGIC 0x54534c50
#define M_PLAY_STATS_SIZE 0x160
#define M_MAX_PLAYS 999999
#define M_ALL_DIFFICULTIES 6

static PROGRESS m_Progress;
const PROGRESS *const g_Progress = &m_Progress;

// Holds the spell cards as the game started.
static SPELL_CARD_HISTORY m_SavedSpellCards[SPELL_CARD_COUNT];
// Holds the high score lists that Progress_Save writes.
static HIGH_SCORE_LIST m_Lists[SCORE_DIFFICULTY_COUNT][SCORE_SHOT_COUNT];

// Hold the wall clock milliseconds that the play and run times measure
// from. Zero is stopped: it measures from the wall clock's start. The play
// time is stopped outside play; the run time is stopped at first, so it
// counts from the wall clock's start, which comes as the program starts.
static uint64_t m_PlayStart;
static uint64_t m_RunStart;

// Returns the milliseconds since start, and sets start to now. A wall clock
// that went backward measures from its start.
static uint64_t M_Measure(uint64_t *const start)
{
    const uint64_t now = Host_GetWallClock();
    if (now < *start) {
        *start = 0;
    }
    const uint64_t elapsed = now - *start;
    *start = now;
    return elapsed;
}

static SPELL_CARD_HISTORY *M_Card(const int32_t index)
{
    ASSERT(index >= 0 && index < SPELL_CARD_COUNT);
    return &m_Progress.spell_cards[index];
}

static void M_StoreName(SPELL_CARD_HISTORY *const card, const char *const name)
{
    char *bytes;
    if (!Result_Ignore(Cp932_Encode(name, strlen(name), &bytes))) {
        bytes = Str_Dup("");
    }
    size_t length = strlen(bytes);
    if (length > sizeof(card->name) - 1) {
        length = sizeof(card->name) - 1;
    }
    memcpy(card->name, bytes, length);
    card->name[length] = 0;
    Mem_Free(bytes);
}

// Returns the sum of the name bytes up to the NUL.
static uint32_t M_NameSum(const SPELL_CARD_HISTORY *const card)
{
    uint32_t sum = 0;
    for (size_t i = 0; i < sizeof(card->name) && card->name[i] != 0; i++) {
        sum += card->name[i];
    }
    return sum;
}

static uint32_t M_CountSum(const SPELL_CARD_HISTORY *const card)
{
    uint32_t sum = 0;
    for (int32_t i = 0; i < 7; i++) {
        sum += card->captures[i] + card->attempts[i] + card->max_bonus[i];
    }
    return sum;
}

// Clears the counts when the checksum does not match the name and counts.
static void M_Check(SPELL_CARD_HISTORY *const card)
{
    if (card->checksum != (uint8_t)(M_NameSum(card) + M_CountSum(card))) {
        memset(card->captures, 0, sizeof(card->captures));
        memset(card->attempts, 0, sizeof(card->attempts));
        memset(card->max_bonus, 0, sizeof(card->max_bonus));
    }
}

static void M_Seal(SPELL_CARD_HISTORY *const card)
{
    card->checksum = (uint8_t)(M_NameSum(card) + M_CountSum(card));
}

static void M_CountUp(uint16_t *const count)
{
    if (*count < M_MAX_COUNT) {
        (*count)++;
    }
}

static void M_CountPlayUp(int32_t *const count)
{
    if (*count < M_MAX_PLAYS) {
        *count = *count + 1;
    }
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

static int32_t M_SpellCardsCaptured(void)
{
    int32_t count = 0;
    for (int32_t i = 0; i < SPELL_CARD_COUNT; i++) {
        if (m_Progress.spell_cards[i].captures[SCORE_ALL_SHOTS] > 0) {
            count++;
        }
    }
    return count;
}

void Progress_Reset(void)
{
    memset(&m_Progress, 0, sizeof(m_Progress));
    memset(m_SavedSpellCards, 0, sizeof(m_SavedSpellCards));
    m_PlayStart = 0;
}

void Progress_LoadTitleProgress(void)
{
    const SCORE_FILE *const file = Saves_GetScoreFile();
    Saves_LoadClears(file, m_Progress.clears);
    Saves_LoadPractice(file, m_Progress.practice);
    Saves_LoadSpellCards(file, m_Progress.spell_cards);
}

void Progress_LoadGameProgress(void)
{
    memset(m_Progress.spell_cards, 0, sizeof(m_Progress.spell_cards));
    for (int32_t i = 0; i < SPELL_CARD_COUNT; i++) {
        SPELL_CARD_HISTORY *const card = &m_Progress.spell_cards[i];
        card->header.magic = SPELL_CARD_MAGIC;
        card->header.size = M_SPELL_CARD_SIZE;
        card->header.size2 = M_SPELL_CARD_SIZE;
        card->header.version = 1;
        card->index = (uint16_t)i;
    }
    const SCORE_FILE *const file = Saves_GetScoreFile();
    const int32_t shot = g_Session->run.shot_index;
    const int32_t difficulty = g_Session->run.difficulty;
    uint8_t high_continues = g_Session->score.high_continues;
    const uint32_t high =
        Saves_GetHighScore(file, shot, difficulty, &high_continues);
    Session_SetHighScore(high, high_continues);
    Saves_LoadSpellCards(file, m_Progress.spell_cards);
    Saves_LoadClears(file, m_Progress.clears);
    Saves_LoadPractice(file, m_Progress.practice);
    memcpy(
        m_SavedSpellCards, m_Progress.spell_cards, sizeof(m_SavedSpellCards));
    if (g_Session->run.in_practice) {
        PRACTICE_SCORE *const practice =
            &m_Progress.practice[shot][g_Session->run.stage][difficulty];
        Session_SetHighScore(practice->score, 0);
        practice->play_count++;
    }
}

void Progress_LoadPlayStats(void)
{
    PLAY_STATS *const stats = &m_Progress.play_stats;
    memset(stats, 0, sizeof(*stats));
    stats->header.magic = M_PLAY_STATS_MAGIC;
    stats->header.size = M_PLAY_STATS_SIZE;
    stats->header.size2 = stats->header.size;
    stats->header.version = 1;
    Saves_LoadPlayStats(Saves_GetScoreFile(), stats);
}

void Progress_Load(void)
{
    const SCORE_FILE *const file = Saves_GetScoreFile();
    Saves_LoadSpellCards(file, m_Progress.spell_cards);
    Saves_LoadClears(file, m_Progress.clears);
    Progress_UnlockPhantasm();
    Saves_LoadPractice(file, m_Progress.practice);
}

void Progress_Save(void)
{
    const SCORE_FILE *const file = Saves_GetScoreFile();
    Saves_LoadHighScoreLists(file, m_Lists);
    LAST_NAME last_name;
    Saves_LoadLastName(file, &last_name);
    Progress_Load();
    Progress_SaveHighScoreLists(m_Lists, &last_name);
}

void Progress_SaveHighScoreLists(
    const HIGH_SCORE_LIST lists[SCORE_DIFFICULTY_COUNT][SCORE_SHOT_COUNT],
    const LAST_NAME *const last_name)
{
    const SAVES_PROGRESS progress = {
        .spell_cards = m_Progress.spell_cards,
        .clears = m_Progress.clears,
        .practice = m_Progress.practice,
        .last_name = last_name,
        .play_stats = &m_Progress.play_stats,
    };
    Saves_PutHighScoreLists(lists, &progress);
}

bool Progress_MarkCleared(
    const int32_t shot, const int32_t difficulty, const bool continued)
{
    CLEARS *const clear = &m_Progress.clears[shot];
    if (difficulty >= DIFFICULTY_EXTRA) {
        const bool was_cleared = clear->no_continues[difficulty] == M_CLEAR;
        clear->no_continues[difficulty] = M_CLEAR;
        return was_cleared;
    }
    bool was_cleared;
    if (continued) {
        was_cleared = clear->with_continues[difficulty] == M_CLEAR;
    } else {
        was_cleared = clear->no_continues[difficulty] == M_CLEAR;
        clear->no_continues[difficulty] = M_CLEAR;
    }
    clear->with_continues[difficulty] = M_CLEAR;
    return was_cleared;
}

void Progress_MarkStageReached(void)
{
    if (g_Session->run.in_replay) {
        return;
    }
    CLEARS *const clear = &m_Progress.clears[g_Session->run.shot_index];
    const int32_t difficulty = g_Session->run.difficulty;
    const int32_t reached = g_Session->run.stage - 1;
    if (g_Session->stats.continues_used == 0
        && clear->no_continues[difficulty] < reached) {
        clear->no_continues[difficulty] = (uint8_t)reached;
    }
    if (clear->with_continues[difficulty] < reached) {
        clear->with_continues[difficulty] = (uint8_t)reached;
    }
}

void Progress_ClearAllStages(void)
{
    for (int32_t shot = 0; shot < SCORE_SHOT_COUNT; shot++) {
        CLEARS *const clear = &m_Progress.clears[shot];
        memset(clear->no_continues, M_CLEAR, sizeof(clear->no_continues));
        memset(clear->with_continues, M_CLEAR, sizeof(clear->with_continues));
    }
}

void Progress_KeepPracticeScore(
    const int32_t shot, const int32_t stage, const int32_t difficulty,
    const uint32_t score)
{
    PRACTICE_SCORE *const practice =
        &m_Progress.practice[shot][stage][difficulty];
    if (practice->score < score) {
        practice->score = score;
    }
}

void Progress_AddSpellCardAttempt(const int32_t index, const char *const name)
{
    if (g_Session->run.in_replay) {
        return;
    }
    SPELL_CARD_HISTORY *const card = M_Card(index);
    M_StoreName(card, name);
    M_Check(card);
    M_CountUp(&card->attempts[g_Session->run.shot_index]);
    M_CountUp(&card->attempts[SCORE_ALL_SHOTS]);
    M_Seal(card);
}

void Progress_AddSpellCardCapture(const int32_t index, const int32_t bonus)
{
    if (g_Session->run.in_replay) {
        return;
    }
    SPELL_CARD_HISTORY *const card = M_Card(index);
    M_Check(card);
    const int32_t shot = g_Session->run.shot_index;
    const int32_t slots[] = { shot, SCORE_ALL_SHOTS };
    for (int32_t i = 0; i < 2; i++) {
        // The original compares the bonus as unsigned.
        if (card->max_bonus[slots[i]] < (uint32_t)bonus) {
            card->max_bonus[slots[i]] = (uint32_t)bonus;
        }
    }
    M_CountUp(&card->captures[shot]);
    M_CountUp(&card->captures[SCORE_ALL_SHOTS]);
    M_Seal(card);
}

void Progress_RestoreSpellCards(void)
{
    memcpy(
        m_Progress.spell_cards, m_SavedSpellCards,
        sizeof(m_Progress.spell_cards));
}

void Progress_CountPlay(void)
{
    if (g_Session->run.in_replay) {
        return;
    }
    PLAY_COUNTS *const counts = m_Progress.play_stats.counts;
    const int32_t difficulty = g_Session->run.difficulty;
    const int32_t shot = g_Session->run.shot_index + 1;
    M_CountPlayUp(&counts[difficulty].plays[0]);
    M_CountPlayUp(&counts[M_ALL_DIFFICULTIES].plays[0]);
    M_CountPlayUp(&counts[difficulty].plays[shot]);
    M_CountPlayUp(&counts[M_ALL_DIFFICULTIES].plays[shot]);
    if (g_Session->run.retried) {
        M_CountPlayUp(&counts[difficulty].retries);
        M_CountPlayUp(&counts[M_ALL_DIFFICULTIES].retries);
    }
    if (g_Session->run.in_practice) {
        M_CountPlayUp(&counts[difficulty].practices);
        M_CountPlayUp(&counts[M_ALL_DIFFICULTIES].practices);
    }
}

void Progress_CountContinue(void)
{
    if (g_Session->run.in_replay) {
        return;
    }
    PLAY_COUNTS *const counts = m_Progress.play_stats.counts;
    const int32_t difficulty = g_Session->run.difficulty;
    const int32_t shot = g_Session->run.shot_index + 1;
    M_CountPlayUp(&counts[difficulty].plays[0]);
    M_CountPlayUp(&counts[M_ALL_DIFFICULTIES].plays[0]);
    M_CountPlayUp(&counts[difficulty].plays[shot]);
    M_CountPlayUp(&counts[M_ALL_DIFFICULTIES].plays[shot]);
    M_CountPlayUp(&counts[difficulty].continues);
    M_CountPlayUp(&counts[M_ALL_DIFFICULTIES].continues);
}

void Progress_CountClear(void)
{
    if (g_Session->run.in_replay) {
        return;
    }
    m_Progress.play_stats.counts[g_Session->run.difficulty].clears++;
}

void Progress_SumClears(void)
{
    PLAY_COUNTS *const counts = m_Progress.play_stats.counts;
    int32_t clears = 0;
    for (int32_t d = 0; d < M_ALL_DIFFICULTIES; d++) {
        clears += counts[d].clears;
    }
    counts[M_ALL_DIFFICULTIES].clears = clears;
}

void Progress_AddRunTime(void)
{
    PLAY_STATS *const stats = &m_Progress.play_stats;
    M_AddElapsed(
        &stats->run_hours, &stats->run_minutes, &stats->run_seconds,
        &stats->run_milliseconds, M_Measure(&m_RunStart));
}

void Progress_StartPlayTime(void)
{
    m_PlayStart = Host_GetWallClock();
}

void Progress_AddPlayTime(void)
{
    PLAY_STATS *const stats = &m_Progress.play_stats;
    M_AddElapsed(
        &stats->play_hours, &stats->play_minutes, &stats->play_seconds,
        &stats->play_milliseconds, M_Measure(&m_PlayStart));
}

void Progress_StopPlayTime(void)
{
    if (!g_Session->run.in_replay) {
        Progress_AddPlayTime();
    }
    m_PlayStart = 0;
}

void Progress_UnlockPhantasm(void)
{
    if (M_SpellCardsCaptured() < M_PHANTASM_CAPTURES) {
        return;
    }
    for (int32_t shot = 0; shot < SCORE_SHOT_COUNT; shot++) {
        uint8_t *const cleared = m_Progress.clears[shot].no_continues;
        if (cleared[DIFFICULTY_EXTRA] == M_CLEAR) {
            cleared[DIFFICULTY_PHANTASM] = M_CLEAR;
        }
    }
}

bool Progress_IsExtraUnlocked(const int32_t shot)
{
    const uint8_t *const cleared = m_Progress.clears[shot].no_continues;
    return cleared[0] == M_CLEAR || cleared[1] == M_CLEAR
        || cleared[2] == M_CLEAR || cleared[3] == M_CLEAR;
}

bool Progress_IsAnyExtraUnlocked(void)
{
    for (int32_t shot = 0; shot < SCORE_SHOT_COUNT; shot++) {
        if (Progress_IsExtraUnlocked(shot)) {
            return true;
        }
    }
    return false;
}

bool Progress_IsPhantasmUnlocked(const int32_t shot)
{
    return m_Progress.clears[shot].no_continues[DIFFICULTY_PHANTASM] == M_CLEAR;
}

bool Progress_IsAnyPhantasmUnlocked(void)
{
    for (int32_t shot = 0; shot < SCORE_SHOT_COUNT; shot++) {
        if (Progress_IsPhantasmUnlocked(shot)) {
            return true;
        }
    }
    return false;
}
