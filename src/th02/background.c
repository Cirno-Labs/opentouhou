#include "th02/background_private.h"
#include "th02/display/draw.h"
#include "th02/display/palette.h"
#include "th02/display/video.h"

#include "core/base/assert.h"
#include "pc98/zun/math16.h"

#include <string.h>

typedef enum {
    TILE_COPY_ALL,
    TILE_COPY_INTENSITY,
} TILE_COPY_MODE;

static BACKGROUND m_Background;
const BACKGROUND *const g_Background = &m_Background;
BACKGROUND *const p_Background = &m_Background;

static int16_t M_Row(const int16_t value)
{
    return value / 16 - (value % 16 < 0);
}

static void M_Mark(const int index)
{
    const int cells = TILE_COLUMNS * TILE_ROWS;
    ASSERT(index >= -cells - 2 && index <= cells + TILE_COLUMNS);
    if (index == -cells - 2) {
        p_Background->cache.mode = TILE_IMAGES;
    } else if (index < -1) {
        const int image = index + cells + 1;
        p_Background->cache.images[image / TILE_COLUMNS][image % TILE_COLUMNS] =
            1;
    } else if (index == -1) {
        p_Background->cache.reserved = 1;
    } else if (index < TILE_COLUMNS * TILE_ROWS) {
        p_Background->cache.dirty[index / TILE_ROWS][index % TILE_ROWS] = 1;
    } else if (index < TILE_COLUMNS * TILE_ROWS + TILE_COLUMNS) {
        p_Background->cache.columns[index - TILE_COLUMNS * TILE_ROWS] = 1;
    } else {
        p_Background->cache.redraw_all = 1;
    }
}

static void M_CheckWords(const uint16_t offset, const int16_t height)
{
    ASSERT(height > 0);
    ASSERT(
        (uint32_t)offset + (uint32_t)(height - 1) * 80 + 1 < VIDEO_PLANE_SIZE);
}
static uint8_t M_SourceTail(const size_t byte)
{
    if (byte < 2) {
        return (uint8_t)((uint16_t)p_Background->scroll.copy_top >> (byte * 8));
    }
    if (byte < 4) {
        return (uint8_t)((uint16_t)p_Background->scroll.copy_height
                         >> ((byte - 2) * 8));
    }
    if (byte < 28) {
        return p_Background->scroll.row[byte - 4];
    }
    return ((const uint8_t *)&p_Background->cache)[byte - 28];
}
static void M_CopyRows(
    const uint16_t destination, const uint16_t source, const int16_t height,
    const TILE_COPY_MODE mode)
{
    ASSERT(mode == TILE_COPY_ALL || mode == TILE_COPY_INTENSITY);
    M_CheckWords(source, height);
    M_CheckWords(destination, height);
    const uint8_t keep = mode == TILE_COPY_INTENSITY ? 7 : 0;
    const uint8_t copy = mode == TILE_COPY_INTENSITY ? 8 : 255;
    uint8_t *const page = g_Video.pages[g_Video.drawing_page];
    for (size_t row = 0; row < (size_t)height; row++) {
        uint8_t pixels[16];
        memcpy(pixels, page + ((size_t)source + row * 80) * 8, sizeof(pixels));
        for (uint8_t plane = 0; plane < 4; plane++) {
            Draw_ChargerLoadTile(
                plane,
                Video_ReadPlaneByte(
                    g_Video.drawing_page, plane,
                    (uint16_t)(source + row * 80 + (source & 1))));
        }
        uint8_t *const output = page + ((size_t)destination + row * 80) * 8;
        const size_t swap = ((source ^ destination) & 1) * 8;
        for (size_t pixel = 0; pixel < 16; pixel++) {
            output[pixel] =
                (output[pixel] & keep) | (pixels[pixel ^ swap] & copy);
        }
    }
}
uint16_t Background_Source(const uint8_t image)
{
    if (image < TILE_SOURCE_COUNT) {
        return p_Background->sources[image];
    }
    const size_t byte = (size_t)(image - TILE_SOURCE_COUNT) * 2;
    return (uint16_t)(M_SourceTail(byte)
                      | (uint16_t)M_SourceTail(byte + 1) << 8);
}
static void M_CopyLines(
    const uint16_t destination, const uint8_t image, const int16_t top,
    const int16_t height, const TILE_COPY_MODE mode)
{
    const uint16_t shift = (uint16_t)((uint16_t)top << 6);
    const uint16_t source = Background_Source(image) + shift + (shift >> 2);
    M_CopyRows(destination, source, height, mode);
}
static void M_Black(const uint16_t destination)
{
    M_CheckWords(destination, 16);
    ASSERT(g_Grcg->mode == 0xc0);
    uint8_t *const page = g_Video.pages[g_Video.drawing_page];
    for (size_t row = 0; row < 16; row++) {
        memset(page + ((size_t)destination + row * 80) * 8, 0, 16);
    }
}
static void M_Flush(const TILE_COPY_MODE mode)
{
    const bool black = p_Background->cache.mode == TILE_BLACK;
    if (black) {
        Draw_ChargerSetColor(0);
    }
    if (black || p_Background->cache.mode == TILE_IMAGES) {
        for (size_t x = 0; x < TILE_COLUMNS; x++) {
            if (p_Background->cache.redraw_all != 1
                && p_Background->cache.columns[x] == 0) {
                continue;
            }
            for (size_t y = 0; y < TILE_ROWS; y++) {
                if (p_Background->cache.redraw_all != 1
                    && p_Background->cache.dirty[x][y] == 0) {
                    continue;
                }
                const uint16_t destination = 4 + x * 2 + y * 1280;
                if (black) {
                    M_Black(destination);
                } else {
                    M_CopyLines(
                        destination, p_Background->cache.images[y][x], 0, 16,
                        mode);
                }
            }
        }
    }
    if (black) {
        Draw_ChargerOff();
    }
    memset(p_Background->cache.dirty, 0, sizeof(p_Background->cache.dirty));
    memset(p_Background->cache.columns, 0, sizeof(p_Background->cache.columns));
    p_Background->cache.redraw_all = 0;
}

