#include "th08/progress.h"

#include "th08/session.h"

#include "core/base/assert.h"
#include "core/base/cp932.h"
#include "core/base/memory.h"
#include "core/base/string.h"
#include "core/base/utils.h"
#include "core/host.h"

#include <string.h>

#define M_MAX_COUNT 9999
#define M_SPELL_CARD_SIZE 0x22c
#define M_SPELL_CARD_VERSION 3
#define M_PLAY_STATS_MAGIC 0x54534c50
#define M_PLAY_STATS_SIZE 0x228
#define M_PLAY_STATS_VERSION 2
#define M_MAX_PLAYS 999999
#define M_ALL_DIFFICULTIES 6
// The main difficulties, Easy to Lunatic, and the teams count for the
// checks of what is open.
#define M_MAIN_DIFFICULTY_COUNT 4
#define M_TEAM_COUNT 4
#define M_ENDING_BGM 0x12
#define M_STAFF_BGM 0x13
// The lists of spell cards by difficulty, Easy to Extra. A card in none of
// them is a Last Word.
#define M_CARD_LIST_COUNT 5
#define M_LAST_SPELL_COUNT 43

static PROGRESS m_Progress;
const PROGRESS *const g_Progress = &m_Progress;

// Holds the spell cards as the game started.
static SPELL_CARD_HISTORY m_SavedSpellCards[SPELL_CARD_COUNT];
// Holds the high score lists that Progress_Save writes.
static HIGH_SCORE_LIST m_Lists[SCORE_DIFFICULTY_COUNT][SCORE_SHOT_COUNT];

static const int16_t m_EasyCards[] = {
    2,   6,   13,  17,  21,  25,  32,  39,  43,  47,  54,  58,  62,  66,
    70,  77,  81,  85,  89,  93,  100, 104, 108, 112, 119, 123, 127, 131,
    135, 139, 143, 147, 151, 155, 159, 163, 167, 171, 175, 179, 183, 187,
};

static const int16_t m_NormalCards[] = {
    3,   7,   10,  14,  18,  22,  26,  29,  33,  36,  40,  44,  48,
    51,  55,  59,  63,  67,  71,  74,  78,  82,  86,  90,  94,  97,
    101, 105, 109, 113, 116, 120, 124, 128, 132, 136, 140, 144, 148,
    152, 156, 160, 164, 168, 172, 176, 180, 184, 188,
};

static const int16_t m_HardCards[] = {
    0,   4,   8,   11,  15,  19,  23,  27,  30,  34,  37,  41,  45,
    49,  52,  56,  60,  64,  68,  72,  75,  79,  83,  87,  91,  95,
    98,  102, 106, 110, 114, 117, 121, 125, 129, 133, 137, 141, 145,
    149, 153, 157, 161, 165, 169, 173, 177, 181, 185, 189,
};

static const int16_t m_LunaticCards[] = {
    1,   5,   9,   12,  16,  20,  24,  28,  31,  35,  38,  42,  46,
    50,  53,  57,  61,  65,  69,  73,  76,  80,  84,  88,  92,  96,
    99,  103, 107, 111, 115, 118, 122, 126, 130, 134, 138, 142, 146,
    150, 154, 158, 162, 166, 170, 174, 178, 182, 186, 190,
};

static const int16_t m_ExtraCards[] = {
    191, 192, 193, 194, 195, 196, 197, 198, 199, 200, 201, 202, 203, 204,
};

static const struct {
    const int16_t *cards;
    int32_t count;
} m_CardLists[M_CARD_LIST_COUNT] = {
    { m_EasyCards, ARRAY_SIZE(m_EasyCards) },
    { m_NormalCards, ARRAY_SIZE(m_NormalCards) },
    { m_HardCards, ARRAY_SIZE(m_HardCards) },
    { m_LunaticCards, ARRAY_SIZE(m_LunaticCards) },
    { m_ExtraCards, ARRAY_SIZE(m_ExtraCards) },
};

