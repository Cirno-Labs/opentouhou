#include "replay/recorder/steer.h"

#include "replay/recorder/fd.h"
#include "replay/recorder/snapshot.h"

#include "core/base/memory.h"
#include "core/base/utils.h"

#include <stdio.h>
#include <string.h>
#if SNAPSHOT_AVAILABLE
    #include <sys/wait.h>
    #include <unistd.h>
#endif

// Gives the stage frames that a cycle looks ahead, the cycles tried
// before giving up and the most restart counts kept.
#define M_LOOKAHEAD 3000
#define M_COST_LOOKAHEAD 512
#define M_COST_PROBE_INTERVAL 16
#define M_CYCLES_MAX 400
#define M_COSTS_MAX 16
#define M_SEEDS 65536

static uint16_t (*m_Next)(uint16_t seed);
static int32_t m_Places[M_SEEDS];

// Numbers each seed by its place in the cycle from seed 0.
static void M_Number(const RECORDER_REPLAY_HOOKS *const hooks)
{
    if (m_Next == hooks->rng_next) {
        return;
    }
    uint16_t seed = 0;
    for (int32_t i = 0; i < M_SEEDS; i++) {
        m_Places[seed] = i;
        seed = hooks->rng_next(seed);
    }
    m_Next = hooks->rng_next;
}

static const RECORDER_REPLAY_HOOKS *M_GetHooks(const RECORDER_SESSION *s)
{
    return RecorderSession_GetGame(s)->replay;
}

static bool M_IsPlaying(const RECORDER_SESSION *const s)
{
    const RECORDER_STAGE_STATE live = M_GetHooks(s)->sample();
    return live.running && !live.out_of_lives;
}

typedef struct {
    RECORDER_SESSION *session;
    // Holds the presses and the frames held before the restart.
    uint32_t presses;
    int32_t idle;
} M_CYCLE;

// Gives what a restart drew: the draws from the quit to the stage's seed,
// or -1, and that seed.
typedef struct {
    int32_t to_seed;
    uint16_t seed;
    uint16_t rng_seed;
} M_RESTART;

static void M_ProbeRestart(void *const arg, void *const result)
{
    const M_CYCLE *const cycle = arg;
    RECORDER_SESSION *const s = cycle->session;
    const RECORDER_REPLAY_HOOKS *const hooks = M_GetHooks(s);
    M_RESTART *const restart = result;
    restart->to_seed = -1;
    RecorderSession_StepN(s, cycle->presses, cycle->idle);
    const uint16_t start = hooks->rng_seed();
    if (!M_IsPlaying(s) || !IS_OK(hooks->restart(s)) || !M_IsPlaying(s)) {
        return;
    }
    restart->seed = hooks->sample().seed;
    restart->rng_seed = hooks->rng_seed();
    restart->to_seed = RecorderSteer_GetDistance(s, start, restart->seed);
}

typedef struct {
    RECORDER_SESSION *session;
    uint32_t presses;
} M_IDLE;

// Measures the draws of the next frames holding the presses, each from
// here, or -1 from a frame that does not play on.
static void M_ProbeIdle(void *const arg, void *const result)
{
    const M_IDLE *const idle = arg;
    RECORDER_SESSION *const s = idle->session;
    const RECORDER_REPLAY_HOOKS *const hooks = M_GetHooks(s);
    int32_t *const draws = result;
    const uint16_t start = hooks->rng_seed();
    draws[0] = 0;
    for (int32_t f = 1; f <= M_LOOKAHEAD; f++) {
        bool alive = draws[f - 1] >= 0;
        alive = alive && RecorderSession_Step(s, idle->presses);
        alive = alive && M_IsPlaying(s);
        draws[f] =
            alive ? RecorderSteer_GetDistance(s, start, hooks->rng_seed()) : -1;
    }
}

// Holds the counts that a restart was seen to draw from the quit to the
// stage's seed: the count depends on the frame it quits on.
typedef struct {
    int32_t values[M_COSTS_MAX];
    int32_t count;
} M_COSTS;

