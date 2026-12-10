#include "th05/assets/loaders/saves.h"

#include "core/base/assert.h"

#include <string.h>

#define M_PATH "GENSOU.SCR"
#define M_GAIJI_DOT 0xc4
#define M_GAIJI_ALL 0xe9

static void M_Pack(
    const HIGH_SCORE_LIST *const list, uint8_t bytes[HIGH_SCORE_LIST_BYTES])
{
    bytes[0] = list->keys[0];
    bytes[1] = list->keys[1];
    bytes[2] = (uint8_t)list->checksum;
    bytes[3] = (uint8_t)(list->checksum >> 8);
    memcpy(bytes + 4, list->names, 45);
    memcpy(bytes + 49, list->scores, 40);
    memcpy(bytes + 89, list->stages, 5);
    bytes[94] = list->cleared;
    bytes[95] = list->unused;
}

static void M_Unpack(
    const uint8_t bytes[HIGH_SCORE_LIST_BYTES], HIGH_SCORE_LIST *const list)
{
    list->keys[0] = bytes[0];
    list->keys[1] = bytes[1];
    list->checksum = (uint16_t)(bytes[2] | ((uint16_t)bytes[3] << 8));
    memcpy(list->names, bytes + 4, 45);
    memcpy(list->scores, bytes + 49, 40);
    memcpy(list->stages, bytes + 89, 5);
    list->cleared = bytes[94];
    list->unused = bytes[95];
}

static uint8_t M_Rotate(const uint8_t value)
{
    return (uint8_t)((value >> 3) | (value << 5));
}

static uint16_t M_Checksum(const uint8_t bytes[HIGH_SCORE_LIST_BYTES])
{
    uint16_t sum = 0;
    for (size_t i = 4; i < HIGH_SCORE_LIST_BYTES; i++) {
        sum = (uint16_t)(sum + bytes[i]);
    }
    return sum;
}

RESULT Saves_LoadHighScores(
    VFS *const original_files, VFS *const user_files,
    HIGH_SCORE_FILE *const out)
{
    FAIL_IF(
        original_files == nullptr || user_files == nullptr
            || original_files == user_files,
        "TH05 scores require separate original and user filesystems");
    memset(out, 0, sizeof(*out));
    VFS *files = user_files;
    if (!Vfs_Exists(files, M_PATH)) {
        files = original_files;
        if (!Vfs_Exists(files, M_PATH)) {
            return OK;
        }
    }
    READER reader;
    MUST(Vfs_Open(files, M_PATH, VFS_STREAM, &reader));
    const size_t size = Reader_Remaining(&reader);
    uint8_t *const bytes = Reader_ReadAlloc(&reader, size, &g_HeapAllocator);
    const RESULT result = Reader_Result(&reader);
    Reader_Close(&reader);
    if (!IS_OK(result)) {
        Mem_Free(bytes);
        return result;
    }
    out->bytes = bytes;
    out->size = size;
    return OK;
}

void Saves_FreeHighScores(HIGH_SCORE_FILE *const file)
{
    Mem_Free(file->bytes);
    memset(file, 0, sizeof(*file));
}

RESULT Saves_SaveHighScores(
    VFS *const user_files, const HIGH_SCORE_FILE *const file)
{
    return Vfs_Write(user_files, M_PATH, file->bytes, file->size);
}

void Saves_ReadList(
    const HIGH_SCORE_FILE *const file, const size_t index,
    HIGH_SCORE_LIST *const list)
{
    uint8_t bytes[HIGH_SCORE_LIST_BYTES];
    M_Pack(list, bytes);
    const size_t offset = index * HIGH_SCORE_LIST_BYTES;
    if (offset < file->size) {
        const size_t remaining = file->size - offset;
        const size_t size = remaining < HIGH_SCORE_LIST_BYTES
            ? remaining
            : HIGH_SCORE_LIST_BYTES;
        memcpy(bytes, file->bytes + offset, size);
    }
    M_Unpack(bytes, list);
}

void Saves_WriteList(
    HIGH_SCORE_FILE *const file, const size_t index,
    const HIGH_SCORE_LIST *const list)
{
    const size_t offset = index * HIGH_SCORE_LIST_BYTES;
    const size_t end = offset + HIGH_SCORE_LIST_BYTES;
    if (end > file->size) {
        file->bytes = Mem_Realloc(file->bytes, end);
        memset(file->bytes + file->size, 0, end - file->size);
        file->size = end;
    }
    M_Pack(list, file->bytes + offset);
}

void Saves_EncodeList(
    HIGH_SCORE_LIST *const list, const uint8_t key, const uint8_t mask)
{
    uint8_t bytes[HIGH_SCORE_LIST_BYTES];
    M_Pack(list, bytes);
    const uint16_t checksum = M_Checksum(bytes);
    bytes[0] = key;
    bytes[1] = mask;
    bytes[2] = (uint8_t)checksum;
    bytes[3] = (uint8_t)(checksum >> 8);
    uint8_t feedback = 0;
    for (size_t i = HIGH_SCORE_LIST_BYTES; i-- > 4;) {
        bytes[i] = (uint8_t)(bytes[i] - key - feedback);
        feedback = M_Rotate(bytes[i]) ^ mask;
    }
    M_Unpack(bytes, list);
}

