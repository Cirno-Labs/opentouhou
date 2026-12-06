#include "th01/audio.h"
#include "th01/bosses/boss.h"
#include "th01/bosses/defeat.h"
#include "th01/bosses/entity.h"
#include "th01/bosses/hit.h"
#include "th01/bosses/strategy.h"
#include "th01/display/palette.h"
#include "th01/hud_hp.h"
#include "th01/line_bullets.h"
#include "th01/missiles.h"
#include "th01/particles.h"
#include "th01/pellets.h"
#include "th01/player.h"
#include "th01/rng.h"
#include "th01/session.h"
#include "th01/shootout_lasers.h"
#include "th01/stage_group.h"

#include "core/base/assert.h"
#include "pc98/zun/master_rng.h"
#include "pc98/zun/math16.h"
#include "pc98/zun/pi.h"

#include <string.h>

typedef struct {
    BOS eyes;
    PTN missiles;
    PI_IMAGE background;
    PALETTE palette;
    STAGE_GROUP next_group;
} YUUGEN_MAGAN_ASSETS;

typedef enum {
    YUUGEN_MAGAN_STAR_WAIT,
    YUUGEN_MAGAN_STAR_SPIN_1,
    YUUGEN_MAGAN_STAR_REVERSE_1,
    YUUGEN_MAGAN_STAR_SPIN_2,
    YUUGEN_MAGAN_STAR_REVERSE_2,
    YUUGEN_MAGAN_STAR_SPIN_3,
    YUUGEN_MAGAN_STAR_SLAM,
    YUUGEN_MAGAN_STAR_RETURN,
    YUUGEN_MAGAN_STAR_GROW,
    YUUGEN_MAGAN_STAR_GROWN_SLAM,
} YUUGEN_MAGAN_STAR_PHASE;

typedef enum {
    YUUGEN_MAGAN_PHASE_ENTRANCE,
    YUUGEN_MAGAN_PHASE_LATERAL,
    YUUGEN_MAGAN_PHASE_TO_MISSILES,
    YUUGEN_MAGAN_PHASE_MISSILES,
    YUUGEN_MAGAN_PHASE_TO_SPRAY,
    YUUGEN_MAGAN_PHASE_SPRAY,
    YUUGEN_MAGAN_PHASE_TO_MISSILES_CLOCK,
    YUUGEN_MAGAN_PHASE_MISSILES_CLOCK,
    YUUGEN_MAGAN_PHASE_TO_LASERS,
    YUUGEN_MAGAN_PHASE_LASERS,
    YUUGEN_MAGAN_PHASE_TO_STAR,
    YUUGEN_MAGAN_PHASE_STAR_SPAWN,
    YUUGEN_MAGAN_PHASE_STAR_RISE,
    YUUGEN_MAGAN_PHASE_STAR_ATTACK,
} YUUGEN_MAGAN_PHASE;

typedef struct {
    int16_t x[5];
    int16_t y[5];
    int16_t radius;
    MATH16_VECTOR center;
    MATH16_VECTOR velocity;
    int16_t phase;
    int16_t angle;
} YUUGEN_MAGAN_PENTAGRAM;

typedef struct {
    BOSS_ENTITY eyes[5];
    BOSS_HIT hit;
    PALETTE boss_palette;
    PALETTE post_defeat;
    BOSS_DEFEAT defeat;
    YUUGEN_MAGAN_PENTAGRAM pentagram;
    BOSS_STATE status;
    int16_t pattern_interval;
    int16_t pattern_state;
    int16_t subphase;
    int16_t target_left;
    int16_t after_hit_frame;
    int8_t iterations;
    uint8_t angle;
    uint8_t angle_southeast;
    bool hp_bar_filled;
    bool defeating;
    bool finished;
} YUUGEN_MAGAN;

static YUUGEN_MAGAN m_YuugenMagan;

static RESULT M_LoadMissiles(
    VFS *const vfs, const ALLOCATOR *const a, PTN *const out)
{
    READER reader;
    MUST(Vfs_Open(vfs, "BOSS3_M.PTN", VFS_IN_MEMORY, &reader));
    RESULT result = Ptn_Load(&reader, a, out);
    Reader_Close(&reader);
    return result;
}

static RESULT M_ValidateAssets(const YUUGEN_MAGAN_ASSETS *const a)
{
    FAIL_IF(
        a == nullptr || a->eyes.pixels == nullptr || a->eyes.coverage == nullptr
            || a->eyes.width != 64 || a->eyes.height != 48
            || a->eyes.count != 7,
        "Invalid YuugenMagan eye bank");
    FAIL_IF(
        a->background.width != 640 || a->background.height != 400
            || a->background.pixels == nullptr || !a->background.has_palette,
        "Invalid YuugenMagan background");
    MUST(Missiles_ValidateSprites(&a->missiles));
    FAIL_IF(
        a->next_group.id != 3 || a->next_group.layouts.stages == nullptr,
        "Missing YuugenMagan next group");
    return OK;
}

static RESULT M_LoadAssets(
    VFS *const vfs, const ALLOCATOR *const a, void *const data)
{
    YUUGEN_MAGAN_ASSETS *const out = data;
    *out = (YUUGEN_MAGAN_ASSETS) {};
    YUUGEN_MAGAN_ASSETS loaded = {};
    MUST(Boss_LoadBos(vfs, "BOSS2.BOS", a, &loaded.eyes));
    MUST(Boss_LoadBackground(vfs, "BOSS2.GRP", a, &loaded.background));
    MUST(M_LoadMissiles(vfs, a, &loaded.missiles));
    MUST(StageGroup_Load(vfs, 3, a, &loaded.next_group));
    MUST(M_ValidateAssets(&loaded));
    Palette_Import(&loaded.palette, loaded.background.palette);
    *out = loaded;
    return OK;
}

static void M_Init(void)
{
    memset(&m_YuugenMagan, 0, sizeof(m_YuugenMagan));
}

