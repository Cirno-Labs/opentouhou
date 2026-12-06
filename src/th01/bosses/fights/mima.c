#include "th01/audio.h"
#include "th01/bosses/boss.h"
#include "th01/bosses/defeat.h"
#include "th01/bosses/entity.h"
#include "th01/bosses/hit.h"
#include "th01/bosses/strategy.h"
#include "th01/display/palette.h"
#include "th01/display/shape.h"
#include "th01/display/sprite.h"
#include "th01/hud_hp.h"
#include "th01/missiles.h"
#include "th01/particles.h"
#include "th01/pellets.h"
#include "th01/player.h"
#include "th01/rng.h"
#include "th01/session.h"
#include "th01/shootout_lasers.h"
#include "th01/stage_group.h"
#include "th01/wait.h"

#include "core/base/assert.h"
#include "pc98/zun/master_rng.h"
#include "pc98/zun/math16.h"
#include "pc98/zun/pi.h"
#include "pc98/zun/sprite_sheet.h"

#include <string.h>

typedef struct {
    uint8_t masks[2][8][4];
} MIMA_PILLARS;

typedef struct {
    BOS still;
    BOS animation;
    PTN missiles;
    PI_IMAGE background;
    PALETTE palette;
    STAGE_GROUP next_group;
    MIMA_PILLARS pillars;
} MIMA_ASSETS;

typedef struct {
    uint8_t angle;
    int16_t radius;
} MIMA_SQUARE;

typedef enum {
    MIMA_PHASE_START,
    MIMA_PHASE_FIRST,
    MIMA_PHASE_SPREAD,
    MIMA_PHASE_SECOND,
} MIMA_PHASE;

typedef struct {
    BOSS_ENTITY still;
    BOSS_ENTITY animation;
    BOSS_HIT hit;
    PALETTE boss_palette;
    PALETTE post_defeat;
    PALETTE_FADE setup_fade;
    VSYNC_WAIT setup_wait;
    BOSS_DEFEAT defeat;
    uint8_t background[128 * 160];
    MIMA_SQUARE squares[6];
    int16_t pillar_time[8];
    int16_t pillar_x[8];
    int16_t pillar_bottom[8];
    int16_t laser_x[4];
    int16_t laser_y[4];
    BOSS_STATE status;
    int16_t pattern;
    int16_t pattern_state;
    int16_t target_left;
    uint8_t hop;
    uint8_t direction;
    uint8_t missile_angle;
    uint8_t pellet_angle;
    uint8_t spread_interval;
    uint8_t spread_speed;
    bool meteor_active;
    bool hp_bar_filled;
    bool setup_active;
    bool entrance_active;
    bool entrance_waiting;
    bool defeating;
    bool finished;
} MIMA;

static MIMA m_Mima;

static RESULT M_LoadMissiles(
    VFS *const vfs, const ALLOCATOR *const a, PTN *const out)
{
    READER reader;
    MUST(Vfs_Open(vfs, "BOSS3_M.PTN", VFS_IN_MEMORY, &reader));
    const RESULT result = Ptn_Load(&reader, a, out);
    Reader_Close(&reader);
    return result;
}

static RESULT M_LoadPillars(VFS *const vfs, MIMA_PILLARS *const out)
{
    uint8_t *masks;
    size_t size;
    MUST(SpriteSheet_Load(
        vfs, "pillar.bmp", 32, 8, &g_HeapAllocator, &masks, &size));
    if (size != sizeof(out->masks)) {
        Mem_Free(masks);
        return FAIL("Invalid pillar.bmp size");
    }
    memcpy(out->masks, masks, sizeof(out->masks));
    Mem_Free(masks);
    return OK;
}

static RESULT M_ValidateAssets(const MIMA_ASSETS *const a)
{
    FAIL_IF(
        a == nullptr || a->still.pixels == nullptr
            || a->still.coverage == nullptr || a->still.width != 128
            || a->still.height != 160 || a->still.count != 1,
        "Invalid Mima still bank");
    FAIL_IF(
        a->animation.pixels == nullptr || a->animation.coverage == nullptr
            || a->animation.width != 128 || a->animation.height != 64
            || a->animation.count != 5,
        "Invalid Mima animation bank");
    FAIL_IF(
        a->background.width != 640 || a->background.height != 400
            || a->background.pixels == nullptr || !a->background.has_palette,
        "Invalid Mima background");
    MUST(Missiles_ValidateSprites(&a->missiles));
    FAIL_IF(
        a->next_group.id != 4 || a->next_group.layouts.stages == nullptr,
        "Missing Mima group");
    return OK;
}

static RESULT M_LoadAssets(
    VFS *const vfs, const ALLOCATOR *const a, void *const data)
{
    MIMA_ASSETS *const out = data;
    *out = (MIMA_ASSETS) {};
    MIMA_ASSETS loaded = {};
    MUST(Boss_LoadBos(vfs, "BOSS3_1.BOS", a, &loaded.still));
    MUST(Boss_LoadBos(vfs, "BOSS3_2.BOS", a, &loaded.animation));
    MUST(Boss_LoadBackground(vfs, "BOSS3.GRP", a, &loaded.background));
    MUST(M_LoadMissiles(vfs, a, &loaded.missiles));
    MUST(StageGroup_Load(vfs, 4, a, &loaded.next_group));
    MUST(M_LoadPillars(vfs, &loaded.pillars));
    MUST(M_ValidateAssets(&loaded));
    Palette_Import(&loaded.palette, loaded.background.palette);
    *out = loaded;
    return OK;
}

