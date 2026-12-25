#pragma once

#include "th04/assets/loaders/font_assets.h"
#include "th04/input.h"
#include "th04/session.h"
#include "th04/wait.h"

#include "core/base/array.h"
#include "core/vfs.h"
#include "pc98/zun/pi.h"

// The text box of a cutscene, in pixels. A row that a word wrap or a long
// line opens starts at the name column.
#define CUT_BOX_LEFT 80
#define CUT_BOX_TOP 320
#define CUT_BOX_RIGHT 560
#define CUT_BOX_BOTTOM 384
#define CUT_NAME_LEFT 144

typedef struct CUTSCENE_DATA CUTSCENE_DATA;

typedef enum {
    CUT_SKIP,
    CUT_TEXT,
    CUT_LINE,
    CUT_BOX,
    CUT_COLOR,
    CUT_WEIGHT,
    CUT_INTERVAL,
    CUT_PAGE,
    CUT_TONE,
    CUT_BLACK_IN,
    CUT_BLACK_OUT,
    CUT_WHITE_IN,
    CUT_WHITE_OUT,
    CUT_MUSIC_FADE,
    CUT_GAIJI,
    CUT_SHAKE,
    CUT_KEY,
    CUT_CLEAR,
    CUT_PICTURE_LOAD,
    CUT_PICTURE_FREE,
    CUT_PICTURE_PALETTE,
    CUT_PICTURE_SHOW,
    CUT_PICTURE_SHOW_PALETTE,
    CUT_QUARTER,
    CUT_QUARTER_MASKED,
    CUT_DELAY,
    CUT_MEASURE,
    CUT_MUSIC_LOAD,
    CUT_MUSIC_STOP,
    CUT_MUSIC_START,
    CUT_EFFECT,
    CUT_STOP,
} CUT_COMMAND_KIND;

typedef struct {
    CUT_COMMAND_KIND kind;
    uint16_t values[2];
    uint16_t offset;
    bool box;
    bool no_key;
    FONTS_TEXT text;
    PI_IMAGE picture;
    char name[37];
} CUT_COMMAND;

typedef ARRAY(CUT_COMMAND) CUT_COMMANDS;

typedef struct {
    CUT_COMMANDS commands;
} CUT_SCRIPT;

struct CUTSCENE_DATA {
    CUT_SCRIPT scripts[CHARACTER_COUNT][SHOT_COUNT][2];
};

typedef struct {
    CUTSCENE_DATA *data;
} CUTSCENE_ASSETS;

// Preloads all eight ending scripts, picture bindings and glyphs. Keeps
// two-byte CP932 interpreter units and twelve-byte resource-name limits.
// The allocator keeps all storage, including partial loads.
RESULT CutsceneAssets_Load(
    VFS *files, const TEXT_FONT *font, const ALLOCATOR *allocator,
    CUTSCENE_ASSETS *out);

// Returns the width of the word that starts at the command first of
// script, in pixels: the glyphs that Glyphs_ExtendWord takes, past color
// changes and delays.
int32_t CutsceneAssets_GetWordWidth(const CUT_SCRIPT *script, int32_t first);

// Returns the cell that the pen moves past for command: the glyph of a
// text command that holds one character, and a 16-pixel cell for gaiji and
// for the two-glyph units of the original scripts.
const TEXT_GLYPH *CutsceneAssets_GetCell(const CUT_COMMAND *command);

// Moves the pen over script from the top of a box, as loading does, and
// marks the commands that open a new box. Called again after commands are
// added or removed, it lets a line that now runs past the box open one.
void CutsceneAssets_LayOut(CUT_SCRIPT *script);
