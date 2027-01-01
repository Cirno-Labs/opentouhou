#include "replay/recorder.h"
#include "replay/recorder/fd.h"
#include "replay/recorder/snapshot.h"
#include "replay/recorder/steps.h"

#include "core/base/log.h"
#include "core/base/memory.h"
#include "core/base/string.h"
#include "core/base/utils.h"

#include <stdio.h>
#include <string.h>

#if SNAPSHOT_AVAILABLE
    #include <errno.h>
    #include <sys/wait.h>
    #include <unistd.h>
#endif

// Searches holds of role combinations (bot.h) for the run that gets
// furthest, from the session's frame to the step's goal or the run's end,
// and plays it. Keys: seed (1), which gives all randomness, budget,
// minimize and no-fork (yes or no).

// A child of a node adds a segment of random holds, or its best child's
// with a few changed, and is dropped when its setbacks rise. A node's
// first M_BRANCHES_MIN tries never bomb.
#define M_SEGMENT_FRAMES 150
#define M_LONGEST_SEGMENT 300
#define M_LOSING_SEGMENT 3000
#define M_BRANCHES_MIN 4
#define M_BRANCHES 16
// A node reaches as far as the best of M_TAILS random tails past its end;
// the tails start at M_HORIZON_INIT frames and double when the best node
// stalls for M_STALL candidates.
#define M_HORIZON_INIT 600
#define M_STALL 5000
#define M_TAILS 8
#define M_DEFAULT_BUDGET 20000
// On Linux a node keeps a snapshot (snapshot.h) to go on from; no-fork
// plays from the start instead, for the same run.
#define M_SNAPSHOTS 256

typedef struct {
    int32_t seed;
    int32_t budget;
    bool minimize;
    bool no_fork;
} M_ARGS;

// Holds a role combination, a mask of BOT_ROLE bits, for some frames.
typedef struct {
    uint32_t roles;
    int32_t frames;
} M_HOLD;

typedef struct {
    M_HOLD *holds;
    int32_t count;
    int32_t capacity;
} M_HOLDS;

// Holds a run prefix that survived: the holds that it adds after its
// parent's, the frame at which it ends and how far it got.
typedef struct {
    int32_t parent;
    int32_t child;
    int32_t sibling;
    int32_t first;
    int32_t count;
    int32_t frames;
    int32_t depth;
    int32_t tries;
    int32_t tail;
    int32_t reach;
    int32_t slot;
    RECORDER_SCORE score;
    bool ended;
    bool reached;
    bool exhausted;
} M_NODE;

// Names what a snapshot plays: the holds of a run prefix to the end, or a
// candidate as M_Try describes.
typedef enum {
    M_PLAY_PATH,
    M_PLAY_CANDIDATE,
} M_PLAY;

// Leads a request to a snapshot, before count holds: request->segment
// holds of the candidate's own segment, then one run of holds per tail,
// tails[t] long.
typedef struct {
    M_PLAY play;
    int32_t limit;
    int32_t segment;
    int32_t count;
    int32_t tail_count;
    int32_t tails[M_TAILS];
} M_REQUEST;

// Tells how a play went: the game quit, or the candidate's frames, score,
// end, tail length (the longest of its tails survived past the segment)
// and whether it survived.
typedef struct {
    bool quit;
    bool alive;
    bool ended;
    bool reached;
    int32_t frames;
    int32_t tail;
    RECORDER_SCORE score;
} M_OUTCOME;

// Holds a live snapshot, the node at whose end it is and when it was last
// used.
typedef struct {
    SNAPSHOT snapshot;
    int32_t node;
    uint64_t used;
} M_SLOT;

typedef struct {
    const RECORDER_GAME *game;
    const M_ARGS *args;
    const RECORDER_GOAL *goal;
    RECORDER_SESSION *session;
    const BOT *bot;
    M_HOLDS holds;
    M_HOLDS candidate;
    int32_t segment;
    int32_t tails[M_TAILS];
    int32_t tail_count;
    int32_t horizon;
    M_HOLDS request;
    M_NODE *nodes;
    int32_t node_count;
    int32_t node_capacity;
    int32_t *path;
    int32_t path_capacity;
    int32_t best;
    int32_t tip;
    int32_t goal_node;
    int32_t evaluated;
    int32_t stalled;
    int32_t dead;
    uint64_t rng;
    M_SLOT slots[M_SNAPSHOTS];
    int32_t slot_count;
    uint64_t clock;
    bool forked;
    void *input;
} M_SEARCH;

static const int32_t m_HoldFrames[] = { 4, 10, 20, 40 };