static void M_Setup(const void *const data, const BOSS_CONTEXT *const ctx)
{
    const YUUGEN_MAGAN_ASSETS *const assets = data;
    Boss_Select(&m_YuugenMagan.status);
    ASSERT(!m_YuugenMagan.defeating);
    ASSERT(Result_Ignore(M_ValidateAssets(assets)));
    ASSERT(Result_Ignore(
        BossEntity_Bind(&m_YuugenMagan.eyes[0], 0, &assets->eyes)));
    for (int32_t i = 1; i < 5; i++) {
        BossEntity_CopyMetadata(&m_YuugenMagan.eyes[i], &m_YuugenMagan.eyes[0]);
    }
    Palette_Set(&g_Palette, &assets->palette);
    m_YuugenMagan.boss_palette = g_Palette.saved;
    m_YuugenMagan.post_defeat = g_Palette.saved;
    Palette_SetStage(&m_YuugenMagan.post_defeat);
    const int16_t left[] = { 64, 512, 192, 384, 288 };
    const int16_t top[] = { 128, 128, 176, 176, 64 };
    for (int32_t i = 0; i < 5; i++) {
        m_YuugenMagan.eyes[i].image = 0;
        BossEntity_SetPosition(
            &m_YuugenMagan.eyes[i], left[i], top[i],
            (BOSS_BOUNDS) { 0, 736, 64, 304 });
        BossEntity_SetOrbHitbox(
            &m_YuugenMagan.eyes[i], (BOSS_BOUNDS) { -4, 68, -4, 48 });
        m_YuugenMagan.eyes[i].orb_inactive = true;
    }
    m_YuugenMagan.status.frame = 0;
    m_YuugenMagan.status.phase = YUUGEN_MAGAN_PHASE_ENTRANCE;
    m_YuugenMagan.status.hp = 16;
    m_YuugenMagan.finished = false;
    HudHp_Begin(8, 12);
    Particles_Init();
    Missiles_Reset();
}

static int8_t M_Byte(const int32_t value)
{
    const uint8_t bits = (uint8_t)value;
    return bits < 128 ? (int8_t)bits : (int8_t)((int16_t)bits - 256);
}

static void M_Lock(
    const YUUGEN_MAGAN_ASSETS *const assets, const PTN *const miko,
    const uint8_t flags)
{
    for (int32_t i = 0; i < 5; i++) {
        if ((flags & (1 << i)) != 0) {
            BossEntity_LockedMovePut(&m_YuugenMagan.eyes[i], 0, 0, 3, true);
        }
    }
}

static void M_Track(
    const YUUGEN_MAGAN_ASSETS *const assets, const PTN *const miko,
    const uint8_t flags)
{
    for (int32_t i = 0; i < 5; i++) {
        BOSS_ENTITY *const e = &m_YuugenMagan.eyes[i];
        if ((flags & (1 << i)) != 0) {
            const int16_t center = Math16_Wrap(e->left + 32);
            e->image = Math16_Wrap(center - g_Player->left) > 32 //
                ? 4
                : Math16_Wrap(g_Player->left - center) > 32 //
                    ? 5
                    : 3;
        }
    }
}

static void M_Image(const uint8_t flags, const int16_t image)
{
    for (int32_t i = 0; i < 5; i++) {
        if ((flags & (1 << i)) != 0) {
            m_YuugenMagan.eyes[i].image = image;
        }
    }
}

static void M_Active(const uint8_t flags, const bool active)
{
    for (int32_t i = 0; i < 5; i++) {
        if ((flags & (1 << i)) != 0) {
            m_YuugenMagan.eyes[i].orb_inactive = !active;
        }
    }
}

static void M_Next(const int8_t phase)
{
    m_YuugenMagan.status.phase = phase;
    m_YuugenMagan.status.frame = 0;
    m_YuugenMagan.hit.frame = 0;
}

static void M_Common(void)
{
    m_YuugenMagan.status.frame = Math16_Wrap(m_YuugenMagan.status.frame + 1);
    m_YuugenMagan.hit.frame = Math16_Wrap(m_YuugenMagan.hit.frame + 1);
}

static void M_Snap(
    const YUUGEN_MAGAN_ASSETS *const assets, const PTN *const miko)
{
    Palette_Set(&g_Palette, &g_StagePalette);
    m_YuugenMagan.boss_palette = g_Palette.saved;
}

static void M_Group(
    const YUUGEN_MAGAN_ASSETS *const assets, const PTN *const miko,
    const int32_t eye, const PELLET_GROUP group, const int16_t speed,
    const bool iris)
{
    Pellets_AddGroup(
        g_Session->settings.difficulty,
        Math16_Wrap(m_YuugenMagan.eyes[eye].left + 28),
        Math16_Wrap(m_YuugenMagan.eyes[eye].top + (iris ? 28 : 32)), group,
        speed);
}

static void M_Single(
    const YUUGEN_MAGAN_ASSETS *const assets, const PTN *const miko,
    const int32_t eye, const uint8_t angle, const PELLET_MOTION motion)
{
    Pellets_AddSingle(
        g_Session->settings.difficulty,
        Math16_Wrap(m_YuugenMagan.eyes[eye].left + 28),
        Math16_Wrap(m_YuugenMagan.eyes[eye].top + 32), angle, 64, motion,
        motion == PELLET_REGULAR ? 0 : 64, 0, 0);
}

static void M_Hit(
    const YUUGEN_MAGAN_ASSETS *const assets, const PTN *const miko)
{
    bool colliding = false;
    for (int32_t i = 0; i < 5; i++) {
        if (BossEntity_HitTestOrb(&m_YuugenMagan.eyes[i])
            && m_YuugenMagan.eyes[i].image != 0) {
            colliding = true;
            break;
        }
    }
    const uint8_t flash[] = { 1, 11 };
    BossHit_UpdateAndRender(
        &m_YuugenMagan.hit, &m_YuugenMagan.status.hp,
        &m_YuugenMagan.boss_palette, flash, 2, 5000, colliding,
        (BOSS_SHOT_HITBOX) {});
}

static void M_Toggle(
    const YUUGEN_MAGAN_ASSETS *const assets, const PTN *const miko,
    const uint8_t close, const uint8_t open, const int16_t dec,
    const int16_t inc, int16_t *const frame)
{
    M_Lock(assets, miko, close | open);
    *frame = Math16_Wrap(*frame + 1);
    if (*frame % 10 != 0) {
        if (dec < 3 && g_Palette.saved.colors[15][dec] > 0) {
            g_Palette.saved.colors[15][dec]--;
            g_StagePalette.colors[15][dec] =
                M_Byte(g_StagePalette.colors[15][dec] - 1);
        }
        if (inc < 3) {
            g_Palette.saved.colors[15][inc] =
                M_Byte(g_Palette.saved.colors[15][inc] + 1);
            g_StagePalette.colors[15][inc] =
                M_Byte(g_StagePalette.colors[15][inc] + 1);
        }
        Palette_Set(&g_Palette, &g_StagePalette);
    }
    if (*frame == 20) {
        M_Image(close, 2);
        M_Image(open, 1);
        M_Active(open, true);
    } else if (*frame == 40) {
        M_Image(close, 1);
        M_Image(open, 2);
        M_Active(close, false);
    } else if (*frame == 60) {
        M_Image(close, 0);
        M_Image(open, 6);
    }
}

