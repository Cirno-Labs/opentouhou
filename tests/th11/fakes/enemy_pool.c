// Fakes th11/enemy/pool.h and the sub lookup, logging their calls.
#include "tests/th11/fakes/fake.h"
#include "th11/enemy/ecl/file.h"
#include "th11/enemy/pool.h"

RESULT EnemyPool_Register(const int32_t stage)
{
    Fake_Log("enemies");
    return OK;
}

void EnemyPool_Remove(void)
{
    Fake_Log("~enemies");
}

void EnemyPool_SetEnabled(const bool enabled)
{
}

ENEMY *EnemyPool_Spawn(const ENEMY_SPAWN *const spawn, const int32_t sub)
{
    Fake_Log("enemies.main");
    g_FakeLog.spawned_sub = sub;
    return nullptr;
}

int32_t EnemyEcl_FindSub(const char *const name)
{
    g_FakeLog.sub_name = name;
    return FAKE_SUB;
}
