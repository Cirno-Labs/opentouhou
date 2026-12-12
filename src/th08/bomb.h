#pragma once

#include "th08/anm.h"
#include "th08/effect_pool.h"
#include "th08/player.h"
#include "th08/strings.h"

#include "core/math/vec.h"
#include "stg/timer.h"

#include <stdint.h>

// Runs the bomb and the Last Word of each character, which move their
// parts and start bomb hitboxes and hit areas on the player. Each
// character's pair sits in bomb/, one strategy per character.

#define BOMB_PART_COUNT 0x80
#define BOMB_SPRITE_COUNT 8 // per part
#define BOMB_TRAIL_COUNT 0x20
// The x of the homing target when there is none, or less.
#define BOMB_NO_TARGET -100.0f
// The states of a part.
#define BOMB_PART_FREE 0
#define BOMB_PART_FLYING 1
#define BOMB_PART_BURST 2

// Holds one of the parts that a bomb moves.
typedef struct {
    int32_t state;
    int32_t burst_timer;
    union {
        float homing_speed;
        float laser_angle;
        float speed_step; // added to speed every frame
    };
    float speed;
    float angle;
    VEC3 pos;
    VEC3 trail[BOMB_TRAIL_COUNT]; // newest first
    VEC3 velocity;
    VEC3 acceleration;
    ANM_VM vms[BOMB_SPRITE_COUNT];
    EFFECT *effect;
    TIMER timer;
    // The bomb hitbox and the hit area on the player that follow the part.
    PLAYER_AREA *hitbox;
    PLAYER_AREA *hit_area;
} BOMB_PART;

// Holds what the bomb asks of the player in the current frame.
typedef struct {
    // Sets the invulnerable timer of the player as the bomb starts. The
    // timer runs on after the bomb stops.
    int32_t invulnerable_frames;
    // Scales the movement; returns to 1 in the frame that the bomb stops.
    float speed_scale;
    // Set in the frames that the bomb moves the player to player_pos.
    bool moves_player;
    VEC3 player_pos;
    // Set in the frame that the bomb restarts the player's sprite on its
    // first script.
    bool restarts_sprite;
} BOMB_RESULT;

typedef struct {
    bool running;
    // Set for the bombs of the youkai of a team, which keep focus held
    // through the bomb.
    bool youkai;
    bool last_word;
    // Set for the dissolve bomb that a hit in a Last Spell forces: it ends
    // the Last Spell and kills the bosses as it stops.
    bool dissolve;
    int32_t duration;
    int32_t spawn_count; // of the parts or effects that some bombs number
    TIMER timer;
    BOMB_PART parts[BOMB_PART_COUNT];
    VEC3 start_pos;
    // The player position and homing target that the running Bomb_Start,
    // Bomb_Update or Bomb_Draw got.
    VEC3 player_pos;
    VEC3 target;
    // What the running bomb asks of the player, from its start.
    int32_t invulnerable_frames;
    float speed_scale;
    // What it asks in the current frame: a bomb that moves the player sets
    // player_pos and moves_player.
    bool moves_player;
    bool restarts_sprite;
} BOMB;

// Holds the hooks that run one bomb for a frame and draw it, and the
// name and sprite that its banner shows.
typedef struct {
    void (*update)(BOMB *bomb);
    void (*draw)(BOMB *bomb, const ANM_DRAW *draw);
    STRING name;
    // 1 for a Last Word's banner, except Youmu's, which the original
    // shows with the bomb's 0.
    int32_t banner_sprite;
} BOMB_HOOKS;

// Holds a character's bomb and its Last Word, and the face of the team,
// 0 or 1, whose portrait their banner shows.
typedef struct {
    BOMB_HOOKS bomb;
    BOMB_HOOKS last_word;
    int32_t face;
} BOMB_STRATEGY;

// Each character's bomb and Last Word.
extern const BOMB_STRATEGY g_BombReimu;
extern const BOMB_STRATEGY g_BombYukari;
extern const BOMB_STRATEGY g_BombMarisa;
extern const BOMB_STRATEGY g_BombAlice;
extern const BOMB_STRATEGY g_BombSakuya;
extern const BOMB_STRATEGY g_BombRemilia;
extern const BOMB_STRATEGY g_BombYoumu;
extern const BOMB_STRATEGY g_BombYuyuko;

// The dissolve bomb, the same for every character.
extern const BOMB_HOOKS g_BombDissolve;

extern const BOMB *const g_Bomb;

// Stops the bomb and clears all its state.
void Bomb_Reset(void);

// Starts the bomb of the youkai of the team of g_Session->run.character
// with youkai, else of the human, or that character's Last Word with
// last_word, and runs its first frame, as Bomb_Update does. A character
// alone has the same bombs on both sides.
BOMB_RESULT Bomb_Start(
    bool youkai, bool last_word, VEC3 player_pos, VEC3 target);

// Starts the dissolve bomb and runs its first frame, as Bomb_Start does.
BOMB_RESULT Bomb_StartDissolve(VEC3 player_pos, VEC3 target);

// Runs the bomb for a frame, with the player at player_pos and the homing
// target at target, whose x is -100 or less when there is none. Stops the
// bomb instead once its duration is over. Either way, moves the gauge
// 26000 over the duration towards the side of the bomb. The dissolve bomb
// moves no gauge; as it stops, it ends the Last Spell, kills every boss
// and releases its followers, and flashes the play area white. Returns
// what the bomb asks of the player in this frame.
BOMB_RESULT Bomb_Update(VEC3 player_pos, VEC3 target);

// Places the sprites of the running bomb in the play area, with the player
// at player_pos, and draws them with draw. The original draws the bomb in
// the player's drawing pass, so draw comes from the caller.
void Bomb_Draw(VEC3 player_pos, const ANM_DRAW *draw);

// Sets the duration of the bomb and the invulnerable frames of the player,
// for a strategy's first frame. Shows the bomb's name on the bomb banner,
// with the character's portrait and the Last Word's sprite for a Last
// Word, and the dissolve bomb's without a portrait. Frees every part,
// collects every item and keeps the player position as start_pos.
void Bomb_SetUp(BOMB *bomb, int32_t duration, int32_t invulnerable_frames);

// Returns whether the bomb's timer ticked to frame this frame.
bool Bomb_HasTickedTo(const BOMB *bomb, int32_t frame);

// Returns whether the bomb's timer ticked to a multiple of frames this
// frame.
bool Bomb_HasTickedEvery(const BOMB *bomb, int32_t frames);

// Returns whether the bomb runs its first frame.
bool Bomb_IsStarting(const BOMB *bomb);

// Tints the stage from gray to tint over the first 60 frames of the bomb,
// and back over the last 60, keeping the tint through the next frame.
void Bomb_Tint(const BOMB *bomb, uint32_t tint);

// Starts a fading ring of 32 segments with waves at the player, in
// reserved effect slot 4 plus spawn_count % 4, on script unless it is 0.
// Over 30 frames its radius and y radius ease out to to, its width grows
// from width to width_to, and it turns red and fades out. Counts it in
// spawn_count and plays the laser sound.
void Bomb_StartFadingRing(
    BOMB *bomb, int32_t script, float waves, VEC3 to, float width,
    float width_to);

// Moves vm to pos in the play area, plus its pos_offset, at depth 0.
void Bomb_Place(ANM_VM *vm, VEC3 pos);

// Turns vm to angle.
void Bomb_Turn(ANM_VM *vm, float angle);
