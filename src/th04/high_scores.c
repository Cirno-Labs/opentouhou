#include "th04/high_scores.h"

#include "core/base/assert.h"
#include "pc98/zun/random.h"

#include <string.h>

#define M_SECTION_COUNT (CHARACTER_COUNT * HIGH_SCORES_RANKS)
#define M_FILE_SIZE (HIGH_SCORES_SECTION_SIZE * M_SECTION_COUNT)
#define M_GAIJI_ZERO 0xa0
#define M_GAIJI_DOT 0xc4
#define M_GAIJI_ALL 0xe9

static HIGH_SCORES m_HighScores;
const HIGH_SCORES *const g_HighScores = &m_HighScores;

static struct {
    VFS *user;
    uint8_t *bytes;
    size_t size;
    PROGRAM_KIND program;
    CHARACTER character;
    uint8_t rank;
    bool present;
    bool process;
    bool selected;
    bool decoded;
    bool failed;
} m_Store;

static const uint8_t m_ContinueName[8] = {
    0xac, 0xb8, 0xb7, 0xbd, 0xb2, 0xb7, 0xbe, 0xae,
};

static void M_Pack(
    const HIGH_SCORE_SECTION *const section,
    uint8_t bytes[HIGH_SCORES_SECTION_SIZE])
{
    bytes[0] = section->keys[0];
    bytes[1] = section->keys[1];
    bytes[2] = (uint8_t)section->checksum;
    bytes[3] = (uint8_t)(section->checksum >> 8);
    memcpy(bytes + 4, section->names, 90);
    memcpy(bytes + 94, section->scores, 80);
    bytes[174] = section->cleared;
    bytes[175] = section->reserved;
    memcpy(bytes + 176, section->stages, 10);
    memcpy(bytes + 186, section->unused, 10);
}

static void M_Unpack(
    const uint8_t bytes[HIGH_SCORES_SECTION_SIZE],
    HIGH_SCORE_SECTION *const section)
{
    section->keys[0] = bytes[0];
    section->keys[1] = bytes[1];
    section->checksum = (uint16_t)(bytes[2] | ((uint16_t)bytes[3] << 8));
    memcpy(section->names, bytes + 4, 90);
    memcpy(section->scores, bytes + 94, 80);
    section->cleared = bytes[174];
    section->reserved = bytes[175];
    memcpy(section->stages, bytes + 176, 10);
    memcpy(section->unused, bytes + 186, 10);
}

static uint8_t M_Rotate(const uint8_t value)
{
    return (uint8_t)((value >> 3) | (value << 5));
}

static uint16_t M_Checksum(const uint8_t bytes[HIGH_SCORES_SECTION_SIZE])
{
    uint16_t sum = 0;
    for (size_t i = 4; i < HIGH_SCORES_SECTION_SIZE; i++) {
        sum = (uint16_t)(sum + bytes[i]);
    }
    return sum;
}

static void M_Encode(HIGH_SCORE_SECTION *const section)
{
    uint8_t bytes[HIGH_SCORES_SECTION_SIZE];
    M_Pack(section, bytes);
    section->checksum = M_Checksum(bytes);
    const uint16_t key = Random_U15();
    section->keys[0] = (uint8_t)key;
    section->keys[1] = m_Store.program == PROGRAM_MAIN //
        ? (uint8_t)(key >> 8)
        : (uint8_t)Random_U15();
    bytes[0] = section->keys[0];
    bytes[1] = section->keys[1];
    bytes[2] = (uint8_t)section->checksum;
    bytes[3] = (uint8_t)(section->checksum >> 8);
    uint8_t feedback = 0;
    for (size_t i = HIGH_SCORES_SECTION_SIZE; i-- > 4;) {
        bytes[i] = (uint8_t)(bytes[i] - bytes[0] - feedback);
        feedback = M_Rotate(bytes[i]) ^ bytes[1];
    }
    M_Unpack(bytes, section);
}

static uint16_t M_Decode(HIGH_SCORE_SECTION *const section)
{
    uint8_t bytes[HIGH_SCORES_SECTION_SIZE];
    M_Pack(section, bytes);
    for (size_t i = 4; i < HIGH_SCORES_SECTION_SIZE - 1; i++) {
        bytes[i] = (uint8_t)(bytes[i] + bytes[0]
                             + (M_Rotate(bytes[i + 1]) ^ bytes[1]));
    }
    bytes[HIGH_SCORES_SECTION_SIZE - 1] =
        (uint8_t)(bytes[HIGH_SCORES_SECTION_SIZE - 1] + bytes[0]);
    const uint16_t delta = (uint16_t)(section->checksum - M_Checksum(bytes));
    M_Unpack(bytes, section);
    return delta;
}

