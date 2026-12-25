#pragma once

#include "core/base/memory.h"
#include "core/base/result.h"
#include "core/base/types.h"

// Reads little-endian values from memory, a file or a seekable source, field
// by field. The data is untrusted, so no read is fatal and none leaves the
// reader's range.

// Example:
// READER reader;
// MUST(Reader_OpenFile(&reader, path));
// uint32_t version;
// uint32_t count;
// Reader_Read(&reader, &version);
// Reader_Read(&reader, &count);
// Reader_Close(&reader);
// MUST(Reader_Result(&reader));

// Sets how many bytes a file reader reads from the file at a time.
#define READER_BUFFER_SIZE 65536

// Sets the size of the buffer that holds a reader's failure message.
#define READER_ERROR_SIZE 160

typedef struct READER_FILE READER_FILE;

typedef struct {
    RESULT (*read_at)(void *user, size_t offset, void *out, size_t size);
    void (*close)(void *user);
} READER_SOURCE_FUNCS;

// Holds a range of a source and a position in it. The fields are private
// to the Reader_ functions.
typedef struct {
    const uint8_t *data;
    READER_FILE *file;
    bool owns_file;
    const READER_SOURCE_FUNCS *source_funcs;
    void *source;
    bool owns_source;
    const ALLOCATOR *buffer_allocator;
    size_t buffer_size;
    char *name;
    bool owns_name;
    size_t origin;
    size_t size;
    size_t position;
    // Holds the message of the first failure, or "" while none has failed.
    char error[READER_ERROR_SIZE];
} READER;

// Prepares a reader over size bytes of data, at position 0, named name. The
// reader keeps its own copy of name. The data must stay valid and unchanged
// while the reader and its slices are in use. data may be nullptr when size
// is 0.
void Reader_OpenBuffer(
    READER *reader, const void *data, size_t size, const char *name);

// Prepares a reader over size bytes of data, at position 0, and takes
// ownership of data: Reader_Close releases it with allocator. Borrowed
// pointers and slices stay valid only until Reader_Close.
void Reader_OpenOwnedBuffer(
    READER *reader, void *data, size_t size, const ALLOCATOR *allocator,
    const char *name);

// Opens a seekable source of size bytes and takes ownership of user.
// read_at must fill the whole requested range or fail. Reader_Close calls
// close once. funcs must stay valid until then.
void Reader_OpenSource(
    READER *reader, const READER_SOURCE_FUNCS *funcs, void *user, size_t size,
    const char *name);

// Opens a file for reading, at position 0, without loading it whole. On
// failure, the reader is empty and Reader_Close does nothing.
RESULT Reader_OpenFile(READER *reader, const char *path);

// Opens a second reader over this range, at position 0. A file view has its
// own handle; any other view borrows from reader, which must stay valid
// until the view closes. On failure, out is empty.
RESULT Reader_OpenView(const READER *reader, READER *out);

// Returns whether the reader owns its file, buffer or source.
bool Reader_IsOwned(const READER *reader);

// Releases what the reader owns and leaves it empty. Its slices become
// invalid. The error flag and its message stay unchanged. Does nothing for
// a slice.
void Reader_Close(READER *reader);

// Returns the reader's name, or nullptr when it has none. A file reader is
// named by its path, and a slice by its parent.
const char *Reader_GetName(const READER *reader);

// Replaces the reader's name with a copy of name, or clears it for nullptr.
void Reader_SetName(READER *reader, const char *name);

// Returns whether the error flag is set. The first failure sets it; after
// it, reads return zeros or nullptr and moves do nothing, so a parser reads
// its fields unchecked and calls Reader_Result once at the end. Check a value
// that sizes an allocation or a loop before using it.
bool Reader_Failed(const READER *reader);

// Returns a failure that names the first failed operation, its offset and
// the reader's name, or OK when the error flag is not set. The result stays
// valid after Reader_Close.
RESULT Reader_Result(const READER *reader);

// Return the position, the size of the range, and the bytes left after the
// position. Positions count from the start of the range.
size_t Reader_Tell(const READER *reader);
size_t Reader_Size(const READER *reader);
size_t Reader_Remaining(const READER *reader);