static bool M_HasCost(const M_COSTS *const costs, const int32_t value)
{
    for (int32_t i = 0; i < costs->count; i++) {
        if (costs->values[i] == value) {
            return true;
        }
    }
    return false;
}

// Restarts in a fork after holding presses for idle frames, keeps the
// count that the restart drew and returns whether it landed on target.
static bool M_Lands(
    RECORDER_SESSION *const s, const uint32_t presses, const int32_t idle,
    const uint16_t target, M_COSTS *const costs)
{
    M_CYCLE cycle = { .session = s, .presses = presses, .idle = idle };
    M_RESTART restart = { .to_seed = -1 };
    RecorderSteer_Probe(M_ProbeRestart, &cycle, &restart, sizeof(restart));
    if (restart.to_seed < 0) {
        return false;
    }
    if (!M_HasCost(costs, restart.to_seed) && costs->count < M_COSTS_MAX) {
        costs->values[costs->count++] = restart.to_seed;
    }
    return restart.seed == target;
}

// Finds the frames of holding presses after which a restart lands on
// target, now draws away. Verifies known costs and learns new costs near
// the target in forks. Returns -1 when none do.
static int32_t M_FindLanding(
    RECORDER_SESSION *const s, const uint32_t presses, const int32_t now,
    const uint16_t target, M_COSTS *const costs, M_CYCLE *const prime)
{
    static int32_t draws[M_LOOKAHEAD + 1];
    M_IDLE idle = { .session = s, .presses = presses };
    if (!RecorderSteer_Probe(M_ProbeIdle, &idle, draws, sizeof(draws))) {
        return -1;
    }
    int32_t least_cost = costs->values[0];
    for (int32_t i = 1; i < costs->count; i++) {
        least_cost = MIN(least_cost, costs->values[i]);
    }
    int32_t most_draws = 0;
    int32_t next_cost_probe = 0;
    int32_t previous_draws = -1;
    M_COSTS discovered = {};
    for (int32_t f = 0; f <= M_LOOKAHEAD && draws[f] >= 0; f++) {
        const int32_t left = now - draws[f];
        const bool near_target =
            left >= 0 && left <= M_COST_LOOKAHEAD && f >= next_cost_probe;
        const bool discovered_match =
            draws[f] != previous_draws && M_HasCost(&discovered, left);
        if (M_HasCost(costs, left)) {
            if (M_Lands(s, presses, f, target, costs)) {
                return f;
            }
        } else if (near_target || discovered_match) {
            next_cost_probe = f + M_COST_PROBE_INTERVAL;
            if (M_Lands(s, presses, f, target, &discovered)) {
                return f;
            }
        }
        previous_draws = draws[f];
        if (draws[f] > most_draws && left >= least_cost) {
            most_draws = draws[f];
            prime->idle = f;
        }
    }
    return -1;
}

static bool M_IsBetterDistance(const int32_t distance, const int32_t before)
{
    return (distance % 2 == 0 && before % 2 != 0)
        || (distance % 2 == before % 2 && distance < before);
}

static int32_t M_DistanceToRestart(
    const M_COSTS *const costs, const int32_t now)
{
    int32_t distance = -1;
    for (int32_t i = 0; i < costs->count; i++) {
        const int32_t remaining = (now - costs->values[i] + M_SEEDS) % M_SEEDS;
        if (distance < 0 || M_IsBetterDistance(remaining, distance)) {
            distance = remaining;
        }
    }
    return distance;
}

// Restarts in forks after holding cycle's presses for its idle frames,
// and then for a frame less each, down to 7 frames less, until a restart
// leads into the stage. Keeps that count in cycle and what the restart
// drew in result; returns false when none does.
static bool M_FindRestart(M_CYCLE *const cycle, M_RESTART *const result)
{
    const int32_t last = MAX(cycle->idle - 7, 0);
    for (int32_t f = cycle->idle; f >= last; f--) {
        M_CYCLE probe = *cycle;
        probe.idle = f;
        M_RESTART restart = { .to_seed = -1 };
        const bool probed = RecorderSteer_Probe(
            M_ProbeRestart, &probe, &restart, sizeof(restart));
        if (probed && restart.to_seed >= 0) {
            cycle->idle = f;
            *result = restart;
            return true;
        }
    }
    return false;
}

