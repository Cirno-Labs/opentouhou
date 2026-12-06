#include "th01/audio.h"
#include "th01/bosses/boss.h"
#include "th01/bosses/defeat.h"
#include "th01/bosses/entity.h"
#include "th01/bosses/hit.h"
#include "th01/bosses/strategy.h"
#include "th01/display/palette.h"
#include "th01/hud_hp.h"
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

#include <string.h>

typedef struct {
    BOS souls;
    BOS tears;
    PTN ripples;
    PI_IMAGE background;
    PALETTE palette;
    STAGE_GROUP next_group;
} KIKURI_ASSETS;

typedef enum {
    KIKURI_PHASE_ENTRANCE = 0,
    KIKURI_PHASE_SPIRAL = 2,
    KIKURI_PHASE_RECOLOR = 3,
    KIKURI_PHASE_SOULS = 4,
    KIKURI_PHASE_TEARS = 5,
    KIKURI_PHASE_PATTERNS = 6,
} KIKURI_PHASE;

typedef struct {
    BOSS_ENTITY souls[2];
    BOSS_ENTITY tears[10];
    int8_t tear_frame[10];
    BOSS_HIT hit;
    PALETTE boss_palette;
    PALETTE post_defeat;
    BOSS_DEFEAT defeat;
    BOSS_STATE status;
    int16_t pattern_state;
    int16_t subphase;
    int16_t patterns_done;
    int16_t spiral_distance;
    int16_t random_range;
    int16_t ring_radius;
    uint8_t spiral_angle;
    uint8_t spiral_drift;
    uint8_t four_angle;
    uint8_t entrance_stage;
    bool hp_bar_filled;
    bool entrance_active;
    bool entrance_waiting;
    bool defeating;
    bool finished;
} KIKURI;

static KIKURI m_Kikuri;

static RESULT M_LoadRipples(
    VFS *const vfs, const ALLOCATOR *const a, PTN *const out)
{
    READER reader;
    MUST(Vfs_Open(vfs, "TAMAYEN.PTN", VFS_IN_MEMORY, &reader));
    const RESULT result = Ptn_Load(&reader, a, out);
    Reader_Close(&reader);
    return result;
}

static RESULT M_ValidateAssets(const KIKURI_ASSETS *const a)
{
    FAIL_IF(
        a == nullptr || a->souls.pixels == nullptr
            || a->souls.coverage == nullptr || a->souls.width != 32
            || a->souls.height != 32 || a->souls.count != 3
            || a->tears.pixels == nullptr || a->tears.coverage == nullptr
            || a->tears.width != 16 || a->tears.height != 16
            || a->tears.count != 3,
        "Invalid Kikuri sprite banks");
    FAIL_IF(
        a->ripples.pixels == nullptr || a->ripples.count != 1
            || a->background.width != 640 || a->background.height != 400
            || a->background.pixels == nullptr || !a->background.has_palette,
        "Invalid Kikuri background or ripples");
    FAIL_IF(
        a->next_group.id != 6 || a->next_group.layouts.stages == nullptr,
        "Missing Kikuri next group");
    return OK;
}

static RESULT M_LoadAssets(
    VFS *const vfs, const ALLOCATOR *const a, void *const data)
{
    KIKURI_ASSETS *const out = data;
    *out = (KIKURI_ASSETS) {};
    KIKURI_ASSETS loaded = {};
    MUST(Boss_LoadBos(vfs, "TAMASII.BOS", a, &loaded.souls));
    MUST(Boss_LoadBos(vfs, "TAMASII2.BOS", a, &loaded.tears));
    MUST(M_LoadRipples(vfs, a, &loaded.ripples));
    MUST(Boss_LoadBackground(vfs, "BOSS4.GRP", a, &loaded.background));
    MUST(StageGroup_Load(vfs, 6, a, &loaded.next_group));
    MUST(M_ValidateAssets(&loaded));
    Palette_Import(&loaded.palette, loaded.background.palette);
    *out = loaded;
    return OK;
}

static void M_Init(void)
{
    memset(&m_Kikuri, 0, sizeof(m_Kikuri));
}

