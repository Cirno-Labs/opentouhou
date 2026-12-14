#pragma once

#include "th09/anm.h"
#include "th09/effect_pool.h"
#include "th09/ex_attack.h"
#include "th09/player/shot_type.h"
#include "th09/player/shots.h"
#include "th09/side.h"

#include "core/base/result.h"
#include "core/math/vec.h"
#include "stg/timer.h"

#include <stdint.h>

// Runs each side's player: its movement and focus, the entry, death and
// respawn, the hit areas that clear bullets, the charge and spell gauges,
// the combo, the options and the four drops.

#define PLAYER_AREA_COUNT 0x200 // and one spare after them
#define PLAYER_BULLET_COUNT 0x80
#define PLAYER_TRAIL_COUNT 0x20
#define PLAYER_OPTION_COUNT 4
#define PLAYER_DROP_COUNT 4
#define PLAYER_HISTORY_COUNT 16
#define PLAYER_EX_ATTACK_COUNT 6
#define PLAYER_THREAT_COUNT 0x80
// The spell gauge holds 4 levels of this many.
#define PLAYER_GAUGE_LEVEL 100.0f
#define PLAYER_GAUGE_MAX 400.0f
// Numbers a side's sprites and scripts in the shared tables, where the
// original numbers them within the side's ANM slot. The title's, from
// 0x800, are freed before a match.
#define PLAYER_FIRST_SPRITE(side) (0x800 + (side) * 0x100)

typedef enum {
    PLAYER_ALIVE = 0,
    // Comes in from below the play area, from the entry or after a death.
    PLAYER_RESPAWNING = 1,
    // Held still by the CPU's tables; the original never leaves it.
    PLAYER_HELD = 2,
    // Blinks for state.timer frames, which a clear circle also starts.
    PLAYER_INVULNERABLE = 3,
    PLAYER_DYING = 4,
    // Waits for the round's dialogue, which brings it in: Player_Enter.
    PLAYER_WAITING = 5,
} PLAYER_STATE;

// Names how a hit area acts. CLEAR and the kinds after it clear the enemy
// bullets that they touch; DAMAGE and SPELL hurt the enemies.
typedef enum {
    PLAYER_AREA_DAMAGE = 0,
    PLAYER_AREA_CLEAR = 1,
    // Clears a bullet into a particle that flies to the other side.
    PLAYER_AREA_SEND = 2,
    PLAYER_AREA_SEND_ALSO = 3, // as SEND; no adder makes it
    // Damage that the enemies count apart, as the clear circles deal it.
    PLAYER_AREA_SPELL = 4,
} PLAYER_AREA_KIND;

// A circle while radius is set, else a width by height box, half sizes,
// turned by angle. It waits delay frames, then each frame its sizes grow
// and frames_left counts down; it ends at 0.
typedef struct {
    float x;
    float y;
    float radius;
    float radius_growth;
    float width;
    float height;
    float width_growth;
    float height_growth;
    float angle;
    int32_t frames_left;
    int32_t damage;
    int32_t hits;
    int32_t max_damage; // all that it deals, when above 0
    int32_t damage_interval;
    PLAYER_AREA_KIND kind;
    bool active;
    int32_t delay;
} PLAYER_AREA;

typedef enum {
    PLAYER_BULLET_FREE = 0,
    PLAYER_BULLET_FLYING = 1,
    PLAYER_BULLET_HIT = 2,
} PLAYER_BULLET_STATE;

// A shape handed to the player for one frame that kills it on touch: a box
// of half size about pos, turned by angle about origin unless angle is 0,
// or a circle of radius when radius is not 0.
typedef struct {
    VEC3 pos;
    VEC3 origin;
    VEC3 size;
    float radius;
    float angle;
    void *tag; // passed to PLAYER_EVENT_STRUCK; nullptr for none
} PLAYER_THREAT;

typedef struct PLAYER_BULLET {
    ANM_VM vm;
    VEC3 pos;
    VEC3 size;
    VEC3 velocity;
    float speed;
    float angle;
    TIMER timer;
    int16_t damage;
    PLAYER_BULLET_STATE state;
    int16_t type; // 2 leaves the play area without ending
    int16_t script;
    bool hit_blue; // drawn blue while hit
    // Where it was, newest first, for the shots that draw or hit along a
    // trail: up to the first x of -999, of which the shot uses
    // trail_length.
    VEC3 trail[PLAYER_TRAIL_COUNT];
    int16_t trail_length;
    const SHOT *shot; // fired from, with its callbacks
} PLAYER_BULLET;

