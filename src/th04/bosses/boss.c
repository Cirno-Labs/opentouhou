#include "th04/bosses/boss.h"

#include "th04/audio.h"
#include "th04/background.h"
#include "th04/bullets.h"
#include "th04/display/draw.h"
#include "th04/effects.h"
#include "th04/items.h"
#include "th04/player.h"
#include "th04/point_numbers.h"
#include "th04/score.h"
#include "th04/shots.h"

#include "core/base/assert.h"
#include "pc98/zun/palette.h"
#include "pc98/zun/random.h"

#include <stddef.h>
#include <string.h>

typedef struct {
    bool alive;
    uint8_t age;
    MATH16_VECTOR center;
    MATH16_VECTOR radius;
    MATH16_VECTOR delta;
    int8_t unused;
    uint8_t angle_offset;
} BOSS_BURST;

static_assert(sizeof(BOSS_STATE) == 24);
static_assert(sizeof(BOSS_RAY) == 26);
static_assert(sizeof(BOSS_ORB) == 26);
static_assert(sizeof(BOSS_BIT) == 26);
static_assert(sizeof(BOSS_CROSS) == 26);
static_assert(sizeof(BOSS_COLUMN) == 26);
static_assert(offsetof(BOSS_COLUMN, position) == 2);
static_assert(offsetof(BOSS_CROSS, velocity) == 10);
static_assert(offsetof(BOSS_CROSS, age) == 14);
static_assert(offsetof(BOSS_CROSS, filled_radius) == 16);
static_assert(offsetof(BOSS_CROSS, ring_distance) == 18);
static_assert(offsetof(BOSS_CROSS, hp) == 20);
static_assert(offsetof(BOSS_CROSS, damage) == 22);
static_assert(offsetof(BOSS_CROSS, speed) == 24);
static_assert(offsetof(BOSS_RAY, target) == 2);
static_assert(offsetof(BOSS_RAY, origin) == 6);
static_assert(offsetof(BOSS_RAY, velocity) == 10);
static_assert(offsetof(BOSS_ORB, center) == 2);
static_assert(offsetof(BOSS_ORB, origin) == 6);
static_assert(offsetof(BOSS_ORB, velocity) == 10);
static_assert(offsetof(BOSS_ORB, spin_time) == 14);
static_assert(offsetof(BOSS_ORB, distance) == 16);
static_assert(offsetof(BOSS_ORB, unknown) == 18);
static_assert(offsetof(BOSS_ORB, padding) == 20);
static_assert(offsetof(BOSS_ORB, move_speed) == 24);
static_assert(offsetof(BOSS_ORB, angle_speed) == 25);
static_assert(offsetof(BOSS_BIT, center) == 2);
static_assert(offsetof(BOSS_BIT, pattern) == 6);
static_assert(offsetof(BOSS_BIT, padding) == 8);
static_assert(offsetof(BOSS_BIT, distance) == 16);
static_assert(offsetof(BOSS_BIT, moveout_speed) == 18);
static_assert(offsetof(BOSS_BIT, hp) == 20);
static_assert(offsetof(BOSS_BIT, damage) == 22);
static_assert(offsetof(BOSS_BIT, unused) == 24);
static_assert(offsetof(BOSS_BIT, angle_speed) == 25);
static_assert(sizeof(BOSS_BURST) == 16);

static struct {
    BOSS view;
    BOSS_FIGHT fight;
    const BOSS_STRATEGY *strategy;
    const BOSS_ASSETS *assets;
    const SPRITE_BANK *backdrop;
    const TRANSITION_MASKS *masks;
    void (*fill_backdrop)(uint8_t color);
    BOSS_BURST small[2];
    BOSS_BURST big;
    int16_t big_frame;
    bool begun;
    bool active;
    bool failed;
    bool departing;
    bool suspended;
    bool sister_return_pending;
} m_Boss;

const BOSS *const g_Boss = &m_Boss.view;

static const BOSS_STRATEGY *const m_Strategies[] = {
    &g_BossOrange,
    &g_BossKurumi,
    &g_BossElly,
};

static const char *const m_IntroPaths[] = {
    "main/ST00.BMT",
    "main/ST01.BMT",
    "main/ST02.BMT",
    "main/ST03.BMT",
};

static const char *const m_BackdropPaths[] = {
    "main/ST00BK.CDG", "main/ST01BK.CDG", "main/ST02BK.CDG",
    "main/ST03BK.CDG", "main/ST04BK.CDG",
};

