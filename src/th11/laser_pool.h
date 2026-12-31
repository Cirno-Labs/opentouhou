#pragma once

#include "th11/anm.h"
#include "th11/bullet_pool.h"
#include "th11/frame_timer.h"
#include "th11/player/shots.h"

#include "core/base/result.h"
#include "core/math/vec.h"

#include <stdint.h>

// Owns line and infinite lasers, their commands, collisions and clearing.
// Borrows live player facts, the hit callback and the retaliation shot owner.

#define LASER_COUNT 256

typedef enum {
    LASER_LINE = 0,
    LASER_BEAM = 1,
} LASER_KIND;

typedef enum {
    LASER_REMOVED = 1,
    LASER_ON = 2,
    LASER_WAITING = 3,
    LASER_GROWING = 4,
    LASER_SHRINKING = 5,
} LASER_STATE;

typedef enum : uint32_t {
    LASER_LINE_ADDITIVE = 1,
    LASER_BEAM_FOLLOW_BOSS = 1,
    LASER_BEAM_ADDITIVE = 2,
    LASER_BEAM_SET_ID = 4,
    LASER_BEAM_PROTECTED = 8,
} LASER_FLAG;

typedef enum : uint32_t {
    LASER_CLEAR_ITEMS = 1,
    LASER_CLEAR_RETALIATION = 2,
} LASER_CLEAR_EFFECT;

// Holds a line's growth and commands, or a beam's timed width and movement.
// Supplies explicit initial values for both kinds, including beam speed.
typedef struct {
    LASER_KIND kind;
    VEC3 pos;
    VEC3 velocity;
    float angle;
    float speed;
    float length;
    float max_length;
    float distance;
    float width;
    float turn_speed;
    int32_t wait_frames;
    int32_t grow_frames;
    int32_t hold_frames;
    int32_t shrink_frames;
    int16_t type;
    int16_t color;
    uint32_t flags;
    int32_t id;
    int32_t sound;
    int32_t command_sound;
    // Only lines run commands. Boost, curve, aimed/absolute turns, wrap and
    // home retain blocking bits but have no native motion. Relative turns
    // use raw angles. Bounce decrements frames in the commands copied to
    // children. CHANGE_TYPE binds base script + color without remapping;
    // STORE changes the ID and CANCEL sets WAITING without removing it.
    BULLET_COMMAND commands[BULLET_COMMAND_COUNT];
} LASER_SPAWN;

// Keeps facts current before calc19 and referenced storage alive until removal.
// boss_pos may be null while no boss exists, and hud_blocked without a HUD.
// Other references stay live, including mutations by begin_collision.
typedef struct {
    PLAYER_SHOTS *shots;
    const VEC3 *player_pos;
    const VEC3 *player_half_size;
    const VEC3 *boss_pos;
    void (*begin_collision)(void);
    const int32_t *player_mode;
    const uint32_t *player_flags;
    const int32_t *invulnerable_frames;
    const bool *hud_blocked;
    bool blocks_updates;
    bool hides_lasers;
    bool freezes_time;
} LASER_INPUT;

typedef struct LASER {
    struct LASER *next;
    struct LASER *prev;
    LASER_KIND kind;
    LASER_STATE state;
    int32_t id;
    FRAME_TIMER timer;
    FRAME_TIMER graze_timer;
    FRAME_TIMER start_timer;
    VEC3 pos;
    VEC3 velocity;
    float angle;
    float length;
    float width;
    float speed;
    float traveled;
    int16_t type;
    int16_t color;
    uint8_t cancelled;
    bool started;
    int32_t warning;
    LASER_SPAWN spawn;
    int32_t next_command;
    uint32_t running;
    int32_t countdown;
    FRAME_TIMER start_fast_timer;
    BULLET_ACCELERATE accelerate;
    struct {
        FRAME_TIMER timer;
        float speed;
        float angle;
        int32_t frames;
    } curve;
    BULLET_TURN turn;
    struct {
        float speed;
        int32_t frames;
        int32_t count;
        uint32_t sides;
    } bounce;
    FRAME_TIMER wait_timer;
    FRAME_TIMER wrap_timer;
    struct {
        FRAME_TIMER timer;
        float rate;
        float angle;
        int32_t frames;
    } home;
    ANM_VM sprite;
    ANM_VM flare;
} LASER;

