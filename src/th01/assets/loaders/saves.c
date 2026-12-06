#include "th01/assets/loaders/saves.h"

#include "core/base/cp932.h"
#include "core/vfs/mount.h"

#include <string.h>

static const char *const m_Files[HIGH_SCORE_LIST_COUNT] = {
    "REYHIES.DAT",
    "REYHINO.DAT",
    "REYHIHA.DAT",
    "REYHILU.DAT",
};

static RESULT M_Decode(
    const char *const bytes, const size_t size, char *const out)
{
    char *text;
    MUST(Cp932_Decode(bytes, size, &text));
    char *encoded;
    const RESULT result = Cp932_Encode(text, strlen(text), &encoded);
    if (!IS_OK(result)) {
        Mem_Free(text);
        return result;
    }
    const bool exact =
        strlen(encoded) == size && memcmp(encoded, bytes, size) == 0;
    Mem_Free(encoded);
    if (!exact) {
        Mem_Free(text);
        return FAIL("Noncanonical CP932 in TH01 score file");
    }
    strcpy(out, text);
    Mem_Free(text);
    return OK;
}

static RESULT M_Encode(
    const char *const text, const size_t expected, char *const out)
{
    char *bytes;
    MUST(Cp932_Encode(text, strlen(text), &bytes));
    const size_t size = strlen(bytes);
    if (size != expected) {
        Mem_Free(bytes);
        return FAIL(
            "TH01 score text has %zu bytes, expected %zu", size, expected);
    }
    memcpy(out, bytes, expected);
    Mem_Free(bytes);
    return OK;
}

static void M_Defaults(HIGH_SCORE_LIST *const list)
{
    *list = (HIGH_SCORE_LIST) {};
    for (int32_t i = 0; i < HIGH_SCORE_LIST_SIZE; i++) {
        strcpy(list->entries[i].name, "東方★靈異伝　　");
        strcpy(list->entries[i].route, "無");
        list->entries[i].score = (HIGH_SCORE_LIST_SIZE - i) * 100;
        list->entries[i].stage = (int16_t)(HIGH_SCORE_LIST_SIZE - i);
    }
}

static RESULT M_Read(READER *const reader, HIGH_SCORE_LIST *const out)
{
    HIGH_SCORE_LIST list = {};
    char magic[7];
    char names[HIGH_SCORE_LIST_SIZE][16];
    char routes[HIGH_SCORE_LIST_SIZE][2];
    Reader_ReadBytes(reader, magic, sizeof(magic));
    Reader_ReadBytes(reader, names, sizeof(names));
    for (int32_t i = 0; i < HIGH_SCORE_LIST_SIZE; i++) {
        list.entries[i].score = Reader_ReadI32(reader);
    }
    for (int32_t i = 0; i < HIGH_SCORE_LIST_SIZE; i++) {
        list.entries[i].stage = Reader_ReadI16(reader);
    }
    Reader_ReadBytes(reader, routes, sizeof(routes));
    MUST(Reader_Result(reader));
    FAIL_IF(memcmp(magic, "HISC", 4) != 0, "Invalid TH01 score signature");
    for (int32_t i = 0; i < HIGH_SCORE_LIST_SIZE; i++) {
        for (int32_t j = 0; j < 16; j++) {
            names[i][j] = (char)((uint8_t)names[i][j] + 0x64);
        }
        MUST(M_Decode(names[i], 16, list.entries[i].name));
        MUST(M_Decode(routes[i], 2, list.entries[i].route));
    }
    *out = list;
    return OK;
}

