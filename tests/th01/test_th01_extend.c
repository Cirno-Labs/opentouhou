#include "tests/test.h"
#include "tests/th01/th01_session.h"
#include "tests/th01/th01_video.h"
#include "tests/th01/th01_world.h"
#include "th01/extend.h"
#include "th01/session.h"

#include "core/base/arena.h"

#include <string.h>

// Loads the HUD sprites that an award draws into. The HUD keeps a pointer
// to them, so they outlive the call.
static void M_Begin(ARENA *const arena)
{
    Th01Test_ResetWorld();
    Arena_Init(arena, "extend", 1024 * 1024);
    const ALLOCATOR *const a = Arena_Allocator(arena);
    Video_Init(a);
    Hud_Init(a);
    static PTN sprites;
    sprites = (PTN) { .count = 1, .pixels = Allocator_Alloc(a, 1024) };
    memset(sprites.pixels, 3, 1024);
    Hud_Load(nullptr, &sprites, nullptr);
}

// Runs one update at score from no lives and reports whether it awarded one.
static bool M_Awards(const uint32_t score)
{
    TestSession_Edit()->lives = 0;
    Stage_BeginRun(score, g_Stage->flip_cycle);
    Extend_Update();
    return g_Session->lives == 1;
}

TEST(threshold_uses_unsigned_score_and_one_award_per_call)
{
    ARENA arena;
    M_Begin(&arena);
    TestSession_Edit()->lives = 1;
    Extend_Reset(0);
    Stage_BeginRun(399999, g_Stage->flip_cycle);
    Extend_Update();
    CHECK_EQ_INT(g_Session->lives, 1);
    Stage_BeginRun(UINT32_C(0x80000000), g_Stage->flip_cycle);
    Extend_Update();
    CHECK_EQ_INT(g_Session->lives, 2);
    CHECK_EQ_INT(g_Session->resident_lives, 2);
    CHECK_EQ_INT(g_Pellets->speed, 1);
    Arena_Free(&arena);
}

TEST(update_caps_lives_but_still_advances_next)
{
    ARENA arena;
    M_Begin(&arena);
    TestSession_Edit()->lives = 6;
    Extend_Reset(0);
    Stage_BeginRun(400000, g_Stage->flip_cycle);
    Extend_Update();
    CHECK_EQ_INT(g_Session->lives, 6);
    CHECK_EQ_INT(g_Session->resident_lives, 0);
    CHECK(!M_Awards(799999));
    CHECK(M_Awards(800000));
    Arena_Free(&arena);
}

TEST(update_wraps_the_threshold_product_and_the_counter)
{
    ARENA arena;
    M_Begin(&arena);
    // -800000 as signed score bits gives the threshold index -1.
    Extend_Reset(UINT32_C(0xfff3cb00));
    CHECK(!M_Awards(400000));
    CHECK(M_Awards(UINT32_MAX));
    CHECK(M_Awards(0));
    CHECK(!M_Awards(399999));
    // 0x7fffffff gives 5369; climb to 32767, then wrap to -32768.
    Extend_Reset(UINT32_C(0x7fffffff));
    for (int32_t next = 5369; next <= 32767; next++) {
        CHECK(M_Awards(UINT32_MAX));
    }
    CHECK(!M_Awards(UINT32_C(4072669183)));
    CHECK(M_Awards(UINT32_C(4072669184)));
    Arena_Free(&arena);
}

TEST(reset_uses_signed_resident_score_division)
{
    ARENA arena;
    M_Begin(&arena);
    static const struct {
        uint32_t score;
        uint32_t below;
        uint32_t at;
    } cases[] = {
        { 0, 399999, 400000 },
        { 399999, 399999, 400000 },
        { 400000, 799999, 800000 },
        { UINT32_C(0x7fffffff), UINT32_C(2147599999), UINT32_C(2147600000) },
        { UINT32_C(0x80000000), UINT32_C(2148167295), UINT32_C(2148167296) },
        { UINT32_MAX, 399999, 400000 },
    };
    for (size_t i = 0; i < ARRAY_SIZE(cases); i++) {
        Extend_Reset(cases[i].score);
        CHECK(!M_Awards(cases[i].below));
        CHECK(M_Awards(cases[i].at));
    }
    Arena_Free(&arena);
}
