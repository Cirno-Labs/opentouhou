#pragma once

#include "th05/assets/loaders/font_assets.h"
#include "th05/assets/loaders/sprite_assets.h"

#include "core/base/types.h"
#include "pc98/zun/bfnt.h"
#include "pc98/zun/math16.h"
#include "pc98/zun/pi.h"

// The game's own drawing primitives: pixels and clipped boxes, Pi
// pictures, curve bullet cels, the GRCG tile fills of boss backdrops and
// Mima's bomb, BFNT and packed patterns, CDG sprites and effect text.

typedef struct {
    int16_t left;
    int16_t top;
    int16_t right;
    int16_t bottom;
} CLIP;

// Draws a curve bullet: a top-down 32 by 32 one-bit cel shifted within its
// first byte, so each row covers five bytes. Requires top 0..399. Takes
// unsigned X/8, rolls rows past 400 once and leaves the fifth byte's carry in
// the next row or the hidden tail. Uses the low four color bits.
void Draw_CurveBullet(
    const uint8_t bytes[128], int16_t left, int16_t top, uint8_t color);

// Fills count rows from top across the 384-pixel playfield at X32, in
// whole bytes as the GRCG tile mode stores them. Requires count >= 1 and
// rows within 0..399; does not roll.
void Draw_BackdropRows(int16_t top, uint16_t count, uint8_t color);

// Fills one 48-row band of Mima's bomb from top: X32..207 and X240..415,
// leaving the 32-pixel gap between them. Requires rows within 0..399.
void Draw_Band(int16_t top, uint8_t color);

// Draws packed five-plane bytes through the super kernel: the alpha
// plane clears, then each color plane ORs. Requires image < count. Rolls at
// row 400 when roll is set, requiring top -255..399.
void Draw_PackedPattern(
    const BFNT_PATTERN_BANK *bank, uint16_t image, int16_t left, int16_t top,
    bool roll);

// Paints one packed source plane in a color through the super kernel.
// Requires image < count and plane 0..4. Rolls at row 400 when roll is set,
// requiring top -255..399 without normalizing negative rows.
// Nonrolling draws retain unsigned WORD X/8, WORD row addresses and
// physical plane aliases, including hidden page tails. Plane zero paints
// raw alpha without reading color planes.
// Uses the low four color bits.
void Draw_PackedPatternMask(
    const BFNT_PATTERN_BANK *bank, uint16_t image, int16_t left, int16_t top,
    uint8_t plane, uint8_t color, bool roll);

// Draw_PackedPatternMask in master.lib's erase mode: clears the given
// color planes where the source plane is set and keeps the others.
void Draw_PackedPatternErase(
    const BFNT_PATTERN_BANK *bank, uint16_t image, int16_t left, int16_t top,
    uint8_t plane, uint8_t planes, bool roll);

// Draws packed five-plane bytes at twice their size, each source pixel
// as a 2 by 2 block, as a defeated boss's kill cels do. Requires
// image < count, width 8..2040 in steps of 8 and height 1..255.
void Draw_PackedLargePattern(
    const BFNT_PATTERN_BANK *bank, uint16_t image, int16_t left, int16_t top);

// Draws packed tiny headers: packets of 0x80, a color byte and a one-bit
// extent by extent mask, until a packet lacks the 0x80. Requires image <
// count and extent 8, 16 or 32. Extents 16 and 32 roll once at row 400 when
// the first row starts within extent rows of the bottom; extent 8 never
// rolls, as the staff roll's stars and particles do.
void Draw_PackedTinyPattern(
    const BFNT_PATTERN_BANK *bank, uint16_t image, int16_t left, int16_t top,
    uint8_t extent);

// Returns the color the GRCG holds after Draw_PackedTinyPattern draws the
// image: its last packet's color, or color, the one held before, when its
// first packet lacks the 0x80. Same requirements.
uint8_t Draw_PackedTinyColor(
    const BFNT_PATTERN_BANK *bank, uint16_t image, uint8_t extent,
    uint8_t color);

// Copies indexed Pi pixels with byte-aligned X and rolling physical Y.
void Draw_Picture(const PI_IMAGE *picture, int16_t left, int16_t top);

// Draw_Picture through the dissolve mask cel 0..3 of the picture masks,
// whose rows repeat every four rows from the picture's first; pixels
// outside the mask keep VRAM.
void Draw_MaskedPicture(
    const PI_IMAGE *picture, int16_t left, int16_t top, uint8_t cel);

// Clears the CDG alpha mask, then ORs colors, including those outside alpha.
// Floors unsigned left/8 as SHR does. Requires an alpha/color bank.
void Draw_Sprite(
    const SPRITE_BANK *bank, uint16_t image, int16_t left, int16_t top);

// Replaces all color planes; floors signed left/8 as SAR does.
void Draw_OpaqueSprite(
    const SPRITE_BANK *bank, uint16_t image, int16_t left, int16_t top);

