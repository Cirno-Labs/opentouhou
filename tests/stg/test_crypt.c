#include "tests/test.h"

#include "core/base/utils.h"
#include "stg/crypt.h"

#include <string.h>

TEST(encrypt_reverses_each_block_in_two_passes)
{
    const CRYPT_KEY key = { 0x10, 0x01, 4, 1024 };
    const uint8_t plain[4] = { 'A', 'B', 'C', 'D' };
    uint8_t cipher[4];
    Crypt_Encrypt(plain, sizeof(plain), &key, cipher);
    CHECK_EQ_INT(cipher[0], 'D' ^ 0x10);
    CHECK_EQ_INT(cipher[1], 'B' ^ 0x11);
    CHECK_EQ_INT(cipher[2], 'C' ^ 0x12);
    CHECK_EQ_INT(cipher[3], 'A' ^ 0x13);
}

TEST(decrypt_inverts_encrypt)
{
    const CRYPT_KEY keys[] = {
        { 0x1b, 0x37, 64, 10240 },
        { 0x3e, 0x9b, 128, 1024 },
        { 0xc1, 0x51, 5120, 8192 },
        { 0x99, 0x37, 7, 30 },
    };
    const size_t sizes[] = { 0, 1, 2, 7, 12, 63, 64, 65, 129, 1500, 9000 };
    uint8_t plain[9000];
    for (size_t i = 0; i < sizeof(plain); i++) {
        plain[i] = (uint8_t)(i * 7 + 3);
    }
    static uint8_t cipher[9000];
    static uint8_t back[9000];
    for (size_t k = 0; k < ARRAY_SIZE(keys); k++) {
        for (size_t s = 0; s < ARRAY_SIZE(sizes); s++) {
            Crypt_Encrypt(plain, sizes[s], &keys[k], cipher);
            Crypt_Decrypt(cipher, sizes[s], &keys[k], back);
            CHECK(memcmp(back, plain, sizes[s]) == 0);
        }
    }
}

TEST(the_odd_byte_is_copied)
{
    const CRYPT_KEY key = { 0x10, 0x01, 4, 1024 };
    const uint8_t plain[9] = { 1, 2, 3, 4, 5, 6, 7, 8, 9 };
    uint8_t cipher[9];
    Crypt_Encrypt(plain, sizeof(plain), &key, cipher);
    CHECK_EQ_INT(cipher[8], 9);
    CHECK(cipher[0] != 4);
}

TEST(a_short_last_block_is_copied)
{
    const CRYPT_KEY key = { 0x10, 0x01, 16, 1024 };
    uint8_t plain[34];
    for (size_t i = 0; i < sizeof(plain); i++) {
        plain[i] = (uint8_t)i;
    }
    uint8_t cipher[34];
    Crypt_Encrypt(plain, sizeof(plain), &key, cipher);
    CHECK(memcmp(cipher + 32, plain + 32, 2) == 0);
    CHECK(memcmp(cipher + 16, plain + 16, 16) != 0);
}

TEST(bytes_past_the_limit_are_copied)
{
    const CRYPT_KEY key = { 0x10, 0x01, 4, 4 };
    const uint8_t plain[8] = { 1, 2, 3, 4, 5, 6, 7, 8 };
    uint8_t cipher[8];
    Crypt_Encrypt(plain, sizeof(plain), &key, cipher);
    CHECK(memcmp(cipher + 4, plain + 4, 4) == 0);
    CHECK(memcmp(cipher, plain, 4) != 0);
}

TEST(the_key_runs_on_across_blocks)
{
    const CRYPT_KEY key = { 0x00, 0x01, 2, 1024 };
    const uint8_t plain[4] = { 0, 0, 0, 0 };
    uint8_t cipher[4];
    Crypt_Encrypt(plain, sizeof(plain), &key, cipher);
    CHECK_EQ_INT(cipher[2], 2);
    CHECK_EQ_INT(cipher[3], 3);
}
