#include "tests/test.h"
#include "tests/th01/th01_video.h"
#include "tests/th01/th01_world.h"
#include "th01/bomb.h"
#include "th01/hud.h"
#include "th01/input.h"
#include "th01/orb.h"
#include "th01/pellet_pool.h"
#include "th01/player.h"
#include "th01/shot_pool.h"

#include "core/base/arena.h"
#include "core/base/memory.h"
#include "pc98/zun/random.h"

#include <string.h>

typedef struct {
    ARENA arena;
    PTN miko;
    BOS miko_ac;
    BOS miko_ac2;
    BOMB_ASSETS bomb_assets;
    PLAYER_SPRITES sprites;
    PLAYER_BOMB_CONTINUATION continuation;
    bool bomb_active;
} CASE;

// Fills state in place: its sprite table points into state's own fields.
static void M_Case(CASE *const state)
{
    memset(state, 0, sizeof(*state));
    Th01Test_ResetWorld();
    Arena_Create(&state->arena, "player", 256 * 1024);
    const ALLOCATOR *const a = Arena_Allocator(&state->arena);
    Video_Init(&g_HeapAllocator);
    Hud_Init(a);
    state->miko =
        (PTN) { .count = 32, .pixels = Allocator_Alloc(a, 32 * 1024) };
    memset(state->miko.pixels, PTN_TRANSPARENT, 32 * 1024);
    state->miko_ac = (BOS) {
        48,
        48,
        28,
        Allocator_AllocZ(a, 28 * 2304),
        Allocator_AllocZ(a, 28 * 2304),
    };
    state->miko_ac2 = (BOS) {
        48, 32, 6, Allocator_AllocZ(a, 6 * 1536), Allocator_AllocZ(a, 6 * 1536),
    };
    state->sprites = (PLAYER_SPRITES) {
        .miko = &state->miko,
        .miko_ac = &state->miko_ac,
        .miko_ac2 = &state->miko_ac2,
    };
    for (int32_t i = 0; i < 2; i++) {
        const int32_t count = i == 0 ? 8 : 1;
        state->bomb_assets.kuji[i] =
            (GRC) { 32, 32, count, Allocator_Alloc(a, count * 1024) };
    }
    Player_MoveTo(304);
    Player_SetBombs(3);
    Orb_Teleport(304, 368);
    Random_Seed(1);
    Input_Clear();
    Player_Reset(DIFFICULTY_NORMAL);
}

// Runs one update through the real entry points. While a bomb operation is
// pending, one call advances it by one real VSync, as gameplay.c does.
static void M_Tick(CASE *const state)
{
    BOMB_UPDATE result;
    if (!state->bomb_active) {
        const PLAYER_UPDATE update =
            Player_BeginUpdate(&state->continuation, &state->sprites);
        if (update != PLAYER_UPDATE_BOMB_PENDING) {
            return;
        }
        result = Bomb_BeginUpdate(
            &state->miko, &state->bomb_assets, (int16_t)g_Player->bomb_frame);
    } else {
        Wait_VSync();
        result = Bomb_ResumeUpdate();
    }
    if (result == BOMB_UPDATE_WAIT) {
        state->bomb_active = true;
        return;
    }
    state->bomb_active = false;
    Player_FinishBombUpdate(
        &state->continuation, &state->sprites, result == BOMB_UPDATE_DONE);
}

static void M_Sense(const INPUT_SAMPLE raw)
{
    Input_SenseGame(&raw, false);
}

static void M_SetOrbForceFrame(const int16_t frames)
{
    Orb_NewForce(ORB_FORCE_IMMEDIATE, 0);
    for (int16_t i = 0; i < frames; i++) {
        Orb_AdvanceForceFrame();
    }
}

// Slides right or left and stops one update before the slide ends, with
// strike released.
static void M_Slide(CASE *const state, const bool right)
{
    M_Sense((INPUT_SAMPLE) { .right = right, .left = !right, .strike = true });
    M_Tick(state);
    M_Sense((INPUT_SAMPLE) {});
    while (g_Player->mode_frame < 12) {
        M_Tick(state);
    }
}