static const char *const m_MaskPaths[] = {
    "main/ST00.BB", "main/ST01.BB", "main/ST02.BB",
    "main/ST03.BB", "main/ST04.BB", "main/ST05.BB",
};

static const ITEM_KIND m_Drops[3][5] = {
    { ITEM_POWER, ITEM_POWER, ITEM_BIG_POWER, ITEM_POWER, ITEM_POWER },
    { ITEM_POWER, ITEM_POWER, ITEM_POWER, ITEM_POWER, ITEM_POWER },
    { ITEM_POINT, ITEM_POINT, ITEM_POINT, ITEM_POINT, ITEM_POINT },
};

static const char *const m_ExtraBackdrops[] = {
    "main/ST06BK.CDG",
    "main/ST06BK2.CDG",
};

static const char *const m_ExtraMasks[] = {
    "main/ST06.BB",
    "main/ST06B.BB",
};

static RESULT M_LoadExtra(
    VFS *const files, const ALLOCATOR *const allocator, BOSS_ASSETS *const out)
{
    for (size_t i = 0; i < 2; i++) {
        SPRITE_BANK *const bank =
            i == 0 ? &out->backdrop : &out->alternate_backdrop;
        READER reader;
        MUST(Vfs_Open(files, m_ExtraBackdrops[i], VFS_STREAM, &reader));
        RESULT result = Sprites_LoadCdg(&reader, allocator, bank);
        Reader_Close(&reader);
        MUST(result);
        FAIL_IF(
            bank->width != 384 || bank->height != 192 || bank->count != 1
                || bank->layout != CDG_COLORS,
            "Invalid Extra boss backdrop geometry or layout");
        TRANSITION_MASKS *const masks =
            i == 0 ? &out->masks : &out->alternate_masks;
        MUST(Vfs_Open(files, m_ExtraMasks[i], VFS_STREAM, &reader));
        Reader_ReadBytes(&reader, masks->bytes, sizeof(masks->bytes));
        result = Reader_Result(&reader);
        Reader_Close(&reader);
        MUST(result);
    }
    return OK;
}

static RESULT M_Load(
    VFS *const files, const STAGE stage, const ALLOCATOR *const allocator,
    BOSS_ASSETS *const out)
{
    READER reader;
    RESULT result;
    if (stage == STAGE_EXTRA) {
        return M_LoadExtra(files, allocator, out);
    }
    if (stage == STAGE_SIX) {
        MUST(Vfs_Open(files, m_MaskPaths[stage], VFS_STREAM, &reader));
        Reader_ReadBytes(&reader, out->masks.bytes, sizeof(out->masks.bytes));
        result = Reader_Result(&reader);
        Reader_Close(&reader);
        return result;
    }
    if (stage != STAGE_FIVE) {
        MUST(Vfs_Open(files, m_IntroPaths[stage], VFS_STREAM, &reader));
        result = Sprites_LoadPatterns(&reader, allocator, 0, 0, &out->intro);
        Reader_Close(&reader);
        MUST(result);
    }
    MUST(Vfs_Open(files, m_BackdropPaths[stage], VFS_STREAM, &reader));
    result = Sprites_LoadCdg(&reader, allocator, &out->backdrop);
    Reader_Close(&reader);
    MUST(result);
    const uint16_t backdrop_width = stage == STAGE_FIVE //
        ? 288
        : stage == STAGE_FOUR //
            ? 256
            : 384;
    const uint16_t backdrop_height = stage >= STAGE_FOUR //
        ? 256
        : stage == STAGE_ONE //
            ? 128
            : 112;
    FAIL_IF(
        out->backdrop.width != backdrop_width
            || out->backdrop.height != backdrop_height
            || out->backdrop.count != 1 || out->backdrop.layout != CDG_COLORS,
        "Invalid boss backdrop geometry or layout");
    if (stage == STAGE_FOUR) {
        MUST(Vfs_Open(files, "main/ST03BK2.CDG", VFS_STREAM, &reader));
        result = Sprites_LoadCdg(&reader, allocator, &out->alternate_backdrop);
        Reader_Close(&reader);
        MUST(result);
        FAIL_IF(
            out->alternate_backdrop.width != 256
                || out->alternate_backdrop.height != 256
                || out->alternate_backdrop.count != 1
                || out->alternate_backdrop.layout != CDG_COLORS,
            "Invalid alternate opponent backdrop geometry or layout");
    }
    MUST(Vfs_Open(files, m_MaskPaths[stage], VFS_STREAM, &reader));
    Reader_ReadBytes(&reader, out->masks.bytes, sizeof(out->masks.bytes));
    result = Reader_Result(&reader);
    Reader_Close(&reader);
    return result;
}