static void M_Setup(const void *const data, const BOSS_CONTEXT *const ctx)
{
    const KIKURI_ASSETS *const assets = data;
    Boss_Select(&m_Kikuri.status);
    ASSERT(!m_Kikuri.entrance_active && !m_Kikuri.defeating);
    ASSERT(Result_Ignore(M_ValidateAssets(assets)));
    ASSERT(
        Result_Ignore(BossEntity_Bind(&m_Kikuri.souls[0], 0, &assets->souls)));
    BossEntity_CopyMetadata(&m_Kikuri.souls[1], &m_Kikuri.souls[0]);
    ASSERT(
        Result_Ignore(BossEntity_Bind(&m_Kikuri.tears[0], 1, &assets->tears)));
    for (int32_t i = 1; i < 10; i++) {
        BossEntity_CopyMetadata(&m_Kikuri.tears[i], &m_Kikuri.tears[0]);
    }
    m_Kikuri.boss_palette = g_Palette.saved;
    for (int32_t i = 0; i < 10; i++) {
        m_Kikuri.tear_frame[i] = 0;
    }
    Pellets_Interlace();
    m_Kikuri.status.phase = KIKURI_PHASE_ENTRANCE;
    m_Kikuri.status.frame = 0;
    m_Kikuri.status.hp = 14;
    m_Kikuri.finished = false;
    HudHp_Begin(6, 10);
    for (int32_t i = 0; i < 2; i++) {
        BossEntity_SetPosition(
            &m_Kikuri.souls[i], 0, 0, (BOSS_BOUNDS) { 32, 576, 64, 400 });
    }
    m_Kikuri.post_defeat = (PALETTE) {};
    Particles_Init();
}

static int8_t M_Byte(const int32_t value)
{
    const uint8_t bits = (uint8_t)value;
    return bits < 128 ? (int8_t)bits : (int8_t)((int16_t)bits - 256);
}

static void M_Common(void)
{
    m_Kikuri.status.frame = Math16_Wrap(m_Kikuri.status.frame + 1);
    m_Kikuri.hit.frame = Math16_Wrap(m_Kikuri.hit.frame + 1);
}

static void M_Hit(const KIKURI_ASSETS *const assets, const PTN *const miko)
{
    const ORB *const orb = g_Orb;
    const bool colliding =
        orb->left > 256 && orb->left < 352 && orb->top < 132 && orb->top < 180;
    const uint8_t flash[] = { 6, 11, 8, 2 };
    BossHit_UpdateAndRender(
        &m_Kikuri.hit, &m_Kikuri.status.hp, &m_Kikuri.boss_palette, flash, 4,
        7000, colliding, (BOSS_SHOT_HITBOX) {});
}

static void M_CopyLine(const int16_t y, const uint16_t mask)
{
    if (y < 0 || y >= 400) {
        return;
    }
    for (int32_t x = 0; x < 640; x++) {
        const int32_t shift = (x & 8) + 7 - (x & 7);
        g_Video->pages[0][y * 640 + x] =
            (mask & (1u << shift)) != 0 ? g_Video->pages[1][y * 640 + x] : 0;
    }
    Video_SelectDrawingPage(0);
}

static void M_SymmetricLine(
    const int16_t y, const int16_t offset, const uint16_t mask)
{
    M_CopyLine(Math16_Wrap(y - offset), mask);
    M_CopyLine(Math16_Wrap(399 - y + offset), mask);
}

static void M_Defaults(const PTN *const miko, const PTN *const stage)
{
    Sprite_PtnPut(miko, 0, -1, g_Player->left, 368);
    Orb_Put(stage, g_Orb->left, g_Orb->top, 0);
}

static int16_t M_InvertRings(
    const KIKURI_ASSETS *const assets, const PTN *const miko,
    const int16_t base)
{
    int16_t outside = 0;
    for (int32_t i = 32; i < 160; i++) {
        const int16_t radius = Math16_Wrap(base * (i / 32));
        const int16_t left = Math16_PolarY(304, radius, i * 8);
        const int16_t top = Math16_PolarX(180, radius, i * 8);
        outside += !Video_Invert32(left, top, 2);
    }
    return outside;
}

