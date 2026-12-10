#pragma once

#include "th04/assets/loaders/font_assets.h"
#include "th04/assets/loaders/sprite_assets.h"

#include "pc98/zun/bfnt.h"
#include "pc98/zun/math16.h"
#include "pc98/zun/pi.h"

typedef struct {
    int16_t left;
    int16_t top;
    int16_t right;
    int16_t bottom;
} CLIP;

// Draws a physical pixel or inclusive rectangle, clipped to visible storage.
void Draw_Pixel(int32_t x, int32_t y, uint8_t color);
void Draw_BoxFill(
    const CLIP *clip, int16_t left, int16_t top, int16_t right, int16_t bottom,
    uint8_t color);

// Sorts signed endpoints, then clips with WORD origin subtraction and
// signed differences to the inclusive playfield X32..415 and Y16..383.
void Draw_StageBoxFill(
    int16_t left, int16_t top, int16_t right, int16_t bottom, uint8_t color);
void Draw_StageVerticalLine(
    int16_t x, int16_t top, int16_t bottom, uint8_t color);

// Fills inclusive rounded bounds with WORD midpoint and clip arithmetic.
// Sorts endpoints and clamps radius to both half extents. Requires a
// nonempty clip contained in the visible 640 by 400 screen.
void Draw_RoundBoxFill(
    const CLIP *clip, int16_t left, int16_t top, int16_t right, int16_t bottom,
    uint16_t radius, uint8_t color);

// ORs color into a convex polygon using clipped Q16 edge steps and half-pixel
// rounding. Requires 3..10 vertices and a copy of vertex zero at points[count].
// Clips to the visible page and preserves hidden storage. WORD-overflow
// geometry outside the Music Room's coordinate range is unverified. Unlike
// th02's and th03's, it takes no blend, as th04's routine only ORs.
void Draw_Polygon(const MATH16_VECTOR *points, uint8_t count, uint8_t color);
void Draw_Line(
    const CLIP *clip, MATH16_VECTOR from, MATH16_VECTOR to, uint8_t color);

// Draws the original midpoint outline, including signed-word coarse rejection.
void Draw_Circle(
    const CLIP *clip, MATH16_VECTOR center, uint16_t radius, uint8_t color);

// Draws ordered stage-clipped spans, retaining WORD radius arithmetic.
// Unlike th02's, it takes no clip, as th04's routine clips to the stage.
void Draw_CircleFill(MATH16_VECTOR center, uint16_t radius, uint8_t color);
void Draw_StageLine(int16_t left, int16_t right, int16_t y, uint8_t color);
void Draw_StagePoint(MATH16_VECTOR point, uint8_t color);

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

// Paints one shifted color plane as a GRCG mask, retaining hidden-tail writes.
void Draw_SpritePlane(
    const SPRITE_BANK *bank, uint16_t image, int16_t left, int16_t top,
    uint8_t source_plane, uint8_t color);

// ORs a source plane into one destination plane, preserving the other three.
// Floors X to bytes and rolls the destination within 400 physical rows.
// Unlike th02's, both plane draws take a SPRITE_BANK image, and this one a
// destination plane rather than a color.
void Draw_SpriteRollPlane(
    const SPRITE_BANK *bank, uint16_t image, int16_t left, int16_t top,
    uint8_t source_plane, uint8_t destination_plane);

// Runs the BFNT super kernel with its WORD cursor, odd-address carry and
// transparent color zero. Defines unowned source bytes as zero.
void Draw_Pattern(const BFNT *bank, uint16_t image, int16_t left, int16_t top);

// Draws nonzero BFNT colors clipped to the visible drawing page.
// Preserves hidden VRAM, the displayed page and the palette.
void Draw_ClippedPattern(
    const BFNT *bank, uint16_t image, int16_t left, int16_t top);

// Interprets unconverted planar BFNT bytes as raw tiny headers and 16- or
// 32-pixel masks. Stops at an absent header or incomplete mask. Rolls rows.
// Bounds each packet to its declared height, including extreme WORD cursors
// whose native prefix loop would read beyond the owned packet.
void Draw_TinyPattern(
    const BFNT *bank, uint16_t image, int16_t left, int16_t top,
    uint8_t extent);

// Draws packed five-plane bytes, including any converted packet prefix.
// Requires image < count. Rolls at row 400 when roll is set, requiring
// top -255..399. Negative rows retain their WORD addresses and plane aliases;
// only bottom overflow rolls. Retains source cursors and address carry.
void Draw_PackedPattern(
    const BFNT_PATTERN_BANK *bank, uint16_t image, int16_t left, int16_t top,
    bool roll);

