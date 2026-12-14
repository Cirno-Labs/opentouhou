#include "th09/buttons.h"
#include "th09/enemy/pool.h"
#include "th09/game_time.h"
#include "th09/gui.h"
#include "th09/player.h"
#include "th09/playfield.h"
#include "th09/session.h"

#include "core/base/assert.h"
#include "stg/random.h"
#include "stg/timer.h"

#include <string.h>

// Plays a side for the CPU: it moves to the first spot, by its region of
// the play area, that no threat touches, else towards a drop or the enemy
// to shoot, and bombs, focuses and charges by its level's timers.

#define M_HISTORY_COUNT 8
#define M_REGION_COUNT 12
#define M_ORDER_COUNT 10
#define M_TIER_COUNT 3
#define M_SIDESTEP_FRAMES 8
#define M_LEVEL_COUNT 71
// The other side's idle combo frames up to which the guard counts, and
// past which a CPU done dodging dodges again.
#define M_GUARD_IDLE_FRAMES 360
#define M_DODGE_IDLE_FRAMES 300
// The frames between taps of shoot while enemies are out, and otherwise.
#define M_FIRE_FRAMES 10
#define M_FIRE_FRAMES_IDLE 30
// The spirits on the side from which the CPU focuses.
#define M_FOCUS_SPIRITS 4

// The direction 0 to 8 of PLAYER's move, by bit 0x10 up to 0x80 of the
// buttons, as M_Delta reads them.
#define M_UP BUTTONS_MASK_up
#define M_DOWN BUTTONS_MASK_down
#define M_LEFT BUTTONS_MASK_left
#define M_RIGHT BUTTONS_MASK_right

// A level of the CPU, by the session's CPU level. Each timer's seconds are
// by the lives left: 10 and up, 2 and up, then fewer.
typedef struct {
    // How long the CPU bombs or releases its charge when no spot is clear.
    // In the extra it is invulnerable meanwhile, and the other side shows
    // the countdown.
    int32_t guard_seconds[3];
    // How long it dodges, before it only heads for its target.
    int32_t dodge_seconds[3];
    int32_t rank; // the session's CPU rank
} M_LEVEL;

typedef struct {
    TIMER frames; // the frames played; spaces out the taps of shoot
    // Set while the gauge has reached release: shoot is held to charge.
    bool charging;
    // The buttons of the last directions, newest first; steps only moves
    // on while no sidestep runs.
    uint16_t moves[M_HISTORY_COUNT];
    uint16_t steps[M_HISTORY_COUNT];
    int32_t sidestep; // frames left of a sidestep
    int32_t direction; // of the last frame
    float release; // the gauge that the charge is released at
    TIMER guard;
    TIMER dodge;
    bool guard_over;
    bool dodge_over;
} M_CPU;

static const uint16_t m_Buttons[9] = {
    0,
    M_UP,
    M_DOWN,
    M_LEFT,
    M_RIGHT,
    M_UP | M_LEFT,
    M_UP | M_RIGHT,
    M_DOWN | M_LEFT,
    M_DOWN | M_RIGHT,
};

// The two sidesteps of each direction, which the CPU draws between.
static const int32_t m_Sidesteps[2][9] = {
    { 0, 3, 4, 2, 2, 6, 5, 8, 7 },
    { 0, 4, 3, 1, 1, 7, 8, 5, 6 },
};

