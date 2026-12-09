#include "th06/progress.h"

#include "th06/session.h"

#include "core/base/assert.h"
#include "core/base/cp932.h"
#include "core/base/memory.h"
#include "core/base/string.h"
#include "core/io/reader.h"
#include "stg/random.h"

#include <string.h>

#define M_CLEAR 99
#define M_MAX_ATTEMPTS 9999
#define M_SPELL_CARD_BYTES 64

static PROGRESS m_Progress;
const PROGRESS *const g_Progress = &m_Progress;

static void M_InitSpellCard(
    SPELL_CARD_HISTORY *const card, const uint16_t index)
{
    uint8_t bytes[M_SPELL_CARD_BYTES];
    for (int32_t i = 0; i < M_SPELL_CARD_BYTES; i += 2) {
        const uint16_t value = Random_U16();
        bytes[i] = (uint8_t)value;
        bytes[i + 1] = (uint8_t)(value >> 8);
    }
    READER reader;
    Reader_OpenBuffer(&reader, bytes, sizeof(bytes), nullptr);
    Reader_Skip(&reader, 9);
    Reader_ReadBytes(
        &reader, card->header.reserved, sizeof(card->header.reserved));
    card->bonus = Reader_ReadI32(&reader);
    Reader_Skip(&reader, 2);
    card->checksum = Reader_ReadU8(&reader);
    Reader_ReadBytes(&reader, card->history, sizeof(card->history));
    Reader_ReadBytes(&reader, card->name_bytes, sizeof(card->name_bytes));
    card->name[0] = '\0';
    card->header.magic = 0x4b544143;
    card->header.size = M_SPELL_CARD_BYTES;
    card->header.size2 = M_SPELL_CARD_BYTES;
    card->header.version = 0x10;
    card->index = index;
    card->attempts = 0;
    card->captures = 0;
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
    if (length > sizeof(card->name_bytes) - 1) {
        length = sizeof(card->name_bytes) - 1;
    }
    memcpy(card->name_bytes, bytes, length);
    card->name_bytes[length] = 0;
    Mem_Free(bytes);
    char *decoded;
    if (Result_Ignore(
            Cp932_Decode((const char *)card->name_bytes, length, &decoded))) {
        memcpy(card->name, decoded, strlen(decoded) + 1);
        Mem_Free(decoded);
    } else {
        card->name[0] = '\0';
    }
}

void Progress_Reset(void)
{
    memset(&m_Progress, 0, sizeof(m_Progress));
}

void Progress_LoadTitleProgress(void)
{
    const SCORE_FILE *const file = Saves_GetScoreFile();
    Saves_LoadClears(file, m_Progress.clears);
    Saves_LoadPractice(file, m_Progress.practice);
}

void Progress_LoadGameProgress(void)
{
    for (uint16_t i = 0; i < SPELL_CARD_COUNT; i++) {
        M_InitSpellCard(&m_Progress.spell_cards[i], i);
    }
    const int32_t shot =
        g_Session->run.character * 2 + g_Session->run.shot_type;
    const int32_t difficulty = g_Session->run.difficulty;
    Session_SetHighScore(
        Saves_GetHighScore(Saves_GetScoreFile(), shot, difficulty));
    Progress_Load();
    if (g_Session->run.in_practice) {
        Session_SetHighScore(
            m_Progress.practice[shot][g_Session->run.stage][difficulty].score);
    }
}

void Progress_Load(void)
{
    const SCORE_FILE *const file = Saves_GetScoreFile();
    Saves_LoadSpellCards(file, m_Progress.spell_cards);
    Saves_LoadClears(file, m_Progress.clears);
    Saves_LoadPractice(file, m_Progress.practice);
}

bool Progress_MarkCleared(
    const int32_t shot, const int32_t difficulty, const bool continued)
{
    CLEARS *const clear = &m_Progress.clears[shot];
    bool was_cleared;
    if (continued) {
        was_cleared = clear->with_continues[difficulty] == M_CLEAR;
    } else {
        was_cleared = clear->without_continues[difficulty] == M_CLEAR;
        clear->without_continues[difficulty] = M_CLEAR;
    }
    clear->with_continues[difficulty] = M_CLEAR;
    return was_cleared;
}

void Progress_MarkStageReached(void)
{
    if (g_Session->run.in_replay) {
        return;
    }
    CLEARS *const clear =
        &m_Progress
             .clears[g_Session->run.character * 2 + g_Session->run.shot_type];
    const int32_t difficulty = g_Session->run.difficulty;
    const int32_t reached = g_Session->run.stage - 1;
    if (g_Session->stats.continues_used == 0
        && clear->without_continues[difficulty] < reached) {
        clear->without_continues[difficulty] = (uint8_t)reached;
    }
    if (clear->with_continues[difficulty] < reached) {
        clear->with_continues[difficulty] = (uint8_t)reached;
    }
}

void Progress_ClearAllStages(void)
{
    for (int32_t shot = 0; shot < SCORE_SHOT_COUNT; shot++) {
        CLEARS *const clear = &m_Progress.clears[shot];
        memset(clear->without_continues, M_CLEAR, 5);
        memset(clear->with_continues, M_CLEAR, 5);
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

void Progress_AddSpellCardAttempt(
    const int32_t index, const char *const name, const int32_t bonus)
{
    if (g_Session->run.in_replay) {
        return;
    }
    SPELL_CARD_HISTORY *const card = M_Card(index);
    M_StoreName(card, name);
    uint8_t sum = 0;
    for (size_t i = 0; card->name_bytes[i] != 0; i++) {
        sum = (uint8_t)(sum + card->name_bytes[i]);
    }
    if (card->checksum != sum) {
        card->captures = 0;
        card->attempts = 0;
        card->checksum = sum;
    }
    card->bonus = bonus;
    if (card->attempts < M_MAX_ATTEMPTS) {
        card->attempts++;
    }
}

void Progress_AddSpellCardCapture(const int32_t index)
{
    if (g_Session->run.in_replay) {
        return;
    }
    SPELL_CARD_HISTORY *const card = M_Card(index);
    card->captures++;
    for (int32_t i = 4; i > 0; i--) {
        card->history[i] = card->history[i - 1];
    }
    card->history[0] =
        (uint8_t)(g_Session->run.character * 2 + g_Session->run.shot_type);
}

bool Progress_IsExtraUnlocked(const int32_t shot)
{
    const uint8_t *const cleared = m_Progress.clears[shot].without_continues;
    return cleared[1] == M_CLEAR || cleared[2] == M_CLEAR
        || cleared[3] == M_CLEAR;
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