static const char *const m_Keys[] = { "seed", "budget", "minimize", "no-fork" };

// Makes room for one more item in an array of count items of size bytes.
static void *M_Grow(
    void *const items, int32_t *const capacity, const int32_t count,
    const size_t size)
{
    if (count < *capacity) {
        return items;
    }
    *capacity = *capacity == 0 ? 64 : *capacity * 2;
    return Mem_ReallocArr(items, (size_t)*capacity, size);
}

static void M_AddHold(M_HOLDS *const holds, const M_HOLD hold)
{
    holds->holds =
        M_Grow(holds->holds, &holds->capacity, holds->count, sizeof(M_HOLD));
    holds->holds[holds->count++] = hold;
}

// Returns a number below n from the splitmix64 sequence of state.
static uint32_t M_Random(uint64_t *const state, const uint32_t n)
{
    *state += 0x9e3779b97f4a7c15u;
    uint64_t z = *state;
    z = (z ^ z >> 30) * 0xbf58476d1ce4e5b9u;
    z = (z ^ z >> 27) * 0x94d049bb133111ebu;
    return (uint32_t)((z ^ z >> 31) % n);
}

// Draws each role that presses a button with odds of one in two, or one in
// eight for a role of several frames, leaving out the bomb role while
// quiet is set: a node's first M_BRANCHES_MIN tries, and their tails, try
// quiet moves only, so that a bombing segment is tried once they have
// failed to extend reach, where it bombs early in itself.
static uint32_t M_RandomRoles(
    const BOT *const bot, uint64_t *const rng, const bool quiet)
{
    const uint32_t mapped =
        Bot_GetRoles(bot) & (quiet ? ~(1u << BOT_ROLE_bomb) : ~0u);
    uint32_t roles = 0;
    for (int32_t i = 0; i < BOT_ROLE_COUNT; i++) {
        const uint32_t odds = bot->roles[i].count > 1 ? 8 : 2;
        if ((mapped & 1u << i) != 0 && M_Random(rng, odds) == 0) {
            roles |= 1u << i;
        }
    }
    return roles;
}

// Keeps a hold within one segment and no shorter than its leading role.
static M_HOLD M_FitHold(const BOT *const bot, M_HOLD hold)
{
    hold.frames = MIN(hold.frames, M_SEGMENT_FRAMES);
    hold.frames = MAX(hold.frames, MAX(1, Bot_GetLeadFrames(bot, hold.roles)));
    return hold;
}

static M_HOLD M_RandomHold(
    const BOT *const bot, uint64_t *const rng, const bool quiet)
{
    const M_HOLD hold = {
        .roles = M_RandomRoles(bot, rng, quiet),
        .frames = m_HoldFrames[M_Random(rng, ARRAY_SIZE(m_HoldFrames))],
    };
    return M_FitHold(bot, hold);
}

// Lists the nodes from the root's first child to node in search->path and
// returns their number.
static int32_t M_Path(M_SEARCH *const search, const int32_t node)
{
    const int32_t depth = search->nodes[node].depth;
    if (depth > search->path_capacity) {
        search->path_capacity = depth * 2;
        search->path = Mem_ReallocArr(
            search->path, (size_t)search->path_capacity, sizeof(int32_t));
    }
    int32_t at = node;
    for (int32_t i = depth - 1; i >= 0; i--) {
        search->path[i] = at;
        at = search->nodes[at].parent;
    }
    return depth;
}

// Plays count holds in full and returns false when the game quit.
static bool M_PlayHolds(
    const M_SEARCH *const search, const M_HOLD *const holds,
    const int32_t count)
{
    for (int32_t i = 0; i < count; i++) {
        for (int32_t frame = 0; frame < holds[i].frames; frame++) {
            Bot_WriteInput(search->bot, holds[i].roles, frame, search->input);
            if (!search->game->tick(search->input)) {
                return false;
            }
        }
    }
    return true;
}

// Plays the run of node from a fresh start.
static RESULT M_Replay(M_SEARCH *const search, const int32_t node)
{
    MUST(RecorderSession_Replay(search->session));
    const int32_t depth = M_Path(search, node);
    for (int32_t i = 0; i < depth; i++) {
        const M_NODE *const at = &search->nodes[search->path[i]];
        FAIL_IF(
            !M_PlayHolds(search, search->holds.holds + at->first, at->count),
            "the game quit during the run");
    }
    return OK;
}

