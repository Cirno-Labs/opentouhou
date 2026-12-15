#include "tests/test.h"
#include "tests/th01/th01_session.h"
#include "tests/th01/th01_video.h"
#include "tests/th01/th01_wait.h"
#include "tests/th01/th01_world.h"
#include "th01/assets/loaders/font_assets.h"
#include "th01/display/draw.h"
#include "th01/hud.h"
#include "th01/orb.h"
#include "th01/pellet_pool.h"
#include "th01/player.h"
#include "th01/session.h"
#include "th01/shot_pool.h"
#include "th01/stage.h"
#include "th01/stage_objects.h"
#include "th01/wait.h"

#include "core/base/arena.h"
#include "pc98/zun/random.h"

#include <string.h>

typedef struct {
    ARENA arena;
    PTN sprites;
    STAGE_DATA_STAGE layouts[5];
} CASE;

static int32_t M_Pellets(void)
{
    int32_t moving = 0;
    for (int32_t i = 0; i < PELLETS_COUNT; i++) {
        moving += g_PelletPool->slots[i].moving;
    }
    return moving;
}

static void M_Init(CASE *const state)
{
    *state = (CASE) {};
    Th01Test_ResetWorld();
    Orb_NewForce(ORB_FORCE_IMMEDIATE, 2);
    Orb_UpdateVelocityY();
    Orb_NewForce(ORB_FORCE_IMMEDIATE, -8);
    Orb_Teleport(500, 350);
    Random_Seed(1);
    Arena_Create(&state->arena, "stage obstacles", 2 * 1024 * 1024);
    Video_Init(Arena_Allocator(&state->arena));
    state->sprites =
        (PTN) { .count = 34, .pixels = Arena_Alloc(&state->arena, 34 * 1024) };
    memset(state->sprites.pixels, PTN_TRANSPARENT, 34 * 1024);
    for (int32_t i = 0; i < 34; i++) {
        state->sprites.pixels[i * 1024] = i % 15;
    }
    TestSession_Edit()->settings.difficulty = DIFFICULTY_NORMAL;
}

// Instantiates the layout's objects (cell [row][column] sits at 32 *
// column, 64 + 32 * row) over pages of 6 and 2.
static void M_Begin(CASE *const state)
{
    const STAGE_DATA data = { .stages = state->layouts };
    const uint32_t rng = g_Random->seed;
    StageObjects_Init(
        &data, 0, true, Arena_Allocator(&state->arena), &state->sprites);
    Random_Seed(rng);
    memset(g_Video->pages[0], 6, VIDEO_PAGE_SIZE);
    memset(g_Video->pages[1], 2, VIDEO_PAGE_SIZE);
    Video_AccessPage(0);
}

TEST(bumpers_teleport_and_only_reverse_speed_four_even_on_reset)
{
    for (int32_t speed = 0; speed < 5; speed++) {
        for (int32_t dx = -1; dx <= 1; dx++) {
            for (int32_t dy = -1; dy <= 1; dy++) {
                CASE state;
                M_Init(&state);
                state.layouts[0].cells[2][3].obstacle = STAGE_DATA_BUMPER;
                M_Begin(&state);
                Orb_Teleport((int16_t)(96 + dx), (int16_t)(128 + dy));
                Orb_SetVelocityX(speed);
                Stage_UpdateObstacles(&state.sprites, true);
                CHECK_EQ_INT(g_Orb->top, 128 + (dy <= 0 ? -24 : 24));
                CHECK_EQ_INT(g_StageObjects->obstacles[0].frame, 0);
                CHECK_EQ_INT(
                    g_Orb->velocity_x,
                    speed == ORB_X_RIGHT_4 && dx < 0 //
                        ? ORB_X_LEFT_4
                        : speed == ORB_X_LEFT_4 && dx > 0 //
                            ? ORB_X_RIGHT_4
                            : speed);
                CHECK_EQ_INT(g_Orb->force_frame, 0);
                CHECK(g_Orb->force == -1.56);
                Arena_Free(&state.arena);
            }
        }
    }
}