// The Last Spells: the 43 cards the original lists as such.
static const int16_t m_LastSpells[M_LAST_SPELL_COUNT] = {
    10,  11,  12,  29,  30,  31,  51,  52,  53,  74,  75,  76,  97,  98,  99,
    116, 117, 118, 143, 144, 145, 146, 171, 172, 173, 174, 175, 176, 177, 178,
    179, 180, 181, 182, 183, 184, 185, 186, 187, 188, 189, 190, 204,
};

// Hold the wall clock milliseconds that the play and run times measure
// from. Zero is stopped: it measures from the wall clock's start. The play
// time is stopped outside play; the run time is stopped at first, so it
// counts from the wall clock's start, which comes as the program starts.
static uint64_t m_PlayStart;
static uint64_t m_RunStart;

// Returns the milliseconds from start to now, and sets start to now.
static uint64_t M_Measure(uint64_t *const start, const uint64_t now)
{
    const uint64_t elapsed = now - *start;
    *start = now;
    return elapsed;
}

static SPELL_CARD_HISTORY *M_Card(const int32_t index)
{
    ASSERT(index >= 0 && index < SPELL_CARD_COUNT);
    return &m_Progress.spell_cards[index];
}

// Copies text, encoded as CP932, into size bytes of out with its NUL, as
// strcpy does: the bytes after the NUL keep what they held. Text that does
// not fit is cut.
static void M_StoreText(
    uint8_t *const out, const size_t size, const char *const text)
{
    char *bytes;
    if (!Result_Ignore(Cp932_Encode(text, strlen(text), &bytes))) {
        bytes = Str_Dup("");
    }
    size_t length = strlen(bytes);
    if (length > size - 1) {
        length = size - 1;
    }
    memcpy(out, bytes, length);
    out[length] = 0;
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
    for (int32_t i = 0; i < SCORE_SHOT_SLOT_COUNT; i++) {
        sum += card->captures[i] + card->attempts[i] + card->max_bonus[i];
        sum += card->practice_captures[i] + card->practice_attempts[i]
            + card->practice_max_bonus[i];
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
        memset(card->practice_captures, 0, sizeof(card->practice_captures));
        memset(card->practice_attempts, 0, sizeof(card->practice_attempts));
        memset(card->practice_max_bonus, 0, sizeof(card->practice_max_bonus));
    }
}

static void M_Seal(SPELL_CARD_HISTORY *const card)
{
    card->checksum = (uint8_t)(M_NameSum(card) + M_CountSum(card));
}

static void M_CountUp(uint32_t *const count)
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

// Returns whether every card from first to last was attempted.
static bool M_WereAttempted(const int32_t first, const int32_t last)
{
    for (int32_t card = first; card <= last; card++) {
        if (!Progress_WasAttempted(card)) {
            return false;
        }
    }
    return true;
}

static bool M_WasCaptured(const int32_t card, const int32_t shot)
{
    const SPELL_CARD_HISTORY *const history = M_Card(card);
    return history->captures[shot] != 0
        || history->practice_captures[shot] != 0;
}

static bool M_WasPracticeCaptured(const int32_t card)
{
    return M_Card(card)->practice_captures[SCORE_ALL_SHOTS] != 0;
}

// Returns whether clears has a bit of mark on Easy, Normal, Hard or
// Lunatic.
static bool M_HasMainClear(const uint16_t *const clears, const uint16_t mark)
{
    for (int32_t d = 0; d < M_MAIN_DIFFICULTY_COUNT; d++) {
        if ((clears[d] & mark) != 0) {
            return true;
        }
    }
    return false;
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
    Saves_LoadLastWords(file, &m_Progress.last_words);
}