static void M_DownLaser(
    const YUUGEN_MAGAN_ASSETS *const assets, const PTN *const miko,
    const int32_t i, const bool put)
{
    const int16_t x = Math16_Wrap(m_YuugenMagan.eyes[i].left + 28);
    const int16_t y = Math16_Wrap(m_YuugenMagan.eyes[i].top + 28);
    if (put) {
        Video_VerticalLine(x, y, 398, 7);
    } else {
        Video_LineErase(x, y, x, 400);
    }
}

static void M_Entrance(
    const YUUGEN_MAGAN_ASSETS *const assets, const PTN *const miko)
{
    if (!m_YuugenMagan.hp_bar_filled) {
        m_YuugenMagan.hp_bar_filled = HudHp_Increment(
            m_YuugenMagan.status.hp, m_YuugenMagan.status.frame);
    }
    m_YuugenMagan.status.frame = Math16_Wrap(m_YuugenMagan.status.frame + 1);
    M_Lock(assets, miko, 31);
    for (int32_t i = 0; i < 5; i++) {
        const int16_t starts[] = { 160, 160, 180, 180, 200 };
        const int16_t ends[] = { 300, 300, 320, 320, 32767 };
        if (m_YuugenMagan.status.frame > starts[i]
            && m_YuugenMagan.status.frame < ends[i]) {
            M_DownLaser(assets, miko, i, true);
            const int16_t x = Math16_Wrap(m_YuugenMagan.eyes[i].left + 28);
            const int16_t width = i == 1 ? 8 : 32;
            if (g_Player->left > Math16_Wrap(x - 24)
                && g_Player->left < Math16_Wrap(x + 24 - width)) {
                Player_Hit();
            }
        }
    }
    if (g_Player->invincible) {
        Player_ClearHit();
    }
    if (m_YuugenMagan.status.frame % 40 == 0) {
        g_StagePalette.colors[15][0] = M_Byte(g_StagePalette.colors[15][0] + 1);
        g_StagePalette.colors[15][1] = M_Byte(g_StagePalette.colors[15][1] + 1);
        Palette_Set(&g_Palette, &g_StagePalette);
    }
    const int16_t open_at[] = { 100, 120, 140, 160, 180, 200 };
    bool opening = false;
    for (int32_t i = 0; i < 6; i++) {
        opening |= m_YuugenMagan.status.frame == open_at[i];
    }
    if (opening) {
        const int16_t starts[] = { 100, 100, 120, 120, 140 };
        for (int32_t i = 0; i < 5; i++) {
            const int16_t delta =
                Math16_Wrap(m_YuugenMagan.status.frame - starts[i]);
            if (delta >= 0 && delta <= 60) {
                m_YuugenMagan.eyes[i].image = delta < 20 //
                    ? 1
                    : delta < 40 //
                        ? 2
                        : delta < 60 //
                            ? 6
                            : 3;
            }
        }
        if (m_YuugenMagan.status.frame == 100) {
            M_Active(3, true);
        } else if (m_YuugenMagan.status.frame == 120) {
            M_Active(12, true);
        } else if (m_YuugenMagan.status.frame == 140) {
            M_Active(16, true);
        }
    } else if (
        m_YuugenMagan.status.frame == 240 || m_YuugenMagan.status.frame == 260
        || m_YuugenMagan.status.frame == 280) {
        M_Image(
            31,
            m_YuugenMagan.status.frame == 240 //
                ? 2
                : m_YuugenMagan.status.frame == 260 //
                    ? 1
                    : 0);
        if (m_YuugenMagan.status.frame == 240) {
            M_Active(31, false);
        }
        if ((m_YuugenMagan.status.frame == 240
             && g_Session->settings.difficulty == DIFFICULTY_HARD)
            || (m_YuugenMagan.status.frame == 260
                && g_Session->settings.difficulty == DIFFICULTY_LUNATIC)) {
            M_Group(assets, miko, 4, PELLET_GROUP_FIVE_WIDE_AIMED, 54, true);
            M_Group(assets, miko, 3, PELLET_GROUP_FIVE_WIDE_AIMED, 54, true);
            M_Group(assets, miko, 2, PELLET_GROUP_FIVE_WIDE_AIMED, 54, true);
            if (g_Session->settings.difficulty == DIFFICULTY_LUNATIC) {
                M_Group(
                    assets, miko, 0, PELLET_GROUP_FIVE_WIDE_AIMED, 54, true);
                M_Group(
                    assets, miko, 1, PELLET_GROUP_FIVE_WIDE_AIMED, 54, true);
            }
        }
    } else if (m_YuugenMagan.status.frame == 300) {
        M_Image(3, 1);
        M_DownLaser(assets, miko, 0, false);
        M_DownLaser(assets, miko, 1, false);
    } else if (m_YuugenMagan.status.frame == 320) {
        M_Image(3, 2);
        M_Active(3, true);
        M_DownLaser(assets, miko, 2, false);
        M_DownLaser(assets, miko, 3, false);
    } else if (m_YuugenMagan.status.frame > 330) {
        m_YuugenMagan.status.phase = YUUGEN_MAGAN_PHASE_LATERAL;
        m_YuugenMagan.hit.invincible = false;
        m_YuugenMagan.status.frame = 0;
        M_Snap(assets, miko);
        m_YuugenMagan.hp_bar_filled = false;
        m_YuugenMagan.eyes[0].image = 4;
        m_YuugenMagan.eyes[1].image = 3;
        m_YuugenMagan.pattern_interval = Boss_ByDifficulty(350, 300, 200, 130);
        M_DownLaser(assets, miko, 4, false);
    }
}

static void M_Lateral(
    const YUUGEN_MAGAN_ASSETS *const assets, const PTN *const miko)
{
    M_Lock(assets, miko, 3);
    M_Track(assets, miko, 3);
    const int16_t frame =
        m_YuugenMagan.status.frame % m_YuugenMagan.pattern_interval;
    const int16_t times[] = { 10, 25, 40, 60, 80, 110 };
    const int16_t speeds[] = { 24, 28, 32, 44, 50, 68 };
    for (int32_t i = 0; i < 6; i++) {
        if (frame == times[i]) {
            M_Group(
                assets, miko, 0,
                i == 5 //
                    ? PELLET_GROUP_SINGLE_AIMED
                    : PELLET_GROUP_TWO_WIDE_AIMED,
                speeds[i], false);
            M_Group(
                assets, miko, 1,
                i == 5 //
                    ? PELLET_GROUP_SINGLE_AIMED
                    : PELLET_GROUP_TWO_WIDE_AIMED,
                speeds[i], false);
            break;
        }
    }
}

