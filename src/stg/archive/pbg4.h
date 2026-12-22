#pragma once

#include "core/archive.h"

// Reads ZUN's PBG4 archives, the data file format of later games, as an
// ARCHIVE_FORMAT.

// The header is the magic, the entry count, the table offset and the
// table's unpacked size; the table is LZSS-packed. Lookup and names are
// PBG3's (stg/pbg3.h). An entry is LZSS-packed; its checksum is never
// checked, as in the original. A bad magic, no entries, or a table that
// runs past the end fails the open.
//
// Example:
// READER file;
// MUST(Vfs_Open(vfs, "game.dat", VFS_STREAM, &file));
// ARCHIVE *archive;
// MUST(Archive_Open(&g_Pbg4Format, &file, &g_HeapAllocator, &archive));
// Vfs_MountSource(vfs, "", Archive_ToSource(archive, ""), 100);
extern const ARCHIVE_FORMAT g_Pbg4Format;

// Adds the entries of an unpacked PBG4 table to out: entry_count records of
// an entry's name, offset, unpacked size and checksum. An entry's data ends
// where the next entry's starts, and the last entry's at table_offset.
// Formats built on PBG4, such as stg/pbgz, read their tables with it.
RESULT Pbg4_AddEntries(
    READER *table, uint32_t entry_count, uint32_t table_offset,
    ARCHIVE_TABLE *out);

// Unpacks the entry whose record data Pbg4_AddEntries added into out,
// which holds the entry's size bytes.
RESULT Pbg4_ReadEntry(
    READER *archive, const void *data, uint8_t *out, size_t size);
