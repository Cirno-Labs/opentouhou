#include "tests/chain_probe.h"
#include "tests/gfx_recorder.h"
#include "tests/test.h"
#include "th095/game_time.h"
#include "th095/render.h"
#include "th095/screen_effect.h"

#include "core/base/color.h"
#include "core/gfx.h"
#include "stg/chain.h"
#include "stg/random.h"

#include <math.h>

static void M_Setup(void)
{
    Chain_Shutdown();
    Chain_Init();
    GameTime_Resume();
    GfxRecorder_Start();
}

static void M_Teardown(void)
{
    Chain_Shutdown();
    Chain_Init();
    GameTime_Resume();
    GfxRecorder_Stop();
}

static void M_Run(const int32_t calcs)
{
    for (int32_t i = 0; i < calcs; i++) {
        Chain_RunCalc();
    }
}

// Draws the effects and returns the alpha of quad index, or -1 for none.
static int M_DrawnAlpha(const int32_t index)
{
    Gfx_BeginTick((GFX_COLOR) {});
    Chain_RunDraw();
    Gfx_EndTick();
    if (GfxRecorder_QuadCount() <= index) {
        return -1;
    }
    return GfxRecorder_Quad(index)->vertices[0].color.alpha;
}

TEST(a_flash_fades_the_play_area_from_its_alpha)
{
    M_Setup();
    ScreenEffect_Flash(29, 4, 1, COLOR_ARGB(0xc0, 0xff, 0xaf, 0xcf));
    CHECK_EQ_INT(M_DrawnAlpha(0), 0);
    Chain_RunCalc();
    CHECK_EQ_INT(M_DrawnAlpha(0), 0xc0);
    const GFX_VERTEX *const quad = GfxRecorder_Quad(0)->vertices;
    CHECK(quad[0].position.x == 128.0f && quad[0].position.y == 16.0f);
    CHECK(quad[2].position.x == 512.0f && quad[2].position.y == 464.0f);
    CHECK_EQ_INT(quad[0].color.red, 0xff);
    CHECK_EQ_INT(quad[0].color.green, 0xaf);
    CHECK_EQ_INT(quad[0].color.blue, 0xcf);
    Chain_RunCalc();
    CHECK_EQ_INT(M_DrawnAlpha(0), 0x90);
    M_Run(2);
    CHECK_EQ_INT(M_DrawnAlpha(0), 0x30);
    Chain_RunCalc();
    CHECK(ChainProbe_GetCalc()->next == nullptr);
    M_Teardown();
}

TEST(a_flash_truncates_the_faded_part_before_subtracting)
{
    M_Setup();
    ScreenEffect_Flash(29, 3, 1, COLOR_ARGB(0x50, 0xff, 0xff, 0xff));
    M_Run(2);
    // 80 - trunc(26.67), not trunc(80 - 26.67).
    CHECK_EQ_INT(M_DrawnAlpha(0), 54);
    M_Teardown();
}

TEST(a_flash_runs_at_the_game_speed)
{
    M_Setup();
    GameTime_SlowDown(0.5f);
    ScreenEffect_Flash(29, 2, 1, COLOR_ARGB(0x80, 0xff, 0xff, 0xff));
    const int expected[4] = { 128, 96, 64, 32 };
    for (int i = 0; i < 4; i++) {
        Chain_RunCalc();
        CHECK_EQ_INT(M_DrawnAlpha(0), expected[i]);
    }
    M_Teardown();
}

TEST(each_flash_after_the_first_starts_a_frame_in)
{
    M_Setup();
    ScreenEffect_Flash(29, 2, 3, COLOR_ARGB(0x80, 0xff, 0xff, 0xff));
    const int expected[6] = { 128, 64, 0, 64, 0, 64 };
    for (int i = 0; i < 6; i++) {
        Chain_RunCalc();
        CHECK_EQ_INT(M_DrawnAlpha(0), expected[i]);
    }
    Chain_RunCalc();
    CHECK(ChainProbe_GetCalc()->next == nullptr);
    M_Teardown();
}

TEST(flashes_started_every_frame_all_run_and_free_with_the_chain)
{
    M_Setup();
    for (int i = 0; i < 8; i++) {
        ScreenEffect_Flash(29, 20, 1, COLOR_ARGB(0x80, 0, 0, 0));
        Chain_RunCalc();
    }
    CHECK_EQ_INT(M_DrawnAlpha(7), 0x80);
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 8);
    M_Teardown();
}

// Returns whether the play area's camera moved by 0 or amount on each
// axis.
static bool M_ShookBy(const float amount)
{
    const VEC2 origin = Render_GetCamera(RENDER_STAGE_PLAY_AREA)->origin;
    const float x = fabsf(origin.x);
    const float y = fabsf(origin.y);
    return (x == 0.0f || x == amount) && (y == 0.0f || y == amount);
}

TEST(a_shake_rises_holds_and_falls_then_ends)
{
    M_Setup();
    Random_Seed(1);
    ScreenEffect_ShakeRamp(8, 2, 1, 2);
    const float amounts[4] = { 4.0f, 8.0f, 8.0f, 4.0f };
    for (int32_t i = 0; i < 4; i++) {
        M_Run(1);
        CHECK(M_ShookBy(amounts[i]));
        CHECK(ChainProbe_GetCalc()->next != nullptr);
        CHECK_EQ_INT(g_Random->generated, 4 * (i + 1));
    }
    M_Run(1);
    CHECK(ChainProbe_GetCalc()->next == nullptr);
    CHECK_EQ_INT(g_Random->generated, 16);
    M_Teardown();
}
