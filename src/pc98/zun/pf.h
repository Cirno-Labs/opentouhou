#pragma once

#include "core/vfs.h"

// Reads ZUN's PF archive format, a directory of named members with XORed,
// optionally RLE-packed contents, as a VFS source.

// The archive variant, named by its key scheme: one fixed key for all
// contents, 0x76 or 0x12, or a rolling directory key and a key per member.
typedef enum {
    PF_KEY_76, // key 0x76
    PF_KEY_12, // key 0x12, tables and lookup as PF_KEY_76
    PF_KEY_ROLLING, // rolling directory key and a key per member
} PF_VARIANT;

// Opens a PF archive as a read-only VFS source that owns the archive.
// Names are complemented CP932, and lookups ignore ASCII case. Contents
// are XORed with the variant's key and may be packed with master.lib's
// RLE. PF_KEY_ROLLING has plain CP932 names after directory decryption,
// 16-bit sizes and per-member keys. Its final RLE token may expand up
// to two bytes past the logical size; they are dropped.
RESULT Pf_Open(
    READER *archive, PF_VARIANT variant, const char *name,
    const ALLOCATOR *allocator, VFS_SOURCE **out);