static void M_FireMissiles(
    const YUUGEN_MAGAN_ASSETS *const assets, const PTN *const miko)
{
    const uint8_t angles[] = {
        m_YuugenMagan.angle,
        m_YuugenMagan.angle_southeast,
    };
    for (int32_t i = 0; i < 2; i++) {
        const MATH16_VECTOR v = Math16_Vector(8, angles[i]);
        Missiles_Add(
            Math16_Wrap(m_YuugenMagan.eyes[i + 2].left + 28),
            Math16_Wrap(m_YuugenMagan.eyes[i + 2].top + 28), v.x, v.y, 0);
    }
}

static void M_Missiles(
    const YUUGEN_MAGAN_ASSETS *const assets, const PTN *const miko,
    const bool clock)
{
    M_Lock(assets, miko, 12);
    M_Track(assets, miko, 12);
    if (m_YuugenMagan.status.frame >= 90
        && (m_YuugenMagan.subphase == 0 || m_YuugenMagan.subphase == 4)) {
        M_Image(12, 1);
    }
    if (m_YuugenMagan.status.frame == 100 || m_YuugenMagan.subphase % 4 == 1) {
        if (m_YuugenMagan.subphase == 0) {
            m_YuugenMagan.subphase =
                (int16_t)((MasterRng_Next(&g_Rng) % (clock ? 2 : 3)) * 4 + 1);
            m_YuugenMagan.target_left = Math16_Wrap(g_Player->left - 8);
            m_YuugenMagan.angle =
                (uint8_t)(Math16_Angle(
                              Math16_Wrap(400 - m_YuugenMagan.eyes[2].top + 28),
                              Math16_Wrap(
                                  m_YuugenMagan.target_left
                                  - m_YuugenMagan.eyes[2].left + 28))
                          - 16);
            m_YuugenMagan.angle_southeast =
                (uint8_t)(Math16_Angle(
                              Math16_Wrap(400 - m_YuugenMagan.eyes[3].top + 28),
                              Math16_Wrap(
                                  m_YuugenMagan.target_left
                                  - m_YuugenMagan.eyes[3].left + 28))
                          + 16);
        }
        if (m_YuugenMagan.status.frame % 8 == 0) {
            M_FireMissiles(assets, miko);
        }
        if (m_YuugenMagan.status.frame == 200) {
            m_YuugenMagan.subphase++;
            m_YuugenMagan.pattern_state = 0;
        }
    }
    if (m_YuugenMagan.subphase % 4 == 2) {
        if (m_YuugenMagan.status.frame % 8 == 1) {
            m_YuugenMagan.pattern_state =
                Math16_Wrap(m_YuugenMagan.pattern_state + 1);
            if (clock) {
                const int16_t delta = m_YuugenMagan.subphase == 2 ? -2 : 2;
                m_YuugenMagan.angle = (uint8_t)(m_YuugenMagan.angle + delta);
                m_YuugenMagan.angle_southeast =
                    (uint8_t)(m_YuugenMagan.angle_southeast + delta);
            } else {
                m_YuugenMagan.angle = (uint8_t)(m_YuugenMagan.angle - 2);
                m_YuugenMagan.angle_southeast =
                    (uint8_t)(m_YuugenMagan.angle_southeast + 2);
            }
            M_FireMissiles(assets, miko);
            if (m_YuugenMagan.pattern_state > 10) {
                m_YuugenMagan.subphase++;
                m_YuugenMagan.pattern_state = 0;
            }
        }
    } else if (
        m_YuugenMagan.subphase % 4 == 3
        && m_YuugenMagan.status.frame % 8 == 1) {
        m_YuugenMagan.pattern_state =
            Math16_Wrap(m_YuugenMagan.pattern_state + 1);
        if (clock) {
            const int16_t delta = m_YuugenMagan.subphase == 3 ? 3 : -3;
            m_YuugenMagan.angle = (uint8_t)(m_YuugenMagan.angle + delta);
            m_YuugenMagan.angle_southeast =
                (uint8_t)(m_YuugenMagan.angle_southeast + delta);
        } else if (m_YuugenMagan.subphase == 3) {
            m_YuugenMagan.angle = (uint8_t)(m_YuugenMagan.angle + 4);
        } else if (m_YuugenMagan.subphase == 7) {
            m_YuugenMagan.angle_southeast =
                (uint8_t)(m_YuugenMagan.angle_southeast - 4);
        } else if (m_YuugenMagan.subphase == 11) {
            m_YuugenMagan.angle = (uint8_t)(m_YuugenMagan.angle + 2);
            m_YuugenMagan.angle_southeast =
                (uint8_t)(m_YuugenMagan.angle_southeast - 2);
        }
        M_FireMissiles(assets, miko);
        if (m_YuugenMagan.pattern_state > 10) {
            m_YuugenMagan.subphase = 0;
            m_YuugenMagan.pattern_state = 0;
            m_YuugenMagan.status.frame = 0;
            m_YuugenMagan.iterations = M_Byte(m_YuugenMagan.iterations + 1);
        }
    }
}

static void M_Spray(
    const YUUGEN_MAGAN_ASSETS *const assets, const PTN *const miko)
{
    m_YuugenMagan.pattern_state = Math16_Wrap(m_YuugenMagan.pattern_state + 1);
    m_YuugenMagan.angle--;
    M_Lock(assets, miko, 3);
    M_Track(assets, miko, 3);
    if (m_YuugenMagan.status.frame == 100 && m_YuugenMagan.subphase == 0) {
        m_YuugenMagan.pattern_state = 0;
        m_YuugenMagan.subphase = 1;
    }
    if (m_YuugenMagan.subphase == 1) {
        if (m_YuugenMagan.pattern_state % m_YuugenMagan.pattern_interval == 0) {
            M_Single(
                assets, miko, 0, (uint8_t)(128 - m_YuugenMagan.angle),
                PELLET_REGULAR);
            M_Single(assets, miko, 1, m_YuugenMagan.angle, PELLET_REGULAR);
        }
        if (m_YuugenMagan.pattern_state / 5 >= 36) {
            m_YuugenMagan.subphase = 2;
            m_YuugenMagan.status.frame = 0;
        }
    }
    if (m_YuugenMagan.subphase == 2 && m_YuugenMagan.status.frame > 50) {
        m_YuugenMagan.pattern_state = -15;
        m_YuugenMagan.subphase = 3;
        m_YuugenMagan.angle = 128;
    }
    if (m_YuugenMagan.subphase == 3) {
        if (m_YuugenMagan.pattern_state % m_YuugenMagan.pattern_interval == 0) {
            M_Single(
                assets, miko, 0, (uint8_t)(128 - m_YuugenMagan.angle),
                PELLET_FALL_STRAIGHT_FROM_TOP_THEN_REGULAR);
            M_Single(
                assets, miko, 1, m_YuugenMagan.angle,
                PELLET_FALL_STRAIGHT_FROM_TOP_THEN_REGULAR);
        }
        if (m_YuugenMagan.pattern_state / 5 >= 20) {
            m_YuugenMagan.subphase = 0;
            m_YuugenMagan.status.frame = 0;
            m_YuugenMagan.iterations = M_Byte(m_YuugenMagan.iterations + 1);
            m_YuugenMagan.angle = 0;
        }
    }
}