static void M_AddBurst(
    BOSS_BURST *const burst, const BOSS_FIGHT *const fight,
    const BOSS_EXPLOSION kind)
{
    burst->alive = true;
    burst->age = 0;
    burst->center = fight->state.current;
    burst->radius.x = 8;
    burst->radius.y = 8;
    burst->delta.x = 176;
    burst->delta.y = 176;
    burst->angle_offset = 0;
    switch (kind) {
    case BOSS_EXPLOSION_NW_SE:
        burst->angle_offset = 32;
        break;
    case BOSS_EXPLOSION_SW_NE:
        burst->angle_offset = 224;
        break;
    case BOSS_EXPLOSION_HORIZONTAL:
        burst->delta.x = 208;
        burst->delta.y = 112;
        break;
    case BOSS_EXPLOSION_VERTICAL:
        burst->delta.x = 112;
        burst->delta.y = 208;
        break;
    default:
        break;
    }
    Audio_PlayEffect(AUDIO_EFFECT_EXPLOSION);
}

static void M_AdvanceBurst(BOSS_BURST *const burst)
{
    burst->radius.x = Math16_Wrap(burst->radius.x + burst->delta.x);
    burst->radius.y = Math16_Wrap(burst->radius.y + burst->delta.y);
    burst->age++;
    if (burst->age >= 32) {
        burst->alive = false;
    }
}

static RESULT M_GetPattern(
    const PATTERN_IMAGE patterns[256], const uint16_t pattern,
    PATTERN_IMAGE *const out)
{
    FAIL_IF(pattern >= 256, "Unowned boss pattern %u", pattern);
    *out = patterns[pattern];
    FAIL_IF(
        out->bank == nullptr || out->bank->bytes == nullptr
            || out->image >= out->bank->count,
        "Unregistered boss pattern %u", pattern);
    return OK;
}

static RESULT M_DrawSmall(const PATTERN_IMAGE patterns[256])
{
    for (size_t i = 0; i < 2; i++) {
        BOSS_BURST *const burst = &m_Boss.small[i];
        if (!burst->alive) {
            continue;
        }
        uint8_t angle = 0;
        for (size_t sprite = 0; sprite < 64; sprite++) {
            const int16_t x =
                Math16_PolarX(burst->center.x, burst->radius.x, angle);
            const int16_t y = Math16_PolarY(
                burst->center.y, burst->radius.y,
                (uint8_t)(angle + burst->angle_offset));
            const int16_t left = Math16_Wrap(Math16_ToPixel(x) + 24);
            const int16_t top = Math16_Wrap(Math16_ToPixel(y) + 8);
            if (left > 16 && left < 416 && top > 0 && top < 384) {
                PATTERN_IMAGE image;
                MUST(M_GetPattern(patterns, 68, &image));
                Draw_PackedTinyPattern(image.bank, image.image, left, top, 16);
            }
            angle += 4;
        }
        M_AdvanceBurst(burst);
    }
    return OK;
}

static RESULT M_DrawBig(
    const PATTERN_IMAGE patterns[256], bool *const palette_changed)
{
    BOSS_BURST *const burst = &m_Boss.big;
    if (!burst->alive) {
        m_Boss.big_frame = 0;
        return OK;
    }
    uint8_t angle = 0;
    for (size_t sprite = 0; sprite < 16; sprite++) {
        const int16_t x =
            Math16_PolarX(burst->center.x, burst->radius.x, angle);
        const int16_t y = Math16_PolarY(
            burst->center.y, burst->radius.y,
            (uint8_t)(angle + burst->angle_offset));
        const int16_t left = Math16_ToPixel(x);
        const int16_t top = Math16_Wrap(Math16_ToPixel(y) - 16);
        if (left >= 0 && left <= 384 && top >= 0 && top <= 336) {
            MUST(Boss_DrawPattern(patterns, 3, left, top, BOSS_PATTERN_NORMAL));
        }
        angle += 16;
    }
    M_AdvanceBurst(burst);
    m_Boss.big_frame = Math16_Wrap(m_Boss.big_frame + 1);
    int16_t tone = 100;
    if (m_Boss.big_frame < 8 && (m_Boss.big_frame & 1) != 0) {
        tone = 150;
    } else if (m_Boss.big_frame >= 8 && m_Boss.big_frame < 16) {
        tone = Math16_Wrap(196 - m_Boss.big_frame * 6);
    }
    Palette_SetToneQuiet(tone);
    *palette_changed = true;
    return OK;
}

