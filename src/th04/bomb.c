#include "th04/bomb.h"

#include "th04/audio.h"
#include "th04/background.h"
#include "th04/display/draw.h"
#include "th04/display/video.h"
#include "th04/effects.h"
#include "th04/items.h"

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

static struct {
    BOMB view;
    const BOMB_ASSETS *assets;
    CHARACTER character;
    BOMB_STAR stars[49];
    uint8_t palette_backup[3];
    uint8_t frame;
    bool begun;
} m_Bomb;

const BOMB *const g_Bomb = &m_Bomb.view;

static const char *const m_MaskPaths[] = { "main/BB0.BB", "main/BB1.BB" };
static const char *const m_PicturePaths[] = { "main/BB0.CDG", "main/BB1.CDG" };
static const CLIP m_Screen = { 0, 0, 639, 399 };

static RESULT M_Load(
    VFS *const files, const CHARACTER character,
    const ALLOCATOR *const allocator, BOMB_ASSETS *const out)
{
    READER reader;
    MUST(Vfs_Open(files, m_MaskPaths[character], VFS_STREAM, &reader));
    RESULT result = Sprites_LoadMasks(&reader, &out->masks);
    Reader_Close(&reader);
    MUST(result);
    MUST(Vfs_Open(files, m_PicturePaths[character], VFS_STREAM, &reader));
    result = Sprites_LoadCdg(&reader, allocator, &out->picture);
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
        if (m_Bomb.character == CHARACTER_REIMU) {
            star->angle = 0xc0;
            while (star->center.x >= 128 * 16 && star->center.x <= 256 * 16) {
                star->center.x = Random_RingU16() % (384 * 16);
            }
            const int16_t distance = star->center.x <= 192 * 16
                ? 130 * 16 - star->center.x
                : star->center.x - 254 * 16;
            star->speed = distance / 9;
        } else {
            star->angle = 0xe0;
            star->speed = (uint8_t)((Random_RingU16() & 127) + 160);
        }
    }
}

static void M_DrawStars(void)
{
    if (m_Bomb.frame == 48) {
        M_InitStars();
    }
    for (size_t i = 0; i < 48; i++) {
        BOMB_STAR *const star = &m_Bomb.stars[i];
        const MATH16_VECTOR velocity = Math16_Vector(star->speed, star->angle);
        star->center.x = Math16_Wrap(star->center.x + velocity.x);
        star->center.y = Math16_Wrap(star->center.y + velocity.y);
        if (star->center.x <= -128 || star->center.x >= 392 * 16
            || star->center.y <= -128 || star->center.y >= 384 * 16) {
            if (m_Bomb.character == CHARACTER_REIMU) {
                star->center.y = 384 * 16;
            } else if ((i & 1) != 0) {
                star->center.x = -128;
                star->center.y = Random_RingU16() % (368 * 16);
            } else {
                star->center.x = Random_RingU16() % (384 * 16);
                star->center.y = 376 * 16;
            }
        }
        Draw_PackedPatternMask(
            m_Bomb.assets->small_patterns, 92,
            Math16_ToPixel(star->center.x) + 24,
            Math16_ToPixel(star->center.y) + 8, 0,
            m_Bomb.character == CHARACTER_REIMU ? 14 : 8, false);
    }
}

static bool M_DrawCharacter(const uint16_t stage_frame)
{
    const bool reimu = m_Bomb.character == CHARACTER_REIMU;
    const uint8_t color = reimu ? 15 : 1;
    Draw_BoxFill(&m_Screen, 32, 16, 415, 55, color);
    Draw_BoxFill(&m_Screen, 32, 330, 415, 383, color);
    Draw_OpaqueSprite(&m_Bomb.assets->picture, 0, 32, 56);
    bool palette_changed = false;
    if (m_Bomb.frame <= 80) {
        Effects_SetCircleColor(reimu ? 9 : 15);
        Palette_SetToneQuiet(196 - (m_Bomb.frame - 48) * 3);
        palette_changed = true;
    } else if (m_Bomb.frame <= 160 && (stage_frame & 3) == 0) {
        if (reimu) {
            uint8_t angle = (uint8_t)(stage_frame * 4u);
            Effects_AddCircle(
                (MATH16_VECTOR) {
                    Math16_PolarX(192 * 16, 128 * 16, angle),
                    Math16_PolarY(184 * 16, 128 * 16, angle),
                },
                true);
            angle = (uint8_t)(0x80 - angle);
            Effects_AddCircle(
                (MATH16_VECTOR) {
                    Math16_PolarX(192 * 16, 128 * 16, angle),
                    Math16_PolarY(184 * 16, 128 * 16, angle),
                },
                true);
        } else {
            int16_t x = (m_Bomb.frame - 80) * 4;
            const int16_t y = (161 - m_Bomb.frame) * 3 + 40;
            if (m_Bomb.frame < 120) {
                x = Math16_Wrap(
                    x + Random_RingU16() % ((m_Bomb.frame - 80) * 8)
                    - (m_Bomb.frame - 64) * 4);
            } else {
                x = Math16_Wrap(
                    x + Random_RingU16() % ((161 - m_Bomb.frame) * 8)
                    - (161 - m_Bomb.frame) * 4);
            }
            Effects_AddCircle(
                (MATH16_VECTOR) { Math16_FromPixel(x), Math16_FromPixel(y) },
                true);
        }
        Audio_PlayEffect(AUDIO_EFFECT_BLAST);
    }
    M_DrawStars();
    return palette_changed;
}

RESULT Bomb_Load(
    VFS *const files, const CHARACTER character,
    const PATTERN_BANK *const small_patterns, const ALLOCATOR *const allocator,
    BOMB_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    FAIL_IF(
        character < 0 || character >= CHARACTER_COUNT,
        "Invalid bomb character");
    ASSERT(small_patterns->width == 16 && small_patterns->height == 16);
    ASSERT(small_patterns->count >= 93 && small_patterns->bytes != nullptr);
    const RESULT result = M_Load(files, character, allocator, out);
    if (!IS_OK(result)) {
        Bomb_Free(out, allocator);
        return result;
    }
    out->small_patterns = small_patterns;
    return OK;
}

void Bomb_Free(BOMB_ASSETS *const assets, const ALLOCATOR *const allocator)
{
    Sprites_Free(&assets->picture, allocator);
    memset(assets, 0, sizeof(*assets));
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
    m_Bomb.character = character;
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
        Background_SetMaskColor(m_Bomb.character == CHARACTER_REIMU ? 15 : 2);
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
            Items_SetPull(false);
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
        Effects_SetCircleColor(13);
    }
    m_Bomb.frame++;
    return result;
}
