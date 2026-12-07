#include "tests/test.h"
#include "tests/th01/th01_video.h"
#include "tests/th01/th01_world.h"
#include "th01/particles.h"

#include "core/base/arena.h"
#include "pc98/zun/master_rng.h"
#include "pc98/zun/random.h"

#include <string.h>

TEST(first_spawn_skips_zero_and_uses_shared_randomness)
{
    Th01Test_ResetWorld();
    ARENA arena;
    Arena_Init(&arena, "particles", 1024 * 1024);
    Video_Init(Arena_Allocator(&arena));
    Video_SelectDrawingPage(1);
    Particles_Init();
    Random_Seed(1);
    Particles_UpdateAndRender(PARTICLES_TOP, 7);
    CHECK_EQ_INT(g_Random->seed, 1);
    CHECK_EQ_INT(g_Video->drawing_page, 1);
    uint32_t expected_rng = g_Random->seed;
    const int16_t speed = (int16_t)(MasterRng_Next(&expected_rng) % 10 + 1);
    const int16_t left = (int16_t)(MasterRng_Next(&expected_rng) % 640);
    Particles_UpdateAndRender(PARTICLES_TOP, 7);
    CHECK_EQ_INT(g_Random->seed, expected_rng);
    CHECK_EQ_INT(Th01Test_Pixel(0, left, speed), 7);
    CHECK_EQ_INT(g_Video->drawing_page, 0);
    Arena_Free(&arena);
}