static void M_Init(void)
{
    memset(&m_Mima, 0, sizeof(m_Mima));
    m_Mima.meteor_active = true;
    m_Mima.spread_interval = 4;
    m_Mima.spread_speed = 8;
}

static void M_Setup(const void *const data, const BOSS_CONTEXT *const ctx)
{
    const MIMA_ASSETS *const assets = data;
    Boss_Select(&m_Mima.status);
    ASSERT(
        !m_Mima.setup_active && !m_Mima.entrance_active && !m_Mima.defeating);
    ASSERT(Result_Ignore(M_ValidateAssets(assets)));
    ASSERT(Result_Ignore(BossEntity_Bind(&m_Mima.still, 0, &assets->still)));
    ASSERT(Result_Ignore(
        BossEntity_Bind(&m_Mima.animation, 1, &assets->animation)));
    Palette_Set(&g_Palette, &assets->palette);
    m_Mima.post_defeat = g_Palette.saved;
    m_Mima.boss_palette = g_Palette.saved;
    m_Mima.still.image = 0;
    m_Mima.animation.image = 1;
    Palette_BeginFade(&m_Mima.setup_fade, &g_Palette, PALETTE_FADE_WHITE_IN);
    Wait_BeginEdge(&m_Mima.setup_wait);
    m_Mima.setup_active = true;
    m_Mima.finished = false;
}

static bool M_ResumeSetup(const void *const data, const BOSS_CONTEXT *const ctx)
{
    if (!m_Mima.setup_active) {
        return true;
    }
    if (!Wait_EdgeReady(&m_Mima.setup_wait)) {
        return false;
    }
    Palette_FadeStep(&m_Mima.setup_fade, &g_Palette);
    if (m_Mima.setup_fade.remaining != 0) {
        Wait_BeginEdge(&m_Mima.setup_wait);
        return false;
    }
    BossEntity_SetPosition(
        &m_Mima.still, 256, 64, (BOSS_BOUNDS) { 0, 736, 64, 304 });
    BossEntity_SetOrbHitbox(&m_Mima.still, (BOSS_BOUNDS) { 16, 112, 16, 144 });
    m_Mima.still.orb_inactive = false;
    m_Mima.status.frame = 0;
    m_Mima.status.phase = MIMA_PHASE_START;
    m_Mima.status.hp = 12;
    HudHp_Begin(2, 6);
    Particles_Init();
    Missiles_Reset();
    Palette_SetStage(&g_Palette.saved);
    m_Mima.setup_active = false;
    return true;
}

static void M_Snap(const MIMA_ASSETS *const assets, const PTN *const miko)
{
    Video_Read(
        1, (GFX_RECT) { m_Mima.still.left, m_Mima.still.top, 128, 160 },
        m_Mima.background, 128);
    Video_SelectDrawingPage(0);
}

static void M_Erase(const MIMA_ASSETS *const assets, const PTN *const miko)
{
    const VIDEO_IMAGE bg = {
        .pixels = m_Mima.background,
        .width = 128,
        .height = 160,
        .stride = 128,
        .key = -1,
    };
    Video_Blit(
        &bg, (GFX_RECT) { 0, 0, 128, 160 }, m_Mima.still.left,
        m_Mima.still.top);
}

static void M_EraseBoth(const MIMA_ASSETS *const assets, const PTN *const miko)
{
    Video_SelectDrawingPage(1);
    M_Erase(assets, miko);
    Video_SelectDrawingPage(0);
    M_Erase(assets, miko);
}

static void M_PutStill(const MIMA_ASSETS *const assets, const PTN *const miko)
{
    for (int32_t page = 1; page >= 0; page--) {
        Video_SelectDrawingPage(page);
        BossEntity_Put(
            &m_Mima.still, m_Mima.still.left, m_Mima.still.top,
            m_Mima.still.image);
    }
}

static void M_AnimationBoth(
    const MIMA_ASSETS *const assets, const PTN *const miko, const int16_t image)
{
    m_Mima.animation.left = m_Mima.still.left;
    m_Mima.animation.top = Math16_Wrap(m_Mima.still.top + 48);
    m_Mima.animation.image = image;
    for (int32_t page = 1; page >= 0; page--) {
        Video_SelectDrawingPage(page);
        BossEntity_Put(
            &m_Mima.animation, m_Mima.animation.left, m_Mima.animation.top,
            image);
    }
}

static void M_Cast(const MIMA_ASSETS *const assets, const PTN *const miko)
{
    m_Mima.meteor_active = false;
    M_AnimationBoth(assets, miko, 0);
}

static void M_Activate(const MIMA_ASSETS *const assets, const PTN *const miko)
{
    if (!m_Mima.meteor_active) {
        m_Mima.meteor_active = true;
        M_AnimationBoth(assets, miko, 1);
    }
}

