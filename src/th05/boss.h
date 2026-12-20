#pragma once

#include "th05/assets/loaders/sprite_assets.h"
#include "th05/curve_bullets.h"
#include "th05/session.h"
#include "th05/shot_pool.h"
#include "th05/transition.h"

#include "core/vfs.h"
#include "pc98/zun/bfnt.h"
#include "pc98/zun/math16.h"

// Runs MAIN's stage bosses: their entrance, phases and HP, the shot and
// player hit tests, the explosions, the defeat with its bullet zap and
// departure, the backdrops and the fire waves, one strategy per fight.

// The background that the boss draws while it runs and while the player
// bombs: the stage tiles or one fight's backdrop.
typedef enum {
    BOSS_BACKGROUND_TILES_ALL,
    BOSS_BACKGROUND_SARA,
    BOSS_BACKGROUND_LOUISE,
    BOSS_BACKGROUND_ALICE,
    BOSS_BACKGROUND_MAI_YUKI,
    BOSS_BACKGROUND_YUMEKO,
    BOSS_BACKGROUND_SHINKI,
    BOSS_BACKGROUND_EX_ALICE,
} BOSS_BACKGROUND;

// How a boss pattern draws: as it is, flashing white, doubled, or rolling
// past row 400 to the top of the screen.
typedef enum {
    BOSS_PATTERN_NORMAL,
    BOSS_PATTERN_WHITE,
    BOSS_PATTERN_LARGE,
    BOSS_PATTERN_ROLL,
} BOSS_PATTERN;

// What the gameplay loop redraws of the stage tiles after the background.
typedef enum {
    BOSS_TILES_NONE,
    BOSS_TILES_INVALIDATE,
    BOSS_TILES_ALL,
} BOSS_TILES;

// The shapes of the small explosion; the big one is always a circle. A
// third small explosion overwrites the second, as in the original.
typedef enum {
    BOSS_EXPLOSION_NONE = -1,
    BOSS_EXPLOSION_CIRCLE,
    BOSS_EXPLOSION_NW_SE,
    BOSS_EXPLOSION_SW_NE,
    BOSS_EXPLOSION_HORIZONTAL,
    BOSS_EXPLOSION_VERTICAL,
} BOSS_EXPLOSION;

// The phases that every fight shares: the HP bar fills, the backdrop
// fades in, and after the last attack the boss explodes small, then big,
// then departs.
enum {
    BOSS_PHASE_HP_FILL = 0,
    BOSS_PHASE_ENTRANCE = 1,
    BOSS_PHASE_EXPLODE_SMALL = 253,
    BOSS_PHASE_EXPLODE_BIG = 254,
    BOSS_PHASE_DEPART = 255,
};

// The original's 24-byte boss. phase_state counts the patterns of a
// phase, and in the last one says whether the boss fell to shots.
typedef struct {
    MATH16_VECTOR current;
    MATH16_VECTOR previous;
    MATH16_VECTOR velocity;
    int16_t hp;
    uint8_t sprite;
    uint8_t phase;
    int16_t phase_frame;
    // A frame's damage keeps only its low byte, as in the original.
    uint8_t damage;
    uint8_t mode;
    uint8_t angle;
    uint8_t phase_state;
    int16_t end_hp;
} BOSS_STATE;

// One of the original's 26-byte custom entities; the fights that use
// them add their views to the union.
typedef struct {
    uint8_t bytes[26];
} BOSS_CUSTOM;

// Sara's state: the pattern that runs, the fly delay of phase 2 or the
// pattern length of phase 3, the previous pattern, the angles and speed of
// the patterns, and the corridor's laser turn interval, ball count and
// spread angle.
typedef struct {
    uint8_t pattern;
    uint8_t wait;
    uint8_t previous_pattern;
    uint8_t stack_angle;
    uint8_t ring_speed;
    uint8_t clockwise;
    uint8_t counterclockwise;
    uint8_t laser_interval;
    uint8_t ball_count;
    uint8_t spread_angle;
} BOSS_SARA;

