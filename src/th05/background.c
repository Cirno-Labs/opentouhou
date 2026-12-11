#include "th05/background.h"

#include "th05/display/draw.h"
#include "th05/display/video.h"

#include "core/base/assert.h"
#include "core/base/utils.h"
#include "pc98/zun/math16.h"
#include "pc98/zun/palette.h"
#include "pc98/zun/random.h"

#include <string.h>

// The STD scroll streams: the MAP section of each step, and the speed in
// 1/16 pixels per frame that each step scrolls at. Order entries are plain
// section indices.

typedef struct {
    const uint8_t *order;
    uint8_t order_count;
    const uint8_t *speeds;
    uint8_t speed_count;
    const STAGE_MAP *map;
} BACKGROUND_STREAMS;

static BACKGROUND m_Background;
static BACKGROUND_STREAMS m_Streams;
static uint16_t m_TileCount;
static uint8_t m_Dirty[50][32];
static uint8_t m_PreviousRow;

const BACKGROUND *const g_Background = &m_Background;

static uint16_t M_TileAddress(const uint8_t image)
{
    return 72 + image / 25 * 2 + image % 25 * 1280;
}

static void M_CopyTileRow(
    const uint16_t y, const size_t column, const uint16_t source)
{
    uint8_t pixels[16];
    for (size_t x = 0; x < 16; x++) {
        pixels[x] = g_Video->pages[g_Video->drawing_page]
                                  [((size_t)source * 8 + x) % VIDEO_PAGE_SIZE];
    }
    const uint16_t destination = (uint16_t)(y * 80 + 4 + column * 2);
    for (size_t x = 0; x < 16; x++) {
        Video_WritePixel(
            ((size_t)destination * 8 + x) % VIDEO_PAGE_SIZE, 0, pixels[x]);
    }
}

static void M_CopyRow(const uint16_t y)
{
    const uint8_t *const ring = m_Background.ring[y / 16];
    for (size_t column = 0; column < 24; column++) {
        M_CopyTileRow(
            y, column, (uint16_t)(M_TileAddress(ring[column]) + (y & 15) * 80));
    }
}

static void M_MarkRow(
    const uint16_t row, const uint16_t column, const uint16_t count)
{
    for (size_t x = 0; x < count; x++) {
        const size_t offset = (size_t)row * 32 + column + x;
        if (offset < sizeof(m_Dirty)) {
            m_Dirty[offset / 32][offset % 32] = 1;
        }
    }
}

static bool M_Mask(
    const TRANSITION_MASKS *const masks, const uint8_t cel, const size_t row,
    const size_t column)
{
    return (masks->bytes[cel][row * 4 + column / 8] & (0x80u >> (column & 7)))
        != 0;
}

static void M_EndRing(void)
{
    const uint8_t mask_color = m_Background.mask_color;
    memset(&m_Background, 0, sizeof(m_Background));
    m_Background.mask_color = mask_color;
    memset(m_Dirty, 0, sizeof(m_Dirty));
    memset(&m_Streams, 0, sizeof(m_Streams));
    m_PreviousRow = 0;
    m_TileCount = 0;
}

