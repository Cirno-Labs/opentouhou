#include "th10/effect_pool.h"

#include "th10/anm.h"

RESULT EffectPool_Register(void)
{
    return Anm_LoadCached(EFFECT_POOL_SLOT, "bullet.anm");
}
