#include "tests/test.h"
#include "th11/playfield.h"

static const VEC3 m_Positions[] = {
    { -192, 0, 3 },  { 192, 448, -5 },        { -184, 32, 1 },
    { 184, 432, 0 }, { 0.25f, -0.5f, 77.5f }, { -223.75f, -15.75f, -2 },
};

TEST(the_playfield_and_player_bounds_match_fixed_point_movement_limits)
{
    CHECK(g_Playfield->area.x == -192 && g_Playfield->area.width == 384);
    CHECK(g_Playfield->area.y == 0 && g_Playfield->area.height == 448);
    CHECK(g_Playfield->player_area.x == -184);
    CHECK(g_Playfield->player_area.y == 32);
    CHECK(g_Playfield->player_area.width == 368);
    CHECK(g_Playfield->player_area.height == 400);
    CHECK(g_Playfield->viewport.x == 32 && g_Playfield->viewport.y == 16);
    CHECK(
        g_Playfield->viewport.width == 384
        && g_Playfield->viewport.height == 448);
    CHECK(g_Playfield->viewport.min_z == 0 && g_Playfield->viewport.max_z == 1);
}

TEST(centered_positions_map_to_screen_with_fractional_coordinates_and_z_kept)
{
    for (int32_t i = 0; i < 6; i++) {
        const VEC3 screen = Playfield_ToScreen(m_Positions[i]);
        CHECK(screen.x == m_Positions[i].x + 224);
        CHECK(screen.y == m_Positions[i].y + 16);
        CHECK(screen.z == m_Positions[i].z);
        const VEC3 centered = Playfield_FromScreen(screen);
        CHECK(centered.x == m_Positions[i].x && centered.y == m_Positions[i].y);
        CHECK(centered.z == m_Positions[i].z);
    }
}

TEST(screen_mapping_rounds_each_step_to_float)
{
    // One rounding in double would give 0x1.d7502ep+7.
    const VEC3 screen = Playfield_ToScreen((VEC3) { 0x1.7502d4p+3f, 0, 0 });
    CHECK(screen.x == 0x1.d7502cp+7f);
}