// Plays the candidate's segment (the first request->segment holds), up to
// the limit, the game's end or a rise of the setbacks. With --minimize,
// only a rise of the setbacks or the game's end keeps the segment. A
// candidate that may survive keeps its state at the end of its segment in
// copy, when not null, and returns true in that snapshot.
static bool M_PlaySegment(
    const M_SEARCH *const search, const M_REQUEST *const request,
    const M_HOLD *const holds, SNAPSHOT_COPY *const copy,
    M_OUTCOME *const outcome)
{
    const RECORDER_GAME *const game = search->game;
    const bool minimize = search->args->minimize;
    *outcome = (M_OUTCOME) {};
    const int32_t setbacks = game->sample().setbacks;
    bool lost = false;
    for (int32_t i = 0; i < request->segment && !outcome->ended && !lost; i++) {
        const M_HOLD hold = holds[i];
        for (int32_t frame = 0; frame < hold.frames
             && outcome->frames < request->limit && !outcome->ended && !lost;
             frame++) {
            Bot_WriteInput(search->bot, hold.roles, frame, search->input);
            if (!game->tick(search->input)) {
                outcome->quit = true;
                return false;
            }
            const RECORDER_STATE state = game->sample();
            outcome->frames++;
            outcome->ended = state.ended;
            lost = state.setbacks > setbacks;
        }
    }
    outcome->score = game->sample().score;
    outcome->reached = search->goal->type != RECORDER_GOAL_FRAME
        && RecorderSession_Reached(search->session, search->goal);
    if (minimize ? !lost && !outcome->ended : lost || outcome->frames == 0) {
        return false;
    }
    if (copy != nullptr && Snapshot_Keep(copy)) {
        return true;
    }
    outcome->alive = true;
    return false;
}

// Plays one tail of count holds from the current state and returns how
// many frames of it survived before the game ended or a setback; never
// drops the candidate it is played for. Sets *quit when the game quit.
static int32_t M_PlayTail(
    const M_SEARCH *const search, const M_HOLD *const holds,
    const int32_t count, bool *const quit)
{
    const RECORDER_GAME *const game = search->game;
    const int32_t setbacks = game->sample().setbacks;
    int32_t length = 0;
    bool ended = false;
    bool lost = false;
    for (int32_t i = 0; i < count && !ended && !lost; i++) {
        const M_HOLD hold = holds[i];
        for (int32_t frame = 0; frame < hold.frames && !ended && !lost;
             frame++) {
            Bot_WriteInput(search->bot, hold.roles, frame, search->input);
            if (!game->tick(search->input)) {
                *quit = true;
                return length;
            }
            const RECORDER_STATE state = game->sample();
            length++;
            ended = state.ended;
            lost = state.setbacks > setbacks;
        }
    }
    return length;
}

#if SNAPSHOT_AVAILABLE
// Plays every tail of request in its own forked child of the copy, from
// the segment's end state, and returns the longest one survived. Leaks no
// process or descriptor: each child exits once it has written its length,
// and this waits for every one before returning.
static int32_t M_PlayTailsForked(
    const M_SEARCH *const search, const M_HOLD *const tails,
    const M_REQUEST *const request)
{
    int pipes[M_TAILS][2];
    pid_t pids[M_TAILS];
    const M_HOLD *at = tails;
    for (int32_t t = 0; t < request->tail_count; t++) {
        pids[t] = -1;
        if (pipe(pipes[t]) == 0) {
            const pid_t pid = fork();
            if (pid == 0) {
                close(pipes[t][0]);
                bool quit = false;
                const int32_t length =
                    M_PlayTail(search, at, request->tails[t], &quit);
                RecorderFd_WriteAll(pipes[t][1], &length, sizeof(length));
                _exit(0);
            }
            close(pipes[t][1]);
            if (pid > 0) {
                pids[t] = pid;
            } else {
                close(pipes[t][0]);
            }
        }
        at += request->tails[t];
    }
    int32_t best = 0;
    for (int32_t t = 0; t < request->tail_count; t++) {
        if (pids[t] < 0) {
            continue;
        }
        int32_t length = 0;
        if (RecorderFd_ReadAll(pipes[t][0], &length, sizeof(length))) {
            best = MAX(best, length);
        }
        close(pipes[t][0]);
        int status = 0;
        while (waitpid(pids[t], &status, 0) < 0 && errno == EINTR) {}
    }
    return best;
}
#endif

