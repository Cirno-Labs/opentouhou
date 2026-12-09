#pragma once

// Runs the nine Gauge patterns and attack levels and routes the Boss.

#include "th03/extra.h"

#include "core/gfx/types.h"

// Reports who launched the Boss, at which level, and whether it is asked for.
typedef struct {
    uint8_t launcher;
    uint8_t level;
    bool requested;
} GAUGE_BOSS;

typedef enum {
    GAUGE_ATTACK_NONE = 0,
    GAUGE_ATTACK_PELLET = 1,
    GAUGE_ATTACK_BULLET = 3,
    GAUGE_ATTACK_BOSS = 5,
} GAUGE_ATTACK;

typedef struct {
    GAUGE_ATTACK attack;
    uint8_t level;
    bool fresh;
    bool active;
} GAUGE_WARNING;

typedef struct {
    uint8_t players[2];
    uint8_t boss;
} GAUGE_LEVELS;

typedef struct {
    uint8_t gauge;
    uint8_t boss;
    uint8_t reversals;
    uint8_t panics;
} GAUGE_ATTACK_COUNTS;

// Resets both gauges for a new battle; character IDs are zero-based.
void Gauge_Init(const uint8_t characters[2]);

// Resets routing, current attacks and warnings at round start. Retains
// pending requests and panic history; levels are already tuned for the round.
void Gauge_BeginRound(const uint8_t levels[2], uint8_t boss_level);

// Requests a Boss attack/reversal or defensive Gauge attack from combo
// points. Returns true when the selected chain's charges must be cleared.
bool Gauge_CheckCombo(uint8_t player, uint16_t points);

// Requests the attack selected by released charge >= 2048. Returns the
// remaining available gauge; a Boss request replaces it with 1024.
uint16_t Gauge_ReleaseCharge(
    uint8_t player, uint16_t charged, uint16_t available);

// Activates the pending request after its warning and clears the warning.
void Gauge_ActivatePending(uint8_t player);

// Advances both pellet and bullet callbacks in order. palette is the
// loaded enemy picture's immutable palette, used to restore field colors.
void Gauge_Update(
    uint8_t player, const PLAYFIELD_FRAME *frame, uint8_t bullet_speed,
    const GFX_COLOR palette[16]);

// Supplies Kotohime Extra's current detonation pattern.
EXTRA_PATTERN Gauge_GetExtraPattern(uint8_t player);

// Reports an active Gauge attack in the destination field.
bool Gauge_BlocksTransfer(uint8_t player);

GAUGE_BOSS Gauge_GetBoss(uint8_t player);

// Claims a new fight and consumes only its launch request.
void Gauge_LaunchBoss(uint8_t player);

// Raises the Boss level and resets the threshold unless a reversal waits.
void Gauge_DefeatBoss(uint8_t player);

// Clears the Boss launcher after the drawn explosion, keeping the threshold.
void Gauge_FinishBoss(void);

// Clears the Boss launcher and restores the initial threshold after a fall.
void Gauge_FallBoss(void);

// Reports the latest warning and active pulse facts without consuming them.
GAUGE_WARNING Gauge_GetWarning(uint8_t player);

// Consumes a fresh portrait request at its actual draw, keeping warning busy.
bool Gauge_TakeWarningPortrait(uint8_t player);

// Supplies the static HUD's current Gauge and next-Boss levels.
GAUGE_LEVELS Gauge_GetLevels(void);

// Supplies the winner's round attack counts for result rewards.
GAUGE_ATTACK_COUNTS Gauge_GetAttackCounts(uint8_t player);
