#pragma once

// Runs the nine Extra-attack families and Ellen's retained trails.

#include "th03/bullet_pool.h"
#include "th03/display/draw.h"
#include "th03/playfield.h"

// Kotohime's detonation pattern, which Gauge sets.
typedef struct {
    uint8_t count;
    bool reverse;
    BULLET_TYPE type;
} EXTRA_PATTERN;

typedef struct {
    PLAYFIELD_FRAME frame;
    EXTRA_PATTERN pattern;
    uint8_t bullet_speed;
    bool bombs[2];
    bool banner;
} EXTRA_INPUT;

// One slot of an owner's Extra attacks.
typedef struct {
    MATH16_VECTOR center;
    MATH16_VECTOR velocity;
    int16_t target_x;
    int16_t boundary_x;
    int16_t duration;
    int16_t radius;
    uint8_t state;
    uint8_t frame;
    uint8_t player;
    uint8_t mode;
    uint8_t angle;
    uint8_t speed;
    bool homing_disabled;
} EXTRA;

// One Extra_Add call, shared by the slots it fills: the random target,
// angle and spin are drawn once before the first slot.
typedef struct {
    MATH16_VECTOR center;
    MATH16_VECTOR target;
    const PLAYFIELD_FRAME *frame;
    uint8_t owner;
    uint8_t angle;
    uint8_t spin;
    uint8_t added;
} EXTRA_ADD;

// What one owner's attacks draw with: the opponent's field clip, the
// three sheets and the foreground shifts.
typedef struct {
    CLIP clip;
    const PI_IMAGE *normal;
    const PI_IMAGE *extra;
    const PI_IMAGE *frame;
    const int16_t *foreground_shift;
    uint8_t owner;
    uint8_t other;
} EXTRA_DRAW;

// One character's Extra attacks. count is the number of slots, add_count
// how many of them Extra_Add fills, and step the slots that one attack
// takes. add returns whether it filled the slot and the add is done.
// prepare draws the add's shared randomness before the first slot.
// init clears the character's own state for a new battle. update runs
// for each busy slot; a character that updates the whole field itself
// sets update_all instead. add_special fills the first free slot from
// special_first; a character that picks its slot itself sets
// add_special_all instead. A slot that is not in state 1 draws as a
// transition: it appears by its state when appear_by_state, else by its
// frame, and fades by its duration when fade_by_duration, else by its
// frame. The other slots of a step transition with the first.
// age_on_draw steps the busy slots' frames in Extra_Draw. Hooks a
// character does not need are null.
typedef struct {
    uint8_t count;
    uint8_t add_count;
    uint8_t step;
    uint8_t special_first;
    bool appear_by_state;
    bool fade_by_duration;
    bool age_on_draw;
    void (*init)(void);
    void (*prepare)(EXTRA_ADD *add);
    bool (*add)(EXTRA *e, size_t i, EXTRA_ADD *add);
    void (*add_special)(EXTRA *e, uint8_t owner, uint8_t angle, uint8_t mode);
    void (*add_special_all)(
        EXTRA slots[16], uint8_t owner, MATH16_VECTOR center,
        const PLAYFIELD_FRAME *frame);
    void (*update)(EXTRA *e, size_t i, uint8_t owner, const EXTRA_INPUT *input);
    void (*update_all)(
        EXTRA slots[16], uint8_t owner, const EXTRA_INPUT *input);
    void (*draw)(
        const EXTRA_DRAW *draw, const EXTRA *e, size_t i, MATH16_VECTOR p);
} EXTRA_STRATEGY;

extern const EXTRA_STRATEGY g_ExtraReimu;
extern const EXTRA_STRATEGY g_ExtraMima;
extern const EXTRA_STRATEGY g_ExtraMarisa;
extern const EXTRA_STRATEGY g_ExtraEllen;
extern const EXTRA_STRATEGY g_ExtraKotohime;
extern const EXTRA_STRATEGY g_ExtraKana;
extern const EXTRA_STRATEGY g_ExtraRikako;
extern const EXTRA_STRATEGY g_ExtraChiyuri;
extern const EXTRA_STRATEGY g_ExtraYumemi;

// Resets all Extra attacks for a new battle; character IDs are zero-based.
void Extra_Init(const uint8_t characters[2]);

// Frees slots, retaining payloads and Ellen's histories.
void Extra_BeginRound(void);

// Launches the selected family toward the opponent's field, taking the
// first free slots. Ellen and Kana draw randomness even when saturated.
void Extra_Add(
    uint8_t owner, MATH16_VECTOR center, const PLAYFIELD_FRAME *frame);

// Adds an attack from a Gauge or Boss pattern. Yumemi uses slots 8..15;
// Kotohime uses slot 8 or overwrites slot 9 and flies from the player.
// Mima and Chiyuri do not use this allocator.
void Extra_AddSpecial(
    uint8_t owner, MATH16_VECTOR center, uint8_t angle, uint8_t mode,
    const PLAYFIELD_FRAME *frame);

// Updates one owner's attacks and marks them in the opponent's collision
// map.
void Extra_Update(uint8_t owner, const EXTRA_INPUT *input);

// Draws one owner's attacks from its shot sheet (16.PI), extra-attack
// sheet (EX.PI) and the enemy sheet (EN2.PI). Reimu's animation advances
// only in Extra_Draw, once per drawn battle frame.
void Extra_Draw(
    uint8_t owner, const PI_IMAGE *normal, const PI_IMAGE *extra,
    const PI_IMAGE *frame, const int16_t foreground_shift[2]);

// Returns the screen column of field x in the player's field.
int16_t Extra_ScreenX(int16_t x, uint8_t player, const int16_t shifts[2]);

// Moves p by v, wrapping each coordinate to 16 bits.
void Extra_Advance(MATH16_VECTOR *p, MATH16_VECTOR v);

// Returns whether p is radius or more outside the playfield.
bool Extra_Outside(MATH16_VECTOR p, int16_t radius);

// Starts e flying from the player's field toward target in the other one.
void Extra_FlyInit(
    EXTRA *e, MATH16_VECTOR from, MATH16_VECTOR target, uint8_t player,
    int16_t speed, const PLAYFIELD_FRAME *frame);

// Moves a flying e; returns true when it arrives in the opponent's field.
bool Extra_FlyUpdate(EXTRA *e, uint8_t owner);

// Tests an attack box at center against the player's shots, charge and
// Bomb (Player_HitAttack); returns the damage.
uint8_t Extra_Hit(
    uint8_t player, MATH16_VECTOR center, MATH16_VECTOR radius,
    const EXTRA_INPUT *input);

// Marks a clover of three rectangles at center in the collision map.
void Extra_Clover(uint8_t player, MATH16_VECTOR center);

// Adds the bullets the Bullets settings describe for the owner.
void Extra_AddBullets(uint8_t owner, const EXTRA_INPUT *input);

// Draws the width x height sprite at source_x, source_y of picture at
// left, top, clipped to clip.
void Extra_Sprite(
    const PI_IMAGE *picture, uint16_t source_x, uint16_t source_y,
    uint16_t width, uint16_t height, int16_t left, int16_t top,
    const CLIP *clip);

// Returns the screen position of e.
MATH16_VECTOR Extra_Position(const EXTRA *e, const int16_t foreground_shift[2]);