// Serves a request in a copy of a snapshot, which keeps the end of a path
// or of a candidate as a new snapshot.
static bool M_Serve(
    void *const context, const void *const request, const size_t size,
    SNAPSHOT_COPY *const copy)
{
    const M_SEARCH *const search = context;
    M_REQUEST header;
    memcpy(&header, request, sizeof(header));
    const M_HOLD *const holds =
        (const M_HOLD *)((const uint8_t *)request + sizeof(header));
    M_OUTCOME outcome = {};
    if (header.play == M_PLAY_PATH) {
        outcome.quit = !M_PlayHolds(search, holds, header.count);
        if (!outcome.quit && Snapshot_Keep(copy)) {
            return true;
        }
    } else {
        if (M_PlaySegment(search, &header, holds, copy, &outcome)) {
            return true;
        }
#if SNAPSHOT_AVAILABLE
        if (outcome.alive && !search->args->minimize) {
            outcome.tail =
                M_PlayTailsForked(search, holds + header.segment, &header);
        }
#endif
    }
    Snapshot_Reply(copy, &outcome, sizeof(outcome));
    return false;
}

// Closes the snapshot of node, unless it is the root's, and frees its slot.
static void M_Release(M_SEARCH *const search, const int32_t node)
{
    M_NODE *const nodes = search->nodes;
    const int32_t slot = nodes[node].slot;
    if (slot <= 0) {
        return;
    }
    Snapshot_Close(&search->slots[slot].snapshot);
    nodes[node].slot = -1;
    search->slots[slot] = search->slots[--search->slot_count];
    if (slot < search->slot_count) {
        nodes[search->slots[slot].node].slot = slot;
    }
}

static void M_Touch(M_SEARCH *const search, const int32_t node)
{
    search->slots[search->nodes[node].slot].used = ++search->clock;
}

// Gives node the snapshot, in place of the least recently used one other
// than the root's when every slot is taken.
static void M_Store(
    M_SEARCH *const search, const int32_t node, const SNAPSHOT snapshot)
{
    if (search->slot_count == M_SNAPSHOTS) {
        int32_t oldest = 1;
        for (int32_t i = 2; i < M_SNAPSHOTS; i++) {
            if (search->slots[i].used < search->slots[oldest].used) {
                oldest = i;
            }
        }
        M_Release(search, search->slots[oldest].node);
    }
    const int32_t slot = search->slot_count++;
    search->slots[slot] = (M_SLOT) {
        .snapshot = snapshot,
        .node = node,
        .used = ++search->clock,
    };
    search->nodes[node].slot = slot;
}

// Sends the request and its holds to the snapshot of node.
static RESULT M_Ask(
    M_SEARCH *const search, const int32_t node, const M_REQUEST *const request,
    const M_HOLD *const holds, M_OUTCOME *const outcome, SNAPSHOT *const kept)
{
    const size_t size =
        sizeof(*request) + (size_t)request->count * sizeof(*holds);
    uint8_t *const message = Mem_Alloc(size);
    memcpy(message, request, sizeof(*request));
    memcpy(
        message + sizeof(*request), holds,
        (size_t)request->count * sizeof(*holds));
    const RESULT result = Snapshot_Request(
        search->slots[search->nodes[node].slot].snapshot, message, size,
        outcome, sizeof(*outcome), kept);
    Mem_Free(message);
    return result;
}

// Gives node a snapshot, made by playing its run from the nearest node
// above it that has one.
static RESULT M_Reach(M_SEARCH *const search, const int32_t node)
{
    const M_NODE *const nodes = search->nodes;
    if (nodes[node].slot >= 0) {
        M_Touch(search, node);
        return OK;
    }
    int32_t from = node;
    while (nodes[from].slot < 0) {
        from = nodes[from].parent;
    }
    M_Touch(search, from);
    const int32_t depth = M_Path(search, node);
    search->request.count = 0;
    for (int32_t i = nodes[from].depth; i < depth; i++) {
        const M_NODE *const at = &nodes[search->path[i]];
        for (int32_t j = 0; j < at->count; j++) {
            M_AddHold(&search->request, search->holds.holds[at->first + j]);
        }
    }
    const M_REQUEST request = {
        .play = M_PLAY_PATH,
        .count = search->request.count,
    };
    M_OUTCOME outcome;
    SNAPSHOT kept;
    MUST(M_Ask(search, from, &request, search->request.holds, &outcome, &kept));
    FAIL_IF(outcome.quit, "the game quit during the run");
    M_Store(search, node, kept);
    return OK;
}

// Ranks a over b by score first, then by proven reach, and the shorter run
// first on a tie: the same score sooner is better, so a run gains nothing
// by waiting.
static bool M_Better(const M_NODE *const a, const M_NODE *const b)
{
    const int order = RecorderScore_Compare(a->score, b->score);
    if (order != 0) {
        return order > 0;
    }
    if (a->reach != b->reach) {
        return a->reach > b->reach;
    }
    return a->frames < b->frames;
}

