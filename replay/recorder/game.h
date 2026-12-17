#pragma once

#include "replay/harness/game.h"

#include "core/base/result.h"
#include "core/input/schema.h"

#include <stdint.h>

// Gives the contract that each game's recorder implements: its program, its
// stages, scenes and expansions, and the hooks that load and run it.

#define RECORDER_SCORE_MAX 5

typedef struct RECORDER_SESSION RECORDER_SESSION;

// How far a run got, compared in order: the first value decides, then the
// next breaks ties.
typedef struct {
    int64_t values[RECORDER_SCORE_MAX];
    int32_t count;
} RECORDER_SCORE;

// Gives what the live game shows after a frame.
typedef struct {
    // A stage runs in gameplay.
    bool playing;
    // Gives the slot of the stage that plays, in the game's stage table;
    // 0 in a game without one (th01, th02, th04).
    int32_t stage;
    // The run that the plan led into is over: a result screen, a game over,
    // or another stage than the one it started on.
    bool ended;
    // Counts the setbacks so far, such as lost lives, which a search
    // rejects.
    int32_t setbacks;
    RECORDER_SCORE score;
} RECORDER_STATE;

// Gives a value of an expansion's parameter: the name that a plan gives,
// such as "hard", and the number that the body's $PARAM stands for, such
// as the presses that pick it in a menu.
typedef struct {
    const char *name;
    int32_t number;
} RECORDER_VALUE;

// Names a parameter of an expansion and the values it takes. Without
// values, it takes any word, which $PARAM stands for as it is.
typedef struct {
    const char *name;
    const RECORDER_VALUE *values;
    int32_t value_count;
} RECORDER_PARAM;

// Names a step that stands for the steps of body, plan text whose $PARAM
// the step's arguments replace, one per parameter in order. A body may use
// other expansions; a parameter without values passes its word on to
// them.
typedef struct {
    const char *name;
    const RECORDER_PARAM *params;
    int32_t param_count;
    const char *body;
} RECORDER_EXPANSION;

// Gives the expansion name_ whose parameters are the array params_.
#define RECORDER_EXPANSION_OF(name_, params_, body_)                           \
    { .name = name_,                                                           \
      .params = params_,                                                       \
      .param_count = ARRAY_SIZE(params_),                                      \
      .body = body_ }

typedef struct {
    // Names the program, such as "th06record".
    const char *program;
    const INPUT_SCHEMA *input_schema;
    // Reads the cases whose plan attachment --plan runs, and gives the
    // start fields that `set` steps take.
    const HARNESS_GAME *harness;
    // Gives the bot.ini that maps roles to buttons, relative to the
    // checkout.
    const char *bot_ini;
    // Gives the frames from load after which a step stops: an hour in
    // th06-th08, 400000 in th02 and th04, 20000 in th01.
    int32_t max_frames;
    // Gives the candidates a search plays without a budget key, or 0 for
    // the default.
    int32_t budget;
    // Gives the stage slots and the scenes that goals name. The scene
    // table is indexed by the game's SCENE values; its gaps are null.
    const char *const *stages;
    int32_t stage_count;
    const char *const *scenes;
    int32_t scene_count;
    // Gives the steps that stand for other steps, such as the menu path
    // into a practice stage.
    const RECORDER_EXPANSION *expansions;
    int32_t expansion_count;
    // Loads the game from Host_GetFiles before its first frame; again after
    // unload for a fresh run. Start values that the session's `set` steps
    // give (RecorderSession_GetStarts) apply as the game starts its run, as
    // a case's [start] does.
    RESULT (*load)(const RECORDER_SESSION *session);
    // Runs one frame; false when the game quit.
    bool (*tick)(const void *input);
    // Reads the state of the frame that has just run.
    RECORDER_STATE (*sample)(void);
    // Saves the game's own replay of the run that has just played: frames
    // input structs, one per frame from the run's start. Optional: `save
    // replay` refuses without it.
    RESULT (*save)(const char *path, const void *inputs, int32_t frames);
    // Unloads the game once after each load, also after load failed, so
    // it has to tolerate a partial load.
    void (*unload)(void);
} RECORDER_GAME;

// Returns a negative number, 0 or a positive number when a is lower than,
// equal to or higher than b.
int RecorderScore_Compare(RECORDER_SCORE a, RECORDER_SCORE b);

// Gives the presses from Normal that pick each difficulty on a menu that
// starts at Normal and wraps from Lunatic to Easy.
extern const RECORDER_VALUE g_RecorderDifficulties[4];

// Gives the presses down from the first stage that pick stages 1 to 6 on
// a practice menu that lists them in order.
extern const RECORDER_VALUE g_RecorderPracticeStages[6];

// Gives the presses that pick shot type A or B of a character, on a menu
// that offers two.
extern const RECORDER_VALUE g_RecorderShotTypes[2];

// Returns the scene on top of the scene stack, or 0 when none is open.
int32_t RecorderGame_GetOpenScene(void);

// Writes the frames input structs at inputs as a case script of the
// game's harness: header when not null, the frames, the session's start
// values and a line at each frame whose held buttons change.
RESULT RecorderGame_SaveCase(
    const RECORDER_SESSION *session, const char *path, const char *header,
    const void *inputs, int32_t frames);