static bool M_DecodeBoth(void)
{
    if (M_Decode(&m_HighScores.first) != 0) {
        return false;
    }
    return (uint8_t)M_Decode(&m_HighScores.second) == 0;
}

static RESULT M_Ready(void)
{
    ASSERT(m_Store.user != nullptr && m_Store.process);
    FAIL_IF(
        m_Store.failed,
        "TH04 score store requires shutdown after a failed write");
    return OK;
}

static void M_Read(const size_t index, HIGH_SCORE_SECTION *const section)
{
    uint8_t bytes[HIGH_SCORES_SECTION_SIZE];
    M_Pack(section, bytes);
    const size_t offset = index * HIGH_SCORES_SECTION_SIZE;
    if (offset < m_Store.size) {
        const size_t remaining = m_Store.size - offset;
        memcpy(
            bytes, m_Store.bytes + offset,
            remaining < HIGH_SCORES_SECTION_SIZE //
                ? remaining
                : HIGH_SCORES_SECTION_SIZE);
    }
    M_Unpack(bytes, section);
}

static void M_Write(const size_t index, const HIGH_SCORE_SECTION *const section)
{
    const size_t offset = index * HIGH_SCORES_SECTION_SIZE;
    const size_t end = offset + HIGH_SCORES_SECTION_SIZE;
    if (end > m_Store.size) {
        m_Store.bytes = Mem_Realloc(m_Store.bytes, end);
        memset(m_Store.bytes + m_Store.size, 0, end - m_Store.size);
        m_Store.size = end;
    }
    M_Pack(section, m_Store.bytes + offset);
}

static RESULT M_Publish(void)
{
    const RESULT result =
        Vfs_Write(m_Store.user, "GENSOU.SCR", m_Store.bytes, m_Store.size);
    if (!IS_OK(result)) {
        m_Store.failed = true;
    }
    return result;
}

static RESULT M_Recreate(void)
{
    HIGH_SCORE_SECTION *const section = &m_HighScores.first;
    for (size_t place = 0; place < HIGH_SCORES_PLACES; place++) {
        memset(section->names[place], M_GAIJI_DOT, HIGH_SCORES_NAME_LENGTH);
        section->names[place][HIGH_SCORES_NAME_LENGTH] = 0;
        memset(section->scores[place], M_GAIJI_ZERO, 8);
        if (place == 0) {
            section->scores[place][5] = M_GAIJI_ZERO + 1;
        } else {
            section->scores[place][4] = (uint8_t)(M_GAIJI_ZERO + 10 - place);
        }
        section->stages[place] = (uint8_t)(M_GAIJI_ZERO + 5 - place / 2);
    }
    section->cleared = 25;
    m_Store.bytes = Mem_Realloc(m_Store.bytes, M_FILE_SIZE);
    m_Store.size = M_FILE_SIZE;
    m_Store.present = true;
    for (size_t index = 0; index < M_SECTION_COUNT; index++) {
        M_Encode(section);
        M_Write(index, section);
        if (m_Store.program == PROGRAM_OPENING) {
            M_DecodeBoth();
        } else {
            M_Decode(section);
        }
    }
    m_Store.decoded = true;
    return M_Publish();
}

RESULT HighScores_Init(VFS *const original_files, VFS *const user_files)
{
    ASSERT(m_Store.user == nullptr);
    FAIL_IF(
        original_files == nullptr || user_files == nullptr
            || original_files == user_files,
        "TH04 scores require separate original and user filesystems");
    const bool user = Vfs_Exists(user_files, "GENSOU.SCR");
    const bool original = !user && Vfs_Exists(original_files, "GENSOU.SCR");
    uint8_t *bytes = nullptr;
    size_t size = 0;
    if (user || original) {
        READER reader;
        MUST(Vfs_Open(
            user ? user_files : original_files, "GENSOU.SCR", VFS_STREAM,
            &reader));
        size = Reader_Remaining(&reader);
        bytes = Reader_ReadAlloc(&reader, size, &g_HeapAllocator);
        const RESULT result = Reader_Result(&reader);
        Reader_Close(&reader);
        if (!IS_OK(result)) {
            Mem_Free(bytes);
            return result;
        }
    }
    m_Store.user = user_files;
    m_Store.bytes = bytes;
    m_Store.size = size;
    m_Store.present = size >= M_FILE_SIZE;
    return OK;
}

