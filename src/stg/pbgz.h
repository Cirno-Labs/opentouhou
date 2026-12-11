#pragma once

#include "core/archive.h"

// Reads ZUN's PBGZ archives, PBG4 with ciphers on top, as an
// ARCHIVE_FORMAT.

// The header is the magic and PBG4's three values, encrypted with
// stg/crypt and offset by constants; the table is encrypted, then
// LZSS-packed PBG4 records (Pbg4_AddEntries). Lookup, names and open
// checks are PBG4's. An entry whose unpacked data starts with "edz" and
// one of M, T, A, J, E, W, - or * has the rest encrypted with that
// letter's key; it reads as the decrypted rest and 4 zero bytes, so its
// size stays the table's.
//
// Example:
// READER file;
// MUST(Vfs_Open(vfs, "th08.dat", VFS_STREAM, &file));
// ARCHIVE *archive;
// MUST(Archive_Open(&g_PbgzFormat, &file, &g_HeapAllocator, &archive));
// Vfs_MountSource(vfs, "", Archive_ToSource(archive, ""), 11);
extern const ARCHIVE_FORMAT g_PbgzFormat;
