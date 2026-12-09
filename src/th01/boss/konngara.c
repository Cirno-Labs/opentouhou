#include "th01/assets/loaders/pictures.h"
#include "th01/audio.h"
#include "th01/boss.h"
#include "th01/display/colors.h"
#include "th01/display/sprite.h"
#include "th01/display/text.h"
#include "th01/hud.h"
#include "th01/pellet_pool.h"
#include "th01/player.h"
#include "th01/score.h"
#include "th01/session.h"
#include "th01/shootout_laser_pool.h"
#include "th01/stage_objects.h"
#include "th01/wait.h"

#include "core/base/assert.h"
#include "pc98/zun/math16.h"
#include "pc98/zun/pi.h"
#include "pc98/zun/random.h"
#include "pc98/zun/sprite_sheet.h"

#include <string.h>

typedef struct {
    BOS head;
    BOS face;
    BOS aim;
    GRZ body;
    PI_IMAGE scroll;
    PI_IMAGE upper;
    PI_IMAGE layers[4];
    const uint8_t *diamond;
    const uint8_t *flake;
} KONNGARA_ASSETS;

typedef struct {
    int16_t left[4][5];
    int16_t top[4][5];
    MATH16_VECTOR velocity[4];
    int16_t target_left[4];
    bool target_locked[4];
} KONNGARA_SNAKES;

typedef enum {
    KONNGARA_PHASE_START,
    KONNGARA_PHASE_PATTERNS_1,
    KONNGARA_PHASE_FLASH_1,
    KONNGARA_PHASE_PATTERNS_2,
    KONNGARA_PHASE_FLASH_2,
    KONNGARA_PHASE_PATTERNS_3,
    KONNGARA_PHASE_FLASH_3,
    KONNGARA_PHASE_FINAL,
} KONNGARA_PHASE;

typedef enum {
    KONNGARA_ENTRANCE_SCROLL = 1,
    KONNGARA_ENTRANCE_SCROLL_STEP,
    KONNGARA_ENTRANCE_SCROLL_END,
    KONNGARA_ENTRANCE_SHAKE_DELAY,
    KONNGARA_ENTRANCE_SHAKE,
    KONNGARA_ENTRANCE_SHAKE_STEP,
    KONNGARA_ENTRANCE_PAN,
    KONNGARA_ENTRANCE_PAN_STEP,
    KONNGARA_ENTRANCE_TREMBLE,
    KONNGARA_ENTRANCE_TREMBLE_STEP,
    KONNGARA_ENTRANCE_FLASH_DELAY,
    KONNGARA_ENTRANCE_FLASH,
    KONNGARA_ENTRANCE_FADE_IN,
} KONNGARA_ENTRANCE;

typedef enum {
    KONNGARA_DEFEAT_KUJI = 1,
    KONNGARA_DEFEAT_SHAKE,
    KONNGARA_DEFEAT_SHAKE_STEP,
    KONNGARA_DEFEAT_SCROLL,
    KONNGARA_DEFEAT_SCROLL_STEP,
    KONNGARA_DEFEAT_CLEAR,
} KONNGARA_DEFEAT;

typedef struct {
    BOSS_ENTITY head;
    BOSS_ENTITY face;
    BOSS_ENTITY aim;
    BOSS_HIT hit;
    COLORS boss_palette;
    COLORS stage_palette;
    KONNGARA_SNAKES two_snakes;
    KONNGARA_SNAKES four_snakes;
    MATH16_VECTOR diamond_velocity[2];
    int16_t diamond_left[4];
    int16_t diamond_top[4];
    int16_t diamond_edges_frame;
    MATH16_VECTOR row_velocity;
    int16_t row_left;
    int16_t row_top;
    int16_t row_direction;
    int16_t row_speed;
    int16_t spray_delta;
    int16_t spray_fired;
    int16_t ray_x;
    int16_t ray_y;
    int16_t ray_previous_x;
    int16_t ray_previous_y;
    int16_t slash_left[3];
    int16_t slash_top[3];
    BOSS_STATE status;
    int16_t pattern_state;
    int16_t pattern;
    int16_t pattern_previous;
    int16_t patterns_done;
    int16_t face_direction;
    int16_t face_expression;
    int16_t scroll_line;
    int16_t scroll_speed;
    int16_t scroll_quarter;
    int16_t scroll_frame;
    int16_t animation_frame;
    WAIT wait;
    uint8_t cup_angle;
    uint8_t spray_offset;
    uint8_t spray_angle;
    uint8_t entrance_stage;
    uint8_t defeat_stage;
    bool direction_can_change;
    bool laser_right_to_left;
    bool hp_bar_filled;
    bool entrance_active;
    bool defeating;
    bool finished;
} KONNGARA;

static KONNGARA m_Konngara;

static RESULT M_LoadBody(
    VFS *const files, const ALLOCATOR *const a, GRZ *const out)
{
    READER reader;
    MUST(Vfs_Open(files, "BOSS8.GRZ", VFS_IN_MEMORY, &reader));
    const RESULT result = Pictures_LoadGrz(&reader, a, out);
    Reader_Close(&reader);
    return result;
}

static RESULT M_LoadMasks(
    VFS *const files, const ALLOCATOR *const a, KONNGARA_ASSETS *const out)
{
    uint8_t *shapes;
    size_t size;
    MUST(SpriteSheet_Load(files, "shape8x8.bmp", 8, 8, a, &shapes, &size));
    FAIL_IF(size != 7 * 8, "Invalid shape8x8.bmp size");
    out->diamond = shapes;
    out->flake = shapes + 2 * 8;
    return OK;
}

static RESULT M_ValidateAssets(const KONNGARA_ASSETS *const a)
{
    FAIL_IF(a == nullptr, "Missing Konngara assets");
    const BOS *const banks[] = { &a->head, &a->face, &a->aim };
    const int32_t counts[] = { 3, 6, 3 };
    const int32_t heights[] = { 80, 32, 32 };
    for (int32_t i = 0; i < 3; i++) {
        FAIL_IF(
            banks[i]->pixels == nullptr || banks[i]->coverage == nullptr
                || banks[i]->count != counts[i] || banks[i]->width != 80
                || banks[i]->height != heights[i],
            "Invalid Konngara sprite bank");
    }
    FAIL_IF(a->body.count != 16, "Missing Konngara body images");
    for (int32_t i = 0; i < 16; i++) {
        const GRX *const image = &a->body.images[i];
        FAIL_IF(
            image->stream_count < 1 || image->pixels == nullptr
                || image->coverage == nullptr,
            "Invalid Konngara body image");
    }
    const PI_IMAGE *const images[] = {
        &a->scroll,    &a->upper,     &a->layers[0],
        &a->layers[1], &a->layers[2], &a->layers[3],
    };
    for (int32_t i = 0; i < 6; i++) {
        FAIL_IF(
            images[i]->pixels == nullptr || images[i]->width <= 0
                || images[i]->height <= 0 || !images[i]->has_palette,
            "Invalid Konngara background");
    }
    FAIL_IF(
        a->diamond == nullptr || a->flake == nullptr,
        "Missing Konngara shape masks");
    return OK;
}

