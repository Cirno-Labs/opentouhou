#include "th04/bomb.h"

#include "th04/audio.h"
#include "th04/background.h"
#include "th04/display/draw.h"
#include "th04/display/video.h"
#include "th04/effect_pool.h"
#include "th04/item_pool.h"

#include "core/base/assert.h"
#include "core/base/utils.h"
#include "pc98/zun/palette.h"
#include "pc98/zun/random.h"

#include <string.h>

typedef struct {
    MATH16_VECTOR center;
    uint8_t angle;
    uint8_t speed;
} BOMB_STAR;

// One character's Bomb: its files, its colors, and how its stars start,
// re-enter the field and which circles it adds while the portrait shows.
// init_star runs after the star's random center is drawn.
typedef struct {
    const char *mask_path;
    const char *picture_path;
    uint8_t mask_color;
    uint8_t frame_color;
    uint8_t circle_color;
    uint8_t star_color;
    void (*init_star)(BOMB_STAR *star);
    void (*wrap_star)(BOMB_STAR *star, size_t i);
    void (*add_circles)(uint8_t frame, uint16_t stage_frame);
} BOMB_STRATEGY;

static struct {
    BOMB view;
    const BOMB_ASSETS *assets;
    const BOMB_STRATEGY *strategy;
    BOMB_STAR stars[49];
    uint8_t palette_backup[3];
    uint8_t frame;
    bool begun;
} m_Bomb;

const BOMB *const g_Bomb = &m_Bomb.view;

static const CLIP m_Screen = { 0, 0, 639, 399 };

// Reimu: stars rise along both sides; circles orbit the field's center.

static void M_InitStarReimu(BOMB_STAR *const star)
{
    star->angle = 0xc0;
    while (star->center.x >= 128 * 16 && star->center.x <= 256 * 16) {
        star->center.x = Random_RingU16() % (384 * 16);
    }
    const int16_t distance = star->center.x <= 192 * 16
        ? 130 * 16 - star->center.x
        : star->center.x - 254 * 16;
    star->speed = distance / 9;
}

static void M_WrapStarReimu(BOMB_STAR *const star, const size_t i)
{
    star->center.y = 384 * 16;
}

static void M_AddCirclesReimu(const uint8_t frame, const uint16_t stage_frame)
{
    uint8_t angle = (uint8_t)(stage_frame * 4u);
    EffectPool_AddCircle(
        (MATH16_VECTOR) {
            Math16_PolarX(192 * 16, 128 * 16, angle),
            Math16_PolarY(184 * 16, 128 * 16, angle),
        },
        true);
    angle = (uint8_t)(0x80 - angle);
    EffectPool_AddCircle(
        (MATH16_VECTOR) {
            Math16_PolarX(192 * 16, 128 * 16, angle),
            Math16_PolarY(184 * 16, 128 * 16, angle),
        },
        true);
}

// Marisa: stars stream in from the left and the bottom; circles sweep
// across the field and up.

static void M_InitStarMarisa(BOMB_STAR *const star)
{
    star->angle = 0xe0;
    star->speed = (uint8_t)((Random_RingU16() & 127) + 160);
}

static void M_WrapStarMarisa(BOMB_STAR *const star, const size_t i)
{
    if ((i & 1) != 0) {
        star->center.x = -128;
        star->center.y = Random_RingU16() % (368 * 16);
    } else {
        star->center.x = Random_RingU16() % (384 * 16);
        star->center.y = 376 * 16;
    }
}

static void M_AddCirclesMarisa(const uint8_t frame, const uint16_t stage_frame)
{
    int16_t x = (frame - 80) * 4;
    const int16_t y = (161 - frame) * 3 + 40;
    if (frame < 120) {
        x = Math16_Wrap(
            x + Random_RingU16() % ((frame - 80) * 8) - (frame - 64) * 4);
    } else {
        x = Math16_Wrap(
            x + Random_RingU16() % ((161 - frame) * 8) - (161 - frame) * 4);
    }
    EffectPool_AddCircle(
        (MATH16_VECTOR) { Math16_FromPixel(x), Math16_FromPixel(y) }, true);
}