static bool M_Entrance(
    const KIKURI_ASSETS *const assets, const PTN *const miko,
    const PTN *const stage)
{
    if (!m_Kikuri.entrance_active) {
        m_Kikuri.entrance_active = true;
        m_Kikuri.entrance_stage = 0;
        m_Kikuri.entrance_waiting = false;
        m_Kikuri.status.frame = 0;
        m_Kikuri.hit.frame = 0;
        m_Kikuri.hit.invincible = false;
        m_Kikuri.boss_palette = g_Palette.saved;
        const int32_t colors[] = { 2, 6, 8, 11 };
        for (int32_t i = 0; i < 4; i++) {
            Palette_SetColor(&g_Palette, colors[i], 15, 15, 15);
        }
    }
    while (true) {
        if (m_Kikuri.entrance_waiting) {
            if (!Wait_DelayReady(1)) {
                return false;
            }
            m_Kikuri.entrance_waiting = false;
        }
        m_Kikuri.status.frame = Math16_Wrap(m_Kikuri.status.frame + 1);
        if (m_Kikuri.entrance_stage == 0) {
            if (m_Kikuri.status.frame % 3 == 0) {
                const int16_t y = m_Kikuri.hit.frame;
                if (y < 200) {
                    M_SymmetricLine(y, 0, 0x2222);
                }
                if (m_Kikuri.status.frame * 2 > 8 && y < 208) {
                    M_SymmetricLine(y, 8, 0xaaaa);
                }
                if (m_Kikuri.status.frame * 2 > 16 && y < 216) {
                    M_SymmetricLine(y, 16, 0xeeee);
                }
                if (m_Kikuri.status.frame * 2 > 24 && y <= 224) {
                    M_SymmetricLine(y, 24, 0xffff);
                }
                m_Kikuri.hit.frame = Math16_Wrap(y + 1);
                if (m_Kikuri.hit.frame > 224) {
                    m_Kikuri.hit.frame = 0;
                    m_Kikuri.status.frame = 0;
                    m_Kikuri.entrance_stage = 1;
                    continue;
                }
            }
            M_Defaults(miko, stage);
            m_Kikuri.entrance_waiting = true;
        } else {
            bool finish = false;
            if (m_Kikuri.status.frame == 70) {
                m_Kikuri.ring_radius = 0;
            } else if (m_Kikuri.status.frame == 71) {
                M_InvertRings(assets, miko, m_Kikuri.ring_radius);
            } else if (
                m_Kikuri.status.frame > 71 && m_Kikuri.status.frame % 4 == 0) {
                M_InvertRings(assets, miko, m_Kikuri.ring_radius);
                m_Kikuri.ring_radius = Math16_Wrap(m_Kikuri.ring_radius + 16);
                finish =
                    M_InvertRings(assets, miko, m_Kikuri.ring_radius) >= 128;
            }
            if (finish) {
                m_Kikuri.status.phase = KIKURI_PHASE_SPIRAL;
                m_Kikuri.patterns_done = 0;
                m_Kikuri.status.frame = 0;
                Palette_Set(&g_Palette, &m_Kikuri.boss_palette);
                m_Kikuri.hp_bar_filled = false;
                Palette_SetStage(&g_Palette.saved);
                m_Kikuri.entrance_active = false;
                return true;
            }
            if (m_Kikuri.status.frame > 71 && m_Kikuri.status.frame % 30 != 0) {
                const int32_t colors[] = { 2, 6, 8, 11 };
                for (int32_t component = 0; component < 3; component++) {
                    for (int32_t i = 0; i < 4; i++) {
                        const int32_t color = colors[i];
                        if (m_Kikuri.boss_palette.colors[color][component]
                            < g_Palette.saved.colors[color][component]) {
                            g_Palette.saved.colors[color][component]--;
                        }
                    }
                }
                Palette_Set(&g_Palette, &g_Palette.saved);
            }
            m_Kikuri.entrance_waiting = m_Kikuri.status.frame % 2 != 0;
        }
    }
}

static void M_SoulMove(
    const KIKURI_ASSETS *const assets, const PTN *const miko, const int32_t i,
    const int16_t dx, const int16_t dy)
{
    BOSS_ENTITY *const soul = &m_Kikuri.souls[i];
    BossEntity_LockedMovePut(soul, dx, dy, 1, true);
    if (m_Kikuri.status.frame % 12 == 0) {
        soul->image = soul->image >= 2 ? 0 : Math16_Wrap(soul->image + 1);
    }
}