static RESULT M_LoadAssets(
    VFS *const files, const ALLOCATOR *const a, void *const data)
{
    KONNGARA_ASSETS *const out = data;
    *out = (KONNGARA_ASSETS) {};
    KONNGARA_ASSETS loaded = {};
    MUST(Boss_LoadBos(files, "BOSS8_1.BOS", a, &loaded.head));
    MUST(Boss_LoadBos(files, "BOSS8_E1.BOS", a, &loaded.face));
    MUST(Boss_LoadBos(files, "BOSS8_E2.BOS", a, &loaded.aim));
    MUST(M_LoadBody(files, a, &loaded.body));
    MUST(Boss_LoadBackground(files, "BOSS7_D1.GRP", a, &loaded.scroll));
    MUST(Boss_LoadBackground(files, "BOSS8_A1.GRP", a, &loaded.upper));
    const char *const names[] = {
        "BOSS8_D1.GRP",
        "BOSS8_D2.GRP",
        "BOSS8_D3.GRP",
        "BOSS8_D4.GRP",
    };
    for (int32_t i = 0; i < 4; i++) {
        MUST(Boss_LoadBackground(files, names[i], a, &loaded.layers[i]));
    }
    MUST(M_LoadMasks(files, a, &loaded));
    MUST(M_ValidateAssets(&loaded));
    *out = loaded;
    return OK;
}

static void M_Init(void)
{
    memset(&m_Konngara, 0, sizeof(m_Konngara));
    m_Konngara.ray_previous_x = 999;
    m_Konngara.ray_previous_y = 999;
}

static void M_Setup(const void *const data, const BOSS_CONTEXT *const ctx)
{
    const KONNGARA_ASSETS *const assets = data;
    Boss_Select(&m_Konngara.status);
    ASSERT(
        !m_Konngara.entrance_active && !m_Konngara.defeating
        && Wait_Idle(&m_Konngara.wait));
    ASSERT(Result_Ignore(M_ValidateAssets(assets)));
    m_Konngara.boss_palette = g_Colors->saved;
    m_Konngara.status.hp = 18;
    m_Konngara.status.phase = KONNGARA_PHASE_START;
    m_Konngara.status.frame = 0;
    m_Konngara.direction_can_change = true;
    m_Konngara.face_expression = 0;
    m_Konngara.face_direction = 2;
    m_Konngara.finished = false;
    Hud_BeginHp(10, 16);
}

static uint16_t M_Random(const KONNGARA_ASSETS *const assets)
{
    return Random_U15();
}

static void M_Pi(
    const KONNGARA_ASSETS *const assets, const PI_IMAGE *const image,
    const bool colorkey)
{
    const VIDEO_IMAGE view = {
        .pixels = image->pixels,
        .width = image->width,
        .height = image->height,
        .stride = image->width,
        .key = colorkey ? 15 : -1,
    };
    Video_Blit(&view, (GFX_RECT) { 0, 0, image->width, image->height }, 0, 0);
    Colors_ImportResource(image->palette);
    if (!colorkey) {
        Colors_Set(&g_Colors->resource);
    }
}

static void M_Grx(const KONNGARA_ASSETS *const assets, const int16_t image)
{
    const GRX *const grx = &assets->body.images[image];
    const VIDEO_IMAGE view = {
        .pixels = grx->pixels,
        .coverage = grx->coverage,
        .width = 640,
        .height = 400,
        .stride = 640,
        .coverage_stride = 640,
        .key = -1,
    };
    Video_Blit(&view, (GFX_RECT) { 0, 0, 640, 400 }, 0, 0);
}

static void M_Head(const KONNGARA_ASSETS *const assets, const int16_t direction)
{
    BossEntity_Put(&m_Konngara.head, 280, 80, direction);
}

static void M_Face(
    const KONNGARA_ASSETS *const assets, const int16_t expression,
    const int16_t direction)
{
    if (expression == 3) {
        BossEntity_Put(&m_Konngara.aim, 280, 128, direction);
    } else if (expression != 0) {
        BossEntity_Put(
            &m_Konngara.face, 280, 128, (expression - 1) * 3 + direction);
    }
}

static void M_Direction(
    const KONNGARA_ASSETS *const assets, const int16_t direction)
{
    if (!m_Konngara.direction_can_change
        || m_Konngara.face_direction == direction) {
        return;
    }
    for (int32_t page = 1; page >= 0; page--) {
        Video_AccessPage(page);
        M_Head(assets, direction);
    }
    if (m_Konngara.face_expression != 0) {
        for (int32_t page = 1; page >= 0; page--) {
            Video_AccessPage(page);
            M_Face(assets, m_Konngara.face_expression, direction);
        }
    }
    m_Konngara.face_direction = direction;
}

static void M_Expression(
    const KONNGARA_ASSETS *const assets, const int16_t expression)
{
    if (m_Konngara.face_expression == expression) {
        return;
    }
    for (int32_t page = 1; page >= 0; page--) {
        Video_AccessPage(page);
        if (expression == 0) {
            M_Head(assets, m_Konngara.face_direction);
        } else {
            M_Face(assets, expression, m_Konngara.face_direction);
        }
    }
    m_Konngara.face_expression = expression;
}

static void M_SlashPut(const KONNGARA_ASSETS *const assets, const int16_t image)
{
    Video_AccessPage(1);
    M_Grx(assets, image);
    Video_AccessPage(0);
    M_Grx(assets, image);
}

static void M_White(const KONNGARA_ASSETS *const assets)
{
    Colors_SetColor(9, 15, 15, 15);
}

static void M_WhiteIn(const KONNGARA_ASSETS *const assets)
{
    COLORS saved = g_Colors->saved;
    int8_t *const col = saved.colors[9];
    if (col[0] > 0) {
        col[0]--;
    }
    if (col[1] > 9) {
        col[1]--;
    }
    if (col[2] > 10) {
        col[2]--;
    }
    Colors_Set(&saved);
}

static void M_BlackOut(const KONNGARA_ASSETS *const assets)
{
    COLORS colors = g_Colors->saved;
    for (int32_t i = 0; i < 16; i++) {
        for (int32_t j = 0; j < 3; j++) {
            if (colors.colors[i][j] > 0) {
                colors.colors[i][j]--;
            }
        }
    }
    Colors_Set(&colors);
}

static void M_BeginEntrance(const void *const data)
{
    const KONNGARA_ASSETS *const assets = data;
    ASSERT(
        !m_Konngara.entrance_active && !m_Konngara.defeating
        && Wait_Idle(&m_Konngara.wait));
    PelletPool_Interlace();
    Text_FillAttributes(0, 0, TEXT_COLUMNS - 1, TEXT_ROWS - 1, TEXT_BLACK);
    M_Pi(assets, &assets->scroll, false);
    m_Konngara.stage_palette = g_Colors->saved;
    StageObjects_Init(nullptr, 19, false, nullptr, nullptr);
    Video_AccessPage(1);
    M_Pi(assets, &assets->upper, false);
    Video_AccessPage(0);
    Audio_LoadSong(MUSIC_ALICE);
    ASSERT(Result_Ignore(BossEntity_Bind(&m_Konngara.head, 0, &assets->head)));
    ASSERT(Result_Ignore(BossEntity_Bind(&m_Konngara.face, 1, &assets->face)));
    ASSERT(Result_Ignore(BossEntity_Bind(&m_Konngara.aim, 2, &assets->aim)));
    Audio_StartSong();
    Colors_SetGray(0);
    Text_Clear(TEXT_TRANSPARENT);
    m_Konngara.scroll_line = 0;
    m_Konngara.scroll_speed = 32;
    m_Konngara.scroll_quarter = 0;
    m_Konngara.scroll_frame = 0;
    m_Konngara.entrance_stage = KONNGARA_ENTRANCE_SCROLL;
    m_Konngara.entrance_active = true;
}

