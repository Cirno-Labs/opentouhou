#pragma once

// Draws into the selected graphics page. Coordinates are physical pixels
// unless an operation explicitly accepts logical battle rows.

#include "th03/assets/loaders/font_assets.h"
#include "th03/assets/loaders/sprite_assets.h"

#include "pc98/zun/bfnt.h"
#include "pc98/zun/math16.h"
#include "pc98/zun/pi.h"

typedef struct {
    int16_t left;
    int16_t top;
    int16_t right;
    int16_t bottom;
} CLIP;

typedef enum {
    DRAW_REPLACE,
    DRAW_OR,
} DRAW_BLEND;

// Replaces one visible stored pixel, clipped to 640x400.
void Draw_Pixel(int32_t x, int32_t y, uint8_t color);
void Draw_BoxFill(
    const CLIP *clip, int16_t left, int16_t top, int16_t right, int16_t bottom,
    uint8_t color);

// Draws inclusive endpoints with the original fixed-point DDA rounding.
void Draw_Line(
    const CLIP *clip, MATH16_VECTOR from, MATH16_VECTOR to, uint8_t color);

// Draws an outline with a physical center and clip, and a horizontal pixel
// radius. Halves each generated vertical offset in 200-line mode.
// Radius zero draws nothing. A clipped lower half excludes the clip's
// bottom row; clipping classification uses the unscaled radius.
void Draw_Circle(
    const CLIP *clip, MATH16_VECTOR center, uint16_t radius, uint8_t color);
void Draw_Triangle(
    const CLIP *clip, const MATH16_VECTOR points[3], uint8_t color);

// Fills a convex polygon, clipped to the visible page, with inclusive edges.
void Draw_Polygon(
    const MATH16_VECTOR *points, uint8_t count, uint8_t color,
    DRAW_BLEND blend);

// Fills alternating physical columns with the same triangle edge rounding.
void Draw_StippledTriangle(
    const CLIP *clip, const MATH16_VECTOR points[3], uint8_t color,
    bool odd_columns);

// Rejects either endpoint above the clip; bottom clipping changes the
// interpolation height while retaining the supplied endpoint X values.
void Draw_Trapezoid(
    const CLIP *clip, int16_t y1, int16_t left1, int16_t right1, int16_t y2,
    int16_t left2, int16_t right2, uint8_t color);

// Truncates X toward zero to a byte boundary, clears the sprite's covered
// pixels, then ORs its color bits into the destination.
void Draw_Sprite(
    const SPRITE_BANK *bank, uint16_t image, int16_t left, int16_t top);

// Replaces all color planes; truncates X as Draw_Sprite does.
void Draw_OpaqueSprite(
    const SPRITE_BANK *bank, uint16_t image, int16_t left, int16_t top);

// Draws as Draw_Sprite does, mirrored horizontally.
void Draw_FlippedSprite(
    const SPRITE_BANK *bank, uint16_t image, int16_t left, int16_t top);

// Floors X to eight pixels and logical battle Y to a physical row.
// Alpha skips inactive groups; altered opaque draws set blue where the
// source mask is clear.
void Draw_Portrait(
    const SPRITE_BANK *bank, int16_t left, int16_t top, bool alpha,
    bool altered, bool flip);

// Clips whole 16-pixel columns horizontally when clip is nonnull, with
// an edge equal to the right bound also dropping a column. Converts
// logical battle Y to physical rows;
// clips source rows to 200 and ignores vertical clip bounds. Overflow at
// the right edge carries into adjacent stored rows. Negative X is clipped.
// Negative monochrome keeps source colors.
// Word mask bits 7..0 cover the left byte, 15..8 the right byte.
void Draw_BattleSprite(
    const SPRITE_VIEW *sprite, const CLIP *clip, int16_t left, int16_t top,
    int16_t monochrome, DRAW_BLEND blend, uint16_t mask);

// Draws a decoded BFNT pattern, with color zero transparent.
void Draw_Pattern(const BFNT *bank, uint16_t image, int16_t left, int16_t top);

// Copies a decoded picture; interlaced reads every second source row.
void Draw_Picture(
    const PI_IMAGE *picture, int16_t left, int16_t top, bool interlaced);

// Draws resolved graphics text. Effects bits 0..3 select color, 4..5
// weight and 6..8 extra spacing. Weight truncates at the 16-bit glyph edge.
void Draw_Text(
    const TEXT_GLYPH *glyphs, size_t count, int16_t left, int16_t top,
    uint16_t effects);

// Draws the compiled four-row pellet at a physical Y, with original
// preshift and signed-word offset clipping.
void Draw_Pellet(int16_t left, int16_t top, uint8_t cel);

// Writes a digit from the score font compiled into MAIN.
void Draw_ScoreDigit(int16_t left, int16_t top, uint8_t digit, uint8_t color);

// Writes five score digits without leading zeroes, optionally followed by
// the implicit units zero. A zero value is blank without the extra zero.
void Draw_Number(
    int16_t left, int16_t top, uint16_t value, uint8_t color, bool extra_zero);
