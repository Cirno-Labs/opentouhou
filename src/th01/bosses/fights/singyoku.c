#include "th01/audio.h"
#include "th01/bosses/boss.h"
#include "th01/bosses/defeat.h"
#include "th01/bosses/entity.h"
#include "th01/bosses/hit.h"
#include "th01/bosses/strategy.h"
#include "th01/display/palette.h"
#include "th01/display/sprite.h"
#include "th01/hud_hp.h"
#include "th01/particles.h"
#include "th01/pellets.h"
#include "th01/player.h"
#include "th01/rng.h"
#include "th01/scene.h"
#include "th01/session.h"
#include "th01/wait.h"

#include "core/base/assert.h"
#include "pc98/zun/master_rng.h"
#include "pc98/zun/math16.h"
#include "pc98/zun/pi.h"

#include <string.h>

typedef struct {
    BOS sphere;
    BOS flash;
    BOS person;
    PI_IMAGE background;
    PALETTE palette;
} SINGYOKU_ASSETS;

typedef enum {
    SINGYOKU_IDLE,
    SINGYOKU_ENTRANCE,
    SINGYOKU_ENTRANCE_DELAY,
    SINGYOKU_DEFEAT,
    SINGYOKU_ROUTE,
    SINGYOKU_FINISHED,
} SINGYOKU_PENDING;

typedef enum {
    SINGYOKU_PHASE_START = 0,
    SINGYOKU_PHASE_SPHERE = 1,
    SINGYOKU_PHASE_TRANSFORMS = 2,
    SINGYOKU_PHASE_DEFEATED = 8,
} SINGYOKU_PHASE;

typedef struct {
    BOSS_ENTITY sphere;
    BOSS_ENTITY flash;
    BOSS_ENTITY person;
    BOSS_HIT hit;
    PALETTE boss_palette;
    PALETTE post_defeat;
    BOSS_DEFEAT defeat;
    BOSS_STATE status;
    int16_t pattern;
    int16_t pattern_state;
    int16_t velocity_x;
    int16_t velocity_y;
    int16_t rotation_interval;
    uint8_t angle;
    int8_t direction;
    bool hp_bar_filled;
    SINGYOKU_PENDING pending;
} SINGYOKU;

typedef enum {
    SINGYOKU_FIRE_NONE,
    SINGYOKU_FIRE_DOWN,
    SINGYOKU_FIRE_SLING,
} SINGYOKU_FIRE;

static SINGYOKU m_Singyoku;

static void M_Put(const BOSS_ENTITY *const entity, const int16_t image)
{
    BossEntity_RestorePut(
        entity, m_Singyoku.sphere.left, m_Singyoku.sphere.top, image);
}

static void M_Rotate(const int16_t interval, const int16_t delta)
{
    if (m_Singyoku.status.frame % interval != 0) {
        return;
    }
    const uint8_t bits = (uint8_t)(m_Singyoku.sphere.image + delta);
    int16_t image = bits < 128 ? bits : (int16_t)bits - 256;
    if (image > 7) {
        image = 0;
    } else if (image < 0) {
        image = 7;
    }
    m_Singyoku.sphere.image = image;
    M_Put(&m_Singyoku.sphere, image);
}

static void M_Accelerate(const int16_t delta)
{
    if (m_Singyoku.status.frame < 50) {
        m_Singyoku.sphere.image = 0;
        if (m_Singyoku.status.frame % 4 == 0) {
            M_Put(&m_Singyoku.sphere, 0);
        }
        return;
    }
    if (m_Singyoku.status.frame == 50) {
        Audio_PlayEffect(SOUND_EFFECT_TELEGRAPH);
    }
    if (m_Singyoku.status.frame < 100 && m_Singyoku.status.frame % 4 == 0) {
        M_Put(&m_Singyoku.sphere, m_Singyoku.sphere.image);
        if (m_Singyoku.status.frame == 60 || m_Singyoku.status.frame == 68
            || m_Singyoku.status.frame > 82) {
            M_Rotate(1, delta);
        }
    }
}