void Progress_LoadGameProgress(void)
{
    memset(m_Progress.spell_cards, 0, sizeof(m_Progress.spell_cards));
    for (int32_t i = 0; i < SPELL_CARD_COUNT; i++) {
        SPELL_CARD_HISTORY *const card = &m_Progress.spell_cards[i];
        card->header.magic = SPELL_CARD_MAGIC;
        card->header.size = M_SPELL_CARD_SIZE;
        card->header.size2 = M_SPELL_CARD_SIZE;
        card->header.version = M_SPELL_CARD_VERSION;
        card->index = (uint16_t)i;
    }
    const SCORE_FILE *const file = Saves_GetScoreFile();
    const int32_t shot = g_Session->run.character;
    const int32_t difficulty = g_Session->run.difficulty;
    uint8_t high_continues = 0;
    const uint32_t high =
        Saves_GetHighScore(file, shot, difficulty, &high_continues);
    Session_SetHighScore(high, high_continues);
    Saves_LoadSpellCards(file, m_Progress.spell_cards);
    Saves_LoadClears(file, m_Progress.clears);
    Saves_LoadPractice(file, m_Progress.practice);
    if (g_Session->run.in_practice) {
        PRACTICE_SCORES *const practice = &m_Progress.practice[shot];
        const int32_t stage = g_Session->run.stage;
        Session_SetHighScore(
            practice->scores[stage][difficulty], high_continues);
        practice->play_count[stage][difficulty]++;
        practice->practised = 1;
    }
    memcpy(
        m_SavedSpellCards, m_Progress.spell_cards, sizeof(m_SavedSpellCards));
    HIGH_SCORE *const entry = &m_Progress.entry;
    memset(entry, 0, sizeof(*entry));
    entry->shot = (uint8_t)shot;
    entry->difficulty = (uint8_t)difficulty;
}

void Progress_LoadPlayStats(void)
{
    PLAY_STATS *const stats = &m_Progress.play_stats;
    memset(stats, 0, sizeof(*stats));
    stats->header.magic = M_PLAY_STATS_MAGIC;
    stats->header.size = M_PLAY_STATS_SIZE;
    stats->header.size2 = stats->header.size;
    stats->header.version = M_PLAY_STATS_VERSION;
    Saves_LoadPlayStats(Saves_GetScoreFile(), stats);
}

void Progress_Load(void)
{
    const SCORE_FILE *const file = Saves_GetScoreFile();
    Saves_LoadSpellCards(file, m_Progress.spell_cards);
    Saves_LoadClears(file, m_Progress.clears);
    Saves_LoadPractice(file, m_Progress.practice);
}

void Progress_Save(void)
{
    const SCORE_FILE *const file = Saves_GetScoreFile();
    Saves_LoadHighScoreLists(file, m_Lists);
    LAST_NAME last_name;
    Saves_LoadLastName(file, &last_name);
    Progress_SumTotals();
    if (g_Session->run.score_disabled) {
        Saves_LoadSpellCards(file, m_Progress.spell_cards);
    }
    Progress_SaveHighScoreLists(m_Lists, &last_name);
}

void Progress_SaveHighScoreLists(
    const HIGH_SCORE_LIST lists[SCORE_DIFFICULTY_COUNT][SCORE_SHOT_COUNT],
    const LAST_NAME *const last_name)
{
    Progress_AddRunTime();
    const SAVES_PROGRESS progress = {
        .spell_cards = m_Progress.spell_cards,
        .clears = m_Progress.clears,
        .practice = m_Progress.practice,
        .last_name = last_name,
        .last_words = &m_Progress.last_words,
        .play_stats = &m_Progress.play_stats,
    };
    Saves_PutHighScoreLists(lists, &progress);
}

void Progress_MarkStageCleared(void)
{
    if (g_Session->run.in_replay) {
        return;
    }
    const int32_t difficulty = g_Session->run.difficulty;
    const uint16_t bit = (uint16_t)(1 << g_Session->run.stage);
    CLEARS *const targets[] = {
        &m_Progress.clears[g_Session->run.character],
        &m_Progress.clears[SCORE_ALL_SHOTS],
    };
    for (int32_t i = 0; i < 2; i++) {
        if (g_Session->stats.continues_used == 0) {
            targets[i]->no_continues[difficulty] |= bit;
        }
        targets[i]->with_continues[difficulty] |= bit;
    }
}

void Progress_MarkExtraCleared(void)
{
    if (g_Session->run.in_replay) {
        return;
    }
    const int32_t difficulty = g_Session->run.difficulty;
    CLEARS *const clears = m_Progress.clears;
    clears[g_Session->run.character].no_continues[difficulty] |= CLEAR_FINAL_A;
    clears[SCORE_ALL_SHOTS].with_continues[difficulty] |= CLEAR_FINAL_A;
    m_Progress.play_stats.counts[difficulty].clears++;
}

