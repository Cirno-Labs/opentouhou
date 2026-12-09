#pragma once

// Tracks both players' health, weapons, Hyper state and shared velocity.
// Each frame, a human or CPU strategy controls each player.

#include "th03/playfield.h"
#include "th03/session.h"

#include "pc98/zun/bfnt.h"
#include "pc98/zun/math16.h"
#include "pc98/zun/pi.h"

typedef struct {
    const MATH16_VECTOR *boss_target;
    uint32_t frame;
    uint16_t result_frame;
    int16_t palette_tone;
    int16_t foreground_shift;
    bool banner;
} PLAYER_INPUT;

typedef struct {
    bool suppress_collision;
    bool damage_all;
    bool spent_bomb;
} PLAYER_ACTION;

// Controls one player on its unlocked frames. Every strategy keeps state
// for both players and resets it whether or not it controls them.
typedef struct {
    // Resets the controller for a new battle.
    void (*init)(void);
    // Takes the round's 64 rolled charge thresholds and safety frames.
    void (*begin_round)(
        uint8_t player, const uint8_t thresholds[64], uint16_t safety_frames);
    // Restarts the movement frame.
    void (*reset_frame)(uint8_t player);
    // Moves the player and returns the keys that drive its weapons.
    uint16_t (*control)(
        uint8_t player, uint16_t keys, const PLAYER_INPUT *input,
        PLAYER_ACTION *action);
} PLAYER_STRATEGY;

extern const PLAYER_STRATEGY g_PlayerHuman;
extern const PLAYER_STRATEGY g_PlayerCpu;

typedef struct {
    MATH16_VECTOR center;
    uint8_t speed[4];
    uint8_t base_speed[5];
    uint8_t character;
    uint8_t shot_release;
    uint8_t shot_mode;
    uint8_t spell_ready_frames;
    bool hyper_handler;
    uint8_t movement_cel;
    uint8_t invincibility;
    int8_t halfhearts;
    uint8_t damage_next;
    uint8_t move_lock;
    uint8_t knockback_time;
    uint8_t knockback_angle;
    uint8_t knockback_length;
    uint8_t lose_time;
    bool knockback_active;
    uint16_t gauge_available;
    uint16_t gauge_charged;
    uint8_t shot_active;
    uint8_t bombs;
    bool hyper_active;
} PLAYER;

typedef struct {
    PLAYER players[2];
    MATH16_VECTOR velocity;
    MATH16_VECTOR loss_origin;
    int16_t loss_radius;
} PLAYERS;

// Holds both players and the velocity and loss explosion they share.
extern const PLAYERS *const g_Players;

typedef struct {
    uint16_t gauge_available;
    uint16_t gauge_charged;
    int8_t halfhearts;
    uint8_t bombs;
    bool hyper_active;
} PLAYER_HUD;

typedef struct {
    uint8_t halfhearts;
    bool hit;
    bool defeated;
} PLAYER_HIT;

typedef struct {
    bool active;
    bool started;
    bool finished;
    int16_t foreground_shift;
    int16_t palette_tone;
} PLAYER_LOSS;

// Resets both players for a new battle; character IDs are zero-based.
void Player_Init(const uint8_t characters[2]);

// Resets round health, protection and motion, then rolls 64 CPU charge
// thresholds each with direct RNG draws and passes them with the safety
// frames to every strategy. Keeps base speeds, normal poses, knockback
// angle/length and shared velocity.
void Player_BeginRound(const uint16_t safety_frames[2]);

// Restarts every strategy's movement frame for both players.
void Player_ResetControlFrames(void);

// Advances the session's human or CPU strategy, motion, charge, ordinary
// weapons and Hyper. Posts sounds in call order. damage_all requests one frame
// on this field; suppress_collision covers knockback, charge release and active
// Hyper. Loss and hit queries run separately in battle order.
PLAYER_ACTION Player_Update(
    uint8_t player, uint16_t keys, const PLAYER_INPUT *input);

// Queries the player's four-tile collision box, updates damage and skill,
// and starts knockback or defeat. suppressed covers charge/Hyper/defeat and
// the controls update's knockback flag. tone and shift are simulation state.
PLAYER_HIT Player_CheckHit(
    uint8_t player, uint8_t cpu_damage_additional, int16_t tone,
    int16_t foreground_shift, bool suppressed);

// Advances a loss countdown and the shared explosion geometry. Active
// ticks request two reset frames. started requests sound 14, the explosion
// phase and damage to the other field; finished requests the winner,
// round-win HUD, banner phase and result-frame reset. The battle's banner
// phase must skip this call, including the second player's same-tick call.
PLAYER_LOSS Player_UpdateLoss(
    uint8_t player, int16_t foreground_shift, uint16_t result_frame);

MATH16_VECTOR Player_GetCenter(uint8_t player);

// Supplies the counters and gauge state drawn by HUD and read by the CPU.
PLAYER_HUD Player_GetHud(uint8_t player);

// Increases each player's next-hit damage up to six at the ring refill.
void Player_AdvanceDamage(void);

// Adds available gauge up to 4080 outside Hyper. Round retries retain it.
void Player_AddGauge(uint8_t player, uint8_t amount);

// Advances the player's charge-shot family, which may clear the charged
// gauge or lock and unlock ordinary firing. boss is as for Charge_Update.
void Player_UpdateCharge(uint8_t player, const MATH16_VECTOR *boss);

// Tests an Extra or Boss target against shots, charge and even-frame Bomb
// damage, without consuming chain explosions.
// Banner defeat and targets above the top edge suppress the whole test.
uint8_t Player_HitAttack(
    uint8_t player, MATH16_VECTOR center, MATH16_VECTOR radius, bool bomb,
    bool banner, const PLAYFIELD_FRAME *frame);

// Reports invincibility or active Hyper, which skip CPU collision queries.
bool Player_IsProtected(uint8_t player);

// Spends a Bomb, or enters Hyper with a full gauge and no Bombs left,
// unless a Bomb or Hyper is active. Returns whether Hyper started.
bool Player_UseBomb(uint8_t player, int16_t foreground_shift);

// Sets the shot release counter: 0 keeps charging, 4 releases the charge.
void Player_SetShotRelease(uint8_t player, uint8_t release);

// Restores a CPU retry's position, keeping shared velocity and normal pose.
void Player_RestoreCenter(uint8_t player, MATH16_VECTOR center);

// Attempts one exact direction and sets the pose from it. Invalid and idle
// input clear velocity; only valid input moves the center.
bool Player_Move(uint8_t player, uint16_t direction);

// Draws both base poses or loss explosions, then both glow and charge
// overlays. Uses nine-cell 32x32 CH.BF2 banks and 16-cell 32x16 ZIKICW.BF2.
// page_back selects protected glow poses; drawing does not advance state.
void Player_Draw(
    const BFNT *const patterns[2], const BFNT *rings, const PI_IMAGE *enemy,
    const int16_t foreground_shift[2], uint16_t result_frame, bool page_back);