static void M_Move(const int16_t dx, const int16_t dy)
{
    BOSS_ENTITY *const e = &m_Singyoku.sphere;
    if (dy < 0) {
        Sprite_Restore16(
            e->left, Math16_Wrap(e->top + dy + 96), 96, Math16_Wrap(-dy));
    } else if (dy > 0) {
        Sprite_Restore16(e->left, e->top, 96, dy);
    }
    if (dx > 0) {
        Sprite_Restore16(e->left, e->top, 8, 96);
    } else if (dx < 0) {
        Sprite_Restore16(Math16_Wrap(e->left + 96 - dy), e->top, 8, 96);
    }
    e->top = Math16_Wrap(e->top + dy);
    e->left = Math16_Wrap(e->left + dx);
    if (e->left < 0) {
        e->left = 0;
    }
    if (e->left > 544) {
        e->left = 544;
    }
    if (m_Singyoku.status.frame % 2 == 0) {
        M_Rotate(1, 1);
    }
}

static void M_Add(
    const int16_t left, const int16_t top, const uint8_t angle,
    const int16_t speed, const PELLET_MOTION motion, const int16_t motion_speed)
{
    Pellets_AddSingle(
        g_Session->settings.difficulty, left, top, angle, speed, motion,
        motion_speed, 0, 0);
}

static void M_Half(void)
{
    if (m_Singyoku.status.frame == 10) {
        m_Singyoku.direction = MasterRng_Next(&g_Rng) % 2 == 1 ? 1 : -1;
    }
    if (m_Singyoku.status.frame < 100) {
        M_Accelerate(m_Singyoku.direction);
        return;
    }
    if (m_Singyoku.status.frame == 100) {
        m_Singyoku.pattern_state = Boss_ByDifficulty(10, 15, 20, 30);
        m_Singyoku.angle = m_Singyoku.direction == -1 ? 0 : 128;
    }
    if (m_Singyoku.status.frame < 160) {
        M_Rotate(m_Singyoku.direction, 1);
        if (m_Singyoku.status.frame % (60 / m_Singyoku.pattern_state) == 0) {
            M_Add(
                Math16_Wrap(m_Singyoku.sphere.left + 44),
                Math16_Wrap(m_Singyoku.sphere.top + 44), m_Singyoku.angle, 50,
                PELLET_REGULAR, 0);
            m_Singyoku.angle = (uint8_t)(m_Singyoku.angle
                                         - m_Singyoku.direction * 128
                                             / m_Singyoku.pattern_state);
        }
    } else {
        m_Singyoku.status.frame = 0;
    }
}

static void M_Slam(void)
{
    if (m_Singyoku.status.frame < 100) {
        M_Accelerate(1);
        return;
    }
    const PLAYER *const player = g_Player;
    if (m_Singyoku.status.frame == 100) {
        m_Singyoku.pattern_state = Boss_ByDifficulty(4, 4, 5, 6);
        const uint8_t angle = Math16_Angle(
            Math16_Wrap(368 - Math16_Wrap(m_Singyoku.sphere.top + 32)),
            Math16_Wrap(
                player->left - Math16_Wrap(m_Singyoku.sphere.left + 32)));
        m_Singyoku.velocity_x =
            Math16_PolarX(0, m_Singyoku.pattern_state, angle);
        m_Singyoku.velocity_y =
            Math16_PolarY(0, m_Singyoku.pattern_state, angle);
    }
    if (m_Singyoku.velocity_x != 999) {
        M_Move(m_Singyoku.velocity_x, m_Singyoku.velocity_y);
        if (m_Singyoku.sphere.top > 304) {
            m_Singyoku.velocity_x = 999;
            m_Singyoku.velocity_y = -4;
        }
    } else if (m_Singyoku.velocity_y == -4) {
        M_Move(0, m_Singyoku.velocity_y);
        if (m_Singyoku.sphere.top < 96) {
            m_Singyoku.velocity_y = 0;
        }
    } else {
        m_Singyoku.status.frame = 0;
    }
    if (!player->invincible && m_Singyoku.sphere.left <= player->left
        && Math16_Wrap(m_Singyoku.sphere.left + 64) >= player->left
        && m_Singyoku.sphere.top >= 272) {
        Player_Hit();
    }
}