// Louise's state: the speed of her next blue spreads or turning rings,
// whether turning rings come next, and the turn of the blue spreads and
// sweeping lasers, against which the red stacks turn.
typedef struct {
    uint8_t charge_speed;
    bool rings_next;
    bool clockwise;
} BOSS_LOUISE;

// One of Alice's two puppets: flag 0 is absent, 1 active, and from 2 on
// it counts the frames of its explosion. The angle and radius place it on
// its entrance spiral, and the radius later sizes its beam charge circle.
// It flies from current to target, then runs its pattern, whose frame
// pattern_frame counts.
typedef struct {
    uint8_t flag;
    uint8_t angle;
    MATH16_VECTOR current;
    MATH16_VECTOR target;
    uint16_t pattern_frame;
    int16_t radius;
    int16_t sprite;
    int16_t hp;
    int16_t damage;
    uint8_t pattern;
} BOSS_PUPPET;

// Alice's state: her puppets, the pattern that runs and the wave that it
// comes from, the beam's frame, burst window, phase and first sprite, and
// the angle of her paired stacks and rotating rings.
typedef struct {
    BOSS_PUPPET puppets[2];
    uint16_t beam_frame;
    uint16_t burst_window;
    uint8_t pattern;
    uint8_t wave;
    uint8_t beam_phase;
    uint8_t beam_sprite;
    uint8_t charge_angle;
} BOSS_ALICE;

// One of Mai's or Yuki's snowballs: flag 0 is free, 1 flying and 2
// decaying. The sprite is the first of four animation cels; snowballs from
// global pattern 212 take damage, the others only sound. A nonzero revenge
// fires back when broken, damaged is nonzero once hit. Laid out as the
// original's 26-byte custom slot, so a ball reads the bytes that a curve
// bullet head left in its slot.
typedef struct {
    uint8_t flag;
    uint8_t angle;
    MATH16_VECTOR current;
    MATH16_VECTOR previous;
    MATH16_VECTOR velocity;
    uint16_t age;
    uint16_t revenge;
    int16_t sprite;
    int16_t hp;
    uint16_t damaged;
    uint8_t speed;
    uint8_t unused_end;
} BOSS_BALL;

// What the next snowball starts with, laid out as a custom slot: its
// sprite is the curve bullet template's color and its speed that
// template's speed. Yuki never sets revenge or HP.
typedef struct {
    uint8_t unused_flag;
    uint8_t angle;
    MATH16_VECTOR origin;
    uint8_t unused_motion[10];
    uint16_t revenge;
    int16_t sprite;
    int16_t hp;
    uint16_t unused_damaged;
    uint8_t speed;
    uint8_t unused_end;
} BOSS_BALL_TEMPLATE;

// The boss's custom slots that snowballs use: slot 0 holds the template,
// slots 1..63 the balls.
typedef struct {
    BOSS_BALL_TEMPLATE template;
    BOSS_BALL balls[63];
} BOSS_BALL_SLOTS;

// The survivor of Stage 4's pair, whose dialogue and song title gameplay
// runs in the middle of the fight.
typedef enum {
    BOSS_SURVIVOR_NONE,
    BOSS_SURVIVOR_MAI,
    BOSS_SURVIVOR_YUKI,
} BOSS_SURVIVOR;

// What the boss draws after the player: nothing, curve bullets or
// snowballs.
typedef enum {
    BOSS_CUSTOM_NONE,
    BOSS_CUSTOM_CURVE_BULLETS,
    BOSS_CUSTOM_BALLS,
} BOSS_CUSTOM_KIND;

