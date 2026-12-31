#include "tests/test.h"
#include "tests/test_strings.h"
#include "th11/strings.h"

TEST(the_strings_hold_their_defaults_without_a_translation)
{
    TestStrings_Load(nullptr);
    CHECK_EQ_STR(g_Strings[STRING_DIFFICULTY_EASY], "Easy   ");
    CHECK_EQ_STR(g_Strings[STRING_STAGE_1], "Stage 1");
}

TEST(a_strings_table_replaces_the_defaults_it_names)
{
    TestStrings_Load("STAGE_1 = 'Area 1'\n");
    CHECK_EQ_STR(g_Strings[STRING_STAGE_1], "Area 1");
    CHECK_EQ_STR(g_Strings[STRING_DIFFICULTY_EASY], "Easy   ");
    TestStrings_Load(nullptr);
    CHECK_EQ_STR(g_Strings[STRING_STAGE_1], "Stage 1");
}