bool Progress_MarkCleared(
    const int32_t shot, const int32_t difficulty, const int32_t stage,
    const bool continued)
{
    const uint16_t mark = stage == STAGE_6B ? CLEAR_FINAL_B : CLEAR_FINAL_A;
    PLAY_STATS *const stats = &m_Progress.play_stats;
    stats->counts[difficulty].clears++;
    stats->counts[M_ALL_DIFFICULTIES].clears++;
    CLEARS *const clear = &m_Progress.clears[shot];
    CLEARS *const all = &m_Progress.clears[SCORE_ALL_SHOTS];
    bool was_cleared;
    if (!continued) {
        was_cleared = M_HasMainClear(clear->no_continues, mark);
        clear->no_continues[difficulty] |= mark;
        all->no_continues[difficulty] |= mark;
    } else {
        was_cleared = M_HasMainClear(clear->with_continues, mark);
    }
    clear->with_continues[difficulty] |= mark;
    all->with_continues[difficulty] |= mark;
    stats->bgm_heard[M_ENDING_BGM] = 1;
    stats->bgm_heard[M_STAFF_BGM] = 1;
    return was_cleared;
}

bool Progress_TakeEndingSkip(const int32_t shot)
{
    CLEARS *const clear = &m_Progress.clears[shot];
    const bool can_skip = clear->can_skip_ending != 0;
    clear->can_skip_ending = 0;
    m_Progress.play_stats.bgm_heard[M_ENDING_BGM] = M_ENDING_BGM;
    return can_skip;
}

void Progress_ClearAllStages(void)
{
    for (int32_t shot = 0; shot < SCORE_SHOT_SLOT_COUNT; shot++) {
        CLEARS *const clear = &m_Progress.clears[shot];
        memset(clear->no_continues, 0xff, sizeof(clear->no_continues));
        memset(clear->with_continues, 0xff, sizeof(clear->with_continues));
    }
    for (int32_t i = 0; i < SPELL_CARD_COUNT; i++) {
        SPELL_CARD_HISTORY *const card = &m_Progress.spell_cards[i];
        for (int32_t shot = 0; shot < SCORE_SHOT_SLOT_COUNT; shot++) {
            card->attempts[shot]++;
        }
    }
}

void Progress_KeepPracticeScore(
    const int32_t shot, const int32_t stage, const int32_t difficulty,
    const uint32_t score)
{
    uint32_t *const kept = &m_Progress.practice[shot].scores[stage][difficulty];
    if (*kept < score) {
        *kept = score;
    }
}

void Progress_AddSpellCardAttempt(
    const int32_t index, const char *const name, const char *const comment)
{
    if (g_Session->run.in_replay) {
        return;
    }
    SPELL_CARD_HISTORY *const card = M_Card(index);
    M_StoreText(card->name, sizeof(card->name), name);
    M_StoreText(card->comment, sizeof(card->comment), comment);
    M_Check(card);
    const int32_t shot = g_Session->run.character;
    uint32_t *const attempts = g_Session->run.in_spell_card_practice
        ? card->practice_attempts
        : card->attempts;
    M_CountUp(&attempts[shot]);
    M_CountUp(&attempts[SCORE_ALL_SHOTS]);
    card->difficulty = (uint8_t)g_Session->run.difficulty;
    M_Seal(card);
}

// Copies text, encoded as CP932, into size bytes of out, padded with zeros.
static void M_StoreNote(
    uint8_t *const out, const size_t size, const char *const text)
{
    memset(out, 0, size);
    M_StoreText(out, size, text);
}