static bool M_ResumeEntrance(
    const void *const data, const BOSS_CONTEXT *const ctx)
{
    const KONNGARA_ASSETS *const assets = data;
    if (!m_Konngara.entrance_active) {
        return true;
    }
    if (!Wait_Ready(&m_Konngara.wait)) {
        return false;
    }
    while (true) {
        switch (m_Konngara.entrance_stage) {
        case KONNGARA_ENTRANCE_SCROLL:
            m_Konngara.entrance_stage = KONNGARA_ENTRANCE_SCROLL_STEP;
            Wait_Scroll(&m_Konngara.wait, m_Konngara.scroll_line);
            return false;
        case KONNGARA_ENTRANCE_SCROLL_STEP:
            m_Konngara.scroll_line += m_Konngara.scroll_speed;
            for (int32_t quarter = 0; quarter < 4; quarter++) {
                if (m_Konngara.scroll_quarter == quarter
                    && m_Konngara.scroll_line > (quarter + 1) * 100) {
                    m_Konngara.scroll_quarter++;
                    m_Konngara.scroll_speed--;
                    if (quarter == 3) {
                        m_Konngara.scroll_quarter = 0;
                        m_Konngara.scroll_line -= 400;
                    }
                }
            }
            if (m_Konngara.scroll_speed <= 0) {
                m_Konngara.entrance_stage = KONNGARA_ENTRANCE_SCROLL_END;
                continue;
            }
            if (m_Konngara.scroll_frame % 8 == 0) {
                Colors_StepTo(&g_Colors->resource, true);
            }
            m_Konngara.scroll_frame++;
            m_Konngara.entrance_stage = KONNGARA_ENTRANCE_SCROLL;
            Wait_Delay(&m_Konngara.wait, 1);
            if (!Wait_Ready(&m_Konngara.wait)) {
                return false;
            }
            continue;
        case KONNGARA_ENTRANCE_SCROLL_END:
            m_Konngara.entrance_stage = KONNGARA_ENTRANCE_SHAKE_DELAY;
            Wait_Scroll(&m_Konngara.wait, 0);
            return false;
        case KONNGARA_ENTRANCE_SHAKE_DELAY:
            m_Konngara.animation_frame = 0;
            m_Konngara.entrance_stage = KONNGARA_ENTRANCE_SHAKE;
            Wait_Delay(&m_Konngara.wait, 40);
            if (!Wait_Ready(&m_Konngara.wait)) {
                return false;
            }
            continue;
        case KONNGARA_ENTRANCE_SHAKE:
            if (m_Konngara.animation_frame >= 32) {
                m_Konngara.scroll_line = 400;
                m_Konngara.entrance_stage = KONNGARA_ENTRANCE_PAN;
                continue;
            }
            m_Konngara.entrance_stage = KONNGARA_ENTRANCE_SHAKE_STEP;
            Wait_Scroll(
                &m_Konngara.wait, 416 - m_Konngara.animation_frame % 2 * 32);
            return false;
        case KONNGARA_ENTRANCE_SHAKE_STEP:
            if (m_Konngara.animation_frame % 8 == 0) {
                Audio_PlayEffect(AUDIO_EFFECT_SHAKE);
            }
            m_Konngara.animation_frame++;
            m_Konngara.entrance_stage = KONNGARA_ENTRANCE_SHAKE;
            Wait_Delay(&m_Konngara.wait, 1);
            if (!Wait_Ready(&m_Konngara.wait)) {
                return false;
            }
            continue;
        case KONNGARA_ENTRANCE_PAN:
            if (m_Konngara.scroll_line < 0) {
                m_Konngara.animation_frame = 0;
                m_Konngara.entrance_stage = KONNGARA_ENTRANCE_TREMBLE;
                continue;
            }
            m_Konngara.entrance_stage = KONNGARA_ENTRANCE_PAN_STEP;
            Wait_Scroll(&m_Konngara.wait, m_Konngara.scroll_line);
            return false;
        case KONNGARA_ENTRANCE_PAN_STEP:
            for (int32_t i = 0; i < 32 * 80; i++) {
                const uint16_t offset =
                    (uint16_t)(m_Konngara.scroll_line * 80 + i) & 0x7fff;
                if (offset < 32000) {
                    memcpy(
                        g_Video->pages[0] + offset * 8,
                        g_Video->pages[1] + offset * 8, 8);
                }
            }
            Video_AccessPage(0);
            m_Konngara.scroll_line -= 32;
            m_Konngara.entrance_stage = KONNGARA_ENTRANCE_PAN;
            Wait_Delay(&m_Konngara.wait, 1);
            if (!Wait_Ready(&m_Konngara.wait)) {
                return false;
            }
            continue;
        case KONNGARA_ENTRANCE_TREMBLE:
            if (m_Konngara.animation_frame >= 32) {
                m_Konngara.entrance_stage = KONNGARA_ENTRANCE_FLASH_DELAY;
                continue;
            }
            m_Konngara.entrance_stage = KONNGARA_ENTRANCE_TREMBLE_STEP;
            Wait_Scroll(
                &m_Konngara.wait, 416 - m_Konngara.animation_frame % 2 * 16);
            return false;
        case KONNGARA_ENTRANCE_TREMBLE_STEP:
            m_Konngara.animation_frame++;
            m_Konngara.entrance_stage = KONNGARA_ENTRANCE_TREMBLE;
            Wait_Delay(&m_Konngara.wait, 1);
            if (!Wait_Ready(&m_Konngara.wait)) {
                return false;
            }
            continue;
        case KONNGARA_ENTRANCE_FLASH_DELAY:
            m_Konngara.entrance_stage = KONNGARA_ENTRANCE_FLASH;
            Wait_Delay(&m_Konngara.wait, 30);
            if (!Wait_Ready(&m_Konngara.wait)) {
                return false;
            }
            continue;
        case KONNGARA_ENTRANCE_FLASH:
            M_White(assets);
            for (int32_t i = 0; i < 4; i++) {
                M_Pi(assets, &assets->layers[i], true);
            }
            m_Konngara.animation_frame = 0;
            m_Konngara.entrance_stage = KONNGARA_ENTRANCE_FADE_IN;
            continue;
        case KONNGARA_ENTRANCE_FADE_IN:
            if (m_Konngara.animation_frame >= 16) {
                Video_CopyRect(
                    g_Video->drawing_page, (GFX_RECT) { 0, 0, 640, 400 },
                    1 - g_Video->drawing_page, 0, 0);
                m_Konngara.entrance_active = false;
                Colors_SetStage(&m_Konngara.stage_palette);
                return true;
            }
            M_WhiteIn(assets);
            m_Konngara.animation_frame++;
            Wait_Delay(&m_Konngara.wait, 10);
            if (!Wait_Ready(&m_Konngara.wait)) {
                return false;
            }
            continue;
        default:
            ASSERT(false);
            return false;
        }
    }
}

static void M_Single(
    const KONNGARA_ASSETS *const assets, const int16_t x, const int16_t y,
    const uint8_t angle, const int16_t speed)
{
    PelletPool_AddSingle(
        g_Session->settings.difficulty, x, y, angle, speed, PELLET_REGULAR, 0,
        0, 0);
}

static void M_Rain(
    const KONNGARA_ASSETS *const assets, const int16_t x, const int16_t y,
    const uint8_t angle, const int16_t speed)
{
    PelletPool_AddSingle(
        g_Session->settings.difficulty, x, y, angle, speed, PELLET_GRAVITY, 1,
        0, 0);
}

static void M_Group(
    const KONNGARA_ASSETS *const assets, const int16_t x, const int16_t y,
    const int16_t group, const int16_t speed)
{
    PelletPool_AddGroup(g_Session->settings.difficulty, x, y, group, speed);
}

static uint8_t M_Angle(const int32_t y, const int32_t x)
{
    return Math16_Angle(Math16_Wrap(y), Math16_Wrap(x));
}

static void M_Diamond(
    const KONNGARA_ASSETS *const assets, const int16_t left, const int16_t top,
    const uint8_t color)
{
    if (left < 0 || left >= 640 || top < 0 || top >= 400) {
        return;
    }
    for (int32_t y = 0; y < 8; y++) {
        for (int32_t x = 0; x < 8; x++) {
            const int32_t offset = (top + y) * 640 + left + x;
            if (offset < VIDEO_PAGE_SIZE
                && (assets->diamond[y] & (0x80u >> x)) != 0) {
                g_Video->pages[g_Video->drawing_page][offset] = color;
            }
        }
    }
}