// Picks the next special with a strike or a shot and the horizontal input
// that M_SelectStrike reads, then runs the update that starts it.
static void M_Select(CASE *const state, const int8_t special)
{
    const bool right = (special & 1) == PLAYER_FACING_RIGHT;
    const int8_t kind = (int8_t)(special & ~1);
    INPUT_SAMPLE raw = {};
    if (kind == PLAYER_SPECIAL_SHOTCOMBO) {
        raw.shot = true;
    } else {
        raw.strike = true;
        raw.right = (kind == PLAYER_SPECIAL_SLIDEKICK) == right
            && kind != PLAYER_SPECIAL_FLIPKICK_MOVING;
        raw.left = (kind == PLAYER_SPECIAL_SLIDEKICK) != right
            && kind != PLAYER_SPECIAL_FLIPKICK_MOVING;
    }
    M_Sense(raw);
    M_Tick(state);
    CHECK_EQ_INT(g_Player->submode, special);
}

// Starts special as the first attack of a combo, from a slide, and
// consumes the inputs that chose it.
static void M_StartSpecial(CASE *const state, const int8_t special)
{
    M_Slide(state, (special & 1) == PLAYER_FACING_RIGHT);
    M_Select(state, special);
    CHECK_EQ_INT(g_Player->mode, PLAYER_MODE_SPECIAL_FIRST);
    CHECK_EQ_INT(g_Player->mode_frame, 0);
    Input_Consume(INPUT_PRESS_STRIKE);
    Input_Consume(INPUT_PRESS_SHOT);
}

// Releases the inputs and runs the current flip kick up to its last frame.
static void M_RunToLastFlipFrame(CASE *const state)
{
    M_Sense((INPUT_SAMPLE) {});
    while (g_Player->mode_frame < 28) {
        M_Tick(state);
    }
    CHECK(g_Player->combo_enabled);
}

TEST(reset_preserves_position_hits_and_shared_counters)
{
    CASE state;
    M_Case(&state);
    Player_MoveTo(607);
    Player_Hit();
    Player_BecomeInvincible();
    Player_GrantInvincibility(91);
    Player_SetBombFrame(UINT32_MAX);
    Player_StartBombDamage();
    M_Sense((INPUT_SAMPLE) { .shot = true, .strike = true });
    M_Sense((INPUT_SAMPLE) {});
    M_Sense((INPUT_SAMPLE) { .shot = true, .strike = true });
    CHECK(g_Input->bomb);
    const int8_t expected[] = { 15, 12, 10, 8, 12 };
    for (int32_t difficulty = 0; difficulty < 5; difficulty++) {
        Player_Reset(difficulty);
        CHECK_EQ_INT(g_Player->deflect_duration, expected[difficulty]);
        CHECK_EQ_INT(g_Player->left, 607);
        CHECK(g_Player->is_hit);
        CHECK(g_Player->invincible);
        CHECK_EQ_INT(g_Player->invincibility_time, 91);
        CHECK_EQ_INT(g_Player->bomb_frame, UINT32_MAX);
        CHECK_EQ_INT(g_Player->remaining_bombs, 3);
        CHECK_EQ_INT(g_Player->submode, -1);
        CHECK_EQ_INT(g_Player->dash_direction, 1);
        CHECK(!g_Player->bomb_damaging);
        CHECK(!g_Input->bomb);
        CHECK(g_Input->shot);
        CHECK(g_Input->strike);
    }
    Mem_Free(g_Video->pages[0]);
    Arena_Free(&state.arena);
}

TEST(stationary_draw_gap_and_simultaneous_actions)
{
    CASE state;
    M_Case(&state);
    M_Tick(&state);
    M_Tick(&state);
    M_Sense((INPUT_SAMPLE) { .shot = true, .strike = true });
    M_Tick(&state);
    CHECK_EQ_INT(g_Player->mode, PLAYER_MODE_SWING_OR_SLIDE);
    CHECK(g_Player->deflecting);
    CHECK(g_Player->invincible_against_orb);
    CHECK(!g_ShotPool->slots[0].moving);
    Mem_Free(g_Video->pages[0]);
    Arena_Free(&state.arena);
}

