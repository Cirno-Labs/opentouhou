#include "th04/bosses/boss.h"

#include "th04/audio.h"
#include "th04/background.h"
#include "th04/bullets.h"
#include "th04/display/draw.h"
#include "th04/display/palette.h"
#include "th04/effects.h"
#include "th04/items.h"
#include "th04/player.h"
#include "th04/point_numbers.h"
#include "th04/random.h"
#include "th04/score.h"
#include "th04/shots.h"

#include "core/base/assert.h"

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
static_assert(sizeof(BOSS_BURST) == 16);

static struct {
    BOSS view;
    BOSS_FIGHT fight;
    const BOSS_STRATEGY *strategy;
    const BOSS_ASSETS *assets;
    BOSS_BURST small[2];
    BOSS_BURST big;
    int16_t big_frame;
    bool begun;
    bool active;
    bool failed;
    bool departing;
    bool suspended;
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
};

static const char *const m_BackdropPaths[] = {
    "main/ST00BK.CDG",
    "main/ST01BK.CDG",
    "main/ST02BK.CDG",
};

static const char *const m_MaskPaths[] = {
    "main/ST00.BB",
    "main/ST01.BB",
    "main/ST02.BB",
};

static const ITEM_KIND m_Drops[3][5] = {
    { ITEM_POWER, ITEM_POWER, ITEM_BIG_POWER, ITEM_POWER, ITEM_POWER },
    { ITEM_POWER, ITEM_POWER, ITEM_POWER, ITEM_POWER, ITEM_POWER },
    { ITEM_POINT, ITEM_POINT, ITEM_POINT, ITEM_POINT, ITEM_POINT },
};

static RESULT M_Load(
    VFS *const files, const STAGE stage, const ALLOCATOR *const allocator,
    BOSS_ASSETS *const out)
{
    READER reader;
    MUST(Vfs_Open(files, m_IntroPaths[stage], VFS_STREAM, &reader));
    RESULT result = Sprites_LoadPatterns(&reader, allocator, 0, 0, &out->intro);
    Reader_Close(&reader);
    MUST(result);
    MUST(Vfs_Open(files, m_BackdropPaths[stage], VFS_STREAM, &reader));
    result = Sprites_LoadCdg(&reader, allocator, &out->backdrop);
    Reader_Close(&reader);
    MUST(result);
    FAIL_IF(
        out->backdrop.width != 384
            || out->backdrop.height != (stage == STAGE_ONE ? 128 : 112)
            || out->backdrop.count != 1 || out->backdrop.layout != CDG_COLORS,
        "Invalid boss backdrop geometry or layout");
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
    Audio_PlayEffect(15);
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
            MUST(Boss_DrawPattern(patterns, 3, left, top, false, false));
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

RESULT Boss_Load(
    VFS *const files, const STAGE stage, const ALLOCATOR *const allocator,
    BOSS_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    FAIL_IF(
        stage < STAGE_ONE || stage > STAGE_THREE, "Unsupported boss stage %d",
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

void Boss_StartStage(const BOSS_ASSETS *const assets, const uint8_t rank)
{
    ASSERT(m_Boss.begun && !m_Boss.failed && !m_Boss.active);
    ASSERT(assets->stage >= STAGE_ONE && assets->stage <= STAGE_THREE);
    ASSERT(rank <= 3 && assets->backdrop.pixels != nullptr);
    m_Boss.assets = assets;
    m_Boss.strategy = m_Strategies[assets->stage];
    m_Boss.strategy->start_stage(&m_Boss.fight, rank);
}

BOSS_BACKGROUND Boss_Activate(void)
{
    ASSERT(m_Boss.begun && !m_Boss.failed && m_Boss.strategy != nullptr);
    m_Boss.active = true;
    return (BOSS_BACKGROUND)(m_Boss.assets->stage + BOSS_BACKGROUND_ORANGE);
}

RESULT Boss_Update(
    const BOSS_INPUT *const input, MATH16_VECTOR *const homing,
    bool *const player_hit, uint8_t *const slowdown, BOSS_UPDATE *const out)
{
    ASSERT(m_Boss.begun && !m_Boss.failed);
    ASSERT(input->rank <= 3);
    memset(out, 0, sizeof(*out));
    if (!m_Boss.active) {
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
    Transition_ResumeDeparture();
}

RESULT Boss_DrawBackground(
    const BOSS_BACKGROUND background, BOSS_TILES *const tiles)
{
    ASSERT(m_Boss.begun && !m_Boss.failed);
    *tiles = BOSS_TILES_NONE;
    if (background == BOSS_BACKGROUND_TILES_ALL) {
        *tiles = BOSS_TILES_ALL;
        return OK;
    }
    if (background < BOSS_BACKGROUND_ORANGE || background > BOSS_BACKGROUND_ELLY
        || m_Boss.assets == nullptr) {
        m_Boss.failed = true;
        return FAIL("Unregistered boss background %d", background);
    }
    const RESULT result =
        m_Strategies[background - BOSS_BACKGROUND_ORANGE]->draw_background(
            &m_Boss.fight, tiles);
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
        Audio_PlayEffect(4);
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
        Audio_PlayEffect(10);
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
        int16_t x = Math16_Wrap(left + Random_NextRing() % 2048);
        if (x < 0) {
            x = 0;
        } else if (x > 6144) {
            x = 6144;
        }
        const int16_t y = Math16_Wrap(top + Random_NextRing() % 2048);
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
        const int16_t x = Math16_Wrap(left + Random_NextRing() % 2048);
        const int16_t y = Math16_Wrap(top + Random_NextRing() % 2048);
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
    if (!m_Boss.departing) {
        Transition_BeginDeparture(DEPARTURE_ORDINARY);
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
        && background <= BOSS_BACKGROUND_ELLY);
    m_Boss.view.bombing_background = background;
}

void Boss_DrawBackdrop(
    const int16_t left, const int16_t top, const uint8_t color)
{
    Draw_OpaqueSprite(&m_Boss.assets->backdrop, 0, left, top);
    m_Boss.strategy->fill_backdrop(color);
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
    const int16_t left, const int16_t top, const bool white, const bool large)
{
    PATTERN_IMAGE image = {};
    MUST(M_GetPattern(patterns, pattern, &image));
    if (large) {
        FAIL_IF(
            image.bank->width < 8 || image.bank->width > 2040
                || image.bank->width % 8 != 0 || image.bank->height == 0
                || image.bank->height > 255,
            "Boss pattern outside doubled geometry domain");
        Draw_PackedLargePattern(image.bank, image.image, left, top);
    } else {
        FAIL_IF(
            image.bank->width == 0 || image.bank->width % 8 != 0
                || image.bank->height == 0,
            "Invalid boss pattern geometry");
        if (white) {
            Draw_PackedPatternMask(
                image.bank, image.image, left, top, 0, 15, false);
        } else {
            Draw_PackedPattern(image.bank, image.image, left, top, false);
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
