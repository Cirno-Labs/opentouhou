#include "tests/test.h"
#include "tests/th01/th01_video.h"
#include "th01/orb.h"

#include "core/base/memory.h"
#include "pc98/zun/random.h"

#include <string.h>

static void M_Fresh(void)
{
    Orb_Init();
    Orb_ResetFlight();
}

// Starts the force and ages it by frames main-loop frames.
static void M_SetForce(const double force, const uint16_t frames)
{
    Orb_NewForce(ORB_FORCE_IMMEDIATE, force);
    for (uint32_t i = 0; i < frames; i++) {
        Orb_AdvanceForceFrame();
    }
}

// Stores velocity as the gravity velocity; leaves force and age at
// velocity and zero.
static void M_SetVelocityY(const double velocity)
{
    M_SetForce(velocity, 0);
    Orb_UpdateVelocityY();
}

TEST(reset_retains_rotation_portal_and_last_velocity)
{
    M_Fresh();
    for (int i = 0; i < 7; i++) {
        Orb_AdvanceMotion();
    }
    M_SetVelocityY(12.5);
    Orb_EnterPortal();
    Orb_ResetFlight();
    CHECK_EQ_INT(g_Orb->left, 600);
    CHECK_EQ_INT(g_Orb->top, 280);
    CHECK_EQ_INT(g_Orb->previous_left, 600);
    CHECK_EQ_INT(g_Orb->previous_top, 280);
    CHECK_EQ_INT(g_Orb->velocity_x, ORB_X_LEFT_4);
    CHECK(g_Orb->force == -8.0);
    CHECK_EQ_INT(g_Orb->force_frame, 0);
    CHECK_EQ_INT(g_Orb->rotation_frame, 7);
    CHECK_EQ_INT(g_Orb->frames_outside_portal, 7);
    CHECK(g_Orb->in_portal);
    CHECK(g_Orb->velocity_y == 12.5);
}

TEST(gravity_keeps_stored_clamp_separate_from_extended_displacement)
{
    M_Fresh();
    M_SetForce(-0x1.0000000000001p0, 25);
    CHECK_EQ_INT(Orb_UpdateVelocityY(), 3);
    CHECK(g_Orb->velocity_y == 4.0);
    M_SetForce(0, 100);
    CHECK_EQ_INT(Orb_UpdateVelocityY(), 20);
    CHECK(g_Orb->velocity_y == 16.0);
    M_SetForce(0, (uint16_t)-100);
    CHECK_EQ_INT(Orb_UpdateVelocityY(), -20);
    CHECK(g_Orb->velocity_y == -16.0);
    M_SetForce(0, (uint16_t)-9);
    CHECK_EQ_INT(Orb_UpdateVelocityY(), -1);
    M_SetForce(0, INT16_MAX);
    Orb_AdvanceForceFrame();
    CHECK_EQ_INT(g_Orb->force_frame, INT16_MIN);
    CHECK_EQ_INT(Orb_UpdateVelocityY(), -6553);
}

TEST(force_modes_keep_rounding_frame_and_immediate_rules)
{
    M_Fresh();
    Random_Seed(42);
    M_SetVelocityY(0x1.3fd7025f9f050p1);
    M_SetForce(g_Orb->force, 16);
    Orb_NewForce(ORB_FORCE_SURFACE, 123.0);
    CHECK(g_Orb->force == -0x1.f2f34124876e4p0);
    CHECK_EQ_INT(g_Orb->force_frame, 0);
    CHECK_EQ_INT(g_Random->seed, 42);
    M_SetVelocityY(-3.25);
    M_SetForce(g_Orb->force, (uint16_t)-7);
    Orb_NewForce(ORB_FORCE_TOP, 123.0);
    CHECK(g_Orb->force == 4.25);
    M_SetVelocityY(3.0);
    Orb_NewForce(ORB_FORCE_SHOT, 123.0);
    CHECK(g_Orb->force == -8.5);
    Orb_NewForce(ORB_FORCE_IMMEDIATE, -12.25);
    CHECK(g_Orb->force == -12.25);
    Orb_ReflectY();
    CHECK(g_Orb->force == -3.0);
    Orb_ReflectY();
    CHECK(g_Orb->force == -3.0);
}

TEST(top_force_from_zero_speed_is_negative_zero)
{
    M_Fresh();
    Random_Seed(1);
    uint64_t bits;
    M_SetVelocityY(0.0);
    Orb_NewForce(ORB_FORCE_TOP, 0.0);
    memcpy(&bits, &g_Orb->force, sizeof(bits));
    CHECK(bits == (UINT64_C(1) << 63));
}

