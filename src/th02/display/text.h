#pragma once

// Text RAM: the PC-98's 80x25 text layer over the graphics, the writes that
// fill it, its blink, the console, and the gaiji glyphs and numbers it
// shows. Cells hold resolved half-cell masks; each write preserves
// neighboring cells.

#include "th02/assets/loaders/fonts.h"

#include "core/base/result.h"
#include "core/base/types.h"
#include "pc98/zun/bfnt.h"

#define TRAM_COLUMNS 80
#define TRAM_ROWS 25

// Text attributes: a color in bits 5..7 (the digital color minus one), and
// flags. A cell shows only with TRAM_VISIBLE, which every color includes.
// clang-format off
#define TRAM_VISIBLE       0x01
#define TRAM_BLINK         0x02
#define TRAM_REVERSE       0x04
#define TRAM_UNDERLINE     0x08
#define TRAM_VERTICAL_LINE 0x10
#define TRAM_BLACK         0x01
#define TRAM_BLUE          0x21
#define TRAM_RED           0x41
#define TRAM_MAGENTA       0x61
#define TRAM_GREEN         0x81
#define TRAM_CYAN          0xa1
#define TRAM_YELLOW        0xc1
#define TRAM_WHITE         0xe1
// clang-format on

typedef struct {
    uint8_t rows[16];
    uint8_t attribute;
} TEXT_CELL;

// Text RAM and the blink cycle kept in step with the physical VSync.
typedef struct {
    TEXT_CELL cells[TRAM_ROWS][TRAM_COLUMNS];
    uint8_t blink_frame;
    bool visible;
} TEXT_DISPLAY;

extern const TEXT_DISPLAY *const g_Text;

#define TRAM_CONSOLE_DEFAULT_ATTRIBUTE TRAM_WHITE

// Gaiji: the 256 user-defined 16x16 glyphs that the game loads into the
// text RAM font and shows like the font's own glyphs.

// The glyphs that the game draws by ID, named by where it uses them; runs
// of glyphs give their first, and the comment says how many follow.
// clang-format off
typedef enum {
    GAIJI_LIFE         = 0x02, // A life in the HUD tally.
    GAIJI_BOMB         = 0x03, // A bomb in the HUD tally.
    GAIJI_POWER_BAR    = 0x30, // 16: a power segment n/16 full, 0x3f whole.
    GAIJI_MAX          = 0x40, // 5: MAX, for full power.
    GAIJI_DIGIT_0      = 0xa0, // 10: the digits 0 to 9.
    GAIJI_LETTER_A     = 0xaa, // 26: the letters A to Z, N before M.
    GAIJI_SCORE_LABEL  = 0xc4, // 3: the HUD's score label.
    GAIJI_POWER_LABEL  = 0xc7, // 2: the HUD's power label.
    GAIJI_LIVES_LABEL  = 0xc9, // 2: the HUD's lives label.
    GAIJI_BOMBS_LABEL  = 0xcc, // 2: the HUD's bombs label.
    GAIJI_HI_LABEL     = 0xce, // The HUD's high-score prefix.
    GAIJI_BLANK        = 0xcf, // An empty cell.
    GAIJI_WIPE_CLOSE   = 0xcf, // 9: the cels of the closing playfield wipe.
    GAIJI_NOTE         = 0xd8, // The music title's note.
    GAIJI_QUESTION     = 0xdd, // The continue prompt's question mark.
    GAIJI_ALL          = 0xf0, // The high score list's all-clear stage mark.
    GAIJI_WIPE_OPEN    = 0xf1, // 9: the cels of the opening playfield wipe.
} GAIJI_ID;

// clang-format on

// Gaiji masks by ID, bit 15 leftmost.
typedef struct GAIJI {
    uint16_t rows[256][16];
} GAIJI;

// Gaiji IDs, zero-terminated and padded with zeros.
typedef struct {
    uint8_t glyphs[16];
} TEXT_GAIJI;

// Clears text RAM, restarts the blink and shows the layer.
void Text_InitRam(void);
void Text_SetVisible(bool visible);

// Fills the visible layer with blank masks and attribute.
void Text_Clear(uint8_t attribute);

// Writes a two-cell gaiji from the current bank. Cells run on across rows
// and stores past the visible layer are dropped.
void Text_PutGaiji(uint16_t x, uint16_t y, uint16_t glyph, uint16_t attribute);

// Writes a gaiji string from the current bank.
void Text_PutGaijiString(
    uint16_t x, uint16_t y, const uint8_t *glyphs, uint16_t attribute);

// Converts up to 15 bytes of 'A' to 'Z', '0' to '9' and ' ' to their
// gaiji IDs; any other byte is fatal.
TEXT_GAIJI Text_ToGaiji(const char *text);

// Writes the glyphs of the first source_bytes bytes of text, a wide glyph
// cut short by its lead byte's cells.
void Text_PutText(
    uint16_t x, uint16_t y, const FONTS_TRAM_TEXT *text, uint16_t source_bytes,
    uint16_t attribute);

// Writes one or two half-cells from a resolved 8x16 or 16x16 glyph.
void Text_PutGlyph(
    uint16_t column, uint16_t row, const TEXT_GLYPH *glyph, uint16_t attribute);

// Sets the attributes of ordered visible cells.
void Text_FillAttributes(
    uint16_t left, uint16_t top, uint16_t right, uint16_t bottom,
    uint16_t attribute);

// Sets the DOS console's attribute and homes its cursor.
void Text_InitConsole(uint8_t attribute);

// Clears the visible cells with the console's attribute and homes its
// cursor.
void Text_ClearConsole(void);

// Sets the gaiji bank that later gaiji writes take their masks from.
void Text_SetGaiji(const GAIJI *gaiji);

// Advances the 128-edge blink cycle, 32 hidden and 96 visible, on each
// physical VSync, even while text is hidden.
void Text_AdvanceBlink(void);

// Sets the blink from the physical display clock.
void Text_SampleClock(uint64_t microseconds);

// Registers all 256 16x16 two-color glyphs of font.
RESULT Text_RegisterGaiji(GAIJI *bank, const BFNT *font);

// Reads transparent zero or digital colors 1..8, independent of the DAC;
// as in hardware, underlines reach four pixels into the next cell.
void Text_Scanout(uint8_t *pixels, size_t stride);

// Draws the last digits of value, up to eight, without leading zeros; the
// last digit shows even when zero if show_zero is set. As in retail,
// negative values pick raw gaiji.
void Text_PutNumber(
    uint16_t left, uint16_t top, uint8_t digits, int32_t value,
    uint8_t attribute, bool show_zero);

// The gaiji bank that gaiji writes take their masks from.
extern const GAIJI *const g_TextGaiji;
