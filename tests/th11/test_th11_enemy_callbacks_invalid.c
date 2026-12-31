#include "tests/test.h"
#include "th11/enemy/callbacks.h"

#include <stdlib.h>
#include <string.h>

// Picks a hook by the table and index that the environment names.
TEST(invalid_hook_indices_are_fatal)
{
    const char *const table = getenv("TH11_ENEMY_HOOK_TABLE");
    const char *const index = getenv("TH11_ENEMY_HOOK_INDEX");
    CHECK(table != nullptr && index != nullptr);
    const int32_t value = (int32_t)strtol(index, nullptr, 10);
    if (strcmp(table, "update") == 0) {
        EnemyCallbacks_GetUpdate(value);
    } else if (strcmp(table, "damage") == 0) {
        EnemyCallbacks_GetDamage(value);
    } else {
        EnemyCallbacks_GetContact(value);
    }
    TEST_FAIL("invalid hook index returned");
}
