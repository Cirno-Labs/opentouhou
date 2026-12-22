#include "tests/gfx_recorder.h"
#include "tests/test.h"
#include "th06/playfield.h"

#include "core/gfx/draw.h"
#include "core/math/common.h"
#include "core/math/x87.h"

#include <math.h>
#include <string.h>

TEST(screen_sprites_keep_their_pixels_and_use_viewport_depth)
{
    Playfield_Reset();
    Playfield_Update();
    Playfield_SetFixedCamera();
    const MAT4 world = Mat4_Identity();
    const ANM_DRAW screen = Playfield_GetScreenDraw();
    const VEC3 player = Mat4_Project(
        (VEC3) { 224, 96, 0.49f }, &screen.view.viewport,
        &screen.view.projection, &screen.view.view, &world);
    CHECK(fabsf(player.x - 224.0f) < 0.0001f);
    CHECK(fabsf(player.y - 96.0f) < 0.0001f);
    CHECK(fabsf(player.z - 0.245f) < 0.000001f);
    CHECK(screen.view.viewport.x == 32.0f);
    CHECK(screen.view.viewport.width == 384.0f);
    const ANM_DRAW camera = Playfield_GetDraw();
    const VEC3 enemy = Mat4_Project(
        (VEC3) { 192, -96, 0.494f }, &camera.view.viewport,
        &camera.view.projection, &camera.view.view, &world);
    CHECK(player.z < enemy.z);

    Playfield_Update();
    const GFX_VIEW background = Playfield_GetScreenDraw().view;
    const VEC3 back = Mat4_Project(
        (VEC3) { 224, 96, 0.49f }, &background.viewport, &background.projection,
        &background.view, &world);
    CHECK(fabsf(back.z - 0.745f) < 0.000001f);
}

TEST(update_clears_the_depth_inside_the_viewport_only)
{
    GfxRecorder_Start();
    Gfx_BeginTick((GFX_COLOR) {});
    Playfield_Reset();
    Playfield_SetArea((PLAY_RECT) { 46.0f, 30.0f, 369.0f, 433.0f });
    Playfield_Update();
    CHECK(GfxRecorder_ClearCount() == 1);
    const GFX_RECORDED_CLEAR *const clear = GfxRecorder_LastClear();
    CHECK(clear->flags == GFX_CLEAR_DEPTH);
    CHECK(clear->view.scissor_x == 46.0f);
    CHECK(clear->view.scissor_y == 30.0f);
    CHECK(clear->view.scissor_width == 369.0f);
    CHECK(clear->view.scissor_height == 433.0f);
    Gfx_EndTick();
    GfxRecorder_Stop();
}

TEST(reset_places_the_area_and_the_player_area)
{
    Playfield_SetArea((PLAY_RECT) { 40.0f, 20.0f, 300.0f, 400.0f });
    Playfield_Reset();
    CHECK(g_Playfield->area.x == 32.0f);
    CHECK(g_Playfield->area.y == 16.0f);
    CHECK(g_Playfield->area.width == 384.0f);
    CHECK(g_Playfield->area.height == 448.0f);
    CHECK(g_Playfield->player_area.x == 8.0f);
    CHECK(g_Playfield->player_area.height == 416.0f);
}

TEST(a_box_touching_an_edge_is_in_the_area)
{
    Playfield_Reset();
    CHECK(Playfield_IsInArea(-4.0f, 100.0f, 8.0f, 8.0f));
    CHECK(Playfield_IsInArea(388.0f, 100.0f, 8.0f, 8.0f));
    CHECK(!Playfield_IsInArea(-4.5f, 100.0f, 8.0f, 8.0f));
    CHECK(!Playfield_IsInArea(100.0f, 452.5f, 8.0f, 8.0f));
}

TEST(the_area_check_reads_its_current_size)
{
    Playfield_Reset();
    Playfield_SetArea((PLAY_RECT) { 32.0f, 16.0f, 376.0f, 448.0f });
    CHECK(!Playfield_IsInArea(381.0f, 100.0f, 8.0f, 8.0f));
}

TEST(a_nan_position_is_in_the_area)
{
    Playfield_Reset();
    CHECK(Playfield_IsInArea(NAN, NAN, 8.0f, 8.0f));
}

TEST(the_camera_uses_truncated_viewport_dimensions)
{
    Playfield_Reset();
    Playfield_SetArea((PLAY_RECT) { 32.0f, 16.0f, 383.75f, 447.75f });
    Playfield_SetCameraOffset((VEC3) { 0.0f, 0.0f, 1.0f });
    Playfield_Update();
    CHECK(g_Playfield->viewport.width == 383.0f);
    CHECK(g_Playfield->viewport.height == 447.0f);
    CHECK(
        g_Playfield->camera.view.m[3][2]
        == (447.0f / 2.0f) / X87_Tan(MATH_PI_RATIO(1, 6) / 2.0f));
    const MAT4 fixed = g_Playfield->camera.view;
    Playfield_SetCameraOffset((VEC3) { 10.0f, 0.0f, 2.0f });
    Playfield_SetFixedCamera();
    CHECK(memcmp(&fixed, &g_Playfield->camera.view, sizeof(fixed)) == 0);
}