static RESULT M_BeginRing(
    const BACKGROUND_STREAMS *const streams, const TILE_IMAGES *const tiles)
{
    M_EndRing();
    const STAGE_MAP *const map = streams->map;
    FAIL_IF(
        streams->order_count < 5 || streams->speed_count <= streams->order_count
            || streams->speeds[streams->order_count] != 0,
        "Invalid background scroll stream");
    for (size_t i = 0; i < streams->order_count; i++) {
        FAIL_IF(
            streams->order[i] >= map->count,
            "Scroll stream names a missing MAP section");
    }
    const uint16_t tile_count = MIN(tiles->count, 100);
    FAIL_IF(
        tiles->pixels == nullptr || tile_count == 0
            || map->required_tile_count > tile_count,
        "Missing background tiles");
    for (size_t section = 0; section < map->count; section++) {
        for (size_t row = 0; row < 5; row++) {
            for (size_t column = 0; column < 24; column++) {
                FAIL_IF(
                    map->sections[section].tiles[row][column] >= tile_count,
                    "MAP references missing background tile");
            }
        }
    }
    m_Streams = *streams;
    m_TileCount = tile_count;
    m_Background.speed = streams->speed_count;
    m_Background.section_cursor = 4;
    m_Background.speed_cursor = 4;
    const uint8_t page = g_Video->drawing_page;
    for (uint8_t target = 0; target < 2; target++) {
        Video_AccessPage(target);
        for (size_t image = 0; image < tile_count; image++) {
            for (size_t y = 0; y < 16; y++) {
                for (size_t x = 0; x < 16; x++) {
                    Video_WritePixel(
                        (image % 25 * 16 + y) * 640 + 576 + image / 25 * 16 + x,
                        0, tiles->pixels[image * 256 + y * 16 + x]);
                }
            }
        }
    }
    Video_AccessPage(page);
    for (size_t section = 0; section < 5; section++) {
        for (size_t row = 0; row < 5; row++) {
            memcpy(
                m_Background.ring[(4 - section) * 5 + row],
                map->sections[streams->order[section]].tiles[row], 24);
        }
    }
    return OK;
}

static void M_UpdateRing(const bool scroll_active)
{
    ASSERT(m_Streams.order != nullptr && !m_Background.streams_dropped);
    m_Background.prepared_line[g_Video->drawing_page] =
        m_Background.scroll_line;
    if (m_Background.previous_advance != 0 && scroll_active) {
        Background_SetDisplayLine(m_Background.scroll_line);
    }
    m_Background.fraction =
        (uint8_t)(m_Background.fraction + m_Background.speed);
    const uint8_t advance = m_Background.fraction >> 4;
    m_Background.last_delta = advance * 16;
    if (advance != 0) {
        m_Background.scroll_line =
            (m_Background.scroll_line + 400 - advance) % 400;
        m_Background.fraction &= 15;
    }
    if ((advance == 0 && m_Background.previous_advance == 0)
        || m_Background.speed == 0) {
        return;
    }
    const uint8_t row = m_Background.scroll_line / 16;
    if (row != m_PreviousRow) {
        m_PreviousRow = row;
        if (m_Background.row_in_section == 0) {
            m_Background.row_in_section = 4;
            m_Background.section_cursor++;
            m_Background.speed_cursor++;
            ASSERT(m_Background.speed_cursor < m_Streams.speed_count);
            m_Background.speed = m_Streams.speeds[m_Background.speed_cursor];
            if (m_Background.speed == 0) {
                m_Background.scroll_line = 0;
                m_Background.previous_advance = 0;
                return;
            }
        } else {
            m_Background.row_in_section--;
        }
        ASSERT(m_Background.section_cursor < m_Streams.order_count);
        memcpy(
            m_Background.ring[row],
            m_Streams.map
                ->sections[m_Streams.order[m_Background.section_cursor]]
                .tiles[m_Background.row_in_section],
            24);
    }
    const uint8_t rows = advance + m_Background.previous_advance;
    m_Background.previous_advance = advance;
    if (scroll_active) {
        const uint16_t top = m_Background.scroll_line;
        const uint8_t first = MIN(rows, 16 - (top & 15));
        for (size_t column = 0; column < 24; column++) {
            const uint16_t source =
                M_TileAddress(m_Background.ring[top / 16][column]);
            for (size_t y = 0; y < first; y++) {
                M_CopyTileRow(
                    (top + y) % 400, column,
                    (uint16_t)(source + ((top & 15) + y) * 80));
            }
            if (rows > first) {
                const uint16_t next = M_TileAddress(
                    m_Background.ring[(top / 16 + 1) % 25][column]);
                const uint16_t start =
                    top + first >= 400 ? top + first - 400 : top + first;
                for (size_t y = 0; y < (size_t)(rows - first); y++) {
                    M_CopyTileRow(start + y, column, (uint16_t)(next + y * 80));
                }
            }
        }
    }
}

typedef struct {
    bool active;
    uint8_t angle;
    MATH16_VECTOR position;
    MATH16_VECTOR previous;
    MATH16_VECTOR velocity;
    uint16_t zoom;
} PARTICLE;

