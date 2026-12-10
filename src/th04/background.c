#include "th04/background.h"

#include "th04/display/draw.h"
#include "th04/display/video.h"

#include "core/base/assert.h"
#include "core/base/utils.h"
#include "pc98/zun/palette.h"
#include "pc98/zun/random.h"

#include <string.h>

typedef enum {
    YUUKA_CLIP_NONE,
    YUUKA_CLIP_WRAP,
    YUUKA_CLIP_CENTER,
} YUUKA_CLIP;

typedef struct {
    MATH16_VECTOR position;
    uint8_t angle;
    uint8_t speed;
} YUUKA_SHAPE;

static BACKGROUND m_Background;
static const STAGE_SCRIPT *m_Stage;
static const STAGE_MAP *m_Map;
static uint16_t m_TileCount;
static uint8_t m_Dirty[50][32];
static uint8_t m_PreviousRow;

static struct {
    int16_t cel;
    uint8_t level;
    bool active;
} m_Carpet;

static struct {
    const SPRITE_BANK *bank;
    int16_t centers[3];
} m_Stars;

static struct {
    YUUKA_SHAPE shapes[57];
    uint16_t pattern;
    uint16_t flyout_speed;
    uint8_t state;
    uint8_t fade;
    uint8_t palette_latch;
    YUUKA_CLIP clip;
    uint16_t segment;
    uint16_t bottom;
    uint16_t top;
    uint8_t dark_x;
    uint8_t passes;
} m_Yuuka6;

static const uint8_t m_CarpetImages[3][24] = {
    {
        0, 0, 0, 48, 0, 48, 0,  0, 0,  0, 0, 0,
        0, 0, 0, 0,  0, 0,  49, 0, 49, 0, 0, 0,
    },
    {
        36, 35, 34, 50, 34, 50, 34, 34, 34, 34, 34, 34,
        34, 34, 34, 34, 34, 34, 51, 34, 51, 34, 35, 36,
    },
    {
        39, 38, 37, 52, 37, 52, 37, 37, 37, 37, 37, 37,
        37, 37, 37, 37, 37, 37, 53, 37, 53, 37, 38, 39,
    },
};

static const uint8_t m_CarpetAnimation[8][24] = {
    { 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2 },
    { 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 1, 1, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2 },
    { 2, 2, 2, 2, 2, 2, 2, 2, 2, 1, 1, 0, 0, 1, 1, 2, 2, 2, 2, 2, 2, 2, 2, 2 },
    { 2, 2, 2, 2, 2, 2, 2, 1, 1, 0, 0, 0, 0, 0, 0, 1, 1, 2, 2, 2, 2, 2, 2, 2 },
    { 2, 2, 2, 2, 2, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 2, 2, 2, 2, 2 },
    { 2, 2, 0, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 2, 2, 2 },
    { 2, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 2 },
    { 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1 },
};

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

static void M_CheckerStore(
    const uint16_t segment, const uint16_t offset, const uint8_t color)
{
    const uint32_t address = (uint32_t)segment * 16 + offset;
    for (size_t byte = 0; byte < 4; byte++) {
        const uint32_t pixel = ((address + byte) & 32767) * 8;
        for (size_t bit = 0; bit < 8; bit++) {
            Video_WritePixel(pixel + bit, 0, color);
        }
    }
}

