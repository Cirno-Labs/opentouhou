#pragma once

#include "core/io/reader.h"

// Decompresses raw deflate streams, as the games' zip and PBG3 archives
// store entries. Builds a seek index so a reopened entry can skip ahead
// without redecompressing it from the start.

typedef struct DEFLATE_INDEX DEFLATE_INDEX;

// Takes ownership of packed, including on failure. The first open, with
// *index nullptr, checks the size and CRC-32 and saves seek checkpoints in
// *index for later opens of the same stream. The index and the source of
// packed must stay valid until out closes.
RESULT Deflate_Open(
    READER *packed, size_t size, uint32_t crc, const ALLOCATOR *allocator,
    DEFLATE_INDEX **index, READER *out);

// Releases an index after every reader that uses it has closed.
void Deflate_Close(DEFLATE_INDEX *index);
