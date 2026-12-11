#pragma once

#include "core/archive.h"

// Reads ZUN's PBGZ archives, PBG4 with ciphers on top, as an
// ARCHIVE_FORMAT. The header is the magic and three values, the entry
// count, the table offset and the table's unpacked size, which are
// encrypted with stg/crypt and offset by constants. The table is
// encrypted, then LZSS-packed, and holds each entry's name, offset,
// unpacked size and checksum; an entry's data ends where the next entry's
// starts, and the last entry's at the table. Lookup, names and the
// checks of the open are PBG4's (stg/pbg4.h).
//
// An entry is LZSS-packed. When its unpacked data starts with "edz" and
// one of the letters M, T, A, J, E, W, - or *, the rest is encrypted with
// that letter's key. The entry then reads as the decrypted rest followed
// by 4 zero bytes, so that its size stays the table's, as the original
// reports it.
//
// Example:
// READER file;
// MUST(Vfs_Open(vfs, "th08.dat", VFS_STREAM, &file));
// ARCHIVE *archive;
// MUST(Archive_Open(&g_PbgzFormat, &file, &g_HeapAllocator, &archive));
// Vfs_MountSource(vfs, "", Archive_ToSource(archive, ""), 11);

extern const ARCHIVE_FORMAT g_PbgzFormat;