static void M_AddTear(const int16_t x, const int16_t y)
{
    for (int32_t i = 0; i < 10; i++) {
        if (m_Kikuri.tear_frame[i] == 0) {
            BossEntity_SetPosition(
                &m_Kikuri.tears[i], x, y, (BOSS_BOUNDS) { 32, 576, 64, 400 });
            m_Kikuri.tears[i].image = 0;
            m_Kikuri.tear_frame[i] = 1;
            return;
        }
    }
}

static void M_RippleHit(
    const KIKURI_ASSETS *const assets, const PTN *const miko,
    const int16_t left, const int16_t extra)
{
    const PLAYER *const p = g_Player;
    if (!p->invincible && p->left >= Math16_Wrap(left - 16)
        && p->left <= Math16_Wrap(left + extra)) {
        Player_Hit();
    }
}

static void M_RipplePart(
    const KIKURI_ASSETS *const assets, const PTN *const miko,
    const int16_t left, const int16_t top, const int16_t frame)
{
    const int16_t dy = frame == 0 //
        ? 0
        : frame <= 5 //
            ? 8 * (frame - 1)
            : frame <= 9 //
                ? 8 * (9 - frame)
                : 0;
    const int16_t quarter = frame == 0 //
        ? 0
        : frame <= 4 //
            ? 1
            : frame <= 9 //
                ? 0
                : 3;
    const int16_t y = Math16_Wrap(top - dy);
    Sprite_Restore16(left, y, 16, 16);
    Sprite_PtnPut(&assets->ripples, 0, quarter, left, y);
}

static void M_Ripple(
    const KIKURI_ASSETS *const assets, const PTN *const miko,
    const int16_t left, const int16_t top, int8_t *const frame)
{
    *frame = M_Byte(*frame + 1);
    const int16_t stage = *frame / 5;
    if (*frame >= 75) {
        *frame = 0;
        return;
    }
    if (*frame < 10) {
        M_RipplePart(assets, miko, left, top, *frame < 5 ? 0 : 1);
        M_RippleHit(assets, miko, left, 0);
        if (*frame < 5) {
            Audio_PlayEffect(SOUND_EFFECT_PELLET);
        }
        return;
    }
    if (*frame < 20) {
        M_RippleHit(assets, miko, Math16_Wrap(left - 16), 32);
    } else if (*frame < 60) {
        M_RippleHit(assets, miko, Math16_Wrap(left - 32), 64);
    }
    if (*frame < 55) {
        M_RipplePart(assets, miko, left, top, stage);
    }
    if (*frame < 65) {
        M_RipplePart(assets, miko, Math16_Wrap(left - 16), top, stage - 2);
        M_RipplePart(assets, miko, Math16_Wrap(left + 16), top, stage - 2);
    }
    if (*frame >= 20) {
        M_RipplePart(assets, miko, Math16_Wrap(left - 32), top, stage - 4);
        M_RipplePart(assets, miko, Math16_Wrap(left + 32), top, stage - 4);
    }
}

static void M_Tears(const KIKURI_ASSETS *const assets, const PTN *const miko)
{
    for (int32_t i = 0; i < 10; i++) {
        if (m_Kikuri.tear_frame[i] != 0) {
            if (m_Kikuri.tears[i].top <= 384) {
                BossEntity_LockedMovePut(&m_Kikuri.tears[i], 0, 8, 1, true);
            } else {
                M_Ripple(
                    assets, miko, m_Kikuri.tears[i].left, 384,
                    &m_Kikuri.tear_frame[i]);
            }
        }
    }
}

static void M_MoveSouls(
    const KIKURI_ASSETS *const assets, const PTN *const miko, const int16_t vx,
    const int16_t vy)
{
    const int16_t x = Math16_PolarX(0, vx, m_Kikuri.status.frame);
    const int16_t y = Math16_PolarX(0, vy, m_Kikuri.status.frame);
    M_Tears(assets, miko);
    M_SoulMove(assets, miko, 0, x, y);
    M_SoulMove(assets, miko, 1, Math16_Wrap(-x), y);
}