static RESULT M_DrawYuuka5Background(BOSS_TILES *const tiles)
{
    const BOSS_STATE *const state = &m_Boss.fight.state;
    if (state->phase == 0) {
        *tiles =
            state->phase_frame <= 2 ? BOSS_TILES_ALL : BOSS_TILES_INVALIDATE;
    } else if (state->phase == 1) {
        const uint8_t cel = (uint8_t)(state->phase_frame / 4);
        if (cel < 8) {
            Background_DrawAll();
        } else {
            g_BossYuuka5.fill_backdrop(0);
            Draw_OpaqueSprite(m_Boss.backdrop, 0, 128, 128);
        }
        FAIL_IF(cel >= 16, "Yuuka 5 mask cursor outside owned bank");
        Background_DrawMask(&m_Boss.assets->masks, cel);
    } else if (state->phase < 254) {
        Boss_DrawBackdrop(128, 128, 0);
    } else {
        *tiles = state->phase == 254 || state->phase_frame <= 2
            ? BOSS_TILES_ALL
            : BOSS_TILES_INVALIDATE;
    }
    return OK;
}

static void M_FillExtraBackdrop(const uint8_t color)
{
    Draw_StageBoxFill(32, 208, 415, 383, color);
}

static RESULT M_DrawExtraBackground(BOSS_TILES *const tiles)
{
    const BOSS_STATE *const state = &m_Boss.fight.state;
    if (state->phase == 0) {
        *tiles =
            state->phase_frame <= 2 ? BOSS_TILES_ALL : BOSS_TILES_INVALIDATE;
    } else if (state->phase == 1) {
        const uint8_t cel = (uint8_t)(state->phase_frame / 4);
        if (cel < 8) {
            Background_DrawAll();
        } else {
            M_FillExtraBackdrop(1);
            Draw_OpaqueSprite(m_Boss.backdrop, 0, 32, 16);
        }
        FAIL_IF(cel >= 16, "Extra mask cursor outside owned bank");
        Background_DrawMask(m_Boss.masks, cel);
    } else if (state->phase < 254) {
        Draw_OpaqueSprite(m_Boss.backdrop, 0, 32, 16);
        M_FillExtraBackdrop(1);
    } else {
        *tiles = state->phase == 254 || state->phase_frame <= 2
            ? BOSS_TILES_ALL
            : BOSS_TILES_INVALIDATE;
    }
    return OK;
}

RESULT Boss_Load(
    VFS *const files, const STAGE stage, const ALLOCATOR *const allocator,
    BOSS_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    FAIL_IF(
        stage < STAGE_ONE || stage > STAGE_EXTRA, "Unsupported boss stage %d",
        stage);
    const RESULT result = M_Load(files, stage, allocator, out);
    if (!IS_OK(result)) {
        Boss_Free(out, allocator);
        return result;
    }
    out->stage = stage;
    return OK;
}

void Boss_Free(BOSS_ASSETS *const assets, const ALLOCATOR *const allocator)
{
    Sprites_FreePatterns(&assets->intro, allocator);
    Sprites_Free(&assets->backdrop, allocator);
    Sprites_Free(&assets->alternate_backdrop, allocator);
    memset(assets, 0, sizeof(*assets));
}

void Boss_Begin(void)
{
    ASSERT(!m_Boss.begun);
    memset(&m_Boss, 0, sizeof(m_Boss));
    m_Boss.begun = true;
}

void Boss_End(void)
{
    memset(&m_Boss, 0, sizeof(m_Boss));
}

void Boss_ResetPool(void)
{
    ASSERT(m_Boss.begun && !m_Boss.failed);
    memset(m_Boss.fight.rays, 0, 32 * sizeof(*m_Boss.fight.rays));
}

void Boss_Reset(void)
{
    ASSERT(m_Boss.begun && !m_Boss.failed);
    BOSS_STATE *const state = &m_Boss.fight.state;
    m_Boss.active = false;
    m_Boss.departing = false;
    m_Boss.suspended = false;
    m_Boss.sister_return_pending = false;
    state->phase = 0;
    state->mode = 0;
    state->phase_state = 0;
    state->phase_frame = 0;
    state->velocity.x = 0;
    state->velocity.y = 0;
    state->damage = 0;
    m_Boss.small[0].alive = false;
    m_Boss.small[1].alive = false;
    m_Boss.fight.timed_out = true;
}

