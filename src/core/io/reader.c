// getpid is POSIX, which strict C23 hides.
#ifndef _WIN32
    #define _POSIX_C_SOURCE 200809L
#endif

#include "core/io/reader.h"

#include "core/base/assert.h"
#include "core/base/string.h"
#include "core/base/utils.h"
#include "core/io/backend.h"

#include <SDL3/SDL.h>
#include <stdarg.h>
#include <stdckdint.h>
#include <stdio.h>
#include <string.h>
#ifndef _WIN32
    #include <unistd.h>
#endif

struct READER_FILE {
    SDL_IOStream *stream;
#ifndef _WIN32
    // Gives the process that opened stream.
    pid_t pid;
#endif
    char *path;
    char *error;
    size_t size;
    size_t buffer_start;
    size_t buffer_length;
    uint8_t buffer[READER_BUFFER_SIZE];
};

static const uint8_t m_NoData[1];

// Opens the file again in a fork()ed copy of the process that opened it:
// both streams would share one file offset, so copies that read at once,
// such as the replay recorder's, would read each other's bytes.
static bool M_OwnStream(READER_FILE *const file)
{
#ifndef _WIN32
    const pid_t pid = getpid();
    if (file->pid == pid) {
        return true;
    }
    char *const system_path = IoBackend_SystemPath(file->path);
    SDL_IOStream *const stream = SDL_IOFromFile(system_path, "rb");
    Mem_Free(system_path);
    if (stream == nullptr) {
        return false;
    }
    SDL_CloseIO(file->stream);
    file->stream = stream;
    file->pid = pid;
#endif
    return true;
}

static bool M_ReadStream(
    READER_FILE *const file, const size_t offset, uint8_t *const buffer,
    const size_t size)
{
    bool read = M_OwnStream(file)
        && SDL_SeekIO(file->stream, (Sint64)offset, SDL_IO_SEEK_SET) >= 0;
    size_t total = 0;
    while (read && total < size) {
        const size_t count =
            SDL_ReadIO(file->stream, buffer + total, size - total);
        read = count != 0;
        total += count;
    }
    if (!read && file->error == nullptr) {
        file->error = SDL_GetIOStatus(file->stream) == SDL_IO_STATUS_EOF
            ? Str_Dup("the file is shorter than when it was opened")
            : Str_Dup(SDL_GetError());
    }
    return read;
}

// Copies size bytes at offset in the file into buffer, through the block
// that the file keeps in memory. A read of a block or more bypasses it.
static bool M_ReadFile(
    READER_FILE *const file, size_t offset, uint8_t *buffer, size_t size)
{
    while (size > 0) {
        if (offset >= file->buffer_start
            && offset - file->buffer_start < file->buffer_length) {
            const size_t start = offset - file->buffer_start;
            const size_t count = MIN(size, file->buffer_length - start);
            memcpy(buffer, file->buffer + start, count);
            buffer += count;
            offset += count;
            size -= count;
        } else if (size >= READER_BUFFER_SIZE) {
            return M_ReadStream(file, offset, buffer, size);
        } else {
            const size_t length =
                MIN((size_t)READER_BUFFER_SIZE, file->size - offset);
            file->buffer_length = 0;
            if (!M_ReadStream(file, offset, file->buffer, length)) {
                return false;
            }
            file->buffer_start = offset;
            file->buffer_length = length;
        }
    }
    return true;
}

static uint64_t M_Absolute(const READER *const reader, const uint64_t position)
{
    uint64_t offset;
    if (ckd_add(&offset, (uint64_t)reader->origin, position)) {
        return UINT64_MAX;
    }
    return offset;
}

// Returns where the part of name to keep starts, so that " in ...<part>"
// fits in capacity bytes with its terminator: at a '/' when one leaves
// enough room, else at the first whole UTF-8 code point that does.
static const char *M_PathTail(const char *const name, const size_t capacity)
{
    const size_t fixed = strlen(" in ...") + 1;
    const size_t length = strlen(name);
    if (capacity <= fixed) {
        return name + length;
    }
    const char *tail = name + length - MIN(length, capacity - fixed);
    for (const char *slash = tail; *slash != '\0'; slash++) {
        if (*slash == '/') {
            return slash;
        }
    }
    while (((unsigned char)*tail & 0xC0) == 0x80) {
        tail++;
    }
    return tail;
}