// The directions tried, in order, by region: four columns at x -96, 0 and
// 96, in three rows above y 192, above 288 and below. Column 1 takes the
// last direction.
static const int32_t m_Orders[M_REGION_COUNT][M_ORDER_COUNT] = {
    { 0, 0, 4, 6, 8, 1, 5, 3, 7, 2 }, { 0, 0, 1, 6, 5, 4, 3, 8, 7, 2 },
    { 0, 0, 1, 5, 6, 3, 4, 7, 8, 2 }, { 0, 0, 3, 5, 7, 1, 6, 4, 8, 2 },
    { 0, 0, 4, 8, 6, 2, 7, 3, 5, 1 }, { 0, 0, 4, 3, 2, 8, 7, 6, 5, 1 },
    { 0, 0, 3, 4, 2, 7, 8, 5, 6, 1 }, { 0, 0, 3, 7, 5, 2, 8, 4, 6, 1 },
    { 0, 0, 4, 8, 8, 2, 7, 3, 7, 2 }, { 0, 0, 4, 3, 2, 8, 7, 8, 7, 2 },
    { 0, 0, 3, 4, 2, 7, 8, 7, 8, 2 }, { 0, 0, 3, 7, 7, 2, 8, 4, 8, 2 },
};

// Levels 0 to 59 are the matches' and the story's by difficulty, 60 holds
// on for good, and 61 to 70 are the extra's.
static const M_LEVEL m_Levels[M_LEVEL_COUNT] = {
    { { 0, 0, 0 }, { 0, 5, 10 }, 3 },
    { { 0, 0, 0 }, { 0, 6, 10 }, 3 },
    { { 0, 0, 0 }, { 0, 7, 15 }, 3 },
    { { 0, 0, 0 }, { 0, 8, 15 }, 3 },
    { { 0, 0, 0 }, { 0, 9, 15 }, 3 },
    { { 0, 0, 10 }, { 0, 10, 10 }, 3 },
    { { 0, 0, 10 }, { 0, 10, 10 }, 3 },
    { { 0, 0, 10 }, { 0, 10, 15 }, 3 },
    { { 0, 0, 10 }, { 0, 15, 15 }, 3 },
    { { 0, 0, 10 }, { 0, 15, 20 }, 3 },
    { { 10, 5, 10 }, { 5, 10, 10 }, 2 },
    { { 10, 5, 10 }, { 5, 10, 10 }, 2 },
    { { 10, 5, 10 }, { 5, 10, 15 }, 2 },
    { { 10, 5, 10 }, { 5, 15, 15 }, 2 },
    { { 10, 5, 10 }, { 5, 15, 20 }, 2 },
    { { 10, 5, 15 }, { 5, 10, 10 }, 2 },
    { { 10, 5, 15 }, { 5, 10, 10 }, 2 },
    { { 10, 5, 15 }, { 5, 10, 15 }, 2 },
    { { 10, 5, 15 }, { 5, 15, 15 }, 2 },
    { { 10, 5, 15 }, { 5, 15, 20 }, 2 },
    { { 15, 10, 20 }, { 25, 10, 20 }, 1 },
    { { 15, 10, 20 }, { 30, 10, 20 }, 1 },
    { { 15, 10, 20 }, { 30, 10, 25 }, 1 },
    { { 15, 10, 20 }, { 30, 15, 25 }, 1 },
    { { 15, 10, 20 }, { 30, 15, 30 }, 1 },
    { { 20, 10, 20 }, { 25, 10, 20 }, 1 },
    { { 20, 10, 20 }, { 30, 10, 20 }, 1 },
    { { 20, 10, 20 }, { 30, 10, 25 }, 1 },
    { { 20, 10, 20 }, { 30, 15, 25 }, 1 },
    { { 20, 10, 20 }, { 30, 15, 30 }, 1 },
    { { 20, 15, 30 }, { 25, 10, 20 }, 0 },
    { { 20, 15, 30 }, { 30, 10, 20 }, 0 },
    { { 20, 15, 30 }, { 30, 10, 25 }, 0 },
    { { 20, 15, 30 }, { 30, 15, 25 }, 0 },
    { { 20, 15, 30 }, { 30, 15, 30 }, 0 },
    { { 20, 15, 30 }, { 25, 20, 20 }, 0 },
    { { 20, 15, 30 }, { 30, 20, 20 }, 0 },
    { { 20, 15, 30 }, { 30, 20, 25 }, 0 },
    { { 20, 15, 30 }, { 30, 25, 25 }, 0 },
    { { 20, 15, 30 }, { 30, 25, 30 }, 0 },
    { { 30, 20, 50 }, { 25, 10, 20 }, 0 },
    { { 30, 20, 50 }, { 30, 10, 20 }, 0 },
    { { 30, 20, 50 }, { 30, 10, 25 }, 0 },
    { { 30, 20, 50 }, { 30, 10, 25 }, 0 },
    { { 30, 20, 50 }, { 30, 10, 30 }, 0 },
    { { 30, 20, 60 }, { 25, 10, 20 }, 0 },
    { { 30, 20, 60 }, { 30, 10, 20 }, 0 },
    { { 30, 20, 60 }, { 30, 10, 25 }, 0 },
    { { 30, 20, 60 }, { 30, 10, 25 }, 0 },
    { { 30, 20, 60 }, { 30, 10, 30 }, 0 },
    { { 40, 20, 60 }, { 25, 10, 20 }, 0 },
    { { 40, 20, 60 }, { 30, 10, 20 }, 0 },
    { { 40, 20, 70 }, { 30, 10, 20 }, 0 },
    { { 40, 20, 70 }, { 30, 10, 20 }, 0 },
    { { 40, 20, 70 }, { 30, 10, 20 }, 0 },
    { { 50, 20, 80 }, { 25, 10, 20 }, 0 },
    { { 50, 20, 90 }, { 30, 10, 20 }, 0 },
    { { 50, 20, 100 }, { 30, 10, 20 }, 0 },
    { { 50, 20, 110 }, { 30, 10, 20 }, 0 },
    { { 50, 20, 120 }, { 30, 10, 20 }, 0 },
    { { 9999999, 9999999, 9999999 }, { 9999999, 9999999, 9999999 }, 0 },
    { { 20, 30, 20 }, { 20, 20, 0 }, 0 },
    { { 20, 30, 22 }, { 20, 20, 0 }, 0 },
    { { 20, 30, 24 }, { 23, 20, 0 }, 0 },
    { { 25, 30, 26 }, { 23, 25, 0 }, 0 },
    { { 40, 30, 28 }, { 25, 25, 0 }, 0 },
    { { 45, 30, 40 }, { 25, 10, 0 }, 0 },
    { { 50, 30, 45 }, { 10, 10, 0 }, 0 },
    { { 60, 30, 50 }, { 10, 10, 0 }, 0 },
    { { 70, 30, 55 }, { 10, 15, 0 }, 0 },
    { { 70, 30, 120 }, { 10, 15, 0 }, 0 },
};