// Puts the orb at every offset up to 33 pixels from a bar of the type
// types[type] and checks that it collides inside the bar's bounds only.
static void M_CheckBarBoundaries(const int32_t type)
{
    const STAGE_DATA_OBSTACLE types[] = {
        STAGE_DATA_BAR_TOP,
        STAGE_DATA_BAR_BOTTOM,
        STAGE_DATA_BAR_LEFT,
        STAGE_DATA_BAR_RIGHT,
    };
    for (int32_t dx = -33; dx <= 33; dx++) {
        for (int32_t dy = -33; dy <= 33; dy++) {
            CASE state;
            M_Init(&state);
            state.layouts[0].cells[2][3].obstacle = types[type];
            M_Begin(&state);
            Orb_Teleport((int16_t)(96 + dx), (int16_t)(128 + dy));
            Orb_SetVelocityX(ORB_X_LEFT_4);
            const bool collision = type == 0 //
                ? dx > -32 && dx < 32 && dy < 0 && dy >= -32
                : type == 1 //
                    ? dx > -32 && dx < 32 && dy > 0 && dy <= 32
                    : type == 2 //
                        ? dy > -32 && dy < 32 && dx >= -32 && dx <= 0
                        : dy > -32 && dy < 32 && dx >= 0 && dx <= 32;
            Stage_UpdateObstacles(&state.sprites, false);
            CHECK_EQ_INT(g_StageObjects->obstacles[0].frame, collision ? 2 : 0);
            CHECK_EQ_INT(
                g_StageObjects->vertical_bar_active, collision && type >= 2);
            CHECK_EQ_INT(
                g_Orb->velocity_x,
                collision && type >= 2 ? ORB_X_RIGHT_4 : ORB_X_LEFT_4);
            Arena_Free(&state.arena);
        }
    }
}

TEST(top_bar_boundaries)
{
    M_CheckBarBoundaries(0);
}

TEST(bottom_bar_boundaries)
{
    M_CheckBarBoundaries(1);
}

TEST(left_bar_boundaries)
{
    M_CheckBarBoundaries(2);
}

TEST(right_bar_boundaries)
{
    M_CheckBarBoundaries(3);
}

TEST(bars_share_a_block_and_release_in_order)
{
    CASE state;
    M_Init(&state);
    // The orb touches both bars: 32 pixels right of the first, on the
    // second.
    state.layouts[0].cells[2][2].obstacle = STAGE_DATA_BAR_RIGHT;
    state.layouts[0].cells[2][3].obstacle = STAGE_DATA_BAR_RIGHT;
    M_Begin(&state);
    Orb_Teleport(96, 128);
    Orb_SetVelocityX(ORB_X_LEFT_4);
    Stage_UpdateObstacles(&state.sprites, false);
    CHECK_EQ_INT(g_Orb->velocity_x, ORB_X_RIGHT_4);
    CHECK_EQ_INT(g_StageObjects->obstacles[0].frame, 2);
    CHECK_EQ_INT(g_StageObjects->obstacles[1].frame, 0);
    for (int32_t frame = 0; frame < 6; frame++) {
        Stage_UpdateObstacles(&state.sprites, false);
    }
    CHECK_EQ_INT(g_StageObjects->obstacles[0].frame, 0);
    CHECK_EQ_INT(g_StageObjects->obstacles[1].frame, 2);
    CHECK_EQ_INT(g_Orb->velocity_x, ORB_X_LEFT_4);
    Stage_UpdateObstacles(&state.sprites, true);
    CHECK_EQ_INT(g_StageObjects->obstacles[0].frame, 0);
    CHECK_EQ_INT(g_StageObjects->obstacles[1].frame, 0);
    CHECK(g_StageObjects->vertical_bar_active);
    Arena_Free(&state.arena);
}

