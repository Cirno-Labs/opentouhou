#pragma once

#include "core/archive/read.h"
#include "core/base/types.h"
#include "core/io/writer.h"

// Reads zip archives as an ARCHIVE_FORMAT, and writes them so that equal
// entries give equal files.

// Sets the largest entry that can be unpacked whole. VFS_STREAM reads
// larger entries with bounded buffers.
#define ZIP_MAX_ENTRY_SIZE ((size_t)256 * 1024 * 1024)

// Reads entries stored or deflated, each checked against its CRC-32, but
// not ZIP64, encryption or archives of several parts. A name without the
// UTF-8 flag is read as CP932. Names are looked up by the whole path.
extern const ARCHIVE_FORMAT g_ZipFormat;

// Holds one entry for Zip_Write.
typedef struct {
    const char *name;
    const void *data;
    size_t size;
} ZIP_ENTRY;

// Gives the deflate level for files that are kept, such as cases.
#define ZIP_LEVEL_BEST 9

// Writes entries to out as a zip archive, deflated at level, 1 to 9, and
// dated 1980-01-01, so that equal entries at one level give equal files.
// Does not close out. Reports failure when the archive would need ZIP64.
RESULT Zip_Write(
    WRITER *out, const ZIP_ENTRY *entries, size_t count, int level);