// The boxes tested around each spot, widest first, and how far the circles
// grow for each; the last box is the hitbox.
static const VEC3 m_Sizes[M_TIER_COUNT - 1] = {
    { 28.0f, 28.0f, 0.0f },
    { 10.0f, 10.0f, 0.0f },
};

static const float m_Margins[M_TIER_COUNT] = { 48.0f, 16.0f, 0.0f };

static M_CPU m_Cpus[2];

static const M_LEVEL *M_GetLevel(const SIDE_ID side)
{
    const int32_t level = g_Session->story.cpu_levels[side];
    ASSERT(level >= 0 && level < M_LEVEL_COUNT);
    return &m_Levels[level];
}

// Returns the timer's seconds by the player's lives.
static int32_t M_GetSeconds(const int32_t seconds[3], const int32_t lives)
{
    if (lives >= 10) {
        return seconds[0];
    }
    return lives >= 2 ? seconds[1] : seconds[2];
}

static bool M_HasTickedEvery(const TIMER *const timer, const int32_t frames)
{
    return Timer_HasTicked(timer) && timer->current % frames == 0;
}

// Returns the move of direction, as the player's own but without its
// angle.
static VEC3 M_Delta(
    const PLAYER *const player, const int32_t direction, const bool focused)
{
    const SHOT_TYPE *const shot_type = player->shot_type;
    const float speed = focused ? shot_type->speed_focused : shot_type->speed;
    const float diagonal =
        focused ? shot_type->speed_diagonal_focused : shot_type->speed_diagonal;
    VEC3 delta = {};
    switch (direction) {
    case 1:
        delta.y = -speed;
        break;
    case 2:
        delta.y = speed;
        break;
    case 3:
        delta.x = -speed;
        break;
    case 4:
        delta.x = speed;
        break;
    case 5:
        delta.x = -diagonal;
        delta.y = -diagonal;
        break;
    case 6:
        delta.x = diagonal;
        delta.y = -diagonal;
        break;
    case 7:
        delta.x = -diagonal;
        delta.y = diagonal;
        break;
    case 8:
        delta.x = diagonal;
        delta.y = diagonal;
        break;
    default:
        break;
    }
    delta.x *= player->move.frame_scale_x * player->move.character_scale_x;
    delta.y *= player->move.frame_scale_y * player->move.character_scale_y;
    return delta;
}