PRINTF_FORMAT(2, 3)
static void M_Fail(READER *const reader, const char *const fmt, ...)
{
    if (reader->error[0] != '\0') {
        return;
    }
    va_list args;
    va_start(args, fmt);
    vsnprintf(reader->error, sizeof(reader->error), fmt, args);
    va_end(args);
    if (reader->name == nullptr) {
        return;
    }

    const char *const name = reader->name;
    const size_t used = strlen(reader->error);
    const size_t capacity = sizeof(reader->error) - used;
    char *const end = reader->error + used;
    if (strlen(" in ") + strlen(name) < capacity) {
        snprintf(end, capacity, " in %s", name);
    } else {
        snprintf(end, capacity, " in ...%s", M_PathTail(name, capacity));
    }
}

static bool M_Claim(
    READER *const reader, const char *const operation, const size_t size,
    size_t *const offset)
{
    if (reader->error[0] != '\0') {
        return false;
    }
    if (size > reader->size - reader->position) {
        M_Fail(
            reader, "%s of %llu bytes at 0x%llx past end 0x%llx", operation,
            (unsigned long long)size,
            (unsigned long long)M_Absolute(reader, reader->position),
            (unsigned long long)M_Absolute(reader, reader->size));
        return false;
    }
    *offset = reader->origin + reader->position;
    reader->position += size;
    return true;
}

static bool M_Copy(READER *const reader, void *const buffer, const size_t size)
{
    size_t offset;
    if (!M_Claim(reader, "read", size, &offset)) {
        return false;
    }
    if (size == 0) {
        return true;
    }
    if (reader->source_funcs != nullptr) {
        const RESULT result =
            reader->source_funcs->read_at(reader->source, offset, buffer, size);
        if (!IS_OK(result)) {
            reader->position -= size;
            M_Fail(
                reader, "read at 0x%llx failed (%s)",
                (unsigned long long)offset, result.message);
            Result_Ignore(result);
            return false;
        }
        return true;
    }
    if (reader->file == nullptr) {
        memcpy(buffer, reader->data + offset, size);
        return true;
    }
    if (!M_ReadFile(reader->file, offset, buffer, size)) {
        reader->position -= size;
        M_Fail(
            reader, "read of %llu bytes at 0x%llx failed (%s)",
            (unsigned long long)size,
            (unsigned long long)M_Absolute(reader, reader->position),
            reader->file->error);
        return false;
    }
    return true;
}

static uint64_t M_ReadLittleEndian(READER *const reader, const size_t size)
{
    uint8_t bytes[sizeof(uint64_t)];
    if (!M_Copy(reader, bytes, size)) {
        return 0;
    }
    uint64_t value = 0;
    for (size_t i = 0; i < size; i++) {
        value |= (uint64_t)bytes[i] << (8 * i);
    }
    return value;
}

void Reader_OpenBuffer(
    READER *const reader, const void *const data, const size_t size,
    const char *const name)
{
    ASSERT(data != nullptr || size == 0);
    *reader = (READER) {
        .data = data != nullptr ? data : m_NoData,
        .size = size,
        .name = name != nullptr ? Str_Dup(name) : nullptr,
        .owns_name = name != nullptr,
    };
}

void Reader_OpenOwnedBuffer(
    READER *const reader, void *const data, const size_t size,
    const ALLOCATOR *const allocator, const char *const name)
{
    Reader_OpenBuffer(reader, data, size, name);
    reader->buffer_allocator = allocator;
    reader->buffer_size = size;
}

void Reader_OpenSource(
    READER *const reader, const READER_SOURCE_FUNCS *const funcs,
    void *const user, const size_t size, const char *const name)
{
    Reader_OpenBuffer(reader, nullptr, 0, name);
    reader->source_funcs = funcs;
    reader->source = user;
    reader->owns_source = true;
    reader->size = size;
}

RESULT Reader_OpenFile(READER *const reader, const char *const path)
{
    Reader_OpenBuffer(reader, nullptr, 0, nullptr);
    char *const system_path = IoBackend_SystemPath(path);
    SDL_IOStream *const stream = SDL_IOFromFile(system_path, "rb");
    Mem_Free(system_path);
    FAIL_IF(stream == nullptr, "Cannot open %s: %s", path, SDL_GetError());
    const Sint64 size = SDL_GetIOSize(stream);
    if (size < 0 || (uint64_t)size > SIZE_MAX) {
        const RESULT result = FAIL(
            "Cannot read %s: %s", path,
            size < 0 ? SDL_GetError() : "the file is too large");
        SDL_CloseIO(stream);
        return result;
    }

    READER_FILE *const file = Mem_AllocZ(sizeof(*file));
    file->stream = stream;
#ifndef _WIN32
    file->pid = getpid();
#endif
    file->path = Str_Dup(path);
    file->size = (size_t)size;
    reader->file = file;
    reader->owns_file = true;
    reader->name = Str_Dup(path);
    reader->owns_name = true;
    reader->size = file->size;
    return OK;
}

