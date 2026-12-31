#include "tests/test.h"
#include "th11/spell_time.h"

#include <limits.h>

TEST(known_completion_times_encode_to_their_known_codes)
{
    CHECK_EQ_INT(SpellTime_Encode(0, 0), 2206633);
    CHECK_EQ_INT(SpellTime_Encode(12, 34), 6807867);
    CHECK_EQ_INT(SpellTime_Encode(99, 99), 22016532);
    const SPELL_TIME time = SpellTime_Decode(6807867);
    CHECK_EQ_INT(time.seconds, 12);
    CHECK_EQ_INT(time.hundredths, 34);
}

TEST(every_displayable_pair_validates_and_decodes)
{
    for (int32_t seconds = 0; seconds < 100; seconds++) {
        for (int32_t hundredths = 0; hundredths < 100; hundredths++) {
            const int32_t code = SpellTime_Encode(seconds, hundredths);
            CHECK(SpellTime_IsValid(code));
            const SPELL_TIME time = SpellTime_Decode(code);
            CHECK_EQ_INT(time.seconds, seconds);
            CHECK_EQ_INT(time.hundredths, hundredths);
        }
    }
}

TEST(validation_rejects_encoded_seconds_above_ninety_nine)
{
    CHECK_EQ_INT(SpellTime_Encode(100, 0), 12216633);
    CHECK(!SpellTime_IsValid(12216633));
    const SPELL_TIME time = SpellTime_Decode(12216633);
    CHECK_EQ_INT(time.seconds, 999);
    CHECK_EQ_INT(time.hundredths, 99);
}

TEST(invalid_and_sentinel_codes_display_the_same_missing_time)
{
    CHECK_EQ_INT(SpellTime_Encode(999, 99), SPELL_TIME_INVALID_CODE);
    CHECK(!SpellTime_IsValid(SPELL_TIME_INVALID_CODE));
    CHECK(!SpellTime_IsValid(0));
    CHECK(!SpellTime_IsValid(-1));
    const SPELL_TIME time = SpellTime_Decode(SPELL_TIME_INVALID_CODE);
    CHECK_EQ_INT(time.seconds, 999);
    CHECK_EQ_INT(time.hundredths, 99);
}

TEST(encoding_preserves_signed_remainders_and_wrapping_operands)
{
    CHECK_EQ_INT(SpellTime_Encode(-1, 0), 2106533);
    CHECK_EQ_INT(SpellTime_Encode(0, -34), -1193401);
    CHECK_EQ_INT(SpellTime_Encode(INT32_MAX, INT32_MAX), 2006484);
    CHECK_EQ_INT(SpellTime_Encode(INT32_MIN, 0), 2206633);
    CHECK_EQ_INT(SpellTime_Encode(0, INT32_MAX), 2106584);
}

TEST(changing_the_checksum_digit_can_invalidate_an_otherwise_valid_code)
{
    CHECK(SpellTime_IsValid(6807867));
    CHECK(!SpellTime_IsValid(6807868));
    const SPELL_TIME time = SpellTime_Decode(6807868);
    CHECK_EQ_INT(time.seconds, 999);
    CHECK_EQ_INT(time.hundredths, 99);
}
