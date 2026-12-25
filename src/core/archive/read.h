#pragma once

#include "core/base/memory.h"
#include "core/base/result.h"
#include "core/base/types.h"
#include "core/io/reader.h"
#include "core/vfs/types.h"

// Reads archives of any ARCHIVE_FORMAT, such as zip or PBG3, through one
// interface.

typedef struct ARCHIVE_FORMAT ARCHIVE_FORMAT;
typedef struct ARCHIVE ARCHIVE;
typedef struct ARCHIVE_ENTRY ARCHIVE_ENTRY;

// Reads the entry table of the archive in reader, in format. The archive
// takes ownership of the reader; on failure, the reader is closed. A
// failure starts with the archive's name, which is the reader's.
//
// Example:
// READER file;
// MUST(Reader_OpenFile(&file, "package.zip"));
// ARCHIVE *archive;
// MUST(Archive_Open(&g_ZipFormat, &file, &g_HeapAllocator, &archive));
// const ARCHIVE_ENTRY *const entry = Archive_Find(archive, "README.txt");
// uint8_t *data;
// MUST(Archive_Read(archive, entry, &data));
// // use data
// Allocator_Free(&g_HeapAllocator, data, ArchiveEntry_GetSize(entry));
// Archive_Close(archive);
RESULT Archive_Open(
    const ARCHIVE_FORMAT *format, READER *reader, const ALLOCATOR *allocator,
    ARCHIVE **out);

// Releases the archive. Streamed readers keep it valid until they close.
void Archive_Close(ARCHIVE *archive);

// Return the number of entries, and the entry at index, in the order of the
// archive's table. index must be below the count.
int32_t Archive_GetCount(const ARCHIVE *archive);
const ARCHIVE_ENTRY *Archive_GetEntry(const ARCHIVE *archive, int32_t index);

// Returns the entry that path names, as the format looks names up, or
// nullptr when there is none. Of two entries with the same name, finds the
// later one; both stay in the entry list.
const ARCHIVE_ENTRY *Archive_Find(const ARCHIVE *archive, const char *path);

// Returns the entry's name: UTF-8, with '/' separators. The name of a
// directory ends with '/'.
const char *ArchiveEntry_GetName(const ARCHIVE_ENTRY *entry);

// Returns the entry's unpacked size in bytes.
size_t ArchiveEntry_GetSize(const ARCHIVE_ENTRY *entry);

// Returns the entry's Unix mode, such as 0100755 for an executable file, or
// 0 when the archive records none.
uint32_t ArchiveEntry_GetMode(const ARCHIVE_ENTRY *entry);

// Unpacks entry into a new block of ArchiveEntry_GetSize(entry) bytes from
// the archive's allocator, and checks it as the format does.
// Allocator_Free(allocator, *out, size) releases the block. A failure names
// the archive and the entry, and leaves *out nullptr.
RESULT Archive_Read(
    ARCHIVE *archive, const ARCHIVE_ENTRY *entry, uint8_t **out);

// Returns a VFS source over the entries below root, a directory name ending
// with '/', or "" for every entry, at their names without root. The source
// takes ownership of the archive, and is named as the archive, or "archive"
// when the archive has no name. It has every such entry that is not a
// directory, with ASCII letters folded to lower case. Its readers are named
// "<archive>/<entry>", or "<entry>" when the archive has no name. Streamed
// readers keep the archive valid after the source closes. A failed open leaves
// an empty reader.
VFS_SOURCE *Archive_ToSource(ARCHIVE *archive, const char *root);