static void M_Erase(
    const KONNGARA_ASSETS *const assets, const int16_t left, const int16_t top)
{
    Sprite_Restore16(left, top, 16, 8);
}

static void M_Cross(const KONNGARA_ASSETS *const assets)
{
    if (m_Konngara.status.frame == 10) {
        M_Expression(assets, 0);
    }
    if (m_Konngara.status.frame < 100) {
        return;
    }
    if (m_Konngara.status.frame == 100) {
        m_Konngara.pattern_state = Boss_PickByDifficulty(
            PELLET_GROUP_TWO_NARROW_AIMED, PELLET_GROUP_THREE_NARROW_AIMED,
            PELLET_GROUP_FIVE_WIDE_AIMED, PELLET_GROUP_FIVE_NARROW_AIMED);
        m_Konngara.diamond_velocity[0] = Math16_Aim(
            (MATH16_VECTOR) { 316, 236 }, (MATH16_VECTOR) { 0, 384 }, 7, 0);
        m_Konngara.diamond_velocity[1] = Math16_Aim(
            (MATH16_VECTOR) { 316, 236 }, (MATH16_VECTOR) { 0, 64 }, 7, 0);
        for (int32_t i = 0; i < 4; i++) {
            m_Konngara.diamond_left[i] = 316;
            m_Konngara.diamond_top[i] = 236;
        }
        M_Group(assets, 312, 188, m_Konngara.pattern_state, 48);
        m_Konngara.pattern_state = Boss_PickByDifficulty(18, 16, 14, 12);
        Audio_PlayEffect(AUDIO_EFFECT_SPAWN);
    } else if (m_Konngara.diamond_left[0] > 0) {
        for (int32_t i = 0; i < 4; i++) {
            M_Erase(
                assets, m_Konngara.diamond_left[i], m_Konngara.diamond_top[i]);
        }
        for (int32_t i = 0; i < 4; i++) {
            m_Konngara.diamond_left[i] = Math16_Wrap(
                m_Konngara.diamond_left[i]
                + (i % 2 == 0 ? 1 : -1) * m_Konngara.diamond_velocity[i / 2].x);
            m_Konngara.diamond_top[i] = Math16_Wrap(
                m_Konngara.diamond_top[i]
                + m_Konngara.diamond_velocity[i / 2].y);
        }
        if (m_Konngara.diamond_left[0] <= 0) {
            m_Konngara.diamond_left[0] = 0;
            m_Konngara.diamond_left[2] = 0;
            m_Konngara.diamond_left[1] = 632;
            m_Konngara.diamond_left[3] = 632;
        } else {
            for (int32_t i = 0; i < 4; i++) {
                M_Diamond(
                    assets, m_Konngara.diamond_left[i],
                    m_Konngara.diamond_top[i], 9);
            }
        }
        return;
    } else if (m_Konngara.diamond_top[0] > 64) {
        for (int32_t i = 0; i < 4; i++) {
            M_Erase(
                assets, m_Konngara.diamond_left[i], m_Konngara.diamond_top[i]);
        }
        m_Konngara.diamond_top[0] = Math16_Wrap(m_Konngara.diamond_top[0] - 3);
        m_Konngara.diamond_top[1] = Math16_Wrap(m_Konngara.diamond_top[1] - 3);
        m_Konngara.diamond_left[2] =
            Math16_Wrap(m_Konngara.diamond_left[2] + 6);
        m_Konngara.diamond_left[3] =
            Math16_Wrap(m_Konngara.diamond_left[3] - 6);
        if (m_Konngara.diamond_top[0] <= 64) {
            m_Konngara.diamond_top[0] = 64;
        } else {
            for (int32_t i = 0; i < 4; i++) {
                M_Diamond(
                    assets, m_Konngara.diamond_left[i],
                    m_Konngara.diamond_top[i], 9);
            }
        }
        return;
    } else if (m_Konngara.diamond_edges_frame < 200) {
        m_Konngara.diamond_edges_frame++;
        if (m_Konngara.diamond_edges_frame % m_Konngara.pattern_state == 0) {
            int16_t from_y = 64 + M_Random(assets) % 200;
            int16_t to_x = 240 + M_Random(assets) % 400;
            M_Single(assets, 0, from_y, M_Angle(400 - from_y, to_x), 40);
            from_y = 64 + M_Random(assets) % 200;
            to_x = M_Random(assets) % 400;
            M_Single(
                assets, 632, from_y, M_Angle(400 - from_y, to_x - 632), 40);
            for (int32_t i = 0; i < 2; i++) {
                const int16_t from_x = M_Random(assets) % 640;
                to_x = M_Random(assets) % 640;
                M_Single(assets, from_x, 64, M_Angle(336, to_x - from_x), 40);
            }
            const int16_t from_x = M_Random(assets) % 640;
            M_Group(assets, from_x, 64, PELLET_GROUP_SINGLE_AIMED, 40);
        }
        return;
    } else {
        m_Konngara.status.frame = 0;
    }
    m_Konngara.diamond_edges_frame = 0;
}

static void M_CupFire(const KONNGARA_ASSETS *const assets, const uint8_t angle)
{
    M_Single(assets, 328, 188, angle, m_Konngara.pattern_state);
    M_Single(assets, 296, 188, angle, m_Konngara.pattern_state);
}

static void M_Cup(const KONNGARA_ASSETS *const assets)
{
    if (m_Konngara.status.frame == 10) {
        M_Expression(assets, 1);
    }
    if (m_Konngara.status.frame < 100) {
        return;
    }
    if (m_Konngara.status.frame == 100) {
        m_Konngara.cup_angle = 64;
        m_Konngara.pattern_state = Boss_PickByDifficulty(80, 80, 96, 112);
    }
    if (m_Konngara.status.frame < 140 && m_Konngara.status.frame % 8 == 0) {
        M_CupFire(assets, 64);
        return;
    }
    if (m_Konngara.status.frame < 220 && m_Konngara.status.frame % 8 == 0) {
        m_Konngara.cup_angle += 5;
        M_CupFire(assets, m_Konngara.cup_angle);
        M_CupFire(assets, 128 - m_Konngara.cup_angle);
        return;
    }
    if (m_Konngara.status.frame < 300 && m_Konngara.status.frame % 8 == 0) {
        m_Konngara.cup_angle -= 12;
        M_CupFire(assets, m_Konngara.cup_angle);
        M_CupFire(assets, 128 - m_Konngara.cup_angle);
    }
    if (m_Konngara.status.frame >= 300) {
        m_Konngara.status.frame = 0;
    }
}

static void M_SnakeAim(
    KONNGARA_SNAKES *const s, const KONNGARA_ASSETS *const assets,
    const int32_t i, const int16_t target, const int16_t speed)
{
    uint8_t angle = M_Angle(384 - s->top[i][0], target + 12 - s->left[i][0]);
    angle += M_Random(assets) % 2 == 0 ? 40 : -40;
    s->velocity[i] = Math16_Vector(speed, angle);
}

static void M_SnakeSpawn(
    KONNGARA_SNAKES *const s, const KONNGARA_ASSETS *const assets,
    const int32_t i, const int16_t x, const int16_t y)
{
    for (int32_t j = 0; j < 5; j++) {
        s->left[i][j] = x;
        s->top[i][j] = y;
    }
    M_SnakeAim(s, assets, i, g_Player->left, 6);
}