typedef struct PLAYER_OPTION {
    ANM_VM vm;
    VEC3 pos;
    TIMER timer;
    // Runs each frame of the movement while set; the characters set it.
    void (*update)(SIDE_ID side, struct PLAYER_OPTION *option);
} PLAYER_OPTION;

// Holds the combo: hits close together count up and raise value, which
// the bonus keeps; the bonus goes to the score as bonus_timer runs out.
// Hits with points send particles to the other side as points pass their
// thresholds.
typedef struct {
    int32_t count;
    int32_t max_count;
    int32_t value;
    int32_t bonus;
    TIMER bonus_timer;
    TIMER timer; // the hits count while it runs
    int32_t attack_points; // sends attack particles (effect kind 4)
    int32_t spirit_points; // sends spirit particles (effect kind 1)
    int32_t extra_points; // the character's combo callback spends them
    int32_t kills; // the enemies killed in this combo (Player_CountKill)
    int32_t idle_frames; // since the last hit, outside dialogue
} PLAYER_COMBO;

// A character's part of the player, one file each in characters/. The
// callbacks may be nullptr, which does nothing.
typedef struct {
    const char *sht_path;
    // The ANM files: the first, or the second while the side's variant is
    // set.
    const char *anm_paths[2];
    // The effect that the focus starts beside effect 7.
    int32_t focus_effect;
    // The effect types the character's attacks start.
    int32_t effect_types[5];
    // Runs as a combo hit with points counts; it spends the points that
    // send its extra attacks.
    void (*combo)(SIDE_ID side, VEC3 pos, PLAYER_COMBO *combo);
    // Returns whether pos is in the focus area, for the enemies. The focus
    // is on.
    bool (*is_near)(SIDE_ID side, VEC3 pos);
    // How fast an enemy that the focus holds rises once held 120 frames,
    // as it drifts sideways at random; 0 stops it instead.
    float hold_rise;
    // The enemies of its attacks, which the other side's enemy pool loads.
    const char *ecl_path;
    // The first of its ANM's scripts that the interface starts: the faces
    // of its boss attacks, two for each side they land on (P2's first),
    // then its nameplate.
    int32_t hud_script;
    // The first script of the sprites that its boss shows on the other
    // side's stage.
    int32_t boss_script;
    // The extra attack types that its combo and its enemies send, in the
    // order of their numbers (ex_attack.c).
    const EX_ATTACK_TYPE *ex_attacks[PLAYER_EX_ATTACK_COUNT];
    // The shot callbacks that the character fills, at the indices that the
    // shot types name (shots.h).
    SHOT_CALLBACKS shots;
} PLAYER_CHARACTER;

// By CHARACTER.
extern const PLAYER_CHARACTER *const g_PlayerCharacters[16];

extern const PLAYER_CHARACTER g_PlayerCharacterReimu;
extern const PLAYER_CHARACTER g_PlayerCharacterMarisa;
extern const PLAYER_CHARACTER g_PlayerCharacterSakuya;
extern const PLAYER_CHARACTER g_PlayerCharacterYoumu;
extern const PLAYER_CHARACTER g_PlayerCharacterReisen;
extern const PLAYER_CHARACTER g_PlayerCharacterCirno;
extern const PLAYER_CHARACTER g_PlayerCharacterLyrica;
extern const PLAYER_CHARACTER g_PlayerCharacterMystia;
extern const PLAYER_CHARACTER g_PlayerCharacterTewi;
extern const PLAYER_CHARACTER g_PlayerCharacterYuuka;
extern const PLAYER_CHARACTER g_PlayerCharacterAya;
extern const PLAYER_CHARACTER g_PlayerCharacterMedicine;
extern const PLAYER_CHARACTER g_PlayerCharacterKomachi;
extern const PLAYER_CHARACTER g_PlayerCharacterEiki;
extern const PLAYER_CHARACTER g_PlayerCharacterMerlin;
extern const PLAYER_CHARACTER g_PlayerCharacterLunasa;

// One of the four sprites that fall towards the bottom and act as the
// player touches them, by kind: 0 fills the gauge, 1 sends particles,
// 2 and 3 count a combo.
typedef struct {
    int32_t kind;
    VEC3 pos;
    VEC3 velocity;
    bool shown;
    ANM_VM vm;
} PLAYER_DROP;