// Mai's and Yuki's state: their patterns in the pair fight and the
// survivor's solo pattern, the survivor, whether her dialogue holds the
// handover frame, the custom bullets that are drawn, and the pair flight's next
// vertical direction for each, 0 any, 1 up and 2 down. The angles and steps
// belong to the patterns that name them; the lasers are those of Mai's solo
// laser cycle, which turn by laser_speed sixteenths per frame.
typedef struct {
    uint8_t mai_pattern;
    uint8_t yuki_pattern;
    uint8_t solo_pattern;
    BOSS_SURVIVOR survivor;
    bool talking;
    BOSS_CUSTOM_KIND custom;
    uint8_t mai_direction;
    uint8_t yuki_direction;
    uint8_t mai_angle;
    int8_t mai_step;
    uint8_t yuki_angle;
    int8_t yuki_step;
    uint8_t snow_angle;
    int8_t snow_step;
    uint8_t bounce_angle;
    uint8_t laser_patterns;
    uint8_t laser_pattern;
    int8_t laser_direction;
    uint8_t laser_count;
    int16_t laser_speed;
    int16_t laser_fraction;
} BOSS_MAI_YUKI;

// One of Yumeko's swords: flag 0 is free, 1 flying and 2 decaying. It
// spins for twirl frames before it flies, then shows its direction's
// sprite; decay_frame counts the frames of the decay cels. Laid out as the
// original's 26-byte custom slot.
typedef struct {
    uint8_t flag;
    uint8_t angle;
    MATH16_VECTOR current;
    MATH16_VECTOR previous;
    MATH16_VECTOR velocity;
    uint16_t twirl;
    uint16_t unused_16;
    int16_t sprite;
    int16_t decay_frame;
    int16_t unused_22;
    uint8_t speed;
    uint8_t unused_end;
} BOSS_SWORD;

// What the next sword starts with, laid out as a custom slot.
typedef struct {
    uint8_t unused_flag;
    uint8_t angle;
    MATH16_VECTOR origin;
    uint8_t unused_motion[8];
    uint16_t twirl;
    uint8_t unused_middle[8];
    uint8_t speed;
    uint8_t unused_end;
} BOSS_SWORD_TEMPLATE;

// The boss's custom slots that swords use: slot 0 holds the template,
// slots 1..63 the swords.
typedef struct {
    BOSS_SWORD_TEMPLATE template;
    BOSS_SWORD swords[63];
} BOSS_SWORD_SLOTS;

// Yumeko's state, kept in the original's shared boss bytes 0, 1 and 12 to
// 15, which her patterns reuse: the pattern that runs, whether swords
// draw, the sword and laser intervals and the volley window of her
// stationary patterns, the round that counts their speed-up or the sweep's
// steps, and two angles: the paired volleys' aims, the spreads' circle
// angles, the fan's mirroring, the sweep's side and spacing, and the final
// ring's angle and count.
typedef struct {
    uint8_t pattern;
    bool swords_drawn;
    uint8_t sword_interval;
    uint8_t laser_interval;
    uint8_t volley_frames;
    uint8_t round;
    uint8_t angle_b;
    uint8_t angle_a;
} BOSS_YUMEKO;

// One of Shinki's 32 by 32 orbs: flag 0 is free, 1 a shrinking cloud of
// cloud_radius, 2 flying and 3 decaying, which decay_frame counts. age
// counts up and is never reset. Laid out as the original's 26-byte custom
// slot, which curve bullets share: a curve bullet head reads as a cloud.
typedef struct {
    uint8_t flag;
    uint8_t unused_1;
    MATH16_VECTOR current;
    MATH16_VECTOR previous;
    MATH16_VECTOR velocity;
    uint16_t age;
    int16_t cloud_radius;
    int16_t sprite;
    int16_t decay_frame;
    uint8_t unused_22[4];
} BOSS_ORB;

// What the next orb starts with, laid out as a custom slot: its sprite is
// the curve bullet template's color and its speed that template's speed.
typedef struct {
    uint8_t unused_flag;
    uint8_t angle;
    MATH16_VECTOR origin;
    uint8_t unused_motion[12];
    int16_t sprite;
    uint8_t unused_middle[4];
    uint8_t speed;
    uint8_t unused_end;
} BOSS_ORB_TEMPLATE;