static bool M_IsGoal(const M_SEARCH *const search, const M_NODE *const node)
{
    const RECORDER_GOAL *const goal = search->goal;
    const bool reached = goal->type == RECORDER_GOAL_FRAME
        ? node->frames >= goal->value
        : node->reached;
    return node->ended || node->frames >= search->game->max_frames || reached;
}

// Raises the reach of node and every node above it to at least reach.
static void M_Raise(M_SEARCH *const search, int32_t node, const int32_t reach)
{
    M_NODE *const nodes = search->nodes;
    for (; node >= 0 && nodes[node].reach < reach; node = nodes[node].parent) {
        nodes[node].reach = reach;
    }
}

// Adds the first frames of the candidate as the last child of parent,
// carrying the tail length that its segment's end survived, and returns its
// index.
static int32_t M_AddNode(
    M_SEARCH *const search, const int32_t parent,
    const M_OUTCOME *const outcome)
{
    const int32_t frames = outcome->frames;
    search->nodes = M_Grow(
        search->nodes, &search->node_capacity, search->node_count,
        sizeof(M_NODE));
    const int32_t index = search->node_count++;
    M_NODE *const nodes = search->nodes;
    M_NODE *const node = &nodes[index];
    *node = (M_NODE) {
        .parent = parent,
        .child = -1,
        .sibling = -1,
        .slot = -1,
        .first = search->holds.count,
        .frames = nodes[parent].frames + frames,
        .depth = nodes[parent].depth + 1,
        .tail = outcome->tail,
        .score = outcome->score,
        .ended = outcome->ended,
        .reached = outcome->reached,
    };
    node->reach = node->frames + node->tail;
    for (int32_t i = 0, left = frames; left > 0; i++) {
        M_HOLD hold = search->candidate.holds[i];
        hold.frames = MIN(hold.frames, left);
        left -= hold.frames;
        M_AddHold(&search->holds, hold);
        node->count++;
    }
    int32_t *link = &nodes[parent].child;
    while (*link >= 0) {
        link = &nodes[*link].sibling;
    }
    *link = index;
    M_Raise(search, parent, node->reach);
    if (M_Better(node, &nodes[search->best])) {
        search->best = index;
        search->stalled = search->evaluated;
        printf("best %d frames, score", node->frames);
        for (int32_t i = 0; i < node->score.count; i++) {
            printf(
                "%s%lld", i == 0 ? " " : "/", (long long)node->score.values[i]);
        }
        printf(", %d candidates\n", search->evaluated);
        fflush(stdout);
    }
    if (search->goal_node < 0 && M_IsGoal(search, node)) {
        search->goal_node = index;
    }
    return index;
}

// Plays the candidate after the run of parent, from the parent's snapshot
// or from a fresh start, and adds it as a child when it survives, or gives
// -1. Without a snapshot, each tail replays the parent and the segment
// again, from a fresh start, so both modes give the same result.
static RESULT M_Try(
    M_SEARCH *const search, const int32_t parent, int32_t *const child)
{
    *child = -1;
    M_REQUEST request = {
        .play = M_PLAY_CANDIDATE,
        .limit =
            MIN(search->args->minimize ? M_LOSING_SEGMENT : M_LONGEST_SEGMENT,
                search->game->max_frames - search->nodes[parent].frames),
        .segment = search->segment,
        .count = search->candidate.count,
        .tail_count = search->tail_count,
    };
    if (search->goal->type == RECORDER_GOAL_FRAME) {
        request.limit = MIN(
            request.limit, search->goal->value - search->nodes[parent].frames);
    }
    memcpy(request.tails, search->tails, sizeof(request.tails));
    M_OUTCOME outcome;
    SNAPSHOT kept = { .fd = -1 };
    if (search->forked) {
        MUST(M_Reach(search, parent));
        MUST(M_Ask(
            search, parent, &request, search->candidate.holds, &outcome,
            &kept));
    } else {
        MUST(M_Replay(search, parent));
        M_PlaySegment(
            search, &request, search->candidate.holds, nullptr, &outcome);
        if (outcome.alive && !search->args->minimize) {
            int32_t best = 0;
            int32_t offset = request.segment;
            for (int32_t t = 0; t < request.tail_count; t++) {
                if (t > 0) {
                    M_OUTCOME discard;
                    MUST(M_Replay(search, parent));
                    M_PlaySegment(
                        search, &request, search->candidate.holds, nullptr,
                        &discard);
                }
                bool quit = false;
                const int32_t length = M_PlayTail(
                    search, search->candidate.holds + offset, request.tails[t],
                    &quit);
                FAIL_IF(quit, "the game quit during the run");
                best = MAX(best, length);
                offset += request.tails[t];
            }
            outcome.tail = best;
        }
    }
    FAIL_IF(outcome.quit, "the game quit during the run");
    if (outcome.alive) {
        *child = M_AddNode(search, parent, &outcome);
        if (search->forked) {
            M_Store(search, *child, kept);
        }
    }
    return OK;
}