static void M_FireMan(const SINGYOKU_FIRE fire)
{
    if (fire == SINGYOKU_FIRE_NONE) {
        return;
    }
    m_Singyoku.pattern_state = fire == SINGYOKU_FIRE_DOWN
        ? Boss_ByDifficulty(48, 54, 60, 66)
        : Boss_ByDifficulty(48, 64, 80, 96);
    for (int32_t i = 0; i < 10; i++) {
        if (fire == SINGYOKU_FIRE_DOWN) {
            const uint8_t angle = (uint8_t)(MasterRng_Next(&g_Rng) % 128);
            M_Add(
                Math16_Wrap(m_Singyoku.sphere.left + 44),
                Math16_Wrap(m_Singyoku.sphere.top + 44), angle,
                m_Singyoku.pattern_state, PELLET_REGULAR, 0);
        } else {
            const int16_t dx = (int16_t)(MasterRng_Next(&g_Rng) % 96);
            const int16_t dy = (int16_t)(MasterRng_Next(&g_Rng) % 96);
            M_Add(
                Math16_Wrap(m_Singyoku.sphere.left + dx),
                Math16_Wrap(m_Singyoku.sphere.top + dy), 0, 0,
                PELLET_SLING_AIMED, m_Singyoku.pattern_state);
        }
    }
}

static void M_Transform(const int16_t form, const SINGYOKU_FIRE fire)
{
    if (m_Singyoku.status.frame < 100) {
        M_Accelerate(1);
        return;
    }
    if (m_Singyoku.status.frame == 100 || m_Singyoku.status.frame == 250) {
        M_Put(&m_Singyoku.flash, 0);
    } else if (
        m_Singyoku.status.frame == 105 || m_Singyoku.status.frame == 110
        || m_Singyoku.status.frame == 240 || m_Singyoku.status.frame == 245) {
        M_Put(&m_Singyoku.flash, (int16_t)(1 + form));
    } else if (m_Singyoku.status.frame == 115) {
        M_Put(&m_Singyoku.person, (int16_t)(3 * form));
    } else if (m_Singyoku.status.frame == 135) {
        m_Singyoku.person.image = (int16_t)(1 + 3 * form);
        M_Put(&m_Singyoku.person, m_Singyoku.person.image);
        M_FireMan(fire);
    } else if (m_Singyoku.status.frame == 160) {
        m_Singyoku.person.image = (int16_t)(2 + 3 * form);
        M_Put(&m_Singyoku.person, form == 0 ? 2 : 4);
        M_FireMan(fire);
    } else if (m_Singyoku.status.frame == 185) {
        m_Singyoku.person.image = (int16_t)(3 * form);
        M_Put(&m_Singyoku.person, m_Singyoku.person.image);
        M_FireMan(fire);
    } else if (m_Singyoku.status.frame == 260) {
        M_Put(&m_Singyoku.sphere, 0);
        m_Singyoku.status.frame = 0;
    }
    if (m_Singyoku.status.frame > 135 && m_Singyoku.status.frame < 240
        && m_Singyoku.status.frame % 4 == 0) {
        M_Put(&m_Singyoku.person, m_Singyoku.person.image);
    }
}

static void M_Chase(void)
{
    M_Transform(0, SINGYOKU_FIRE_NONE);
    if (m_Singyoku.status.frame > 140 && m_Singyoku.status.frame <= 220
        && m_Singyoku.status.frame % 8 == 0) {
        const int16_t speed = Boss_ByDifficulty(55, 58, 62, 65);
        M_Add(
            Math16_Wrap(m_Singyoku.sphere.left + 44),
            Math16_Wrap(m_Singyoku.sphere.top + 44), 0xf0, 16, PELLET_CHASE,
            speed);
        M_Add(
            Math16_Wrap(m_Singyoku.sphere.left + 44),
            Math16_Wrap(m_Singyoku.sphere.top + 44), 0x90, 16, PELLET_CHASE,
            speed);
    }
}