static void M_Laser(
    const YUUGEN_MAGAN_ASSETS *const assets, const PTN *const miko,
    const bool left, const bool restore_only)
{
    const int16_t x = Math16_Wrap(m_YuugenMagan.eyes[4].left + 28);
    const int16_t y = Math16_Wrap(m_YuugenMagan.eyes[4].top + 28);
    const int16_t end = left //
        ? Math16_Wrap(640 - m_YuugenMagan.pattern_state)
        : m_YuugenMagan.pattern_state;
    if (restore_only) {
        LineBullets_Erase(x, y, end, 400);
    } else {
        LineBullets_Erase(x, y, Math16_Wrap(end - (left ? -16 : 16)), 400);
        LineBullets_PutPatternedAndHitTest(x, y, end, 400, 7, 0xe0);
    }
}

static void M_Lasers(
    const YUUGEN_MAGAN_ASSETS *const assets, const PTN *const miko)
{
    M_Lock(assets, miko, 16);
    if (m_YuugenMagan.status.frame >= 30 && m_YuugenMagan.subphase % 2 == 0) {
        m_YuugenMagan.eyes[4].image = 1;
    }
    const int16_t iteration = m_YuugenMagan.subphase / 2;
    if (!((m_YuugenMagan.status.frame == 40 && m_YuugenMagan.subphase % 2 == 0)
          || m_YuugenMagan.subphase % 2 == 1)
        || iteration > 2) {
        return;
    }
    if (m_YuugenMagan.subphase % 2 == 0) {
        m_YuugenMagan.subphase++;
        m_YuugenMagan.pentagram.angle = 0;
        if (iteration != 0) {
            m_YuugenMagan.pattern_state = 0;
        }
    }
    if (m_YuugenMagan.status.frame % 4 != 1) {
        return;
    }
    if (iteration == 2) {
        m_YuugenMagan.eyes[4].image = 6;
        M_Laser(assets, miko, false, false);
        M_Laser(assets, miko, true, false);
        if (m_YuugenMagan.pattern_state >= 288) {
            M_Laser(assets, miko, false, true);
            M_Laser(assets, miko, true, true);
            m_YuugenMagan.subphase = 6;
            m_YuugenMagan.status.frame = 0;
            m_YuugenMagan.pattern_state = 0;
            if (g_Session->settings.difficulty == DIFFICULTY_HARD) {
                M_Group(
                    assets, miko, 4, PELLET_GROUP_THREE_NARROW_AIMED, 3, true);
            }
            if (g_Session->settings.difficulty == DIFFICULTY_LUNATIC) {
                M_Group(
                    assets, miko, 4, PELLET_GROUP_FIVE_NARROW_AIMED, 4, true);
            }
        }
    } else {
        m_YuugenMagan.eyes[4].image = m_YuugenMagan.pattern_state <= 256 //
            ? (iteration == 1 ? 5 : 4)
            : m_YuugenMagan.pattern_state >= 384 //
                ? (iteration == 1 ? 4 : 5)
                : 3;
        M_Laser(assets, miko, iteration == 1, false);
        if (m_YuugenMagan.pattern_state >= 592) {
            M_Laser(assets, miko, iteration == 1, true);
            m_YuugenMagan.subphase = (int16_t)((iteration + 1) * 2);
            m_YuugenMagan.status.frame = 0;
            m_YuugenMagan.pattern_state = 0;
            if (g_Session->settings.difficulty > DIFFICULTY_NORMAL) {
                M_Group(
                    assets, miko, 4, PELLET_GROUP_THREE_NARROW_AIMED, 3, true);
            }
        }
    }
    m_YuugenMagan.pattern_state = Math16_Wrap(m_YuugenMagan.pattern_state + 16);
}

static MATH16_VECTOR M_ShrinkPoint(const int32_t i, const int16_t distance)
{
    int16_t x = Math16_Wrap(m_YuugenMagan.eyes[i].left + 28);
    int16_t y = Math16_Wrap(m_YuugenMagan.eyes[i].top + 28);
    if (i == 0) {
        x = Math16_Wrap(x + distance);
    } else if (i == 1) {
        x = Math16_Wrap(x - distance);
    } else if (i == 2) {
        x = Math16_Wrap(x + distance / 3);
    } else if (i == 3) {
        x = Math16_Wrap(x - distance / 3);
    }
    y = Math16_Wrap(y + distance / (i < 2 ? 3 : 2));
    return (MATH16_VECTOR) { x, y };
}

static void M_Shrink(
    const YUUGEN_MAGAN_ASSETS *const assets, const PTN *const miko,
    const int16_t distance, const bool restore)
{
    const int32_t order[] = { 4, 2, 1, 0, 3, 4 };
    for (int32_t i = 0; i < 5; i++) {
        const MATH16_VECTOR a = M_ShrinkPoint(order[i], distance);
        const MATH16_VECTOR z = M_ShrinkPoint(order[i + 1], distance);
        if (restore) {
            LineBullets_Erase(a.x, a.y, z.x, z.y);
        } else {
            LineBullets_PutAndHitTest(a.x, a.y, z.x, z.y, 7);
        }
    }
}

