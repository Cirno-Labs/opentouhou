#pragma once

#include "core/archive.h"
#include "core/archive/format.h"
#include "stg/crypt.h"

// Reads ZUN's PBGZ archives, PBG4 with ciphers on top, as an
// ARCHIVE_FORMAT.

// The header is the magic and PBG4's three values, encrypted with
// stg/crypt and offset by constants; the table is encrypted, then
// LZSS-packed PBG4 records (Pbg4_AddEntries). Lookup, names and open
// checks are PBG4's. An entry whose unpacked data starts with "edz" and
// the letter of one of the game's PBGZ_FILE_KEYS has the rest encrypted
// with that letter's key; it reads as the decrypted rest and 4 zero bytes,
// so its size stays the table's.
//
// Example:
// static const PBGZ_FILE_KEYS m_FileKeys = { ... };
// static const ARCHIVE_FORMAT m_Format = PBGZ_FORMAT(&m_FileKeys);
// READER file;
// MUST(Vfs_Open(vfs, "th08.dat", VFS_STREAM, &file));
// ARCHIVE *archive;
// MUST(Archive_Open(&m_Format, &file, &g_HeapAllocator, &archive));
// Vfs_MountSource(vfs, "", Archive_ToSource(archive, ""), 11);

#define PBGZ_FILE_KEY_COUNT 8

// Holds the key of each kind of encrypted entry, by the letter after its
// "edz". The letters and the keys are the game's own.
typedef struct {
    struct {
        char letter;
        CRYPT_KEY key;
    } kinds[PBGZ_FILE_KEY_COUNT];
} PBGZ_FILE_KEYS;

// Describes the PBGZ archives whose entries take the keys of keys_, a
// const PBGZ_FILE_KEYS *, as an ARCHIVE_FORMAT.
#define PBGZ_FORMAT(keys_)                                                     \
    {                                                                          \
        .lookup = ARCHIVE_LOOKUP_LAST_NOCASE,                                  \
        .read_table = Pbgz_ReadTable,                                          \
        .read_entry = Pbgz_ReadEntry,                                          \
        .context = (keys_),                                                    \
    }

// Reads the table of a PBGZ archive, as PBGZ_FORMAT's read_table.
RESULT Pbgz_ReadTable(READER *archive, ARCHIVE_TABLE *table);

// Reads an entry and decrypts it with the PBGZ_FILE_KEYS in keys, as
// PBGZ_FORMAT's read_entry.
RESULT Pbgz_ReadEntry(
    READER *archive, const void *keys, const void *data, uint8_t *out,
    size_t size);
