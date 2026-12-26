#include "thcrap/game.h"
#include "thcrap/msg09.h"

#include "core/base/utils.h"

// The opcodes of th10's dialogue files (st*.msg) and ending files (e*.msg)
// that thcrap's msg10 and end10 formats name.
#define M_MSG_END 0
#define M_MSG_FOCUS_PLAYER 7
#define M_MSG_FOCUS_BOSS 8
#define M_MSG_WAIT 10
#define M_MSG_TEXT 16
#define M_ENDING_TEXT 3
#define M_ENDING_WAIT 5
#define M_ENDING_WAIT_PAGE 6
#define M_ENDING_TEXT_COLOR 9

// Holds the strings of the retail executable that patches replace: the
// address of each, or the stringdefs.js key that stands for it.
static const THCRAP_STRING m_Strings[] = {
    { 0x46ecf4, nullptr, "MUSIC_ROOM_LOCKED" },
    { 0x46edf8, nullptr, "MUSIC_ROOM_UNHEARD_1" },
    { 0x46edc0, nullptr, "MUSIC_ROOM_UNHEARD_2" },
    { 0x46ed94, nullptr, "MUSIC_ROOM_UNHEARD_3" },
    { 0x46ed5c, nullptr, "MUSIC_ROOM_UNHEARD_4" },
    { 0x46ed24, nullptr, "MUSIC_ROOM_UNHEARD_5" },
    { 0x46eef8, nullptr, "RESULT_SPELL" },
    { 0x46eebc, nullptr, "RESULT_SPELL_UNKNOWN" },
};

// Names the ANM files that patches may replace: "st0" starts the stage
// logos.
static const char *const m_InterfaceAnms[] = {
    "front.anm", "text.anm", "title", "ascii.anm", "sig.anm", "st0",
};

// Holds the engine config that nmlgc/base_tsa's executable patches imply.
static const char m_BaseTsaConfig[] = //
    "{"
    "  gui_layout: {"
    "    enemy_lines_left: true,"
    "  },"
    "  scores_layout: {"
    "    spell_rows_left: true,"
    "  },"
    "}";

// Returns whether opcode ends a script.
static bool M_IsFinalOp(const uint8_t opcode)
{
    return opcode == M_MSG_END;
}

// Returns whether opcode holds a dialogue line.
static bool M_IsDialogueLineOp(const uint8_t opcode)
{
    return opcode == M_MSG_TEXT;
}

// Returns whether opcode ends a box of dialogue lines: a change of
// speaker or a wait.
static bool M_IsDialogueEndOp(const uint8_t opcode)
{
    return opcode == M_MSG_FOCUS_PLAYER || opcode == M_MSG_FOCUS_BOSS
        || opcode == M_MSG_WAIT;
}

// Returns whether opcode holds an ending line.
static bool M_IsEndingLineOp(const uint8_t opcode)
{
    return opcode == M_ENDING_TEXT;
}

// Returns whether opcode ends a box of ending lines: a wait or a change of
// color.
static bool M_IsEndingEndOp(const uint8_t opcode)
{
    return opcode == M_ENDING_WAIT || opcode == M_ENDING_WAIT_PAGE
        || opcode == M_ENDING_TEXT_COLOR;
}

// Holds the opcodes that thcrap's msg10 format gives. A box holds the
// speaker's two lines.
static const THCRAP_MSG_FORMAT m_DialogueFormat = {
    .line = THCRAP_MSG_NO_OPCODE,
    .nameplate = THCRAP_MSG_NO_OPCODE,
    .line_count = 2,
    .is_final = M_IsFinalOp,
    .is_auto_line = M_IsDialogueLineOp,
    .is_auto_end = M_IsDialogueEndOp,
};

// Holds the opcodes that thcrap's end10 format gives. A box holds at most
// the five lines of a page.
static const THCRAP_MSG_FORMAT m_EndingFormat = {
    .line = THCRAP_MSG_NO_OPCODE,
    .nameplate = THCRAP_MSG_NO_OPCODE,
    .line_count = 5,
    .is_final = M_IsFinalOp,
    .is_auto_line = M_IsEndingLineOp,
    .is_auto_end = M_IsEndingEndOp,
};

static RESULT M_WriteDialogue(
    const uint8_t *const data, const size_t size, const JSON_VALUE *const diff,
    WRITER *const writer)
{
    return ThcrapMsg09_WriteAs(data, size, diff, &m_DialogueFormat, writer);
}

static RESULT M_WriteEnding(
    const uint8_t *const data, const size_t size, const JSON_VALUE *const diff,
    WRITER *const writer)
{
    return ThcrapMsg09_WriteAs(data, size, diff, &m_EndingFormat, writer);
}

const THCRAP_GAME g_ThcrapGameTh10 = {
    .id = "th10",
    .patch_game = {
        .build = "v1.00a",
        .layout = PATCH_LAYOUT_PATHS,
    },
    .names_by_last_component = true,
    .embeds_images = true,
    .interface_anms = m_InterfaceAnms,
    .interface_anm_count = ARRAY_SIZE(m_InterfaceAnms),
    .strings = m_Strings,
    .string_count = ARRAY_SIZE(m_Strings),
    .strings_keep_markup = true,
    .base_tsa_config = m_BaseTsaConfig,
    .music_title_format = "Music Room Numbered Title",
    .music_note_format = "Music Room Note Title",
    .msg_suffix = ".msg",
    .write_dialogue = M_WriteDialogue,
    .ending_prefix = "e",
    .write_ending = M_WriteEnding,
};
