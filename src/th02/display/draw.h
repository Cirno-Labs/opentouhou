#pragma once

// Drawing into the graphics pages: the clip rectangle, shapes and circles
// in one color, sprites and glyphs. Each function's doc says how it clips.

#include "th02/display/patterns.h"
#include "th02/display/video.h"

#include "core/base/result.h"
#include "core/base/types.h"
#include "pc98/zun/math16.h"

extern const CLIP *const g_DrawClip;

typedef struct TEXT_GLYPH TEXT_GLYPH;

typedef enum {
    DRAW_REPLACE,
    DRAW_OR,
} DRAW_BLEND;

// Resets g_DrawClip to the full screen.
void Draw_ClipReset(void);

// Sets g_DrawClip to the stage playfield bounds (32,0)..(416,399).
void Draw_ClipSetPlayfield(void);

// Sets g_DrawClip to the side panel, (416,0)..(639,399).
void Draw_ClipSetSidePanel(void);

// Sets g_DrawClip to the boss summon circle's area, (32,16)..(416,320).
void Draw_ClipSetSummonArea(void);

// Sets g_DrawClip to the score view's table box, (128,96)..(512,304).
void Draw_ClipSetScoreTable(void);

// Fills an inclusive box, clipped in signed-word coordinates that wrap.
void Draw_BoxFill(
    const CLIP *clip, int16_t left, int16_t top, int16_t right, int16_t bottom,
    uint8_t color);

// Draws a clipped vertical line.
void Draw_VLine(
    const CLIP *clip, int16_t x, int16_t top, int16_t bottom, uint8_t color);

// Draws a clipped line; the clip intersections must fit a signed word.
void Draw_Line(
    const CLIP *clip, MATH16_VECTOR from, MATH16_VECTOR to, uint8_t color);

// Fills a box with corners of radius up to half its size; corners wrap
// their signed-word counter, as in retail.
void Draw_RoundBoxFill(
    const CLIP *clip, int16_t left, int16_t top, int16_t right, int16_t bottom,
    uint16_t radius, uint8_t color);

// Fills a clipped polygon, bottom row included. DRAW_OR sets the color's
// planes and keeps the others. Unlike th03's, it takes a clip, as all of
// th02's clipped primitives do.
void Draw_Polygon(
    const CLIP *clip, const MATH16_VECTOR *points, uint8_t count, uint8_t color,
    DRAW_BLEND blend);

// Draws a square of size 0..5, ignoring clipping and row-400 wrap.
void Draw_Square(int16_t left, int16_t top, uint8_t size, uint8_t color);

// Draws a circle; as in retail, lower points on the bottom row drop out
// when it crosses a clip edge.
void Draw_Circle(
    const CLIP *clip, MATH16_VECTOR center, uint16_t radius, uint8_t color);

// Fills a circle; radius zero writes one clipped byte mask.
void Draw_CircleFill(
    const CLIP *clip, MATH16_VECTOR center, uint16_t radius, uint8_t color);

// Draws a sprite without clipping, X unsigned and wrapping within the
// planes. Unlike th03's and th04's, the sprite draws take a PATTERN, the
// format that th02's sprites load into.
void Draw_Sprite(const PATTERN *pattern, int16_t left, int16_t top);

// Draws a sprite with rows wrapping at 400, negative Y included.
void Draw_SpriteRoll(const PATTERN *pattern, int16_t left, int16_t top);

// Draws a sprite clipped to the clip bounds.
void Draw_SpriteRect(const PATTERN *pattern, int16_t left, int16_t top);

// Draws a tiny sprite with rows wrapping at 400, each record in its own
// color.
void Draw_SpriteRollTiny(const PATTERN *pattern, int16_t left, int16_t top);

// ORs color into the pixels that source plane 0..4 covers.
void Draw_SpritePlane(
    const PATTERN *pattern, int16_t left, int16_t top, uint8_t source_plane,
    uint8_t color);
void Draw_SpriteRollPlane(
    const PATTERN *pattern, int16_t left, int16_t top, uint8_t source_plane,
    uint8_t color);

// Draws a sprite scaled and clipped to the clip bounds, ignoring coverage
// and color zero; nonpositive scales reverse the box.
void Draw_SpriteZoom(
    const PATTERN *pattern, int16_t left, int16_t top, int16_t scale);

// Draws a sprite opaquely for the ending, the B and R planes aliasing into
// R and G.
void Draw_SpriteOpaque(const PATTERN *pattern, int16_t left, int16_t top);

// Writes color to the pixels of mask at a VRAM byte offset of the drawing
// page, wrapped to 15 bits.
void Draw_MaskByte(uint32_t offset, uint8_t mask, uint8_t color);

// Draws a gaiji at unsigned X; carry selects the next glyph, and ID 255
// draws 128.
void Draw_Gaiji(
    const TEXT_GLYPH *gaiji, int16_t left, int16_t top, uint8_t glyph,
    uint8_t color, bool carry);

// Draws glyphs up to ID zero, step pixels apart; negative steps shift
// logically, as in retail.
void Draw_GaijiString(
    const TEXT_GLYPH *gaiji, int16_t left, int16_t top, int16_t step,
    const uint8_t *glyphs, uint8_t color);

// Draws a label of any length, as Text_NextLabelGlyph resolves it, step
// pixels apart as Draw_GaijiString does.
void Draw_Label(
    const TEXT_GLYPH *gaiji, int16_t left, int16_t top, int16_t step,
    const char *text, uint8_t color);

// Draws text with effects bits 0..3 color, 4..5 weight, 6..8 spacing,
// without vertical clipping.
void Draw_Text(
    const TEXT_GLYPH *glyphs, size_t count, int16_t left, int16_t top,
    uint16_t effects);