TEST(normal_shots_spawn_on_following_updates)
{
    CASE state;
    M_Case(&state);
    M_Sense((INPUT_SAMPLE) { .shot = true });
    M_Tick(&state);
    CHECK_EQ_INT(g_Player->mode, PLAYER_MODE_SHOOT);
    CHECK_EQ_INT(g_Player->mode_frame, 0);
    CHECK(!g_ShotPool->slots[0].moving);
    M_Tick(&state);
    CHECK(g_ShotPool->slots[0].moving);
    CHECK_EQ_INT(g_ShotPool->slots[0].left, 312);
    CHECK_EQ_INT(g_ShotPool->slots[0].top, 368);
    CHECK(g_Input->shot);
    M_Tick(&state);
    M_Tick(&state);
    CHECK_EQ_INT(g_Player->mode, PLAYER_MODE_REGULAR);
    CHECK(!g_Input->shot);
    CHECK_EQ_INT(g_Player->submode, INPUT_BOTH);
    M_Tick(&state);
    Mem_Free(g_Video->pages[0]);
    Arena_Free(&state.arena);
    M_Case(&state);
    M_Sense((INPUT_SAMPLE) { .right = true, .shot = true });
    M_Tick(&state);
    M_Tick(&state);
    CHECK(!g_ShotPool->slots[0].moving);
    M_Tick(&state);
    CHECK(g_ShotPool->slots[0].moving);
    CHECK_EQ_INT(g_ShotPool->slots[0].left, 324);
    CHECK_EQ_INT(g_Player->left, 316);
    CHECK_EQ_INT(g_Player->mode, PLAYER_MODE_REGULAR);
    Mem_Free(g_Video->pages[0]);
    Arena_Free(&state.arena);
}

TEST(swing_retains_invisible_frames_and_deflection_window)
{
    CASE state;
    M_Case(&state);
    M_Sense((INPUT_SAMPLE) { .strike = true });
    M_Tick(&state);
    CHECK_EQ_INT(g_Player->mode_frame, 0);
    for (int32_t frame = 0; frame < 3; frame++) {
        M_Tick(&state);
    }
    M_Tick(&state);
    while (g_Player->mode_frame <= 12) {
        M_Tick(&state);
    }
    CHECK(!g_Player->deflecting);
    while (g_Player->mode == PLAYER_MODE_SWING_OR_SLIDE) {
        M_Tick(&state);
    }
    CHECK(!g_Player->invincible_against_orb);
    CHECK(!g_Input->strike);
    M_Tick(&state);
    M_Tick(&state);
    Mem_Free(g_Video->pages[0]);
    Arena_Free(&state.arena);
}

TEST(slide_requires_release_and_strike_has_combo_priority)
{
    CASE state;
    M_Case(&state);
    M_Sense((INPUT_SAMPLE) { .right = true, .strike = true });
    M_Tick(&state);
    CHECK_EQ_INT(g_Player->left, 308);
    for (int32_t frame = 0; frame < 6; frame++) {
        M_Tick(&state);
    }
    CHECK(!g_Player->combo_enabled);
    Input_Consume(INPUT_PRESS_STRIKE);
    M_Tick(&state);
    CHECK(g_Player->combo_enabled);
    while (g_Player->mode_frame < 12) {
        M_Tick(&state);
    }
    M_Sense((INPUT_SAMPLE) { .right = true });
    M_Sense((INPUT_SAMPLE) { .left = true, .strike = true, .shot = true });
    M_SetOrbForceFrame(73);
    M_Tick(&state);
    CHECK_EQ_INT(g_Player->mode, PLAYER_MODE_SPECIAL_FIRST);
    CHECK_EQ_INT(g_Player->submode, 2);
    CHECK_EQ_INT(g_Player->mode_frame, 0);
    CHECK_EQ_INT(g_Orb->force_frame, 73);
    CHECK(g_Player->deflecting);
    CHECK(!g_Player->sliding);
    Mem_Free(g_Video->pages[0]);
    Arena_Free(&state.arena);
}