// Appends M_TAILS independent runs of search->horizon frames of random
// holds to the candidate, the tails a non-minimizing search reports (the
// longest survived) but never lets drop the candidate.
static void M_AppendTail(M_SEARCH *const search, const bool quiet)
{
    search->tail_count = 0;
    if (search->args->minimize) {
        return;
    }
    M_HOLDS *const candidate = &search->candidate;
    for (int32_t t = 0; t < M_TAILS; t++) {
        const int32_t start = candidate->count;
        for (int32_t frames = 0; frames < search->horizon;) {
            M_HOLD hold = M_RandomHold(search->bot, &search->rng, quiet);
            hold.frames = MIN(hold.frames, search->horizon - frames);
            frames += hold.frames;
            M_AddHold(candidate, hold);
        }
        search->tails[t] = candidate->count - start;
    }
    search->tail_count = M_TAILS;
}

// Fills the candidate with random holds of one segment, or of the longest
// segment with --minimize, then its tail.
static void M_Explore(M_SEARCH *const search, const bool quiet)
{
    M_HOLDS *const candidate = &search->candidate;
    const int32_t length =
        search->args->minimize ? M_LOSING_SEGMENT : M_SEGMENT_FRAMES;
    candidate->count = 0;
    for (int32_t frames = 0; frames < length;) {
        M_HOLD hold = M_RandomHold(search->bot, &search->rng, quiet);
        hold.frames = MIN(hold.frames, length - frames);
        frames += hold.frames;
        M_AddHold(candidate, hold);
    }
    search->segment = candidate->count;
    M_AppendTail(search, quiet);
}

// Fills the candidate with the holds of source, with one to three of them
// changed, lengthened, shortened, swapped with the next or replaced, then
// its tail.
static void M_Refine(
    M_SEARCH *const search, const int32_t source, const bool quiet)
{
    M_HOLDS *const candidate = &search->candidate;
    uint64_t *const rng = &search->rng;
    const M_NODE *const from = &search->nodes[source];
    candidate->count = 0;
    for (int32_t i = 0; i < from->count; i++) {
        M_AddHold(candidate, search->holds.holds[from->first + i]);
    }
    const int32_t changes = 1 + (int32_t)M_Random(rng, 3);
    for (int32_t i = 0; i < changes; i++) {
        M_HOLD *const holds = candidate->holds;
        const int32_t at = (int32_t)M_Random(rng, (uint32_t)candidate->count);
        switch (M_Random(rng, 5)) {
        case 0:
            holds[at].roles = M_RandomRoles(search->bot, rng, quiet);
            break;
        case 1:
            holds[at].frames *= 2;
            break;
        case 2:
            holds[at].frames /= 2;
            break;
        case 3:
            if (at + 1 < candidate->count) {
                const M_HOLD swap = holds[at];
                holds[at] = holds[at + 1];
                holds[at + 1] = swap;
            }
            break;
        default:
            holds[at] = M_RandomHold(search->bot, rng, quiet);
            break;
        }
        holds[at] = M_FitHold(search->bot, holds[at]);
    }
    search->segment = candidate->count;
    M_AppendTail(search, quiet);
}

// Returns the child of node with the best score, or -1 when it has none.
// Returns the child of node with the best score, live or not, or -1 when
// it has none.
static int32_t M_BestChild(const M_SEARCH *const search, const int32_t node)
{
    const M_NODE *const nodes = search->nodes;
    int32_t best = -1;
    for (int32_t at = nodes[node].child; at >= 0; at = nodes[at].sibling) {
        if (best < 0 || M_Better(&nodes[at], &nodes[best])) {
            best = at;
        }
    }
    return best;
}

// Returns the live (not exhausted) child of node with the best score,
// reach and run length, or -1 when it has none.
static int32_t M_BestLiveChild(const M_SEARCH *const search, const int32_t node)
{
    const M_NODE *const nodes = search->nodes;
    int32_t best = -1;
    for (int32_t at = nodes[node].child; at >= 0; at = nodes[at].sibling) {
        if (!nodes[at].exhausted
            && (best < 0 || M_Better(&nodes[at], &nodes[best]))) {
            best = at;
        }
    }
    return best;
}

