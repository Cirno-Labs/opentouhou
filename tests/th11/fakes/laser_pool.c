// Fakes th11/laser_pool.h, logging its calls.
#include "th11/laser_pool.h"

#include "tests/th11/fakes/fake.h"

RESULT LaserPool_Register(const LASER_INPUT *const input)
{
    Fake_Log("lasers");
    return OK;
}

void LaserPool_Remove(void)
{
    Fake_Log("~lasers");
}

void LaserPool_Reset(void)
{
}

void LaserPool_SetEnabled(const bool enabled)
{
}

void LaserPool_CancelAll(void)
{
    Fake_Log("lasers.cancel");
}