// Ranks the live generator after startup: the saved stage seed can be
// behind it. Keeps an exact landing before considering another restart.
static M_CYCLE M_FindPrime(
    RECORDER_SESSION *const s, const M_CYCLE *const candidates,
    const size_t count, const uint16_t target, const M_COSTS *const costs)
{
    M_CYCLE best = { .session = s, .idle = -1 };
    int32_t distance = M_DistanceToRestart(
        costs, RecorderSteer_GetDistance(s, M_GetHooks(s)->rng_seed(), target));
    for (size_t i = 0; i < count; i++) {
        M_CYCLE candidate = candidates[i];
        if (candidate.idle < 0) {
            continue;
        }
        M_RESTART restart = { .to_seed = -1 };
        if (!M_FindRestart(&candidate, &restart)) {
            continue;
        }
        if (restart.seed == target) {
            return candidate;
        }
        const int32_t remaining = M_DistanceToRestart(
            costs, RecorderSteer_GetDistance(s, restart.rng_seed, target));
        if (M_IsBetterDistance(remaining, distance)) {
            distance = remaining;
            best = candidate;
        }
    }
    return best;
}

int32_t RecorderSteer_GetDistance(
    const RECORDER_SESSION *const s, const uint16_t a, const uint16_t b)
{
    M_Number(M_GetHooks(s));
    return (m_Places[b] - m_Places[a] + M_SEEDS) % M_SEEDS;
}

bool RecorderSteer_Probe(
    void (*const probe [[maybe_unused]])(void *arg, void *result),
    void *const arg [[maybe_unused]], void *const result [[maybe_unused]],
    const size_t size [[maybe_unused]])
{
#if SNAPSHOT_AVAILABLE
    fflush(stdout);
    int pipes[2] = { -1, -1 };
    if (pipe(pipes) != 0) {
        return false;
    }
    const pid_t pid = fork();
    if (pid == 0) {
        close(pipes[0]);
        probe(arg, result);
        RecorderFd_WriteAll(pipes[1], result, size);
        close(pipes[1]);
        _exit(0);
    }
    close(pipes[1]);
    bool read_back = false;
    if (pid > 0) {
        uint8_t *const buffer = Mem_AllocArr(size, 1);
        read_back = RecorderFd_ReadAll(pipes[0], buffer, size);
        if (read_back) {
            memcpy(result, buffer, size);
        }
        Mem_Free(buffer);
        waitpid(pid, nullptr, 0);
    }
    close(pipes[0]);
    return read_back;
#else
    return false;
#endif
}

typedef struct {
    RECORDER_SESSION *session;
    int32_t way;
} M_FLIP;

// Gives the draws from here to the seed of the stage that a flip by the
// way starts, or -1.
static void M_ProbeFlip(void *const arg, void *const result)
{
    const M_FLIP *const flip = arg;
    const RECORDER_REPLAY_HOOKS *const hooks = M_GetHooks(flip->session);
    const uint16_t start = hooks->rng_seed();
    int32_t *const draws = result;
    *draws = -1;
    if (IS_OK(hooks->flip(flip->session, flip->way))) {
        const uint16_t seed = hooks->sample().seed;
        *draws = RecorderSteer_GetDistance(flip->session, start, seed);
    }
}

// Flips the parity of the restarts' landings: plays the first way whose
// draws to the next stage's seed differ in parity from a restart's.
static RESULT M_Flip(RECORDER_SESSION *const s, const int32_t restart)
{
    const RECORDER_REPLAY_HOOKS *const hooks = M_GetHooks(s);
    for (int32_t way = 0; way < hooks->flip_ways; way++) {
        M_FLIP flip = { .session = s, .way = way };
        int32_t draws = -1;
        RecorderSteer_Probe(M_ProbeFlip, &flip, &draws, sizeof(draws));
        if (draws >= 0 && (draws - restart) % 2 != 0) {
            printf("flipping the parity by way %d\n", way);
            return hooks->flip(s, way);
        }
    }
    return FAIL("no way of the flip changes the parity");
}