// Draws an alpha-only bank in one color, with signed byte alignment.
void Draw_Mask(
    const SPRITE_BANK *bank, uint16_t image, int16_t left, int16_t top,
    uint8_t color);

// Draws a top-down 32 by 32 one-bit cel, flooring X to bytes. Requires
// top 0..399. Rolls rows at 400 and retains horizontal carry into the
// next row, hidden tail or plane aliases. Uses the low four color bits.
void Draw_DissolveMask(
    const uint8_t bytes[128], int16_t left, int16_t top, uint8_t color);

// Draws loaded glyphs through the WORD effects kernel. ANK starts in AL;
// spacing and address cursors retain their original WORD aliases. The
// original leaves the dots a weight adds left of a byte-aligned ANK glyph 15
// pixels to its right; fix_bold draws them left of the glyph instead. Unlike
// th02's and th03's, it takes color, effect and spacing apart, as th05's
// kernel picks one of eight effects rather than weight bits.
void Draw_Text(
    const TEXT_GLYPH *glyphs, size_t count, int16_t left, int16_t top,
    uint8_t color, uint8_t effect, uint16_t spacing, bool fix_bold);

// Draws count gaiji step pixels apart, as the score list draws names and
// stages. Stops at a count rather than at a zero byte.
void Draw_GaijiString(
    const TEXT_GLYPH *gaiji, int16_t left, int16_t top, int16_t step,
    const uint8_t *glyphs, size_t count, uint8_t color);

// ORs color into a convex polygon using clipped Q16 edge steps and half-pixel
// rounding. Requires 3..10 vertices and a copy of vertex zero at points[count].
// Clips to the visible page and preserves hidden storage. WORD-overflow
// geometry outside the Music Room's coordinate range is unverified.
void Draw_Polygon(const MATH16_VECTOR *points, uint8_t count, uint8_t color);

// Draws a physical pixel or inclusive rectangle, clipped to visible storage.
void Draw_Pixel(int32_t x, int32_t y, uint8_t color);

void Draw_BoxFill(
    const CLIP *clip, int16_t left, int16_t top, int16_t right, int16_t bottom,
    uint8_t color);

// Runs the BFNT super kernel with its WORD cursor, odd-address carry and
// transparent color zero. Defines unowned source bytes as zero.
void Draw_Pattern(const BFNT *bank, uint16_t image, int16_t left, int16_t top);

// Draws nonzero BFNT colors clipped to the visible drawing page.
// Preserves hidden VRAM, the displayed page and the palette.
void Draw_ClippedPattern(
    const BFNT *bank, uint16_t image, int16_t left, int16_t top);

// Draw_ClippedPattern within clip as well, as super_put_rect draws within
// grc_setclip's window.
void Draw_WindowedPattern(
    const CLIP *clip, const BFNT *bank, uint16_t image, int16_t left,
    int16_t top);

// Draws the original midpoint outline, including signed-word coarse
// rejection.
void Draw_Circle(
    const CLIP *clip, MATH16_VECTOR center, uint16_t radius, uint8_t color);

// Draws a clipped line with the original's 16-bit DDA.
void Draw_Line(
    const CLIP *clip, MATH16_VECTOR from, MATH16_VECTOR to, uint8_t color);

// Draws ordered stage-clipped spans, retaining WORD radius arithmetic.
void Draw_CircleFill(MATH16_VECTOR center, uint16_t radius, uint8_t color);

// Draw_CircleFill within clip instead of the stage, as grcg_circlefill
// fills within grc_setclip's window.
void Draw_ClippedCircleFill(
    const CLIP *clip, MATH16_VECTOR center, uint16_t radius, uint8_t color);

// Clips a convex polygon of 1..4 points to the playfield in place, with
// the original's outcodes and WORD intersections, and fills what is left
// with clipped Q16 edge steps and half-pixel rounding; one or two points
// left draw a line. Uses all eight points of the buffer. Returns false,
// drawing nothing, when the polygon misses the playfield.
bool Draw_StagePolygon(MATH16_VECTOR points[8], uint8_t count, uint8_t color);

// Draws one of the twelve compiled point number glyphs with the original's
// pre-shift and vertical rolling. Draws nothing for glyphs past the table.
void Draw_PointDigit(int16_t left, int16_t top, uint8_t glyph, uint8_t color);

// Draws one of the eight compiled spark cels with the original's pre-shift
// and vertical rolling. Uses the low three bits of cel.
void Draw_Spark(int16_t left, int16_t top, uint8_t cel, uint8_t color);

// Draws the compiled pellet's top six rows, or its lower half's shading
// from row three, in one color. Floors X to bytes and rolls at row 400.
void Draw_Pellet(int16_t left, int16_t top, bool bottom, uint8_t color);

// Draws all eight rows of the compiled pellet in one color. Requires top
// 0..399. Floors X to bytes, retains WORD address carry and rolls at row
// 400. Uses the low four color bits.
void Draw_GatherPoint(int16_t left, int16_t top, uint8_t color);