static void M_GroupSoul(
    const KIKURI_ASSETS *const assets, const PTN *const miko, const int32_t i,
    const PELLET_GROUP group, const int16_t speed, const int16_t dy)
{
    Pellets_AddGroup(
        g_Session->settings.difficulty,
        Math16_Wrap(m_Kikuri.souls[i].left + 12),
        Math16_Wrap(m_Kikuri.souls[i].top + dy), group, speed);
}

static void M_Single(
    const KIKURI_ASSETS *const assets, const PTN *const miko, const int16_t x,
    const int16_t y, const uint8_t angle, const int16_t speed,
    const PELLET_MOTION motion, const int16_t motion_speed, const int16_t cx,
    const int16_t cy)
{
    Pellets_AddSingle(
        g_Session->settings.difficulty, x, y, angle, speed, motion,
        motion_speed, cx, cy);
}

static void M_SymmetricSpiral(
    const KIKURI_ASSETS *const assets, const PTN *const miko)
{
    if (m_Kikuri.status.frame < 100) {
        return;
    }
    if (m_Kikuri.status.frame == 100) {
        m_Kikuri.spiral_angle = 0;
        m_Kikuri.spiral_drift = 0;
        m_Kikuri.pattern_state = Boss_ByDifficulty(4, 3, 2, 1);
        m_Kikuri.spiral_distance = Boss_ByDifficulty(90, 90, 90, 50);
    }
    if (m_Kikuri.status.frame % m_Kikuri.pattern_state == 0) {
        for (int32_t i = 0; i < 2; i++) {
            const uint8_t angle = (uint8_t)(m_Kikuri.spiral_angle + i * 128);
            M_Single(
                assets, miko,
                Math16_PolarX(320, m_Kikuri.spiral_distance, angle),
                Math16_PolarY(180, m_Kikuri.spiral_distance, angle),
                (uint8_t)(angle + m_Kikuri.spiral_drift), 50, PELLET_REGULAR, 0,
                0, 0);
        }
        if (m_Kikuri.status.frame >= 900) {
            m_Kikuri.status.frame = 0;
        }
        m_Kikuri.spiral_angle = (uint8_t)(m_Kikuri.spiral_angle - 8);
        m_Kikuri.spiral_drift++;
    }
}

static void M_SpinRings(
    const KIKURI_ASSETS *const assets, const PTN *const miko)
{
    if (m_Kikuri.status.frame % Boss_ByDifficulty(80, 60, 55, 50) != 0) {
        return;
    }
    for (int32_t i = 0; i < 8; i++) {
        const uint8_t angle =
            Math16_Angle(164, Math16_Wrap(g_Player->left - 300));
        M_Single(
            assets, miko, Math16_PolarX(316, 16, i * 32),
            Math16_PolarY(224, 16, i * 32), angle, 48, PELLET_SPIN, 32, 312,
            224);
    }
}

static void M_ActivateSouls(
    const KIKURI_ASSETS *const assets, const PTN *const miko)
{
    if (m_Kikuri.status.frame == 200) {
        for (int32_t i = 0; i < 2; i++) {
            BossEntity_SetPosition(
                &m_Kikuri.souls[i], 304, 208,
                (BOSS_BOUNDS) { 32, 576, 64, 400 });
        }
    } else if (m_Kikuri.status.frame > 200 && m_Kikuri.status.frame % 2 == 0) {
        M_SoulMove(assets, miko, 0, -4, -3);
        M_SoulMove(assets, miko, 1, 4, -3);
        if (m_Kikuri.souls[0].top < 96) {
            m_Kikuri.subphase = 1;
        }
    }
}

static void M_SoulSpreads(
    const KIKURI_ASSETS *const assets, const PTN *const miko)
{
    M_SoulMove(assets, miko, 0, 0, 0);
    M_SoulMove(assets, miko, 1, 0, 0);
    if (m_Kikuri.status.frame % 80 == 0) {
        const PELLET_GROUP group = (PELLET_GROUP)Boss_ByDifficulty(
            PELLET_GROUP_TWO_WIDE_AIMED, PELLET_GROUP_THREE_WIDE_AIMED,
            PELLET_GROUP_FIVE_WIDE_AIMED, PELLET_GROUP_FIVE_WIDE);
        M_GroupSoul(assets, miko, 0, group, 55, 8);
        M_GroupSoul(assets, miko, 1, group, 55, 8);
    }
    m_Kikuri.subphase = m_Kikuri.status.frame > 600 ? 2 : 1;
}

