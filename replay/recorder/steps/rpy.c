#include "replay/recorder.h"
#include "replay/recorder/steer.h"
#include "replay/recorder/steps.h"

#include "core/base/utils.h"

#include <stdio.h>

// Plays the game's own replay FILE live, `rpy FILE [until GOAL]`, from
// its first stage, steered to the replay's seeds (steer.h), as
// docs/REPLAY.md describes. Losing the last life fails.

static int32_t M_GetFirstStage(const RECORDER_REPLAY *const replay)
{
    for (int32_t s = 0; s < RECORDER_STAGES_MAX; s++) {
        if (replay->stages[s].present) {
            return s;
        }
    }
    return -1;
}

static RESULT M_Parse(
    const RECORDER_PLAN_STEP *const step, const RECORDER_GAME *const game,
    ARENA *const arena, void **const args)
{
    FAIL_IF(game->replay == nullptr, "%s plays no replays", game->program);
    const void *data = nullptr;
    size_t size = 0;
    MUST(RecorderPlan_ReadFile(step, step->arg, arena, &data, &size));
    RECORDER_REPLAY *const replay = Arena_AllocZ(arena, sizeof(*replay));
    replay->lives = -1;
    MUST(game->replay->load(data, size, arena, replay), "%s", step->arg);
    FAIL_IF(M_GetFirstStage(replay) < 0, "%s has no stages", step->arg);
    *args = replay;
    return OK;
}

static int32_t M_GetNextStage(
    const RECORDER_REPLAY *const replay, const int32_t slot)
{
    for (int32_t s = slot + 1; s < RECORDER_STAGES_MAX; s++) {
        if (replay->stages[s].present) {
            return s;
        }
    }
    return -1;
}

static uint32_t M_GetShoot(const RECORDER_SESSION *const session)
{
    return Bot_GetPresses(
        RecorderSession_GetBot(session), 1u << BOT_ROLE_shoot, 0);
}

// Gives the presses of the stage's next frame past the replay's: skip
// through a dialogue, else shoot.
static uint32_t M_GetIdlePresses(
    const RECORDER_SESSION *const session,
    const RECORDER_STAGE_STATE *const live)
{
    if (live->dialogue) {
        return RecorderSession_GetGame(session)->replay->skip;
    }
    return M_GetShoot(session);
}

typedef struct {
    RECORDER_SESSION *session;
    int32_t next;
    int32_t frames;
    // Holds shoot from delay for hold frames.
    int32_t delay;
    int32_t hold;
} M_HANDOVER;

// Tells the frame of a handover on which the next stage started, or -1,
// and the seed that it started on.
typedef struct {
    int32_t frame;
    uint16_t seed;
} M_ENTRY;

static bool M_HasEntered(const RECORDER_GAME *const game, const int32_t next)
{
    const RECORDER_STAGE_STATE live = game->replay->sample();
    return live.running && live.input_index <= 2
        && game->sample().stage == next;
}

static uint32_t M_GetHandoverPresses(const M_HANDOVER *const h, const int32_t k)
{
    const bool held = k >= h->delay && k < h->delay + h->hold;
    return held ? M_GetShoot(h->session) : 0;
}

static void M_ProbeEntry(void *const arg, void *const result)
{
    const M_HANDOVER *const h = arg;
    const RECORDER_GAME *const game = RecorderSession_GetGame(h->session);
    M_ENTRY *const entry = result;
    for (int32_t k = 0; k < h->frames && entry->frame < 0; k++) {
        RecorderSession_Step(h->session, M_GetHandoverPresses(h, k));
        if (M_HasEntered(game, h->next)) {
            *entry =
                (M_ENTRY) { .frame = k, .seed = game->replay->sample().seed };
        }
    }
}

static M_ENTRY M_FindEntry(M_HANDOVER *const h)
{
    M_ENTRY entry = { .frame = -1 };
    RecorderSteer_Probe(M_ProbeEntry, h, &entry, sizeof(entry));
    return entry;
}

// Plays from the end of a stage's presses into stage slot next: finds in
// forks a shoot hold whose handover starts it on the replay's seed, then
// plays it with the game's handover presses on the frame that it starts.
static void M_Handover(
    RECORDER_SESSION *const session, const RECORDER_REPLAY *const replay,
    const int32_t next)
{
    const RECORDER_GAME *const game = RecorderSession_GetGame(session);
    const RECORDER_REPLAY_STAGE *const stage = &replay->stages[next];
    M_HANDOVER h = { .session = session, .next = next, .frames = 600 };
    M_ENTRY entry = M_FindEntry(&h);
    const int32_t k_max = MAX(entry.frame >= 0 ? entry.frame : 300, 1);
    h.frames = k_max + 21;
    bool hit = false;
    // Waits delay frames, then holds shoot to the handover, which reaches
    // every frame up to k_max, then holds shoot from the first frame for
    // hold frames.
    for (int32_t i = 0; i <= 2 * (k_max + 2) + 1 && !hit; i++) {
        const bool delayed = i <= k_max + 2;
        h.delay = delayed ? i : 0;
        h.hold = delayed ? k_max + 20 : i - (k_max + 3);
        entry = M_FindEntry(&h);
        hit = entry.frame >= 0 && entry.seed == stage->seed;
    }
    if (!hit) {
        h.delay = 0;
        h.hold = 0;
    }
    printf(
        "stage %s: handover %s seed 0x%04x (delay %d, hold %d)\n",
        game->stages[next], hit ? "hit" : "missed", stage->seed, h.delay,
        h.hold);
    // The first recorded presses go in on the handover's frame, so that a
    // button that the replay holds from there is not pressed anew.
    const uint32_t first = stage->count > 1 ? stage->presses[1] : 0;
    for (int32_t k = 0; k < h.frames; k++) {
        uint32_t presses = M_GetHandoverPresses(&h, k);
        if (hit && k == entry.frame) {
            presses = first != 0 ? first : game->replay->skip;
            presses |= game->replay->handover(next);
        }
        RecorderSession_Step(session, presses);
        if (M_HasEntered(game, next)) {
            break;
        }
    }
}

