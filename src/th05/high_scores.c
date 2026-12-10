#include "th05/high_scores.h"

#include "core/base/assert.h"
#include "core/host.h"
#include "pc98/zun/random.h"

#include <string.h>

static HIGH_SCORES m_HighScores;
const HIGH_SCORES *const g_HighScores = &m_HighScores;

static struct {
    HIGH_SCORE_FILE file;
    PROGRAM_KIND program;
    CHARACTER character;
    uint8_t rank;
    bool loaded;
    bool process;
    bool selected;
    bool decoded;
    bool save_pending;
} m_Store;

static const uint8_t m_ContinueName[HIGH_SCORE_NAME_LENGTH] = {
    0xac, 0xb8, 0xb7, 0xbd, 0xb2, 0xb7, 0xbe, 0xae,
};

static void M_Encode(HIGH_SCORE_LIST *const list)
{
    const uint16_t key = Random_U15();
    const uint8_t mask = m_Store.program == PROGRAM_MAIN
        ? (uint8_t)(key >> 8)
        : (uint8_t)Random_U15();
    Saves_EncodeList(list, (uint8_t)key, mask);
}

static bool M_Present(void)
{
    return m_Store.file.size >= HIGH_SCORE_FILE_SIZE;
}

static size_t M_Index(const CHARACTER character, const uint8_t rank)
{
    return character * HIGH_SCORE_RANK_COUNT + rank;
}

static void M_Recreate(void)
{
    HIGH_SCORE_LIST *const list = &m_HighScores.first;
    Saves_ResetList(list);
    if (m_Store.file.size > HIGH_SCORE_FILE_SIZE) {
        m_Store.file.size = HIGH_SCORE_FILE_SIZE;
    }
    uint8_t ranked[HIGH_SCORE_LIST_SIZE] = {};
    memcpy(ranked, list->stages, sizeof(ranked));
    for (size_t index = 0; index < HIGH_SCORE_LIST_COUNT; index++) {
        const bool extra = m_Store.program == PROGRAM_OPENING
            && index % HIGH_SCORE_RANK_COUNT == HIGH_SCORE_RANK_EXTRA;
        if (extra) {
            memset(list->stages, HIGH_SCORE_GAIJI_ZERO + 1, sizeof(ranked));
        } else {
            memcpy(list->stages, ranked, sizeof(ranked));
        }
        M_Encode(list);
        Saves_WriteList(&m_Store.file, index, list);
        Saves_DecodeList(list);
    }
    m_Store.decoded = true;
    m_Store.save_pending = true;
}

RESULT HighScores_Load(void)
{
    ASSERT(!m_Store.loaded);
    MUST(Saves_LoadHighScores(
        Host_GetFiles(), Host_GetUserFiles(), &m_Store.file));
    m_Store.loaded = true;
    return OK;
}

void HighScores_Free(void)
{
    HighScores_EndProcess();
    Saves_FreeHighScores(&m_Store.file);
    memset(&m_Store, 0, sizeof(m_Store));
}

void HighScores_BeginProcess(const PROGRAM_KIND program)
{
    ASSERT(m_Store.loaded && !m_Store.process);
    ASSERT(program >= PROGRAM_OPENING && program <= PROGRAM_ENDING);
    m_Store.program = program;
    m_Store.process = true;
    memset(&m_HighScores, 0, sizeof(m_HighScores));
}

void HighScores_EndProcess(void)
{
    m_Store.process = false;
    m_Store.selected = m_Store.decoded = false;
    memset(&m_HighScores, 0, sizeof(m_HighScores));
}

void HighScores_ReadClearData(void)
{
    ASSERT(m_Store.process && m_Store.program == PROGRAM_OPENING);
    m_HighScores.extra_unlocked = false;
    for (CHARACTER character = CHARACTER_REIMU; character < CHARACTER_COUNT;
         character++) {
        for (uint8_t rank = 0; rank < HIGH_SCORE_RANK_COUNT; rank++) {
            if (HighScores_LoadList(character, rank)) {
                break;
            }
            const bool cleared =
                m_HighScores.first.cleared == HIGH_SCORE_CLEARED;
            m_HighScores.cleared[character][rank] = cleared;
            if (rank != HIGH_SCORE_RANK_EXTRA) {
                m_HighScores.extra_unlocked |= cleared;
            }
        }
    }
    for (size_t character = 0; character < CHARACTER_COUNT; character++) {
        bool playable = false;
        for (uint8_t rank = 0; rank < HIGH_SCORE_RANK_EXTRA; rank++) {
            playable |= m_HighScores.cleared[character][rank];
        }
        m_HighScores.extra_playable[character] = playable;
    }
}