void Boss_StartStage(
    const BOSS_ASSETS *const assets, const uint8_t rank, const CHARACTER player)
{
    ASSERT(m_Boss.begun && !m_Boss.failed && !m_Boss.active);
    ASSERT(assets->stage >= STAGE_ONE && assets->stage <= STAGE_EXTRA);
    ASSERT(assets->stage == STAGE_EXTRA ? rank == 4 : rank <= 3);
    ASSERT(assets->stage == STAGE_SIX || assets->backdrop.pixels != nullptr);
    ASSERT(player >= CHARACTER_REIMU && player < CHARACTER_COUNT);
    m_Boss.assets = assets;
    m_Boss.masks = &assets->masks;
    m_Boss.backdrop = assets->stage == STAGE_SIX ? nullptr : &assets->backdrop;
    if (assets->stage == STAGE_EXTRA) {
        m_Boss.strategy = &g_BossMugetsu;
        m_Boss.fill_backdrop = M_FillExtraBackdrop;
    } else if (assets->stage == STAGE_FOUR) {
        m_Boss.strategy =
            player == CHARACTER_REIMU ? &g_BossMarisa : &g_BossReimu;
        if (player == CHARACTER_REIMU) {
            ASSERT(assets->alternate_backdrop.pixels != nullptr);
            m_Boss.backdrop = &assets->alternate_backdrop;
        }
    } else if (assets->stage == STAGE_FIVE) {
        m_Boss.strategy = &g_BossYuuka5;
    } else if (assets->stage == STAGE_SIX) {
        m_Boss.strategy = &g_BossYuuka6;
    } else {
        m_Boss.strategy = m_Strategies[assets->stage];
    }
    if (m_Boss.strategy->fill_backdrop != nullptr) {
        m_Boss.fill_backdrop = m_Boss.strategy->fill_backdrop;
    }
    m_Boss.strategy->start_stage(&m_Boss.fight, rank);
}

BOSS_BACKGROUND Boss_Activate(void)
{
    ASSERT(m_Boss.begun && !m_Boss.failed && m_Boss.strategy != nullptr);
    m_Boss.active = true;
    if (m_Boss.assets->stage == STAGE_EXTRA) {
        return BOSS_BACKGROUND_EXTRA;
    }
    if (m_Boss.assets->stage == STAGE_FIVE) {
        return BOSS_BACKGROUND_YUUKA5;
    }
    if (m_Boss.assets->stage == STAGE_SIX) {
        return BOSS_BACKGROUND_YUUKA6;
    }
    return m_Boss.assets->stage == STAGE_FOUR
        ? BOSS_BACKGROUND_OPPONENT
        : (BOSS_BACKGROUND)(m_Boss.assets->stage + BOSS_BACKGROUND_ORANGE);
}

uint8_t Boss_GetPhase(void)
{
    ASSERT(m_Boss.begun);
    return m_Boss.fight.state.phase;
}

RESULT Boss_Update(
    const BOSS_INPUT *const input, MATH16_VECTOR *const homing,
    bool *const player_hit, uint8_t *const slowdown, BOSS_UPDATE *const out)
{
    ASSERT(m_Boss.begun && !m_Boss.failed);
    ASSERT(
        m_Boss.assets == nullptr || m_Boss.assets->stage != STAGE_EXTRA
            ? input->rank <= 3
            : input->rank == 4);
    memset(out, 0, sizeof(*out));
    if (!m_Boss.active) {
        return OK;
    }
    if (m_Boss.sister_return_pending) {
        m_Boss.sister_return_pending = false;
        out->start_title = true;
        out->bgm_title = 15;
        return OK;
    }
    if (m_Boss.suspended) {
        Boss_UpdateDefeat(&m_Boss.fight, input, homing, slowdown, out);
        return OK;
    }
    const RESULT result = m_Boss.strategy->update(
        &m_Boss.fight, input, homing, player_hit, slowdown, out);
    m_Boss.failed = !IS_OK(result);
    return result;
}

void Boss_ResumeDeparture(void)
{
    ASSERT(m_Boss.begun && !m_Boss.failed && m_Boss.suspended);
    if (m_Boss.strategy == &g_BossMugetsu) {
        Boss_Reset();
        BOSS_FIGHT *const fight = &m_Boss.fight;
        fight->extra[0] = 1;
        fight->state.current = (MATH16_VECTOR) { 3072, 1536 };
        fight->state.previous = fight->state.current;
        fight->state.sprite = 128;
        fight->hit_radius = (MATH16_VECTOR) { 384, 768 };
        m_Boss.strategy = &g_BossGengetsu;
        m_Boss.backdrop = &m_Boss.assets->alternate_backdrop;
        m_Boss.masks = &m_Boss.assets->alternate_masks;
        Player_SetBombDisabled(false);
        m_Boss.active = true;
        m_Boss.sister_return_pending = true;
        return;
    }
    Transition_ResumeDeparture();
}

