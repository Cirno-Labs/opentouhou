#include "replay/harness/script.h"
#include "replay/th03/harness.h"
#include "tests/test.h"

#include <string.h>

TEST(script_start_values_configure_both_players_without_changing_other_state)
{
    const char script[] =
        "frames 8\nstart seed 4294967295\nstart mode 129\n"
        "start p1_character 18\nstart p2_character 3\n"
        "start rank 3\nstart music 2\nstart keys 2\n"
        "input 0 p1_up+shot+p2_down+p2_bomb\ninput 4 none\n";
    READER reader;
    Reader_OpenBuffer(&reader, script, strlen(script), nullptr);
    SCRIPT parsed = {};
    CHECK(Result_Ignore(Script_Read(&reader, &g_Th03Harness, &parsed)));
    Reader_Close(&reader);
    SESSION session;
    SETTINGS settings = {};
    Session_Init(&session, &settings);
    Th03_ApplyStart(parsed.starts.items, (size_t)parsed.starts.count, &session);
    CHECK_EQ_INT(session.seed, UINT32_MAX);
    CHECK_EQ_INT(session.mode, SESSION_TWO_PLAYER);
    CHECK_EQ_INT(session.paletted[0], 18);
    CHECK_EQ_INT(session.paletted[1], 3);
    CHECK_EQ_INT(session.options.rank, 3);
    CHECK_EQ_INT(session.options.music, 2);
    CHECK_EQ_INT(session.options.keys, 2);
    CHECK_EQ_INT(session.lives, 0);
    CHECK_EQ_INT(session.credits, 0);
    const uint32_t first = Script_Buttons(&parsed, 0);
    CHECK((first & Game_FindBinding(&g_Th03Harness, "p1_up")->mask) != 0);
    CHECK((first & Game_FindBinding(&g_Th03Harness, "p2_down")->mask) != 0);
    CHECK_EQ_INT(Script_Buttons(&parsed, 4), 0);
    Script_Free(&parsed);
}

TEST(battle_observations_are_not_start_overrides)
{
    const char script[] = "frames 8\nstart random_seed 123\ninput 0 none\n";
    READER reader;
    Reader_OpenBuffer(&reader, script, strlen(script), nullptr);
    SCRIPT parsed = {};
    CHECK(!Result_Ignore(Script_Read(&reader, &g_Th03Harness, &parsed)));
    Reader_Close(&reader);
    Script_Free(&parsed);
}

TEST(reference_profile_distinguishes_native_scores_from_original_scores)
{
    static const STAGED_FILE files[] = {
        { .path = "config.ini" },
        { .path = "yume.nem" },
        { .path = "yume.ref" },
    };
    CHECK_EQ_INT(Th03_ReferenceProfile(files, 2), TH03_REFERENCE_PROFILE_HDI);
    CHECK_EQ_INT(
        Th03_ReferenceProfile(files, ARRAY_SIZE(files)),
        TH03_REFERENCE_PROFILE_STAGED_SCORES);
    CHECK_EQ_INT(Th03_ReferenceProfile(nullptr, 0), TH03_REFERENCE_PROFILE_HDI);
}