static void M_Meteor(const MIMA_ASSETS *const assets, const PTN *const miko)
{
    if (m_Mima.meteor_active && m_Mima.status.frame % 8 == 0) {
        m_Mima.animation.left = m_Mima.still.left;
        m_Mima.animation.top = Math16_Wrap(m_Mima.still.top + 48);
        m_Mima.animation.image = (int16_t)(1 + (m_Mima.status.frame / 8) % 4);
        BossEntity_RestorePut(
            &m_Mima.animation, m_Mima.animation.left, m_Mima.animation.top,
            m_Mima.animation.image);
    }
}

static void M_Spread(
    const MIMA_ASSETS *const assets, const PTN *const miko, const int16_t left,
    const int16_t top)
{
    if (m_Mima.status.frame < 10) {
        return;
    }
    if (m_Mima.status.frame == 10) {
        m_Mima.still.left = left;
        m_Mima.still.top = top;
        M_Snap(assets, miko);
        return;
    }
    if (m_Mima.status.frame % m_Mima.spread_interval != 0) {
        return;
    }
    const int16_t bottom = Math16_Wrap(
        (m_Mima.spread_speed / m_Mima.spread_interval)
        * (m_Mima.status.frame - 10));
    const int16_t start = Math16_Wrap(80 - bottom);
    if (start < 0) {
        m_Mima.status.frame = 0;
        M_PutStill(assets, miko);
        return;
    }
    for (int16_t row = 0; row < bottom; row++) {
        BossEntity_RestorePutLine(
            &m_Mima.still, left, Math16_Wrap(top + start + row),
            m_Mima.still.image, row);
        BossEntity_RestorePutLine(
            &m_Mima.still, left, Math16_Wrap(top + 160 - start - row),
            m_Mima.still.image, (int16_t)(159 - row));
    }
}

static void M_BrokenTransition(
    const MIMA_ASSETS *const assets, const PTN *const miko)
{
    if (m_Mima.status.frame < 10 || m_Mima.status.frame % 4 != 0) {
        return;
    }
    const int16_t half = Math16_Wrap((m_Mima.status.frame - 10) * 2);
    if (half >= 80) {
        m_Mima.status.frame = 0;
        return;
    }
    Sprite_Restore16(
        m_Mima.still.left, Math16_Wrap(m_Mima.still.top + half),
        m_Mima.still.sprites.width_bytes, 8);
    Sprite_Restore16(
        m_Mima.still.left, Math16_Wrap(m_Mima.still.top + 152 - half),
        m_Mima.still.sprites.width_bytes, 8);
}

static void M_Corners(
    int16_t x[4], int16_t y[4], const int16_t radius, const uint8_t angle)
{
    for (int32_t i = 0; i < 4; i++) {
        x[i] = Math16_PolarX(
            Math16_Wrap(m_Mima.still.left + 64), radius, angle + i * 64);
        y[i] = Math16_PolarY(
            Math16_Wrap(m_Mima.still.top + 80), radius, angle + i * 64);
    }
}

static void M_Loop(
    const MIMA_ASSETS *const assets, const PTN *const miko, const int16_t x[4],
    const int16_t y[4], const bool restore)
{
    for (int32_t i = 0; i < 4; i++) {
        const int32_t next = (i + 1) % 4;
        if (restore) {
            Video_LineErase(x[i], y[i], x[next], y[next]);
        } else {
            Video_Line(x[i], y[i], x[next], y[next], 7);
        }
    }
}

static void M_Add(
    const MIMA_ASSETS *const assets, const PTN *const miko, const int16_t x,
    const int16_t y, const uint8_t angle, const int16_t speed, const bool chase)
{
    Pellets_AddSingle(
        g_Session->settings.difficulty, x, y, angle, speed,
        chase ? PELLET_CHASE : PELLET_REGULAR, chase ? speed : 0, 0, 0);
}

static void M_SquareInit(MIMA_SQUARE *const sq)
{
    sq->angle = 0;
    sq->radius = 32;
}

static void M_AimedStatic(
    const MIMA_ASSETS *const assets, const PTN *const miko)
{
    MIMA_SQUARE *const sq = &m_Mima.squares[0];
    if (m_Mima.status.frame < 100) {
        return;
    }
    if (m_Mima.status.frame == 100) {
        M_SquareInit(sq);
        m_Mima.pattern_state = Boss_ByDifficulty(64, 72, 80, 88);
        Audio_PlayEffect(SOUND_EFFECT_TELEGRAPH);
    }
    int16_t x[4];
    int16_t y[4];
    if (m_Mima.status.frame % 8 == 0) {
        M_Corners(x, y, sq->radius, sq->angle);
        M_Loop(assets, miko, x, y, true);
        sq->angle =
            (uint8_t)(sq->angle + (m_Mima.status.frame < 260 ? 12 : -12));
        if (sq->radius < 112) {
            sq->radius += 8;
        } else {
            for (int32_t i = 0; i < 4; i++) {
                const uint8_t angle = m_Mima.status.frame > 280
                    ? Math16_Angle(
                          Math16_Wrap(y[i] - m_Mima.still.top - 80),
                          Math16_Wrap(x[i] - m_Mima.still.left - 64))
                    : Math16_Angle(
                          Math16_Wrap(384 - y[i]),
                          Math16_Wrap(g_Player->left + 12 - x[i]));
                M_Add(
                    assets, miko, x[i], y[i], angle,
                    m_Mima.status.frame > 280
                        ? m_Mima.pattern_state
                        : (int16_t)(m_Mima.pattern_state / 2),
                    false);
                Audio_PlayEffect(SOUND_EFFECT_PELLET);
            }
        }
        M_Corners(x, y, sq->radius, sq->angle);
        M_Loop(assets, miko, x, y, false);
    }
    if (m_Mima.status.frame > 360) {
        M_Corners(x, y, sq->radius, sq->angle);
        M_Loop(assets, miko, x, y, true);
        m_Mima.status.frame = 0;
    }
}