// The boss's custom slots that orbs use: slot 0 holds the template, slots
// 1..63 the orbs.
typedef struct {
    BOSS_ORB_TEMPLATE template;
    BOSS_ORB orbs[63];
} BOSS_ORB_SLOTS;

// A 16 by 16 particle of a boss background, inactive at X -999 pixels. It
// flies from origin, returns there when it leaves the playfield, and shows
// sprite, or a cel that its age picks when sprite is 0.
typedef struct {
    MATH16_VECTOR position;
    MATH16_VECTOR origin;
    MATH16_VECTOR velocity;
    int16_t age;
    uint8_t angle;
    uint8_t sprite;
} BOSS_PARTICLE;

// A line of a boss background and the 19 positions it had before, newest
// first; a line spans radius on both sides of its center at angle. The
// whole set moves vertically by velocity_y.
typedef struct {
    MATH16_VECTOR centers[20];
    int16_t velocity_y;
    int16_t radii[20];
    uint8_t angles[20];
} BOSS_LINE_SET;

// Shinki's state: the pattern that runs, the wave of her first two phases,
// which the Devil reuses as its lasers' turning flag, whether orbs draw and
// the float's direction. The interval, ring turn, wing tone and wing frame
// belong to the patterns that name them; the spreads and lasers to the
// Devil, which grows its lasers when laser_delay reaches 64; the red and
// pellet angles to the final rings. The frame is the stage frame of the
// last update. The rest belongs to her background: its particles, its two
// line sets and how often they zoomed out, its line frame and whether its
// lines, rising particles and smoke have started.
typedef struct {
    uint8_t pattern;
    uint8_t wave;
    bool orbs_drawn;
    bool float_up;
    uint8_t interval;
    uint8_t ring_turn;
    uint8_t wing_tone;
    uint8_t wing_frame;
    uint8_t spread_outer;
    uint8_t spread_inner;
    bool spreads_back;
    bool spreads_full;
    uint8_t laser_outer;
    uint8_t laser_inner;
    bool lasers_back;
    int16_t laser_delay;
    uint8_t red_angle;
    uint8_t pellet_angle;
    int16_t particle_count;
    uint8_t zoom_outs;
    bool lines_started;
    bool particles_rising;
    bool smoke_started;
    uint16_t line_frame;
    BOSS_PARTICLE particles[64];
    BOSS_LINE_SET line_sets[2];
} BOSS_SHINKI;

// Alice's Extra state: the pattern that runs, the wave 0..3 of her four
// regular and charge pairs, the final fan's palette step, the turn and step
// that the fire wave fans and the spiral share, and the byte that her
// patterns share as a turn direction or an angle, which carries over from
// one pattern to the next. The fixed laser fan's next slot, the spiral's
// X, the fire wave fans' aim origin and the first pattern of the overlay
// drawn over her. The hexagram's lines and turn: 0 before its first frame,
// 1 clockwise and 2 counterclockwise.
typedef struct {
    uint8_t pattern;
    uint8_t wave;
    uint8_t palette_step;
    bool turning_back;
    uint8_t step;
    uint8_t shared;
    int16_t laser_slot;
    int16_t spiral_x;
    MATH16_VECTOR aim_origin;
    uint8_t overlay;
    uint8_t hexagram_turn;
    BOSS_LINE_SET hexagram;
} BOSS_EX_ALICE;

// One fight's state. The sprites are those that random flights show
// going left, going right and standing; a random flight that starts right
// of the middle picks only four angles, as in the original. Alice's Extra
// fight counts down bomb_invincibility, which bombs reload to 39.
typedef struct {
    BOSS_STATE state;
    BOSS_STATE partner;
    uint8_t extra[16];
    MATH16_VECTOR hit_radius;
    bool timed_out;
    union {
        BOSS_CUSTOM customs[64];
        CURVE_BULLET_SLOTS curve_bullets;
        BOSS_BALL_SLOTS balls;
        BOSS_SWORD_SLOTS swords;
        BOSS_ORB_SLOTS orbs;
    };
    uint8_t sprite_left;
    uint8_t sprite_right;
    uint8_t sprite_stay;
    BOSS_SARA sara;
    BOSS_LOUISE louise;
    BOSS_ALICE alice;
    BOSS_MAI_YUKI mai_yuki;
    BOSS_YUMEKO yumeko;
    BOSS_SHINKI shinki;
    BOSS_EX_ALICE ex_alice;
    uint8_t bomb_invincibility;
} BOSS_FIGHT;