static float M_Clamp(const float value, const float min, const float size)
{
    if (value < min) {
        return min;
    }
    return value > size + min ? size + min : value;
}

// Returns where a move of direction takes side's player, in the play area.
static VEC3 M_Spot(
    const SIDE_ID side, const int32_t direction, const bool focused)
{
    const PLAYER *const player = &g_Players[side];
    const VEC3 delta = M_Delta(player, direction, focused);
    const PLAY_RECT area = g_Playfield->player_area;
    VEC3 spot = player->pos;
    spot.x = M_Clamp(spot.x + delta.x, area.x, area.width);
    spot.y = M_Clamp(spot.y + delta.y, area.y, area.height);
    return spot;
}

// Returns whether the spot of direction is clear with a size box, the
// circles grown by margin.
static bool M_IsClearWith(
    const SIDE_ID side, const int32_t direction, const bool focused,
    const VEC3 size, const float margin)
{
    const VEC3 spot = M_Spot(side, direction, focused);
    return !Player_CheckThreatsAt(side, spot, size, margin);
}

static VEC3 M_GetSize(const SIDE_ID side, const int32_t tier)
{
    if (tier == M_TIER_COUNT - 1) {
        return g_Players[side].box.hitbox_size;
    }
    return m_Sizes[tier];
}

// Returns whether the spot of direction is clear with the box of tier.
static bool M_IsClear(
    const SIDE_ID side, const int32_t direction, const bool focused,
    const int32_t tier)
{
    const VEC3 size = M_GetSize(side, tier);
    return M_IsClearWith(side, direction, focused, size, m_Margins[tier]);
}

static int32_t M_GetRegion(const VEC3 pos)
{
    int32_t region = 3;
    if (pos.x < -96.0f) {
        region = 0;
    } else if (pos.x < 0.0f) {
        region = 1;
    } else if (pos.x < 96.0f) {
        region = 2;
    }
    if (pos.y < 288.0f) {
        region += 4;
    }
    if (pos.y < 192.0f) {
        region += 4;
    }
    return region;
}