static void M_AimedMissiles(
    const MIMA_ASSETS *const assets, const PTN *const miko)
{
    MIMA_SQUARE *const sq = &m_Mima.squares[1];
    if (m_Mima.status.frame < 100) {
        return;
    }
    if (m_Mima.status.frame == 100) {
        M_SquareInit(sq);
        m_Mima.pattern_state = Boss_ByDifficulty(96, 104, 112, 118);
        Audio_PlayEffect(SOUND_EFFECT_TELEGRAPH);
    }
    int16_t x[4];
    int16_t y[4];
    if (m_Mima.status.frame % 8 == 0) {
        M_Corners(x, y, sq->radius, sq->angle);
        M_Loop(assets, miko, x, y, true);
        sq->angle -= 12;
        if (sq->radius < 80) {
            sq->radius += 8;
        } else if (m_Mima.status.frame == 224) {
            m_Mima.target_left = g_Player->left;
        } else if (m_Mima.status.frame > 240) {
            const MATH16_VECTOR velocity = Math16_Aim(
                (MATH16_VECTOR) {
                    Math16_Wrap(m_Mima.still.left + 64),
                    Math16_Wrap(m_Mima.still.top + 80),
                },
                (MATH16_VECTOR) { Math16_Wrap(m_Mima.target_left + 8), 384 },
                m_Mima.pattern_state, 0);
            for (int32_t i = 0; i < 4; i++) {
                Missiles_Add(
                    x[i], y[i], Math16_ToPixel(velocity.x),
                    Math16_ToPixel(velocity.y), 0);
            }
            Audio_PlayEffect(SOUND_EFFECT_LASER);
        }
        M_Corners(x, y, sq->radius, sq->angle);
        M_Loop(assets, miko, x, y, false);
    }
    if (m_Mima.status.frame > 320) {
        M_Corners(x, y, sq->radius, sq->angle);
        M_Loop(assets, miko, x, y, true);
        m_Mima.status.frame = 0;
    }
}

static void M_TwoSquares(const MIMA_ASSETS *const assets, const PTN *const miko)
{
    MIMA_SQUARE *const sq = &m_Mima.squares[2];
    if (m_Mima.status.frame == 50) {
        M_Cast(assets, miko);
    }
    if (m_Mima.status.frame < 100) {
        return;
    }
    if (m_Mima.status.frame == 100) {
        M_SquareInit(sq);
        m_Mima.pattern_state = Boss_ByDifficulty(64, 72, 80, 88);
        Audio_PlayEffect(SOUND_EFFECT_TELEGRAPH);
    }
    int16_t x[4];
    int16_t y[4];
    int16_t x2[4];
    int16_t y2[4];
    if (m_Mima.status.frame % 8 == 0) {
        M_Corners(x, y, sq->radius, sq->angle);
        M_Corners(x2, y2, sq->radius, (uint8_t)-sq->angle);
        M_Loop(assets, miko, x, y, true);
        M_Loop(assets, miko, x2, y2, true);
        sq->angle -= 6;
        Pellets_SpawnWithCloud(true);
        if (sq->radius < 112) {
            sq->radius += 8;
        } else {
            for (int32_t i = 0; i < 4; i++) {
                M_Add(
                    assets, miko, x[i], y[i],
                    Math16_Angle(
                        Math16_Wrap(y[i] - m_Mima.still.top - 80),
                        Math16_Wrap(x[i] - m_Mima.still.left - 64)),
                    m_Mima.pattern_state, false);
                M_Add(
                    assets, miko, x2[i], y2[i],
                    Math16_Angle(
                        Math16_Wrap(y2[i] - m_Mima.still.top - 80),
                        Math16_Wrap(x2[i] - m_Mima.still.left - 64)),
                    m_Mima.pattern_state, false);
                Audio_PlayEffect(SOUND_EFFECT_PELLET);
            }
        }
        M_Corners(x, y, sq->radius, sq->angle);
        M_Corners(x2, y2, sq->radius, (uint8_t)-sq->angle);
        M_Loop(assets, miko, x, y, false);
        M_Loop(assets, miko, x2, y2, false);
        Pellets_SpawnWithCloud(false);
    }
    if (m_Mima.status.frame > 320) {
        M_Corners(x, y, sq->radius, sq->angle);
        M_Corners(x2, y2, sq->radius, (uint8_t)-sq->angle);
        M_Loop(assets, miko, x, y, true);
        M_Loop(assets, miko, x2, y2, true);
        m_Mima.status.frame = 0;
        M_Activate(assets, miko);
    }
}