static RESULT M_Write(WRITER *const writer, const HIGH_SCORE_LIST *const list)
{
    char names[HIGH_SCORE_LIST_SIZE][16];
    char routes[HIGH_SCORE_LIST_SIZE][2];
    for (int32_t i = 0; i < HIGH_SCORE_LIST_SIZE; i++) {
        MUST(M_Encode(list->entries[i].name, 16, names[i]));
        MUST(M_Encode(list->entries[i].route, 2, routes[i]));
        for (int32_t j = 0; j < 16; j++) {
            names[i][j] = (char)((uint8_t)names[i][j] + 0x9c);
        }
    }
    Writer_WriteBytes(writer, "HISCORE", 7);
    Writer_WriteBytes(writer, names, sizeof(names));
    for (int32_t i = 0; i < HIGH_SCORE_LIST_SIZE; i++) {
        Writer_WriteI32(writer, list->entries[i].score);
    }
    for (int32_t i = 0; i < HIGH_SCORE_LIST_SIZE; i++) {
        Writer_WriteI16(writer, list->entries[i].stage);
    }
    Writer_WriteBytes(writer, routes, sizeof(routes));
    return Writer_Result(writer);
}

int32_t Saves_InsertHighScore(
    HIGH_SCORE_LIST *const list, const HIGH_SCORE *const entry)
{
    int32_t place = 0;
    while (place < HIGH_SCORE_LIST_SIZE) {
        if (entry->score >= list->entries[place].score) {
            break;
        }
        place++;
    }
    if (place < HIGH_SCORE_LIST_SIZE) {
        for (int32_t i = HIGH_SCORE_LIST_SIZE - 1; i > place; i--) {
            list->entries[i] = list->entries[i - 1];
        }
        list->entries[place] = *entry;
    }
    return place;
}

RESULT Saves_LoadHighScores(
    VFS *const original_files, VFS *const user_files, HIGH_SCORES *const out)
{
    *out = (HIGH_SCORES) { .user_files = user_files };
    RESULT first_error = OK;
    const int32_t count = HIGH_SCORE_LIST_COUNT;
    for (int32_t difficulty = 0; difficulty < count; difficulty++) {
        M_Defaults(&out->lists[difficulty]);
        const bool native = Vfs_Exists(user_files, m_Files[difficulty]);
        READER reader;
        RESULT result = OK;
        out->writable[difficulty] = true;
        out->pending[difficulty] = !native;
        if (native) {
            result =
                Vfs_Open(user_files, m_Files[difficulty], VFS_STREAM, &reader);
        } else if (
            original_files != nullptr
            && Vfs_Exists(original_files, m_Files[difficulty])) {
            result = Vfs_Open(
                original_files, m_Files[difficulty], VFS_STREAM, &reader);
        } else {
            continue;
        }
        if (IS_OK(result)) {
            result = M_Read(&reader, &out->lists[difficulty]);
            Reader_Close(&reader);
        }
        if (!IS_OK(result)) {
            if (native) {
                out->writable[difficulty] = false;
            }
            if (IS_OK(first_error)) {
                first_error = result;
            } else {
                Result_Ignore(result);
            }
        }
    }
    return first_error;
}

void Saves_QueueHighScores(
    HIGH_SCORES *const high_scores, const int32_t difficulty)
{
    high_scores->pending[difficulty] = true;
}

RESULT Saves_SaveHighScores(HIGH_SCORES *const high_scores)
{
    RESULT first_error = OK;
    const int32_t count = HIGH_SCORE_LIST_COUNT;
    for (int32_t difficulty = 0; difficulty < count; difficulty++) {
        if (!high_scores->pending[difficulty]) {
            continue;
        }
        high_scores->pending[difficulty] = false;
        if (!high_scores->writable[difficulty]) {
            continue;
        }
        WRITER buffer;
        Writer_OpenBuffer(&buffer, &g_HeapAllocator, nullptr);
        RESULT result = M_Write(&buffer, &high_scores->lists[difficulty]);
        if (IS_OK(result)) {
            size_t size;
            uint8_t *const bytes = Writer_TakeBuffer(&buffer, &size);
            result = Vfs_Write(
                high_scores->user_files, m_Files[difficulty], bytes, size);
            Allocator_Free(&g_HeapAllocator, bytes, size);
        }
        Result_Ignore(Writer_Close(&buffer));
        if (!IS_OK(result)) {
            if (IS_OK(first_error)) {
                first_error = result;
            } else {
                Result_Ignore(result);
            }
        }
    }
    return first_error;
}
