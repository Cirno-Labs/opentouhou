#pragma once

#include "thcrap/patch/stack.h"
#include "thcrap/script_diff.h"

#include <stdint.h>

// Describes each game to the thcrap mod loader: the retail build that its
// patches address, and how their files map onto the game's own.

// Names one string of the retail executable that patches replace.
typedef struct {
    uint32_t address; // the stringlocs.js address, or 0 with a key
    const char *key; // the stringdefs.js key that stands for it, or nullptr
    const char *name; // the string's name in the engine config
} THCRAP_STRING;

typedef struct {
    const char *id; // the thcrap game id, and the directory of lang patches
    // The build and layout; ThcrapGame_GetPatchGame adds the kinds of
    // files.
    PATCH_GAME patch_game;
    // Tells that the archive holds each file by its path's last component
    // alone, so that a patch may replace it by that name.
    bool names_by_last_component;
    // The ANM files that only change what is drawn, a menu, a screen or the
    // text rows, and that patches may replace: each a name, or the start of
    // names. Patches cannot replace the game's other ANM files yet.
    const char *const *interface_anms;
    int32_t interface_anm_count;
    // Tells that the game's ANM files embed their images, so that an image
    // of a patch lies over the embedded image of its name.
    bool embeds_images;
    const THCRAP_STRING *strings;
    int32_t string_count;
    // Keeps thcrap's layout markup in the strings, for a game that draws
    // them as markup (core/text/render.h); the others get plain text.
    bool strings_keep_markup;
    // The engine config JSON text that lays the game's text out as
    // nmlgc/base_tsa's executable patches do, or nullptr for none.
    const char *base_tsa_config;
    // The music room comment row that the first row of musiccmt.js fills
    // with nmlgc/base_tsa in the stack; 0 in most games.
    int32_t base_tsa_comment_row;
    // The string id that formats a translated music room title from its
    // number and title, as nmlgc/base_tsa's music_title breakpoint does,
    // or nullptr for the bare title. Without the string in the patches the
    // title stays bare.
    const char *music_title_format;
    // The string id that formats a "@" row of musiccmt.js from the tune's
    // number and title, or nullptr for "Music Room Numbered Title".
    const char *music_note_format;
    // The format of the game's dialogue files, for their jdiffs, or
    // nullptr for a game without them.
    const THCRAP_MSG_FORMAT *msg_format;
    uint8_t msg_text_key; // the text_key of the game's MSG_LIMITS
    // A different dialogue container may supply its own writer and file
    // suffix. The default writer handles msg*.dat through msg_format.
    const char *msg_suffix;
    RESULT (*write_dialogue)(
        const uint8_t *data, size_t size, const JSON_VALUE *diff,
        WRITER *writer);
    // A game whose endings lie in that container too gives the start of
    // their names and their writer; the others leave both nullptr and
    // patch data/end*.end.
    const char *ending_prefix;
    RESULT (*write_ending)(
        const uint8_t *data, size_t size, const JSON_VALUE *diff,
        WRITER *writer);
} THCRAP_GAME;

extern const THCRAP_GAME g_ThcrapGameTh01;
extern const THCRAP_GAME g_ThcrapGameTh02;
extern const THCRAP_GAME g_ThcrapGameTh03;
extern const THCRAP_GAME g_ThcrapGameTh04;
extern const THCRAP_GAME g_ThcrapGameTh05;
extern const THCRAP_GAME g_ThcrapGameTh06;
extern const THCRAP_GAME g_ThcrapGameTh07;
extern const THCRAP_GAME g_ThcrapGameTh08;
extern const THCRAP_GAME g_ThcrapGameTh09;
extern const THCRAP_GAME g_ThcrapGameTh10;

// Returns the game with the id, or nullptr for a game without patches.
const THCRAP_GAME *ThcrapGame_Find(const char *id);

// Returns game->patch_game, with the kinds of files that ThcrapGame_Classify
// tells.
PATCH_GAME ThcrapGame_GetPatchGame(const THCRAP_GAME *game);

// Returns the kind of the file of a patch at path, in lowercase: data but
// for an ANM file that is not one of game->interface_anms.
PATCH_FILE_KIND ThcrapGame_Classify(const THCRAP_GAME *game, const char *path);

// Returns the name that a patch addresses the game file at path by when the
// patches miss path, or nullptr for none.
const char *ThcrapGame_GetFallback(const THCRAP_GAME *game, const char *path);
