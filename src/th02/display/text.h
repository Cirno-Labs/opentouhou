#pragma once

// Text RAM: the PC-98's 80x25 text layer over the graphics, with blink, console
// and gaiji. Each write preserves neighboring cells.

#include "th02/assets/loaders/font_assets.h"

#include "core/base/result.h"
#include "core/base/types.h"

#define TEXT_COLUMNS 80
#define TEXT_ROWS 25

// Text attributes: a color in bits 5..7 (the digital color minus one), and
// flags. A cell shows only with TEXT_VISIBLE, which every color includes.
// clang-format off
#define TEXT_VISIBLE       0x01
#define TEXT_BLINK         0x02
#define TEXT_REVERSE       0x04
#define TEXT_UNDERLINE     0x08
#define TEXT_VERTICAL_LINE 0x10
#define TEXT_BLACK         0x01
#define TEXT_BLUE          0x21
#define TEXT_RED           0x41
#define TEXT_MAGENTA       0x61
#define TEXT_GREEN         0x81
#define TEXT_CYAN          0xa1
#define TEXT_YELLOW        0xc1
#define TEXT_WHITE         0xe1
// clang-format on

typedef struct {
    uint8_t rows[16];
    uint8_t attribute;
} TEXT_CELL;

// Text RAM and the blink cycle kept in step with the physical VSync.
typedef struct {
    TEXT_CELL cells[TEXT_ROWS][TEXT_COLUMNS];
    uint8_t blink_frame;
    bool visible;
} TEXT_DISPLAY;

extern const TEXT_DISPLAY *const g_Text;

#define TEXT_CONSOLE_DEFAULT_ATTRIBUTE TEXT_WHITE

// Gaiji: the 256 user-defined 16x16 glyphs loaded into the text RAM font.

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

// Resolves a code point from the full font; returns false if it lacks it too.
typedef bool (*TEXT_FALLBACK)(uint32_t code_point, TEXT_GLYPH *glyph);

// Clears text RAM, restarts the blink and shows the layer.
void Text_InitRam(void);
void Text_ShutdownRam(void);
void Text_SetVisible(bool visible);

// Fills the visible layer with blank masks and attribute.
void Text_Clear(uint16_t attribute);

// Writes a two-cell gaiji; cells run across rows and drop past the layer.
void Text_PutGaiji(
    uint16_t column, uint16_t row, uint8_t glyph, uint16_t attribute);

// Writes gaiji from the current bank up to a zero byte, two cells each.
void Text_PutGaijiText(
    uint16_t column, uint16_t row, const uint8_t *glyphs, uint16_t attribute);

// Sets the fallback for labels; without one, non-gaiji characters draw blank.
void Text_SetFallback(TEXT_FALLBACK fallback);

// Decodes a label's next UTF-8 character into its glyph: digits, A-Z and space
// from gaiji, others from the fallback. Returns the bytes read, zero at the
// end.
size_t Text_NextLabelGlyph(
    const char *text, const TEXT_GLYPH gaiji[256], TEXT_GLYPH *glyph);

// Returns the cells that Text_PutLabel covers with text, two a character.
uint16_t Text_MeasureLabel(const char *text);

// Whether every character of text has a gaiji glyph, so a label draws it
// without the fallback.
bool Text_IsGaijiLabel(const char *text);

// Writes a label, two cells a character; returns the column after it.
uint16_t Text_PutLabel(
    uint16_t column, uint16_t row, const char *text, uint16_t attribute);

// Writes the glyphs of text's first source_bytes bytes; a wide glyph cut short
// shows its lead byte's cells.
void Text_PutText(
    uint16_t column, uint16_t row, const FONTS_TRAM_TEXT *text,
    uint16_t source_bytes, uint16_t attribute);

// Writes one or two half-cells from a resolved 8x16 or 16x16 glyph.
void Text_PutGlyph(
    uint16_t column, uint16_t row, const TEXT_GLYPH *glyph, uint16_t attribute);

// Sets the attributes of ordered visible cells.
void Text_FillAttributes(
    uint16_t left, uint16_t top, uint16_t right, uint16_t bottom,
    uint16_t attribute);

// Sets the DOS console's attribute and homes its cursor.
void Text_InitConsole(uint8_t attribute);

// Clears the visible cells with the console's attribute; homes the cursor.
void Text_ClearConsole(void);

// Sets the gaiji bank that later gaiji writes take their masks from.
void Text_SetGaiji(const TEXT_GLYPH gaiji[256]);

// Advances the blink cycle (32 hidden, 96 visible edges) every physical VSync.
void Text_AdvanceBlink(void);

// Sets the blink from the physical display clock.
void Text_SampleClock(uint64_t microseconds);

// Reads transparent zero or digital colors 1..8, independent of the DAC;
// as in hardware, underlines reach four pixels into the next cell.
void Text_Scanout(uint8_t *pixels, size_t stride);

// Draws the last up to eight digits of value without leading zeros; show_zero
// shows a zero last digit. Negative values pick raw gaiji.
void Text_PutNumber(
    uint16_t column, uint16_t row, uint8_t digits, int32_t value,
    uint8_t attribute, bool show_zero);

// The gaiji bank that gaiji writes take their masks from.
extern const TEXT_GLYPH *const g_TextGaiji;