bool HighScores_LoadList(const CHARACTER character, const uint8_t rank)
{
    ASSERT(m_Store.process);
    ASSERT(character >= CHARACTER_REIMU && character < CHARACTER_COUNT);
    ASSERT(rank < HIGH_SCORE_RANK_COUNT);
    m_Store.character = character;
    m_Store.rank = rank;
    m_Store.selected = true;
    HIGH_SCORE_LIST *const list = &m_HighScores.first;
    if (m_Store.program == PROGRAM_MAIN) {
        if (m_Store.file.size > 0) {
            Saves_ReadList(&m_Store.file, M_Index(character, rank), list);
            Saves_DecodeList(list);
        }
        m_Store.decoded = true;
        return false;
    }
    if (M_Present()) {
        Saves_ReadList(&m_Store.file, M_Index(character, rank), list);
        const uint16_t delta = Saves_DecodeList(list);
        const bool intact = m_Store.program == PROGRAM_OPENING
            ? delta == 0
            : (uint8_t)delta == 0;
        if (intact) {
            m_Store.decoded = true;
            return false;
        }
    }
    M_Recreate();
    return true;
}

HIGH_SCORES *HighScores_Edit(void)
{
    ASSERT(m_Store.process);
    return &m_HighScores;
}

void HighScores_QueueSave(void)
{
    ASSERT(m_Store.process && m_Store.program != PROGRAM_OPENING);
    ASSERT(m_Store.selected && m_Store.decoded);
    HIGH_SCORE_LIST *const list = &m_HighScores.first;
    M_Encode(list);
    const size_t index = M_Index(m_Store.character, m_Store.rank);
    Saves_WriteList(&m_Store.file, index, list);
    if (m_Store.program == PROGRAM_MAIN) {
        Saves_DecodeList(list);
    } else {
        m_Store.decoded = false;
        for (size_t other = 0; other < HIGH_SCORE_LIST_COUNT; other++) {
            Saves_ReadList(&m_Store.file, other, list);
            Saves_DecodeList(list);
            M_Encode(list);
            Saves_WriteList(&m_Store.file, other, list);
        }
    }
    m_Store.save_pending = true;
}

void HighScores_MarkClear(void)
{
    ASSERT(m_Store.process && m_Store.program == PROGRAM_ENDING);
    ASSERT(m_Store.selected && m_Store.decoded);
    m_HighScores.first.cleared = HIGH_SCORE_CLEARED;
}

RESULT HighScores_FlushSaves(void)
{
    if (!m_Store.save_pending) {
        return OK;
    }
    m_Store.save_pending = false;
    return Saves_SaveHighScores(Host_GetUserFiles(), &m_Store.file);
}

void HighScores_LoadTop(
    const CHARACTER character, const uint8_t rank,
    uint8_t out[HIGH_SCORE_DIGITS])
{
    ASSERT(m_Store.program == PROGRAM_MAIN);
    HighScores_LoadList(character, rank);
    for (size_t digit = 0; digit < HIGH_SCORE_DIGITS; digit++) {
        const uint8_t stored = m_HighScores.first.scores[0][digit];
        out[digit] = (uint8_t)(stored - HIGH_SCORE_GAIJI_ZERO);
    }
}

void HighScores_SaveContinue(
    const CHARACTER character, const uint8_t rank, const STAGE stage,
    const bool turbo, const uint8_t digits[HIGH_SCORE_DIGITS])
{
    ASSERT(m_Store.process && m_Store.program == PROGRAM_MAIN);
    ASSERT(character >= CHARACTER_REIMU && character < CHARACTER_COUNT);
    ASSERT(rank < HIGH_SCORE_RANK_COUNT);
    if (!turbo) {
        return;
    }
    m_Store.character = character;
    m_Store.rank = rank;
    m_Store.selected = m_Store.decoded = true;
    HIGH_SCORE_LIST *const list = &m_HighScores.first;
    const uint8_t place =
        Saves_InsertHighScore(list, digits, stage, END_SEQUENCE_SCORE);
    if (place != HIGH_SCORE_NO_ENTRY) {
        memcpy(list->names[place], m_ContinueName, sizeof(m_ContinueName));
        HighScores_QueueSave();
    }
}