static RESULT M_DrawCheckerboard(void)
{
    FAIL_IF(
        m_Yuuka6.segment < 0xa850 || m_Yuuka6.segment > 0xaf6c,
        "Checkerboard segment outside owned graphics range");
    uint8_t remaining = m_Yuuka6.passes;
    uint8_t color = 0;
    uint8_t x = m_Yuuka6.dark_x;
    do {
        uint16_t segment = m_Yuuka6.segment;
        uint16_t offset = (uint16_t)(x + m_Yuuka6.bottom);
        while (true) {
            do {
                for (size_t column = 0; column < 6; column++) {
                    M_CheckerStore(segment, offset, color);
                    offset = (uint16_t)(offset + 8);
                }
                offset = (uint16_t)(offset - 128);
            } while (Math16_Wrap(offset) >= 0);
            x ^= 12;
            segment = (uint16_t)(segment - 160);
            if (Math16_Wrap(segment) > Math16_Wrap(0xa850)) {
                offset = (uint16_t)(x + 2480);
                continue;
            }
            if (segment == 0xa7b0) {
                break;
            }
            segment = 0xa850;
            offset = (uint16_t)(x + m_Yuuka6.top);
        }
        remaining--;
        color = 1;
        x = m_Yuuka6.dark_x ^ 12;
    } while (remaining != 0);
    m_Yuuka6.segment = (uint16_t)(m_Yuuka6.segment - 20);
    m_Yuuka6.bottom = (uint16_t)(m_Yuuka6.bottom + 320);
    if (Math16_Wrap(m_Yuuka6.segment) < Math16_Wrap(0xaee0)) {
        m_Yuuka6.segment = 0xaf6c;
        m_Yuuka6.bottom = 320;
        m_Yuuka6.dark_x ^= 12;
    }
    m_Yuuka6.top = (uint16_t)(m_Yuuka6.top - 320);
    if (Math16_Wrap(m_Yuuka6.top) < 0) {
        m_Yuuka6.top = 2480;
    }
    return OK;
}

static RESULT M_ClipYuukaShape(YUUKA_SHAPE *const shape)
{
    MATH16_VECTOR *const p = &shape->position;
    if (m_Yuuka6.clip == YUUKA_CLIP_CENTER) {
        shape->speed++;
        if (p->x <= -128 || p->x >= 6272 || p->y <= -128 || p->y >= 6144) {
            p->x = 3072;
            p->y = 2944;
            shape->speed = (uint8_t)m_Yuuka6.flyout_speed;
        }
    } else if (m_Yuuka6.clip == YUUKA_CLIP_WRAP) {
        if (p->x <= -128) {
            p->x = Math16_Wrap(p->x + 6400);
        } else if (p->x >= 6272) {
            p->x = Math16_Wrap(p->x - 6400);
        }
        if (p->y <= -128) {
            p->y = Math16_Wrap(p->y + 6272);
        } else if (p->y >= 6144) {
            p->y = Math16_Wrap(p->y - 6272);
        }
    } else if (m_Yuuka6.clip != YUUKA_CLIP_NONE) {
        return FAIL("Unowned Yuuka background clip");
    }
    return OK;
}

static void M_SetYuukaMotion(const uint8_t angle, const uint8_t speed)
{
    for (size_t i = 0; i < 56; i++) {
        m_Yuuka6.shapes[i].angle = angle;
        m_Yuuka6.shapes[i].speed = speed;
    }
}

static RESULT M_PointYuukaOutward(const uint8_t speed)
{
    for (size_t i = 0; i < 56; i++) {
        YUUKA_SHAPE *const shape = &m_Yuuka6.shapes[i];
        MUST(Math16_AngleAbs16(
            Math16_Wrap(shape->position.y - 3072),
            Math16_Wrap(shape->position.x - 3200), &shape->angle));
        shape->speed = speed;
    }
    return OK;
}

static void M_ScatterYuukaShapes(const bool diagonal, const uint8_t speed)
{
    for (size_t i = 0; i < 56; i++) {
        YUUKA_SHAPE *const shape = &m_Yuuka6.shapes[i];
        shape->position.x = (int16_t)(Random_RingU16() % 6144);
        shape->position.y = (int16_t)(Random_RingU16() % 5888);
        shape->angle = diagonal ? (uint8_t)((Random_RingU16() & 15) - 72) : 64;
        shape->speed = speed;
    }
}

static void M_ToggleYuukaState(void)
{
    m_Yuuka6.state += (m_Yuuka6.state & 1) != 0 ? -1 : 1;
}