static void M_InitHop(const MIMA_ASSETS *const assets, const PTN *const miko)
{
    m_Mima.hop = 255;
    m_Mima.spread_interval = 4;
    m_Mima.direction = (uint8_t)(MasterRng_Next(&g_Rng) % 2);
    m_Mima.spread_speed = 16;
}

static void M_Hop(const MIMA_ASSETS *const assets, const PTN *const miko)
{
    if (m_Mima.hop == 255) {
        M_EraseBoth(assets, miko);
        m_Mima.meteor_active = false;
        m_Mima.hop = 0;
        m_Mima.status.frame = 1;
    }
    if (m_Mima.hop == 0) {
        m_Mima.still.orb_inactive = true;
        M_BrokenTransition(assets, miko);
    } else {
        if (m_Mima.status.frame == 4) {
            m_Mima.still.left = m_Mima.direction == 0
                ? (int16_t)((m_Mima.hop - 1) * 128)
                : (int16_t)(640 - m_Mima.hop * 128);
            m_Mima.still.top = 96;
            M_Snap(assets, miko);
        }
        m_Mima.still.orb_inactive = m_Mima.status.frame < 12;
        M_Spread(assets, miko, m_Mima.still.left, m_Mima.still.top);
    }
    if (m_Mima.status.frame != 0) {
        return;
    }
    if (m_Mima.hop != 0) {
        if (m_Mima.hop != 4) {
            M_EraseBoth(assets, miko);
        }
        m_Mima.pattern_state = Boss_ByDifficulty(30, 35, 40, 45);
        const int16_t count = Boss_ByDifficulty(5, 8, 10, 12);
        uint8_t angle = 0;
        for (int16_t i = 0; i < count;
             i++, angle = (uint8_t)(angle + 256 / count)) {
            M_Add(
                assets, miko, Math16_Wrap(m_Mima.still.left + 64),
                Math16_Wrap(m_Mima.still.top + 80), angle, m_Mima.pattern_state,
                true);
        }
    }
    if (m_Mima.hop >= 4) {
        M_PutStill(assets, miko);
        Palette_Set(&g_Palette, &g_StagePalette);
        m_Mima.hop = 255;
        m_Mima.direction = (uint8_t)(1 - m_Mima.direction);
        m_Mima.meteor_active = true;
        m_Mima.status.frame = 0;
    } else {
        for (int32_t i = 0; i < 16; i++) {
            const int8_t *const color = g_Palette.saved.colors[i];
            Palette_SetColor(
                &g_Palette, i, color[0] - 4, color[1] - 4, color[2] - 4);
        }
        m_Mima.hop++;
        m_Mima.status.frame = 1;
    }
}

static void M_Pillar(
    const MIMA_ASSETS *const assets, const PTN *const miko, const int16_t left,
    const int16_t bottom, const int16_t height)
{
    const int32_t segments = height > 8 ? height - 8 : 0;
    uint16_t offset = (uint16_t)(bottom * 80 + left / 8 - (left % 8 < 0));
    for (int32_t row = 0; row < segments + 8; row++) {
        const int32_t part = row < segments ? 0 : 1;
        const int32_t index = 7 - ((row < segments ? row : row - segments) % 8);
        const uint8_t *const mask = assets->pillars.masks[part][index];
        for (int32_t byte = 0; byte < 4; byte++) {
            const uint32_t address = (offset + (uint32_t)byte) & 0x7fffu;
            if (address >= 32000) {
                continue;
            }
            for (int32_t bit = 0; bit < 8; bit++) {
                if ((mask[byte] & (0x80u >> bit)) != 0) {
                    g_Video->pages[g_Video->drawing_page][address * 8 + bit] =
                        10;
                }
            }
        }
        offset = (uint16_t)(offset - 80);
    }
}