TEST(all_special_attacks_use_source_duration_and_movement)
{
    for (int8_t special = 0; special < 8; special++) {
        CASE state;
        M_Case(&state);
        M_StartSpecial(&state, special);
        CHECK(g_Player->invincible_against_orb);
        const int32_t start = g_Player->left;
        const int32_t duration = special < 4 ? 28 : special < 6 ? 13 : 19;
        const int32_t direction = (special & 1) == 0 ? 1 : -1;
        const int32_t speed = special < 2 //
            ? 2
            : special < 4 //
                ? 0
                : special < 6 //
                    ? 6
                    : 0;
        for (int32_t frame = 0; frame <= duration; frame++) {
            M_Tick(&state);
            CHECK_EQ_INT(
                g_Player->left, start + speed * direction * (frame + 1));
            if (frame < duration) {
                CHECK_EQ_INT(g_Player->mode, PLAYER_MODE_SPECIAL_FIRST);
            }
        }
        CHECK_EQ_INT(g_Player->mode, PLAYER_MODE_REGULAR);
        CHECK_EQ_INT(g_Player->mode_frame, 0);
        CHECK(!g_Player->invincible_against_orb);
        CHECK_EQ_INT(g_Player->submode, special);
        M_Tick(&state);
        Mem_Free(g_Video->pages[0]);
        Arena_Free(&state.arena);
    }
}

TEST(shot_combo_spawns_seven_source_offsets_after_drawing)
{
    CASE state;
    M_Case(&state);
    M_StartSpecial(&state, PLAYER_SPECIAL_SHOTCOMBO);
    CHECK(g_Player->deflecting);
    const int16_t left = g_Player->left;
    const int16_t offsets[] = { -8, 8, 0, -16, 0, 16, 0 };
    int32_t count = 0;
    for (int32_t frame = 0; frame <= 19; frame++) {
        M_Tick(&state);
        if (frame >= 1 && frame % 3 == 1) {
            CHECK_EQ_INT(
                g_ShotPool->slots[count].left, left + 8 + offsets[count]);
            count++;
        }
        if (frame >= 4) {
            CHECK(!g_Player->deflecting);
        }
    }
    CHECK_EQ_INT(count, 7);
    Mem_Free(g_Video->pages[0]);
    Arena_Free(&state.arena);
}

TEST(combo_continuation_stops_after_third_attack)
{
    CASE state;
    M_Case(&state);
    M_StartSpecial(&state, PLAYER_SPECIAL_FLIPKICK_MOVING);
    M_RunToLastFlipFrame(&state);
    M_Sense((INPUT_SAMPLE) { .left = true, .strike = true });
    M_Tick(&state);
    CHECK_EQ_INT(g_Player->mode, PLAYER_MODE_SPECIAL_SECOND);
    CHECK_EQ_INT(g_Player->submode, 2);
    CHECK_EQ_INT(g_Player->mode_frame, 0);
    M_RunToLastFlipFrame(&state);
    M_Sense((INPUT_SAMPLE) { .shot = true });
    M_Tick(&state);
    CHECK_EQ_INT(g_Player->mode, PLAYER_MODE_SPECIAL_THIRD);
    CHECK_EQ_INT(g_Player->submode, 6);
    while (g_Player->mode == PLAYER_MODE_SPECIAL_THIRD) {
        M_Tick(&state);
    }
    CHECK_EQ_INT(g_Player->mode, PLAYER_MODE_REGULAR);
    CHECK_EQ_INT(g_Player->submode, 6);
    Mem_Free(g_Video->pages[0]);
    Arena_Free(&state.arena);
}