TEST(surface_rng_draws_twice_and_second_can_override_left)
{
    static const struct {
        uint32_t seed;
        uint32_t after;
        ORB_VELOCITY_X velocity;
    } cases[] = {
        { 0, 22695478, ORB_X_LEFT_4 },
        { 1, 2156045615, ORB_X_STILL },
        { 4, 4261128730, ORB_X_RIGHT_4 },
        { 1663, 140986813, ORB_X_RIGHT_4 },
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(*cases); i++) {
        M_Fresh();
        Orb_SetVelocityX(ORB_X_STILL);
        M_SetForce(g_Orb->force, 16);
        Random_Seed(cases[i].seed);
        Orb_NewForce(ORB_FORCE_SURFACE, 0.0);
        CHECK_EQ_INT(g_Orb->velocity_x, cases[i].velocity);
        CHECK_EQ_INT(g_Random->seed, cases[i].after);
    }
    M_Fresh();
    Orb_SetVelocityX(ORB_X_STILL);
    M_SetForce(g_Orb->force, 17);
    Random_Seed(1663);
    Orb_NewForce(ORB_FORCE_SURFACE, 0.0);
    CHECK_EQ_INT(g_Random->seed, 1663);
    CHECK_EQ_INT(g_Orb->velocity_x, ORB_X_STILL);
}

TEST(wall_reversal_uses_stored_velocity_and_keeps_overshoot)
{
    M_Fresh();
    Orb_Teleport(2, g_Orb->top);
    Orb_SetVelocityX(ORB_X_LEFT_8);
    Orb_MoveX(ORB_X_LEFT_4);
    CHECK_EQ_INT(g_Orb->left, -2);
    CHECK_EQ_INT(g_Orb->velocity_x, ORB_X_RIGHT_8);
    Orb_MoveX(ORB_X_RIGHT_8);
    CHECK_EQ_INT(g_Orb->left, 6);
    Orb_Teleport(607, g_Orb->top);
    Orb_MoveX(ORB_X_RIGHT_8);
    CHECK_EQ_INT(g_Orb->left, 615);
    CHECK_EQ_INT(g_Orb->velocity_x, ORB_X_LEFT_8);
    Orb_Teleport(2, g_Orb->top);
    Orb_SetVelocityX(ORB_X_RIGHT_4);
    Orb_MoveX(ORB_X_LEFT_8);
    CHECK_EQ_INT(g_Orb->left, -6);
    CHECK_EQ_INT(g_Orb->velocity_x, ORB_X_RIGHT_4);
    Orb_Teleport(0, g_Orb->top);
    Orb_SetVelocityX(ORB_X_LEFT_4);
    Orb_MoveX(ORB_X_STILL);
    CHECK_EQ_INT(g_Orb->velocity_x, ORB_X_RIGHT_4);
    Orb_ReflectX();
    CHECK_EQ_INT(g_Orb->velocity_x, ORB_X_LEFT_4);
    Orb_ReflectX();
    CHECK_EQ_INT(g_Orb->velocity_x, ORB_X_RIGHT_4);
}

TEST(flight_sequence_applies_force_age_before_motion_and_wraps_last_image)
{
    static const int16_t tops[] = {
        272, 264, 256, 248, 241, 234, 227, 220, 213, 207, 201, 195,
    };
    static const int16_t images[] = { 0, 0, 1, 1, 1, 2, 2, 2, 3, 0, 0, 0 };
    M_Fresh();
    Random_Seed(1);
    bool bottom = false;
    for (size_t i = 0; i < sizeof(tops) / sizeof(*tops); i++) {
        Orb_AdvanceForceFrame();
        bottom |= Orb_AdvanceMotion();
        CHECK_EQ_INT(g_Orb->top, tops[i]);
        CHECK_EQ_INT(g_Orb->left, 596 - (int32_t)i * 4);
        CHECK_EQ_INT(Orb_Image(), images[i]);
    }
    CHECK(!bottom);
    CHECK_EQ_INT(g_Random->seed, 1);
    Orb_SetVelocityX(ORB_X_RIGHT_4);
    Orb_AdvanceMotion();
    Orb_AdvanceMotion();
    CHECK_EQ_INT(g_Orb->rotation_frame, 0);
    Orb_SetVelocityX(ORB_X_LEFT_4);
    Orb_Teleport(1, g_Orb->top);
    CHECK(!Orb_AdvanceMotion());
    CHECK_EQ_INT(g_Orb->left, -3);
    CHECK_EQ_INT(g_Orb->rotation_frame, 9);
    CHECK_EQ_INT(Orb_Image(), 3);
}