// A restart draws one of a few counts, by the frame it quits on, and
// holding presses in the stage draws counts that a fork measures ahead.
// Each cycle looks for the frames of a hold after which a restart lands
// on target, verified in a fork, and otherwise idles a few frames and
// restarts, which moves the generator on. Where no restart can land on
// target's parity, the game's flip hook flips it.
RESULT RecorderSteer_ToSeed(RECORDER_SESSION *const s, const uint16_t target)
{
    const RECORDER_REPLAY_HOOKS *const hooks = M_GetHooks(s);
    const BOT *const bot = RecorderSession_GetBot(s);
    FAIL_IF(!SNAPSHOT_AVAILABLE, "steering a seed needs fork");
    // Each hold draws its own counts; moving ones change the parity.
    const uint32_t shoot = Bot_GetPresses(bot, 1u << BOT_ROLE_shoot, 0);
    const uint32_t holds[] = {
        0,
        shoot,
        shoot | Bot_GetPresses(bot, 1u << BOT_ROLE_focus, 0),
        shoot | Bot_GetPresses(bot, 1u << BOT_ROLE_left, 0),
        shoot | Bot_GetPresses(bot, 1u << BOT_ROLE_right, 0),
    };
    M_COSTS costs = {};
    int32_t flips = 0;
    for (int32_t cycle = 0; cycle < M_CYCLES_MAX; cycle++) {
        if (hooks->sample().seed == target) {
            printf("steered to 0x%04x in %d cycles\n", target, cycle);
            return OK;
        }
        int32_t idle = -1;
        for (int32_t f = 0; f < 8; f++) {
            if (M_Lands(s, 0, f, target, &costs) && idle < 0) {
                idle = f;
            }
        }
        FAIL_IF(costs.count == 0, "a restart did not lead into the stage");
        const int32_t now =
            RecorderSteer_GetDistance(s, hooks->rng_seed(), target);
        bool odd = true;
        for (int32_t i = 0; i < costs.count; i++) {
            odd = odd && (now - costs.values[i]) % 2 != 0;
        }
        if (odd && hooks->flip != nullptr) {
            FAIL_IF(flips >= 4, "%d flips kept the parity", flips);
            MUST(M_Flip(s, costs.values[0]));
            flips++;
            continue;
        }
        uint32_t presses = 0;
        M_CYCLE primes[ARRAY_SIZE(holds)] = {};
        for (size_t i = 0; i < ARRAY_SIZE(holds) && idle < 0; i++) {
            presses = holds[i];
            primes[i] = (M_CYCLE) {
                .session = s,
                .presses = presses,
                .idle = -1,
            };
            idle = M_FindLanding(s, presses, now, target, &costs, &primes[i]);
        }
        if (idle < 0) {
            const M_CYCLE prime =
                M_FindPrime(s, primes, ARRAY_SIZE(primes), target, &costs);
            presses = prime.idle >= 0 ? prime.presses : 0;
            idle = prime.idle >= 0 ? prime.idle : 1 + cycle % 7;
        }
        M_CYCLE commit = { .session = s, .presses = presses, .idle = idle };
        M_RESTART restart = { .to_seed = -1 };
        FAIL_IF(
            !M_FindRestart(&commit, &restart),
            "no restart of cycle %d led into the stage", cycle);
        idle = commit.idle;
        printf("cycle %d: hold 0x%x %d frames\n", cycle, presses, idle);
        RecorderSession_StepN(s, presses, idle);
        MUST(hooks->restart(s));
    }
    FAIL_IF(
        hooks->sample().seed != target, "the seed did not reach 0x%04x",
        target);
    return OK;
}