RESULT Reader_OpenView(const READER *const reader, READER *const out)
{
    Reader_OpenBuffer(out, nullptr, 0, nullptr);
    MUST(Reader_Result(reader));
    if (reader->file != nullptr) {
        MUST(Reader_OpenFile(out, reader->file->path));
        const RESULT result = Reader_Narrow(out, reader->origin, reader->size);
        if (!IS_OK(result)) {
            Reader_Close(out);
            return result;
        }
        Reader_SetName(out, reader->name);
    } else {
        READER copy = *reader;
        Reader_Seek(&copy, 0);
        *out = Reader_Slice(&copy, Reader_Size(&copy));
    }
    return OK;
}

bool Reader_IsOwned(const READER *const reader)
{
    return reader->owns_file || reader->buffer_allocator != nullptr
        || reader->owns_source;
}

void Reader_Close(READER *const reader)
{
    if (!reader->owns_file && !reader->owns_source
        && reader->buffer_allocator == nullptr && !reader->owns_name) {
        return;
    }
    if (reader->owns_source) {
        reader->source_funcs->close(reader->source);
    }
    if (reader->owns_file) {
        READER_FILE *const file = reader->file;
        SDL_CloseIO(file->stream);
        Mem_Free(file->error);
        Mem_Free(file->path);
        Mem_Free(file);
    } else if (
        reader->buffer_allocator != nullptr && reader->data != m_NoData) {
        Allocator_Free(
            reader->buffer_allocator, (void *)reader->data,
            reader->buffer_size);
    }
    if (reader->owns_name) {
        Mem_Free(reader->name);
    }
    reader->data = m_NoData;
    reader->file = nullptr;
    reader->source_funcs = nullptr;
    reader->source = nullptr;
    reader->owns_source = false;
    reader->owns_file = false;
    reader->buffer_allocator = nullptr;
    reader->buffer_size = 0;
    reader->name = nullptr;
    reader->owns_name = false;
    reader->origin = 0;
    reader->size = 0;
    reader->position = 0;
}

const char *Reader_GetName(const READER *const reader)
{
    return reader->name;
}

void Reader_SetName(READER *const reader, const char *const name)
{
    char *const copy = name == nullptr ? nullptr : Str_Dup(name);
    if (reader->owns_name) {
        Mem_Free(reader->name);
    }
    reader->name = copy;
    reader->owns_name = copy != nullptr;
}

bool Reader_Failed(const READER *const reader)
{
    return reader->error[0] != '\0';
}

RESULT Reader_Result(const READER *const reader)
{
    if (reader->error[0] == '\0') {
        return OK;
    }
    return FAIL("%s", reader->error);
}

size_t Reader_Tell(const READER *const reader)
{
    return reader->position;
}

size_t Reader_Size(const READER *const reader)
{
    return reader->size;
}

size_t Reader_Remaining(const READER *const reader)
{
    return reader->size - reader->position;
}

void Reader_Seek(READER *const reader, const size_t position)
{
    if (reader->error[0] != '\0') {
        return;
    }
    if (position > reader->size) {
        M_Fail(
            reader, "seek to 0x%llx past end 0x%llx",
            (unsigned long long)M_Absolute(reader, position),
            (unsigned long long)M_Absolute(reader, reader->size));
        return;
    }
    reader->position = position;
}

void Reader_Skip(READER *const reader, const size_t size)
{
    size_t offset;
    M_Claim(reader, "skip", size, &offset);
}

uint8_t Reader_ReadU8(READER *const reader)
{
    return (uint8_t)M_ReadLittleEndian(reader, 1);
}

uint16_t Reader_ReadU16(READER *const reader)
{
    return (uint16_t)M_ReadLittleEndian(reader, 2);
}

uint32_t Reader_ReadU32(READER *const reader)
{
    return (uint32_t)M_ReadLittleEndian(reader, 4);
}

uint64_t Reader_ReadU64(READER *const reader)
{
    return M_ReadLittleEndian(reader, 8);
}

int8_t Reader_ReadI8(READER *const reader)
{
    return (int8_t)Reader_ReadU8(reader);
}

int16_t Reader_ReadI16(READER *const reader)
{
    return (int16_t)Reader_ReadU16(reader);
}

int32_t Reader_ReadI32(READER *const reader)
{
    return (int32_t)Reader_ReadU32(reader);
}

int64_t Reader_ReadI64(READER *const reader)
{
    return (int64_t)Reader_ReadU64(reader);
}