static STAGE m_Stage;
static bool m_Begun;
static uint8_t m_Order[256];

static struct {
    PARTICLE particles[64];
    uint16_t spawned;
    uint8_t pulse_level;
    bool pulse_falling;
    uint8_t flash;
} m_Stream;

// The first stream angle of each fan the particles fly in.
enum {
    FAN_DOWN_RIGHT = 0x20,
    FAN_DOWN = 0x30,
    FAN_DOWN_LEFT = 0x40,
};

static void M_AimParticle(
    PARTICLE *const particle, const uint8_t fan, const int16_t offset)
{
    particle->angle = (uint8_t)(Random_RingU16() % 32 + fan);
    particle->position.x =
        Math16_Wrap(((fan + 32 - particle->angle) * 8) * 16 + offset);
}

// Respawns a particle at the top of the playfield. Over 4096 frames the
// stream turns from straight down to down-left, back, to down-right and
// back, moving its spawn X by half a pixel per frame while it turns.
static void M_InitParticle(PARTICLE *const particle, const uint16_t frame)
{
    int16_t cycle = (int16_t)(frame & 4095);
    if (cycle < 1000) {
        M_AimParticle(particle, FAN_DOWN, 64 * 16);
    } else if (cycle < 1128) {
        cycle -= 1000;
        M_AimParticle(
            particle, (uint8_t)(FAN_DOWN + cycle / 8), cycle * 8 + 64 * 16);
    } else if (cycle < 2000) {
        M_AimParticle(particle, FAN_DOWN_LEFT, 128 * 16);
    } else if (cycle < 2128) {
        cycle -= 2000;
        M_AimParticle(
            particle, (uint8_t)(FAN_DOWN_LEFT - cycle / 8),
            128 * 16 - cycle * 8);
    } else if (cycle < 3000) {
        M_AimParticle(particle, FAN_DOWN, 64 * 16);
    } else if (cycle < 3128) {
        cycle -= 3000;
        M_AimParticle(
            particle, (uint8_t)(FAN_DOWN - cycle / 8), 64 * 16 - cycle * 8);
    } else if (cycle < 3968) {
        M_AimParticle(particle, FAN_DOWN_RIGHT, 0);
    } else {
        cycle -= 3968;
        M_AimParticle(
            particle, (uint8_t)(FAN_DOWN_RIGHT + cycle / 8), cycle * 8);
    }
    const int16_t jitter = (int16_t)(Random_U15() % 8);
    particle->position.x = Math16_Wrap(particle->position.x + jitter * 16);
    particle->zoom = 8;
    particle->position.y = 0;
    particle->velocity = Math16_ToVector(128, particle->angle);
}

static RESULT M_DrawParticle(
    const PARTICLE *const particle, const uint16_t pattern,
    const BFNT_PATTERN_IMAGE patterns[256], const bool scroll_active)
{
    FAIL_IF(patterns == nullptr, "Unowned stage particle patterns");
    const BFNT_PATTERN_IMAGE *const image = &patterns[pattern];
    FAIL_IF(
        image->bank == nullptr || image->bank->bytes == nullptr
            || image->image >= image->bank->count || image->bank->width == 0
            || image->bank->width % 8 != 0 || image->bank->height == 0,
        "Invalid stage particle pattern %u", pattern);
    const size_t packet_size =
        (size_t)image->bank->width / 8 * image->bank->height * 5;
    FAIL_IF(packet_size < 32, "Stage particle packet is too short");
    uint8_t bytes[160] = {};
    memcpy(bytes, image->bank->bytes + image->image * packet_size, 32);
    const BFNT_PATTERN_BANK mono = {
        .width = 16,
        .height = 16,
        .count = 1,
        .bytes = bytes,
    };
    int16_t top = Math16_ToPixel(Math16_Wrap(particle->position.y + 128));
    if (scroll_active) {
        top = Math16_Wrap(top + g_Background->scroll_line);
    }
    if (top < 0) {
        top = Math16_Wrap(top + 400);
    } else if (top >= 400) {
        top = Math16_Wrap(top - 400);
    }
    const int16_t left =
        Math16_Wrap(Math16_ToPixel(particle->position.x) + 32 - 8);
    Draw_PackedPatternMask(&mono, 0, left, top, 0, 0, true);
    return OK;
}

