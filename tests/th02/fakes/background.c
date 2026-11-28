#include "tests/th02/fakes/background.h"

#include "tests/th02/fakes/fake.h"

#include <string.h>

BACKGROUND fake_Background;
const BACKGROUND *const g_Background = &fake_Background;

void Background_Init(void)
{
    Fake_Called("Background_Init");
    memset(&fake_Background, 0, sizeof(fake_Background));
}

void Background_SetMode(const TILE_MODE mode)
{
    Fake_Called("Background_SetMode");
    fake_Background.cache.mode = (uint8_t)mode;
}

void Background_MarkAll(void)
{
    Fake_Called("Background_MarkAll");
    fake_Background.cache.redraw_all = 1;
}

void Background_Reset(void)
{
    Fake_Called("Background_Reset");
    fake_Background.cache.mode = TILE_IMAGES;
    fake_Background.cache.redraw_all = 0;
}

void Background_Mark(
    const int16_t scroll, const int16_t left, const int16_t top,
    const int16_t width, const int16_t height)
{
    Fake_Called("Background_Mark");
}

void Background_RepaintDirty(void)
{
    Fake_Called("Background_RepaintDirty");
}

void Background_RepaintAll(void)
{
    Fake_Called("Background_RepaintAll");
}

void Background_RestoreIntensity(void)
{
    Fake_Called("Background_RestoreIntensity");
}

uint16_t Background_Source(const uint8_t image)
{
    Fake_Called("Background_Source");
    return image < TILE_SOURCE_COUNT ? fake_Background.sources[image] : 0;
}

void Background_SetTile(
    const uint8_t front, const uint8_t back, const int16_t left,
    const int16_t top, const uint8_t image)
{
    Fake_Called("Background_SetTile");
}

void Background_SetMap(
    const MAP *const map, const uint8_t *const order, const uint16_t count)
{
    Fake_Called("Background_SetMap");
    fake_Background.map = (TILE_SCROLL_MAP) { map, order, count };
}

void Background_ResetScroll(void)
{
    Fake_Called("Background_ResetScroll");
    fake_Background.scroll.map_row = 23;
    fake_Background.scroll.line = 0;
}

bool Background_Scroll(const PLAYFIELD_PAGES pages, const uint8_t speed)
{
    Fake_Called("Background_Scroll");
    return Fake_GetReturn("Background_Scroll", 0) != 0;
}

void Background_SetSources(const MPN *const tiles)
{
    Fake_Called("Background_SetSources");
}

void Background_DrawInitial(const MPN *const tiles)
{
    Fake_Called("Background_DrawInitial");
}

void Background_ShowStage(void)
{
    Fake_Called("Background_ShowStage");
}

void Background_ClearPages(void)
{
    Fake_Called("Background_ClearPages");
    memset(&fake_Background.pages, 0, sizeof(fake_Background.pages));
}

void Background_ClearRowChange(void)
{
    Fake_Called("Background_ClearRowChange");
    fake_Background.pages.row_changed = 0;
}

void Background_ResetScrollPosition(void)
{
    Fake_Called("Background_ResetScrollPosition");
    fake_Background.pages.line = 0;
    fake_Background.pages.address = 0;
}

void Background_ResetPages(void)
{
    Fake_Called("Background_ResetPages");
    fake_Background.pages.front = 1;
    fake_Background.pages.back = 0;
}

void Background_InitScrollPages(void)
{
    Fake_Called("Background_InitScrollPages");
    fake_Background.pages.page_lines[0] = 0;
    fake_Background.pages.page_lines[1] = 0;
}

void Background_BeginScroll(void)
{
    Fake_Called("Background_BeginScroll");
}

void Background_SetScrollRate(const uint8_t speed, const uint8_t interval)
{
    Fake_Called("Background_SetScrollRate");
    fake_Background.pages.speed = speed;
    fake_Background.pages.interval = interval;
}

void Background_StopCycling(void)
{
    Fake_Called("Background_StopCycling");
    fake_Background.pages.cycle = 255;
}

void Background_AdvanceScroll(void)
{
    Fake_Called("Background_AdvanceScroll");
}

void Background_FinishScroll(void)
{
    Fake_Called("Background_FinishScroll");
}

void Background_SwapScroll(void)
{
    Fake_Called("Background_SwapScroll");
    const uint8_t front = fake_Background.pages.front;
    fake_Background.pages.front = fake_Background.pages.back;
    fake_Background.pages.back = front;
}

PLAYFIELD_PAGES Background_ScrollPages(void)
{
    return (PLAYFIELD_PAGES) {
        .back = fake_Background.pages.back,
        .front = fake_Background.pages.front,
        .scroll = fake_Background.pages.line,
    };
}

void Background_DrawBackdrop(const STAGE_BACKDROP *const backdrop)
{
    Fake_Called("Background_DrawBackdrop");
}
