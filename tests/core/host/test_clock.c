#include "tests/test.h"

#include "core/host/sdl/clock.h"

#define NS_PER_SECOND 1000000000ULL
#define NS_PER_MS 1000000ULL
#define TICK_NS (NS_PER_SECOND / 60 + 1)

TEST(first_call_starts_the_clock)
{
    CLOCK clock;
    Clock_Init(&clock, 60, 4);
    CHECK_EQ_INT(Clock_Advance(&clock, 5 * NS_PER_SECOND), 0);
}

TEST(one_second_is_sixty_ticks)
{
    CLOCK clock;
    Clock_Init(&clock, 60, 1000);
    Clock_Advance(&clock, 0);
    int total = 0;
    for (uint64_t ms = 1; ms <= 1000; ms++) {
        total += Clock_Advance(&clock, ms * 1000000ULL);
    }
    CHECK_EQ_INT(total, 60);
}

TEST(catch_up_is_capped)
{
    CLOCK clock;
    Clock_Init(&clock, 60, 4);
    Clock_Advance(&clock, 0);
    CHECK_EQ_INT(Clock_Advance(&clock, NS_PER_SECOND), 4);
    CHECK_EQ_INT(Clock_Advance(&clock, NS_PER_SECOND + TICK_NS), 1);
}

TEST(time_going_backwards_restarts_the_clock)
{
    CLOCK clock;
    Clock_Init(&clock, 60, 4);
    Clock_Advance(&clock, NS_PER_SECOND);
    CHECK_EQ_INT(Clock_Advance(&clock, 0), 0);
    CHECK_EQ_INT(Clock_Advance(&clock, TICK_NS), 1);
}

TEST(time_until_next_tick)
{
    CLOCK clock;
    Clock_Init(&clock, 60, 4);
    Clock_Advance(&clock, 0);
    CHECK_EQ_INT(Clock_NsUntilNextTick(&clock), TICK_NS);
    Clock_Advance(&clock, TICK_NS - 1000);
    CHECK_EQ_INT(Clock_NsUntilNextTick(&clock), 1000);
}

TEST(first_call_starts_the_period)
{
    TICK_RATE meter = {};
    float rate = -1.0f;
    CHECK(!TickRate_Add(&meter, 0, 5000 * NS_PER_MS, &rate));
    CHECK(rate == -1.0f);
}

TEST(half_a_second_at_full_speed_measures_sixty)
{
    TICK_RATE meter = {};
    float rate = 0.0f;
    TickRate_Add(&meter, 0, 0, &rate);
    for (uint64_t ms = 1; ms < 500; ms++) {
        CHECK(
            !TickRate_Add(&meter, ms % 50 == 0 ? 3 : 0, ms * NS_PER_MS, &rate));
    }
    CHECK(TickRate_Add(&meter, 3, 500 * NS_PER_MS, &rate));
    CHECK(rate == 60.0f);
}

TEST(a_late_measurement_divides_by_the_whole_period)
{
    TICK_RATE meter = {};
    float rate = 0.0f;
    TickRate_Add(&meter, 0, 0, &rate);
    CHECK(TickRate_Add(&meter, 30, 1000 * NS_PER_MS, &rate));
    CHECK(rate == 30.0f);
}

TEST(each_measurement_starts_a_new_period)
{
    TICK_RATE meter = {};
    float rate = 0.0f;
    TickRate_Add(&meter, 0, 0, &rate);
    CHECK(TickRate_Add(&meter, 30, 500 * NS_PER_MS, &rate));
    CHECK(!TickRate_Add(&meter, 4, 999 * NS_PER_MS, &rate));
    CHECK(TickRate_Add(&meter, 6, 1000 * NS_PER_MS, &rate));
    CHECK(rate == 20.0f);
}

TEST(the_ticks_of_the_first_call_count)
{
    TICK_RATE meter = {};
    float rate = 0.0f;
    TickRate_Add(&meter, 10, 0, &rate);
    CHECK(TickRate_Add(&meter, 20, 500 * NS_PER_MS, &rate));
    CHECK(rate == 60.0f);
}

TEST(time_going_backwards_starts_a_new_period)
{
    TICK_RATE meter = {};
    float rate = 0.0f;
    TickRate_Add(&meter, 0, 5000 * NS_PER_MS, &rate);
    TickRate_Add(&meter, 25, 5400 * NS_PER_MS, &rate);
    CHECK(!TickRate_Add(&meter, 0, 0, &rate));
    CHECK(TickRate_Add(&meter, 15, 500 * NS_PER_MS, &rate));
    CHECK(rate == 30.0f);
}
