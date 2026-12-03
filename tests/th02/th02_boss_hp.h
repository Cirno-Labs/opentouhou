#pragma once

#include "tests/test.h"
#include "th02/bosses/boss.h"

#include "core/base/hook.h"

#include <string.h>

typedef struct {
    int16_t thresholds[16];
    size_t count;
} TEST_BOSS_HP;

static void TestBossHp_Apply(void *const arg, void *const data)
{
    TEST_BOSS_HP *const hp = arg;
    const BOSS_PHASE_EVENT *const event = data;
    CHECK_EQ_INT(*event->damage, 0);
    CHECK(hp->count < 16);
    hp->thresholds[hp->count++] = event->threshold;
    *event->damage = event->threshold - 1;
}

static inline void TestBossHp_Begin(TEST_BOSS_HP *const hp)
{
    memset(hp, 0, sizeof(*hp));
    Hook_Clear();
    CHECK(
        Result_Ignore(Hook_Subscribe(BOSS_EVENT_PHASE, TestBossHp_Apply, hp)));
}

static inline void TestBossHp_End(void)
{
    Hook_Clear();
}