// Checks the stage that has just started against the replay's.
static RESULT M_CheckStage(
    const RECORDER_SESSION *const session, const RECORDER_REPLAY *const replay,
    const int32_t slot, const RECORDER_STAGE_STATE *const live)
{
    const RECORDER_GAME *const game = RecorderSession_GetGame(session);
    const RECORDER_REPLAY_STAGE *const stage = &replay->stages[slot];
    FAIL_IF(!stage->present, "the replay has no stage %s", game->stages[slot]);
    printf(
        "stage %s at frame %d: seed 0x%04x, the replay's 0x%04x\n",
        game->stages[slot], RecorderSession_GetFrame(session), live->seed,
        stage->seed);
    FAIL_IF(
        live->seed != stage->seed,
        "stage %s started on seed 0x%04x, the replay's on 0x%04x",
        game->stages[slot], live->seed, stage->seed);
    return OK;
}

static RESULT M_Play(
    RECORDER_SESSION *const session, const RECORDER_PLAN_STEP *const step,
    const void *const args)
{
    const RECORDER_REPLAY *const replay = args;
    const RECORDER_GAME *const game = RecorderSession_GetGame(session);
    const RECORDER_REPLAY_HOOKS *const hooks = game->replay;
    const int32_t first = M_GetFirstStage(replay);
    RECORDER_STAGE_STATE live = hooks->sample();
    for (int32_t t = 0; !live.running && t < 600; t++) {
        FAIL_IF(!RecorderSession_Step(session, 0), "the game quit");
        live = hooks->sample();
    }
    RECORDER_STATE state = game->sample();
    FAIL_IF(
        !live.running || state.stage != first || live.input_index > 2,
        "rpy starts at the start of stage %s; enter it first (stage %d, "
        "frame %d)",
        game->stages[first], state.stage, live.input_index);
    FAIL_IF(
        replay->lives >= 0 && live.lives != replay->lives,
        "the replay starts with %d lives, the run with %d", replay->lives,
        live.lives);
    if (live.seed != replay->stages[first].seed) {
        MUST(RecorderSteer_ToSeed(session, replay->stages[first].seed));
    }
    int32_t current = -1;
    bool handed = false;
    while (!RecorderSession_Reached(session, &step->goal)) {
        state = game->sample();
        live = hooks->sample();
        if (live.cleared || state.ended) {
            return OK;
        }
        FAIL_IF(
            RecorderSession_GetFrame(session) >= game->max_frames,
            "the run reached %d frames first", game->max_frames);
        uint32_t presses = 0;
        if (live.running && state.stage >= 0
            && state.stage < RECORDER_STAGES_MAX) {
            if (state.stage != current && live.input_index <= 2) {
                current = state.stage;
                handed = false;
                MUST(M_CheckStage(session, replay, current, &live));
            }
        }
        if (live.running && state.stage == current) {
            const RECORDER_REPLAY_STAGE *const stage = &replay->stages[current];
            const int32_t index = live.input_index;
            const int32_t next = M_GetNextStage(replay, current);
            const bool in_replay = index >= 0 && index < stage->count;
            presses = M_GetIdlePresses(session, &live);
            if (in_replay) {
                presses = stage->presses[index];
            }
            const bool open =
                hooks->answer != nullptr && hooks->answer(next, &presses);
            if (!in_replay && !handed && !open) {
                handed = true;
                if (next >= 0 && hooks->handover != nullptr) {
                    M_Handover(session, replay, next);
                    continue;
                }
            }
        }
        FAIL_IF(!RecorderSession_Step(session, presses), "the game quit");
        live = hooks->sample();
        FAIL_IF(
            live.out_of_lives,
            "the run lost its last life at frame %d in stage %s",
            RecorderSession_GetFrame(session), game->stages[current]);
    }
    return OK;
}

const RECORDER_STEP_KIND g_RecorderRpy = {
    .verb = "rpy",
    .arg = RECORDER_PART_REQUIRED,
    .goal = RECORDER_PART_OPTIONAL,
    .parse = M_Parse,
    .play = M_Play,
};