static void M_SnakesUpdate(
    KONNGARA_SNAKES *const s, const KONNGARA_ASSETS *const assets,
    const int32_t count)
{
    for (int32_t i = 0; i < count; i++) {
        if (s->left[i][0] == 999) {
            continue;
        }
        M_Erase(assets, s->left[i][4], s->top[i][4]);
        for (int32_t j = 3; j >= 1; j--) {
            M_Diamond(assets, s->left[i][j], s->top[i][j], 9);
        }
        M_Diamond(assets, s->left[i][0], s->top[i][0], 7);
        if (!s->target_locked[i]) {
            s->target_left[i] = g_Player->left;
        }
        M_SnakeAim(s, assets, i, s->target_left[i], 7);
        if (s->top[i][0] > 300) {
            s->target_locked[i] = true;
        }
        for (int32_t j = 4; j >= 1; j--) {
            s->left[i][j] = s->left[i][j - 1];
            s->top[i][j] = s->top[i][j - 1];
        }
        s->left[i][0] = Math16_Wrap(s->left[i][0] + s->velocity[i].x);
        s->top[i][0] = Math16_Wrap(s->top[i][0] + s->velocity[i].y);
        const PLAYER *const player = g_Player;
        if (s->left[i][0] > player->left && s->left[i][0] < player->left + 24
            && s->top[i][0] > 368 + (player->sliding ? 10 : 0)
            && s->top[i][0] < 392 && !player->invincible) {
            Player_Hit();
        }
    }
}

static void M_Snakes(const KONNGARA_ASSETS *const assets, const bool four)
{
    KONNGARA_SNAKES *const s =
        four ? &m_Konngara.four_snakes : &m_Konngara.two_snakes;
    const int32_t count = four ? 4 : 2;
    if (m_Konngara.status.frame == 10) {
        M_Expression(assets, 2);
    }
    if (m_Konngara.status.frame < 100) {
        return;
    }
    if (m_Konngara.status.frame == 100) {
        for (int32_t i = 0; i < count; i++) {
            s->target_locked[i] = false;
        }
        M_SnakeSpawn(s, assets, 0, 312, 188);
        for (int32_t i = 1; i < count; i++) {
            s->left[i][0] = 999;
        }
        if (four) {
            m_Konngara.pattern_state = Boss_PickByDifficulty(18, 16, 14, 12);
        }
        Audio_PlayEffect(AUDIO_EFFECT_SPAWN);
        return;
    }
    if (m_Konngara.status.frame < (four ? 400 : 500)) {
        M_SnakesUpdate(s, assets, count);
        if (m_Konngara.status.frame == 150) {
            M_SnakeSpawn(s, assets, 1, 312, 188);
            Audio_PlayEffect(AUDIO_EFFECT_SPAWN);
        }
        if (four
            && (m_Konngara.status.frame == 200
                || m_Konngara.status.frame == 250)) {
            M_SnakeSpawn(
                s, assets, m_Konngara.status.frame == 200 ? 2 : 3, 290, 200);
            Audio_PlayEffect(AUDIO_EFFECT_SPAWN);
        }
        if (!four
            && m_Konngara.status.frame
                > 240 - g_Session->settings.difficulty * 40
            && m_Konngara.status.frame % 40 == 0) {
            uint8_t angle = M_Random(assets) % 12;
            const int16_t x = m_Konngara.status.frame % 120 == 0 //
                ? 410
                : m_Konngara.status.frame % 120 == 40 //
                    ? 316
                    : 312;
            const int16_t y = m_Konngara.status.frame % 120 == 0 //
                ? 70
                : m_Konngara.status.frame % 120 == 40 //
                    ? 140
                    : 188;
            for (int32_t i = 0; i < 10; i++) {
                const int32_t bonus = i % 4 == 1 ? 16 : i % 4 == 3 ? 32 : 0;
                const int16_t speed = 40 + bonus;
                M_Single(assets, x, y, 128 - angle, speed);
                M_Single(assets, x, y, angle, speed);
                angle += 12;
            }
            Audio_PlayEffect(AUDIO_EFFECT_PELLET);
        }
    } else {
        for (int32_t i = 0; i < count; i++) {
            for (int32_t j = 0; j < 5; j++) {
                M_Erase(assets, s->left[i][j], s->top[i][j]);
            }
        }
        m_Konngara.status.frame = 0;
    }
}

static void M_Rows(const KONNGARA_ASSETS *const assets)
{
    if (m_Konngara.status.frame == 10) {
        M_Expression(assets, 0);
    }
    if (m_Konngara.status.frame < 100) {
        return;
    }
    if (m_Konngara.status.frame == 100) {
        m_Konngara.row_velocity = Math16_Aim(
            (MATH16_VECTOR) { 290, 200 }, (MATH16_VECTOR) { 64, 64 }, 16, 0);
        m_Konngara.row_left = 290;
        m_Konngara.row_top = 200;
        m_Konngara.row_speed = 48;
        m_Konngara.row_direction = 99;
        Audio_PlayEffect(AUDIO_EFFECT_SPAWN);
        m_Konngara.pattern_state = Boss_PickByDifficulty(12, 10, 8, 6);
        return;
    }
    if (m_Konngara.row_direction == 99) {
        M_Erase(assets, m_Konngara.row_left, m_Konngara.row_top);
        m_Konngara.row_left =
            Math16_Wrap(m_Konngara.row_left + m_Konngara.row_velocity.x);
        m_Konngara.row_top =
            Math16_Wrap(m_Konngara.row_top + m_Konngara.row_velocity.y);
        if (m_Konngara.row_top <= 64) {
            m_Konngara.row_left = 64;
            m_Konngara.row_top = 64;
            m_Konngara.row_direction = 0;
            return;
        }
        M_Diamond(assets, m_Konngara.row_left, m_Konngara.row_top, 9);
    } else if (m_Konngara.row_direction < 99) {
        M_Erase(assets, m_Konngara.row_left, m_Konngara.row_top);
        const int32_t step = m_Konngara.row_direction == 0 //
            ? 8
            : m_Konngara.row_direction == 1 //
                ? -8
                : 0;
        m_Konngara.row_left = Math16_Wrap(m_Konngara.row_left + step);
        if (m_Konngara.row_direction >= 2) {
            m_Konngara.row_top = Math16_Wrap(m_Konngara.row_top + 8);
            m_Konngara.row_direction++;
            if (m_Konngara.row_direction >= 10) {
                m_Konngara.row_direction = m_Konngara.row_left > 320 ? 1 : 0;
            }
        }
        if (m_Konngara.row_left > 576) {
            m_Konngara.row_direction = 2;
            m_Konngara.row_left = 576;
        } else if (m_Konngara.row_left < 64) {
            m_Konngara.row_direction = 2;
            m_Konngara.row_left = 64;
        }
        if (m_Konngara.row_top >= 256) {
            m_Konngara.status.frame = 0;
            return;
        }
        if (m_Konngara.row_direction < 2
            && m_Konngara.status.frame % m_Konngara.pattern_state == 0) {
            M_Group(
                assets, m_Konngara.row_left, m_Konngara.row_top,
                PELLET_GROUP_SINGLE_AIMED, m_Konngara.row_speed);
            m_Konngara.row_speed = Math16_Wrap(m_Konngara.row_speed + 2);
        }
        M_Diamond(assets, m_Konngara.row_left, m_Konngara.row_top, 6);
    }
}

