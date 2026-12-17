#pragma once

#include "replay/harness/game.h"
#include "replay/harness/script.h"

#include "core/archive.h"
#include "core/archive/formats/zip.h"
#include "core/base/arena.h"
#include "core/base/result.h"
#include "core/io/reader.h"
#include "core/io/writer.h"

// Reads and writes a case: one ZIP of case.ini, the manifest, inputs.txt
// (script.h), state.bin (state.h), the files that its staging steps serve
// among the game's files at files/NAME, and its attachments at attach/NAME.

#define CASE_FORMAT 6

// Serves the case entry source, files/NAME, at path among the game's files
// from frame 0 on. path is in the normal form of core/vfs.
typedef struct {
    const char *source;
    const char *path;
} STAGE_STEP;

// Names an entry attach/NAME of the case and what it is for, such as
// "plan" or "replay". The harness carries attachments unread.
typedef struct {
    const char *name;
    const char *role;
} CASE_ATTACHMENT;

typedef struct {
    // Holds CASE_FORMAT.
    uint32_t format;
    const char *game;
    const char *game_version;
    // Names the backend that captured the case.
    const char *backend;
    // Holds [backend], the options that a run of the case takes.
    BACKEND_OPTIONS backend_options;
    uint32_t columns_version;
    uint32_t frames;
    // Counts the rows of state.bin.
    uint32_t rows;
    // Holds one value per choice of the game, from arena.
    uint32_t *choices;
    // Holds free text for people: the source replay, the player.
    const char *note;
    // Lists the staging steps in the order that a run takes them.
    const STAGE_STEP *steps;
    size_t step_count;
    // Lists the start values of [start], in the order of the game's start
    // fields.
    const START_VALUE *starts;
    size_t start_count;
    // Lists the attachments of [attachments].
    const CASE_ATTACHMENT *attachments;
    size_t attachment_count;
} CASE_MANIFEST;

// Checks step: source is files/ and one name, and path is in the normal
// form of core/vfs.
RESULT Case_CheckStep(const STAGE_STEP *step);

// Checks attachment: one name, a role of lowercase letters.
RESULT Case_CheckAttachment(const CASE_ATTACHMENT *attachment);

// Reads case.ini, with the choices and start fields of game. Everything
// comes from arena. Reports failure for any format but CASE_FORMAT, for a
// missing choice, a bad start value, a bad staging step, a bad attachment
// and a bad backend option. On failure, leaves out unchanged.
RESULT Case_ReadManifest(
    READER *in, const HARNESS_GAME *game, ARENA *arena, CASE_MANIFEST *out);

// Writes manifest, with the choices of game, as case.ini.
void Case_WriteManifest(
    WRITER *out, const HARNESS_GAME *game, const CASE_MANIFEST *manifest);

// Reads the entry name of the case file archive whole into memory from the
// archive's allocator. Reports failure when it is missing.
RESULT Case_ReadEntry(ARCHIVE *archive, const char *name, ZIP_ENTRY *out);

// Checks that the entry of each attachment of manifest is in archive.
RESULT Case_CheckAttachments(ARCHIVE *archive, const CASE_MANIFEST *manifest);

// Reads the entry of the first attachment of manifest with role whole into
// memory from the archive's allocator. Reports failure when there is none.
RESULT Case_ReadAttachment(
    ARCHIVE *archive, const CASE_MANIFEST *manifest, const char *role,
    ZIP_ENTRY *out);