static void M_Laser(
    const KIKURI_ASSETS *const assets, const PTN *const miko, const int32_t i,
    const int16_t x, const int16_t target, const int16_t speed,
    const int16_t width)
{
    ShootoutLasers_Spawn(i, x, 147, target, 400, speed, 10, 20, width);
}

static void M_CrossLasers(
    const KIKURI_ASSETS *const assets, const PTN *const miko)
{
    if (m_Kikuri.status.frame > 200 && m_Kikuri.status.frame % 200 == 0) {
        M_Laser(assets, miko, 0, 307, Math16_Wrap(g_Player->left + 60), 50, 8);
        M_Laser(assets, miko, 1, 336, Math16_Wrap(g_Player->left - 60), 50, 8);
        Audio_PlayEffect(SOUND_EFFECT_LASER);
    }
}

static void M_DropTears(
    const KIKURI_ASSETS *const assets, const PTN *const miko)
{
    if (m_Kikuri.status.frame < 10) {
        m_Kikuri.pattern_state = Boss_ByDifficulty(200, 160, 140, 120);
    }
    if (m_Kikuri.status.frame % m_Kikuri.pattern_state == 0) {
        for (int32_t i = 0; i < 2; i++) {
            M_AddTear(
                Math16_Wrap(m_Kikuri.souls[i].left + 12),
                Math16_Wrap(m_Kikuri.souls[i].top + 8));
        }
    }
    M_MoveSouls(assets, miko, 6, 2);
}

static void M_FourSpiral(
    const KIKURI_ASSETS *const assets, const PTN *const miko)
{
    if (m_Kikuri.status.frame < 100) {
        return;
    }
    if (m_Kikuri.status.frame == 100) {
        m_Kikuri.four_angle = 32;
        m_Kikuri.pattern_state = Boss_ByDifficulty(14, 8, 6, 4);
    }
    if (m_Kikuri.status.frame % m_Kikuri.pattern_state == 0) {
        for (int32_t i = 0; i < 4; i += 2) {
            const int16_t x =
                Math16_PolarX(320, 90, m_Kikuri.status.frame * 4 + 128 * i);
            const int16_t y =
                Math16_PolarY(180, 90, m_Kikuri.status.frame * 4 + 128 * i);
            for (int32_t j = 0; j < 4; j++) {
                M_Single(
                    assets, miko, x, y, (uint8_t)(m_Kikuri.four_angle + j * 64),
                    36, PELLET_REGULAR, 0, 0, 0);
            }
        }
        if (m_Kikuri.status.frame <= 600) {
            m_Kikuri.four_angle = (uint8_t)(m_Kikuri.four_angle - 5);
        } else {
            m_Kikuri.status.frame = 0;
            m_Kikuri.subphase = 1;
        }
    }
}

static void M_LeftLasers(
    const KIKURI_ASSETS *const assets, const PTN *const miko)
{
    if (m_Kikuri.status.frame <= 200) {
        return;
    }
    if (m_Kikuri.status.frame == 250) {
        m_Kikuri.pattern_state = Boss_ByDifficulty(52, 56, 60, 64);
    }
    if (m_Kikuri.status.frame >= 250 && m_Kikuri.status.frame <= 400
        && (m_Kikuri.status.frame - 250) % 30 == 0) {
        Audio_PlayEffect(SOUND_EFFECT_LASER);
        const int16_t offset = (int16_t)(MasterRng_Next(&g_Rng) % 120 - 60);
        M_Laser(
            assets, miko, (m_Kikuri.status.frame - 250) / 30, 307,
            Math16_Wrap(g_Player->left + offset), m_Kikuri.pattern_state, 4);
    }
    if (m_Kikuri.status.frame > 500) {
        m_Kikuri.status.frame = 0;
        m_Kikuri.subphase = 2;
    }
}

