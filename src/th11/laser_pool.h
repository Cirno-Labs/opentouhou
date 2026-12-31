#pragma once

#include "th11/anm.h"
#include "th11/bullet_pool.h"
#include "th11/frame_timer.h"
#include "th11/player/shots.h"

#include "core/base/result.h"
#include "core/math/vec.h"

#include <stdint.h>

// Runs the enemy lasers: line lasers, which fly and run commands, and
// beams, which grow wide, hold and narrow. Both can be cancelled or cut.

#define LASER_COUNT 256

typedef enum {
    LASER_LINE = 0,
    LASER_BEAM = 1,
} LASER_KIND;

// The states of a laser.
typedef enum {
    LASER_REMOVED = 1, // freed at the next update
    LASER_ON = 2,
    LASER_WAITING = 3,
    LASER_GROWING = 4,
    LASER_SHRINKING = 5,
} LASER_STATE;

// Names the bits of LASER_SPAWN::flags. A line laser and a beam read the
// same bits differently.
typedef enum : uint32_t {
    // Draws a line laser with additive blending.
    LASER_LINE_ADDITIVE = 1,
    // Keeps a beam at the boss, while there is one.
    LASER_BEAM_FOLLOW_BOSS = 1,
    // Draws a beam with additive blending.
    LASER_BEAM_ADDITIVE = 2,
    // Gives a beam LASER_SPAWN::id instead of a new id.
    LASER_BEAM_SET_ID = 4,
    // Spares a beam from the clears that respect protection.
    LASER_BEAM_PROTECTED = 8,
} LASER_FLAG;

// Names what a circle clear does at each piece it cuts, besides its cancel
// effect.
typedef enum : uint32_t {
    LASER_CLEAR_ITEMS = 1, // drops an ITEM_CANCEL
    LASER_CLEAR_RETALIATION = 2, // fires a player retaliation shot
} LASER_CLEAR_EFFECT;

// Holds what a laser is spawned with. The pieces of a cut line laser and
// its bounces are spawned with the same, so it changes as the laser runs.
typedef struct {
    LASER_KIND kind;
    VEC3 pos;
    VEC3 velocity; // a beam's; a line laser's follows angle and speed
    float angle;
    float speed;
    float length;
    float max_length;
    // How far a line laser flies before it shortens away; 0 for no limit.
    float distance;
    float width;
    float turn_speed; // a beam's, added to its angle each frame
    int32_t wait_frames;
    int32_t grow_frames;
    int32_t hold_frames;
    int32_t shrink_frames;
    int16_t type; // the bullet type of the sprite
    int16_t color;
    uint32_t flags; // LASER_FLAG
    int32_t id; // a beam's id with LASER_BEAM_SET_ID
    int32_t sound; // posted on spawn; -1 for none
    int32_t command_sound; // played as a command starts or turns
    // Holds a line laser's commands, which it changes as it runs them. A
    // line laser runs fewer of them than a bullet; laser_pool.c lists the
    // differences.
    BULLET_COMMAND commands[BULLET_COMMAND_COUNT];
} LASER_SPAWN;

// Holds what the lasers read of the player and the game. It must stay
// valid until LaserPool_Remove; the values are read on each update.
typedef struct {
    // Fires the retaliation shots of LASER_CLEAR_RETALIATION.
    PLAYER_SHOTS *shots;
    const VEC3 *player_pos;
    const VEC3 *player_half_size;
    // Points at the boss position, or is null while there is no boss.
    const VEC3 *boss_pos;
    // Starts the player's hit; called before the laser is cut at the
    // player.
    void (*begin_collision)(void);
    // Points at the PLAYER_MODE; dying, clearing and hit spare the player.
    const int32_t *player_mode;
    // Points at the player flags; PLAYER_FLAG_SPARED spares the player.
    const uint32_t *player_flags;
    // Points at the frames the player stays invulnerable.
    const int32_t *invulnerable_frames;
    // Points at a flag that spares the player while set; may be null.
    const bool *hud_blocked;
    // Skips the update while set.
    bool blocks_updates;
    // Skips the update and the draw while set.
    bool hides_lasers;
    // Runs the update at speed 0 while set.
    bool freezes_time;
} LASER_INPUT;

// Holds a laser. A hit cuts the laser in a 32 by 32 box at the player.
typedef struct LASER {
    struct LASER *next; // in spawn order
    struct LASER *prev;
    LASER_KIND kind;
    LASER_STATE state;
    int32_t id;
    FRAME_TIMER timer; // counts its frames; a beam's restarts each state
    // Spaces a line laser's grazes 3 frames apart.
    FRAME_TIMER graze_timer;
    // Holds a line laser's play area test back while above 0, 30 frames
    // from its spawn.
    FRAME_TIMER start_timer;
    VEC3 pos;
    VEC3 velocity;
    float angle;
    float length;
    float width;
    // A line laser's growth and speed; a beam's length growth.
    float speed;
    // How far a line laser has flown.
    float traveled;
    int16_t type;
    int16_t color;
    // Counts the updates since it was cancelled; it is freed at 2.
    uint8_t cancelled;
    bool started; // set after its first update
    int32_t warning;
    LASER_SPAWN spawn;
    int32_t next_command;
    uint32_t running; // the BULLET_FLAG of the behaviors that run
    // Counts down; the clears that respect protection skip a line laser
    // while it is nonzero.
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
        uint32_t sides; // BULLET_SIDE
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
    ANM_VM flare; // the glow at its start
} LASER;

