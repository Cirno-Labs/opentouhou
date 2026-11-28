#pragma once

// Drawing into the graphics pages: the charger, the clip rectangle, shapes
// and circles through it, sprites and glyphs written directly. Each draw
// leaves the charger as the original leaves it; each function's doc says
// how it clips.

#include "th02/display/patterns.h"

#include "core/base/result.h"
#include "core/base/types.h"
#include "pc98/zun/math16.h"

// The graphics charger (GRCG): one write paints a color to all four planes
// at once, as tiles or as a read-modify-write of the masked bits.
typedef struct GRCG {
    uint8_t mode;
    uint8_t tiles[4];
} GRCG;

extern const GRCG *const g_Grcg;

// The clip rectangle that drawing stays inside, in inclusive screen
// pixels. Most draws clip only vertically or not at all, as in the
// original; each function's doc says which.
typedef struct CLIP {
    int16_t left;
    int16_t top;
    int16_t right;
    int16_t bottom;
} CLIP;

extern const CLIP *const g_Clip;

typedef struct GAIJI GAIJI;

typedef struct {
    const uint16_t *rows;
    bool wide;
} DRAW_TEXT_GLYPH;

void Draw_ChargerInit(void);
void Draw_ChargerSetColor(uint8_t color);

// Loads one plane's tile byte from VRAM for the next charged draw.
void Draw_ChargerLoadTile(uint8_t plane, uint8_t byte);

// Sets every plane's tile byte to the same value.
void Draw_ChargerSetTiles(uint8_t tile);

// Enables writes only to the selected B/R/G/I planes.
void Draw_ChargerSetPlanes(uint8_t planes);

// Disables charging, keeping the tile bytes.
void Draw_ChargerOff(void);

// Writes one byte through the charger: tile mode stores the tiles, RMW
// mode only the masked bits; with charging off, the blue plane gets mask.
void Draw_ChargerWriteByte(uint16_t offset, uint8_t mask);
void Draw_ChargerWriteWord(uint16_t offset, uint16_t mask);

// Initializes inclusive screen bounds (0,0)..(639,399).
void Draw_ClipInit(CLIP *clip);

// Sets the bounds to a rectangle within the screen; failure on Y still
// sets X, as in retail.
RESULT Draw_ClipSet(
    CLIP *clip, int16_t left, int16_t top, int16_t right, int16_t bottom);

// Resets g_Clip to the full screen.
void Draw_ClipReset(void);

// Sets g_Clip to the stage playfield bounds (32,0)..(416,399).
void Draw_ClipSetPlayfield(void);

// Sets g_Clip to the side panel, (416,0)..(639,399).
void Draw_ClipSetSidePanel(void);

// Sets g_Clip to the boss summon circle's area, (32,16)..(416,320).
void Draw_ClipSetSummonArea(void);

// Sets g_Clip to the score view's table box, (128,96)..(512,304).
void Draw_ClipSetScoreTable(void);

// Fills an inclusive box, clipped in signed-word coordinates that wrap.
void Draw_BoxFill(
    const CLIP *clip, int16_t left, int16_t top, int16_t right, int16_t bottom);

// Draws a horizontal line; unlike Draw_BoxFill, X orders after the clip
// origin.
void Draw_HLine(const CLIP *clip, int16_t left, int16_t right, int16_t y);

// Draws a clipped vertical line.
void Draw_VLine(const CLIP *clip, int16_t x, int16_t top, int16_t bottom);

// Draws a clipped line; the clip intersections must fit a signed word.
void Draw_Line(
    const CLIP *clip, int16_t left, int16_t top, int16_t right, int16_t bottom);

// Fills a box with corners of radius up to half its size; corners wrap
// their signed-word counter, as in retail.
void Draw_RoundBoxFill(
    const CLIP *clip, int16_t left, int16_t top, int16_t right, int16_t bottom,
    uint16_t radius);

// Fills a clipped polygon, bottom row included; with charging disabled,
// its edges replace whole blue-plane words.
void Draw_PolygonFill(
    const CLIP *clip, const MATH16_VECTOR *vertices, int32_t count);

// Draws a square dot of size 0..5, ignoring clipping and row-400 wrap.
void Draw_Dot(int16_t left, int16_t top, uint8_t size);

// Draws a circle; as in retail, lower points on the bottom row drop out
// when it crosses a clip edge.
void Draw_Circle(int16_t x, int16_t y, uint16_t radius);

// Fills a circle; radius zero writes one clipped byte mask.
void Draw_CircleFill(int16_t x, int16_t y, uint16_t radius);

// Draws a sprite without clipping, X unsigned and wrapping within the
// planes, then leaves the charger off with all tiles set.
void Draw_Sprite(const PATTERN *pattern, int16_t left, int16_t top);

// Draws a sprite with rows wrapping at 400, negative Y included, then
// leaves the charger off with all tiles set.
void Draw_SpriteRoll(const PATTERN *pattern, int16_t left, int16_t top);

// Draws a sprite clipped to the clip bounds; when it drew, leaves the
// charger off with all tiles set.
void Draw_SpriteRect(const PATTERN *pattern, int16_t left, int16_t top);

// Draws a tiny sprite with rows wrapping at 400, replaying the color
// switches of its records on the charger.
void Draw_SpriteRollTiny(const PATTERN *pattern, int16_t left, int16_t top);

// Draws source plane 0..4 as coverage; mode's low bits disable planes and
// its high byte is their tile, which the charger keeps afterwards.
void Draw_SpritePlane(
    const PATTERN *pattern, int16_t left, int16_t top, uint8_t source_plane,
    uint16_t mode);
void Draw_SpriteRollPlane(
    const PATTERN *pattern, int16_t left, int16_t top, uint8_t source_plane,
    uint16_t mode);

// Draws a sprite scaled and clipped to the clip bounds, ignoring coverage
// and color zero; nonpositive scales reverse the box.
void Draw_SpriteZoom(
    const PATTERN *pattern, int16_t left, int16_t top, int16_t scale);

// Draws a sprite opaquely for the ending, the B and R planes aliasing into
// R and G; requires charging off.
void Draw_SpriteOpaque(const PATTERN *pattern, int16_t left, int16_t top);

// Writes color to the pixels of mask at a VRAM byte offset of the drawing
// page, bypassing the charger.
void Draw_MaskByte(uint32_t offset, uint8_t mask, uint8_t color);

// Draws a gaiji at unsigned X; carry selects the next glyph, and ID 255
// draws 128.
void Draw_Gaiji(
    const GAIJI *bank, int16_t left, int16_t top, uint8_t glyph, uint8_t color,
    bool carry);

// Draws glyphs up to ID zero, step pixels apart; negative steps shift
// logically, as in retail.
void Draw_GaijiString(
    const GAIJI *bank, int16_t left, int16_t top, int16_t step,
    const uint8_t *glyphs, uint8_t color);

// Draws text with col_and_fx bits 0..3 color, 4..5 weight, 6..8 spacing,
// without vertical clipping.
void Draw_Text(
    const DRAW_TEXT_GLYPH *glyphs, int32_t count, int16_t left, int16_t top,
    uint16_t col_and_fx);
