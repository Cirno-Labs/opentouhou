// Fakes th11/bullet_pool.h, logging its calls.
#include "th11/bullet_pool.h"

#include "tests/th11/fakes/fake.h"

int32_t fake_BulletPoolResets;

RESULT BulletPool_Register(const BULLET_INPUT *const input)
{
    Fake_Log("bullets");
    return OK;
}

void BulletPool_Remove(void)
{
    Fake_Log("~bullets");
}

void BulletPool_Reset(void)
{
    fake_BulletPoolResets++;
}

void BulletPool_SetEnabled(const bool enabled)
{
}

void BulletPool_ClearAll(void)
{
    Fake_Log("bullets.clear");
}