TEST(boundary_bounces_use_strict_tests_and_report_only_the_bottom)
{
    M_Fresh();
    Random_Seed(1);
    Orb_SetTop(367);
    M_SetForce(1, 0);
    CHECK(!Orb_AdvanceMotion());
    CHECK_EQ_INT(g_Orb->top, 368);
    CHECK(g_Orb->force == 1.0);
    M_SetForce(1, 100);
    CHECK(Orb_AdvanceMotion());
    CHECK_EQ_INT(g_Orb->top, 368);
    CHECK(g_Orb->velocity_y == 16.0);
    CHECK(g_Orb->force == -12.48);
    CHECK_EQ_INT(g_Orb->force_frame, 0);
    Orb_SetTop(65);
    M_SetForce(-2, 3);
    CHECK(!Orb_AdvanceMotion());
    CHECK_EQ_INT(g_Orb->top, 64);
    CHECK(g_Orb->force == 2.0);
}

TEST(portal_suspends_motion_but_preserves_main_loop_force_age)
{
    M_Fresh();
    Random_Seed(1);
    for (int i = 0; i < INT16_MAX; i++) {
        Orb_AdvanceMotion();
    }
    CHECK_EQ_INT(g_Orb->frames_outside_portal, INT16_MAX);
    Orb_ResetFlight();
    Orb_EnterPortal();
    const int16_t rotation = g_Orb->rotation_frame;
    Orb_AdvanceForceFrame();
    CHECK(!Orb_AdvanceMotion());
    CHECK_EQ_INT(g_Orb->left, 600);
    CHECK_EQ_INT(g_Orb->top, 280);
    CHECK_EQ_INT(g_Orb->force_frame, 1);
    CHECK_EQ_INT(g_Orb->rotation_frame, rotation);
    CHECK_EQ_INT(g_Orb->frames_outside_portal, INT16_MAX);
    Orb_LeavePortal();
    CHECK(!Orb_AdvanceMotion());
    CHECK_EQ_INT(g_Orb->frames_outside_portal, INT16_MIN);
}

TEST(player_contact_uses_strict_deltas_and_both_invincibility_flags)
{
    M_Fresh();
    Random_Seed(1);
    ORB_PLAYER player = { .left = g_Orb->left, .top = g_Orb->top };
    CHECK(Orb_PlayerHitTest(&player, 0));
    player.left += 24;
    CHECK(!Orb_PlayerHitTest(&player, 0));
    player.left--;
    player.top += 15;
    CHECK(Orb_PlayerHitTest(&player, 0));
    player.top++;
    CHECK(!Orb_PlayerHitTest(&player, 0));
    player.top--;
    player.invincible = true;
    CHECK(!Orb_PlayerHitTest(&player, 0));
    player.invincible = false;
    player.invincible_against_orb = true;
    CHECK(!Orb_PlayerHitTest(&player, 0));
    CHECK_EQ_INT(g_Random->seed, 1);
}

TEST(player_repulsion_keeps_center_rng_bug_and_enum_order)
{
    M_Fresh();
    Random_Seed(5);
    ORB_PLAYER player = {
        .left = g_Orb->left,
        .top = g_Orb->top,
        .invincible = true,
    };
    CHECK(!Orb_PlayerHitTest(&player, 3));
    CHECK_EQ_INT(g_Orb->velocity_x, ORB_X_LEFT_4);
    CHECK(g_Orb->force == -12.0);
    CHECK_EQ_INT(g_Random->seed, 2099511571);
    Random_Seed(1);
    CHECK(!Orb_PlayerHitTest(&player, 1));
    CHECK_EQ_INT(g_Orb->velocity_x, ORB_X_STILL);
    CHECK_EQ_INT(g_Random->seed, 2156045615);
    static const ORB_VELOCITY_X speeds[] = {
        ORB_X_STILL, ORB_X_LEFT_4, ORB_X_RIGHT_4, ORB_X_RIGHT_8, ORB_X_LEFT_8,
    };
    for (int16_t i = 0; i < 5; i++) {
        CHECK(!Orb_PlayerHitTest(&player, (int16_t)(100 + i)));
        CHECK_EQ_INT(g_Orb->velocity_x, speeds[i]);
        CHECK(g_Orb->force == -10.0);
    }
    const uint32_t after = g_Random->seed;
    player.left += 40;
    CHECK(!Orb_PlayerHitTest(&player, 3));
    CHECK_EQ_INT(g_Random->seed, after);
    CHECK_EQ_INT(g_Orb->velocity_x, ORB_X_LEFT_8);
    player.left--;
    player.top += 31;
    CHECK(!Orb_PlayerHitTest(&player, 25));
    CHECK_EQ_INT(g_Orb->velocity_x, ORB_X_LEFT_4);
    CHECK(g_Orb->force == -1.0);
}