static RESULT M_DrawYuukaParticles(
    const uint8_t phase, const BFNT_PATTERN_IMAGE patterns[256],
    bool *const palette_changed)
{
    if (m_Yuuka6.fade == 0) {
        if (m_Yuuka6.state == 0 || m_Yuuka6.state == 8
            || m_Yuuka6.state == 12) {
            m_Yuuka6.clip = YUUKA_CLIP_WRAP;
        } else if (m_Yuuka6.state == 6 || m_Yuuka6.state == 10) {
            m_Yuuka6.clip = YUUKA_CLIP_CENTER;
        }
    }
    const uint8_t fade =
        m_Yuuka6.fade < 128 ? m_Yuuka6.fade : 255 - m_Yuuka6.fade;
    const uint8_t color = m_Yuuka6.state < 16 ? 8 : 9;
    if (m_Yuuka6.state < 16) {
        const uint8_t red =
            (m_Yuuka6.state & 1) != 0 ? fade : g_Palette->colors[0][0];
        const uint8_t blue = (m_Yuuka6.state & 1) != 0 ? fade : fade * 3 / 2;
        Palette_SetColor(0, red, g_Palette->colors[0][1], blue);
    } else if (m_Yuuka6.palette_latch == 0) {
        Palette_SetColor(0, 0, 0, (uint8_t)(fade * 3 / 2));
        if (fade >= 127) {
            m_Yuuka6.palette_latch = 1;
        }
    }
    *palette_changed = true;
    if (m_Yuuka6.state <= 3) {
        if (phase > 2) {
            m_Yuuka6.fade++;
            if (m_Yuuka6.fade >= 254) {
                m_Yuuka6.pattern = 120;
                m_Yuuka6.state = 4;
                M_SetYuukaMotion(64, 64);
                m_Yuuka6.fade = 255;
                m_Yuuka6.flyout_speed = 64;
            }
        } else if (m_Yuuka6.fade == 255) {
            m_Yuuka6.pattern++;
            m_Yuuka6.state++;
            if (m_Yuuka6.state >= 4) {
                m_Yuuka6.state = 0;
                m_Yuuka6.pattern = 120;
            }
            for (size_t i = 0; i < 56; i++) {
                m_Yuuka6.shapes[i].angle =
                    (uint8_t)(128 - m_Yuuka6.shapes[i].angle);
            }
        }
    } else if (m_Yuuka6.state <= 5) {
        if (phase > 4) {
            m_Yuuka6.fade++;
            if (m_Yuuka6.fade >= 254) {
                m_Yuuka6.pattern = 120;
                m_Yuuka6.state = 6;
                MUST(M_PointYuukaOutward(16));
                m_Yuuka6.flyout_speed = 16;
                m_Yuuka6.fade = 255;
            }
        } else if (m_Yuuka6.fade == 255) {
            M_ToggleYuukaState();
        }
    } else if (
        m_Yuuka6.state == 6 || m_Yuuka6.state == 7 || m_Yuuka6.state == 10
        || m_Yuuka6.state == 11) {
        if (phase == 7 || phase == 8 || phase == 11 || phase == 12) {
            m_Yuuka6.fade++;
            if (m_Yuuka6.fade >= 254) {
                m_Yuuka6.pattern = 120;
                m_Yuuka6.state = m_Yuuka6.state < 10 ? 8 : 12;
                M_ScatterYuukaShapes(true, 72);
                m_Yuuka6.flyout_speed = 64;
                m_Yuuka6.fade = 255;
            }
        } else if (m_Yuuka6.fade == 255) {
            M_ToggleYuukaState();
        }
    } else if (
        m_Yuuka6.state == 8 || m_Yuuka6.state == 9 || m_Yuuka6.state == 12
        || m_Yuuka6.state == 13) {
        if (phase == 9 || phase == 10 || phase >= 13) {
            m_Yuuka6.fade++;
            if (m_Yuuka6.fade >= 254) {
                m_Yuuka6.pattern = 120;
                m_Yuuka6.state = m_Yuuka6.state < 12 ? 10 : 14;
                MUST(M_PointYuukaOutward(m_Yuuka6.state == 14 ? 64 : 16));
                m_Yuuka6.flyout_speed = 64;
                m_Yuuka6.fade = 255;
            }
        } else if (m_Yuuka6.fade == 255) {
            M_ToggleYuukaState();
        }
    } else if (m_Yuuka6.state <= 15) {
        for (size_t i = 0; i < 56; i++) {
            m_Yuuka6.shapes[i].angle += m_Yuuka6.state == 14 ? 2 : -2;
        }
        if (phase >= 15) {
            m_Yuuka6.fade++;
            if (m_Yuuka6.fade >= 254) {
                m_Yuuka6.pattern = 124;
                m_Yuuka6.state = 16;
                m_Yuuka6.fade = 255;
                M_ScatterYuukaShapes(false, 192);
                m_Yuuka6.flyout_speed = 192;
            }
        } else if (m_Yuuka6.fade == 255) {
            M_ToggleYuukaState();
        }
    } else if (m_Yuuka6.state == 16 && phase >= 254) {
        m_Yuuka6.pattern = 125;
        m_Yuuka6.state = 17;
        m_Yuuka6.fade = 255;
        M_SetYuukaMotion(64, 16);
        m_Yuuka6.flyout_speed = 16;
    }
    m_Yuuka6.fade++;
    for (size_t i = 0; i < 56; i++) {
        YUUKA_SHAPE *const shape = &m_Yuuka6.shapes[i];
        const MATH16_VECTOR velocity =
            Math16_ToVector(shape->speed, shape->angle);
        shape->position.x = Math16_Wrap(shape->position.x + velocity.x);
        shape->position.y = Math16_Wrap(shape->position.y + velocity.y);
        MUST(M_ClipYuukaShape(shape));
    }
    for (size_t i = 0; i < 56; i++) {
        const uint16_t pattern =
            (uint16_t)(m_Yuuka6.pattern + (m_Yuuka6.state >= 17 ? i % 3 : 0));
        FAIL_IF(
            patterns == nullptr || pattern >= 256,
            "Unowned Yuuka particle pattern");
        const BFNT_PATTERN_IMAGE *const image = &patterns[pattern];
        FAIL_IF(
            image->bank == nullptr || image->bank->bytes == nullptr
                || image->image >= image->bank->count || image->bank->width == 0
                || image->bank->width % 8 != 0 || image->bank->height == 0,
            "Invalid Yuuka particle pattern %u", pattern);
        const size_t packet_size =
            (size_t)image->bank->width / 8 * image->bank->height * 5;
        FAIL_IF(packet_size < 32, "Yuuka particle packet is too short");
        uint8_t bytes[160] = {};
        memcpy(bytes, image->bank->bytes + image->image * packet_size, 32);
        const BFNT_PATTERN_BANK mono = {
            .width = 16,
            .height = 16,
            .count = 1,
            .bytes = bytes,
        };
        Draw_PackedPatternMask(
            &mono, 0,
            Math16_Wrap(Math16_ToPixel(m_Yuuka6.shapes[i].position.x) + 24),
            Math16_Wrap(Math16_ToPixel(m_Yuuka6.shapes[i].position.y) + 8), 0,
            color, false);
    }
    return OK;
}