static void M_Spray(const KONNGARA_ASSETS *const assets)
{
    if (m_Konngara.status.frame == 10) {
        M_Expression(assets, 1);
    }
    if (m_Konngara.status.frame < 100) {
        return;
    }
    if (m_Konngara.status.frame == 100) {
        m_Konngara.spray_offset = 32;
        m_Konngara.spray_delta = -8;
        m_Konngara.spray_fired = 0;
        m_Konngara.pattern_state = Boss_PickByDifficulty(5, 4, 3, 2);
    }
    if (m_Konngara.status.frame % m_Konngara.pattern_state == 0) {
        m_Konngara.spray_angle =
            M_Angle(368 - 184, g_Player->left - 278) + m_Konngara.spray_offset;
        m_Konngara.spray_offset += m_Konngara.spray_delta;
        m_Konngara.spray_fired++;
        if (m_Konngara.spray_fired > 8) {
            m_Konngara.spray_delta *= -1;
            m_Konngara.spray_fired = 0;
        }
        M_Single(assets, 312, 188, m_Konngara.spray_angle, 48);
    }
    if (m_Konngara.status.frame >= 700) {
        m_Konngara.status.frame = 0;
    }
}

static void M_Ray(
    const KONNGARA_ASSETS *const assets, const int16_t dx, const int16_t dy)
{
    if (m_Konngara.ray_previous_x >= 0 && m_Konngara.ray_previous_x < 640
        && m_Konngara.ray_previous_y >= 0 && m_Konngara.ray_previous_y < 400) {
        Video_LineErase(
            410, 70, m_Konngara.ray_previous_x, m_Konngara.ray_previous_y);
    }
    if (m_Konngara.ray_x >= 0 && m_Konngara.ray_x < 640 && m_Konngara.ray_y >= 0
        && m_Konngara.ray_y < 400) {
        Video_Line(410, 70, m_Konngara.ray_x, m_Konngara.ray_y, 6);
    }
    m_Konngara.ray_previous_x = m_Konngara.ray_x;
    m_Konngara.ray_previous_y = m_Konngara.ray_y;
    m_Konngara.ray_x = Math16_Wrap(m_Konngara.ray_x + dx);
    m_Konngara.ray_y = Math16_Wrap(m_Konngara.ray_y + dy);
}

static void M_Edges(const KONNGARA_ASSETS *const assets)
{
    if (m_Konngara.status.frame == 10) {
        M_Expression(assets, 3);
    }
    if (m_Konngara.status.frame < 100) {
        return;
    }
    if (m_Konngara.status.frame == 100) {
        m_Konngara.ray_x = 0;
        m_Konngara.ray_y = 264;
        m_Konngara.pattern_state = Boss_PickByDifficulty(5, 3, 2, 2);
    }
    if (m_Konngara.status.frame < 125) {
        M_Ray(assets, 0, -8);
    } else if (m_Konngara.status.frame <= 125) {
        m_Konngara.ray_x = 0;
        m_Konngara.ray_y = 64;
        M_Ray(assets, 8, 0);
    } else if (m_Konngara.status.frame < 205) {
        M_Ray(assets, 8, 0);
    } else if (m_Konngara.status.frame == 205) {
        m_Konngara.ray_x = 639;
        m_Konngara.ray_y = 64;
        M_Ray(assets, 0, 8);
    } else if (m_Konngara.status.frame < 230) {
        M_Ray(assets, 0, 8);
    } else if (m_Konngara.status.frame == 230) {
        m_Konngara.ray_x = 639;
        m_Konngara.ray_y = 264;
        M_Ray(assets, 0, -8);
    } else if (m_Konngara.status.frame < 255) {
        M_Ray(assets, 0, -8);
    } else if (m_Konngara.status.frame == 255) {
        m_Konngara.ray_x = 639;
        m_Konngara.ray_y = 64;
        M_Ray(assets, -8, 0);
    } else if (m_Konngara.status.frame < 335) {
        M_Ray(assets, -8, 0);
    } else if (m_Konngara.status.frame == 335) {
        m_Konngara.ray_x = 0;
        m_Konngara.ray_y = 64;
        M_Ray(assets, 0, 8);
    } else if (m_Konngara.status.frame < 360) {
        M_Ray(assets, 0, 8);
    } else if (m_Konngara.status.frame == 360) {
        m_Konngara.ray_y = Math16_Wrap(m_Konngara.ray_y - 8);
        Video_LineErase(410, 70, m_Konngara.ray_x, m_Konngara.ray_y);
        m_Konngara.status.frame = 0;
    }
    if (m_Konngara.status.frame % 10 == 0) {
        Audio_PlayEffect(AUDIO_EFFECT_LASER);
    }
    if (m_Konngara.status.frame % m_Konngara.pattern_state == 0) {
        M_Rain(
            assets, m_Konngara.ray_x, m_Konngara.ray_y, M_Random(assets) & 127,
            32);
        M_Rain(
            assets, m_Konngara.ray_x, m_Konngara.ray_y, M_Random(assets) & 127,
            32);
    }
}

static void M_SlashAnimate(const KONNGARA_ASSETS *const assets)
{
    const int16_t frames[] = { 50, 60, 100, 120, 140, 160, 170 };
    for (int32_t i = 0; i < 7; i++) {
        if (m_Konngara.status.frame < frames[i]) {
            return;
        }
        if (m_Konngara.status.frame == frames[i]) {
            M_SlashPut(assets, i);
            if (i == 0) {
                Audio_PlayEffect(AUDIO_EFFECT_TELEGRAPH);
            }
        }
    }
    if (m_Konngara.status.frame > 200) {
        m_Konngara.status.frame = 0;
        m_Konngara.direction_can_change = true;
    }
}

static void M_SlashFire(
    const KONNGARA_ASSETS *const assets, const int32_t pattern)
{
    const int16_t x = m_Konngara.slash_left[pattern];
    const int16_t y = m_Konngara.slash_top[pattern];
    if (pattern == 0) {
        M_Rain(assets, x, y, M_Random(assets) % 127, 0);
        M_Rain(assets, x, y, M_Random(assets) % 127, 0);
    } else if (pattern == 1) {
        M_Single(assets, x, y, 32, m_Konngara.pattern_state);
        M_Single(assets, x, y, 96, m_Konngara.pattern_state);
    } else {
        M_Group(
            assets, x, y, PELLET_GROUP_SINGLE_AIMED, m_Konngara.pattern_state);
    }
}

static void M_Slash(const KONNGARA_ASSETS *const assets, const int32_t pattern)
{
    if (m_Konngara.status.frame == 10) {
        M_Direction(assets, 2);
        M_Expression(assets, pattern == 0 ? 1 : 3);
        m_Konngara.direction_can_change = false;
        m_Konngara.slash_left[pattern] = 410;
        m_Konngara.slash_top[pattern] = 70;
        m_Konngara.pattern_state = pattern == 0 //
            ? Boss_PickByDifficulty(5, 3, 2, 1)
            : pattern == 1 //
                ? Boss_PickByDifficulty(32, 48, 64, 72)
                : Boss_PickByDifficulty(64, 80, 88, 96);
    }
    M_SlashAnimate(assets);
    if (m_Konngara.status.frame < 100) {
        return;
    }
    const int16_t interval = pattern == 0 ? m_Konngara.pattern_state : 3;
    if (m_Konngara.status.frame < 140
        && m_Konngara.status.frame % interval == 0) {
        M_SlashFire(assets, pattern);
        m_Konngara.slash_left[pattern] =
            Math16_Wrap(m_Konngara.slash_left[pattern] + 22 / (40 / interval));
        m_Konngara.slash_top[pattern] =
            Math16_Wrap(m_Konngara.slash_top[pattern] + 162 / (40 / interval));
    }
    if (m_Konngara.status.frame == 140) {
        m_Konngara.slash_left[pattern] = 432;
        m_Konngara.slash_top[pattern] = 232;
        if (pattern == 0) {
            m_Konngara.pattern_state = Boss_PickByDifficulty(3, 2, 2, 2);
        }
    }
    if (m_Konngara.status.frame < 140) {
        return;
    }
    if (m_Konngara.status.frame < 150) {
        M_SlashFire(assets, pattern);
        m_Konngara.slash_left[pattern] =
            Math16_Wrap(m_Konngara.slash_left[pattern] - (-234 / -10));
        m_Konngara.slash_top[pattern] =
            Math16_Wrap(m_Konngara.slash_top[pattern] - (-34 / -10));
    }
    if (m_Konngara.status.frame == 150) {
        m_Konngara.slash_left[pattern] = 198;
        m_Konngara.slash_top[pattern] = 198;
        if (pattern == 0) {
            m_Konngara.pattern_state = Boss_PickByDifficulty(3, 2, 1, 1);
        }
    }
    if (m_Konngara.status.frame < 150) {
        return;
    }
    const int16_t last_interval = pattern == 0 ? m_Konngara.pattern_state : 2;
    if (m_Konngara.status.frame < 170
        && m_Konngara.status.frame % last_interval == 0) {
        M_SlashFire(assets, pattern);
        m_Konngara.slash_left[pattern] = Math16_Wrap(
            m_Konngara.slash_left[pattern] - (-212 / (20 / last_interval)));
        m_Konngara.slash_top[pattern] = Math16_Wrap(
            m_Konngara.slash_top[pattern] - (128 / (20 / last_interval)));
    }
}

