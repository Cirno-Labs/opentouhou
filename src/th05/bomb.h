#pragma once

#include "th05/assets/loaders/sprite_assets.h"
#include "th05/session.h"

#include "core/vfs.h"
#include "pc98/zun/bfnt.h"
#include "pc98/zun/math16.h"

// Runs MAIN's player bomb. Every bomb starts with invincibility and a
// bullet clear, pulls items in, stops the scroll and the background, draws
// the character's portrait and effect over the playfield while the dream
// gauge drains, then fades back in. Reimu and Yuuka first sweep a .BB
// mask over the field; Marisa and Mima go straight to their portraits.
// The damage comes from the shot pool, which reads the bomb's frame.
//
// Keeps the original's quirks: the last star trail of Reimu's bomb drops
// its circles at a word pair past the stars, which Bomb_SetStrayNode
// supplies, and the other trails drop theirs at the next trail's sixth
// node, 32 pixels right of and 32 below where it is drawn; her stars'
// first frame copies each head into the wrong nodes, so trails start
// broken. Mima's bomb seeds a circle before it clears them on its second
// frame, and draws the stale ones of the bomb before; Yuuka's ring starts
// at the angle where the bomb before left it. Reimu's and Yuuka's bombs
// leave the effect circles in color 9 after they end.

// The global pattern that Reimu's stars and Yuuka's heart draw.
#define BOMB_SHAPE_PATTERN 179

// The character's .BB masks and portrait, and a borrowed bank covering
// BOMB_SHAPE_PATTERN whose first image is global pattern first.
typedef struct {
    TRANSITION_MASKS masks;
    SPRITE_BANK picture;
    const BFNT_PATTERN_BANK *patterns;
    uint16_t first;
} BOMB_ASSETS;

// Which background the stage draws under the bomb: the one it had when
// the bomb started, none, or its latest one.
typedef enum {
    BOMB_BACKGROUND_CAPTURED,
    BOMB_BACKGROUND_NONE,
    BOMB_BACKGROUND_CURRENT,
} BOMB_BACKGROUND_MODE;

// What a frame does to the stage's scroll flag.
typedef enum {
    BOMB_SCROLL_KEEP,
    BOMB_SCROLL_STOP,
    BOMB_SCROLL_RESUME,
} BOMB_SCROLL_CHANGE;

// A frame's effects on its caller: the scroll flag, and whether the
// palette changed without being shown.
typedef struct {
    BOMB_SCROLL_CHANGE scroll;
    bool palette_changed;
} BOMB_FRAME_RESULT;

// The bomb's state. frame counts from 0 at the start and is what the shot
// pool's SHOT_BOMB takes.
typedef struct {
    bool active;
    uint8_t frame;
    BOMB_BACKGROUND_MODE background;
} BOMB;

// What a strategy draws from: the frame before its increment, the stage
// frame, the player's playfield position and the word pair past Reimu's
// stars.
typedef struct {
    const BOMB_ASSETS *assets;
    uint8_t frame;
    uint16_t stage_frame;
    MATH16_VECTOR player;
    MATH16_VECTOR stray;
} BOMB_DRAW;

// One character's bomb. Frames below mask_frames draw the .BB mask, two
// frames per cel; the effect runs until fade_frame and stops the scroll
// on stop_frame; the fade lowers the tone by fade_step per frame from 192
// and restores the scroll on scroll_frame; end_frame ends the bomb.
typedef struct {
    const char *mask_path;
    const char *picture_path;
    uint8_t invincibility;
    uint8_t clear_time;
    uint8_t mask_frames;
    uint8_t stop_frame;
    uint8_t fade_frame;
    uint8_t end_frame;
    uint8_t scroll_frame;
    uint8_t fade_step;
    // Clears the effect's state for a fresh MAIN.
    void (*reset)(void);
    // Draws one effect frame; returns whether it set the tone without
    // showing it.
    bool (*draw)(const BOMB_DRAW *draw);
} BOMB_STRATEGY;

// The four characters' bombs.
extern const BOMB_STRATEGY g_BombReimu;
extern const BOMB_STRATEGY g_BombMarisa;
extern const BOMB_STRATEGY g_BombMima;
extern const BOMB_STRATEGY g_BombYuuka;

// The bomb's state, valid between Begin and End.
extern const BOMB *const g_Bomb;

// Loads the character's .BB masks and colors-only portrait. Borrows a
// bank covering BOMB_SHAPE_PATTERN whose first image is global pattern
// first. The allocator keeps all storage, including partial loads.
RESULT Bomb_Load(
    VFS *files, CHARACTER character, const BFNT_PATTERN_BANK *patterns,
    uint16_t first, const ALLOCATOR *allocator, BOMB_ASSETS *out);

// Starts fresh MAIN bomb state with every effect zeroed, borrowing assets
// until End.
void Bomb_Begin(const BOMB_ASSETS *assets, CHARACTER character);
void Bomb_End(void);

// Stops the bomb for stage 0..6. Stage 5 never touches the scroll.
// Retains the frame and every effect's state.
void Bomb_ResetStage(uint8_t stage);

// Sets the word pair that Reimu's last star trail reads past its stars:
// the big explosion's angle offset in X's high byte, and Mai's and Yuki's
// fly-step directions in Y's low and high bytes. Begin clears it.
void Bomb_SetStrayNode(MATH16_VECTOR value);

// Starts an already guarded Player bomb: sets the bullet clear, plays the
// bomb sound and pulls items in. Returns the player's invincibility
// frames. Player owns the guard, bombs, HUD, statistics and performance.
// Requires an inactive bomb.
uint8_t Bomb_Start(void);

// Updates and draws at the original point after stage drawing. Changes
// Video scroll synchronously. Apply the returned scroll before the next
// actor; OR palette_changed into the later palette-show latch. boss_phase
// is the boss's phase, 0 while it fills its HP or without a boss; the
// dream gauge drains twice as fast then. Background is ignored while
// inactive.
BOMB_FRAME_RESULT Bomb_UpdateAndDraw(
    uint16_t stage_frame, uint16_t scroll_line, MATH16_VECTOR player,
    uint8_t boss_phase);
