#pragma once

// Runs all nine Bomb controllers and their shared animation state, which
// survives round retries until the active controller expires.

#include "th03/assets/loaders/sprite_assets.h"
#include "th03/audio.h"
#include "th03/display/draw.h"

#include "core/gfx/types.h"
#include "pc98/zun/pi.h"

typedef struct {
    const PI_IMAGE *normal;
    const PI_IMAGE *extra;
    const SPRITE_BANK *portrait;
} BOMB_IMAGES;

// What one player's Bomb draws with: the field and screen clips, the
// field's left edge, the foreground shift, the frame and whether the
// portrait shows.
typedef struct {
    const BOMB_IMAGES *images;
    CLIP field;
    CLIP screen;
    int16_t left;
    int16_t shift;
    uint8_t player;
    uint8_t frame;
    bool portrait;
} BOMB_DRAW;

// One character's Bomb. Every hook but prepare is optional. init clears
// the character's state for a new battle; draw_under draws below the
// portrait and returns its left edge. The flash fills the field while
// the frame is below flash_end; the portrait shows from portrait_start up
// to portrait_end.
typedef struct {
    AUDIO_EFFECT sound;
    uint8_t flash_end;
    uint8_t portrait_start;
    uint8_t portrait_end;
    void (*init)(void);
    void (*start)(uint8_t player);
    void (*update)(uint8_t player, uint8_t frame);
    void (*prepare)(uint8_t player, uint8_t frame, int16_t shifts[2]);
    int16_t (*draw_under)(const BOMB_DRAW *draw);
    void (*draw_over)(const BOMB_DRAW *draw);
} BOMB_STRATEGY;

extern const BOMB_STRATEGY g_BombReimu;
extern const BOMB_STRATEGY g_BombMima;
extern const BOMB_STRATEGY g_BombMarisa;
extern const BOMB_STRATEGY g_BombEllen;
extern const BOMB_STRATEGY g_BombKotohime;
extern const BOMB_STRATEGY g_BombKana;
extern const BOMB_STRATEGY g_BombRikako;
extern const BOMB_STRATEGY g_BombChiyuri;
extern const BOMB_STRATEGY g_BombYumemi;

// Resets all bomb state for a new battle; character IDs are zero-based.
void Bomb_Init(const uint8_t characters[2]);

bool Bomb_IsActive(uint8_t player);

// Requests initialization on the next Update, retaining the previous frame
// for any intervening draw. Player applies stock, protection and Hyper.
void Bomb_Activate(uint8_t player);

// Advances one player's controller. The loaded enemy palette supplies the
// original field color restored at frame 180.
void Bomb_Update(uint8_t player, const GFX_COLOR palette[16]);

// Runs the palette, shake, sound and RNG changes of drawn frames, then
// draws.
// Kotohime uses a deterministic fade instead of an uninitialized color.
void Bomb_Draw(
    uint8_t player, const BOMB_IMAGES *images, int16_t foreground_shift[2]);

// Sets the player's field color.
void Bomb_Color(uint8_t player, int16_t red, int16_t green, int16_t blue);

// Sets the player's field color to a gray of value.
void Bomb_Gray(uint8_t player, int16_t value);

// Returns the screen column of field x in the player's field.
int16_t Bomb_ScreenX(uint8_t player, int16_t x, int16_t shift);

// Adds an explosion at x, y in the player's field.
void Bomb_Effect(uint8_t player, int16_t x, int16_t y, int16_t shift);

// Draws the width x height sprite at x, y of a 320-wide sheet at left,
// top, clipped to clip.
void Bomb_Sprite(
    const PI_IMAGE *picture, uint16_t x, uint16_t y, uint16_t width,
    uint16_t height, int16_t left, int16_t top, const CLIP *clip);

// Shakes the player's field by 4 pixels, alternating every 2 frames.
void Bomb_Shake(uint8_t player, uint8_t frame, int16_t shifts[2]);

// Stops the shake and fades the field color out by frame.
void Bomb_Fade(uint8_t player, uint8_t frame, int16_t shifts[2]);