// Descends to the node to expand next: one with few tries, else its best
// live child when that beats the node's own reach, else the node itself
// until its tries run out and the walk goes back up.
static int32_t M_Select(M_SEARCH *const search)
{
    M_NODE *const nodes = search->nodes;
    int32_t at = 0;
    while (true) {
        M_NODE *const node = &nodes[at];
        if (node->tries < M_BRANCHES_MIN) {
            return at;
        }
        const int32_t best = M_BestLiveChild(search, at);
        if (best >= 0 && nodes[best].reach >= node->frames + node->tail) {
            at = best;
            continue;
        }
        if (node->tries < M_BRANCHES) {
            return at;
        }
        node->exhausted = true;
        M_Release(search, at);
        if (at == 0) {
            return at;
        }
        at = node->parent;
    }
}

// Doubles the search's horizon, up to the --minimize segment, when the
// best node has not improved for M_STALL candidates, and lets every
// exhausted node retreat and widen again at the new horizon: a doom found
// at a shorter horizon stays valid (the node stays exhausted only once it
// widens again and still finds no child beating its tail), but a node that
// looked merely stalled gets retried at the longer one.
static void M_Deepen(M_SEARCH *const search)
{
    search->horizon = MIN(search->horizon * 2, M_LOSING_SEGMENT);
    search->stalled = search->evaluated;
    for (int32_t i = 0; i < search->node_count; i++) {
        if (search->nodes[i].exhausted) {
            search->nodes[i].exhausted = false;
            search->nodes[i].tries = M_BRANCHES_MIN;
        }
    }
}

// Plays one new segment at the node that M_Select gives, at random or
// refined from the node's best child.
static RESULT M_Expand(M_SEARCH *const search)
{
    if (search->evaluated - search->stalled >= M_STALL) {
        M_Deepen(search);
    }
    const int32_t node = M_Select(search);
    const int32_t source = M_BestChild(search, node);
    const bool quiet = search->nodes[node].tries < M_BRANCHES_MIN;
    if (search->nodes[node].tries % 2 == 0 || source < 0) {
        M_Explore(search, quiet);
    } else {
        M_Refine(search, source, quiet);
    }
    search->nodes[node].tries++;
    search->evaluated++;
    int32_t child;
    MUST(M_Try(search, node, &child));
    if (child < 0) {
        search->dead++;
    }
    return OK;
}

// Plays one random segment at the tip and moves the tip to it when it
// survives: minimize's search, whose segments keep only a rise of the
// setbacks.
static RESULT M_Descend(M_SEARCH *const search)
{
    M_Explore(search, false);
    search->evaluated++;
    int32_t child;
    MUST(M_Try(search, search->tip, &child));
    if (child < 0) {
        search->dead++;
    } else {
        M_Release(search, search->tip);
        search->tip = child;
    }
    return OK;
}

// Searches from the root, the session's current frame, and returns the
// node whose run to save.
static RESULT M_RunSearch(M_SEARCH *const search, int32_t *const result)
{
    const RECORDER_GAME *const game = search->game;
    const RECORDER_STATE state = game->sample();
    search->nodes = M_Grow(nullptr, &search->node_capacity, 0, sizeof(M_NODE));
    search->nodes[0] = (M_NODE) {
        .parent = -1,
        .child = -1,
        .sibling = -1,
        .slot = -1,
        .frames = RecorderSession_GetFrame(search->session),
        .score = state.score,
        .ended = state.ended,
        .reached = RecorderSession_Reached(search->session, search->goal),
    };
    search->node_count = 1;
    search->goal_node = M_IsGoal(search, &search->nodes[0]) ? 0 : -1;
    if (search->forked && search->goal_node < 0) {
        SNAPSHOT root;
        MUST(Snapshot_Start(&root, M_Serve, search));
        M_Store(search, 0, root);
    }
    const bool minimize = search->args->minimize;
    const int32_t budget = search->args->budget > 0 //
        ? search->args->budget
        : game->budget > 0 //
            ? game->budget
            : M_DEFAULT_BUDGET;
    while (search->goal_node < 0 && !search->nodes[0].exhausted
           && search->evaluated < budget) {
        MUST(minimize ? M_Descend(search) : M_Expand(search));
    }
    if (search->goal_node >= 0) {
        const M_NODE *const goal = &search->nodes[search->goal_node];
        *result = search->goal_node;
        if (goal->ended) {
            printf("the game ended\n");
        } else if (goal->frames >= game->max_frames) {
            printf("the run reached the frame cap\n");
        } else {
            printf("the run reached its goal\n");
        }
    } else if (search->nodes[0].exhausted) {
        *result = search->best;
        printf("every segment met a dead end\n");
    } else {
        *result = minimize ? search->tip : search->best;
        printf("the budget of %d candidates ran out\n", budget);
    }
    return OK;
}