RESULT Boss_DrawBackground(
    const BOSS_BACKGROUND background, const PATTERN_IMAGE patterns[256],
    BOSS_TILES *const tiles, bool *const palette_changed)
{
    ASSERT(m_Boss.begun && !m_Boss.failed);
    *tiles = BOSS_TILES_NONE;
    if (background == BOSS_BACKGROUND_TILES_ALL) {
        *tiles = BOSS_TILES_ALL;
        return OK;
    }
    if (background < BOSS_BACKGROUND_ORANGE
        || background > BOSS_BACKGROUND_EXTRA || m_Boss.assets == nullptr) {
        m_Boss.failed = true;
        return FAIL("Unregistered boss background %d", background);
    }
    const RESULT result = background == BOSS_BACKGROUND_EXTRA //
        ? M_DrawExtraBackground(tiles)
        : background == BOSS_BACKGROUND_YUUKA6 //
            ? Background_DrawYuuka6(
                  m_Boss.fight.state.phase, m_Boss.fight.state.phase_frame,
                  &m_Boss.assets->masks, patterns, palette_changed)
            : background == BOSS_BACKGROUND_YUUKA5 //
                ? M_DrawYuuka5Background(tiles)
                : background == BOSS_BACKGROUND_OPPONENT
                    ? Boss_DrawOpponentBackground(&m_Boss.fight, tiles)
                    : m_Strategies[background - BOSS_BACKGROUND_ORANGE]
                          ->draw_background(&m_Boss.fight, tiles);
    m_Boss.failed = !IS_OK(result);
    return result;
}

RESULT Boss_DrawForeground(
    const PATTERN_IMAGE patterns[256], const uint16_t frame,
    bool *const palette_changed)
{
    ASSERT(m_Boss.begun && !m_Boss.failed);
    if (!m_Boss.active) {
        return OK;
    }
    const RESULT result = m_Boss.strategy->draw_foreground(
        &m_Boss.fight, patterns, frame, palette_changed);
    m_Boss.failed = !IS_OK(result);
    return result;
}

bool Boss_Hit(BOSS_FIGHT *const fight, const BOSS_INPUT *const input)
{
    BOSS_STATE *const state = &fight->state;
    state->phase_frame = Math16_Wrap(state->phase_frame + 1);
    const uint16_t damage = Shots_Hit(
        state->current, fight->hit_radius, true, input->bombing, input->frame);
    if (damage != 0) {
        Audio_PlayEffect(AUDIO_EFFECT_HIT);
    }
    state->damage = (uint8_t)damage;
    state->hp = Math16_Wrap(state->hp - state->damage);
    return state->hp <= state->end_hp;
}

void Boss_HitInvincible(BOSS_FIGHT *const fight, const BOSS_INPUT *const input)
{
    fight->state.phase_frame = Math16_Wrap(fight->state.phase_frame + 1);
    if (Shots_Hit(
            fight->state.current, fight->hit_radius, true, input->bombing,
            input->frame)
        != 0) {
        Audio_PlayEffect(AUDIO_EFFECT_INVINCIBLE_HIT);
    }
}

void Boss_AddSmallExplosion(
    const BOSS_FIGHT *const fight, const BOSS_EXPLOSION kind)
{
    M_AddBurst(&m_Boss.small[m_Boss.small[0].alive ? 1 : 0], fight, kind);
}

void Boss_AddBigExplosion(
    const BOSS_FIGHT *const fight, const BOSS_EXPLOSION kind)
{
    M_AddBurst(&m_Boss.big, fight, kind);
}

void Boss_AddBonus(BOSS_FIGHT *const fight, const uint16_t units)
{
    Score_Add((uint16_t)(units * 1280));
    const int16_t left = Math16_Wrap(fight->state.current.x - 1024);
    const int16_t top = Math16_Wrap(fight->state.current.y - 1024);
    for (uint16_t i = 0; i < units; i++) {
        int16_t x = Math16_Wrap(left + Random_RingU16() % 2048);
        if (x < 0) {
            x = 0;
        } else if (x > 6144) {
            x = 6144;
        }
        const int16_t y = Math16_Wrap(top + Random_RingU16() % 2048);
        PointNumbers_Add((MATH16_VECTOR) { x, y }, 1280, true, false);
    }
    fight->timed_out = false;
}