static void M_Cross(void)
{
    M_Transform(0, SINGYOKU_FIRE_NONE);
    if (m_Singyoku.status.frame > 140 && m_Singyoku.status.frame % 8 == 0) {
        const int16_t speed = Boss_ByDifficulty(60, 70, 75, 80);
        M_Add(
            Math16_Wrap(m_Singyoku.sphere.left + 12),
            Math16_Wrap(m_Singyoku.sphere.top + 44), 0x30, speed,
            PELLET_REGULAR, 0);
        M_Add(
            Math16_Wrap(m_Singyoku.sphere.left + 84),
            Math16_Wrap(m_Singyoku.sphere.top + 44), 0x50, speed,
            PELLET_REGULAR, 0);
    }
}

static bool M_Entrance(void)
{
    while (true) {
        if (m_Singyoku.pending == SINGYOKU_ENTRANCE_DELAY) {
            if (!Wait_DelayReady(1)) {
                return false;
            }
            if (m_Singyoku.status.frame == 200) {
                m_Singyoku.status.phase = SINGYOKU_PHASE_SPHERE;
                m_Singyoku.pattern = 0;
                m_Singyoku.hit.invincible = false;
                m_Singyoku.status.frame = 0;
                m_Singyoku.hp_bar_filled = false;
                Palette_Set(&g_Palette, &m_Singyoku.boss_palette);
                Palette_SetStage(&g_Palette.saved);
                m_Singyoku.boss_palette = g_Palette.saved;
                m_Singyoku.sphere.orb_inactive = false;
                m_Singyoku.hit.frame = 0;
                m_Singyoku.pattern_state = Boss_ByDifficulty(70, 50, 30, 10);
                m_Singyoku.pending = SINGYOKU_IDLE;
                return true;
            }
            m_Singyoku.pending = SINGYOKU_ENTRANCE;
        }
        BossEntity_LockedMovePut(&m_Singyoku.sphere, 0, 0, 3, true);
        m_Singyoku.status.frame++;
        if (m_Singyoku.status.frame % m_Singyoku.rotation_interval == 0) {
            M_Rotate(1, 1);
            m_Singyoku.rotation_interval -= 2;
            if (m_Singyoku.rotation_interval <= 0) {
                m_Singyoku.rotation_interval = 1;
            }
        }
        if (m_Singyoku.status.frame % 20 == 0) {
            const int32_t colors[] = { 5, 9, 15 };
            for (int32_t component = 0; component < 3; component++) {
                for (int32_t i = 0; i < 3; i++) {
                    int8_t *const value =
                        &g_Palette.saved.colors[colors[i]][component];
                    if (*value < g_StagePalette.colors[colors[i]][component]) {
                        (*value)++;
                    }
                }
            }
            Palette_Set(&g_Palette, &g_Palette.saved);
        }
        m_Singyoku.pending = SINGYOKU_ENTRANCE_DELAY;
    }
}

// Runs again with SINGYOKU_ROUTE only after route selection popped.
static bool M_Death(const PTN *const miko)
{
    if (m_Singyoku.pending == SINGYOKU_DEFEAT) {
        if (!BossDefeat_Resume(
                &m_Singyoku.defeat, &m_Singyoku.post_defeat, miko,
                &m_Singyoku.sphere.top)) {
            return false;
        }
        m_Singyoku.pending = SINGYOKU_ROUTE;
        Scene_Notify(SCENE_EVENT_OPEN_ROUTE_SELECT);
        return false;
    }
    m_Singyoku.pending = SINGYOKU_FINISHED;
    return true;
}

static RESULT M_ValidateAssets(const SINGYOKU_ASSETS *const assets)
{
    const BOS *const banks[] = {
        &assets->sphere,
        &assets->flash,
        &assets->person,
    };
    const int32_t minimum[] = { 8, 3, 5 };
    for (int32_t i = 0; i < 3; i++) {
        FAIL_IF(
            banks[i]->pixels == nullptr || banks[i]->coverage == nullptr
                || banks[i]->width != 96 || banks[i]->height != 96
                || banks[i]->count < minimum[i] || banks[i]->count > 8,
            "Invalid SinGyoku sprite bank");
    }
    FAIL_IF(
        assets->background.width != VIDEO_WIDTH
            || assets->background.height != VIDEO_HEIGHT
            || assets->background.pixels == nullptr
            || !assets->background.has_palette,
        "Invalid SinGyoku background");
    return OK;
}

