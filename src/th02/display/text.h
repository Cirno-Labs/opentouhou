#pragma once

// Text RAM: the PC-98's 80x25 text layer over the graphics, the writes that
// fill it, its blink, the console, and the CP932 strings, gaiji glyphs and
// numbers it shows.

#include "core/base/result.h"
#include "core/base/types.h"
#include "core/io/reader.h"
#include "pc98/zun/bfnt.h"

#define TRAM_COLUMNS 80
#define TRAM_ROWS 25
#define TRAM_PLANE_CELLS 4096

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

// Text RAM, hidden tail and full attribute words included.
typedef struct {
    uint16_t codes[TRAM_PLANE_CELLS];
    uint16_t attributes[TRAM_PLANE_CELLS];
} TRAM;

#define TRAM_CONSOLE_DEFAULT_ATTRIBUTE TRAM_WHITE

// The DOS console as the game leaves it in text RAM: its attribute, cursor
// and system line.
typedef struct {
    uint8_t attribute;
    uint8_t cursor_column;
    uint8_t cursor_row;
    bool cursor_visible;
    bool system_line_visible;
} TRAM_CONSOLE;

// The text layer's blink cycle, kept in step with the physical VSync.
typedef struct {
    uint16_t first_cell;
    uint8_t blink_frame;
    bool visible;
} TRAM_DISPLAY;

// Gaiji: the 256 user-defined 16x16 glyphs that the game loads into the
// text RAM font and shows like characters.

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
    GAIJI_ALL          = 0xf0, // The score table's all-clear stage mark.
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

// Returns a row of a character cell, leftmost dot in bit 15.
typedef struct {
    uint16_t (*row)(const void *context, uint16_t code, bool wide, uint8_t y);
    const void *context;
} FONTS_TRAM_LOADER;

typedef struct {
    uint16_t code;
    uint16_t partial_code;
    uint16_t source_end;
    uint16_t single_code;
    uint32_t text_offset;
    bool wide;
} TEXT_CHARACTER;

// Decoded text, owned by its loading allocator.
typedef struct {
    const char *text;
    const TEXT_CHARACTER *characters;
    int32_t count;
    uint16_t source_size;
} TEXT_STRING;

// Fill touches only the visible 80x25 cells.
void Text_InitRam(void);
void Text_Fill(uint16_t code, uint16_t attribute);

// Writes a two-cell gaiji; addresses wrap at 16 bits, and stores outside
// text RAM are dropped.
void Text_PutGaiji(uint16_t x, uint16_t y, uint16_t glyph, uint16_t attribute);

// Writes a gaiji string, the cursor wrapping at 16 bits.
void Text_PutGaijiString(
    uint16_t x, uint16_t y, const uint8_t *glyphs, uint16_t attribute);

// Converts up to 15 characters of 'A' to 'Z', '0' to '9' and ' ' to their
// gaiji IDs; any other character is fatal.
TEXT_GAIJI Text_ToGaiji(const char *text);

// Reads a CP932 field of up to 65535 bytes, all of it even past zero,
// keeping noncanonical selectors.
RESULT Text_ReadString(
    READER *reader, size_t byte_size, const ALLOCATOR *allocator,
    TEXT_STRING *out);

// Writes the first bytes of text, cutting a wide character into its
// partial code.
void Text_PutText(
    uint16_t x, uint16_t y, const TEXT_STRING *text, uint16_t source_bytes,
    uint16_t attribute);

// Writes one character, wide ones by their single code.
void Text_PutCharacter(
    uint16_t x, uint16_t y, const TEXT_CHARACTER *character,
    uint16_t attribute);

// Sets the attributes of ordered visible cells.
void Text_FillAttributes(
    uint16_t x1, uint16_t y1, uint16_t x2, uint16_t y2, uint16_t attribute);

void Text_ConsoleInit(TRAM_CONSOLE *console, uint8_t attribute);

// Clears the visible cells.
void Text_ConsoleClear(TRAM_CONSOLE *console);

// Starts the blink cycle of 128 edges, 32 hidden and 96 visible.
void Text_DisplayInit(TRAM_DISPLAY *display, uint8_t blink_frame);

// Advances the blink on each physical VSync, even while text is hidden.
void Text_DisplayVSync(TRAM_DISPLAY *display);

// Samples the physical display clock.
void Text_DisplayClock(TRAM_DISPLAY *display, uint64_t microseconds);

bool Text_DisplayBlinkVisible(const TRAM_DISPLAY *display);

// Registers all 256 16x16 two-color glyphs of font.
RESULT Text_RegisterGaiji(GAIJI *bank, const BFNT *font);

// Renders text RAM as transparent 0 and digital colors 1..8; as in
// hardware, underlines reach four pixels into the next cell.
void Text_Scanout(
    const GAIJI *bank, const FONTS_TRAM_LOADER *font, uint16_t first_cell,
    bool blink_visible, uint8_t *pixels, size_t stride);

// Draws the last digits of value, up to eight, without leading zeros; the
// last digit shows even when zero if show_zero is set. As in retail,
// negative values pick raw gaiji.
void Text_PutNumber(
    uint16_t left, uint16_t top, uint8_t digits, int32_t value,
    uint8_t attribute, bool show_zero);