static void M_Lasers(const KONNGARA_ASSETS *const assets)
{
    if (m_Konngara.status.frame == 10) {
        M_Expression(assets, 3);
    }
    if (m_Konngara.status.frame < 100) {
        return;
    }
    if (m_Konngara.status.frame == 100) {
        m_Konngara.laser_right_to_left = M_Random(assets) % 2 != 0;
        m_Konngara.pattern_state = Boss_PickByDifficulty(128, 96, 80, 64);
    }
    if (m_Konngara.status.frame % 10 == 0) {
        const int16_t distance = Math16_Wrap(
            (m_Konngara.status.frame - 100) / 10 * m_Konngara.pattern_state);
        const int16_t target = Math16_Wrap(
            m_Konngara.laser_right_to_left ? 640 - distance : distance);
        ShootoutLaserPool_Spawn(
            (m_Konngara.status.frame / 10) % 10, 410, 70, target, 400, 68, 7,
            30, 5);
        Audio_PlayEffect(AUDIO_EFFECT_LASER);
        if ((!m_Konngara.laser_right_to_left && target >= 640)
            || (m_Konngara.laser_right_to_left && target <= 0)) {
            m_Konngara.status.frame = 0;
        }
        M_Group(assets, 410, 70, PELLET_GROUP_THREE_WIDE_AIMED, 72);
    }
}

static void M_Sleeve(const KONNGARA_ASSETS *const assets)
{
    if (m_Konngara.status.frame == 10) {
        M_Expression(assets, 3);
    }
    if (m_Konngara.status.frame < 100) {
        return;
    }
    if (m_Konngara.status.frame % 20 == 0
        || m_Konngara.status.frame % 20 == 10) {
        uint8_t angle = 0;
        for (int32_t i = 0; i < 10; i++, angle -= 12) {
            if (m_Konngara.status.frame % 20 == 0) {
                M_Rain(assets, 290, 200, angle, 32);
            } else {
                PelletPool_AddSingle(
                    g_Session->settings.difficulty, 290, 200, angle, 32,
                    PELLET_FALL_STRAIGHT_FROM_TOP_THEN_REGULAR, 48, 0, 0);
            }
        }
        Audio_PlayEffect(AUDIO_EFFECT_PELLET);
    }
    if (m_Konngara.status.frame >= 300) {
        m_Konngara.status.frame = 0;
    }
}

static void M_BeginDeath(const KONNGARA_ASSETS *const assets)
{
    Text_Clear(TEXT_TRANSPARENT);
    Video_Clear();
    Audio_StopSong();
    m_Konngara.defeating = true;
    m_Konngara.defeat_stage = KONNGARA_DEFEAT_KUJI;
    m_Konngara.animation_frame = 7;
}

static BOSS_RESULT M_Death(const KONNGARA_ASSETS *const assets)
{
    if (!Wait_Ready(&m_Konngara.wait)) {
        return BOSS_WAIT;
    }
    while (true) {
        switch (m_Konngara.defeat_stage) {
        case KONNGARA_DEFEAT_KUJI:
            if (m_Konngara.animation_frame > 15) {
                m_Konngara.status.frame = 0;
                m_Konngara.defeat_stage = KONNGARA_DEFEAT_SHAKE;
                continue;
            }
            if (m_Konngara.animation_frame != 7) {
                Video_Clear();
            }
            const int16_t flash = m_Konngara.animation_frame % 2 == 0 ? 15 : 0;
            Colors_SetColor(0, flash, flash, flash);
            M_Grx(assets, m_Konngara.animation_frame);
            m_Konngara.animation_frame++;
            Wait_Delay(&m_Konngara.wait, 10);
            if (!Wait_Ready(&m_Konngara.wait)) {
                return BOSS_WAIT;
            }
            continue;
        case KONNGARA_DEFEAT_SHAKE:
            m_Konngara.status.frame = Math16_Wrap(m_Konngara.status.frame + 1);
            if (m_Konngara.status.frame % 4 == 0) {
                M_BlackOut(assets);
                Audio_PlayEffect(AUDIO_EFFECT_PELLET);
            }
            m_Konngara.defeat_stage = KONNGARA_DEFEAT_SHAKE_STEP;
            Wait_Scroll(
                &m_Konngara.wait, 408 + m_Konngara.status.frame % 2 * 16);
            return BOSS_WAIT;
        case KONNGARA_DEFEAT_SHAKE_STEP:
            if (m_Konngara.status.frame > 64) {
                Text_FillAttributes(
                    0, 0, TEXT_COLUMNS - 1, TEXT_ROWS - 1, TEXT_BLACK);
                M_Pi(assets, &assets->scroll, false);
                Colors_SetGray(0);
                Text_Clear(TEXT_TRANSPARENT);
                m_Konngara.scroll_line = 0;
                m_Konngara.scroll_frame = 0;
                m_Konngara.defeat_stage = KONNGARA_DEFEAT_SCROLL;
                continue;
            }
            m_Konngara.defeat_stage = KONNGARA_DEFEAT_SHAKE;
            Wait_Delay(&m_Konngara.wait, 1);
            if (!Wait_Ready(&m_Konngara.wait)) {
                return BOSS_WAIT;
            }
            continue;
        case KONNGARA_DEFEAT_SCROLL:
            m_Konngara.defeat_stage = KONNGARA_DEFEAT_SCROLL_STEP;
            Wait_Scroll(&m_Konngara.wait, m_Konngara.scroll_line);
            return BOSS_WAIT;
        case KONNGARA_DEFEAT_SCROLL_STEP:
            m_Konngara.scroll_line += 32;
            if (m_Konngara.scroll_line > 400) {
                m_Konngara.scroll_line -= 400;
            }
            if (m_Konngara.scroll_frame < 150) {
                if (m_Konngara.scroll_frame % 8 == 0) {
                    Colors_StepTo(&g_Colors->resource, true);
                    Audio_PlayEffect(AUDIO_EFFECT_PELLET);
                }
            } else if (m_Konngara.scroll_frame % 8 == 0) {
                if (m_Konngara.scroll_frame == 192) {
                    Audio_FadeSong(1);
                }
                M_BlackOut(assets);
                if (g_Colors->saved.colors[7][0] == 0) {
                    m_Konngara.defeat_stage = KONNGARA_DEFEAT_CLEAR;
                    Wait_Scroll(&m_Konngara.wait, 0);
                    return BOSS_WAIT;
                }
                if (m_Konngara.scroll_frame < 220) {
                    Audio_PlayEffect(AUDIO_EFFECT_PELLET);
                }
            }
            m_Konngara.scroll_frame++;
            m_Konngara.defeat_stage = KONNGARA_DEFEAT_SCROLL;
            Wait_Delay(&m_Konngara.wait, 1);
            if (!Wait_Ready(&m_Konngara.wait)) {
                return BOSS_WAIT;
            }
            continue;
        case KONNGARA_DEFEAT_CLEAR:
            for (int32_t i = 0; i < 5; i++) {
                Score_AddPoints(10000);
            }
            m_Konngara.finished = true;
            m_Konngara.defeating = false;
            return BOSS_GAME_CLEARED;
        default:
            ASSERT(false);
            return BOSS_WAIT;
        }
    }
}