void Boss_DropItems(const BOSS_FIGHT *const fight)
{
    const size_t set = g_ShotPower->power <= 123 //
        ? 0
        : g_ShotPower->power < 128 //
            ? 1
            : 2;
    const int16_t left = Math16_Wrap(fight->state.current.x - 1024);
    const int16_t top = Math16_Wrap(fight->state.current.y - 1024);
    for (size_t i = 0; i < 5; i++) {
        const int16_t x = Math16_Wrap(left + Random_RingU16() % 2048);
        const int16_t y = Math16_Wrap(top + Random_RingU16() % 2048);
        Items_Add((MATH16_VECTOR) { x, y }, m_Drops[set][i]);
    }
}

void Boss_NextPhase(
    BOSS_FIGHT *const fight, const BOSS_EXPLOSION kind, const int16_t end_hp)
{
    if (kind != BOSS_EXPLOSION_NONE) {
        Boss_AddSmallExplosion(fight, kind);
        if (!fight->timed_out) {
            Bullets_Clear();
            Boss_DropItems(fight);
        }
    }
    fight->timed_out = true;
    fight->state.phase++;
    fight->state.phase_frame = 0;
    fight->state.mode = 0;
    fight->state.phase_state = 0;
    fight->state.hp = fight->state.end_hp;
    fight->state.end_hp = end_hp;
}

void Boss_UpdateDefeat(
    BOSS_FIGHT *const fight, const BOSS_INPUT *const input,
    MATH16_VECTOR *const homing, uint8_t *const slowdown,
    BOSS_UPDATE *const out)
{
    BOSS_STATE *const state = &fight->state;
    if (state->phase == 254) {
        if (state->phase_frame < 12) {
            Effects_SetShakeOffset((MATH16_VECTOR) {
                input->frame % 2 == 0 ? -4 : 4,
                input->frame % 4 <= 1 ? -4 : 4,
            });
        }
        Boss_SetBombingBackground(BOSS_BACKGROUND_TILES_ALL);
        *slowdown = 2;
        state->phase_frame = Math16_Wrap(state->phase_frame + 1);
        if (state->phase_frame % 8 == 0) {
            state->sprite++;
            if (state->sprite >= 12) {
                state->phase++;
                state->phase_frame = 0;
                Player_SetBombDisabled(true);
            }
        }
        return;
    }
    if (m_Boss.strategy == &g_BossMugetsu) {
        if (!m_Boss.departing) {
            out->departure = (TRANSITION_STEP) {
                .event = TRANSITION_DIALOGUE,
                .tone = 60,
                .set_tone = true,
                .add_graze = true,
            };
            m_Boss.departing = true;
            m_Boss.suspended = true;
        }
        return;
    }
    if (!m_Boss.departing) {
        Transition_BeginDeparture(
            m_Boss.assets->stage == STAGE_EXTRA //
                ? DEPARTURE_EXTRA_FINAL
                : m_Boss.assets->stage == STAGE_SIX //
                    ? DEPARTURE_FINAL
                    : DEPARTURE_ORDINARY);
        m_Boss.departing = true;
    }
    out->departure = Transition_UpdateDeparture();
    if (out->departure.event == TRANSITION_BONUS
        || out->departure.event == TRANSITION_ALL_CLEAR) {
        out->defeated = state->phase_state != 0;
    }
    state->phase_frame = g_Transition->departure_frame;
    m_Boss.suspended = g_Transition->departure == DEPARTURE_DIALOGUE
        || g_Transition->departure == DEPARTURE_DELAY;
    if (out->departure.reset_homing) {
        homing->x = -15984;
        homing->y = -15984;
    }
}

void Boss_SetBombingBackground(const BOSS_BACKGROUND background)
{
    ASSERT(m_Boss.begun && !m_Boss.failed);
    ASSERT(
        background >= BOSS_BACKGROUND_TILES_ALL
        && background <= BOSS_BACKGROUND_EXTRA);
    m_Boss.view.bombing_background = background;
}

void Boss_DrawBackdrop(
    const int16_t left, const int16_t top, const uint8_t color)
{
    if (m_Boss.backdrop != nullptr) {
        Draw_OpaqueSprite(m_Boss.backdrop, 0, left, top);
    }
    if (m_Boss.fill_backdrop != nullptr) {
        m_Boss.fill_backdrop(color);
    }
}