RESULT Background_Begin(
    const STAGE stage, const STAGE_SCRIPT *const script,
    const STAGE_MAP *const map, const TILE_IMAGES *const tiles,
    const SPRITE_BANK *const stage_sprites)
{
    Background_End();
    ASSERT(stage >= STAGE_ONE && stage <= STAGE_EXTRA);
    MUST(Scripts_ValidateStage(script, map));
    FAIL_IF(
        script->order_count < 5 || script->speed_count <= script->order_count
            || script->speeds[script->order_count] != 0,
        "Invalid background scroll stream");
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
    if (stage == STAGE_FIVE) {
        FAIL_IF(
            stage_sprites == nullptr || stage_sprites->pixels == nullptr
                || stage_sprites->width != 96 || stage_sprites->height != 80
                || stage_sprites->count != 1
                || stage_sprites->layout != CDG_COLORS,
            "Invalid Stage 5 star bank");
        m_Stars.bank = stage_sprites;
        m_Stars.centers[0] = 5120;
        m_Stars.centers[1] = 640;
        m_Stars.centers[2] = 3040;
    }
    m_Stage = script;
    m_Map = map;
    m_TileCount = tile_count;
    m_Background.speed = script->speed_count;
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
                map->sections[script->order[section]].tiles[row], 24);
        }
    }
    m_Carpet.active = stage == STAGE_FOUR;
    return OK;
}