static void M_Pillars(const MIMA_ASSETS *const assets, const PTN *const miko)
{
    if (m_Mima.status.frame == 50) {
        M_Cast(assets, miko);
    }
    if (m_Mima.status.frame < 100) {
        return;
    }
    if (m_Mima.status.frame == 100) {
        for (int32_t i = 0; i < 8; i++) {
            m_Mima.pillar_time[i] = 128;
            m_Mima.pillar_bottom[i] = 400;
        }
        m_Mima.pillar_x[0] = (int16_t)(16 + MasterRng_Next(&g_Rng) % 48);
        m_Mima.pillar_x[1] = (int16_t)(624 - MasterRng_Next(&g_Rng) % 48);
        m_Mima.pillar_x[2] = (int16_t)(64 + MasterRng_Next(&g_Rng) % 224);
        m_Mima.pillar_x[3] = (int16_t)(336 + MasterRng_Next(&g_Rng) % 224);
        m_Mima.pillar_x[4] = (int16_t)(128 + MasterRng_Next(&g_Rng) % 160);
        m_Mima.pillar_x[5] = (int16_t)(336 + MasterRng_Next(&g_Rng) % 160);
        m_Mima.pillar_x[6] = (int16_t)(64 + MasterRng_Next(&g_Rng) % 224);
        m_Mima.pillar_x[7] = (int16_t)(336 + MasterRng_Next(&g_Rng) % 224);
        m_Mima.pattern_state = Boss_ByDifficulty(40, 45, 50, 55);
        Audio_PlayEffect(SOUND_EFFECT_TELEGRAPH);
    }
    for (int32_t i = 0; i < 8; i++) {
        if (m_Mima.status.frame % 8 == i && m_Mima.status.frame > 100 + i * 20
            && m_Mima.pillar_time[i] > 32) {
            Shape_EllipseArcErase(
                m_Mima.pillar_x[i], m_Mima.pillar_bottom[i],
                m_Mima.pillar_time[i], m_Mima.pillar_time[i], 4, 0, 255);
            m_Mima.pillar_time[i] -= 8;
        }
    }
    if (m_Mima.status.frame <= 240 && (m_Mima.status.frame - 100) % 20 == 0) {
        Audio_PlayEffect(SOUND_EFFECT_SPAWN);
    }
    if (m_Mima.status.frame == 240) {
        M_Activate(assets, miko);
    }
    for (int32_t i = 0; i < 8; i++) {
        if (m_Mima.status.frame % 8 != i
            || m_Mima.status.frame <= 100 + i * 20) {
            continue;
        }
        const int16_t x = m_Mima.pillar_x[i];
        const int16_t bottom = m_Mima.pillar_bottom[i];
        if (m_Mima.pillar_time[i] > 32) {
            Shape_EllipseArcPut(
                x, bottom, m_Mima.pillar_time[i], m_Mima.pillar_time[i], 7, 4,
                0, 255);
            Video_Line(320, 200, x, bottom, 1);
        } else if (m_Mima.pillar_time[i] > 16) {
            if (m_Mima.pillar_time[i] == 32) {
                Audio_PlayEffect(SOUND_EFFECT_PELLET);
                Video_LineErase(320, 200, x, bottom);
            }
            M_Pillar(
                assets, miko, Math16_Wrap(x - 16), bottom,
                Math16_Wrap(16 * (34 - m_Mima.pillar_time[i])));
            if (!g_Player->invincible && g_Player->left > Math16_Wrap(x - 40)
                && g_Player->left < Math16_Wrap(x + 8)) {
                Player_Hit();
            }
            m_Mima.pillar_time[i] -= 8;
        } else if (m_Mima.pillar_time[i] != -999) {
            Pellets_AddGroup(
                g_Session->settings.difficulty,
                Math16_Wrap(m_Mima.still.left + 64),
                Math16_Wrap(m_Mima.still.top + 80),
                PELLET_GROUP_THREE_WIDE_AIMED, 36);
            Sprite_Restore16(Math16_Wrap(x - 16), 176, 32, 224);
            m_Mima.pillar_time[i] = -999;
        }
    }
    bool done = true;
    for (int32_t i = 0; i < 8; i++) {
        done = done && m_Mima.pillar_time[i] == -999;
    }
    if (done) {
        m_Mima.status.frame = 0;
    }
}

static void M_Halfcircle(const MIMA_ASSETS *const assets, const PTN *const miko)
{
    MIMA_SQUARE *const sq = &m_Mima.squares[3];
    if (m_Mima.status.frame < 100) {
        return;
    }
    if (m_Mima.status.frame == 100) {
        M_SquareInit(sq);
        m_Mima.missile_angle = 0;
        m_Mima.pattern_state = Boss_ByDifficulty(40, 45, 50, 55);
        Audio_PlayEffect(SOUND_EFFECT_TELEGRAPH);
    }
    int16_t x[4];
    int16_t y[4];
    if (m_Mima.status.frame % 8 == 0) {
        M_Corners(x, y, sq->radius, sq->angle);
        M_Loop(assets, miko, x, y, true);
        sq->angle -= 12;
        if (sq->radius < 80) {
            sq->radius += 8;
        } else if (m_Mima.status.frame > 180 && m_Mima.status.frame % 16 == 8) {
            const MATH16_VECTOR velocity = Math16_Vector(
                (int16_t)(m_Mima.pattern_state / 10), m_Mima.missile_angle);
            for (int32_t i = 0; i < 4; i++) {
                Missiles_Add(x[i], y[i], velocity.x, velocity.y, 0);
            }
            Audio_PlayEffect(SOUND_EFFECT_LASER);
            m_Mima.missile_angle += 13;
        }
        M_Corners(x, y, sq->radius, sq->angle);
        M_Loop(assets, miko, x, y, false);
    }
    if (m_Mima.status.frame > 340) {
        M_Corners(x, y, sq->radius, sq->angle);
        M_Loop(assets, miko, x, y, true);
        m_Mima.status.frame = 0;
    }
}

