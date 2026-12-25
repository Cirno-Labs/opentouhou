#pragma once

#include "core/base/result.h"
#include "core/base/types.h"
#include "core/io/reader.h"
#include "core/io/writer.h"

// ZUN's LZSS coder, as the PBG3 and PBG4 archives, the later games' replays and
// score.dat use it.

// Bounds the unpacked bytes per packed byte. Check a size read from a file
// against it before allocating that size.
#define LZSS_MAX_UNPACKED_PER_PACKED 8

// Decodes input into output, which holds size bytes, and sets *decoded to
// the bytes written. A match that runs past size fails. When checksum is
// not nullptr, *checksum gets the sum of the bytes read. Bits past the end
// of input read as 0 and set its error flag.
RESULT Lzss_Decode(
    READER *input, uint8_t *output, size_t size, size_t *decoded,
    uint32_t *checksum);

// Encodes size bytes of data into output, byte for byte as the original
// does. The last partial byte is not written.
void Lzss_Encode(const uint8_t *data, size_t size, WRITER *output);
