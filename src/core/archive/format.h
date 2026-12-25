#pragma once

#include "core/base/allocator.h"
#include "core/base/result.h"
#include "core/base/types.h"
#include "core/io/reader.h"

// Defines what an archive format implements for core/archive. Only the
// formats include this header.

// Picks how Archive_Find, and the VFS source, look entry names up.
typedef enum {
    // Compares the whole path with the entry's name, exactly.
    ARCHIVE_LOOKUP_PATH,
    // Compares the last component of the path with the entry's name,
    // ignoring ASCII case.
    ARCHIVE_LOOKUP_LAST_NOCASE,
} ARCHIVE_LOOKUP;

// Collects the entries that read_table finds.
typedef struct ARCHIVE_TABLE ARCHIVE_TABLE;

typedef struct ARCHIVE_FORMAT ARCHIVE_FORMAT;

struct ARCHIVE_FORMAT {
    ARCHIVE_LOOKUP lookup;

    // Limits whole-entry allocations, or 0 for no format-specific limit.
    size_t max_entry_size;

    // Opens a seekable entry for VFS_STREAM, or nullptr to open entries in
    // memory. The archive must stay open until out closes.
    RESULT (*open_entry)(
        READER *archive, void *data, size_t size, const ALLOCATOR *allocator,
        READER *out);

    // Releases what the entry record refers to, before it is freed.
    void (*free_entry)(void *data);

    // Reads the entry table of archive and adds every entry to table.
    // core/archive adds the archive's name to a failure.
    RESULT (*read_table)(READER *archive, ARCHIVE_TABLE *table);

    // Unpacks the entry whose record is data into out, which has room for
    // exactly size bytes, and checks it. core/archive adds the names to a
    // failure.
    RESULT (*read_entry)(
        READER *archive, const void *context, const void *data, uint8_t *out,
        size_t size);

    // Is handed to read_entry, so that similar formats share one reader;
    // nullptr when unused.
    const void *context;
};

// Adds an entry named name, of size unpacked bytes and Unix mode mode, or
// 0. data is data_size bytes of the format's own record for the entry,
// which read_entry receives back. Both name and data are copied.
void ArchiveTable_Add(
    ARCHIVE_TABLE *table, const char *name, size_t size, uint32_t mode,
    const void *data, size_t data_size);