// Plays the run of node on the session from the root, which keeps its
// presses.
static RESULT M_PlayRun(M_SEARCH *const search, const int32_t node)
{
    const int32_t depth = M_Path(search, node);
    for (int32_t i = 0; i < depth; i++) {
        const M_NODE *const at = &search->nodes[search->path[i]];
        for (int32_t j = 0; j < at->count; j++) {
            const M_HOLD hold = search->holds.holds[at->first + j];
            for (int32_t frame = 0; frame < hold.frames; frame++) {
                const uint32_t presses =
                    Bot_GetPresses(search->bot, hold.roles, frame);
                FAIL_IF(
                    !RecorderSession_Step(search->session, presses),
                    "the game quit during the run");
            }
        }
    }
    return OK;
}

static RESULT M_ParseYes(
    const RECORDER_PLAN_STEP *const step, const char *const key,
    bool *const out)
{
    const char *const text = RecorderPlan_GetKey(step, key);
    *out = text != nullptr && strcmp(text, "yes") == 0;
    FAIL_IF(
        text != nullptr && !*out && strcmp(text, "no") != 0,
        "%s takes yes or no, not %s", key, text);
    return OK;
}

static RESULT M_Parse(
    const RECORDER_PLAN_STEP *const step, const RECORDER_GAME *const game,
    ARENA *const arena, void **const args)
{
    M_ARGS *const search = Arena_AllocZ(arena, sizeof(*search));
    search->budget = -1;
    uint32_t value = 1;
    const char *const seed = RecorderPlan_GetKey(step, "seed");
    FAIL_IF(
        seed != nullptr && !Str_ParseU32(seed, &value), "bad seed %s", seed);
    search->seed = (int32_t)value;
    const char *const budget = RecorderPlan_GetKey(step, "budget");
    FAIL_IF(
        budget != nullptr && (!Str_ParseU32(budget, &value) || value == 0),
        "bad budget %s", budget);
    search->budget = budget != nullptr ? (int32_t)value : -1;
    MUST(M_ParseYes(step, "minimize", &search->minimize));
    MUST(M_ParseYes(step, "no-fork", &search->no_fork));
    *args = search;
    return OK;
}

static RESULT M_Play(
    RECORDER_SESSION *const session, const RECORDER_PLAN_STEP *const step,
    const void *const args)
{
    const M_ARGS *const search_args = args;
    const RECORDER_GAME *const game = RecorderSession_GetGame(session);
    M_SEARCH search = {
        .game = game,
        .args = search_args,
        .goal = &step->goal,
        .session = session,
        .bot = RecorderSession_GetBot(session),
        .rng = (uint64_t)search_args->seed,
        .horizon = M_HORIZON_INIT,
        .forked = SNAPSHOT_AVAILABLE && !search_args->no_fork,
        .input =
            Mem_AllocZ(game->input_schema->size * game->input_schema->players),
    };
    // Keeps the replays from repeating the first run's messages.
    const LOG_LEVEL level = Log_GetMinLevel();
    Log_SetMinLevel(LOG_LEVEL_ERROR);
    int32_t node;
    RESULT result = M_RunSearch(&search, &node);
    if (IS_OK(result) && !search.forked) {
        result = RecorderSession_Replay(session);
    }
    Log_SetMinLevel(level);
    if (IS_OK(result)) {
        printf(
            "searched %d candidates, %d of them dead\n", search.evaluated,
            search.dead);
        result = M_PlayRun(&search, node);
    }
    for (int32_t i = 0; i < search.slot_count; i++) {
        Snapshot_Close(&search.slots[i].snapshot);
    }
    if (search.forked) {
        Snapshot_Shutdown();
    }
    Mem_Free(search.holds.holds);
    Mem_Free(search.candidate.holds);
    Mem_Free(search.request.holds);
    Mem_Free(search.nodes);
    Mem_Free(search.path);
    Mem_Free(search.input);
    return result;
}

const RECORDER_STEP_KIND g_RecorderSearch = {
    .verb = "search",
    .goal = RECORDER_PART_OPTIONAL,
    .keys = m_Keys,
    .key_count = ARRAY_SIZE(m_Keys),
    .parse = M_Parse,
    .play = M_Play,
};