void Background_Init(void)
{
    memset(&m_Background, 0, sizeof(m_Background));
}

void Background_SetMode(const TILE_MODE mode)
{
    p_Background->cache.mode = (uint8_t)mode;
}

void Background_MarkAll(void)
{
    p_Background->cache.redraw_all = 1;
}

void Background_Reset(void)
{
    p_Background->cache.mode = TILE_IMAGES;
    p_Background->cache.redraw_all = 0;
}

void Background_Mark(
    const int16_t scroll, const int16_t left, const int16_t top,
    const int16_t width, const int16_t height)
{
    if (p_Background->cache.mode == TILE_DISABLED) {
        return;
    }
    const int tile_left = M_Row(left) - 2;
    const int tile_right = M_Row(Math16_Wrap((int32_t)width - 1 + left)) - 2;
    int16_t screen_top = Math16_Wrap((int32_t)top + scroll);
    if (screen_top >= 400) {
        screen_top -= 400;
    }
    const int16_t bottom = Math16_Wrap((int32_t)height - 1 + screen_top);
    const int16_t aligned = Math16_Wrap((uint16_t)screen_top & 0xfff0u);
    for (int x = tile_left; x <= tile_right; x++) {
        if (x < 0 || x >= TILE_COLUMNS) {
            continue;
        }
        ASSERT(bottom < 32752);
        int16_t y = aligned;
        do {
            const int16_t row = M_Row(y >= 400 ? y - 400 : y);
            M_Mark(x * TILE_ROWS + row);
            y = Math16_Wrap((int32_t)y + 16);
        } while (y <= bottom);
        p_Background->cache.columns[x] = 1;
    }
}

void Background_RepaintDirty(void)
{
    M_Flush(TILE_COPY_ALL);
}

void Background_RepaintAll(void)
{
    p_Background->scroll.copy_top = 0;
    p_Background->scroll.copy_height = 16;
    if (p_Background->cache.mode == TILE_IMAGES) {
        for (size_t y = 0; y < TILE_ROWS; y++) {
            for (size_t x = 0; x < TILE_COLUMNS; x++) {
                M_CopyLines(
                    4 + y * 1280 + x * 2, p_Background->cache.images[y][x],
                    p_Background->scroll.copy_top,
                    p_Background->scroll.copy_height, TILE_COPY_ALL);
            }
        }
    } else {
        const CLIP vertical = { 0, g_Clip->top, 639, g_Clip->bottom };
        Draw_ChargerSetColor(0);
        Draw_BoxFill(&vertical, 32, 16, 423, 384);
    }
    Draw_ChargerOff();
}

void Background_RestoreIntensity(void)
{
    ASSERT(p_Background->cache.mode != TILE_BLACK);
    M_Flush(TILE_COPY_INTENSITY);
}

static void M_Put(
    const uint8_t *const pixels, const size_t left, const size_t top)
{
    uint8_t *const page = g_Video.pages[g_Video.drawing_page];
    for (size_t row = 0; row < 16; row++) {
        memcpy(page + (top + row) * VIDEO_WIDTH + left, pixels + row * 16, 16);
    }
}