typedef struct {
    LASER *first;
    LASER *last;
    int32_t count;
    int32_t last_id;
} LASER_POOL;

extern const LASER_POOL *const g_LaserPool;

// Loads cached bullet.anm and registers calc19 and draw27, initially disabled.
// Missing player owners or scripts fail without an active registration.
RESULT LaserPool_Register(const LASER_INPUT *input);
void LaserPool_Remove(void);
void LaserPool_SetEnabled(bool enabled);

// Frees all lasers at once without cancel effects, retaining shared animations.
void LaserPool_Reset(void);

// Appends a request, returning its generated ID or 0 when full. A beam may
// replace its object ID with spawn.id; the returned generated ID stays
// distinct. An unknown kind consumes an ID without appending an object.
int32_t LaserPool_Spawn(const LASER_SPAWN *spawn);

// Returns the first matching ID, including pending removal; ID 0 finds none.
LASER *LaserPool_Find(int32_t id);
void Laser_SetPosition(LASER *laser, VEC3 pos);
void Laser_SetSpeed(LASER *laser, float speed);
void Laser_SetWidth(LASER *laser, float width);
void Laser_SetAngle(LASER *laser, float angle);

// Sets a beam's source angular velocity, or a line's source width.
void Laser_SetTurnSpeed(LASER *laser, float speed);
void Laser_SetId(LASER *laser, int32_t id);

// Sets a beam's source velocity. For a line, sets its source angle,
// maximum length and initial length from x, y and z.
void Laser_SetSourceMotion(LASER *laser, VEC3 value);

// Marks live lasers for deletion at their next update, without effects.
void LaserPool_FreeAll(void);

// Cancels a laser with an effect every 16 pixels and optional cancel items.
// Protection spares a line with a nonzero countdown or a protected beam.
// Returns the number of sampled pieces; removal waits until the next update.
int32_t Laser_Cancel(LASER *laser, bool items, bool respect_protection);
int32_t LaserPool_Cancel(int32_t id);
int32_t LaserPool_CancelToItems(int32_t id);
void LaserPool_CancelAll(void);
void LaserPool_CancelAllToItems(void);
void LaserPool_ClearAll(bool items, bool respect_protection);

// Cuts covered samples and keeps the uncovered runs as moving line segments.
// Returns hit samples. Rectangle drops are boolean; radius effects are
// LASER_CLEAR_EFFECT bits. Respects protection when requested.
int32_t Laser_CutRect(
    LASER *laser, VEC3 center, VEC3 size, bool items, bool respect_protection);
int32_t Laser_CutCircle(
    LASER *laser, VEC3 center, float radius, uint32_t effects,
    bool respect_protection);
int32_t LaserPool_CutRect(VEC3 center, VEC3 size);
int32_t LaserPool_CutRectToItems(VEC3 center, VEC3 size);
int32_t LaserPool_CutCircle(VEC3 center, float radius);
int32_t LaserPool_CutCircleToItems(VEC3 center, float radius);
int32_t LaserPool_ClearRect(
    VEC3 center, VEC3 size, bool items, bool respect_protection);
int32_t LaserPool_ClearCircle(
    VEC3 center, float radius, uint32_t effects, bool respect_protection);

// Returns 2 when the rotated beam bounds overlap the radius box, otherwise 0.
int32_t Laser_ProbeCircle(const LASER *laser, VEC3 pos, float radius);

// Steers waiting beams toward their changing source angle and applies their
// warning color on player overlap or within sixty frames of activation.
void LaserPool_AdjustWaitingAim(float angle_step);
