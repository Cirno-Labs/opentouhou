#include "tests/test.h"
#include "th01/display/video.h"
#include "th01/player/shots.h"
#include "th01/random.h"

#include "core/base/memory.h"

// Places the Orb at rest with force age 90 and rotation frame 7.
static void M_PlaceOrb(const int16_t left, const int16_t top)
{
    Orb_Init();
    Orb_Teleport(left, top);
    Orb_SetVelocityX(ORB_X_LEFT_4);
    for (int i = 0; i < 7; i++) {
        Orb_AdvanceMotion();
    }
    Orb_Teleport(left, top);
    Orb_SetVelocityX(ORB_X_STILL);
    Orb_NewForce(ORB_FORCE_IMMEDIATE, 0);
    for (int i = 0; i < 90; i++) {
        Orb_AdvanceForceFrame();
    }
}

TEST(requires_shot_image_before_ticks)
{
    uint8_t pixels[2048] = {};
    PTN sprites = { .count = 1, .pixels = pixels };
    CHECK(!Result_Ignore(Shots_ValidateSprites(&sprites)));
    sprites.count = 2;
    CHECK(IS_OK(Shots_ValidateSprites(&sprites)));
    sprites.pixels = nullptr;
    CHECK(!Result_Ignore(Shots_ValidateSprites(&sprites)));
}

TEST(spawn_uses_first_free_slot)
{
    Video_Init(&g_HeapAllocator);
    uint8_t pixels[2048] = {};
    PTN sprites = { .count = 2, .pixels = pixels };
    Shots_Init();
    Orb_Init();
    CHECK(!Shots_Add(-1, 368));
    CHECK(!Shots_Add(640, 368));
    CHECK(Shots_Add(0, 368));
    CHECK(Shots_HitTestPellet(0, 368));
    for (int32_t i = 1; i < 8; i++) {
        CHECK(Shots_Add(i == 7 ? 639 : 0, i == 3 ? 70 : 368));
        CHECK(g_Shots->slots[i].moving);
    }
    CHECK(!Shots_Add(320, 368));
    Shots_UpdateAndRender(&sprites);
    CHECK(!g_Shots->slots[3].moving);
    CHECK_EQ_INT(g_Shots->slots[3].decay_frame, 0);
    CHECK(Shots_Add(16, -3));
    CHECK_EQ_INT(g_Shots->slots[3].left, 16);
    CHECK_EQ_INT(g_Shots->slots[3].top, -3);
    Mem_Free(g_Video->pages[0]);
}

TEST(orb_collision_has_strict_bounds_and_extra_motion)
{
    Random_Seed(1);
    for (int16_t dx = -17; dx <= 33; dx++) {
        for (int16_t dy = -17; dy <= 33; dy++) {
            Shots_Init();
            Shots_Add((int16_t)(300 + dx), (int16_t)(200 + dy));
            M_PlaceOrb(300, 200);
            const bool expected = dx > -16 && dx < 32 && dy > -16 && dy < 32;
            CHECK(Shots_HitTestOrb(0) == expected);
            CHECK(g_Shots->slots[0].moving == !expected);
            CHECK_EQ_INT(g_Orb->rotation_frame, 7);
            CHECK_EQ_INT(g_Orb->force_frame, expected ? 0 : 90);
            if (expected) {
                CHECK_EQ_INT(g_Orb->left, dx > 8 ? 296 : dx == 8 ? 300 : 304);
                CHECK(g_Orb->top < 200);
            }
        }
    }
    CHECK_EQ_INT(g_Random->seed, 1);
}

TEST(update_tests_orb_before_top_clip_and_skips_portals)
{
    Video_Init(&g_HeapAllocator);
    uint8_t pixels[2048] = {};
    PTN sprites = { .count = 2, .pixels = pixels };
    Random_Seed(1);
    Shots_Init();
    Shots_Add(300, 70);
    Shots_Add(400, 76);
    Orb_Init();
    Orb_Teleport(300, 64);
    Shots_UpdateAndRender(&sprites);
    CHECK(!g_Shots->slots[0].moving);
    CHECK(g_Shots->slots[1].moving);
    CHECK_EQ_INT(g_Shots->slots[1].top, 64);
    Shots_Add(300, 70);
    Orb_Init();
    Orb_Teleport(300, 64);
    Orb_EnterPortal();
    Shots_UpdateAndRender(&sprites);
    CHECK_EQ_INT(g_Orb->left, 300);
    CHECK_EQ_INT(g_Orb->top, 64);
    CHECK(!g_Shots->slots[0].moving);
    Mem_Free(g_Video->pages[0]);
}

TEST(pellet_margins_are_inclusive_and_first_hit_wins)
{
    Video_Init(&g_HeapAllocator);
    for (int16_t dx = -15; dx <= 7; dx++) {
        for (int16_t dy = -15; dy <= 7; dy++) {
            Shots_Init();
            Shots_Add((int16_t)(300 + dx), (int16_t)(200 + dy));
            Shots_Add((int16_t)(300 + dx), (int16_t)(200 + dy));
            const bool expected = dx >= -14 && dx <= 6 && dy >= -14 && dy <= 6;
            CHECK(Shots_HitTestPellet(300, 200) == expected);
            CHECK(g_Shots->slots[1].moving);
            if (expected) {
                CHECK(!g_Shots->slots[0].moving);
                CHECK_EQ_INT(g_Shots->slots[0].decay_frame, 1);
            }
        }
    }
    Mem_Free(g_Video->pages[0]);
}

TEST(boss_inclusive_hit_and_decay_image_sequence)
{
    Video_Init(&g_HeapAllocator);
    uint8_t pixels[2048] = {};
    PTN sprites = { .count = 2, .pixels = pixels };
    Shots_Init();
    Shots_Add(340, 220);
    CHECK(Shots_HitTestBoss(300, 200, 40, 20));
    CHECK(!g_Shots->slots[0].moving);
    CHECK_EQ_INT(g_Shots->slots[0].decay_frame, 1);
    Orb_Init();
    Orb_EnterPortal();
    Random_Seed(1);
    for (int32_t frame = 1; frame <= 7; frame++) {
        Shots_UpdateAndRender(&sprites);
        CHECK_EQ_INT(g_Shots->slots[0].decay_frame, frame == 7 ? 0 : frame + 1);
        CHECK(!g_Shots->slots[0].moving);
    }
    CHECK_EQ_INT(g_Shots->slots[0].decay_frame, 0);
    CHECK(!g_Shots->slots[0].moving);
    Mem_Free(g_Video->pages[0]);
}

TEST(reset_erases_moving_and_decaying_in_slot_order)
{
    Video_Init(&g_HeapAllocator);
    Shots_Init();
    Shots_Add(10, 100);
    Shots_Add(20, 200);
    CHECK(Shots_HitTestPellet(20, 200));
    Shots_Add(30, 300);
    Shots_EraseAndReset();
    for (int32_t i = 0; i < 3; i++) {
        CHECK(!g_Shots->slots[i].moving);
        CHECK_EQ_INT(g_Shots->slots[i].decay_frame, 0);
    }
    Mem_Free(g_Video->pages[0]);
}