// Counts the guard while the other side's combo has been idle for at most
// M_GUARD_IDLE_FRAMES, then the dodge. The extra holds the player invulnerable
// for the guard and shows its countdown on the other side.
static void M_UpdateTimers(
    M_CPU *const cpu, const SIDE_ID side, const M_LEVEL *const level,
    const bool extra)
{
    const SIDE_ID other = (SIDE_ID)(1 - side);
    const PLAYER *const player = &g_Players[side];
    const float speed = GameTime_GetSpeed();
    if (!cpu->guard_over) {
        if (!g_Session->match.frozen[side]
            && g_Players[other].combo.idle_frames <= M_GUARD_IDLE_FRAMES) {
            Timer_TickAt(&cpu->guard, speed);
        }
        const int32_t limit =
            M_GetSeconds(level->guard_seconds, player->state.lives);
        if (extra && player->state.value != PLAYER_RESPAWNING) {
            Player_SetInvulnerable(side, 2);
        }
        if (cpu->guard.current / 60 >= limit) {
            cpu->guard_over = true;
            if (extra) {
                Gui_ShowCpuReady(other);
                Gui_SetCpuTimer(other, -1);
            }
        }
    } else if (!cpu->dodge_over) {
        Timer_TickAt(&cpu->dodge, speed);
        const int32_t limit =
            M_GetSeconds(level->dodge_seconds, player->state.lives);
        if (cpu->dodge.current / 60 >= limit) {
            cpu->dodge_over = true;
        }
    }
}

// Looks for a clear spot: the sidestep's first, then by the region's
// order with ever smaller boxes, unfocused at last. Returns the tier of
// the box that was clear, or -1 with direction at the last one tried.
static int32_t M_FindSpot(
    M_CPU *const cpu, const SIDE_ID side, PLAYER_INPUT *const input,
    int32_t *const direction)
{
    bool focused = (input->held & BUTTONS_MASK_focus) != 0;
    if (cpu->sidestep != 0) {
        cpu->sidestep--;
        for (int32_t tier = 0; tier < 2; tier++) {
            *direction = cpu->direction;
            if (M_IsClear(side, *direction, focused, tier)) {
                return tier;
            }
        }
    }
    int32_t order[M_ORDER_COUNT] = {};
    memcpy(order, m_Orders[M_GetRegion(g_Players[side].pos)], sizeof(order));
    order[1] = cpu->direction;
    while (true) {
        for (int32_t tier = 0; tier < M_TIER_COUNT; tier++) {
            for (int32_t i = tier; i < M_ORDER_COUNT; i++) {
                *direction = order[i];
                if (M_IsClear(side, *direction, focused, tier)) {
                    return tier;
                }
            }
        }
        if (!focused) {
            return -1;
        }
        input->held &= (uint16_t)~BUTTONS_MASK_focus;
        focused = false;
    }
}

// Sidesteps when the last six moves went one way, if the sidestep is
// clear with the next smaller box.
static int32_t M_Sidestep(
    M_CPU *const cpu, const SIDE_ID side, const bool focused,
    const int32_t direction, int32_t tier)
{
    for (int32_t i = 1; i < 6; i++) {
        if (cpu->steps[i] != cpu->steps[0]) {
            return direction;
        }
    }
    const int32_t sidestep = m_Sidesteps[Random_U16InRange(2)][direction];
    if (tier < M_TIER_COUNT - 1) {
        tier++;
    }
    if (!M_IsClear(side, sidestep, focused, tier)) {
        return direction;
    }
    cpu->sidestep = M_SIDESTEP_FRAMES;
    return sidestep;
}

// Returns where the CPU heads with nothing to dodge: the drop, else 128
// below the enemy to shoot, or at y 400 for a boss of level 3 or an item
// carrier. x is -1000 for nowhere. Moving back and forth mirrors x and
// draws a new y.
static VEC3 M_GetTarget(const M_CPU *const cpu, const SIDE_ID side)
{
    const PLAYER *const player = &g_Players[side];
    const ENEMY_POOL *const pool = &g_EnemyPools[side];
    VEC3 target = { -1000.0f, 0.0f, 0.0f };
    if (player->drop_x > -999.0f) {
        target.x = player->drop_x;
        target.y = player->drop_y;
    } else if (pool->target != nullptr) {
        const ENEMY *const enemy = pool->target;
        target = enemy->move.pos;
        target.y += 128.0f;
        if (enemy->flags.attack_level == 3 || enemy->flags.item_carrier) {
            target.y = 400.0f;
        }
    } else if (pool->first != nullptr) {
        target = pool->first->move.pos;
        target.y += 128.0f;
    }
    const uint16_t *const moves = cpu->moves;
    if (moves[0] == moves[2] && moves[1] == moves[3] && moves[0] != moves[1]) {
        target.x = -target.x;
        target.y = Random_F32InRange(448.0f);
    }
    return target;
}