static void M_SetFlash(bool *const palette_changed)
{
    Palette_SetToneQuiet((int16_t)(100 + m_Stream.flash));
    *palette_changed = true;
}

static RESULT M_WipeRing(const uint8_t image, const size_t column)
{
    for (uint16_t row = 0; row < 25; row++) {
        MUST(Background_SetCell(row, (uint16_t)column, image));
    }
    return OK;
}

static RESULT M_DrawParticleStream(
    const uint16_t frame, const BFNT_PATTERN_IMAGE patterns[256],
    bool *const scroll_active, bool *const palette_changed)
{
    if (frame < 304) {
        *scroll_active = false;
        if (frame >= 256) {
            const uint8_t level = (uint8_t)(303 - frame);
            Palette_SetColor(0, level, level, (uint8_t)(level * 5));
            M_SetFlash(palette_changed);
            m_Stream.flash += 2;
            if (frame % 4 == 0) {
                const size_t step = (frame - 256) / 4;
                MUST(M_WipeRing(16, 11 - step));
                MUST(M_WipeRing(16, 12 + step));
            }
        }
        Background_InvalidateAll();
        return OK;
    }
    if (frame < 306) {
        Background_SetDisplayLine(g_Background->scroll_line);
        for (size_t column = 0; column < 24; column++) {
            MUST(M_WipeRing(0, column));
        }
        Background_InvalidateAll();
        *scroll_active = true;
        m_Stream.spawned = 0;
        m_Stream.pulse_level = 0;
        m_Stream.pulse_falling = false;
        return OK;
    }
    if (m_Stream.flash != 0) {
        m_Stream.flash = m_Stream.flash > 4 ? m_Stream.flash - 4 : 0;
        M_SetFlash(palette_changed);
        return OK;
    }
    // The spawn repeats the first fan of M_InitParticle without its jitter,
    // and keeps the particle's zoom.
    if (m_Stream.spawned < 64 && frame % 2 == 0) {
        PARTICLE *const particle = &m_Stream.particles[m_Stream.spawned];
        particle->active = true;
        M_AimParticle(particle, FAN_DOWN, 64 * 16);
        particle->position.y = 0;
        particle->velocity = Math16_ToVector(128, particle->angle);
        m_Stream.spawned++;
    }
    for (size_t i = 0; i < 64; i++) {
        PARTICLE *const particle = &m_Stream.particles[i];
        if (!particle->active) {
            continue;
        }
        particle->previous = particle->position;
        particle->position.x =
            Math16_Wrap(particle->position.x + particle->velocity.x);
        particle->position.y =
            Math16_Wrap(particle->position.y + particle->velocity.y);
        const MATH16_VECTOR p = particle->position;
        if (p.x <= -128 || p.x >= 392 * 16 || p.y <= -128 || p.y >= 376 * 16) {
            M_InitParticle(particle, frame);
            continue;
        }
        if ((i & 3) != 0) {
            particle->zoom++;
        }
        const uint16_t cel = MIN(particle->zoom >> 4, 3);
        MUST(M_DrawParticle(particle, 172 + cel, patterns, *scroll_active));
    }
    if (frame % 4 == 0) {
        if (!m_Stream.pulse_falling) {
            m_Stream.pulse_level++;
            m_Stream.pulse_falling = m_Stream.pulse_level >= 63;
        } else {
            m_Stream.pulse_level--;
            m_Stream.pulse_falling = m_Stream.pulse_level > 32;
        }
        const uint8_t level = m_Stream.pulse_level;
        Palette_SetColor(0, level * 2, level * 2, level * 4);
        *palette_changed = true;
    }
    return OK;
}

void Background_DropStreams(void)
{
    ASSERT(m_Background.speed == 0 && !m_Background.streams_dropped);
    memset(&m_Streams, 0, sizeof(m_Streams));
    m_Background.streams_dropped = true;
}

