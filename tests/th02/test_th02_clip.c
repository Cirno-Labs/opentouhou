#include "tests/test.h"
#include "th02/display/draw.h"

static void M_Check(
    const int16_t left, const int16_t top, const int16_t right,
    const int16_t bottom)
{
    CHECK_EQ_INT(g_DrawClip->left, left);
    CHECK_EQ_INT(g_DrawClip->top, top);
    CHECK_EQ_INT(g_DrawClip->right, right);
    CHECK_EQ_INT(g_DrawClip->bottom, bottom);
}

TEST(presets_install_inclusive_bounds)
{
    Draw_ClipSetPlayfield();
    M_Check(32, 0, 416, 399);
    Draw_ClipReset();
    M_Check(0, 0, 639, 399);
    Draw_ClipSetSidePanel();
    M_Check(416, 0, 639, 399);
    Draw_ClipSetSummonArea();
    M_Check(32, 16, 416, 320);
    Draw_ClipSetScoreTable();
    M_Check(128, 96, 512, 304);
    Draw_ClipReset();
    M_Check(0, 0, 639, 399);
}
