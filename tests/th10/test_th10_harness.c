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

TEST(stage_states_names_a_replay_slot)
{
    const char script[] = "frames 8\nstart stage_states 1\ninput 0 none\n";
    SCRIPT parsed = {};
    CHECK(M_Read(script, &parsed));
    const TH10_START start =
        Th10_Start(parsed.starts.items, (size_t)parsed.starts.count);
    CHECK_EQ_INT(start.stage_states, 1);
    char name[32];
    CHECK(Result_Ignore(Th10_StageStatesName(&start, name, sizeof(name))));
    CHECK(strcmp(name, "th10_01.rpy") == 0);
    Script_Free(&parsed);
}

TEST(stage_states_needs_a_slot)
{
    char name[32];
    const TH10_START none = Th10_Start(nullptr, 0);
    CHECK_EQ_INT(none.stage_states, 0);
    CHECK(!Result_Ignore(Th10_StageStatesName(&none, name, sizeof(name))));
    const TH10_START past = { .stage_states = TH10_STAGE_STATES_SLOTS + 1 };
    CHECK(!Result_Ignore(Th10_StageStatesName(&past, name, sizeof(name))));
}
