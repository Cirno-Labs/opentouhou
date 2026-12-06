#include "tests/th02/fakes/performance.h"

#include "pc98/zun/math16.h"

#include <string.h>

PERFORMANCE fake_Performance;
const PERFORMANCE *const g_Performance = &fake_Performance;

void Performance_Init(const int8_t difficulty)
{
    memset(&fake_Performance, 0, sizeof(fake_Performance));
    fake_Performance.maximum = difficulty == 0 ? 4 : 16;
}

void Performance_Advance(const uint32_t stage_frame)
{
    if (stage_frame % 1800 == 1500
        && fake_Performance.value < fake_Performance.maximum) {
        fake_Performance.value++;
    }
}

void Performance_ApplyMissPenalty(void)
{
    if (fake_Performance.value > 2) {
        fake_Performance.value = 0;
    } else {
        fake_Performance.value = Math16_Wrap(fake_Performance.value - 2);
        if (fake_Performance.value < -6) {
            fake_Performance.value = -6;
        }
    }
}

void Performance_AddCollection(const uint8_t weight)
{
    fake_Performance.collected = (uint8_t)(fake_Performance.collected + weight);
}

void Performance_CommitCollection(void)
{
    if (fake_Performance.collected >= 32) {
        fake_Performance.item_skill =
            Math16_Wrap(fake_Performance.item_skill + 1);
        fake_Performance.collected -= 32;
    }
}

void Performance_CountDrop(void)
{
    fake_Performance.dropped++;
    if ((fake_Performance.dropped & 15) == 0) {
        fake_Performance.item_skill =
            Math16_Wrap(fake_Performance.item_skill - 1);
    }
}

int16_t Performance_GetSkill(const int8_t difficulty, const uint16_t continues)
{
    int32_t combat =
        50 - fake_Performance.total_misses * 3 - fake_Performance.total_bombs;
    if (combat < 0) {
        combat = 0;
    }
    if (fake_Performance.item_skill > 25) {
        fake_Performance.item_skill = 25;
    } else if (fake_Performance.item_skill < 0) {
        fake_Performance.item_skill = 0;
    }
    return Math16_Wrap(
        difficulty * 20 + 10 - (int32_t)continues * 3 + combat
        + fake_Performance.item_skill);
}

void Performance_BeginDemo(void)
{
    fake_Performance.value = 12;
}

void Performance_CountBomb(void)
{
    fake_Performance.total_bombs++;
}

void Performance_CountMiss(void)
{
    fake_Performance.total_misses++;
}