// One stage's boss files: the BMT sprites that follow the stage's own at
// global pattern 180, the BB1.. sprites that the dialogue loads at 180 once
// it clears the stage's, the backdrop CDG, Stage 6's second backdrop and the
// entrance masks.
typedef struct {
    BFNT_PATTERN_BANK intro;
    BFNT_PATTERN_BANK sprites[4];
    uint8_t sprite_banks;
    SPRITE_BANK backdrop;
    SPRITE_BANK alternate_backdrop;
    TRANSITION_MASKS masks;
    STAGE stage;
} BOSS_ASSETS;

// What a boss frame reads: the player, the bomb or nullptr, the stage
// frame, the rank and the page that the frame draws to, which only the
// Extra midboss reads.
typedef struct {
    MATH16_VECTOR player;
    const SHOT_BOMB *bomb;
    uint16_t frame;
    uint8_t rank;
    uint8_t page;
} BOSS_INPUT;

// What a boss frame asks of gameplay: the departure's operations, a
// palette change, the defeat, the end of bombing after the kill cels, the
// player's invincibility frames, zero for none, and the survivor whose
// dialogue, _DM08.TX2 for Mai and _DM09.TX2 for Yuki, and song title,
// Judas Kiss for Mai and Crimson Dead!! for Yuki, interrupt the frame:
// the next Boss_Update finishes it.
typedef struct {
    TRANSITION_STEP departure;
    bool palette_changed;
    bool defeated;
    bool disable_bombs;
    uint8_t invincibility;
    BOSS_SURVIVOR survivor;
} BOSS_UPDATE;

// The runner's state that gameplay and the dialogue read: the bombing
// background, and Stage 4's survivor once the pair hands over.
typedef struct {
    BOSS_BACKGROUND bombing_background;
    BOSS_SURVIVOR survivor;
} BOSS;

// One fight: its stage start, its frame, its background and foreground,
// the fill around its backdrop and its custom bullets, or nullptr for none,
// which get the GRCG color that the player's draw left, or -1.
typedef struct {
    void (*start_stage)(BOSS_FIGHT *fight, uint8_t rank);
    RESULT (*update)(
        BOSS_FIGHT *fight, const BOSS_INPUT *input, MATH16_VECTOR *homing,
        bool *player_hit, uint8_t *slowdown, BOSS_UPDATE *out);
    RESULT (*draw_background)(
        BOSS_FIGHT *fight, const BFNT_PATTERN_IMAGE patterns[256],
        uint16_t frame, BOSS_TILES *tiles);
    RESULT (*draw_foreground)(
        BOSS_FIGHT *fight, const BFNT_PATTERN_IMAGE patterns[256],
        uint16_t frame, bool *palette_changed);
    void (*fill_backdrop)(uint8_t color);
    RESULT (*draw_custom)(
        BOSS_FIGHT *fight, const BFNT_PATTERN_IMAGE patterns[256],
        int16_t color);
} BOSS_OPPONENT;

// Sara, the Stage 1 boss.
extern const BOSS_OPPONENT g_BossSara;

// Louise, the Stage 2 boss.
extern const BOSS_OPPONENT g_BossLouise;

// Alice, the Stage 3 boss.
extern const BOSS_OPPONENT g_BossAlice;

// Mai and Yuki, the Stage 4 pair; Yuki is the partner.
extern const BOSS_OPPONENT g_BossMaiYuki;

// Yumeko, the Stage 5 boss; the partner is the gate of her entrance.
extern const BOSS_OPPONENT g_BossYumeko;