// What the player reads of its side's buttons this frame: those held, those
// that went down, and how long shoot has been held, up to 8.
typedef struct {
    uint16_t held;
    uint16_t pressed;
    uint16_t shoot_frames;
} PLAYER_INPUT;

// Plays a side: the human reads its buttons, the CPU decides them.
typedef struct {
    // Clears the strategy's state of side as the player registers.
    void (*init)(SIDE_ID side);
    // Starts a round of side. release is the gauge, 100 to 400, that the
    // CPU releases its charge at; the player draws it for every side.
    void (*start)(SIDE_ID side, float release);
    // Restarts the strategy's timers of side after a death.
    void (*reset)(SIDE_ID side);
    // Returns what the player of side reads this frame.
    PLAYER_INPUT (*control)(SIDE_ID side);
} PLAYER_STRATEGY;

extern const PLAYER_STRATEGY g_PlayerHuman;
extern const PLAYER_STRATEGY g_PlayerCpu;

typedef struct {
    ANM_VM vm;
    const PLAYER_CHARACTER *character;
    const PLAYER_STRATEGY *strategy;
    const SHOT_TYPE *shot_type;
    PLAYER_INPUT input; // of this frame

    struct {
        PLAYER_STATE value;
        TIMER timer;
        int32_t lives; // 0 hides the player and stops its movement
        // Shot levels, set by difficulty and raised by the rank.
        int32_t level;
        int32_t base_level;
        // Blocks deaths, and blinks red, for the frames after a charge
        // releases.
        TIMER release_guard;
        int32_t respawn_guard; // 60 frames from each respawn frame
        // Set on the player's last life; the update then sounds the
        // alarm once.
        bool last_life_alert;
    } state;

    VEC3 pos;
    VEC3 history[PLAYER_HISTORY_COUNT]; // the positions moved to, newest first

    // Half sizes of the boxes that enemy bullets test, and the boxes.
    struct {
        VEC3 hitbox_size;
        VEC3 graze_size;
        VEC3 near_size; // Player_TouchesNearBox's
        VEC3 hitbox_min;
        VEC3 hitbox_max;
        VEC3 graze_min;
        VEC3 graze_max;
        VEC3 near_min;
        VEC3 near_max;
    } box;

    struct {
        // 0 still, 1 up, 2 down, 3 left, 4 right, then up left, up right,
        // down left and down right.
        int32_t direction;
        uint8_t focused; // 2 until the first frame of input
        float velocity_x;
        float velocity_y;
        VEC3 delta; // the move of the last frame, at the game speed
        float angle; // of the last move
        // Scale the movement: the characters' for a while, and each frame's,
        // which the update puts back to 1.
        float character_scale_x;
        float character_scale_y;
        float frame_scale_x;
        float frame_scale_y;
    } move;

    // The spell gauge, 1 to 400, and the charge, which rises to it while
    // the charge button is held and releases a boss attack per level.
    struct {
        float gauge;
        float charge;
        bool charging; // fires the charged shot table
        TIMER charge_hold; // frames held; -1 after a release
        TIMER full_frames; // at the gauge; 300 releases the charge
        TIMER charge_shot; // the frame of the charged shot table
        TIMER shot; // the frame of the shot table; -1 when idle
        TIMER shot_cooldown; // between presses of shoot
    } shots;

    struct {
        PLAYER_AREA items[PLAYER_AREA_COUNT + 1];
        // The areas in use in start order, then nullptr; and the free ones,
        // the last taken first.
        PLAYER_AREA *active[PLAYER_AREA_COUNT + 2];
        PLAYER_AREA *free[PLAYER_AREA_COUNT + 2];
        int32_t active_count;
        int32_t free_count;
    } areas;

    struct {
        PLAYER_THREAT items[PLAYER_THREAT_COUNT];
        int32_t count;
    } threats;

    PLAYER_BULLET bullets[PLAYER_BULLET_COUNT];
    PLAYER_OPTION options[PLAYER_OPTION_COUNT];
    PLAYER_COMBO combo;
    PLAYER_DROP drops[PLAYER_DROP_COUNT];
    // The lowest drop not touched, which the CPU goes for: its x, or -1000,
    // and its y halfway to 400.
    float drop_x;
    float drop_y;

    // The positions that homing shots go for, set by the enemies each frame
    // and reset to -999, -999 by the update.
    VEC3 homing_target;
    VEC3 orb_target;
    bool target_set;

    struct {
        EFFECT *focus;
        EFFECT *focus_character;
        EFFECT *clear; // follows the player while a clear circle runs
    } effects;
} PLAYER;