void HighScores_Shutdown(void)
{
    HighScores_EndProcess();
    Mem_Free(m_Store.bytes);
    memset(&m_Store, 0, sizeof(m_Store));
}

void HighScores_BeginProcess(const PROGRAM_KIND program)
{
    ASSERT(m_Store.user != nullptr && !m_Store.process && !m_Store.failed);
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

RESULT HighScores_LoadRanking(const uint8_t rank, bool *const recreated)
{
    MUST(M_Ready());
    ASSERT(m_Store.program == PROGRAM_OPENING && rank < HIGH_SCORES_RANKS);
    if (m_Store.present) {
        M_Read(rank, &m_HighScores.first);
        M_Read(rank + HIGH_SCORES_RANKS, &m_HighScores.second);
        if (M_DecodeBoth()) {
            m_Store.decoded = true;
            *recreated = false;
            return OK;
        }
    }
    MUST(M_Recreate());
    *recreated = true;
    return OK;
}

RESULT HighScores_ReadClearData(void)
{
    MUST(M_Ready());
    ASSERT(m_Store.program == PROGRAM_OPENING);
    for (uint8_t rank = 0; rank < HIGH_SCORES_RANKS; rank++) {
        bool recreated;
        MUST(HighScores_LoadRanking(rank, &recreated));
        if (recreated) {
            break;
        }
        const uint8_t masks[] = {
            m_HighScores.first.cleared,
            m_HighScores.second.cleared,
        };
        for (size_t character = 0; character < CHARACTER_COUNT; character++) {
            const uint8_t mask = masks[character] > 3 ? 0 : masks[character];
            m_HighScores.cleared[character][rank] = mask;
            if (rank != 0) {
                m_HighScores.extra_unlocked |= mask;
            }
        }
    }
    return OK;
}

static RESULT M_Name(
    const HIGH_SCORE_SECTION *const section, const uint8_t place,
    uint8_t out[HIGH_SCORES_SECTION_SIZE], size_t *const length)
{
    uint8_t bytes[HIGH_SCORES_SECTION_SIZE];
    M_Pack(section, bytes);
    const size_t start = 4 + place * (HIGH_SCORES_NAME_LENGTH + 1);
    const uint8_t *const end = memchr(bytes + start, 0, sizeof(bytes) - start);
    FAIL_IF(end == nullptr, "Score name has no terminator in its section");
    *length = (size_t)(end - (bytes + start));
    memcpy(out, bytes + start, *length);
    out[*length] = 0;
    return OK;
}

RESULT HighScores_GetRankingName(
    const CHARACTER character, const uint8_t place,
    uint8_t out[HIGH_SCORES_SECTION_SIZE], size_t *const length)
{
    ASSERT(m_Store.program == PROGRAM_OPENING);
    ASSERT(character >= CHARACTER_REIMU && character < CHARACTER_COUNT);
    ASSERT(place < HIGH_SCORES_PLACES);
    *length = 0;
    out[0] = 0;
    MUST(M_Ready());
    return M_Name(
        character == CHARACTER_REIMU //
            ? &m_HighScores.first
            : &m_HighScores.second,
        place, out, length);
}

RESULT HighScores_GetSectionName(
    const uint8_t place, uint8_t out[HIGH_SCORES_SECTION_SIZE],
    size_t *const length)
{
    ASSERT(m_Store.program != PROGRAM_OPENING && place < HIGH_SCORES_PLACES);
    *length = 0;
    out[0] = 0;
    MUST(M_Ready());
    ASSERT(m_Store.selected && m_Store.decoded);
    return M_Name(&m_HighScores.first, place, out, length);
}

RESULT HighScores_LoadSection(
    const CHARACTER character, const uint8_t rank, bool *const recreated)
{
    MUST(M_Ready());
    ASSERT(m_Store.program != PROGRAM_OPENING);
    ASSERT(
        character >= CHARACTER_REIMU && character < CHARACTER_COUNT
        && rank < HIGH_SCORES_RANKS);
    m_Store.character = character;
    m_Store.rank = rank;
    m_Store.selected = true;
    if (m_Store.present) {
        M_Read(character * HIGH_SCORES_RANKS + rank, &m_HighScores.first);
        if ((uint8_t)M_Decode(&m_HighScores.first) == 0) {
            m_Store.decoded = true;
            *recreated = false;
            return OK;
        }
    }
    MUST(M_Recreate());
    *recreated = true;
    return OK;
}

RESULT HighScores_SaveSection(void)
{
    MUST(M_Ready());
    ASSERT(
        m_Store.program != PROGRAM_OPENING && m_Store.selected
        && m_Store.decoded);
    M_Encode(&m_HighScores.first);
    m_Store.decoded = false;
    M_Write(
        m_Store.character * HIGH_SCORES_RANKS + m_Store.rank,
        &m_HighScores.first);
    if (m_Store.program == PROGRAM_ENDING) {
        for (size_t index = 0; index < M_SECTION_COUNT; index++) {
            M_Read(index, &m_HighScores.first);
            M_Decode(&m_HighScores.first);
            M_Encode(&m_HighScores.first);
            M_Write(index, &m_HighScores.first);
        }
    }
    return M_Publish();
}

uint8_t HighScores_InsertScore(
    const uint8_t digits[8], const STAGE stage, const END_SEQUENCE end)
{
    ASSERT(
        m_Store.process && !m_Store.failed && m_Store.selected
        && m_Store.decoded);
    HIGH_SCORE_SECTION *const section = &m_HighScores.first;
    int place = HIGH_SCORES_PLACES - 1;
    for (; place >= 0; place--) {
        int digit = 7;
        for (; digit >= 0; digit--) {
            const int stored =
                (int)section->scores[place][digit] - M_GAIJI_ZERO;
            if ((int)digits[digit] != stored) {
                break;
            }
        }
        if (digit >= 0
            && (int)digits[digit]
                < (int)section->scores[place][digit] - M_GAIJI_ZERO) {
            break;
        }
    }
    if (place == HIGH_SCORES_PLACES - 1) {
        return HIGH_SCORES_NO_ENTRY;
    }
    place++;
    for (int source = HIGH_SCORES_PLACES - 2; source >= place; source--) {
        memcpy(
            section->names[source + 1], section->names[source],
            HIGH_SCORES_NAME_LENGTH);
        memcpy(section->scores[source + 1], section->scores[source], 8);
        section->stages[source + 1] = section->stages[source];
    }
    memset(section->names[place], M_GAIJI_DOT, HIGH_SCORES_NAME_LENGTH);
    for (size_t digit = 0; digit < 8; digit++) {
        section->scores[place][digit] = (uint8_t)(digits[digit] + M_GAIJI_ZERO);
    }
    section->stages[place] = end >= END_SEQUENCE_EXTRA
        ? M_GAIJI_ALL
        : (uint8_t)(stage + M_GAIJI_ZERO + 1);
    return (uint8_t)place;
}

void HighScores_SetName(
    const uint8_t place, const uint8_t index, const uint8_t glyph)
{
    ASSERT(
        m_Store.process && !m_Store.failed && m_Store.selected
        && m_Store.decoded);
    ASSERT(place < HIGH_SCORES_PLACES && index < HIGH_SCORES_NAME_LENGTH);
    m_HighScores.first.names[place][index] = glyph;
}

void HighScores_MarkCleared(const SHOT_TYPE shot)
{
    ASSERT(
        m_Store.process && !m_Store.failed && m_Store.selected
        && m_Store.decoded);
    ASSERT(m_Store.program == PROGRAM_ENDING);
    ASSERT(shot >= SHOT_A && shot < SHOT_COUNT);
    const uint8_t bit = (uint8_t)(1u << shot);
    m_HighScores.first.cleared =
        m_HighScores.first.cleared > 3 ? bit : m_HighScores.first.cleared | bit;
}

RESULT HighScores_LoadTop(
    const CHARACTER character, const uint8_t rank, uint8_t out[8])
{
    ASSERT(m_Store.program == PROGRAM_MAIN);
    bool recreated;
    MUST(HighScores_LoadSection(character, rank, &recreated));
    for (size_t digit = 0; digit < 8; digit++) {
        out[digit] =
            (uint8_t)(m_HighScores.first.scores[0][digit] - M_GAIJI_ZERO);
    }
    return OK;
}

RESULT HighScores_SaveContinue(
    const CHARACTER character, const uint8_t rank, const STAGE stage,
    const bool turbo, const uint8_t digits[8])
{
    ASSERT(m_Store.program == PROGRAM_MAIN);
    bool recreated;
    MUST(HighScores_LoadSection(character, rank, &recreated));
    if (turbo) {
        const uint8_t place = HighScores_InsertScore(
            digits, stage == STAGE_EXTRA ? STAGE_ONE : stage,
            END_SEQUENCE_SCORE);
        if (place != HIGH_SCORES_NO_ENTRY) {
            memcpy(
                m_HighScores.first.names[place], m_ContinueName,
                sizeof(m_ContinueName));
            MUST(HighScores_SaveSection());
        }
    }
    return OK;
}
