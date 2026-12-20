#include "tests/test.h"
#include "th09/playfield.h"

#include <math.h>

TEST(reset_places_the_area_the_player_area_and_the_viewports)
{
    Playfield_Reset();
    CHECK(g_Playfield->area.x == -144.0f);
    CHECK(g_Playfield->area.width == 288.0f);
    CHECK(g_Playfield->area.height == 448.0f);
    CHECK(g_Playfield->player_area.x == -136.0f);
    CHECK(g_Playfield->player_area.height == 416.0f);
    CHECK(g_Playfield->viewports[SIDE_P1].x == 16.0f);
    CHECK(g_Playfield->viewports[SIDE_P2].x == 336.0f);
    CHECK(g_Playfield->viewports[SIDE_P2].width == 288.0f);
    CHECK(g_Playfield->viewports[SIDE_SHARED].width == 640.0f);
    CHECK(g_Playfield->viewports[SIDE_SHARED].max_z == 1.0f);
}

TEST(reset_clears_the_shakes)
{
    Playfield_SetShake(SIDE_P2, (VEC2) { 3.0f, -2.0f });
    CHECK(g_Playfield->shakes[SIDE_P2].x == 3.0f);
    Playfield_Reset();
    CHECK(g_Playfield->shakes[SIDE_P2].x == 0.0f);
    CHECK(g_Playfield->shakes[SIDE_P2].y == 0.0f);
}

TEST(draws_take_the_shake_of_their_side)
{
    Playfield_Reset();
    Playfield_SetShake(SIDE_P2, (VEC2) { 3.0f, -2.0f });
    const ANM_DRAW p2 = Playfield_GetDraw(SIDE_P2);
    CHECK(p2.shake.x == 3.0f);
    CHECK(p2.shake.y == -2.0f);
    const ANM_DRAW p1 = Playfield_GetDraw(SIDE_P1);
    CHECK(p1.shake.x == 0.0f);
    CHECK(p1.shake.y == 0.0f);
    Playfield_Reset();
}

TEST(to_screen_offsets_by_the_viewport_of_the_side)
{
    Playfield_Reset();
    const VEC3 p1 = Playfield_ToScreen(SIDE_P1, (VEC3) { 0.0f, 10.0f, 0.5f });
    CHECK(p1.x == 160.0f);
    CHECK(p1.y == 26.0f);
    CHECK(p1.z == 0.5f);
    const VEC3 p2 = Playfield_ToScreen(SIDE_P2, (VEC3) { -144.0f, 0.0f, 0.0f });
    CHECK(p2.x == 336.0f);
    CHECK(p2.y == 16.0f);
}

TEST(from_screen_undoes_to_screen)
{
    Playfield_Reset();
    const VEC3 p2 =
        Playfield_FromScreen(SIDE_P2, (VEC3) { 336.0f, 16.0f, 0.5f });
    CHECK(p2.x == -144.0f);
    CHECK(p2.y == 0.0f);
    CHECK(p2.z == 0.5f);
}

TEST(a_box_touching_an_edge_is_in_the_area)
{
    Playfield_Reset();
    CHECK(Playfield_IsInArea(-148.0f, 100.0f, 8.0f, 8.0f));
    CHECK(Playfield_IsInArea(148.0f, 100.0f, 8.0f, 8.0f));
    CHECK(Playfield_IsInArea(0.0f, 452.0f, 8.0f, 8.0f));
    CHECK(!Playfield_IsInArea(-148.5f, 100.0f, 8.0f, 8.0f));
    CHECK(!Playfield_IsInArea(148.5f, 100.0f, 8.0f, 8.0f));
    CHECK(!Playfield_IsInArea(0.0f, -4.5f, 8.0f, 8.0f));
    CHECK(!Playfield_IsInArea(0.0f, 452.5f, 8.0f, 8.0f));
}

TEST(a_nan_coordinate_is_in_the_area)
{
    CHECK(Playfield_IsInArea(NAN, NAN, 8.0f, 8.0f));
}

TEST(the_draw_of_a_side_uses_its_view)
{
    Playfield_Reset();
    const ANM_DRAW draw = Playfield_GetDraw(SIDE_P2);
    CHECK_EQ_INT(draw.view.id, ANM_VIEW_PLAY_AREA + SIDE_P2);
    CHECK(draw.view.viewport.x == 336.0f);
    CHECK(draw.interpolate);
}