typedef struct {
    LASER *first;
    LASER *last;
    int32_t count;
    int32_t last_id;
} LASER_POOL;

extern const LASER_POOL *const g_LaserPool;

// Loads bullet.anm into BULLET_ANM_SLOT, unless it is there, and adds the
// update (priority 19) and draw (27) elements, disabled and with no
// lasers. Fails, adding nothing, when input lacks a field or bullet.anm
// lacks a script.
RESULT LaserPool_Register(const LASER_INPUT *input);

// Removes the elements and frees the lasers.
void LaserPool_Remove(void);

// Enables or disables the update and draw elements together.
void LaserPool_SetEnabled(bool enabled);

// Frees every laser at once, without its cancel.
void LaserPool_Reset(void);

// Spawns a laser at the end of the list. Returns its new id, or 0 with
// LASER_COUNT lasers already there. A beam with LASER_BEAM_SET_ID takes
// spawn.id instead, but the new id is still returned. A kind that is
// neither LASER_LINE nor LASER_BEAM uses up an id and spawns nothing.
int32_t LaserPool_Spawn(const LASER_SPAWN *spawn);

// Returns the first laser of id, removed ones included, or nullptr for
// none. Id 0 finds none.
LASER *LaserPool_Find(int32_t id);

void Laser_SetPosition(LASER *laser, VEC3 pos);
void Laser_SetSpeed(LASER *laser, float speed);
void Laser_SetWidth(LASER *laser, float width);
void Laser_SetAngle(LASER *laser, float angle);

// Sets the turn speed of a beam. For a line laser, sets the width that
// its pieces and bounces take.
void Laser_SetTurnSpeed(LASER *laser, float speed);

void Laser_SetId(LASER *laser, int32_t id);

// Sets the velocity of a beam. For a line laser, x sets the angle that
// its pieces and bounces take and y the length it grows to. z sets the
// length its pieces start with.
void Laser_SetSourceMotion(LASER *laser, VEC3 value);

// Frees every laser at the next update with no cancel sprites, unless it
// is removed or cancelled already.
void LaserPool_FreeAll(void);

// Cancels laser into cancel sprites, one every 16 pixels, and removes it.
// Drops an ITEM_CANCEL at each in the play area with items. With
// respect_protection, spares a protected laser (see LASER::countdown and
// LASER_BEAM_PROTECTED). Returns how many sprites it laid.
int32_t Laser_Cancel(LASER *laser, bool items, bool respect_protection);

// Cancels the laser of id, if there is one, as Laser_Cancel does.
int32_t LaserPool_Cancel(int32_t id);

// Cancels the laser of id as LaserPool_Cancel does, into items.
int32_t LaserPool_CancelToItems(int32_t id);

// Cancels every laser that is not removed already, as LaserPool_Cancel
// does.
void LaserPool_CancelAll(void);

// Cancels every laser as LaserPool_CancelAll does, into items.
void LaserPool_CancelAllToItems(void);

// Cancels every laser that is not removed already, as Laser_Cancel does.
void LaserPool_ClearAll(bool items, bool respect_protection);

// Cuts laser where a rectangle at center of size covers it, in pieces of
// 16; each cut piece lays a cancel sprite. The uncut pieces fly on as
// line lasers. Drops an ITEM_CANCEL at each cut piece in the play area with
// items, and respects protection as Laser_Cancel does. Returns how many
// pieces were cut.
int32_t Laser_CutRect(
    LASER *laser, VEC3 center, VEC3 size, bool items, bool respect_protection);

// Cuts laser as Laser_CutRect does where a circle at center of radius
// covers it, with the LASER_CLEAR_EFFECT bits of effects at each piece.
int32_t Laser_CutCircle(
    LASER *laser, VEC3 center, float radius, uint32_t effects,
    bool respect_protection);

// Cuts every laser as Laser_CutRect does, without items or protection.
int32_t LaserPool_CutRect(VEC3 center, VEC3 size);

// Cuts every laser as LaserPool_CutRect does, into items.
int32_t LaserPool_CutRectToItems(VEC3 center, VEC3 size);

// Cuts every laser as Laser_CutCircle does, without effects or protection.
int32_t LaserPool_CutCircle(VEC3 center, float radius);

// Cuts every laser as LaserPool_CutCircle does, into items.
int32_t LaserPool_CutCircleToItems(VEC3 center, float radius);

// Cuts every laser that is not removed as Laser_CutRect does. Returns the
// sum of the pieces cut.
int32_t LaserPool_ClearRect(
    VEC3 center, VEC3 size, bool items, bool respect_protection);

// Cuts every laser that is not removed as Laser_CutCircle does. Returns
// the sum of the pieces cut.
int32_t LaserPool_ClearCircle(
    VEC3 center, float radius, uint32_t effects, bool respect_protection);

// Returns 2 when a square of half size radius at pos touches the box of
// laser, 0 otherwise.
int32_t Laser_ProbeCircle(const LASER *laser, VEC3 pos, float radius);

// Turns the spawn angle of each waiting beam by -angle_step, and the beam
// a tenth of the way towards it. Colors a beam red instead while it covers
// the player or in its last 60 frames of waiting.
void LaserPool_AdjustWaitingAim(float angle_step);