void Progress_AddSpellCardCapture(
    const int32_t index, const int32_t bonus, const char *const note,
    const char *const note2)
{
    if (g_Session->run.in_replay) {
        return;
    }
    SPELL_CARD_HISTORY *const card = M_Card(index);
    M_Check(card);
    card->difficulty = (uint8_t)g_Session->run.difficulty;
    uint32_t *max_bonus = card->max_bonus;
    uint32_t *captures = card->captures;
    if (g_Session->run.in_spell_card_practice) {
        M_StoreNote(card->note, sizeof(card->note), note);
        M_StoreNote(card->note2, sizeof(card->note2), note2);
        max_bonus = card->practice_max_bonus;
        captures = card->practice_captures;
    }
    const int32_t slots[] = { g_Session->run.character, SCORE_ALL_SHOTS };
    for (int32_t i = 0; i < 2; i++) {
        // The original compares the bonus as unsigned.
        if (max_bonus[slots[i]] < (uint32_t)bonus) {
            max_bonus[slots[i]] = (uint32_t)bonus;
        }
        M_CountUp(&captures[slots[i]]);
    }
    M_Seal(card);
    m_Progress.entry.spell_cards[index]++;
}

void Progress_RestoreSpellCards(void)
{
    memcpy(
        m_Progress.spell_cards, m_SavedSpellCards,
        sizeof(m_Progress.spell_cards));
}

void Progress_CountPlay(void)
{
    if (g_Session->run.in_replay || g_Session->run.in_spell_card_practice
        || g_Session->run.score_disabled) {
        return;
    }
    PLAY_COUNTS *const counts = m_Progress.play_stats.counts;
    const int32_t difficulty = g_Session->run.difficulty;
    const int32_t shot = g_Session->run.character + 1;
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
    PLAY_COUNTS *const counts = m_Progress.play_stats.counts;
    const int32_t difficulty = g_Session->run.difficulty;
    const int32_t shot = g_Session->run.character + 1;
    M_CountPlayUp(&counts[difficulty].plays[0]);
    M_CountPlayUp(&counts[M_ALL_DIFFICULTIES].plays[0]);
    M_CountPlayUp(&counts[difficulty].plays[shot]);
    M_CountPlayUp(&counts[M_ALL_DIFFICULTIES].plays[shot]);
    M_CountPlayUp(&counts[difficulty].continues);
    M_CountPlayUp(&counts[M_ALL_DIFFICULTIES].continues);
}

void Progress_CountPause(void)
{
    m_Progress.entry.pauses++;
}