static RESULT M_LoadAssets(
    VFS *const vfs, const ALLOCATOR *const allocator, void *const data)
{
    SINGYOKU_ASSETS *const out = data;
    *out = (SINGYOKU_ASSETS) {};
    SINGYOKU_ASSETS loaded = {};
    MUST(Boss_LoadBos(vfs, "BOSS1.BOS", allocator, &loaded.sphere));
    MUST(Boss_LoadBos(vfs, "BOSS1_2.BOS", allocator, &loaded.flash));
    MUST(Boss_LoadBos(vfs, "BOSS1_3.BOS", allocator, &loaded.person));
    MUST(Boss_LoadBackground(vfs, "BOSS1.GRP", allocator, &loaded.background));
    MUST(M_ValidateAssets(&loaded));
    Palette_Import(&loaded.palette, loaded.background.palette);
    *out = loaded;
    return OK;
}

static void M_Init(void)
{
    memset(&m_Singyoku, 0, sizeof(m_Singyoku));
}

static void M_Setup(const void *const data, const BOSS_CONTEXT *const ctx)
{
    const SINGYOKU_ASSETS *const assets = data;
    Boss_Select(&m_Singyoku.status);
    ASSERT(
        m_Singyoku.pending == SINGYOKU_IDLE
        || m_Singyoku.pending == SINGYOKU_FINISHED);
    ASSERT(Result_Ignore(M_ValidateAssets(assets)));
    ASSERT(
        Result_Ignore(BossEntity_Bind(&m_Singyoku.sphere, 0, &assets->sphere)));
    ASSERT(
        Result_Ignore(BossEntity_Bind(&m_Singyoku.flash, 1, &assets->flash)));
    ASSERT(
        Result_Ignore(BossEntity_Bind(&m_Singyoku.person, 2, &assets->person)));
    m_Singyoku.post_defeat = assets->palette;
    Palette_SetStage(&m_Singyoku.post_defeat);
    Palette_Set(&g_Palette, &m_Singyoku.post_defeat);
    m_Singyoku.boss_palette = g_Palette.saved;
    Palette_Set(&g_Palette, &g_Palette.saved);
    BossEntity_SetPosition(
        &m_Singyoku.sphere, 640, 64, (BOSS_BOUNDS) { 0, 736, 64, 304 });
    BossEntity_SetOrbHitbox(&m_Singyoku.sphere, (BOSS_BOUNDS) { 8, 88, 8, 88 });
    m_Singyoku.sphere.orb_inactive = false;
    m_Singyoku.sphere.image = 0;
    m_Singyoku.status.hp = 8;
    HudHp_Begin(2, 6);
    m_Singyoku.status.phase = SINGYOKU_PHASE_START;
    m_Singyoku.pending = SINGYOKU_IDLE;
    Particles_Init();
}