void Background_SetSources(const MPN *const tiles)
{
    ASSERT(g_Grcg->mode == 0);
    for (size_t image = 0; image < TILE_SOURCE_COUNT; image++) {
        const size_t left = 576 + image / 25 * 16;
        const size_t top = image % 25 * 16;
        static const uint8_t blank[256];
        const uint8_t *const pixels =
            image < tiles->count ? tiles->pixels + image * 256 : blank;
        Video_AccessPage(1);
        M_Put(pixels, left, top);
        Video_AccessPage(0);
        M_Put(pixels, left, top);
        p_Background->sources[image] = left / 8 + top * 80;
    }
    p_Background->last_source = (uint8_t)(tiles->count - 1);
    Video_AccessPage(0);
}

void Background_DrawInitial(const MPN *const tiles)
{
    ASSERT(g_Grcg->mode == 0 && p_Background->map.count >= 3);
    for (size_t y = 0; y < 24; y++) {
        const uint8_t section = p_Background->map.order[y / MAP_SECTION_ROWS];
        ASSERT(section < MAP_SECTION_COUNT);
        const uint8_t *const row = p_Background->map.map->sections[section]
                                       .tiles[y % MAP_SECTION_ROWS];
        for (size_t x = 0; x < TILE_COLUMNS; x++) {
            ASSERT(row[x] < tiles->count);
            M_Put(
                tiles->pixels + (size_t)row[x] * 256, 32 + x * 16,
                368 - y * 16);
        }
        memcpy(p_Background->cache.images[23 - y], row, TILE_COLUMNS);
    }
}

void Background_ShowStage(void)
{
    for (size_t y = 0; y < 24; y++) {
        const uint8_t section = p_Background->map.order[y / MAP_SECTION_ROWS];
        ASSERT(section < MAP_SECTION_COUNT);
        memcpy(
            p_Background->cache.images[23 - y],
            p_Background->map.map->sections[section]
                .tiles[y % MAP_SECTION_ROWS],
            TILE_COLUMNS);
    }
    Video_AccessPage(1);
    for (size_t y = 0; y < 24; y++) {
        for (size_t x = 0; x < TILE_COLUMNS; x++) {
            M_CopyLines(
                (uint16_t)(4 + y * 1280 + x * 2),
                p_Background->cache.images[y][x], 0, 16, TILE_COPY_ALL);
        }
    }
    Video_AccessPage(0);
    Background_RepaintAll();
}

void Background_SetTile(
    const uint8_t front, const uint8_t back, const int16_t left,
    const int16_t top, const uint8_t image)
{
    ASSERT(front < 2 && back < 2);
    const int16_t row = top / 16 - (top % 16 < 0);
    const int16_t relative_x = Math16_Wrap((int32_t)left - 32);
    const int16_t column = relative_x / 16 - (relative_x % 16 < 0);
    const int16_t index = Math16_Wrap((int32_t)row * TILE_COLUMNS + column);
    ASSERT(
        index >= -1
        && (int32_t)index + 1 < (int32_t)sizeof(p_Background->cache));
    p_Background->scroll.copy_top = 0;
    p_Background->scroll.copy_height = 16;
    ((uint8_t *)&p_Background->cache)[index + 1] = image;
    const uint16_t scaled = (uint16_t)((uint16_t)(row * 16) << 6);
    const uint16_t destination =
        (uint16_t)(left / 8 - (left % 8 < 0) + scaled + (scaled >> 2));
    const uint16_t source = Background_Source(image);
    Video_AccessPage(front);
    M_CopyRows(destination, source, 16, TILE_COPY_ALL);
    Video_AccessPage(back);
    M_CopyRows(destination, source, 16, TILE_COPY_ALL);
    Draw_ChargerOff();
}

void Background_SetMap(
    const MAP *const map, const uint8_t *const order, const uint16_t count)
{
    p_Background->map = (TILE_SCROLL_MAP) { map, order, count };
}
void Background_ResetScroll(void)
{
    p_Background->scroll.map_row = 23;
    p_Background->scroll.line = 0;
}
bool Background_Scroll(const PLAYFIELD_PAGES pages, const uint8_t speed)
{
    const int16_t screen_line = pages.scroll;
    const uint8_t front = pages.front;
    const uint8_t back = pages.back;
    ASSERT(screen_line >= 0 && screen_line < 400);
    p_Background->scroll.line =
        (int8_t)((uint8_t)p_Background->scroll.line - (uint8_t)speed);
    if (p_Background->scroll.line < 0) {
        p_Background->scroll.line =
            (int8_t)(uint8_t)(p_Background->scroll.line + 16);
        p_Background->scroll.map_row++;
        const uint16_t section =
            p_Background->scroll.map_row / MAP_SECTION_ROWS;
        if (section >= p_Background->map.count) {
            return true;
        }
        const uint8_t index = p_Background->map.order[section];
        ASSERT(index < MAP_SECTION_COUNT);
        const size_t row = p_Background->scroll.map_row % MAP_SECTION_ROWS;
        for (size_t x = 0; x < TILE_COLUMNS; x++) {
            const uint8_t image =
                p_Background->map.map->sections[index].tiles[row][x];
            p_Background->scroll.row[x] =
                p_Background->cache.images[screen_line / 16][x] = image;
        }
    }
    p_Background->scroll.copy_top = p_Background->scroll.line;
    p_Background->scroll.copy_height = speed;
    uint16_t destination = screen_line * 80 + 4;
    Video_AccessPage(front);
    for (size_t x = 0; x < TILE_COLUMNS; x++) {
        M_CopyLines(
            destination, p_Background->scroll.row[x],
            p_Background->scroll.copy_top, p_Background->scroll.copy_height,
            TILE_COPY_ALL);
        destination += 2;
    }
    Video_AccessPage(back);
    for (int x = TILE_COLUMNS - 1; x >= -1; x--) {
        destination -= 2;
        const uint8_t image = x >= 0
            ? p_Background->scroll.row[x]
            : (uint16_t)p_Background->scroll.copy_height >> 8;
        M_CopyLines(
            destination, image, p_Background->scroll.copy_top,
            p_Background->scroll.copy_height, TILE_COPY_ALL);
    }
    return false;
}