static void M_Rain(const KIKURI_ASSETS *const assets, const PTN *const miko)
{
    if (m_Kikuri.status.frame > 100
        && m_Kikuri.status.frame % m_Kikuri.pattern_state == 0) {
        for (int32_t i = 0; i < 2; i++) {
            const int16_t x = Math16_Wrap(m_Kikuri.souls[i].left + 12);
            const int16_t y = Math16_Wrap(m_Kikuri.souls[i].top + 12);
            for (int32_t j = 0; j < 6; j++) {
                const int16_t speed = (int16_t)((j < 3 ? 3 - j : j - 2) * 16);
                M_Single(
                    assets, miko, x, y, j < 3 ? 0 : 128, speed, PELLET_GRAVITY,
                    1, 0, 0);
            }
            Audio_PlayEffect(SOUND_EFFECT_PELLET);
        }
    }
    if (m_Kikuri.status.frame > 250) {
        m_Kikuri.status.frame = 0;
        m_Kikuri.subphase = 3;
    }
}

static void M_VerticalLasers(
    const KIKURI_ASSETS *const assets, const PTN *const miko)
{
    if (m_Kikuri.status.frame < 100) {
        return;
    }
    if (m_Kikuri.status.frame == 100) {
        m_Kikuri.pattern_state = Boss_ByDifficulty(60, 64, 68, 72);
        m_Kikuri.random_range = Boss_ByDifficulty(0, 10, 16, 20);
    }
    if (m_Kikuri.status.frame % 10 == 0) {
        const int32_t i = (m_Kikuri.status.frame - 100) / 10;
        const int16_t offset =
            (int16_t)(MasterRng_Next(&g_Rng) % (m_Kikuri.random_range * 2 + 1)
                      - m_Kikuri.random_range);
        const int16_t x = Math16_Wrap(i * 64 + offset);
        ShootoutLasers_Spawn(
            i, x, 64, x, 400, m_Kikuri.pattern_state, 10, 20, 8);
        Audio_PlayEffect(SOUND_EFFECT_LASER);
    }
    if (m_Kikuri.status.frame >= 190) {
        m_Kikuri.status.frame = 0;
        m_Kikuri.subphase = 0;
    }
}

static bool M_Death(const KIKURI_ASSETS *const assets, const PTN *const miko)
{
    if (!BossDefeat_Resume(
            &m_Kikuri.defeat, &m_Kikuri.post_defeat, miko, &g_Orb->top)) {
        return false;
    }
    StageGroup_Activate(&assets->next_group);
    m_Kikuri.defeating = false;
    m_Kikuri.finished = true;
    return true;
}