// Draws packed tiny headers with the same packet bounds as Draw_TinyPattern.
// Requires image < count and extent 16 or 32.
void Draw_PackedTinyPattern(
    const BFNT_PATTERN_BANK *bank, uint16_t image, int16_t left, int16_t top,
    uint8_t extent);

// Doubles packed planes in both axes without clipping or vertical rolling.
// Requires image<count, width 8..2040/multiple 8 and height 1..255. Uses
// unsigned X/8 and WORD destination/source cursors, including source wrap
// across five planes. Retains raw colors outside alpha and hidden writes.
void Draw_PackedLargePattern(
    const BFNT_PATTERN_BANK *bank, uint16_t image, int16_t left, int16_t top);

// Scales raw color planes through inclusive stage-clipped stamps, ignoring
// alpha and skipping color zero. Requires image<count, nonnull bytes,
// width 8..2040/multiple8 and height 1..255. Retains WORD source cursors,
// positions and zoom-1 endpoints; zero zoom stamps reversed bounds.
// Defines unowned source bytes as zero.
void Draw_PackedZoomPattern(
    const BFNT_PATTERN_BANK *bank, uint16_t image, int16_t left, int16_t top,
    uint16_t zoom);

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

// ORs a packed source plane into selected destination planes through the
// super kernel. Requires image < count, source_plane 0..4 and a four-bit
// destination mask. Rolls only bottom overflow when roll is set, requiring
// top -255..399; negative rows retain WORD addresses and plane aliases.
void Draw_OrPackedPatternMask(
    const BFNT_PATTERN_BANK *bank, uint16_t image, int16_t left, int16_t top,
    uint8_t source_plane, uint8_t destination_mask, bool roll);

// Draws raw packed planes with a sine displacement on each row. Requires
// image < count, width 16..2032 in multiples of 16 and height 1..96.
// Retains signed X alignment and WORD cursors without clipping or rolling.
// Alternates amplitude when the original length's high byte is nonzero.
// Reports division by zero before writing pixels when length is zero.
RESULT Draw_PackedWave(
    const BFNT_PATTERN_BANK *bank, uint16_t image, int16_t left, int16_t top,
    int16_t length, int8_t amplitude, uint16_t phase);

// Copies indexed Pi pixels with byte-aligned X and rolling physical Y.
// WORD mask bits 7..0 select the left byte, 15..8 the right byte. Unlike
// th03's, it takes a mask rather than an interlace flag, as th04's routine
// masks bytes instead of skipping rows.
void Draw_Picture(
    const PI_IMAGE *picture, int16_t left, int16_t top, uint16_t mask);
void Draw_Quarter(
    const PI_IMAGE *picture, uint16_t quarter, int16_t left, int16_t top,
    uint16_t mask);

// Draws loaded glyphs through the WORD effects kernel. ANK starts in AL;
// spacing and address cursors retain their original WORD aliases. The
// original leaves the dots a weight adds left of a byte-aligned ANK glyph 15
// pixels to its right; fix_bold draws them left of the glyph instead. Unlike
// th02's and th03's, it takes color, effect and spacing apart, as th04's
// kernel picks one of eight effects rather than weight bits.
void Draw_Text(
    const TEXT_GLYPH *glyphs, size_t count, int16_t left, int16_t top,
    uint8_t color, uint8_t effect, uint16_t spacing, bool fix_bold);

// Draws count gaiji step pixels apart. Unlike th02's, it stops at a count
// rather than at a zero byte, as th04 draws single glyphs and fixed-length
// names with it.
void Draw_GaijiString(
    const TEXT_GLYPH *gaiji, int16_t left, int16_t top, int16_t step,
    const uint8_t *glyphs, size_t count, uint8_t color);

// Draws compiled masks with original pre-shift and vertical rolling.
void Draw_PointDigit(int16_t left, int16_t top, uint8_t glyph, uint8_t color);
void Draw_Spark(int16_t left, int16_t top, uint8_t cel, uint8_t color);

// Draws the compiled pellet mask as Draw_Spark does. Unlike th03's, it takes
// a color and a mask half rather than a cel, as th04's pellets share one
// mask in any color.
void Draw_Pellet(int16_t left, int16_t top, bool bottom, uint8_t color);

// Draws all eight rows of the compiled pellet mask in one color. Requires
// top 0..399. Floors X to bytes with SAR arithmetic, retains WORD address
// carry and rolls at row 400. Uses the low four color bits.
void Draw_GatherPoint(int16_t left, int16_t top, uint8_t color);