uint16_t Saves_DecodeList(HIGH_SCORE_LIST *const list)
{
    uint8_t bytes[HIGH_SCORE_LIST_BYTES];
    M_Pack(list, bytes);
    for (size_t i = 4; i < HIGH_SCORE_LIST_BYTES - 1; i++) {
        const uint8_t feedback = M_Rotate(bytes[i + 1]) ^ bytes[1];
        bytes[i] = (uint8_t)(bytes[i] + bytes[0] + feedback);
    }
    bytes[HIGH_SCORE_LIST_BYTES - 1] =
        (uint8_t)(bytes[HIGH_SCORE_LIST_BYTES - 1] + bytes[0]);
    const uint16_t delta = (uint16_t)(list->checksum - M_Checksum(bytes));
    M_Unpack(bytes, list);
    return delta;
}

void Saves_ResetList(HIGH_SCORE_LIST *const list)
{
    for (size_t place = 0; place < HIGH_SCORE_LIST_SIZE; place++) {
        memset(list->names[place], M_GAIJI_DOT, HIGH_SCORE_NAME_LENGTH);
        list->names[place][HIGH_SCORE_NAME_LENGTH] = 0;
        memset(list->scores[place], HIGH_SCORE_GAIJI_ZERO, HIGH_SCORE_DIGITS);
        if (place == 0) {
            list->scores[place][6] = HIGH_SCORE_GAIJI_ZERO + 1;
        } else {
            list->scores[place][5] =
                (uint8_t)(HIGH_SCORE_GAIJI_ZERO + 10 - 2 * place);
        }
        list->stages[place] = (uint8_t)(HIGH_SCORE_GAIJI_ZERO + 6 - place);
    }
    list->cleared = HIGH_SCORE_NOT_CLEARED;
}

RESULT Saves_GetName(
    const HIGH_SCORE_LIST *const list, const uint8_t place,
    uint8_t out[HIGH_SCORE_LIST_BYTES], size_t *const length)
{
    ASSERT(place < HIGH_SCORE_LIST_SIZE);
    *length = 0;
    out[0] = 0;
    uint8_t bytes[HIGH_SCORE_LIST_BYTES];
    M_Pack(list, bytes);
    const size_t start = 4 + place * (HIGH_SCORE_NAME_LENGTH + 1);
    const uint8_t *const end = memchr(bytes + start, 0, sizeof(bytes) - start);
    FAIL_IF(end == nullptr, "Score name has no terminator in its list");
    *length = (size_t)(end - (bytes + start));
    memcpy(out, bytes + start, *length);
    out[*length] = 0;
    return OK;
}

static int M_Digit(const HIGH_SCORE_LIST *const list, int place, int digit)
{
    return (int)list->scores[place][digit] - HIGH_SCORE_GAIJI_ZERO;
}

uint8_t Saves_InsertHighScore(
    HIGH_SCORE_LIST *const list, const uint8_t digits[HIGH_SCORE_DIGITS],
    const STAGE stage, const END_SEQUENCE end)
{
    int place = HIGH_SCORE_LIST_SIZE - 1;
    for (; place >= 0; place--) {
        int digit = HIGH_SCORE_DIGITS - 1;
        while (digit >= 0
               && (int)digits[digit] == M_Digit(list, place, digit)) {
            digit--;
        }
        if (digit >= 0 && (int)digits[digit] < M_Digit(list, place, digit)) {
            break;
        }
    }
    if (place == HIGH_SCORE_LIST_SIZE - 1) {
        return HIGH_SCORE_NO_ENTRY;
    }
    place++;
    for (int source = HIGH_SCORE_LIST_SIZE - 2; source >= place; source--) {
        memcpy(
            list->names[source + 1], list->names[source],
            HIGH_SCORE_NAME_LENGTH);
        memcpy(list->scores[source + 1], list->scores[source], 8);
        list->stages[source + 1] = list->stages[source];
    }
    memset(list->names[place], M_GAIJI_DOT, HIGH_SCORE_NAME_LENGTH);
    for (size_t digit = 0; digit < HIGH_SCORE_DIGITS; digit++) {
        list->scores[place][digit] =
            (uint8_t)(digits[digit] + HIGH_SCORE_GAIJI_ZERO);
    }
    if (end >= END_SEQUENCE_EXTRA) {
        list->stages[place] = M_GAIJI_ALL;
    } else if (stage == STAGE_EXTRA) {
        list->stages[place] = HIGH_SCORE_GAIJI_ZERO + 1;
    } else {
        list->stages[place] = (uint8_t)(stage + HIGH_SCORE_GAIJI_ZERO + 1);
    }
    return (uint8_t)place;
}