void Background_End(void)
{
    const uint8_t mask_color = m_Background.mask_color;
    memset(&m_Background, 0, sizeof(m_Background));
    m_Background.mask_color = mask_color;
    memset(m_Dirty, 0, sizeof(m_Dirty));
    m_PreviousRow = 0;
    m_Stage = nullptr;
    m_Map = nullptr;
    m_TileCount = 0;
    m_Carpet.active = false;
    m_Stars.bank = nullptr;
}

void Background_ResetStageEffects(void)
{
    ASSERT(m_Stage == nullptr);
    memset(&m_Carpet, 0, sizeof(m_Carpet));
    memset(&m_Stars, 0, sizeof(m_Stars));
    memset(&m_Yuuka6, 0, sizeof(m_Yuuka6));
    m_Yuuka6.segment = 0xaf30;
    m_Yuuka6.bottom = 0x04b0;
    m_Yuuka6.top = 0x09b0;
    m_Yuuka6.dark_x = 4;
    m_Yuuka6.passes = 2;
}

void Background_GetShotTail(SHOT_TAIL_VALUES *const tail)
{
    tail->mask_color = m_Background.mask_color;
    tail->background_state = m_Yuuka6.state;
    tail->background_fade = m_Yuuka6.fade;
    for (size_t i = 0; i < ARRAY_SIZE(tail->shapes); i++) {
        tail->shapes[i].position = m_Yuuka6.shapes[i].position;
        tail->shapes[i].angle = m_Yuuka6.shapes[i].angle;
        tail->shapes[i].speed = m_Yuuka6.shapes[i].speed;
    }
}

void Background_SetShotTail(const SHOT_TAIL_VALUES *const tail)
{
    m_Background.mask_color = tail->mask_color;
    m_Yuuka6.state = tail->background_state;
    m_Yuuka6.fade = tail->background_fade;
    for (size_t i = 0; i < ARRAY_SIZE(tail->shapes); i++) {
        m_Yuuka6.shapes[i].position = tail->shapes[i].position;
        m_Yuuka6.shapes[i].angle = tail->shapes[i].angle;
        m_Yuuka6.shapes[i].speed = tail->shapes[i].speed;
    }
}

RESULT Background_DrawYuuka6(
    const uint8_t boss_phase, const int16_t boss_frame,
    const TRANSITION_MASKS *const masks, const BFNT_PATTERN_IMAGE patterns[256],
    bool *const palette_changed)
{
    if (boss_phase == 0) {
        Draw_StageBoxFill(32, 16, 415, 383, 1);
        if (boss_frame != 2) {
            return OK;
        }
        for (size_t i = 0; i < 56; i++) {
            m_Yuuka6.shapes[i].position.x = (int16_t)(Random_RingU16() % 6144);
            m_Yuuka6.shapes[i].position.y = (int16_t)(Random_RingU16() % 5888);
            m_Yuuka6.shapes[i].angle = 96;
            m_Yuuka6.shapes[i].speed = 16;
        }
        m_Yuuka6.flyout_speed = 16;
        m_Yuuka6.pattern = 120;
        m_Yuuka6.state = 0;
        m_Yuuka6.fade = 0;
        return OK;
    }
    if (boss_phase == 1) {
        const uint8_t cel = (uint8_t)(boss_frame / 4);
        if (cel < 8) {
            Draw_StageBoxFill(32, 16, 415, 383, 1);
        } else {
            MUST(M_DrawCheckerboard());
        }
        FAIL_IF(masks == nullptr || cel >= 16, "Unowned Yuuka entrance mask");
        Background_DrawMask(masks, cel);
        return OK;
    }
    if (boss_phase < 254) {
        MUST(M_DrawCheckerboard());
    } else {
        Draw_StageBoxFill(32, 16, 415, 383, 1);
    }
    return M_DrawYuukaParticles(boss_phase, patterns, palette_changed);
}