TEST(bomb_boundary_preserves_deferred_start_and_operation_order)
{
    CASE state;
    M_Case(&state);
    M_Sense((INPUT_SAMPLE) { .shot = true, .strike = true });
    M_Sense((INPUT_SAMPLE) {});
    M_Sense((INPUT_SAMPLE) { .shot = true, .strike = true });
    CHECK(g_Input->bomb);
    M_Tick(&state);
    CHECK_EQ_INT(g_Player->bomb_flag, 2);
    CHECK_EQ_INT(g_Player->remaining_bombs, 3);
    M_SetOrbForceFrame(22);
    M_Tick(&state);
    CHECK_EQ_INT(g_Player->remaining_bombs, 2);
    CHECK(g_Player->bombing);
    CHECK(g_Player->invincible);
    for (int32_t i = 0; i < 200 && g_Player->bombing; i++) {
        M_Tick(&state);
        if (!state.bomb_active) {
            Player_AdvanceBombFrame();
        }
    }
    CHECK(!g_Player->bombing);
    CHECK_EQ_INT(g_Player->bomb_flag, PLAYER_BOMB_NONE);
    Mem_Free(g_Video->pages[0]);
    Arena_Free(&state.arena);
}

TEST(bomb_exclusion_checks_only_first_special_mode)
{
    for (int8_t mode = PLAYER_MODE_SPECIAL_FIRST;
         mode <= PLAYER_MODE_SPECIAL_THIRD; mode++) {
        CASE state;
        M_Case(&state);
        M_StartSpecial(&state, PLAYER_SPECIAL_FLIPKICK_STATIONARY);
        for (int8_t combo = PLAYER_MODE_SPECIAL_FIRST; combo < mode; combo++) {
            M_RunToLastFlipFrame(&state);
            M_Select(&state, PLAYER_SPECIAL_FLIPKICK_STATIONARY);
        }
        CHECK_EQ_INT(g_Player->mode, mode);
        M_Sense((INPUT_SAMPLE) { .shot = true, .strike = true });
        M_Sense((INPUT_SAMPLE) {});
        M_Sense((INPUT_SAMPLE) { .shot = true, .strike = true });
        CHECK(g_Input->bomb);
        Input_Consume(INPUT_PRESS_SHOT);
        Input_Consume(INPUT_PRESS_STRIKE);
        const int8_t cycle = g_Player->dash_cycle;
        M_Tick(&state);
        CHECK_EQ_INT(
            g_Player->bomb_flag, mode == PLAYER_MODE_SPECIAL_FIRST ? 0 : 2);
        CHECK(g_Input->bomb == (mode == PLAYER_MODE_SPECIAL_FIRST));
        CHECK_EQ_INT(g_Player->dash_cycle, (cycle + 1) & 7);
        Mem_Free(g_Video->pages[0]);
        Arena_Free(&state.arena);
    }
}

TEST(actor_validates_required_sprites_and_clamps_moves)
{
    uint8_t pixel = 0;
    PTN miko = { .count = 16, .pixels = &pixel };
    BOS large = { 48, 48, 28, &pixel, &pixel };
    BOS small = { 48, 32, 6, &pixel, &pixel };
    const PLAYER_SPRITES sprites = { &miko, &large, &small };
    CHECK(IS_OK(Player_ValidateSprites(&sprites)));
    large.count = 27;
    CHECK(!Result_Ignore(Player_ValidateSprites(&sprites)));
    large.count = 28;
    small.height = 48;
    CHECK(!Result_Ignore(Player_ValidateSprites(&sprites)));
    small.height = 32;
    miko.count = 15;
    CHECK(!Result_Ignore(Player_ValidateSprites(&sprites)));
    CASE state;
    M_Case(&state);
    Player_MoveTo(INT16_MAX);
    M_Sense((INPUT_SAMPLE) { .right = true });
    M_Tick(&state);
    CHECK_EQ_INT(g_Player->left, 0);
    Player_MoveTo(607);
    M_Sense((INPUT_SAMPLE) { .right = true });
    M_Tick(&state);
    CHECK_EQ_INT(g_Player->left, 608);
    Mem_Free(g_Video->pages[0]);
    Arena_Free(&state.arena);
}