static bool M_Update(const void *const data, const BOSS_CONTEXT *const ctx)
{
    const KIKURI_ASSETS *const assets = data;
    const PTN *const miko = ctx->miko;
    const PTN *const stage = ctx->stage;
    if (m_Kikuri.finished) {
        return true;
    }
    if (m_Kikuri.defeating) {
        return M_Death(assets, miko);
    }
    if (m_Kikuri.status.phase == KIKURI_PHASE_ENTRANCE) {
        return M_Entrance(assets, miko, stage);
    }
    if (m_Kikuri.status.phase == KIKURI_PHASE_SPIRAL) {
        if (!m_Kikuri.hp_bar_filled) {
            m_Kikuri.hp_bar_filled =
                HudHp_Increment(m_Kikuri.status.hp, m_Kikuri.status.frame);
        }
        M_Common();
        M_SymmetricSpiral(assets, miko);
        M_Hit(assets, miko);
        if (m_Kikuri.status.frame == 0) {
            m_Kikuri.patterns_done = Math16_Wrap(m_Kikuri.patterns_done + 1);
        }
        if (!m_Kikuri.hit.invincible
            && (m_Kikuri.status.hp <= 10 || m_Kikuri.patterns_done >= 6)) {
            m_Kikuri.status.phase = KIKURI_PHASE_RECOLOR;
            m_Kikuri.status.frame = 0;
            m_Kikuri.hit.frame = 0;
            m_Kikuri.patterns_done = 0;
        }
    } else if (m_Kikuri.status.phase == KIKURI_PHASE_RECOLOR) {
        m_Kikuri.status.frame = Math16_Wrap(m_Kikuri.status.frame + 1);
        if (m_Kikuri.status.frame % 20 == 19) {
            g_Palette.saved.colors[5][0] =
                M_Byte(g_Palette.saved.colors[5][0] + 1);
            g_Palette.saved.colors[5][2] =
                M_Byte(g_Palette.saved.colors[5][2] - 1);
            g_StagePalette.colors[5][0] =
                M_Byte(g_StagePalette.colors[5][0] + 1);
            g_StagePalette.colors[5][2] =
                M_Byte(g_StagePalette.colors[5][2] - 1);
            Palette_Set(&g_Palette, &g_StagePalette);
        }
        if (m_Kikuri.status.frame >= 100) {
            m_Kikuri.status.phase = KIKURI_PHASE_SOULS;
            m_Kikuri.status.frame = 0;
            m_Kikuri.subphase = 0;
            Palette_Set(&g_Palette, &g_StagePalette);
            m_Kikuri.boss_palette = g_Palette.saved;
        }
    } else if (m_Kikuri.status.phase == KIKURI_PHASE_SOULS) {
        M_Common();
        M_SpinRings(assets, miko);
        if (m_Kikuri.subphase == 0) {
            M_ActivateSouls(assets, miko);
        } else {
            M_SoulSpreads(assets, miko);
        }
        M_Hit(assets, miko);
        if (!m_Kikuri.hit.invincible && m_Kikuri.subphase == 2) {
            m_Kikuri.status.phase = KIKURI_PHASE_TEARS;
            m_Kikuri.subphase = 0;
            m_Kikuri.status.frame = 0;
        }
    } else if (m_Kikuri.status.phase == KIKURI_PHASE_TEARS) {
        M_Common();
        M_DropTears(assets, miko);
        M_CrossLasers(assets, miko);
        M_Hit(assets, miko);
        if (!m_Kikuri.hit.invincible
            && (m_Kikuri.status.hp <= 6 || m_Kikuri.status.frame > 1600)) {
            m_Kikuri.status.phase = KIKURI_PHASE_PATTERNS;
            m_Kikuri.status.frame = 0;
            m_Kikuri.hit.frame = 0;
            m_Kikuri.patterns_done = 0;
        }
    } else if (m_Kikuri.status.phase == KIKURI_PHASE_PATTERNS) {
        M_Common();
        if (m_Kikuri.status.frame % 200 == 0) {
            M_GroupSoul(assets, miko, 0, PELLET_GROUP_SINGLE_AIMED, 40, 12);
            M_GroupSoul(assets, miko, 1, PELLET_GROUP_SINGLE_AIMED, 40, 12);
        }
        M_MoveSouls(assets, miko, 4, 2);
        switch (m_Kikuri.subphase) {
        case 0:
            M_FourSpiral(assets, miko);
            break;
        case 1:
            M_LeftLasers(assets, miko);
            break;
        case 2:
            M_Rain(assets, miko);
            break;
        case 3:
            M_VerticalLasers(assets, miko);
            break;
        default:
            break;
        }
        if (m_Kikuri.status.frame == 0) {
            m_Kikuri.patterns_done = Math16_Wrap(m_Kikuri.patterns_done + 1);
        }
        if (m_Kikuri.patterns_done > 29) {
            m_Kikuri.status.hp = 1;
        }
        M_Hit(assets, miko);
        if (m_Kikuri.status.hp <= 0) {
            Audio_FadeSong();
            Pellets_EraseAndResetMoving();
            ShootoutLasers_EraseAndReset(4);
            BossDefeat_Begin(&m_Kikuri.defeat, BOSS_DEFEAT_REGULAR);
            m_Kikuri.defeating = true;
            return M_Death(assets, miko);
        }
    }
    return true;
}

static const PI_IMAGE *M_StageBackground(const void *const data)
{
    const KIKURI_ASSETS *const assets = data;
    return &assets->background;
}

static void M_BeginLife(void)
{
    Input_Consume(GAME_INPUT_PRESS_STRIKE);
}

static void M_FinishEntrance(void)
{
    Video_Clear(0);
}

const BOSS_STRATEGY g_BossKikuri = {
    .assets_size = sizeof(KIKURI_ASSETS),
    .load_assets = M_LoadAssets,
    .init = M_Init,
    .setup = M_Setup,
    .update = M_Update,
    .background = M_StageBackground,
    .begin_life = M_BeginLife,
    .finish_entrance = M_FinishEntrance,
    .song = 9,
};
