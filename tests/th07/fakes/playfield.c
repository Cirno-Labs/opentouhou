// Implements th07/playfield.h as the real one does, with the playfield in
// fake_Playfield so that a test can move the area.
#include "th07/playfield.h"

#include "tests/th07/fakes/fake.h"

#include <string.h>

PLAYFIELD fake_Playfield;
const PLAYFIELD *const g_Playfield = &fake_Playfield;

void Playfield_Reset(void)
{
    memset(&fake_Playfield, 0, sizeof(fake_Playfield));
    Playfield_ResetArea();
    fake_Playfield.player_area = (PLAY_RECT) { 8.0f, 16.0f, 368.0f, 416.0f };
}

void Playfield_ResetArea(void)
{
    fake_Playfield.area = (PLAY_RECT) { 32.0f, 16.0f, 384.0f, 448.0f };
}

void Playfield_Update(void)
{
    Playfield_SetViewport(false);
    fake_Playfield.viewport.min_z = 0.0f;
    fake_Playfield.viewport.max_z = 1.0f;
}

void Playfield_SetViewport(const bool whole_screen)
{
    VIEWPORT *const viewport = &fake_Playfield.viewport;
    const PLAY_RECT *const area = &fake_Playfield.area;
    viewport->x = whole_screen ? 0.0f : (float)(uint32_t)area->x;
    viewport->y = whole_screen ? 0.0f : (float)(uint32_t)area->y;
    viewport->width = whole_screen ? 640.0f : (float)(uint32_t)area->width;
    viewport->height = whole_screen ? 480.0f : (float)(uint32_t)area->height;
}

bool Playfield_IsInArea(
    const float x, const float y, const float width, const float height)
{
    return !(x + width / 2.0f < 0.0f) && !(x - width / 2.0f > 384.0f)
        && !(y + height / 2.0f < 0.0f) && !(y - height / 2.0f > 448.0f);
}

ANM_DRAW Playfield_GetDraw(void)
{
    ANM_DRAW draw = Anm_GetScreenDraw();
    draw.view = Anm_GetScreenView(fake_Playfield.viewport, ANM_VIEW_PLAY_AREA);
    draw.interpolate = true;
    return draw;
}