// Says what a test of an enemy bullet touched.
typedef enum {
    PLAYER_CONTACT_NONE = 0,
    PLAYER_CONTACT_BOX = 1,
    PLAYER_CONTACT_CLEARED = 2, // a hit area took it
    PLAYER_CONTACT_GRAZE = 2, // Player_CheckLaserHit's
} PLAYER_CONTACT;

// The look of an enemy bullet that a SEND area sends to the other side.
typedef struct {
    int16_t sprite; // 0 while the bullet has not started
    int16_t color;
    float speed;
    int16_t side;
    uint8_t kind;
} PLAYER_BULLET_LOOK;

// Raised when a threat with a tag kills the player; data is the tag.
#define PLAYER_EVENT_STRUCK "player/struck"

// The players of SIDE_P1 and SIDE_P2.
extern const PLAYER *const g_Players;

// Adds side's update element (priority 0xf + side) and draw elements
// (0xc + side and 0xe + side), played by strategy. Adding loads the
// sprites of side's character into ANM_SLOT_PLAYER(side) and its shot
// type, and resets the player for a round, which draws from the gameplay
// generator.
RESULT Player_Register(SIDE_ID side, const PLAYER_STRATEGY *strategy);

// Removes side's three elements, which frees the sprites and the shot type
// that Player_Register loaded. A side that was never added removes nothing.
void Player_Remove(SIDE_ID side);

// Resets side's player for a new round, waiting below the play area.
void Player_Reset(SIDE_ID side);

// Brings side's player in from below, as the round's dialogue does.
void Player_Enter(SIDE_ID side);

// Ends side's combo, as a round is decided.
void Player_EndCombo(SIDE_ID side);

// Kills side's player. Exposed for the bullets and the enemies.
void Player_Die(SIDE_ID side);

// Sets side's shot level and the level each round starts from, as the
// match does by difficulty.
void Player_SetLevel(SIDE_ID side, int32_t level);

// Raises side's shot level and its base by 1 each, up to 16, as the rank
// does.
void Player_RaiseLevel(SIDE_ID side);

// Raise side's shot level, or the level each round starts from, by 1 up
// to 16, as the boss attacks that side sends do.
void Player_RaiseShotLevel(SIDE_ID side);
void Player_RaiseBaseLevel(SIDE_ID side);

// Sets the state, as the enemies and the spell cards do.
void Player_SetState(SIDE_ID side, PLAYER_STATE state);

// Raise and lower side's spell gauge, within 1 and 400.
void Player_AddGauge(SIDE_ID side, float amount);
void Player_SubGauge(SIDE_ID side, float amount);

// Returns the angle from pos to side's player, or pi / 2 at the player.
float Player_GetAngleTo(SIDE_ID side, VEC3 pos);

// Returns the angle from side's player to pos, or pi / 2 at the player.
float Player_GetAngleFrom(SIDE_ID side, VEC3 pos);

// Test enemy shapes against side's hitbox: a box of half size each way and
// a circle of radius grown by the hitbox.
bool Player_CheckHitBox(SIDE_ID side, VEC3 pos, VEC3 size);
bool Player_CheckHitCircle(SIDE_ID side, VEC3 pos, float radius);

// Tests a size box at pos turned by angle about origin: PLAYER_CONTACT_BOX
// on the hitbox, else, with can_graze, PLAYER_CONTACT_GRAZE within 48.
PLAYER_CONTACT Player_CheckLaserHit(
    SIDE_ID side, VEC3 pos, VEC3 size, VEC3 origin, float angle,
    bool can_graze);

// Returns whether the size box at pos touches the near box while the
// player is alive or invulnerable.
bool Player_TouchesNearBox(SIDE_ID side, VEC3 pos, VEC3 size);

// Returns whether a threat of this frame touches a size box at pos, the
// circles grown by margin, as the CPU tests the spots it may move to. None
// does unless the player is alive and no release guard runs. Leaves the
// hitbox's corners at the box tested.
bool Player_CheckThreatsAt(SIDE_ID side, VEC3 pos, VEC3 size, float margin);