static const BOMB_STRATEGY m_Strategies[CHARACTER_COUNT] = {
    [CHARACTER_REIMU] = {
        .mask_path = "main/BB0.BB",
        .picture_path = "main/BB0.CDG",
        .mask_color = 15,
        .frame_color = 15,
        .circle_color = 9,
        .star_color = 14,
        .init_star = M_InitStarReimu,
        .wrap_star = M_WrapStarReimu,
        .add_circles = M_AddCirclesReimu,
    },
    [CHARACTER_MARISA] = {
        .mask_path = "main/BB1.BB",
        .picture_path = "main/BB1.CDG",
        .mask_color = 2,
        .frame_color = 1,
        .circle_color = 15,
        .star_color = 8,
        .init_star = M_InitStarMarisa,
        .wrap_star = M_WrapStarMarisa,
        .add_circles = M_AddCirclesMarisa,
    },
};

static RESULT M_Load(
    VFS *const files, const CHARACTER character,
    const ALLOCATOR *const allocator, BOMB_ASSETS *const out)
{
    const BOMB_STRATEGY *const strategy = &m_Strategies[character];
    READER reader;
    MUST(Vfs_Open(files, strategy->mask_path, VFS_STREAM, &reader));
    RESULT result = SpriteAssets_LoadMasks(&reader, &out->masks);
    Reader_Close(&reader);
    MUST(result);
    MUST(Vfs_Open(files, strategy->picture_path, VFS_STREAM, &reader));
    result = SpriteAssets_LoadCdg(&reader, allocator, &out->picture);
    Reader_Close(&reader);
    MUST(result);
    FAIL_IF(
        out->picture.width != 384 || out->picture.height != 274
            || out->picture.count != 1 || out->picture.layout != CDG_COLORS,
        "Invalid bomb picture geometry or layout");
    return OK;
}

static void M_InitStars(void)
{
    for (size_t i = 0; i < 48; i++) {
        BOMB_STAR *const star = &m_Bomb.stars[i];
        star->center.x = Random_RingU16() % (384 * 16);
        star->center.y = Random_RingU16() % (368 * 16);
        m_Bomb.strategy->init_star(star);
    }
}

static void M_DrawStars(void)
{
    if (m_Bomb.frame == 48) {
        M_InitStars();
    }
    for (size_t i = 0; i < 48; i++) {
        BOMB_STAR *const star = &m_Bomb.stars[i];
        const MATH16_VECTOR velocity =
            Math16_ToVector(star->speed, star->angle);
        star->center.x = Math16_Wrap(star->center.x + velocity.x);
        star->center.y = Math16_Wrap(star->center.y + velocity.y);
        if (star->center.x <= -128 || star->center.x >= 392 * 16
            || star->center.y <= -128 || star->center.y >= 384 * 16) {
            m_Bomb.strategy->wrap_star(star, i);
        }
        Draw_PackedPatternMask(
            m_Bomb.assets->small_patterns, 92,
            Math16_ToPixel(star->center.x) + 24,
            Math16_ToPixel(star->center.y) + 8, 0, m_Bomb.strategy->star_color,
            false);
    }
}

static bool M_DrawCharacter(const uint16_t stage_frame)
{
    const BOMB_STRATEGY *const strategy = m_Bomb.strategy;
    Draw_BoxFill(&m_Screen, 32, 16, 415, 55, strategy->frame_color);
    Draw_BoxFill(&m_Screen, 32, 330, 415, 383, strategy->frame_color);
    Draw_OpaqueSprite(&m_Bomb.assets->picture, 0, 32, 56);
    bool palette_changed = false;
    if (m_Bomb.frame <= 80) {
        EffectPool_SetCircleColor(strategy->circle_color);
        Palette_SetToneQuiet(196 - (m_Bomb.frame - 48) * 3);
        palette_changed = true;
    } else if (m_Bomb.frame <= 160 && (stage_frame & 3) == 0) {
        strategy->add_circles(m_Bomb.frame, stage_frame);
        Audio_PlayEffect(AUDIO_EFFECT_BLAST);
    }
    M_DrawStars();
    return palette_changed;
}