void Boss_FillOpponentBackdrop(const uint8_t color)
{
    const CLIP screen = { 0, 0, 639, 399 };
    Draw_BoxFill(&screen, 32, 16, 415, 71, color);
    Draw_BoxFill(&screen, 32, 328, 415, 383, color);
    Draw_BoxFill(&screen, 32, 72, 95, 327, color);
    Draw_BoxFill(&screen, 352, 72, 415, 327, color);
}

RESULT Boss_DrawOpponentBackground(
    BOSS_FIGHT *const fight, BOSS_TILES *const tiles)
{
    *tiles = BOSS_TILES_NONE;
    const BOSS_STATE *const state = &fight->state;
    if (state->phase == 0) {
        *tiles =
            state->phase_frame <= 2 ? BOSS_TILES_ALL : BOSS_TILES_INVALIDATE;
    } else if (state->phase == 1) {
        const uint8_t cel = (uint8_t)(state->phase_frame / 8);
        if (cel < 8) {
            Background_DrawAll();
        } else {
            Boss_FillOpponentBackdrop(1);
            Draw_OpaqueSprite(m_Boss.backdrop, 0, 96, 72);
        }
        FAIL_IF(cel >= 16, "Opponent mask cursor outside owned bank");
        Background_DrawMask(&m_Boss.assets->masks, cel);
    } else if (state->phase < 254) {
        Boss_DrawBackdrop(96, 72, 1);
    } else {
        *tiles = state->phase == 255 && state->phase_frame > 2
            ? BOSS_TILES_INVALIDATE
            : BOSS_TILES_ALL;
    }
    return OK;
}

RESULT Boss_DrawEntrance(const int16_t cel)
{
    const uint16_t offset = (uint16_t)((uint16_t)cel << 7);
    FAIL_IF(offset >= 2048, "Boss mask cursor outside owned bank");
    Background_InvalidateMask(&m_Boss.assets->masks, (uint8_t)(offset / 128));
    Background_DrawInvalidated();
    return OK;
}

RESULT Boss_DrawPattern(
    const PATTERN_IMAGE patterns[256], const uint16_t pattern,
    const int16_t left, const int16_t top, const BOSS_PATTERN kind)
{
    PATTERN_IMAGE image = {};
    MUST(M_GetPattern(patterns, pattern, &image));
    if (kind == BOSS_PATTERN_LARGE || kind == BOSS_PATTERN_ZOOM) {
        FAIL_IF(
            image.bank->width < 8 || image.bank->width > 2040
                || image.bank->width % 8 != 0 || image.bank->height == 0
                || image.bank->height > 255,
            "Boss pattern outside scaled geometry domain");
        if (kind == BOSS_PATTERN_ZOOM) {
            Draw_PackedZoomPattern(image.bank, image.image, left, top, 3);
        } else {
            Draw_PackedLargePattern(image.bank, image.image, left, top);
        }
    } else {
        FAIL_IF(
            image.bank->width == 0 || image.bank->width % 8 != 0
                || image.bank->height == 0,
            "Invalid boss pattern geometry");
        const bool roll =
            kind == BOSS_PATTERN_ROLL || kind == BOSS_PATTERN_WHITE_ROLL;
        if (roll || kind == BOSS_PATTERN_TRAIL) {
            FAIL_IF(
                image.bank->width > 2040 || image.bank->height > 255
                    || (roll && (top < -255 || top >= 400)),
                "Boss pattern outside signed rolling geometry domain");
        }
        if (kind == BOSS_PATTERN_RED) {
            Draw_OrPackedPatternMask(
                image.bank, image.image, left, top, 0, 2, false);
        } else if (kind == BOSS_PATTERN_TRAIL) {
            Draw_OrPackedPatternMask(
                image.bank, image.image, left, top, 0, 9, false);
        } else if (
            kind == BOSS_PATTERN_WHITE || kind == BOSS_PATTERN_WHITE_ROLL) {
            Draw_PackedPatternMask(
                image.bank, image.image, left, top, 0, 15, roll);
        } else {
            FAIL_IF(
                kind != BOSS_PATTERN_NORMAL && kind != BOSS_PATTERN_ROLL,
                "Unknown boss pattern operation");
            Draw_PackedPattern(image.bank, image.image, left, top, roll);
        }
    }
    return OK;
}

RESULT Boss_DrawExplosions(
    const PATTERN_IMAGE patterns[256], bool *const palette_changed)
{
    MUST(M_DrawSmall(patterns));
    return M_DrawBig(patterns, palette_changed);
}
