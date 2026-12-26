#pragma once

#include "th04/assets/loaders/font_assets.h"

#include "core/base/allocator.h"
#include "core/base/array.h"
#include "core/base/result.h"
#include "core/text/translation.h"

#include <stddef.h>

// Edits the commands of a loaded cutscene or dialogue script as the
// translation says. A TRANSLATOR_SCRIPT_KIND supplies what differs between
// kinds of script, such as which commands start and end a span.

// An edit names the span it changes by the span's key
// (docs/TRANSLATIONS.md defines both words).

// Says what one command does to the spans of a script.
typedef enum {
    TRANSLATOR_STEP_NONE, // neither starts nor ends a span
    TRANSLATOR_STEP_BEGIN, // a glyph that starts a new span
    TRANSLATOR_STEP_END, // ends the open span, such as a line break
} TRANSLATOR_STEP;

#define TRANSLATOR_KEY_SIZE 32

// The key of one span, as step writes it.
typedef struct {
    char text[TRANSLATOR_KEY_SIZE];
} TRANSLATOR_KEY;

typedef ARRAY(TRANSLATOR_KEY) TRANSLATOR_KEYS;

// Keeps what the edit of one data file's scripts needs from script to
// script.
typedef struct {
    const TRANSLATION_FILE *file;
    const TEXT_FONT *font;
    const ALLOCATOR *allocator;
    TRANSLATOR_KEYS keys;
} TRANSLATOR_SCRIPT;

// The most commands that a "box" adds.
#define TRANSLATOR_BOX_COMMANDS 2

// The functions that read and build the commands of one kind of script,
// such as a cutscene or a dialogue.
typedef struct {
    size_t command_size; // the size of one command of this kind
    // Takes the next command of the script and moves position past it.
    // Returns:
    // - TRANSLATOR_STEP_BEGIN when the command starts a span, and writes
    //   the span's key to key;
    // - TRANSLATOR_STEP_END when it ends the open span;
    // - TRANSLATOR_STEP_NONE otherwise.
    // In a dialogue, for example, the command that opens box 2 sets
    // position to line 0 of box 2, and the next glyph begins the span
    // "2.0".
    TRANSLATOR_STEP (*step)(
        void *position, const void *command, char *key, size_t key_size);
    // Tells whether command draws a glyph.
    bool (*is_glyph)(const void *command);
    // Tells whether command is of a kind that make_command builds, such as
    // a color change.
    bool (*is_block_command)(const void *command);
    // Fills command with the command that draws one character, given as
    // its UTF-8 bytes in code_point. For "\n" it fills a line break.
    RESULT (*make_glyph)(
        const TRANSLATOR_SCRIPT *script, const char *code_point, void *command);
    // Fills commands with what a "box" in a block stands for at position,
    // and returns how many, at most TRANSLATOR_BOX_COMMANDS.
    int32_t (*make_box)(const void *position, void *commands);
    // Fills command with the script's command for block, a color, gaiji,
    // delay or key command. Returns false, with a warning about block, when
    // this kind of script has no such command or its number does not fit.
    bool (*make_command)(const TRANSLATION_COMMAND *block, void *command);
} TRANSLATOR_SCRIPT_KIND;

// Starts the edit of the scripts of the data file whose section is file.
void TranslatorScript_Begin(
    TRANSLATOR_SCRIPT *script, const TRANSLATION_FILE *file,
    const TEXT_FONT *font, const ALLOCATOR *allocator);

// Writes the count commands of a loaded script to out, edited as the
// script's section says. out is an array of commands of that kind, and
// position must be set up for the start of the script. Keys always refer
// to the script as loaded, so deleting or inserting never shifts which span
// another key names. A bad block command is skipped with a warning. Fails
// only when a glyph cannot be built.
RESULT TranslatorScript_Edit(
    const TRANSLATOR_SCRIPT_KIND *kind, TRANSLATOR_SCRIPT *script,
    void *position, const void *commands, int32_t count, ARRAY_IMPL *out);

// Ends the edit of the data file's scripts.
void TranslatorScript_End(TRANSLATOR_SCRIPT *script);
