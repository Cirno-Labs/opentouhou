#include "tests/th03/fakes/gauge.h"

#include "tests/th03/fakes/fake.h"

FAKE_GAUGE fake_Gauge;

void Gauge_Init(const uint8_t characters[2])
{
    Fake_Called("Gauge_Init");
}

void Gauge_BeginRound(const uint8_t levels[2], const uint8_t boss_level)
{
    Fake_Called("Gauge_BeginRound");
}

bool Gauge_CheckCombo(const uint8_t player, const uint16_t points)
{
    Fake_Called("Gauge_CheckCombo");
    return false;
}

uint16_t Gauge_ReleaseCharge(
    const uint8_t player, const uint16_t charged, const uint16_t available)
{
    Fake_Called("Gauge_ReleaseCharge");
    fake_Gauge.releases++;
    fake_Gauge.charged = charged;
    fake_Gauge.available = available;
    return fake_Gauge.released;
}

void Gauge_ActivatePending(const uint8_t player)
{
    Fake_Called("Gauge_ActivatePending");
}

void Gauge_Update(
    const uint8_t player, const PLAYFIELD_FRAME *const frame,
    const uint8_t bullet_speed, const GFX_COLOR palette[16])
{
    Fake_Called("Gauge_Update");
}

EXTRA_PATTERN Gauge_GetExtraPattern(const uint8_t player)
{
    Fake_Called("Gauge_GetExtraPattern");
    return (EXTRA_PATTERN) {};
}

bool Gauge_BlocksTransfer(const uint8_t player)
{
    Fake_Called("Gauge_BlocksTransfer");
    return false;
}

GAUGE_BOSS Gauge_GetBoss(const uint8_t player)
{
    Fake_Called("Gauge_GetBoss");
    return (GAUGE_BOSS) {};
}

void Gauge_LaunchBoss(const uint8_t player)
{
    Fake_Called("Gauge_LaunchBoss");
}

void Gauge_DefeatBoss(const uint8_t player)
{
    Fake_Called("Gauge_DefeatBoss");
}

void Gauge_FinishBoss(void)
{
    Fake_Called("Gauge_FinishBoss");
}

void Gauge_FallBoss(void)
{
    Fake_Called("Gauge_FallBoss");
}

GAUGE_WARNING Gauge_GetWarning(const uint8_t player)
{
    Fake_Called("Gauge_GetWarning");
    return (GAUGE_WARNING) {};
}

bool Gauge_TakeWarningPortrait(const uint8_t player)
{
    Fake_Called("Gauge_TakeWarningPortrait");
    return false;
}

GAUGE_LEVELS Gauge_GetLevels(void)
{
    Fake_Called("Gauge_GetLevels");
    return (GAUGE_LEVELS) {};
}

GAUGE_ATTACK_COUNTS Gauge_GetAttackCounts(const uint8_t player)
{
    Fake_Called("Gauge_GetAttackCounts");
    return (GAUGE_ATTACK_COUNTS) {};
}