// Returns the buttons that head for the target: diagonally across, up
// while it is above and the player is below y 48, if that spot is clear
// with the second box, ungrown; else those of direction.
static uint16_t M_HeadFor(
    const SIDE_ID side, const bool focused, const int32_t direction,
    const VEC3 target)
{
    if (target.x <= -999.0f || target.y >= 448.0f) {
        return m_Buttons[direction];
    }
    const VEC3 pos = g_Players[side].pos;
    const bool up = target.y + 6.0f < pos.y && pos.y > 48.0f;
    int32_t toward = 0;
    // To the right, the original tests the spot of direction, not of the
    // diagonal.
    int32_t tested = direction;
    if (target.x + 6.0f < pos.x) {
        toward = up ? 5 : 7;
        tested = toward;
    } else if (target.x - 6.0f > pos.x) {
        toward = up ? 6 : 8;
    } else {
        return m_Buttons[direction];
    }
    const bool clear = M_IsClearWith(side, tested, focused, m_Sizes[1], 0.0f);
    return clear ? m_Buttons[toward] : m_Buttons[direction];
}

static void M_Init(const SIDE_ID side)
{
    ASSERT(side == SIDE_P1 || side == SIDE_P2);
    memset(&m_Cpus[side], 0, sizeof(m_Cpus[side]));
}

static void M_Reset(const SIDE_ID side)
{
    ASSERT(side == SIDE_P1 || side == SIDE_P2);
    M_CPU *const cpu = &m_Cpus[side];
    Timer_Set(&cpu->guard, 0);
    Timer_Set(&cpu->dodge, 0);
    cpu->guard_over = false;
    cpu->dodge_over = false;
}

static void M_Start(const SIDE_ID side, const float release)
{
    ASSERT(side == SIDE_P1 || side == SIDE_P2);
    m_Cpus[side].release = release;
    M_Reset(side);
}

// Bombs, or releases a ready charge, when no spot is clear, until the
// guard is over. Returns whether it released, which ends the frame.
static bool M_Defend(
    M_CPU *const cpu, const SIDE_ID side, PLAYER_INPUT *const input)
{
    const PLAYER *const player = &g_Players[side];
    if (cpu->guard_over || player->state.value != PLAYER_ALIVE
        || player->state.release_guard.current != 0) {
        return false;
    }
    if (cpu->charging && player->shots.charge >= 100.0f) {
        cpu->charging = false;
        return true;
    }
    input->pressed |= BUTTONS_MASK_bomb;
    input->held |= BUTTONS_MASK_bomb;
    return false;
}

// Releases the charge at the release gauge, drawing the next one from 100
// to 400; holds shoot to charge meanwhile.
static void M_Charge(
    M_CPU *const cpu, const SIDE_ID side, PLAYER_INPUT *const input)
{
    if (g_Players[side].shots.charge >= cpu->release) {
        cpu->charging = false;
        const uint32_t hundreds = Random_U32InRange(4);
        cpu->release = ((float)(int32_t)hundreds + 1.0f) * 100.0f;
        if (cpu->release >= PLAYER_GAUGE_MAX) {
            cpu->release = PLAYER_GAUGE_MAX;
        }
    } else if (cpu->charging) {
        input->held |= BUTTONS_MASK_shoot;
    }
}

