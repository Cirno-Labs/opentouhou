#pragma once

#include "replay/recorder/game.h"

#include "core/base/arena.h"
#include "core/base/result.h"

#include <stddef.h>
#include <stdint.h>

// Parses a plan: a header line `game NAME`, then one step per line, `VERB
// [ARG] [until GOAL] [KEY VALUE]...`, or `EXPANSION ARG...` for the steps
// of one of the game's expansions; `#` starts a comment.

typedef enum {
    RECORDER_GOAL_NONE,
    // A stage plays whose slot is at least value.
    RECORDER_GOAL_STAGE,
    // The run has played value frames from load.
    RECORDER_GOAL_FRAME,
    // The first value of the run's score is at least value.
    RECORDER_GOAL_SCORE,
    // The scene of index value in the game's scene table is on top.
    RECORDER_GOAL_SCENE,
} RECORDER_GOAL_TYPE;

typedef struct {
    RECORDER_GOAL_TYPE type;
    int32_t value;
} RECORDER_GOAL;

typedef struct {
    const char *key;
    const char *value;
} RECORDER_PLAN_KEY;

typedef struct RECORDER_STEP_KIND RECORDER_STEP_KIND;

// Holds a file that a plan names, read whole.
typedef struct {
    const char *name;
    const void *data;
    size_t size;
} RECORDER_PLAN_FILE;

// Gives the files that a plan's steps name, such as a replay: the
// attachments of the case that holds the plan, else the files in dir, the
// directory of a loose plan, or the working directory without one.
typedef struct {
    const RECORDER_PLAN_FILE *attachments;
    size_t attachment_count;
    const char *dir;
} RECORDER_PLAN_FILES;

typedef struct {
    int32_t line;
    const RECORDER_STEP_KIND *kind;
    const char *arg;
    RECORDER_GOAL goal;
    const RECORDER_PLAN_KEY *keys;
    size_t key_count;
    const RECORDER_PLAN_FILES *files;
    // Holds what the kind's parse kept for its play.
    const void *args;
} RECORDER_PLAN_STEP;

// Says whether a step of a verb may or must give a part.
typedef enum {
    RECORDER_PART_NONE,
    RECORDER_PART_OPTIONAL,
    RECORDER_PART_REQUIRED,
} RECORDER_PART;

// A verb of the plan language: what its steps take, the parse that checks
// them before anything runs, and the play that runs them.
struct RECORDER_STEP_KIND {
    const char *verb;
    RECORDER_PART arg;
    RECORDER_PART goal;
    // Names the keys that its steps may give, or takes any keys, which
    // its parse checks.
    const char *const *keys;
    size_t key_count;
    bool any_keys;
    // Checks the step's values against game and keeps what play needs in
    // args, from the plan's arena. Optional.
    RESULT (*parse)(
        const RECORDER_PLAN_STEP *step, const RECORDER_GAME *game, ARENA *arena,
        void **args);
    // Plays the step from where the session stands, to its goal.
    RESULT (*play)(
        RECORDER_SESSION *session, const RECORDER_PLAN_STEP *step,
        const void *args);
};

typedef struct {
    const RECORDER_PLAN_STEP *steps;
    size_t step_count;
} RECORDER_PLAN;

// Parses text against game's stages, scenes and expansions and the verb
// table kinds: checks each step's parts against its kind and runs the
// kind's parse, which reads the files that it names from files (nullptr:
// the working directory). Reports the first error with its line.
// Everything comes from arena.
RESULT RecorderPlan_Parse(
    const char *text, const RECORDER_GAME *game,
    const RECORDER_PLAN_FILES *files, const RECORDER_STEP_KIND *const *kinds,
    size_t kind_count, ARENA *arena, RECORDER_PLAN *out);

// Reads the file name of step's plan whole into data and size, from arena.
RESULT RecorderPlan_ReadFile(
    const RECORDER_PLAN_STEP *step, const char *name, ARENA *arena,
    const void **data, size_t *size);

// Returns the value of key among step's keys, or nullptr.
const char *RecorderPlan_GetKey(
    const RECORDER_PLAN_STEP *step, const char *key);