// Moves to position. The end of the range is a valid position; a position
// past it is a failure.
void Reader_Seek(READER *reader, size_t position);

// Moves forward by size bytes.
void Reader_Skip(READER *reader, size_t size);

// Read one value at the position and move past it.
uint8_t Reader_ReadU8(READER *reader);
uint16_t Reader_ReadU16(READER *reader);
uint32_t Reader_ReadU32(READER *reader);
uint64_t Reader_ReadU64(READER *reader);
int8_t Reader_ReadI8(READER *reader);
int16_t Reader_ReadI16(READER *reader);
int32_t Reader_ReadI32(READER *reader);
int64_t Reader_ReadI64(READER *reader);

// Read an IEEE 754 value stored as its bits, NaN payloads included.
float Reader_ReadF32(READER *reader);
double Reader_ReadF64(READER *reader);

// Reads a value into the variable that field points to, with the function
// that matches its type.
//
// Example:
// uint16_t flags;
// float speed;
// Reader_Read(&reader, &flags);
// Reader_Read(&reader, &speed);
#define Reader_Read(reader_, field_)                                           \
    _Generic(                                                                  \
        (field_),                                                              \
        uint8_t *: Reader_ReadU8Impl,                                          \
        uint16_t *: Reader_ReadU16Impl,                                        \
        uint32_t *: Reader_ReadU32Impl,                                        \
        uint64_t *: Reader_ReadU64Impl,                                        \
        int8_t *: Reader_ReadI8Impl,                                           \
        int16_t *: Reader_ReadI16Impl,                                         \
        int32_t *: Reader_ReadI32Impl,                                         \
        int64_t *: Reader_ReadI64Impl,                                         \
        float *: Reader_ReadF32Impl,                                           \
        double *: Reader_ReadF64Impl)((reader_), (field_))

// Copies size bytes into buffer and moves past them. On failure, buffer is
// filled with zeros.
void Reader_ReadBytes(READER *reader, void *buffer, size_t size);

// Copies size bytes into a new block from allocator and moves past them.
// Allocator_Free(allocator, block, size) releases the block. The size is
// checked against the range before allocating. On failure, returns nullptr
// and allocates nothing.
void *Reader_ReadAlloc(READER *reader, size_t size, const ALLOCATOR *allocator);

// Reads the rest of reader into a new block from allocator, with a NUL after
// it, and sets *size to the length without the NUL. Allocator_Free(allocator,
// text, *size + 1) releases the block. On failure, returns nullptr.
char *Reader_ReadCString(
    READER *reader, const ALLOCATOR *allocator, size_t *size);

// Returns a pointer to the next size bytes of the buffer, without copying
// them, and moves past them. The pointer stays valid as long as the buffer.
// On failure, returns nullptr; for a file or source reader, a failure is
// fatal.
const void *Reader_Borrow(READER *reader, size_t size);

// Returns a reader over the next size bytes, and moves this reader past
// them. The slice has its own position and error flag, and is valid until
// this reader closes. It needs no Reader_Close. On failure, the slice is
// empty and carries this reader's failure.
READER Reader_Slice(READER *reader, size_t size);

// Narrows reader to size bytes from offset of its range, at position 0.
// The reader keeps what it owns. A range past the end is a failure.
RESULT Reader_Narrow(READER *reader, size_t offset, size_t size);

// The rest of this header is the implementation behind Reader_Read.

void Reader_ReadU8Impl(READER *reader, uint8_t *value);
void Reader_ReadU16Impl(READER *reader, uint16_t *value);
void Reader_ReadU32Impl(READER *reader, uint32_t *value);
void Reader_ReadU64Impl(READER *reader, uint64_t *value);
void Reader_ReadI8Impl(READER *reader, int8_t *value);
void Reader_ReadI16Impl(READER *reader, int16_t *value);
void Reader_ReadI32Impl(READER *reader, int32_t *value);
void Reader_ReadI64Impl(READER *reader, int64_t *value);
void Reader_ReadF32Impl(READER *reader, float *value);
void Reader_ReadF64Impl(READER *reader, double *value);