RESULT Bomb_Load(
    VFS *const files, const CHARACTER character,
    const BFNT_PATTERN_BANK *const small_patterns,
    const ALLOCATOR *const allocator, BOMB_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    FAIL_IF(
        character < 0 || character >= CHARACTER_COUNT,
        "Invalid bomb character");
    ASSERT(small_patterns->width == 16 && small_patterns->height == 16);
    ASSERT(small_patterns->count >= 93 && small_patterns->bytes != nullptr);
    MUST(M_Load(files, character, allocator, out));
    out->small_patterns = small_patterns;
    return OK;
}

void Bomb_Begin(const BOMB_ASSETS *const assets, const CHARACTER character)
{
    ASSERT(!m_Bomb.begun && character >= 0 && character < CHARACTER_COUNT);
    ASSERT(assets->picture.width == 384 && assets->picture.height == 274);
    ASSERT(assets->picture.count == 1 && assets->picture.layout == CDG_COLORS);
    ASSERT(
        assets->picture.pixels != nullptr && assets->small_patterns != nullptr);
    ASSERT(
        assets->small_patterns->width == 16
        && assets->small_patterns->height == 16);
    ASSERT(
        assets->small_patterns->count >= 93
        && assets->small_patterns->bytes != nullptr);
    memset(&m_Bomb, 0, sizeof(m_Bomb));
    m_Bomb.assets = assets;
    m_Bomb.strategy = &m_Strategies[character];
    m_Bomb.begun = true;
    Bomb_ResetStage();
}

void Bomb_End(void)
{
    memset(&m_Bomb, 0, sizeof(m_Bomb));
}

void Bomb_ResetStage(void)
{
    ASSERT(m_Bomb.begun);
    m_Bomb.view.active = false;
    m_Bomb.view.background = BOMB_BACKGROUND_NONE;
}

void Bomb_Start(void)
{
    ASSERT(m_Bomb.begun && !m_Bomb.view.active);
    m_Bomb.view.active = true;
    m_Bomb.frame = 0;
    m_Bomb.view.background = BOMB_BACKGROUND_CAPTURED;
}

BOMB_FRAME_RESULT Bomb_UpdateAndDraw(
    const uint16_t stage_frame, const uint16_t scroll_line)
{
    ASSERT(m_Bomb.begun);
    BOMB_FRAME_RESULT result = {};
    if (!m_Bomb.view.active) {
        return result;
    }
    if (m_Bomb.frame < 48) {
        const uint8_t cel =
            m_Bomb.frame < 32 ? m_Bomb.frame / 4 : m_Bomb.frame / 2 - 8;
        Background_SetMaskColor(m_Bomb.strategy->mask_color);
        Background_DrawMask(&m_Bomb.assets->masks, cel);
    } else if (m_Bomb.frame < 176) {
        if (m_Bomb.frame == 48) {
            result.scroll = BOMB_SCROLL_STOP;
            Video_ScrollUp(0);
            m_Bomb.view.background = BOMB_BACKGROUND_NONE;
            memcpy(m_Bomb.palette_backup, g_Palette->colors[14], 3);
            Palette_SetColor(14, 240, 176, 192);
        }
        result.palette_changed = M_DrawCharacter(stage_frame);
    } else if (m_Bomb.frame < 226) {
        if (m_Bomb.frame == 176) {
            Audio_PlayEffect(AUDIO_EFFECT_EXPLOSION);
            result.scroll = BOMB_SCROLL_RESUME;
            ItemPool_SetPull(false);
        }
        Palette_SetColor(
            14, m_Bomb.palette_backup[0], m_Bomb.palette_backup[1],
            m_Bomb.palette_backup[2]);
        m_Bomb.view.background = BOMB_BACKGROUND_CURRENT;
        Palette_SetToneQuiet(200 - (m_Bomb.frame - 176) * 2);
        result.palette_changed = true;
        if (m_Bomb.frame == 177) {
            Video_ScrollUp(scroll_line);
        }
    } else {
        m_Bomb.view.active = false;
        Palette_SetToneQuiet(100);
        result.palette_changed = true;
        EffectPool_SetCircleColor(13);
    }
    m_Bomb.frame++;
    return result;
}