void Background_ResetScrollPosition(void)
{
    p_Background->pages.line = 0;
    p_Background->pages.address = 0;
}
void Background_ResetPages(void)
{
    p_Background->pages.front = 1;
    p_Background->pages.back = 0;
}
void Background_InitScrollPages(void)
{
    p_Background->pages.page_lines[0] = p_Background->pages.page_lines[1] = 0;
}
void Background_BeginScroll(void)
{
    ASSERT(p_Background->pages.back < 2);
    p_Background->pages.previous = p_Background->pages.line;
    p_Background->pages.line =
        p_Background->pages.page_lines[p_Background->pages.back];
}
void Background_SetScrollRate(const uint8_t speed, const uint8_t interval)
{
    p_Background->pages.speed = speed;
    p_Background->pages.interval = interval;
}
void Background_StopCycling(void)
{
    p_Background->pages.cycle = 255;
}
void Background_AdvanceScroll(void)
{
    ASSERT(p_Background->pages.back < 2);
    p_Background->pages.moved = 0;
    p_Background->pages.line = p_Background->pages.previous;
    if (p_Background->pages.done == 0) {
        ASSERT(p_Background->pages.interval != 0);
        if (p_Background->pages.cycle % p_Background->pages.interval == 0) {
            p_Background->pages.line =
                (int16_t)(uint16_t)(p_Background->pages.line
                                    - p_Background->pages.speed);
            if (p_Background->pages.line < 0) {
                p_Background->pages.line =
                    (int16_t)(uint16_t)(p_Background->pages.line + 400);
            }
            p_Background->pages.moved = p_Background->pages.speed;
        }
    }
    p_Background->pages.page_lines[p_Background->pages.back] =
        p_Background->pages.line;
}
void Background_FinishScroll(void)
{
    if (p_Background->pages.moved != 0) {
        p_Background->pages.address =
            (uint16_t)((uint16_t)p_Background->pages.line * 40u);
        if (((uint16_t)p_Background->pages.line & 7u) == 0) {
            p_Background->pages.rows++;
            p_Background->pages.row_changed = 1;
        }
        p_Background->pages.done = Background_Scroll(
            Background_ScrollPages(), p_Background->pages.speed);
        Draw_ChargerOff();
        if (p_Background->pages.done != 0) {
            p_Background->pages.line =
                (int16_t)(uint16_t)(p_Background->pages.line + 1);
            return;
        }
        Video_SetSplit(
            400 - p_Background->pages.line, p_Background->pages.address, 0);
    }
    p_Background->pages.cycle++;
}
void Background_SwapScroll(void)
{
    ASSERT(p_Background->pages.front < 2 && p_Background->pages.back < 2);
    p_Background->pages.front = p_Background->pages.back;
    Video_ShowPage(p_Background->pages.front);
    p_Background->pages.back ^= 1;
    Video_AccessPage(p_Background->pages.back);
}
PLAYFIELD_PAGES Background_ScrollPages(void)
{
    return (PLAYFIELD_PAGES) {
        .back = g_Background->pages.back,
        .front = g_Background->pages.front,
        .scroll = g_Background->pages.line,
    };
}

void Background_DrawBackdrop(const STAGE_BACKDROP *const backdrop)
{
    ASSERT(backdrop->image.pixels != nullptr && g_Grcg->mode == 0);
    Palette_Import(backdrop->image.palette);
    Palette_Show();
    Palette_Import(backdrop->image.palette);
    Palette_Show();
    Video_PutImage8(g_Clip, backdrop->image.pixels, 256, 80, 96, 144);
}