void Progress_SumTotals(void)
{
    PLAY_COUNTS *const counts = m_Progress.play_stats.counts;
    int32_t clears = 0;
    int32_t continues = 0;
    for (int32_t d = 0; d < SCORE_DIFFICULTY_COUNT; d++) {
        clears += counts[d].clears;
        continues += counts[d].continues;
    }
    counts[M_ALL_DIFFICULTIES].clears = clears;
    counts[M_ALL_DIFFICULTIES].continues = continues;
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

void Progress_StopPlayTime(void)
{
    if (!g_Session->run.in_replay) {
        Progress_AddPlayTime();
    }
    m_PlayStart = 0;
}

bool Progress_HasExtraOpen(const int32_t shot)
{
    if (shot >= M_TEAM_COUNT) {
        return true;
    }
    return M_HasMainClear(m_Progress.clears[shot].no_continues, CLEAR_FINAL_B);
}

bool Progress_AnyShotHasExtraOpen(void)
{
    for (int32_t shot = 0; shot < M_TEAM_COUNT; shot++) {
        if (Progress_HasExtraOpen(shot)) {
            return true;
        }
    }
    return false;
}

bool Progress_HasClearedFinalA(const int32_t shot)
{
    if (shot >= M_TEAM_COUNT) {
        return true;
    }
    const uint16_t *const cleared = m_Progress.clears[shot].with_continues;
    return M_HasMainClear(cleared, CLEAR_FINAL_A);
}

bool Progress_AnyShotHasClearedFinalA(void)
{
    for (int32_t shot = 0; shot < M_TEAM_COUNT; shot++) {
        if (Progress_HasClearedFinalA(shot)) {
            return true;
        }
    }
    return false;
}

bool Progress_AllShotsHaveExtraOpen(void)
{
    for (int32_t shot = 0; shot < M_TEAM_COUNT; shot++) {
        if (!Progress_HasExtraOpen(shot)) {
            return false;
        }
    }
    return true;
}

bool Progress_IsSpellCardSeen(const int32_t card)
{
    if (card >= SPELL_CARD_FIRST_LAST_WORD) {
        return Progress_IsLastWordOpen(card);
    }
    return Progress_WasAttempted(card);
}

bool Progress_WasAttempted(const int32_t card)
{
    const SPELL_CARD_HISTORY *const history = M_Card(card);
    return history->attempts[SCORE_ALL_SHOTS] != 0
        || history->practice_attempts[SCORE_ALL_SHOTS] != 0;
}

bool Progress_IsLastWordOpen(const int32_t card)
{
    ASSERT(card >= SPELL_CARD_FIRST_LAST_WORD && card < SPELL_CARD_COUNT);
    const int32_t slot = card - SPELL_CARD_FIRST_LAST_WORD;
    return m_Progress.last_words.open[slot] == card;
}

int32_t Progress_GetSpellCardDifficulty(const int32_t card)
{
    for (int32_t list = 0; list < M_CARD_LIST_COUNT; list++) {
        for (int32_t i = 0; i < m_CardLists[list].count; i++) {
            if (m_CardLists[list].cards[i] == card) {
                return list;
            }
        }
    }
    return PROGRESS_LAST_WORD_DIFFICULTY;
}

bool Progress_IsLastSpell(const int32_t card)
{
    for (int32_t i = 0; i < M_LAST_SPELL_COUNT; i++) {
        if (m_LastSpells[i] == card) {
            return true;
        }
    }
    return false;
}

void Progress_UnlockLastWords(void)
{
    int32_t practice_captures = 0;
    for (int32_t card = 0; card < SPELL_CARD_COUNT; card++) {
        if (M_WasPracticeCaptured(card)) {
            practice_captures++;
        }
    }
    int32_t last_spell_captures = 0;
    for (int32_t i = 0; i < M_LAST_SPELL_COUNT; i++) {
        if (M_WasPracticeCaptured(m_LastSpells[i])) {
            last_spell_captures++;
        }
    }
    int32_t final_b_clears = 0;
    int32_t extra_clears = 0;
    for (int32_t shot = 0; shot < SCORE_SHOT_COUNT; shot++) {
        const uint16_t *const cleared = m_Progress.clears[shot].no_continues;
        if (M_HasMainClear(cleared, CLEAR_FINAL_B)) {
            final_b_clears++;
        }
        if ((cleared[DIFFICULTY_EXTRA] & 1 << STAGE_EXTRA) != 0) {
            extra_clears++;
        }
    }
    bool marisa_normal = true;
    for (int32_t i = 0; i < m_CardLists[DIFFICULTY_NORMAL].count; i++) {
        if (!M_WasCaptured(m_NormalCards[i], SHOT_TYPE_MARISA)) {
            marisa_normal = false;
        }
    }
    const uint16_t *const reimu =
        m_Progress.clears[SHOT_TYPE_REIMU].no_continues;
    const uint16_t lunatic =
        m_Progress.clears[SCORE_ALL_SHOTS].with_continues[DIFFICULTY_LUNATIC];
    const bool opens[LAST_WORD_SLOT_COUNT] = {
        final_b_clears >= 2,
        final_b_clears >= 3,
        practice_captures >= 50,
        final_b_clears >= 4,
        M_WasCaptured(137, SCORE_ALL_SHOTS),
        last_spell_captures >= 15,
        M_WasCaptured(195, SCORE_ALL_SHOTS) && Progress_WasAttempted(204)
            && M_WasCaptured(145, SCORE_ALL_SHOTS),
        M_WereAttempted(208, 210),
        M_WereAttempted(205, 207) && Progress_WasAttempted(211),
        marisa_normal,
        ((reimu[DIFFICULTY_HARD] | reimu[DIFFICULTY_LUNATIC]) & CLEAR_FINAL_B)
            != 0,
        practice_captures >= 120,
        final_b_clears >= 6,
        extra_clears >= 3,
        last_spell_captures >= 30,
        (lunatic & (CLEAR_FINAL_A | CLEAR_FINAL_B)) != 0,
        M_WereAttempted(205, 220),
    };
    for (int32_t slot = 0; slot < LAST_WORD_SLOT_COUNT; slot++) {
        if (opens[slot]) {
            m_Progress.last_words.open[slot] =
                (uint8_t)(SPELL_CARD_FIRST_LAST_WORD + slot);
        }
    }
}