TEST(turret_types_difficulty_intervals_rng_and_reset_order)
{
    for (int32_t type = 2; type <= 13; type++) {
        for (int32_t difficulty = 0; difficulty < 4; difficulty++) {
            CASE state;
            M_Init(&state);
            TestSession_Edit()->settings.difficulty = difficulty;
            state.layouts[0].cells[2][3].obstacle = type;
            M_Begin(&state);
            const size_t used = state.arena.used;
            const int32_t interval = type < 8 ? 200 : 100;
            const uint32_t initial_rng = g_Random->seed;
            for (int32_t frame = 1; frame <= interval + 17; frame++) {
                Stage_UpdateObstacles(&state.sprites, false);
                CHECK_EQ_INT(
                    M_Pellets() > 0, difficulty != 0 && frame >= interval + 10);
                if (difficulty != 0 && frame == interval) {
                    CHECK_EQ_INT(g_StageObjects->obstacles[0].turret_flag, 1);
                    CHECK_EQ_INT(Th01Test_Pixel(0, 96, 128), 9);
                    CHECK_EQ_INT(Th01Test_Pixel(1, 96, 128), 9);
                }
            }
            CHECK_EQ_INT(g_StageObjects->obstacles[0].frame, 0);
            CHECK_EQ_INT(g_StageObjects->obstacles[0].turret_flag, 0);
            CHECK_EQ_INT(state.arena.used, used);
            RANDOM_STATE expected = { .seed = initial_rng };
            if (difficulty != 0 && (type - 2) % 6 == 1) {
                RandomState_U15(&expected);
            }
            CHECK_EQ_INT(g_Random->seed, expected.seed);
            const int32_t pellets = M_Pellets();
            for (int32_t frame = 0; frame < interval + 9; frame++) {
                Stage_UpdateObstacles(&state.sprites, false);
            }
            CHECK_EQ_INT(
                g_StageObjects->obstacles[0].turret_flag,
                difficulty != 0 ? 2 : 0);
            Stage_UpdateObstacles(&state.sprites, true);
            CHECK_EQ_INT(M_Pellets() > pellets, difficulty != 0);
            CHECK_EQ_INT(g_StageObjects->obstacles[0].frame, 0);
            CHECK_EQ_INT(g_StageObjects->obstacles[0].turret_flag, 0);
            Arena_Free(&state.arena);
        }
    }
}

static int32_t M_Destination(
    CASE *const state, const int32_t entered, RANDOM_STATE *const rng)
{
    int32_t slot = 0;
    int32_t loops = 0;
    while (true) {
        if (g_StageObjects->obstacles[slot].type == STAGE_DATA_PORTAL
            && RandomState_U15(rng) % 4 == 0 && slot != entered) {
            return slot;
        }
        slot++;
        if (loops > 15) {
            return entered;
        }
        if (slot >= g_StageObjects->obstacle_count) {
            slot = 0;
            loops++;
        }
    }
}

TEST(portal_counts_destinations_rng_and_exact_keyframes)
{
    for (int32_t count = 1; count <= 4; count++) {
        for (uint32_t seed = 1; seed < 40; seed++) {
            CASE state;
            M_Init(&state);
            Random_Seed(seed);
            for (int32_t i = 0; i < count * 2; i++) {
                state.layouts[0].cells[2][i * 2].obstacle =
                    i % 2 == 0 ? STAGE_DATA_PORTAL : STAGE_DATA_BUMPER;
            }
            M_Begin(&state);
            Orb_Teleport(0, 128);
            RANDOM_STATE expected = { .seed = seed };
            const int32_t destination = M_Destination(&state, 0, &expected);
            const uint32_t selected_rng = expected.seed;
            const int32_t velocity = RandomState_U15(&expected) % 5;
            const int32_t force = RandomState_U15(&expected) % 19 - 9;
            const size_t used = state.arena.used;
            for (int32_t frame = 1; frame <= 60; frame++) {
                if (frame == 41) {
                    Orb_Teleport(500, 350);
                }
                Stage_UpdateObstacles(&state.sprites, false);
                CHECK_EQ_INT(
                    g_StageObjects->obstacles[0].frame,
                    frame == 60 ? 0 : frame);
                CHECK_EQ_INT(g_Orb->in_portal, frame < 40);
                CHECK_EQ_INT(g_StageObjects->portal_active, frame < 60);
                CHECK_EQ_INT(
                    g_Random->seed,
                    frame < 20 //
                        ? seed
                        : frame < 40 //
                            ? selected_rng
                            : expected.seed);
                if (frame >= 20) {
                    CHECK_EQ_INT(
                        g_StageObjects->destination_left, destination * 64);
                }
                if (frame == 40) {
                    CHECK_EQ_INT(g_Orb->left, destination * 64);
                    CHECK_EQ_INT(g_Orb->top, 128);
                    CHECK_EQ_INT(g_Orb->velocity_x, velocity);
                    CHECK(g_Orb->force == force);
                }
                CHECK_EQ_INT(state.arena.used, used);
            }
            Arena_Free(&state.arena);
        }
    }
}