void Background_SetSpeed(const uint8_t speed)
{
    ASSERT(!m_Background.streams_dropped);
    m_Background.speed = speed;
}

void Background_SetDisplayLine(const uint16_t line)
{
    ASSERT(line < 400);
    m_Background.display_line = line;
    Video_ScrollUp(line);
}

void Background_SetMaskColor(const uint8_t color)
{
    m_Background.mask_color = color;
}

RESULT Background_SetCell(
    const uint16_t row, const uint16_t column, const uint8_t image)
{
    FAIL_IF(
        m_TileCount == 0 || image >= m_TileCount, "Missing background tile");
    FAIL_IF(row >= 25 || column >= 24, "Background cell outside ring");
    m_Background.ring[row][column] = image;
    return OK;
}

RESULT Background_SetTile(const MATH16_VECTOR position, const uint8_t image)
{
    FAIL_IF(
        m_TileCount == 0 || image >= m_TileCount, "Missing background tile");
    const int32_t column = Math16_ToPixel(position.x) / 16;
    int32_t y = Math16_ToPixel(Math16_Wrap(position.y + 256))
        + m_Background.scroll_line;
    if (y < 0) {
        y += 400;
    } else if (y >= 400) {
        y -= 400;
    }
    const int32_t row = y / 16;
    FAIL_IF(
        row < 0 || row >= 25 || column < 0 || column >= 24,
        "Background tile position outside ring");
    m_Background.ring[row][column] = image;
    return OK;
}

RESULT Background_SetTileVram(
    const MATH16_VECTOR position, const uint16_t offset)
{
    FAIL_IF(offset < 72, "Invalid background tile address");
    const uint16_t relative = offset - 72;
    FAIL_IF(
        (relative & 1) != 0 || relative % 1280 > 6 || relative / 1280 >= 25,
        "Invalid background tile address");
    return Background_SetTile(
        position, (uint8_t)((relative % 1280) / 2 * 25 + relative / 1280));
}

void Background_Invalidate(
    const MATH16_VECTOR center, const uint16_t width, const uint16_t height)
{
    const int16_t left = Math16_Wrap(Math16_ToPixel(center.x) - (width >> 1));
    if (left >= 384) {
        return;
    }
    const int16_t extent =
        Math16_Wrap((left < 0 ? left : left & 15) + width - 1);
    if (extent < 0) {
        return;
    }
    const uint16_t column = left < 0 ? 0 : (uint16_t)left >> 4;
    const uint16_t count = ((uint16_t)extent >> 4) + 1;
    const int16_t signed_height = Math16_Wrap(height);
    const int16_t half_height =
        signed_height / 2 - (signed_height % 2 < 0 ? 1 : 0);
    int16_t top = Math16_Wrap(Math16_ToPixel(center.y) + 16 - half_height);
    if ((top < 0 && Math16_Wrap(top + height) <= 0) || top >= 384) {
        return;
    }
    top = Math16_Wrap(top + m_Background.prepared_line[g_Video->drawing_page]);
    if (top < 0) {
        top = Math16_Wrap(top + 400);
    } else if (top >= 400) {
        top = Math16_Wrap(top - 400);
    }
    int16_t remaining = Math16_Wrap((top & 7) + height);
    uint16_t row = (uint16_t)top >> 3;
    if (Math16_Wrap(top + remaining) >= 400) {
        do {
            M_MarkRow(row, column, count);
            remaining = Math16_Wrap(remaining - 8);
            row++;
        } while (row < 50);
        row -= 50;
    }
    do {
        M_MarkRow(row, column, count);
        row++;
        remaining = Math16_Wrap(remaining - 8);
    } while (remaining > 0);
}

void Background_InvalidateColumn(const uint16_t column)
{
    ASSERT(column < 24);
    for (size_t y = 0; y < 50; y++) {
        m_Dirty[y][column] = 1;
    }
}

void Background_InvalidateAll(void)
{
    memset(m_Dirty, 1, sizeof(m_Dirty));
}