// Tests an enemy bullet at pos against side's clearing areas, in start
// order. A SEND area passes over a bullet with a look whose sprite is set,
// and sends any other with a look to the other side as a particle, which
// fills the gauge and counts a combo. Returns PLAYER_CONTACT_CLEARED or
// PLAYER_CONTACT_NONE.
PLAYER_CONTACT Player_CheckHitAreas(
    SIDE_ID side, VEC3 pos, const PLAYER_BULLET_LOOK *look);

// Player_CheckHitAreas, else BOX when the size box at pos grown by 60 each
// way touches the graze box.
PLAYER_CONTACT Player_CheckGraze(
    SIDE_ID side, VEC3 pos, VEC3 size, const PLAYER_BULLET_LOOK *look);

// Start a hit area on side at pos for frames_left frames after delay.
// Boxes take full sizes.
PLAYER_AREA *Player_AddArea(
    SIDE_ID side, PLAYER_AREA_KIND kind, VEC3 pos, float width, float height,
    int32_t damage, int32_t frames_left, int32_t delay);
PLAYER_AREA *Player_AddAreaCircle(
    SIDE_ID side, PLAYER_AREA_KIND kind, VEC3 pos, float radius, float growth,
    int32_t damage, int32_t frames_left, int32_t delay);

// Returns the damage that side's bullets and damage areas deal to an enemy
// of size at pos. The bullets' share goes to *bullet_damage and the SPELL
// areas' is added to *spell_damage. The bullets that hit turn to their hit
// script.
int32_t Player_CalcDamage(
    SIDE_ID side, VEC3 pos, VEC3 size, int32_t *bullet_damage,
    int32_t *spell_damage);

// Counts a combo hit of side at pos, worth value, which with attack,
// spirit or extra points sends particles to the other side.
void Player_AddCombo(
    SIDE_ID side, VEC3 pos, int32_t attack, int32_t spirit, int32_t extra,
    int32_t value);

// Hand side's player a threat for this frame: a box of size at pos, one
// turned by angle about origin, or a circle of radius. Boxes take full sizes.
// Its update tests them in the order they came, while it is alive and its
// release guard is out, and drops them all. The first that touches the hitbox
// kills the player. Past PLAYER_THREAT_COUNT, threats are ignored.
void Player_AddThreat(SIDE_ID side, VEC3 pos, VEC3 size, void *tag);
void Player_AddThreatTurned(
    SIDE_ID side, VEC3 pos, VEC3 size, VEC3 origin, float angle);
void Player_AddThreatCircle(SIDE_ID side, VEC3 pos, float radius);

// Starts a drop of kind at pos on side.
void Player_AddDrop(SIDE_ID side, int32_t kind, VEC3 pos);

// Counts an enemy that side killed, then a combo hit as Player_AddCombo.
void Player_CountKill(
    SIDE_ID side, VEC3 pos, int32_t attack, int32_t spirit, int32_t extra,
    int32_t value);

// Starts side's combo count again: its hits and kills, and its timer. The
// bonus stays.
void Player_RestartCombo(SIDE_ID side);

// Makes pos the target of side's homing shots when it is nearer the player
// than the target kept, as each enemy that the shots test offers itself.
void Player_OfferTarget(SIDE_ID side, VEC3 pos);

// Makes side's player PLAYER_INVULNERABLE for frames, as an enemy that
// survives its death does.
void Player_SetInvulnerable(SIDE_ID side, int32_t frames);

// Fires shot into bullet: from the player or its option, at the shot's
// angle and speed, with its sound and script. The fire callbacks call it
// and change the bullet after.
void Player_FireShot(SIDE_ID side, PLAYER_BULLET *bullet, const SHOT *shot);

// Fires the shots of side's shot table table that fire on frame.
void Player_FireShots(SIDE_ID side, int32_t frame, int32_t table);

// Scales side's movement by scale both ways until a respawn, a reset or
// another call, as some shots slow the player.
void Player_ScaleMove(SIDE_ID side, float scale);

// Scales side's movement of this frame by scale both ways, on top of the
// calls before; the update puts it back.
void Player_SlowFrame(SIDE_ID side, float scale);

// The focus areas that more than one character has, as is_near callbacks:
// within the focus effect's radius of the player, and within it and its
// spread, an arc about its angle.
bool Player_IsInFocusCircle(SIDE_ID side, VEC3 pos);
bool Player_IsInFocusArc(SIDE_ID side, VEC3 pos);

// Returns the frames left until the CPU of side stops guarding with its
// bombs, which the extra shows on the other side.
int32_t Player_GetCpuCountdown(SIDE_ID side);
