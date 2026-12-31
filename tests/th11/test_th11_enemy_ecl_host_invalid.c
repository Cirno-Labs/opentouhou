#include "tests/test.h"
#include "th11/enemy/ecl/host.h"

#include <stdlib.h>

TEST(known_unfinished_instructions_report_the_opcode)
{
    const char *const text = getenv("TH11_ENEMY_DEFERRED_OPCODE");
    CHECK(text != nullptr);
    const ECL_INSTR instruction = {
        .opcode = (int16_t)strtol(text, nullptr, 16),
    };
    g_EclEnemyHost.execute(nullptr, nullptr, &instruction);
    TEST_FAIL("unfinished instruction returned");
}
