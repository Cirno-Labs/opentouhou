// Cases for the self-test of the harness in tests/test.c. meson.build runs
// them through tests/expect_run.py, which checks the lines main prints and
// its exit status. Built with M_FAIL, the file also has failing cases. The
// order of the cases differs between C libraries, so none relies on it.

#include "tests/test.h"

// Skips from below the case, as the retail data helpers do.
static void M_RequireMissingData(void)
{
    TEST_SKIP("no data");
}

TEST(passes)
{
    CHECK_EQ_INT(1 + 1, 2);
}

TEST(skips_in_a_helper)
{
    M_RequireMissingData();
    TEST_FAIL("the case went on after the skip");
}

#ifdef M_FAIL
TEST(fails)
{
    CHECK_EQ_INT(1 + 1, 3);
}

TEST(fails_and_then_skips)
{
    TEST_FAIL("fails first");
    TEST_SKIP("then skips");
}
#endif

TEST(passes_too)
{
    CHECK_EQ_INT(2 + 2, 4);
}