static void M_Spray(const MIMA_ASSETS *const assets, const PTN *const miko)
{
    MIMA_SQUARE *const sq = &m_Mima.squares[4];
    if (m_Mima.status.frame < 100) {
        return;
    }
    if (m_Mima.status.frame == 100) {
        M_SquareInit(sq);
        m_Mima.pellet_angle = 128;
        m_Mima.pattern_state = Boss_ByDifficulty(32, 40, 48, 56);
        Audio_PlayEffect(SOUND_EFFECT_TELEGRAPH);
    }
    int16_t x[4];
    int16_t y[4];
    if (m_Mima.status.frame % 8 == 0) {
        M_Corners(x, y, sq->radius, sq->angle);
        M_Loop(assets, miko, x, y, true);
        sq->angle =
            (uint8_t)(sq->angle + (m_Mima.status.frame > 270 ? 12 : -12));
        if (sq->radius < 80) {
            sq->radius += 8;
        } else if (m_Mima.status.frame > 180) {
            m_Mima.pellet_angle =
                (uint8_t)(m_Mima.pellet_angle
                          + (m_Mima.status.frame > 270 ? 12 : -12));
            for (int32_t i = 0; i < 4; i++) {
                M_Add(
                    assets, miko, x[i], y[i], m_Mima.pellet_angle,
                    m_Mima.pattern_state, false);
            }
            Audio_PlayEffect(SOUND_EFFECT_LASER);
        }
        M_Corners(x, y, sq->radius, sq->angle);
        M_Loop(assets, miko, x, y, false);
    }
    if (m_Mima.status.frame > 370) {
        M_Corners(x, y, sq->radius, sq->angle);
        M_Loop(assets, miko, x, y, true);
        m_Mima.status.frame = 0;
    }
}

static void M_Lasers(const MIMA_ASSETS *const assets, const PTN *const miko)
{
    MIMA_SQUARE *const sq = &m_Mima.squares[5];
    if (m_Mima.status.frame == 50) {
        M_Cast(assets, miko);
    }
    if (m_Mima.status.frame < 100) {
        return;
    }
    if (m_Mima.status.frame == 100) {
        M_SquareInit(sq);
        m_Mima.pattern_state = Boss_ByDifficulty(50, 54, 58, 62);
        Audio_PlayEffect(SOUND_EFFECT_TELEGRAPH);
    }
    if (m_Mima.status.frame % 8 == 0) {
        M_Corners(m_Mima.laser_x, m_Mima.laser_y, sq->radius, sq->angle);
        M_Loop(assets, miko, m_Mima.laser_x, m_Mima.laser_y, true);
        sq->angle += 3;
        if (sq->radius < 80) {
            sq->radius += 8;
        }
        M_Corners(m_Mima.laser_x, m_Mima.laser_y, sq->radius, sq->angle);
        M_Loop(assets, miko, m_Mima.laser_x, m_Mima.laser_y, false);
    }
    if (m_Mima.status.frame > 180 && m_Mima.status.frame < 300) {
        const int32_t i = m_Mima.status.frame % 4;
        ShootoutLasers_Spawn(
            i, m_Mima.laser_x[i], m_Mima.laser_y[i],
            Math16_Wrap(g_Player->left + 14), 400, m_Mima.pattern_state, 7, 20,
            4);
    }
    if (m_Mima.status.frame > 300) {
        M_Corners(m_Mima.laser_x, m_Mima.laser_y, sq->radius, sq->angle);
        M_Loop(assets, miko, m_Mima.laser_x, m_Mima.laser_y, true);
        m_Mima.status.frame = 0;
    }
}

static void M_Hit(const MIMA_ASSETS *const assets, const PTN *const miko)
{
    const uint8_t flash[] = { 3, 9 };
    BossHit_UpdateAndRender(
        &m_Mima.hit, &m_Mima.status.hp, &m_Mima.boss_palette, flash, 2, 5000,
        BossEntity_HitTestOrb(&m_Mima.still),
        (BOSS_SHOT_HITBOX) {
            Math16_Wrap(m_Mima.still.left + 16),
            Math16_Wrap(m_Mima.still.top + 48),
            96,
            48,
        });
}

static bool M_Entrance(const MIMA_ASSETS *const assets, const PTN *const miko)
{
    while (true) {
        if (m_Mima.entrance_waiting) {
            if (!Wait_DelayReady(2)) {
                return false;
            }
            m_Mima.entrance_waiting = false;
        }
        m_Mima.status.frame = Math16_Wrap(m_Mima.status.frame + 1);
        M_Spread(assets, miko, 256, 120);
        if (m_Mima.status.frame == 0) {
            m_Mima.status.phase = MIMA_PHASE_FIRST;
            m_Mima.pattern = 0;
            m_Mima.hp_bar_filled = false;
            Palette_SetStage(&g_Palette.saved);
            m_Mima.boss_palette = g_Palette.saved;
            M_InitHop(assets, miko);
            m_Mima.entrance_active = false;
            return true;
        }
        m_Mima.entrance_waiting = true;
    }
}

static bool M_Death(const MIMA_ASSETS *const assets, const PTN *const miko)
{
    if (!BossDefeat_Resume(
            &m_Mima.defeat, &m_Mima.post_defeat, miko, &g_Orb->top)) {
        return false;
    }
    StageGroup_Activate(&assets->next_group);
    m_Mima.defeating = false;
    m_Mima.finished = true;
    return true;
}