TEST(portal_reset_keeps_overlay_artifact_and_can_enter_later_portal)
{
    CASE state;
    M_Init(&state);
    // The orb touches both portals; each enters and resets in turn.
    state.layouts[0].cells[2][2].obstacle = STAGE_DATA_PORTAL;
    state.layouts[0].cells[2][3].obstacle = STAGE_DATA_PORTAL;
    M_Begin(&state);
    StageObjects_SetPortalDestination(96, 128);
    Orb_Teleport(80, 128);
    state.sprites.pixels[30 * 1024 + 1] = 5;
    Stage_UpdateObstacles(&state.sprites, true);
    CHECK(!g_Orb->in_portal);
    CHECK(!g_StageObjects->portal_active);
    CHECK_EQ_INT(g_StageObjects->obstacles[0].frame, 0);
    CHECK_EQ_INT(g_StageObjects->obstacles[1].frame, 0);
    CHECK_EQ_INT(Th01Test_Pixel(0, 97, 128), 5);
    CHECK_EQ_INT(Th01Test_Pixel(0, 96, 128), 14);
    CHECK_EQ_INT(g_Video->drawing_page, 0);
    Arena_Free(&state.arena);
}

TEST(orb_composite_reuses_ready_count_and_never_replays_motion)
{
    const int16_t counts[] = { 0, 1, 7, -1 };
    for (int32_t variant = 0; variant < 4; variant++) {
        CASE state;
        M_Init(&state);
        TestSession_Edit()->stage_id = 4;
        Orb_Teleport(499, 349);
        Orb_KeepPosition();
        Orb_Teleport(500, 350);
        Wait_BeginApplication();
        Th01Test_SetVSync((uint16_t)counts[variant], 44);
        CHECK_EQ_INT(
            Stage_BeginOrbComposite(&state.sprites, nullptr, nullptr),
            variant != 0);
        CHECK_EQ_INT(g_PelletPool->interlace_field, variant != 0);
        CHECK_EQ_INT(g_Orb->frames_outside_portal, 1);
        if (variant == 0) {
            const ORB orb = *g_Orb;
            CHECK(!Stage_ResumeOrbComposite(&state.sprites, nullptr, nullptr));
            CHECK(memcmp(&orb, g_Orb, sizeof(ORB)) == 0);
            CHECK_EQ_INT(g_PelletPool->interlace_field, false);
            Wait_VSync();
            CHECK(Stage_ResumeOrbComposite(&state.sprites, nullptr, nullptr));
        }
        CHECK_EQ_INT(g_PelletPool->interlace_field, true);
        CHECK_EQ_INT(g_WaitVSync->count1, 0);
        CHECK_EQ_INT(g_WaitVSync->count2, variant == 0 ? 45 : 44);
        CHECK_EQ_INT(g_Orb->previous_left, g_Orb->left);
        CHECK_EQ_INT(g_Orb->previous_top, g_Orb->top);
        CHECK(!g_Player->is_hit);
        Arena_Free(&state.arena);
    }
}

TEST(turret_pellets_precede_the_following_portal)
{
    CASE state;
    M_Init(&state);
    state.layouts[0].cells[2][0].obstacle = STAGE_DATA_TURRET_SLOW_1_AIMED;
    state.layouts[0].cells[2][4].obstacle = STAGE_DATA_PORTAL;
    M_Begin(&state);
    // The orb enters the portal on the 191st call, so the turret fires
    // (frame 210) as the portal picks its destination (frame 20).
    for (int32_t frame = 1; frame <= 209; frame++) {
        if (frame == 191) {
            Orb_Teleport(128, 128);
        }
        Stage_UpdateObstacles(&state.sprites, false);
    }
    CHECK_EQ_INT(g_StageObjects->obstacles[0].frame, 209);
    CHECK_EQ_INT(g_StageObjects->obstacles[0].turret_flag, 2);
    CHECK_EQ_INT(g_StageObjects->obstacles[1].frame, 19);
    CHECK_EQ_INT(g_StageObjects->entered_portal, 1);
    CHECK(g_Orb->in_portal);
    CHECK_EQ_INT(M_Pellets(), 0);
    RANDOM_STATE expected = { .seed = g_Random->seed };
    CHECK_EQ_INT(M_Destination(&state, 1, &expected), 1);
    Stage_UpdateObstacles(&state.sprites, false);
    CHECK_EQ_INT(M_Pellets(), 1);
    CHECK_EQ_INT(g_Random->seed, expected.seed);
    CHECK_EQ_INT(g_StageObjects->destination_left, 128);
    Arena_Free(&state.arena);
}

