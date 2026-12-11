#include "tests/test.h"
#include "th08/playfield.h"

#include <math.h>

TEST(reset_places_the_area_and_the_player_area)
{
    Playfield_Reset();
    CHECK(g_Playfield->area.x == 32.0f);
    CHECK(g_Playfield->area.y == 16.0f);
    CHECK(g_Playfield->area.width == 384.0f);
    CHECK(g_Playfield->area.height == 448.0f);
    CHECK(g_Playfield->player_area.x == 8.0f);
    CHECK(g_Playfield->player_area.height == 416.0f);
}

TEST(update_sets_the_viewport_from_the_area)
{
    Playfield_Reset();
    Playfield_SetViewport(true);
    CHECK(g_Playfield->viewport.width == 640.0f);
    Playfield_Update();
    CHECK(g_Playfield->viewport.x == 32.0f);
    CHECK(g_Playfield->viewport.width == 384.0f);
    CHECK(g_Playfield->viewport.min_z == 0.0f);
    CHECK(g_Playfield->viewport.max_z == 1.0f);
}

TEST(a_box_touching_an_edge_is_in_the_area)
{
    Playfield_Reset();
    CHECK(Playfield_IsInArea(-4.0f, 100.0f, 8.0f, 8.0f));
    CHECK(Playfield_IsInArea(388.0f, 100.0f, 8.0f, 8.0f));
    CHECK(Playfield_IsInArea(100.0f, 452.0f, 8.0f, 8.0f));
    CHECK(!Playfield_IsInArea(-4.5f, 100.0f, 8.0f, 8.0f));
    CHECK(!Playfield_IsInArea(388.5f, 100.0f, 8.0f, 8.0f));
    CHECK(!Playfield_IsInArea(100.0f, -4.5f, 8.0f, 8.0f));
    CHECK(!Playfield_IsInArea(100.0f, 452.5f, 8.0f, 8.0f));
}

TEST(a_nan_coordinate_is_in_the_area)
{
    Playfield_Reset();
    CHECK(Playfield_IsInArea(NAN, NAN, 8.0f, 8.0f));
}