static void M_Star(
    const YUUGEN_MAGAN_ASSETS *const assets, const PTN *const miko,
    const bool restore)
{
    const int32_t order[] = { 0, 2, 4, 1, 3, 0 };
    const YUUGEN_MAGAN_PENTAGRAM *const p = &m_YuugenMagan.pentagram;
    for (int32_t i = 0; i < 5; i++) {
        const int32_t a = order[i];
        const int32_t z = order[i + 1];
        if (restore) {
            LineBullets_Erase(p->x[a], p->y[a], p->x[z], p->y[z]);
        } else {
            LineBullets_PutAndHitTest(p->x[a], p->y[a], p->x[z], p->y[z], 7);
        }
    }
}

static void M_Corners(const int16_t angle)
{
    for (int32_t i = 0; i < 5; i++) {
        m_YuugenMagan.pentagram.x[i] = Math16_PolarX(
            m_YuugenMagan.pentagram.center.x, m_YuugenMagan.pentagram.radius,
            angle + i * 51);
        m_YuugenMagan.pentagram.y[i] = Math16_PolarY(
            m_YuugenMagan.pentagram.center.y, m_YuugenMagan.pentagram.radius,
            angle + i * 51);
    }
}

static void M_Regular(
    const YUUGEN_MAGAN_ASSETS *const assets, const PTN *const miko,
    const int16_t angle)
{
    M_Star(assets, miko, true);
    M_Corners(angle);
    M_Star(assets, miko, false);
}

static void M_EnterStarRise(
    const YUUGEN_MAGAN_ASSETS *const assets, const PTN *const miko)
{
    M_Next(YUUGEN_MAGAN_PHASE_STAR_RISE);
    m_YuugenMagan.subphase = 0;
    m_YuugenMagan.iterations = 1;
    m_YuugenMagan.pattern_state = 0;
    m_YuugenMagan.pentagram.center.y =
        Math16_Wrap(m_YuugenMagan.pentagram.y[0] + 64);
    m_YuugenMagan.pentagram.center.x = m_YuugenMagan.pentagram.x[0];
    m_YuugenMagan.pentagram.radius = 64;
    M_Corners(0);
    m_YuugenMagan.pentagram.y[1] = m_YuugenMagan.pentagram.y[4];
    m_YuugenMagan.pattern_interval = Boss_ByDifficulty(24, 14, 10, 8);
}

static void M_SpawnStar(
    const YUUGEN_MAGAN_ASSETS *const assets, const PTN *const miko)
{
    M_Lock(assets, miko, 31);
    M_Track(assets, miko, 31);
    if (m_YuugenMagan.status.frame == 100 || m_YuugenMagan.subphase == 1) {
        if (m_YuugenMagan.subphase == 0) {
            m_YuugenMagan.subphase = 1;
            m_YuugenMagan.target_left = g_Player->left;
        }
        M_Shrink(assets, miko, 0, false);
        if (m_YuugenMagan.status.frame == 140) {
            m_YuugenMagan.subphase = 2;
            m_YuugenMagan.pattern_state = 0;
        }
    }
    if (m_YuugenMagan.subphase == 2 && m_YuugenMagan.status.frame % 4 == 1) {
        M_Shrink(assets, miko, m_YuugenMagan.pattern_state, true);
        m_YuugenMagan.pattern_state =
            Math16_Wrap(m_YuugenMagan.pattern_state + 8);
        M_Shrink(assets, miko, m_YuugenMagan.pattern_state, false);
        if (m_YuugenMagan.pattern_state > 160) {
            const int32_t order[] = { 4, 2, 1, 0, 3 };
            for (int32_t i = 0; i < 5; i++) {
                const MATH16_VECTOR point =
                    M_ShrinkPoint(order[i], m_YuugenMagan.pattern_state);
                m_YuugenMagan.pentagram.x[i] = point.x;
                m_YuugenMagan.pentagram.y[i] = point.y;
            }
            m_YuugenMagan.subphase = 3;
        }
    }
}

static void M_Spin(const bool clockwise)
{
    const int16_t delta = Math16_Wrap(m_YuugenMagan.status.frame / 64 + 2);
    m_YuugenMagan.pentagram.angle = Math16_Wrap(
        m_YuugenMagan.pentagram.angle + (clockwise ? delta : -delta));
}

static void M_Aim(
    const YUUGEN_MAGAN_ASSETS *const assets, const PTN *const miko)
{
    m_YuugenMagan.pentagram.velocity = Math16_Aim(
        m_YuugenMagan.pentagram.center, (MATH16_VECTOR) { g_Player->left, 400 },
        4, 0);
}

static void M_Back(
    const YUUGEN_MAGAN_ASSETS *const assets, const PTN *const miko,
    const int16_t phase)
{
    m_YuugenMagan.pentagram.phase = phase;
    M_Next(YUUGEN_MAGAN_PHASE_TO_STAR);
    m_YuugenMagan.subphase = 3;
    m_YuugenMagan.iterations = 3;
    m_YuugenMagan.pattern_state = 0;
    M_Star(assets, miko, true);
}

static bool M_SlamStar(
    const YUUGEN_MAGAN_ASSETS *const assets, const PTN *const miko,
    const int16_t threshold)
{
    if (m_YuugenMagan.status.frame % 4 == 0) {
        if (m_YuugenMagan.pentagram.center.y < 400 - threshold) {
            M_Aim(assets, miko);
        }
        M_Spin(true);
        m_YuugenMagan.pentagram.center.x = Math16_Wrap(
            m_YuugenMagan.pentagram.center.x
            + m_YuugenMagan.pentagram.velocity.x);
        m_YuugenMagan.pentagram.center.y = Math16_Wrap(
            m_YuugenMagan.pentagram.center.y
            + m_YuugenMagan.pentagram.velocity.y);
        M_Regular(assets, miko, m_YuugenMagan.pentagram.angle);
    }
    return m_YuugenMagan.pentagram.center.y >= 420;
}