RESULT Background_DrawStage(
    const uint16_t frame, const uint8_t boss_phase, const bool scroll_active)
{
    if (m_Stars.bank != nullptr) {
        if (boss_phase >= 1 && boss_phase < 254) {
            return OK;
        }
        for (size_t i = 0; i < 3; i++) {
            m_Stars.centers[i] = Math16_Wrap(m_Stars.centers[i] + 64);
            if (m_Stars.centers[i] >= 6400) {
                m_Stars.centers[i] = Math16_Wrap(m_Stars.centers[i] - 6400);
            }
            int16_t top = Math16_ToPixel(Math16_Wrap(m_Stars.centers[i] - 384));
            if (scroll_active) {
                top = Math16_Wrap(top + m_Background.scroll_line);
            }
            if (top < 0) {
                top = Math16_Wrap(top + 400);
            } else if (top >= 400) {
                top = Math16_Wrap(top - 400);
            }
            FAIL_IF(
                top < 0 || top >= 400,
                "Star destination outside physical page");
            Draw_SpriteRollPlane(m_Stars.bank, 0, 48 + i * 128, top, 0, 3);
        }
        return OK;
    }
    if (!m_Carpet.active) {
        return OK;
    }
    Background_Invalidate((MATH16_VECTOR) { 3072, 0 }, 384, 2);
    FAIL_IF(
        m_Carpet.cel < 0 || m_Carpet.cel >= 8, "Invalid carpet animation cel");
    const uint16_t row = m_Background.scroll_line / 16;
    for (size_t column = 0; column < 24; column++) {
        if (m_CarpetAnimation[m_Carpet.cel][column] == 2) {
            FAIL_IF(m_Carpet.level >= 3, "Invalid carpet light level");
            const uint8_t image = m_CarpetImages[m_Carpet.level][column];
            FAIL_IF(image >= m_TileCount, "Missing carpet tile %u", image);
            FAIL_IF(row >= 25, "Carpet row outside background ring");
            m_Background.ring[row][column] = image;
        }
    }
    if (frame <= 1) {
        for (size_t y = 0; y < 25; y++) {
            for (size_t column = 0; column < 24; column++) {
                const uint8_t image = m_CarpetImages[0][column];
                FAIL_IF(image >= m_TileCount, "Missing carpet tile %u", image);
                m_Background.ring[y][column] = image;
            }
        }
        Background_InvalidateAll();
        m_Carpet.level = 0;
        return OK;
    }
    if (m_Carpet.level == 0 && frame < 1664) {
        return OK;
    }
    if (m_Carpet.level >= 2) {
        m_Carpet.active = false;
        return OK;
    }
    for (size_t column = 0; column < 24; column++) {
        if (m_CarpetAnimation[m_Carpet.cel][column] == 1) {
            const uint8_t image = m_CarpetImages[m_Carpet.level + 1][column];
            FAIL_IF(image >= m_TileCount, "Missing carpet tile %u", image);
            for (size_t y = 0; y < 25; y++) {
                m_Background.ring[y][column] = image;
            }
            for (size_t y = 0; y < 50; y++) {
                m_Dirty[y][column] = 1;
            }
        }
    }
    if (frame % 4 == 0) {
        m_Carpet.cel++;
        if (m_Carpet.cel > 7) {
            m_Carpet.level++;
            m_Carpet.cel = 0;
        }
    }
    return OK;
}

void Background_InvalidateStage(void)
{
    if (m_Stars.bank == nullptr) {
        return;
    }
    for (size_t i = 0; i < 3; i++) {
        Background_Invalidate(
            (MATH16_VECTOR) {
                1024 + i * 2048,
                Math16_Wrap(m_Stars.centers[i] - 64),
            },
            96, 80);
    }
}

void Background_DropStreams(void)
{
    ASSERT(m_Background.speed == 0 && !m_Background.streams_dropped);
    m_Stage = nullptr;
    m_Map = nullptr;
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

void Background_Update(const bool scroll_active)
{
    ASSERT(
        m_Stage != nullptr && m_Map != nullptr
        && !m_Background.streams_dropped);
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
            ASSERT(m_Background.speed_cursor < m_Stage->speed_count);
            m_Background.speed = m_Stage->speeds[m_Background.speed_cursor];
            if (m_Background.speed == 0) {
                m_Background.scroll_line = 0;
                m_Background.previous_advance = 0;
                return;
            }
        } else {
            m_Background.row_in_section--;
        }
        ASSERT(m_Background.section_cursor < m_Stage->order_count);
        memcpy(
            m_Background.ring[row],
            m_Map->sections[m_Stage->order[m_Background.section_cursor]]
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