// Taps shoot every 10 frames while enemies are out, else every 30, when
// the target is a boss of level 3 or an item carrier or no hit area runs.
static void M_Fire(
    const M_CPU *const cpu, const SIDE_ID side, PLAYER_INPUT *const input)
{
    const ENEMY_POOL *const pool = &g_EnemyPools[side];
    const ENEMY *const target = pool->target;
    const bool big = target != nullptr
        && (target->flags.attack_level == 3 || target->flags.item_carrier);
    if (!big && g_Players[side].areas.active_count != 0) {
        return;
    }
    const int32_t every =
        pool->active_count != 0 ? M_FIRE_FRAMES : M_FIRE_FRAMES_IDLE;
    if (M_HasTickedEvery(&cpu->frames, every)) {
        input->pressed |= BUTTONS_MASK_shoot;
    }
}

static PLAYER_INPUT M_Control(const SIDE_ID side)
{
    ASSERT(side == SIDE_P1 || side == SIDE_P2);
    PLAYER_INPUT input = {};
    Buttons_Clear(side);
    if (g_Gui->round.state != GUI_ROUND_PLAYING || Gui_IsMsgRunning()) {
        return input;
    }
    M_CPU *const cpu = &m_Cpus[side];
    const SIDE_ID other = (SIDE_ID)(1 - side);
    const PLAYER *const player = &g_Players[side];
    const M_LEVEL *const level = M_GetLevel(side);
    const bool extra = g_Session->run.mode == SESSION_MODE_EXTRA;
    if (extra) {
        Gui_SetCpuTimer(other, Player_GetCpuCountdown(side));
    }
    M_UpdateTimers(cpu, side, level, extra);
    Session_SetCpuRank(level->rank);
    cpu->charging = player->shots.gauge >= cpu->release;
    if (g_EnemyPools[side].spirit_count >= M_FOCUS_SPIRITS) {
        input.held |= BUTTONS_MASK_focus;
    }
    const int32_t other_idle = g_Players[other].combo.idle_frames;
    int32_t direction = 0;
    int32_t tier = 0;
    if (!cpu->dodge_over || other_idle > M_DODGE_IDLE_FRAMES) {
        tier = M_FindSpot(cpu, side, &input, &direction);
        if (tier < 0) {
            if (!M_Defend(cpu, side, &input)) {
                cpu->direction = direction;
            }
            return input;
        }
    }
    const bool focused = (input.held & BUTTONS_MASK_focus) != 0;
    M_Charge(cpu, side, &input);
    if (m_Buttons[direction] != 0 && !cpu->dodge_over) {
        if (cpu->sidestep == 0) {
            direction = M_Sidestep(cpu, side, focused, direction, tier);
        }
        input.held |= m_Buttons[direction];
        if (cpu->sidestep == 0) {
            memmove(
                &cpu->steps[1], &cpu->steps[0],
                sizeof(cpu->steps[0]) * (M_HISTORY_COUNT - 1));
        }
        cpu->steps[0] = m_Buttons[direction];
    } else {
        const VEC3 target = M_GetTarget(cpu, side);
        input.held |= M_HeadFor(side, focused, direction, target);
    }
    memmove(
        &cpu->moves[1], &cpu->moves[0],
        sizeof(cpu->moves[0]) * (M_HISTORY_COUNT - 1));
    cpu->moves[0] = m_Buttons[direction];
    M_Fire(cpu, side, &input);
    if (extra && cpu->dodge_over && other_idle <= M_DODGE_IDLE_FRAMES) {
        input.pressed &= (uint16_t)~BUTTONS_MASK_shoot;
    }
    cpu->direction = direction;
    Timer_TickAt(&cpu->frames, GameTime_GetSpeed());
    return input;
}

int32_t Player_GetCpuCountdown(const SIDE_ID side)
{
    const M_LEVEL *const level = M_GetLevel(side);
    return level->guard_seconds[2] * 60 - m_Cpus[side].guard.current;
}

const PLAYER_STRATEGY g_PlayerCpu = {
    .init = M_Init,
    .start = M_Start,
    .reset = M_Reset,
    .control = M_Control,
};