static bool M_Update(const void *const data, const BOSS_CONTEXT *const ctx)
{
    const MIMA_ASSETS *const assets = data;
    const PTN *const miko = ctx->miko;
    ASSERT(!m_Mima.setup_active);
    if (m_Mima.finished) {
        return true;
    }
    if (m_Mima.entrance_active) {
        return M_Entrance(assets, miko);
    }
    if (m_Mima.defeating) {
        return M_Death(assets, miko);
    }
    Missiles_UpdateAndRender(
        (uint16_t)g_Session->frame_rand, &assets->missiles);
    Particles_UpdateAndRender(PARTICLES_TOP_RIGHT, 7);
    if (m_Mima.status.phase == MIMA_PHASE_START) {
        Video_SelectDrawingPage(0);
        m_Mima.status.frame = 0;
        m_Mima.still.orb_inactive = false;
        m_Mima.spread_interval = 1;
        m_Mima.spread_speed = 2;
        m_Mima.meteor_active = true;
        m_Mima.entrance_active = true;
        return M_Entrance(assets, miko);
    }
    if (m_Mima.status.phase == MIMA_PHASE_FIRST) {
        if (!m_Mima.hp_bar_filled) {
            m_Mima.hp_bar_filled =
                HudHp_Increment(m_Mima.status.hp, m_Mima.status.frame);
        }
        m_Mima.status.frame = Math16_Wrap(m_Mima.status.frame + 1);
        m_Mima.hit.frame = Math16_Wrap(m_Mima.hit.frame + 1);
        M_Meteor(assets, miko);
        switch (m_Mima.pattern) {
        case 0:
            M_AimedStatic(assets, miko);
            break;
        case 1:
            M_AimedMissiles(assets, miko);
            break;
        case 2:
            M_TwoSquares(assets, miko);
            break;
        case 3:
            M_Hop(assets, miko);
            break;
        default:
            break;
        }
        if (m_Mima.status.frame == 0) {
            m_Mima.pattern =
                m_Mima.pattern == 3 ? 0 : Math16_Wrap(m_Mima.pattern + 1);
            if (m_Mima.status.hp <= 6) {
                m_Mima.pattern = 99;
            }
        }
        M_Hit(assets, miko);
        if (m_Mima.pattern == 99 && !m_Mima.hit.invincible) {
            M_EraseBoth(assets, miko);
            m_Mima.spread_interval = 4;
            m_Mima.spread_speed = 8;
            m_Mima.still.left = 256;
            m_Mima.still.top = 120;
            M_Snap(assets, miko);
            m_Mima.status.phase = MIMA_PHASE_SPREAD;
            m_Mima.status.frame = 0;
            m_Mima.hit.frame = 0;
            m_Mima.pattern = 0;
        }
    } else if (m_Mima.status.phase == MIMA_PHASE_SPREAD) {
        m_Mima.status.frame = Math16_Wrap(m_Mima.status.frame + 1);
        m_Mima.hit.frame = Math16_Wrap(m_Mima.hit.frame + 1);
        M_Spread(assets, miko, 256, 120);
        if (m_Mima.status.frame == 0) {
            m_Mima.status.phase = MIMA_PHASE_SECOND;
            m_Mima.status.frame = 0;
            m_Mima.hit.frame = 0;
            m_Mima.pattern = 0;
        }
    } else if (m_Mima.status.phase == MIMA_PHASE_SECOND) {
        m_Mima.status.frame = Math16_Wrap(m_Mima.status.frame + 1);
        m_Mima.hit.frame = Math16_Wrap(m_Mima.hit.frame + 1);
        M_Meteor(assets, miko);
        switch (m_Mima.pattern) {
        case 0:
            M_Pillars(assets, miko);
            break;
        case 1:
            M_Halfcircle(assets, miko);
            break;
        case 2:
            M_Spray(assets, miko);
            break;
        case 3:
            M_Lasers(assets, miko);
            break;
        default:
            break;
        }
        if (m_Mima.status.frame == 0) {
            m_Mima.pattern =
                m_Mima.pattern == 3 ? 0 : Math16_Wrap(m_Mima.pattern + 1);
        }
        M_Hit(assets, miko);
        if (m_Mima.status.hp <= 0) {
            Video_SelectDrawingPage(1);
            M_Erase(assets, miko);
            Video_SelectDrawingPage(0);
            Audio_FadeSong();
            Pellets_EraseAndResetMoving();
            Missiles_Reset();
            ShootoutLasers_EraseAndReset(5);
            BossDefeat_Begin(&m_Mima.defeat, BOSS_DEFEAT_REGULAR);
            m_Mima.defeating = true;
            return M_Death(assets, miko);
        }
    }
    return true;
}

static const PI_IMAGE *M_StageBackground(const void *const data)
{
    const MIMA_ASSETS *const assets = data;
    return &assets->background;
}

const BOSS_STRATEGY g_BossMima = {
    .assets_size = sizeof(MIMA_ASSETS),
    .load_assets = M_LoadAssets,
    .init = M_Init,
    .setup = M_Setup,
    .resume_setup = M_ResumeSetup,
    .update = M_Update,
    .background = M_StageBackground,
    .update_on_life_begin = true,
    .song = 8,
};