static void M_AttackStar(
    const YUUGEN_MAGAN_ASSETS *const assets, const PTN *const miko)
{
    m_YuugenMagan.pattern_state = Math16_Wrap(m_YuugenMagan.pattern_state + 1);
    M_Lock(assets, miko, (uint8_t)m_YuugenMagan.iterations);
    if (m_YuugenMagan.hit.invincible && m_YuugenMagan.after_hit_frame == 0) {
        m_YuugenMagan.iterations = M_Byte(m_YuugenMagan.iterations * 2);
        m_YuugenMagan.after_hit_frame = 1;
        if (m_YuugenMagan.iterations == 32) {
            m_YuugenMagan.iterations = 1;
        }
    } else if (m_YuugenMagan.after_hit_frame > 0) {
        M_Toggle(
            assets, miko,
            m_YuugenMagan.iterations == 1
                ? 16
                : (uint8_t)(m_YuugenMagan.iterations >> 1),
            (uint8_t)m_YuugenMagan.iterations, 3, 3,
            &m_YuugenMagan.after_hit_frame);
        if (m_YuugenMagan.after_hit_frame >= 70) {
            m_YuugenMagan.after_hit_frame = 0;
            m_YuugenMagan.pattern_state = 0;
        }
    } else {
        M_Track(assets, miko, (uint8_t)m_YuugenMagan.iterations);
    }
    YUUGEN_MAGAN_PENTAGRAM *const p = &m_YuugenMagan.pentagram;
    if (m_YuugenMagan.subphase == 0
        && m_YuugenMagan.status.frame % m_YuugenMagan.pattern_interval == 0
        && p->phase != YUUGEN_MAGAN_STAR_SLAM
        && p->phase != YUUGEN_MAGAN_STAR_GROWN_SLAM) {
        for (int32_t i = 0; i < 5; i++) {
            m_YuugenMagan.angle = Math16_Angle(
                Math16_Wrap(p->y[i] - p->center.y),
                Math16_Wrap(p->x[i] - p->center.x));
            Pellets_AddSingle(
                g_Session->settings.difficulty, p->x[i], p->y[i],
                m_YuugenMagan.angle, 48, PELLET_REGULAR, 0, 0, 0);
        }
    }
    if (m_YuugenMagan.status.frame == 100
        && (p->phase == YUUGEN_MAGAN_STAR_WAIT
            || p->phase == YUUGEN_MAGAN_STAR_RETURN)) {
        p->phase++;
        m_YuugenMagan.status.frame = 0;
    }
    if (p->phase == YUUGEN_MAGAN_STAR_SPIN_1
        || p->phase == YUUGEN_MAGAN_STAR_SPIN_2
        || p->phase == YUUGEN_MAGAN_STAR_SPIN_3) {
        if (m_YuugenMagan.status.frame % 4 == 0) {
            M_Spin(true);
            M_Regular(assets, miko, p->angle);
        }
        if (m_YuugenMagan.status.frame >= 200) {
            p->phase++;
            m_YuugenMagan.status.frame = 0;
        }
    }
    if (p->phase == YUUGEN_MAGAN_STAR_REVERSE_1
        || p->phase == YUUGEN_MAGAN_STAR_REVERSE_2) {
        if (m_YuugenMagan.status.frame % 4 == 0) {
            M_Spin(false);
            M_Regular(assets, miko, p->angle);
        }
        if (m_YuugenMagan.status.frame >= 200) {
            p->phase++;
            m_YuugenMagan.status.frame = 0;
            M_Aim(assets, miko);
        }
    } else if (p->phase == YUUGEN_MAGAN_STAR_SLAM) {
        if (M_SlamStar(assets, miko, 100)) {
            M_Back(assets, miko, YUUGEN_MAGAN_STAR_RETURN);
        }
    } else if (p->phase == YUUGEN_MAGAN_STAR_GROW) {
        if (m_YuugenMagan.status.frame % 4 == 0) {
            p->radius = Math16_Wrap(p->radius + 1);
            M_Spin(true);
            M_Regular(assets, miko, p->angle);
        }
        if (m_YuugenMagan.status.frame >= 200) {
            p->phase = YUUGEN_MAGAN_STAR_GROWN_SLAM;
            m_YuugenMagan.status.frame = 0;
            M_Aim(assets, miko);
        }
    }
    if (p->phase == YUUGEN_MAGAN_STAR_GROWN_SLAM
        && M_SlamStar(assets, miko, 140)) {
        M_Back(assets, miko, YUUGEN_MAGAN_STAR_WAIT);
    }
}

static bool M_Death(
    const YUUGEN_MAGAN_ASSETS *const assets, const PTN *const miko)
{
    if (!BossDefeat_Resume(
            &m_YuugenMagan.defeat, &m_YuugenMagan.post_defeat, miko,
            &g_Orb->top)) {
        return false;
    }
    StageGroup_Activate(&assets->next_group);
    if (m_YuugenMagan.status.phase == YUUGEN_MAGAN_PHASE_STAR_SPAWN
        && !m_YuugenMagan.hit.invincible) {
        M_EnterStarRise(assets, miko);
    }
    m_YuugenMagan.defeating = false;
    m_YuugenMagan.finished = true;
    return true;
}