// Shinki, the Stage 6 boss.
extern const BOSS_OPPONENT g_BossShinki;

// Alice, the Extra boss.
extern const BOSS_OPPONENT g_BossExAlice;

// The runner's state, valid between Begin and End.
extern const BOSS *const g_Boss;

// Loads a stage's boss files: STnn.BMT, STnnBK.CDG and STnn.BB for
// Stages 1..5, both backdrops and the masks for Stage 6, and for Extra
// ST06.BMT with Stage 4's masks, as the original does. Also loads the
// dialogue's STnn.BB1.. in its order, with the tiny packets that the fights
// convert at their start: Stage 4's snowballs in BB3, global patterns
// 212..227, Stage 5's swords in BB2, global patterns 193..228, and Stage
// 6's orbs in BB4, global patterns 200..207. The
// allocator keeps all storage, including partial loads.
RESULT Boss_Load(
    VFS *files, STAGE stage, const ALLOCATOR *allocator, BOSS_ASSETS *out);

// Starts fresh MAIN state, and clears it all.
void Boss_Begin(void);
void Boss_End(void);

// Stops the fight and returns to the HP fill phase: clears mode,
// phase_state, phase_frame, velocity, damage and the small explosions and
// sets timed_out. Retains positions, HP, sprites and the fight's state.
void Boss_Reset(void);

// Picks the stage's fight after Reset and starts it at rank 0..3, or 4 for
// Extra, borrowing assets until replacement or End.
void Boss_StartStage(const BOSS_ASSETS *assets, uint8_t rank);

// Lets the fight update and draw after the pre-boss dialogue; returns its
// background without changing the bombing one.
BOSS_BACKGROUND Boss_Activate(void);

// Returns the fight's phase and the frame within it, also before it is
// active.
uint8_t Boss_GetPhase(void);
int16_t Boss_GetPhaseFrame(void);

// Returns nonnegative active HP, summing the living Stage 4 pair before
// the survivor takes over, or zero before activation. Requires Begin..End.
int32_t Boss_GetHp(void);

// Runs one frame of the fight, or finishes a suspended departure frame.
// Preserves incoming homing, hit and slowdown except where the fight
// writes them. Errors permit only End. The player touches the boss within
// 16 pixels of its center on both axes, testing Y first.
RESULT Boss_Update(
    const BOSS_INPUT *input, MATH16_VECTOR *homing, bool *player_hit,
    uint8_t *slowdown, BOSS_UPDATE *out);

// Resumes after the dialogue or the next-stage wait returns.
void Boss_ResumeDeparture(void);

// Draws a background of the frame; TILES_ALL only asks for every tile.
RESULT Boss_DrawBackground(
    BOSS_BACKGROUND background, const BFNT_PATTERN_IMAGE patterns[256],
    uint16_t frame, BOSS_TILES *tiles, bool *palette_changed);

// Draws the active fight, its explosions and their palette tone.
RESULT Boss_DrawForeground(
    const BFNT_PATTERN_IMAGE patterns[256], uint16_t frame,
    bool *palette_changed);

// Draws the fight's custom bullets after the player and before the
// lasers; color is the GRCG color that Player_Draw returned.
RESULT Boss_DrawCustomBullets(
    const BFNT_PATTERN_IMAGE patterns[256], int16_t color);

// Hits the boss with the shots and the bomb, playing effect 4 on damage,
// and the player if it touches the boss. Reports the HP at or below the
// phase's end.
bool Boss_Hit(BOSS_FIGHT *fight, const BOSS_INPUT *input, bool *player_hit);

// Hit without damage, playing effect 10 when a shot hits.
void Boss_HitInvincible(
    BOSS_FIGHT *fight, const BOSS_INPUT *input, bool *player_hit);

// Starts a small explosion at the boss, overwriting the second one when
// both run.
void Boss_AddSmallExplosion(const BOSS_FIGHT *fight, BOSS_EXPLOSION kind);