static void M_Hit(void)
{
    const uint8_t colors[] = { 3, 4, 5 };
    const ORB *const orb = g_Orb;
    const bool collision = orb->left >= 288 && orb->left <= 352
        && orb->top >= 120 && orb->top <= 160;
    BossHit_Update(
        &m_Konngara.hit, &m_Konngara.status.hp, &m_Konngara.boss_palette,
        colors, 3, 10000, collision, (BOSS_SHOT_HITBOX) { 288, 120, 96, 40 });
}

static void M_Next(const KONNGARA_ASSETS *const assets, const int8_t phase)
{
    m_Konngara.status.phase = phase;
    m_Konngara.status.frame = 0;
    m_Konngara.hit.frame = 0;
    m_Konngara.pattern = 99;
    m_Konngara.patterns_done = 0;
    if ((phase & 1) != 0) {
        M_Expression(assets, 0);
    }
}

static void M_Pattern(
    const KONNGARA_ASSETS *const assets, const int16_t pattern)
{
    switch (pattern) {
    case 0:
        M_Cross(assets);
        break;
    case 1:
        M_Cup(assets);
        break;
    case 2:
        M_Snakes(assets, false);
        break;
    case 3:
        M_Rows(assets);
        break;
    case 4:
        M_Spray(assets);
        break;
    case 5:
        M_Snakes(assets, true);
        break;
    case 6:
        M_Edges(assets);
        break;
    case 7:
        M_Slash(assets, 0);
        break;
    case 8:
        M_Lasers(assets);
        break;
    case 9:
        M_Slash(assets, 1);
        break;
    case 10:
        M_Sleeve(assets);
        break;
    case 11:
        M_Slash(assets, 2);
        break;
    default:
        break;
    }
}

static BOSS_RESULT M_Update(
    const void *const data, const BOSS_CONTEXT *const ctx)
{
    const KONNGARA_ASSETS *const assets = data;
    if (m_Konngara.finished) {
        return BOSS_RUNNING;
    }
    if (m_Konngara.entrance_active) {
        return M_ResumeEntrance(assets, ctx) ? BOSS_RUNNING : BOSS_WAIT;
    }
    if (m_Konngara.defeating) {
        return M_Death(assets);
    }
    if (m_Konngara.status.phase == KONNGARA_PHASE_START) {
        m_Konngara.status.phase = KONNGARA_PHASE_PATTERNS_1;
        m_Konngara.pattern_previous = 99;
        m_Konngara.pattern = 99;
        m_Konngara.patterns_done = 0;
        m_Konngara.status.frame = 0;
        m_Konngara.hit.frame = 0;
        m_Konngara.hit.invincible = false;
        m_Konngara.hp_bar_filled = false;
        m_Konngara.boss_palette = g_Colors->saved;
        Random_Seed(g_Session->frame_rand);
        return BOSS_RUNNING;
    }
    if (m_Konngara.status.phase < KONNGARA_PHASE_PATTERNS_1
        || m_Konngara.status.phase > KONNGARA_PHASE_FINAL) {
        return BOSS_RUNNING;
    }
    if (m_Konngara.status.phase == KONNGARA_PHASE_PATTERNS_1
        && !m_Konngara.hp_bar_filled) {
        m_Konngara.hp_bar_filled =
            Hud_IncrementHp(m_Konngara.status.hp, m_Konngara.status.frame);
    }
    m_Konngara.status.frame = Math16_Wrap(m_Konngara.status.frame + 1);
    m_Konngara.hit.frame = Math16_Wrap(m_Konngara.hit.frame + 1);
    const int16_t direction = g_Player->left < 198 //
        ? 1
        : g_Player->left > 396 //
            ? 0
            : 2;
    M_Direction(assets, direction);
    if ((m_Konngara.status.phase & 1) == 0) {
        if (m_Konngara.status.frame == 50) {
            M_White(assets);
        }
        if (m_Konngara.status.frame > 50 && m_Konngara.status.frame % 4 == 0) {
            M_WhiteIn(assets);
        }
        M_Hit();
        if (!m_Konngara.hit.invincible && m_Konngara.status.frame > 120) {
            M_Next(assets, m_Konngara.status.phase + 1);
        }
        return BOSS_RUNNING;
    }
    if (m_Konngara.pattern == 99) {
        if (m_Konngara.status.frame
            > (m_Konngara.status.phase == KONNGARA_PHASE_FINAL ? 5 : 120)) {
            m_Konngara.status.frame = 1;
            const int16_t count =
                m_Konngara.status.phase == KONNGARA_PHASE_PATTERNS_1 //
                ? 3
                : m_Konngara.status.phase == KONNGARA_PHASE_PATTERNS_2 //
                    ? 4
                    : m_Konngara.status.phase == KONNGARA_PHASE_PATTERNS_3 //
                        ? 3
                        : 12;
            const int16_t retry =
                m_Konngara.status.phase >= KONNGARA_PHASE_PATTERNS_3 //
                ? 2
                : count;
            m_Konngara.pattern = M_Random(assets) % count;
            if (m_Konngara.pattern == m_Konngara.pattern_previous) {
                m_Konngara.pattern = M_Random(assets) % retry;
            }
            m_Konngara.pattern_previous = m_Konngara.pattern;
            m_Konngara.patterns_done =
                Math16_Wrap(m_Konngara.patterns_done + 1);
        }
    } else {
        const int16_t pattern =
            m_Konngara.status.phase == KONNGARA_PHASE_PATTERNS_2 //
            ? m_Konngara.pattern + 3
            : m_Konngara.status.phase == KONNGARA_PHASE_PATTERNS_3 //
                ? m_Konngara.pattern + 7
                : m_Konngara.pattern;
        M_Pattern(assets, pattern);
    }
    if (m_Konngara.status.frame == 0) {
        M_Expression(assets, 0);
        m_Konngara.pattern = 99;
    }
    M_Hit();
    if (m_Konngara.status.phase == KONNGARA_PHASE_FINAL) {
        if (m_Konngara.status.hp <= 0) {
            M_BeginDeath(assets);
            return M_Death(assets);
        }
    } else if (!m_Konngara.hit.invincible && m_Konngara.pattern == 99) {
        const int16_t patterns =
            m_Konngara.status.phase == KONNGARA_PHASE_PATTERNS_1 //
            ? 7
            : m_Konngara.status.phase == KONNGARA_PHASE_PATTERNS_2 //
                ? 9
                : 6;
        const int16_t threshold =
            m_Konngara.status.phase == KONNGARA_PHASE_PATTERNS_1 //
            ? 16
            : m_Konngara.status.phase == KONNGARA_PHASE_PATTERNS_2 //
                ? 13
                : 10;
        if (m_Konngara.patterns_done >= patterns
            || m_Konngara.status.hp < threshold) {
            M_Next(assets, m_Konngara.status.phase + 1);
        }
    }
    return BOSS_RUNNING;
}

const BOSS_OPPONENT g_BossKonngara = {
    .assets_size = sizeof(KONNGARA_ASSETS),
    .load_assets = M_LoadAssets,
    .init = M_Init,
    .setup = M_Setup,
    .begin_entrance = M_BeginEntrance,
    .resume_entrance = M_ResumeEntrance,
    .update = M_Update,
    .song = -1,
};