void Background_DrawInvalidated(void)
{
    ASSERT(m_TileCount != 0);
    for (size_t half = 50; half-- > 0;) {
        for (size_t column = 0; column < 24; column++) {
            if (m_Dirty[half][column] == 0) {
                continue;
            }
            m_Dirty[half][column] = 0;
            const uint8_t image = m_Background.ring[half / 2][column];
            for (size_t y = 0; y < 8; y++) {
                M_CopyTileRow(
                    half * 8 + y, column,
                    (uint16_t)(M_TileAddress(image)
                               + ((half & 1) * 8 + y) * 80));
            }
        }
    }
}

void Background_DrawAll(void)
{
    ASSERT(m_TileCount != 0);
    for (size_t y = 400; y-- > 0;) {
        M_CopyRow(y);
    }
}

void Background_InvalidateMask(
    const TRANSITION_MASKS *const masks, const uint8_t cel)
{
    ASSERT(cel < 16);
    for (size_t row = 0; row < 23; row++) {
        for (size_t column = 0; column < 24; column++) {
            if (!M_Mask(masks, cel, row, column)) {
                Background_Invalidate(
                    (MATH16_VECTOR) {
                        (int16_t)((column * 16 + 8) * 16),
                        (int16_t)((row * 16 + 8) * 16),
                    },
                    2, 2);
            }
        }
    }
}

void Background_DrawMask(const TRANSITION_MASKS *const masks, const uint8_t cel)
{
    ASSERT(cel < 16);
    for (size_t row = 0; row < 23; row++) {
        for (size_t column = 0; column < 24; column++) {
            if (!M_Mask(masks, cel, row, column)) {
                continue;
            }
            for (size_t y = 0; y < 16; y++) {
                const size_t physical =
                    (16 + row * 16 + y + m_Background.scroll_line) % 400;
                for (size_t x = 0; x < 16; x++) {
                    Video_WritePixel(
                        physical * 640 + 32 + column * 16 + x, 0,
                        m_Background.mask_color);
                }
            }
        }
    }
}

RESULT Background_Begin(
    const STAGE stage, const STAGE_SCRIPT *const script,
    const STAGE_MAP *const map, const TILE_IMAGES *const tiles)
{
    Background_End();
    ASSERT(stage >= STAGE_ONE && stage <= STAGE_EXTRA);
    MUST(Scripts_ValidateStage(script, map));
    for (size_t i = 0; i < script->order_count; i++) {
        m_Order[i] = script->order[i] / 2;
    }
    const BACKGROUND_STREAMS streams = {
        .order = m_Order,
        .order_count = script->order_count,
        .speeds = script->speeds,
        .speed_count = script->speed_count,
        .map = map,
    };
    MUST(M_BeginRing(&streams, tiles));
    m_Stage = stage;
    m_Begun = true;
    memset(m_Stream.particles, 0, sizeof(m_Stream.particles));
    return OK;
}

void Background_End(void)
{
    M_EndRing();
    m_Begun = false;
}

void Background_ResetStageEffects(void)
{
    ASSERT(!m_Begun);
    memset(&m_Stream, 0, sizeof(m_Stream));
}

RESULT Background_DrawStage(
    const uint16_t frame, const uint8_t boss_phase,
    const int16_t boss_phase_frame, const BFNT_PATTERN_IMAGE patterns[256],
    bool *const scroll_active, bool *const palette_changed)
{
    ASSERT(m_Begun);
    if (m_Stage != STAGE_TWO) {
        return OK;
    }
    if (boss_phase > 1 && boss_phase < 254) {
        return OK;
    }
    if (boss_phase == 1 && boss_phase_frame >= 32) {
        return OK;
    }
    return M_DrawParticleStream(
        frame, patterns, scroll_active, palette_changed);
}

void Background_InvalidateStage(void)
{
    if (!m_Begun || m_Stage != STAGE_TWO) {
        return;
    }
    for (size_t i = 0; i < 64; i++) {
        if (m_Stream.particles[i].active) {
            Background_Invalidate(m_Stream.particles[i].previous, 8, 8);
        }
    }
}

void Background_Update(bool *const scroll_active)
{
    if (m_Stage == STAGE_SIX) {
        *scroll_active = false;
    }
    M_UpdateRing(*scroll_active);
}