// Starts the big explosion at the boss.
void Boss_AddBigExplosion(const BOSS_FIGHT *fight);

// Adds units times 1000 points with a point number for each unit, and
// clears timed_out.
void Boss_AddBonus(BOSS_FIGHT *fight, uint16_t units);

// Drops five power items around the boss below full power, and five point
// items at full power.
void Boss_DropItems(const BOSS_FIGHT *fight);

// Ends a phase with a small explosion, clearing bullets and dropping
// items unless it timed out, and starts the next with HP down to end_hp.
void Boss_NextPhase(BOSS_FIGHT *fight, BOSS_EXPLOSION kind, int16_t end_hp);

// Runs the defeat phases: the two small explosions, the big one with the
// zap and the bonus of bonus_units when the boss fell to shots, the
// player's invincibility, the kill cels with the shake, then the
// departure.
void Boss_UpdateDefeat(
    BOSS_FIGHT *fight, const BOSS_INPUT *input, uint16_t bonus_units,
    MATH16_VECTOR *homing, uint8_t *slowdown, BOSS_UPDATE *out);

// Flies one frame of a random 28-frame flight that started frame frames
// ago, picking its angle on frame 0; negative frames wait. Reports the
// flight's end.
bool Boss_FlyRandom(BOSS_FIGHT *fight, int16_t frame);

// Keeps random flights inside left..right and top..bottom, in Q12.4;
// StartStage restores X 32..352 and Y 24..128.
void Boss_SetFlightBounds(
    int16_t left, int16_t top, int16_t right, int16_t bottom);

// Flies a sixteenth of the way to target; reports arriving.
bool Boss_FlyTowards(BOSS_FIGHT *fight, MATH16_VECTOR target);

// Selects the background that bombs draw; Reset and Activate keep it.
void Boss_SetBombingBackground(BOSS_BACKGROUND background);

// Draws the backdrop at left, top and the fight's fill around it.
void Boss_DrawBackdrop(int16_t left, int16_t top, uint8_t color);

// Draws Stage 6's second backdrop at left, top, without a fill.
void Boss_DrawSecondBackdrop(int16_t left, int16_t top);

// Draws cel 0..15 of the entrance masks in color.
RESULT Boss_DrawEntranceMask(uint8_t cel, uint8_t color);

// Draws the background of a fight whose backdrop fades in through the
// entrance masks, two frames per cel, between the stage tiles.
RESULT Boss_DrawTransitionBackground(
    const BOSS_FIGHT *fight, int16_t left, int16_t top, uint8_t color,
    BOSS_TILES *tiles);

// Draws the background of a fight whose entrance shows the stage tiles for
// eight cels and the backdrop for eight more, four frames per cel, under the
// entrance masks painted in mask_color.
RESULT Boss_DrawOpaqueBackground(
    const BOSS_FIGHT *fight, int16_t left, int16_t top, uint8_t color,
    uint8_t mask_color, BOSS_TILES *tiles);

// Draws a global pattern of the boss.
RESULT Boss_DrawPattern(
    const BFNT_PATTERN_IMAGE patterns[256], uint16_t pattern, int16_t left,
    int16_t top, BOSS_PATTERN kind);

// Draws and advances the explosions, setting the big one's palette tone.
RESULT Boss_DrawExplosions(
    const BFNT_PATTERN_IMAGE patterns[256], bool *palette_changed);

// Starts a fire wave down one side of the playfield with an amplitude in
// pixels; does nothing while both run.
void Boss_AddFirewave(int16_t amplitude, bool right);

// Moves the fire waves down 4 pixels and hits the player inside one.
void Boss_UpdateFirewaves(MATH16_VECTOR player, bool *player_hit);

// Draws the fire waves' bands and their edge sprites. The original fills
// the bands in whatever color the GRCG holds: the first in color, each
// later one in the last packet color of the edge drawn before it.
RESULT Boss_DrawFirewaves(
    const BFNT_PATTERN_IMAGE patterns[256], uint8_t color);