static bool M_Update(const void *const data, const BOSS_CONTEXT *const ctx)
{
    const YUUGEN_MAGAN_ASSETS *const assets = data;
    const PTN *const miko = ctx->miko;
    if (m_YuugenMagan.finished) {
        return true;
    }
    if (m_YuugenMagan.defeating) {
        return M_Death(assets, miko);
    }
    Missiles_UpdateAndRender(
        (uint16_t)g_Session->frame_rand, &assets->missiles);
    if (m_YuugenMagan.status.phase == YUUGEN_MAGAN_PHASE_ENTRANCE) {
        M_Entrance(assets, miko);
    } else if (m_YuugenMagan.status.phase == YUUGEN_MAGAN_PHASE_LATERAL) {
        M_Common();
        M_Lateral(assets, miko);
        M_Hit(assets, miko);
        if (m_YuugenMagan.status.hp <= 15
            || m_YuugenMagan.status.frame > 1100) {
            M_Next(YUUGEN_MAGAN_PHASE_TO_MISSILES);
        }
    } else if (
        m_YuugenMagan.status.phase == YUUGEN_MAGAN_PHASE_TO_MISSILES
        || m_YuugenMagan.status.phase == YUUGEN_MAGAN_PHASE_TO_SPRAY
        || m_YuugenMagan.status.phase == YUUGEN_MAGAN_PHASE_TO_MISSILES_CLOCK
        || m_YuugenMagan.status.phase == YUUGEN_MAGAN_PHASE_TO_LASERS
        || m_YuugenMagan.status.phase == YUUGEN_MAGAN_PHASE_TO_STAR) {
        switch (m_YuugenMagan.status.phase) {
        case YUUGEN_MAGAN_PHASE_TO_MISSILES:
            M_Toggle(assets, miko, 3, 12, 0, 2, &m_YuugenMagan.status.frame);
            break;
        case YUUGEN_MAGAN_PHASE_TO_SPRAY:
            M_Toggle(assets, miko, 12, 3, 1, 0, &m_YuugenMagan.status.frame);
            break;
        case YUUGEN_MAGAN_PHASE_TO_MISSILES_CLOCK:
            M_Toggle(assets, miko, 3, 12, 0, 3, &m_YuugenMagan.status.frame);
            break;
        case YUUGEN_MAGAN_PHASE_TO_LASERS:
            M_Toggle(assets, miko, 12, 16, 2, 1, &m_YuugenMagan.status.frame);
            break;
        case YUUGEN_MAGAN_PHASE_TO_STAR:
            M_Toggle(
                assets, miko, 0, 31, m_YuugenMagan.subphase,
                m_YuugenMagan.iterations, &m_YuugenMagan.status.frame);
            break;
        }
        if (m_YuugenMagan.status.frame >= 70) {
            const int8_t previous = m_YuugenMagan.status.phase;
            M_Next((int8_t)(previous + 1));
            m_YuugenMagan.subphase = 0;
            if (previous != YUUGEN_MAGAN_PHASE_TO_LASERS) {
                m_YuugenMagan.iterations =
                    previous == YUUGEN_MAGAN_PHASE_TO_STAR ? 31 : 0;
            }
            m_YuugenMagan.pattern_state = 0;
            if (previous == YUUGEN_MAGAN_PHASE_TO_MISSILES) {
                m_YuugenMagan.pattern_interval =
                    Boss_ByDifficulty(8, 12, 16, 20);
            } else if (previous == YUUGEN_MAGAN_PHASE_TO_SPRAY) {
                m_YuugenMagan.pattern_interval = Boss_ByDifficulty(12, 8, 4, 2);
                m_YuugenMagan.angle = 0;
            } else if (previous == YUUGEN_MAGAN_PHASE_TO_MISSILES_CLOCK) {
                m_YuugenMagan.pattern_interval =
                    Boss_ByDifficulty(10, 16, 20, 24);
                m_YuugenMagan.pentagram.angle = 0;
            } else {
                m_YuugenMagan.pentagram.angle = 0;
            }
            M_Snap(assets, miko);
        }
    } else if (
        m_YuugenMagan.status.phase == YUUGEN_MAGAN_PHASE_MISSILES
        || m_YuugenMagan.status.phase == YUUGEN_MAGAN_PHASE_MISSILES_CLOCK) {
        M_Common();
        M_Missiles(
            assets, miko,
            m_YuugenMagan.status.phase == YUUGEN_MAGAN_PHASE_MISSILES_CLOCK);
        M_Hit(assets, miko);
        const int16_t threshold =
            m_YuugenMagan.status.phase == YUUGEN_MAGAN_PHASE_MISSILES ? 12 : 8;
        if (m_YuugenMagan.status.hp <= threshold
            || m_YuugenMagan.iterations >= 5) {
            M_Next((int8_t)(m_YuugenMagan.status.phase + 1));
        }
    } else if (m_YuugenMagan.status.phase == YUUGEN_MAGAN_PHASE_SPRAY) {
        M_Common();
        M_Spray(assets, miko);
        M_Hit(assets, miko);
        if (m_YuugenMagan.status.hp <= 10 || m_YuugenMagan.iterations > 4) {
            M_Next(YUUGEN_MAGAN_PHASE_TO_MISSILES_CLOCK);
        }
    } else if (m_YuugenMagan.status.phase == YUUGEN_MAGAN_PHASE_LASERS) {
        M_Common();
        M_Lasers(assets, miko);
        M_Hit(assets, miko);
        if (m_YuugenMagan.status.hp <= 2 || m_YuugenMagan.subphase == 6) {
            M_Next(YUUGEN_MAGAN_PHASE_TO_STAR);
            m_YuugenMagan.subphase = 1;
            m_YuugenMagan.iterations = 0;
            m_YuugenMagan.pentagram.phase = YUUGEN_MAGAN_STAR_WAIT;
        }
    } else if (
        m_YuugenMagan.status.phase == YUUGEN_MAGAN_PHASE_STAR_SPAWN
        || m_YuugenMagan.status.phase == YUUGEN_MAGAN_PHASE_STAR_ATTACK) {
        const bool attack =
            m_YuugenMagan.status.phase == YUUGEN_MAGAN_PHASE_STAR_ATTACK;
        M_Common();
        if (m_YuugenMagan.status.phase == YUUGEN_MAGAN_PHASE_STAR_SPAWN) {
            M_SpawnStar(assets, miko);
        } else {
            M_AttackStar(assets, miko);
        }
        M_Hit(assets, miko);
        if (m_YuugenMagan.status.hp <= 0) {
            Audio_FadeSong();
            Pellets_EraseAndResetMoving();
            if (attack) {
                Missiles_Reset();
            }
            ShootoutLasers_EraseAndReset(5);
            BossDefeat_Begin(&m_YuugenMagan.defeat, BOSS_DEFEAT_REGULAR);
            m_YuugenMagan.defeating = true;
            return M_Death(assets, miko);
        }
        if (m_YuugenMagan.status.phase == YUUGEN_MAGAN_PHASE_STAR_SPAWN
            && m_YuugenMagan.subphase == 3 && !m_YuugenMagan.hit.invincible) {
            M_EnterStarRise(assets, miko);
        }
    } else if (m_YuugenMagan.status.phase == YUUGEN_MAGAN_PHASE_STAR_RISE) {
        m_YuugenMagan.hit.frame = Math16_Wrap(m_YuugenMagan.hit.frame + 1);
        M_Toggle(assets, miko, 30, 1, 1, 0, &m_YuugenMagan.status.frame);
        if (m_YuugenMagan.hit.frame % 4 == 0) {
            m_YuugenMagan.pentagram.center.y =
                Math16_Wrap(m_YuugenMagan.pentagram.center.y - 3);
            M_Regular(assets, miko, 192);
        }
        if (m_YuugenMagan.status.frame >= 70) {
            M_Next(YUUGEN_MAGAN_PHASE_STAR_ATTACK);
            m_YuugenMagan.subphase = 0;
            m_YuugenMagan.iterations = 1;
            m_YuugenMagan.pattern_state = 0;
            m_YuugenMagan.pentagram.angle = 0;
            m_YuugenMagan.after_hit_frame = 0;
            M_Snap(assets, miko);
        }
    }
    return true;
}

static const PI_IMAGE *M_StageBackground(const void *const data)
{
    const YUUGEN_MAGAN_ASSETS *const assets = data;
    return &assets->background;
}

const BOSS_STRATEGY g_BossYuugenMagan = {
    .assets_size = sizeof(YUUGEN_MAGAN_ASSETS),
    .load_assets = M_LoadAssets,
    .init = M_Init,
    .setup = M_Setup,
    .update = M_Update,
    .background = M_StageBackground,
    .song = 8,
};
