#pragma once

#include "core/base/result.h"
#include "core/input/schema.h"

#include <stdint.h>

// Plays a run headless with the bot (bot.h) and saves it in the game's own
// format, such as a th06 .rpy or a th01 case script. A game gives a
// RECORDER_GAME; Recorder_Main parses the command line with core/args.
//
// The recorder searches holds of role combinations (bot.h) directly
// against the score, with a tree of proven reach. A node is a run prefix
// that survived; the root ends after the script's frames. Each node also
// carries 8 independent tails of random holds played once past its own
// end, never dropping it, whose longest survival gives its reach: the
// longest run, its own or any descendant's, that the tree has proven
// reachable from it. Each
// iteration descends from the root to a node with fewer than 4 tries, or
// to the live child with the best reach, score and run length while its
// reach beats the node's own tail; a node whose best child does not widens
// instead, up to 16 tries, before it is marked exhausted and the walk
// continues one level up (its reach already raised its ancestors', so the
// retreat loses no proven ground). A new child's segment is either 150
// frames of random holds or, for every second one, the holds of the node's
// best child with one to three holds changed, lengthened, shortened,
// swapped or replaced; a child whose setbacks rise during its segment dies
// and is never added. A node's first M_BRANCHES_MIN tries, and their
// tails, never press the bomb role; its later tries draw it like any
// other, so a bomb is tried only once quiet moves failed to extend reach.
//
// The tail is M_HORIZON_INIT (600) frames at first and doubles, up to the
// --minimize segment, whenever the best node has not improved for 5000
// candidates; an exhausted node then widens again at the new length.
//
// The search ends at a node whose game ended, that reached the frame cap or
// the --until value, when every node ran out, or after a budget of
// candidates; it saves the run of that node, or of the best node in score
// and then run length. With --minimize, the search instead grows one run by
// random segments that add setbacks or end the game: they play up to 3000
// frames and stop at the setback, with no tail. All randomness comes from
// --seed, so the same arguments always give the same run.
//
// On Linux, a node's run continues from a snapshot (snapshot.h) at its end
// instead of a fresh start. At most 256 snapshots live; a node whose
// snapshot went, least recently used first, gets one back by playing its
// run from the nearest node above it that has one. With --no-fork, or
// without fork, each candidate plays its run from a fresh start, for the
// same result.

#define RECORDER_SCORE_MAX 5

// How far a run got, compared in order: the first value decides, then the
// next breaks ties.
typedef struct {
    int64_t values[RECORDER_SCORE_MAX];
    int32_t count;
} RECORDER_SCORE;

typedef struct {
    // Names the program, such as "th06record".
    const char *program;
    const INPUT_SCHEMA *input_schema;
    // Gives the bot.ini, relative to the checkout.
    const char *bot_ini;
    // Gives the frames after which a run stops.
    int32_t max_frames;
    // Gives the candidates a search may play, or 0 for the default; --budget
    // overrides it.
    int32_t budget;
    // Sets the start value name, given with --start name=value, before the
    // first start.
    RESULT (*set_start)(const char *name, const char *value);
    // Loads the game from Host_GetFiles and brings it to the run's first
    // frame. Runs again after stop for a fresh run.
    RESULT (*start)(void);
    // Writes the input of the run's frame-th frame and returns true while
    // the game plays that frame by script, such as the presses that lead
    // from the title into gameplay; returns false once the bot plays.
    bool (*script_input)(int32_t frame, void *input);
    // Runs one frame and returns false when the game quit.
    bool (*tick)(const void *input);
    // Counts the setbacks so far, which the solver rejects.
    int32_t (*setbacks)(void);
    RECORDER_SCORE (*score)(void);
    bool (*has_ended)(void);
    // Saves the run that has just played: frames input structs, one per
    // frame from the first.
    RESULT (*save)(const char *path, const void *inputs, int32_t frames);
    // Stops the game, also after start failed.
    void (*stop)(void);
} RECORDER_GAME;

// Returns a negative number, 0 or a positive number when a is lower than,
// equal to or higher than b.
int Recorder_CompareScores(RECORDER_SCORE a, RECORDER_SCORE b);

// Selects the recorders' host: the null host, which reports full speed
// every half second of ticks.
void Recorder_UseHost(void);

// Restarts the tick rate that the recorder reports, as a fresh run starts.
void Recorder_ResetClock(void);

// Runs the program of game and returns its exit status: 0 on success,
// 1 on an error.
int Recorder_Main(const RECORDER_GAME *game, int argc, char **argv);