static bool M_Update(const void *const data, const BOSS_CONTEXT *const ctx)
{
    const PTN *const miko = ctx->miko;
    if (m_Singyoku.pending == SINGYOKU_FINISHED) {
        return true;
    }
    if (m_Singyoku.pending == SINGYOKU_ENTRANCE
        || m_Singyoku.pending == SINGYOKU_ENTRANCE_DELAY) {
        return M_Entrance();
    }
    if (m_Singyoku.pending == SINGYOKU_DEFEAT
        || m_Singyoku.pending == SINGYOKU_ROUTE) {
        return M_Death(miko);
    }
    if (m_Singyoku.status.phase == SINGYOKU_PHASE_START) {
        m_Singyoku.sphere.left = 272;
        m_Singyoku.sphere.top = 96;
        Palette_SetColor(&g_Palette, 5, 0, 0, 0);
        Palette_SetColor(&g_Palette, 9, 0, 0, 0);
        Palette_SetColor(&g_Palette, 15, 0, 0, 0);
        m_Singyoku.rotation_interval = 18;
        m_Singyoku.status.frame = 0;
        m_Singyoku.pending = SINGYOKU_ENTRANCE;
        return M_Entrance();
    }
    if (m_Singyoku.status.phase == SINGYOKU_PHASE_SPHERE
        || m_Singyoku.status.phase == SINGYOKU_PHASE_TRANSFORMS) {
        if (m_Singyoku.status.phase == SINGYOKU_PHASE_SPHERE
            && !m_Singyoku.hp_bar_filled) {
            m_Singyoku.hp_bar_filled =
                HudHp_Increment(m_Singyoku.status.hp, m_Singyoku.hit.frame);
        }
        m_Singyoku.status.frame = Math16_Wrap(m_Singyoku.status.frame + 1);
        m_Singyoku.hit.frame = Math16_Wrap(m_Singyoku.hit.frame + 1);
        if (m_Singyoku.status.phase == SINGYOKU_PHASE_SPHERE) {
            if (m_Singyoku.pattern == 0) {
                M_Half();
            } else if (m_Singyoku.pattern == 1) {
                M_Slam();
            }
            if (m_Singyoku.status.frame == 0) {
                m_Singyoku.pattern = m_Singyoku.pattern == 1
                    ? 0
                    : Math16_Wrap(m_Singyoku.pattern + 1);
            }
        } else {
            switch (m_Singyoku.pattern) {
            case 0:
                M_Chase();
                break;
            case 1:
                M_Transform(1, SINGYOKU_FIRE_DOWN);
                break;
            case 2:
                M_Cross();
                break;
            case 3:
                M_Transform(1, SINGYOKU_FIRE_SLING);
                break;
            case 4:
                M_Slam();
                break;
            }
            if (m_Singyoku.status.frame == 0) {
                m_Singyoku.pattern = m_Singyoku.pattern == 4
                    ? (int16_t)(MasterRng_Next(&g_Rng) % 4)
                    : 4;
            }
        }
        const uint8_t flash[] = { 13 };
        BossHit_UpdateAndRender(
            &m_Singyoku.hit, &m_Singyoku.status.hp, &m_Singyoku.boss_palette,
            flash, 1, 3000, BossEntity_HitTestOrb(&m_Singyoku.sphere),
            (BOSS_SHOT_HITBOX) {
                Math16_Wrap(m_Singyoku.sphere.left + 16),
                Math16_Wrap(m_Singyoku.sphere.top + 32),
                96,
                48,
            });
        if (m_Singyoku.status.phase == SINGYOKU_PHASE_SPHERE
            && m_Singyoku.status.hp <= 6 && !m_Singyoku.hit.invincible
            && m_Singyoku.pattern != 1) {
            m_Singyoku.status.phase = SINGYOKU_PHASE_TRANSFORMS;
            m_Singyoku.pattern = 0;
            m_Singyoku.status.frame = 0;
            m_Singyoku.hit.frame = 0;
        } else if (
            m_Singyoku.status.phase == SINGYOKU_PHASE_TRANSFORMS
            && m_Singyoku.status.hp <= 0) {
            m_Singyoku.status.phase = SINGYOKU_PHASE_DEFEATED;
            Audio_PlayEffect(SOUND_EFFECT_MISS);
            m_Singyoku.status.frame = 0;
        }
    } else if (m_Singyoku.status.phase == SINGYOKU_PHASE_DEFEATED) {
        BossEntity_Put(
            &m_Singyoku.sphere, m_Singyoku.sphere.left, m_Singyoku.sphere.top,
            m_Singyoku.sphere.image);
        Audio_FadeSong();
        Pellets_EraseAndResetMoving();
        BossDefeat_Begin(&m_Singyoku.defeat, BOSS_DEFEAT_SINGYOKU);
        m_Singyoku.pending = SINGYOKU_DEFEAT;
        return M_Death(miko);
    }
    return true;
}

static const PI_IMAGE *M_StageBackground(const void *const data)
{
    const SINGYOKU_ASSETS *const assets = data;
    return &assets->background;
}

const BOSS_STRATEGY g_BossSingyoku = {
    .assets_size = sizeof(SINGYOKU_ASSETS),
    .load_assets = M_LoadAssets,
    .init = M_Init,
    .setup = M_Setup,
    .update = M_Update,
    .background = M_StageBackground,
    .update_on_life_begin = true,
    .song = 7,
};
