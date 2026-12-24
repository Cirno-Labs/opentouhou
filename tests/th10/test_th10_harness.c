#include "replay/harness/script.h"
#include "replay/th10/harness.h"
#include "tests/test.h"

#include <string.h>

// Reads a script of the start lines in text into parsed, and returns
// whether it read.
static bool M_Read(const char *const text, SCRIPT *const parsed)
{
    READER reader;
    Reader_OpenBuffer(&reader, text, strlen(text), nullptr);
    const bool read =
        Result_Ignore(Script_Read(&reader, &g_Th10Harness, parsed));
    Reader_Close(&reader);
    return read;
}

TEST(script_start_values_seed_both_rngs)
{
    const char script[] =
        "frames 8\nstart rng_seed 17574\n"
        "start effect_rng_seed 65535\ninput 0 none\n";
    SCRIPT parsed = {};
    CHECK(M_Read(script, &parsed));
    const TH10_START start =
        Th10_Start(parsed.starts.items, (size_t)parsed.starts.count);
    CHECK_EQ_INT(start.rng_seed, 0x44a6);
    CHECK_EQ_INT(start.effect_rng_seed, 0xffff);
    Script_Free(&parsed);
}

TEST(start_seeds_default_to_zero_and_keep_16_bits)
{
    const char script[] = "frames 8\nstart rng_seed 65537\ninput 0 none\n";
    SCRIPT parsed = {};
    CHECK(M_Read(script, &parsed));
    const TH10_START start =
        Th10_Start(parsed.starts.items, (size_t)parsed.starts.count);
    CHECK_EQ_INT(start.rng_seed, 1);
    CHECK_EQ_INT(start.effect_rng_seed, 0);
    Script_Free(&parsed);
    const TH10_START none = Th10_Start(nullptr, 0);
    CHECK_EQ_INT(none.rng_seed, 0);
    CHECK_EQ_INT(none.effect_rng_seed, 0);
}

TEST(observed_columns_are_not_start_fields)
{
    const char script[] = "frames 8\nstart rng_generated 3\ninput 0 none\n";
    SCRIPT parsed = {};
    CHECK(!M_Read(script, &parsed));
    Script_Free(&parsed);
}
