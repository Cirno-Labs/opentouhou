#include "tests/test.h"
#include "th02/bosses/boss.h"

TEST(get_returns_every_landed_bosss_strategy)
{
    for (uint8_t stage = 0; stage < 6; stage++) {
        CHECK(Boss_GetStrategy(stage) != nullptr);
    }
    Boss_InitAllStrategies();
}