float Reader_ReadF32(READER *const reader)
{
    const uint32_t bits = Reader_ReadU32(reader);
    float value;
    memcpy(&value, &bits, sizeof(value));
    return value;
}

double Reader_ReadF64(READER *const reader)
{
    const uint64_t bits = Reader_ReadU64(reader);
    double value;
    memcpy(&value, &bits, sizeof(value));
    return value;
}

void Reader_ReadBytes(
    READER *const reader, void *const buffer, const size_t size)
{
    if (!M_Copy(reader, buffer, size) && size != 0) {
        memset(buffer, 0, size);
    }
}

void *Reader_ReadAlloc(
    READER *const reader, const size_t size, const ALLOCATOR *const allocator)
{
    if (reader->error[0] != '\0') {
        return nullptr;
    }
    if (size > Reader_Remaining(reader)) {
        M_Fail(
            reader, "read of %llu bytes at 0x%llx past end 0x%llx",
            (unsigned long long)size,
            (unsigned long long)M_Absolute(reader, reader->position),
            (unsigned long long)M_Absolute(reader, reader->size));
        return nullptr;
    }
    void *const block = Allocator_Alloc(allocator, size);
    if (!M_Copy(reader, block, size)) {
        Allocator_Free(allocator, block, size);
        return nullptr;
    }
    return block;
}

char *Reader_ReadCString(
    READER *const reader, const ALLOCATOR *const allocator, size_t *const size)
{
    const size_t length = Reader_Remaining(reader);
    char *const text = Allocator_Alloc(allocator, length + 1);
    Reader_ReadBytes(reader, text, length);
    if (Reader_Failed(reader)) {
        Allocator_Free(allocator, text, length + 1);
        return nullptr;
    }
    text[length] = '\0';
    *size = length;
    return text;
}

const void *Reader_Borrow(READER *const reader, const size_t size)
{
    ASSERT(reader->file == nullptr);
    ASSERT(reader->source_funcs == nullptr);
    size_t offset;
    if (!M_Claim(reader, "read", size, &offset)) {
        return nullptr;
    }
    return reader->data + offset;
}

READER Reader_Slice(READER *const reader, const size_t size)
{
    READER slice = *reader;
    size_t offset;
    if (!M_Claim(reader, "slice", size, &offset)) {
        slice = *reader;
        slice.owns_file = false;
        slice.owns_source = false;
        slice.buffer_allocator = nullptr;
        slice.owns_name = false;
        slice.size = 0;
        slice.position = 0;
        return slice;
    }
    slice.owns_file = false;
    slice.owns_source = false;
    slice.buffer_allocator = nullptr;
    slice.owns_name = false;
    slice.origin = offset;
    slice.size = size;
    slice.position = 0;
    return slice;
}

RESULT Reader_Narrow(
    READER *const reader, const size_t offset, const size_t size)
{
    if (reader->error[0] == '\0'
        && (offset > reader->size || size > reader->size - offset)) {
        M_Fail(
            reader, "narrow to %llu bytes at 0x%llx past end 0x%llx",
            (unsigned long long)size,
            (unsigned long long)M_Absolute(reader, offset),
            (unsigned long long)M_Absolute(reader, reader->size));
    }
    if (reader->error[0] != '\0') {
        return Reader_Result(reader);
    }
    reader->origin += offset;
    reader->size = size;
    reader->position = 0;
    return OK;
}

void Reader_ReadU8Impl(READER *const reader, uint8_t *const value)
{
    *value = Reader_ReadU8(reader);
}

void Reader_ReadU16Impl(READER *const reader, uint16_t *const value)
{
    *value = Reader_ReadU16(reader);
}

void Reader_ReadU32Impl(READER *const reader, uint32_t *const value)
{
    *value = Reader_ReadU32(reader);
}

void Reader_ReadU64Impl(READER *const reader, uint64_t *const value)
{
    *value = Reader_ReadU64(reader);
}

void Reader_ReadI8Impl(READER *const reader, int8_t *const value)
{
    *value = Reader_ReadI8(reader);
}

void Reader_ReadI16Impl(READER *const reader, int16_t *const value)
{
    *value = Reader_ReadI16(reader);
}

void Reader_ReadI32Impl(READER *const reader, int32_t *const value)
{
    *value = Reader_ReadI32(reader);
}

void Reader_ReadI64Impl(READER *const reader, int64_t *const value)
{
    *value = Reader_ReadI64(reader);
}

void Reader_ReadF32Impl(READER *const reader, float *const value)
{
    *value = Reader_ReadF32(reader);
}

void Reader_ReadF64Impl(READER *const reader, double *const value)
{
    *value = Reader_ReadF64(reader);
}
