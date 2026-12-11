#include "stg/crypt.h"

#include "core/base/utils.h"

#include <string.h>

// Moves one block of block_size bytes between plain order and the
// cipher's order, xoring each byte with the growing key. The cipher order
// takes the bytes at block_size - 1, block_size - 3, ... first, then those
// at block_size - 2, block_size - 4, ...
static void M_ShuffleBlock(
    const uint8_t *const in, uint8_t *const out, const int32_t block_size,
    uint8_t *const key, const uint8_t step, const bool decrypt)
{
    int32_t cipher = 0;
    for (int32_t start = block_size - 1; start >= block_size - 2; start--) {
        for (int32_t plain = start; plain >= 0; plain -= 2) {
            if (decrypt) {
                out[plain] = in[cipher] ^ *key;
            } else {
                out[cipher] = in[plain] ^ *key;
            }
            cipher++;
            *key = (uint8_t)(*key + step);
        }
    }
}

static void M_Run(
    const uint8_t *data, const size_t size, const CRYPT_KEY *const key,
    uint8_t *out, const bool decrypt)
{
    const int64_t block_size = key->block_size;
    const int64_t rest = (int64_t)size % block_size;
    int64_t tail = rest < block_size / 4 ? rest : 0;
    tail += (int64_t)(size & 1);
    // An odd size below a quarter block leaves -1 bytes to encrypt, as in
    // the original.
    int64_t left = (int64_t)size - tail;
    uint8_t value = key->key;
    int64_t limit = key->limit;
    int64_t block = block_size;
    while (left > 0 && limit > 0) {
        block = MIN(block, left);
        M_ShuffleBlock(data, out, (int32_t)block, &value, key->step, decrypt);
        data += block;
        out += block;
        left -= block;
        limit -= block;
    }
    memcpy(out, data, (size_t)(left + tail));
}

void Crypt_Decrypt(
    const uint8_t *const data, const size_t size, const CRYPT_KEY *const key,
    uint8_t *const out)
{
    M_Run(data, size, key, out, true);
}

void Crypt_Encrypt(
    const uint8_t *const data, const size_t size, const CRYPT_KEY *const key,
    uint8_t *const out)
{
    M_Run(data, size, key, out, false);
}
