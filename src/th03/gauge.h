#pragma once

// Runs the nine Gauge patterns and attack levels and routes the Boss.

#include "th03/extra.h"

#include "core/gfx/types.h"

typedef enum {
    GAUGE_ATTACK_NONE = 0,
    GAUGE_ATTACK_PELLET = 1,
    GAUGE_ATTACK_BULLET = 3,
    GAUGE_ATTACK_BOSS = 5,
} GAUGE_ATTACK;

// One player's gauge. current is zero while no attack runs and starts
// at the GAUGE_ATTACK that runs; next is the GAUGE_ATTACK that the
// warning announces. The counts are this round's.
typedef struct {
    uint8_t current;
    uint8_t next;
    uint8_t level;
    bool warning;
    bool fresh_portrait;
    uint8_t boss_attacks;
    uint8_t boss_reversals;
    uint8_t boss_panics;
    uint8_t gauge_attacks;
    bool panic;
} GAUGE_PLAYER;

// Both gauges and the Boss they route. boss_launcher is 255 while no Boss
// fights.
typedef struct {
    GAUGE_PLAYER players[2];
    uint16_t boss_threshold;
    uint8_t boss_launcher;
    uint8_t boss_level;
} GAUGES;

// The gauges, which only the Gauge_* verbs change.
extern const GAUGES *const g_Gauges;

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

// Claims a new fight and consumes only its launch request.
void Gauge_LaunchBoss(uint8_t player);

// Raises the Boss level and resets the threshold unless a reversal waits.
void Gauge_DefeatBoss(uint8_t player);

// Clears the Boss launcher after the drawn explosion, keeping the threshold.
void Gauge_FinishBoss(void);

// Clears the Boss launcher and restores the initial threshold after a fall.
void Gauge_FallBoss(void);

// Consumes a fresh portrait request at its actual draw, keeping warning busy.
bool Gauge_TakeWarningPortrait(uint8_t player);