TEST(render_restores_current_sprite_mask_at_quantized_previous_position)
{
    static uint8_t
        pixels[(ORB_FIRST_IMAGE + ORB_IMAGE_COUNT) * PTN_WIDTH * PTN_HEIGHT];
    Video_Init(&g_HeapAllocator);
    Video_SelectDrawingPage(1);
    Video_SelectVisiblePage(1);
    PTN sprites = {
        .count = ORB_FIRST_IMAGE + ORB_IMAGE_COUNT,
        .pixels = pixels,
    };
    memset(g_Video->pages[0], 6, VIDEO_PAGE_SIZE);
    memset(g_Video->pages[1], 9, VIDEO_PAGE_SIZE);
    memset(pixels, PTN_TRANSPARENT, sizeof(pixels));
    pixels[(ORB_FIRST_IMAGE + 1) * PTN_WIDTH * PTN_HEIGHT] = 2;
    pixels[(ORB_FIRST_IMAGE + 1) * PTN_WIDTH * PTN_HEIGHT + 31] = 0;
    Orb_Erase(&sprites, 19, 70, 1);
    CHECK_EQ_INT(Th01Test_Pixel(0, 16, 70), 9);
    CHECK_EQ_INT(Th01Test_Pixel(0, 47, 70), 9);
    CHECK_EQ_INT(Th01Test_Pixel(0, 17, 70), 6);
    CHECK_EQ_INT(g_Video->drawing_page, 0);
    CHECK_EQ_INT(g_Video->visible_page, 1);
    Orb_Put(&sprites, 19, 70, 1);
    CHECK_EQ_INT(Th01Test_Pixel(0, 16, 70), 2);
    CHECK_EQ_INT(Th01Test_Pixel(0, 47, 70), 0);
    CHECK_EQ_INT(Th01Test_Pixel(0, 17, 70), 6);
    CHECK_EQ_INT(Th01Test_Pixel(1, 16, 70), 9);
    Mem_Free(g_Video->pages[0]);
}

TEST(render_wall_overshoot_wraps_rows_within_visible_page)
{
    static uint8_t
        pixels[(ORB_FIRST_IMAGE + ORB_IMAGE_COUNT) * PTN_WIDTH * PTN_HEIGHT];
    Video_Init(&g_HeapAllocator);
    PTN sprites = {
        .count = ORB_FIRST_IMAGE + ORB_IMAGE_COUNT,
        .pixels = pixels,
    };
    memset(g_Video->pages[0], 6, VIDEO_PAGE_SIZE);
    memset(g_Video->pages[1], 9, VIDEO_PAGE_SIZE);
    memset(pixels, PTN_TRANSPARENT, sizeof(pixels));
    pixels[ORB_FIRST_IMAGE * PTN_WIDTH * PTN_HEIGHT] = 2;
    pixels[ORB_FIRST_IMAGE * PTN_WIDTH * PTN_HEIGHT + 31] = 3;
    Orb_Put(&sprites, -4, 64, 0);
    CHECK_EQ_INT(Th01Test_Pixel(0, 632, 63), 2);
    CHECK_EQ_INT(Th01Test_Pixel(0, 23, 64), 3);
    Orb_Erase(&sprites, -4, 64, 0);
    CHECK_EQ_INT(Th01Test_Pixel(0, 632, 63), 9);
    CHECK_EQ_INT(Th01Test_Pixel(0, 23, 64), 9);
    Orb_Put(&sprites, 612, 64, 0);
    CHECK_EQ_INT(Th01Test_Pixel(0, 608, 64), 2);
    CHECK_EQ_INT(Th01Test_Pixel(0, 639, 64), 3);
    Orb_Put(&sprites, 616, 64, 0);
    CHECK_EQ_INT(Th01Test_Pixel(0, 616, 64), 2);
    CHECK_EQ_INT(Th01Test_Pixel(0, 7, 65), 3);
    Orb_Put(&sprites, -8, 0, 0);
    CHECK_EQ_INT(Th01Test_Pixel(0, 23, 0), 3);
    CHECK_EQ_INT(Th01Test_Pixel(0, 632, 399), 6);
    Mem_Free(g_Video->pages[0]);
}
