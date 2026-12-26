#pragma once

#include "replay/harness/game.h"

#include "core/base/arena.h"
#include "core/base/result.h"
#include "core/host/sdl/run.h"
#include "core/input/schema.h"

#include <stddef.h>
#include <stdint.h>

// Gives the contract that each game's recorder implements: its program, its
// stages, scenes and expansions, and the hooks that load and run it.

#define RECORDER_SCORE_MAX 6
#define RECORDER_STAGES_MAX 9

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

// Holds one stage of a replay: the generator's seed at its start and its
// presses, one per stage frame, each a mask of input schema action indices.
typedef struct {
    bool present;
    uint16_t seed;
    const uint32_t *presses;
    int32_t count;
} RECORDER_REPLAY_STAGE;

// Holds a replay's run, its stages by the game's stage slot.
typedef struct {
    // Gives the lives that its first stage starts with, or -1 when the
    // replay does not say.
    int32_t lives;
    RECORDER_REPLAY_STAGE stages[RECORDER_STAGES_MAX];
} RECORDER_REPLAY;

// Gives what playing a replay needs of the live stage.
typedef struct {
    // The stage's frames run, past its load.
    bool running;
    // Gives the replay press that the stage's next frame plays.
    int32_t input_index;
    // Gives the seed that the stage started on.
    uint16_t seed;
    int32_t lives;
    bool out_of_lives;
    // The game's last stage is cleared.
    bool cleared;
    // A dialogue runs, which the skip buttons hurry.
    bool dialogue;
} RECORDER_STAGE_STATE;

// Plays a game's own replays live (the `rpy` verb).
typedef struct {
    // Reads the replay of size bytes at data into out, its presses from
    // arena.
    RESULT (*load)(
        const void *data, size_t size, ARENA *arena, RECORDER_REPLAY *out);
    // Reads the stage of the frame that has just run.
    RECORDER_STAGE_STATE (*sample)(void);
    // Gives the generator's seed now, and the seed after one draw from
    // seed. The 16-bit seeds form one cycle.
    uint16_t (*rng_seed)(void);
    uint16_t (*rng_next)(uint16_t seed);
    // Starts the same run again from the title's menu up to its first
    // stage, as steering a seed (steer.h) does. Fails where the original
    // would start no run; steering then restarts a frame earlier.
    RESULT (*restart)(RECORDER_SESSION *session);
    // Optional: loses the run and saves a replay in way, of flip_ways, to
    // flip the generator's parity, then restarts.
    RESULT (*flip)(RECORDER_SESSION *session, int32_t way);
    int32_t flip_ways;
    // Optional: gives the presses that hand the stage on to slot next.
    uint32_t (*handover)(int32_t next);
    // Optional: puts the answer toward slot next to a choice of the stage
    // in presses; true while the choice is open.
    bool (*answer)(int32_t next, uint32_t *presses);
    // Gives the buttons that hurry a dialogue.
    uint32_t skip;
} RECORDER_REPLAY_HOOKS;

typedef struct {
    // Names the program, such as "th06record".
    const char *program;
    const INPUT_SCHEMA *input_schema;
    // Reads the cases whose plan attachment --plan runs, and gives the
    // start fields that `set` steps take.
    const HARNESS_GAME *harness;
    // Gives the game's data files; the first marks its directory inside a
    // disk image, as the native backend mounts it.
    const GAME_DESC *desc;
    // Lists paths in the game's data that the session hides, such as saves,
    // so that it starts without the player's, as the native backend does.
    const char *const *private_paths;
    size_t private_count;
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
    // Loads the game from Host_GetFiles before its first frame, on a fresh
    // save as the original's first boot; again after unload for a fresh
    // run. Start values that the session's `set` steps
    // give (RecorderSession_GetStarts) apply as the game starts its run, as
    // a case's [start] does.
    RESULT (*load)(const RECORDER_SESSION *session);
    // Opens what a full save has open, such as each stage for practice.
    // Optional: `unlock` refuses without it.
    void (*unlock)(void);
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
    // Optional: `rpy` refuses without it.
    const RECORDER_REPLAY_HOOKS *replay;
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