TEST(portal_unblock_allows_later_destination_reentry_in_the_same_call)
{
    CASE state;
    M_Init(&state);
    state.layouts[0].cells[2][0].obstacle = STAGE_DATA_PORTAL;
    state.layouts[0].cells[2][4].obstacle = STAGE_DATA_PORTAL;
    M_Begin(&state);
    // The orb enters the first portal and comes out of the second at
    // frame 40, which stays blocked while the first is open.
    Orb_Teleport(0, 128);
    for (int32_t frame = 1; frame <= 59; frame++) {
        Stage_UpdateObstacles(&state.sprites, false);
    }
    CHECK_EQ_INT(g_StageObjects->obstacles[0].frame, 59);
    CHECK_EQ_INT(g_StageObjects->obstacles[1].frame, 0);
    CHECK_EQ_INT(g_Orb->left, 128);
    CHECK_EQ_INT(g_Orb->top, 128);
    Stage_UpdateObstacles(&state.sprites, false);
    CHECK_EQ_INT(g_StageObjects->obstacles[0].frame, 0);
    CHECK_EQ_INT(g_StageObjects->obstacles[1].frame, 1);
    CHECK_EQ_INT(g_StageObjects->entered_portal, 1);
    CHECK(g_Orb->in_portal);
    CHECK(g_StageObjects->portal_active);
    Arena_Free(&state.arena);
}

TEST(card_completion_sets_hit_after_lethal_test_and_suppresses_orb_put)
{
    CASE state;
    M_Init(&state);
    state.layouts[0].cells[0][0].card = true;
    for (int32_t image = 3; image < 7; image++) {
        memset(state.sprites.pixels + image * 1024, 3, 1024);
    }
    M_Begin(&state);
    TEXT_GLYPH digits[10] = {};
    for (int32_t i = 0; i < 10; i++) {
        digits[i].code_point = (uint32_t)('0' + i);
        digits[i].width = 8;
    }
    FONTS_TEXT font;
    CHECK(IS_OK(FontAssets_LoadGlyphs(
        digits, 10, Arena_Allocator(&state.arena), &font)));
    Hud_Init(Arena_Allocator(&state.arena));
    Hud_Load(nullptr, &state.sprites, &font);
    // The orb flips the card, which runs to its last flip frame.
    Orb_Teleport(0, 64);
    Stage_HitTestCards();
    Orb_Teleport(500, 350);
    Orb_KeepPosition();
    for (int32_t frame = 0; frame < 29; frame++) {
        Stage_UpdateCards(&state.sprites, &font);
    }
    CHECK_EQ_INT(g_StageObjects->cards[0].flag, STAGE_CARD_FLIPPING);
    CHECK_EQ_INT(g_StageObjects->cards[0].flip_frame, 29);
    CHECK_EQ_INT(g_StageObjects->cards[0].score, 0);
    memset(g_Video->pages[0], 6, VIDEO_PAGE_SIZE);
    memset(g_Video->pages[1], 2, VIDEO_PAGE_SIZE);
    Wait_BeginApplication();
    Th01Test_SetVSync(65535, 0);
    CHECK(Stage_BeginOrbComposite(&state.sprites, nullptr, nullptr));
    CHECK(g_Player->is_hit);
    CHECK(g_Stage->cleared);
    CHECK_EQ_INT(g_StageObjects->cards[0].flag, STAGE_CARD_REMOVED);
    CHECK_EQ_INT(Th01Test_Pixel(0, 500, 342), 6);
    CHECK_EQ_INT(Th01Test_Pixel(0, 500, 350), 2);
    CHECK_EQ_INT(g_PelletPool->interlace_field, true);
    Arena_Free(&state.arena);
}
