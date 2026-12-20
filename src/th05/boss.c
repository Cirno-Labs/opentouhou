#include "th05/boss.h"

#include "th05/audio.h"
#include "th05/background.h"
#include "th05/bullet_pool.h"
#include "th05/display/draw.h"
#include "th05/effect_pool.h"
#include "th05/item_pool.h"
#include "th05/point_number_pool.h"
#include "th05/score.h"

#include "core/base/assert.h"
#include "core/base/utils.h"
#include "pc98/zun/palette.h"
#include "pc98/zun/random.h"

#include <stddef.h>
#include <stdio.h>
#include <string.h>

// The runner keeps the explosions, the fire waves and the random flight's
// clamp and next vertical direction; the fight keeps everything else.

typedef struct {
    bool alive;
    uint8_t age;
    MATH16_VECTOR center;
    MATH16_VECTOR radius;
    MATH16_VECTOR delta;
    int8_t unused;
    uint8_t angle_offset;
} BOSS_BURST;

typedef struct {
    bool alive;
    bool right;
    int16_t bottom;
    int16_t amplitude;
} BOSS_FIREWAVE;

typedef enum {
    BOSS_FLY_ANY,
    BOSS_FLY_UP,
    BOSS_FLY_DOWN,
} BOSS_FLY_DIRECTION;

static_assert(sizeof(BOSS_STATE) == 24);
static_assert(sizeof(BOSS_CUSTOM) == 26);
static_assert(sizeof(BOSS_BURST) == 16);
static_assert(sizeof(BOSS_FIREWAVE) == 6);

static struct {
    BOSS view;
    BOSS_FIGHT fight;
    const BOSS_OPPONENT *opponent;
    const BOSS_ASSETS *assets;
    BOSS_BURST small[2];
    BOSS_BURST big;
    int16_t big_frame;
    BOSS_FIREWAVE firewaves[2];
    BOSS_FLY_DIRECTION fly_direction;
    int16_t fly_left;
    int16_t fly_top;
    int16_t fly_right;
    int16_t fly_bottom;
    bool begun;
    bool active;
    bool failed;
    bool departing;
    bool suspended;
    bool hidden;
} m_Boss;

const BOSS *const g_Boss = &m_Boss.view;

// The fights in BOSS_BACKGROUND order; later tickets fill the gaps.
static const BOSS_OPPONENT *const m_Opponents[] = {
    &g_BossSara,   &g_BossLouise, &g_BossAlice,   &g_BossMaiYuki,
    &g_BossYumeko, &g_BossShinki, &g_BossExAlice,
};

// The random flight keeps the boss in X 32..352 and Y 24..128 unless the
// fight moves the bounds.
static const int16_t m_FlyLeft = 32 * 16;
static const int16_t m_FlyRight = 352 * 16;
static const int16_t m_FlyTop = 24 * 16;
static const int16_t m_FlyBottom = 128 * 16;

static const ITEM_KIND m_Drops[2][5] = {
    { ITEM_POWER, ITEM_POWER, ITEM_BIG_POWER, ITEM_POWER, ITEM_POWER },
    { ITEM_POINT, ITEM_POINT, ITEM_POINT, ITEM_POINT, ITEM_POINT },
};

// The dialogue's BB1.. banks per stage. It clears global patterns 180..319
// first, so Stage 4's BB3 starts at 212 and Stage 5's BB2 at 193.
static const uint8_t m_SpriteBanks[STAGE_EXTRA + 1] = { 1, 1, 3, 3, 2, 4, 2 };

static RESULT M_LoadFile(
    VFS *const files, const char *const path, const ALLOCATOR *const allocator,
    const char kind, const uint16_t tiny_count, void *const out)
{
    READER reader;
    MUST(Vfs_Open(files, path, VFS_STREAM, &reader));
    RESULT result = OK;
    if (kind == 'p') {
        result = Bfnt_LoadPatterns(&reader, allocator, 0, tiny_count, out);
    } else if (kind == 'c') {
        result = SpriteAssets_LoadCdg(&reader, allocator, out);
    } else {
        result = SpriteAssets_LoadMasks(&reader, out);
    }
    Reader_Close(&reader);
    return result;
}

static RESULT M_CheckBackdrop(const SPRITE_BANK *const bank)
{
    FAIL_IF(
        bank->count != 1 || bank->layout != CDG_COLORS,
        "Invalid boss backdrop layout");
    return OK;
}

static void M_AddBurst(
    BOSS_BURST *const burst, const BOSS_FIGHT *const fight,
    const BOSS_EXPLOSION kind, const int16_t speed)
{
    burst->alive = true;
    burst->age = 0;
    burst->center = fight->state.current;
    burst->radius = (MATH16_VECTOR) { 8, 8 };
    burst->delta = (MATH16_VECTOR) { speed, speed };
    burst->angle_offset = 0;
    switch (kind) {
    case BOSS_EXPLOSION_NW_SE:
        burst->angle_offset = 32;
        break;
    case BOSS_EXPLOSION_SW_NE:
        burst->angle_offset = 224;
        break;
    case BOSS_EXPLOSION_HORIZONTAL:
        burst->delta = (MATH16_VECTOR) { 208, 112 };
        break;
    case BOSS_EXPLOSION_VERTICAL:
        burst->delta = (MATH16_VECTOR) { 112, 208 };
        break;
    default:
        break;
    }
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
    const BFNT_PATTERN_IMAGE patterns[256], const uint16_t pattern,
    BFNT_PATTERN_IMAGE *const out)
{
    FAIL_IF(pattern >= 256, "Unowned boss pattern %u", pattern);
    *out = patterns[pattern];
    FAIL_IF(
        out->bank == nullptr || out->bank->bytes == nullptr
            || out->image >= out->bank->count,
        "Unregistered boss pattern %u", pattern);
    return OK;
}

static RESULT M_DrawSmall(const BFNT_PATTERN_IMAGE patterns[256])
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
            const uint8_t y_angle = (uint8_t)(angle + burst->angle_offset);
            const int16_t y =
                Math16_PolarY(burst->center.y, burst->radius.y, y_angle);
            const int16_t left = Math16_Wrap(Math16_ToPixel(x) + 24);
            const int16_t top = Math16_Wrap(Math16_ToPixel(y) + 8);
            if (left > 16 && left < 416 && top > 0 && top < 384) {
                BFNT_PATTERN_IMAGE image = {};
                MUST(M_GetPattern(patterns, 164, &image));
                Draw_PackedTinyPattern(image.bank, image.image, left, top, 16);
            }
            angle += 4;
        }
        M_AdvanceBurst(burst);
    }
    return OK;
}

static RESULT M_DrawBig(
    const BFNT_PATTERN_IMAGE patterns[256], bool *const palette_changed)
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
        const uint8_t y_angle = (uint8_t)(angle + burst->angle_offset);
        const int16_t y =
            Math16_PolarY(burst->center.y, burst->radius.y, y_angle);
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

static void M_HitPlayer(
    const BOSS_FIGHT *const fight, const MATH16_VECTOR player,
    bool *const player_hit)
{
    const uint16_t y = (uint16_t)(fight->state.current.y - player.y + 256);
    const uint16_t x = (uint16_t)(fight->state.current.x - player.x + 256);
    if (y <= 512 && x <= 512) {
        *player_hit = true;
    }
}

static uint16_t M_HitShots(
    const BOSS_FIGHT *const fight, const BOSS_INPUT *const input,
    const AUDIO_EFFECT effect, bool *const player_hit)
{
    const uint16_t damage = ShotPool_Hit(
        fight->state.current, fight->hit_radius, true, input->bomb,
        input->frame);
    if (damage != 0) {
        Audio_PlayEffect(effect);
    }
    M_HitPlayer(fight, input->player, player_hit);
    return damage;
}

// Lists a fire wave's 16-pixel bands from its bottom up: each band's top
// and the wave's edge X on screen. Returns the count, at most 16.
static size_t M_FirewaveBands(
    const BOSS_FIREWAVE *const wave, int16_t tops[16], int16_t edges[16])
{
    size_t count = 0;
    int16_t top = (int16_t)(wave->bottom & 0xfff0);
    int16_t angle = (int16_t)((wave->bottom & 15) / 2);
    for (; top >= 16 && angle < 128; top -= 16, angle += 8) {
        if (top >= 384) {
            continue;
        }
        const int16_t x = Math16_PolarY(0, wave->amplitude, angle);
        tops[count] = top;
        edges[count] = wave->right ? (int16_t)(416 - x) : (int16_t)(x + 16);
        count++;
    }
    return count;
}

static void M_UpdateExplodeSmall(
    BOSS_FIGHT *const fight, const uint16_t bonus_units,
    MATH16_VECTOR *const homing, BOSS_UPDATE *const out)
{
    BOSS_STATE *const state = &fight->state;
    if (state->phase_frame == 1) {
        state->damage = 0;
        Boss_AddSmallExplosion(fight, BOSS_EXPLOSION_CIRCLE);
        Audio_PlayEffect(AUDIO_EFFECT_BOMB);
    }
    if (state->phase_frame == 16) {
        Boss_AddSmallExplosion(fight, BOSS_EXPLOSION_VERTICAL);
    }
    if (state->phase_frame == 32) {
        Boss_AddBigExplosion(fight);
        state->phase++;
        BulletPool_SetZap(state->phase_state);
        if (state->phase_state != 0) {
            Boss_AddBonus(fight, bonus_units);
        }
        state->sprite = 4;
        state->phase_frame = 0;
        out->invincibility = 255;
    }
    *homing = (MATH16_VECTOR) { -15984, -15984 };
}

// Moves one axis a sixteenth of the way to target, or a finer fraction
// when that rounds to zero; reports arriving.
static bool M_Toward(
    int16_t *const position, const int16_t target, const int16_t fine)
{
    const int16_t distance = Math16_Wrap(target - *position);
    if (distance / 16 != 0) {
        *position = Math16_Wrap(*position + distance / 16);
    } else if (distance / fine != 0) {
        *position = Math16_Wrap(*position + distance / fine);
    } else {
        *position = target;
        return true;
    }
    return false;
}

RESULT Boss_Load(
    VFS *const files, const STAGE stage, const ALLOCATOR *const allocator,
    BOSS_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    FAIL_IF(
        stage < STAGE_ONE || stage > STAGE_EXTRA, "Unsupported boss stage %d",
        stage);
    char path[24] = {};
    if (stage != STAGE_SIX) {
        snprintf(path, sizeof(path), "main/ST0%d.BMT", (int)stage);
        MUST(M_LoadFile(files, path, allocator, 'p', 0, &out->intro));
    }
    for (uint8_t bank = 0; bank < m_SpriteBanks[stage]; bank++) {
        snprintf(path, sizeof(path), "main/ST0%d.BB%u", (int)stage, bank + 1u);
        uint16_t tiny = 0;
        if (stage == STAGE_FOUR && bank == 2) {
            tiny = 16;
        } else if (stage == STAGE_FIVE && bank == 1) {
            tiny = 36;
        } else if (stage == STAGE_SIX && bank == 3) {
            tiny = 8;
        }
        BFNT_PATTERN_BANK *const sprites = &out->sprites[bank];
        MUST(M_LoadFile(files, path, allocator, 'p', tiny, sprites));
        out->sprite_banks++;
    }
    if (stage != STAGE_EXTRA) {
        snprintf(path, sizeof(path), "main/ST0%dBK.CDG", (int)stage);
        MUST(M_LoadFile(files, path, allocator, 'c', 0, &out->backdrop));
        MUST(M_CheckBackdrop(&out->backdrop));
    }
    if (stage == STAGE_SIX) {
        MUST(M_LoadFile(
            files, "main/ST05BK2.CDG", allocator, 'c', 0,
            &out->alternate_backdrop));
        MUST(M_CheckBackdrop(&out->alternate_backdrop));
    }
    const int masks = stage == STAGE_EXTRA ? STAGE_FOUR : (int)stage;
    snprintf(path, sizeof(path), "main/ST0%d.BB", masks);
    MUST(M_LoadFile(files, path, allocator, 'm', 0, &out->masks));
    out->stage = stage;
    return OK;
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

void Boss_Reset(void)
{
    ASSERT(m_Boss.begun && !m_Boss.failed);
    BOSS_STATE *const state = &m_Boss.fight.state;
    m_Boss.active = false;
    m_Boss.departing = false;
    m_Boss.suspended = false;
    m_Boss.hidden = false;
    state->phase = BOSS_PHASE_HP_FILL;
    state->mode = 0;
    state->phase_state = 0;
    state->phase_frame = 0;
    state->velocity = (MATH16_VECTOR) {};
    state->damage = 0;
    m_Boss.small[0].alive = false;
    m_Boss.small[1].alive = false;
    m_Boss.fight.timed_out = true;
}

void Boss_StartStage(const BOSS_ASSETS *const assets, const uint8_t rank)
{
    ASSERT(m_Boss.begun && !m_Boss.failed && !m_Boss.active);
    ASSERT(assets->stage <= STAGE_EXTRA);
    ASSERT(rank <= (assets->stage == STAGE_EXTRA ? 4 : 3));
    m_Boss.assets = assets;
    Boss_SetFlightBounds(m_FlyLeft, m_FlyTop, m_FlyRight, m_FlyBottom);
    m_Boss.opponent = m_Opponents[assets->stage];
    m_Boss.view.survivor = BOSS_SURVIVOR_NONE;
    m_Boss.opponent->start_stage(&m_Boss.fight, rank);
}

BOSS_BACKGROUND Boss_Activate(void)
{
    ASSERT(m_Boss.begun && !m_Boss.failed && m_Boss.opponent != nullptr);
    m_Boss.active = true;
    return (BOSS_BACKGROUND)(m_Boss.assets->stage + BOSS_BACKGROUND_SARA);
}

uint8_t Boss_GetPhase(void)
{
    ASSERT(m_Boss.begun);
    return m_Boss.fight.state.phase;
}

int16_t Boss_GetPhaseFrame(void)
{
    ASSERT(m_Boss.begun);
    return m_Boss.fight.state.phase_frame;
}

int32_t Boss_GetHp(void)
{
    ASSERT(m_Boss.begun);
    if (!m_Boss.active) {
        return 0;
    }
    int32_t hp = MAX(0, m_Boss.fight.state.hp);
    if (m_Boss.opponent == &g_BossMaiYuki
        && m_Boss.view.survivor == BOSS_SURVIVOR_NONE) {
        hp += MAX(0, m_Boss.fight.partner.hp);
    }
    return hp;
}

RESULT Boss_Update(
    const BOSS_INPUT *const input, MATH16_VECTOR *const homing,
    bool *const player_hit, uint8_t *const slowdown, BOSS_UPDATE *const out)
{
    ASSERT(m_Boss.begun && !m_Boss.failed);
    ASSERT(input->rank <= 4);
    memset(out, 0, sizeof(*out));
    if (!m_Boss.active) {
        return OK;
    }
    if (m_Boss.suspended) {
        Boss_UpdateDefeat(&m_Boss.fight, input, 0, homing, slowdown, out);
        return OK;
    }
    const RESULT result = m_Boss.opponent->update(
        &m_Boss.fight, input, homing, player_hit, slowdown, out);
    m_Boss.failed = !IS_OK(result);
    if (out->survivor != BOSS_SURVIVOR_NONE) {
        m_Boss.view.survivor = out->survivor;
    }
    return result;
}

void Boss_ResumeDeparture(void)
{
    ASSERT(m_Boss.begun && !m_Boss.failed && m_Boss.suspended);
    Transition_ResumeDeparture();
}

RESULT Boss_DrawBackground(
    const BOSS_BACKGROUND background, const BFNT_PATTERN_IMAGE patterns[256],
    const uint16_t frame, BOSS_TILES *const tiles,
    [[maybe_unused]] bool *const palette_changed)
{
    ASSERT(m_Boss.begun && !m_Boss.failed);
    *tiles = BOSS_TILES_NONE;
    if (background == BOSS_BACKGROUND_TILES_ALL) {
        *tiles = BOSS_TILES_ALL;
        return OK;
    }
    const size_t index = (size_t)background - BOSS_BACKGROUND_SARA;
    if (index >= sizeof(m_Opponents) / sizeof(*m_Opponents)
        || m_Boss.assets == nullptr) {
        m_Boss.failed = true;
        return FAIL("Unregistered boss background %d", background);
    }
    const RESULT result = m_Opponents[index]->draw_background(
        &m_Boss.fight, patterns, frame, tiles);
    m_Boss.failed = !IS_OK(result);
    return result;
}

RESULT Boss_DrawForeground(
    const BFNT_PATTERN_IMAGE patterns[256], const uint16_t frame,
    bool *const palette_changed)
{
    ASSERT(m_Boss.begun && !m_Boss.failed);
    if (!m_Boss.active || m_Boss.hidden) {
        return OK;
    }
    const RESULT result = m_Boss.opponent->draw_foreground(
        &m_Boss.fight, patterns, frame, palette_changed);
    m_Boss.failed = !IS_OK(result);
    return result;
}

RESULT Boss_DrawCustomBullets(
    const BFNT_PATTERN_IMAGE patterns[256], const int16_t color)
{
    ASSERT(m_Boss.begun && !m_Boss.failed);
    if (!m_Boss.active || m_Boss.opponent->draw_custom == nullptr) {
        return OK;
    }
    const RESULT result =
        m_Boss.opponent->draw_custom(&m_Boss.fight, patterns, color);
    m_Boss.failed = !IS_OK(result);
    return result;
}

bool Boss_Hit(
    BOSS_FIGHT *const fight, const BOSS_INPUT *const input,
    bool *const player_hit)
{
    BOSS_STATE *const state = &fight->state;
    const uint16_t damage =
        M_HitShots(fight, input, AUDIO_EFFECT_HIT, player_hit);
    state->damage = (uint8_t)damage;
    state->hp = Math16_Wrap(state->hp - state->damage);
    return state->hp <= state->end_hp;
}

void Boss_HitInvincible(
    BOSS_FIGHT *const fight, const BOSS_INPUT *const input,
    bool *const player_hit)
{
    M_HitShots(fight, input, AUDIO_EFFECT_INVINCIBLE_HIT, player_hit);
}

void Boss_AddSmallExplosion(
    const BOSS_FIGHT *const fight, const BOSS_EXPLOSION kind)
{
    M_AddBurst(&m_Boss.small[m_Boss.small[0].alive ? 1 : 0], fight, kind, 176);
    Audio_PlayEffect(AUDIO_EFFECT_VOLLEY);
}

void Boss_AddBigExplosion(const BOSS_FIGHT *const fight)
{
    M_AddBurst(&m_Boss.big, fight, BOSS_EXPLOSION_CIRCLE, 192);
    Audio_PlayEffect(AUDIO_EFFECT_PHASE_END);
}

void Boss_AddBonus(BOSS_FIGHT *const fight, const uint16_t units)
{
    Score_Add((uint32_t)units * 1000);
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
        PointNumberPool_Add((MATH16_VECTOR) { x, y }, 1000, true);
    }
    fight->timed_out = false;
}

void Boss_DropItems(const BOSS_FIGHT *const fight)
{
    const size_t set = g_ShotPower->power < 128 ? 0 : 1;
    const int16_t left = Math16_Wrap(fight->state.current.x - 1024);
    const int16_t top = Math16_Wrap(fight->state.current.y - 1024);
    for (size_t i = 0; i < 5; i++) {
        const int16_t x = Math16_Wrap(left + Random_RingU16() % 2048);
        const int16_t y = Math16_Wrap(top + Random_RingU16() % 2048);
        ItemPool_Add((MATH16_VECTOR) { x, y }, m_Drops[set][i]);
    }
}

void Boss_NextPhase(
    BOSS_FIGHT *const fight, const BOSS_EXPLOSION kind, const int16_t end_hp)
{
    if (kind != BOSS_EXPLOSION_NONE) {
        Boss_AddSmallExplosion(fight, kind);
        if (!fight->timed_out) {
            BulletPool_Clear();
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
    const uint16_t bonus_units, MATH16_VECTOR *const homing,
    uint8_t *const slowdown, BOSS_UPDATE *const out)
{
    BOSS_STATE *const state = &fight->state;
    if (state->phase == BOSS_PHASE_EXPLODE_SMALL) {
        M_UpdateExplodeSmall(fight, bonus_units, homing, out);
        return;
    }
    if (state->phase == BOSS_PHASE_EXPLODE_BIG) {
        if (state->phase_frame < 12) {
            EffectPool_SetShakeOffset((MATH16_VECTOR) {
                input->frame % 2 == 0 ? -4 : 4,
                input->frame % 4 <= 1 ? -4 : 4,
            });
        }
        Boss_SetBombingBackground(BOSS_BACKGROUND_TILES_ALL);
        *slowdown = 2;
        if (state->phase_frame % 8 == 0) {
            state->sprite++;
            if (state->sprite >= 12) {
                state->phase++;
                state->phase_frame = 0;
                m_Boss.hidden = true;
                out->disable_bombs = true;
            }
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
        *homing = (MATH16_VECTOR) { -15984, -15984 };
    }
}

bool Boss_FlyRandom(BOSS_FIGHT *const fight, const int16_t frame)
{
    BOSS_STATE *const state = &fight->state;
    if (frame == 0) {
        if (state->current.x < 144 * 16) {
            state->angle = (uint8_t)(Random_RingU16() % 96 - 48);
        } else if (state->current.x > 240 * 16) {
            state->angle = (uint8_t)(48 + (Random_RingU16() & 0x60));
        } else {
            state->angle = (uint8_t)Random_RingU16();
        }
        if ((m_Boss.fly_direction == BOSS_FLY_UP && state->angle < 128)
            || (m_Boss.fly_direction == BOSS_FLY_DOWN && state->angle >= 128)) {
            state->angle = (uint8_t)-state->angle;
        }
        m_Boss.fly_direction = BOSS_FLY_ANY;
    }
    if (frame < 0) {
        return false;
    }
    state->velocity =
        Math16_ToVector(Math16_Wrap(64 - frame * 2), state->angle);
    state->current.x = Math16_Wrap(state->current.x + state->velocity.x);
    state->current.y = Math16_Wrap(state->current.y + state->velocity.y);
    state->sprite =
        state->velocity.x < 0 ? fight->sprite_left : fight->sprite_right;
    if (state->current.y < m_Boss.fly_top) {
        state->current.y = m_Boss.fly_top;
        m_Boss.fly_direction = BOSS_FLY_DOWN;
    } else if (state->current.y > m_Boss.fly_bottom) {
        state->current.y = m_Boss.fly_bottom;
        m_Boss.fly_direction = BOSS_FLY_UP;
    }
    if (state->current.x < m_Boss.fly_left) {
        state->current.x = m_Boss.fly_left;
    } else if (state->current.x > m_Boss.fly_right) {
        state->current.x = m_Boss.fly_right;
    }
    if (frame >= 28) {
        state->sprite = fight->sprite_stay;
        return true;
    }
    return false;
}

void Boss_SetFlightBounds(
    const int16_t left, const int16_t top, const int16_t right,
    const int16_t bottom)
{
    m_Boss.fly_left = left;
    m_Boss.fly_top = top;
    m_Boss.fly_right = right;
    m_Boss.fly_bottom = bottom;
}

bool Boss_FlyTowards(BOSS_FIGHT *const fight, const MATH16_VECTOR target)
{
    BOSS_STATE *const state = &fight->state;
    const bool left = target.x - state->current.x < 0;
    const bool x_done = M_Toward(&state->current.x, target.x, 4);
    state->sprite = left ? fight->sprite_left : fight->sprite_right;
    const bool y_done = M_Toward(&state->current.y, target.y, 2);
    if (!x_done || !y_done) {
        return false;
    }
    state->sprite = fight->sprite_stay;
    return true;
}

void Boss_SetBombingBackground(const BOSS_BACKGROUND background)
{
    ASSERT(m_Boss.begun && !m_Boss.failed);
    ASSERT(
        background >= BOSS_BACKGROUND_TILES_ALL
        && background <= BOSS_BACKGROUND_EX_ALICE);
    m_Boss.view.bombing_background = background;
}

void Boss_DrawBackdrop(
    const int16_t left, const int16_t top, const uint8_t color)
{
    Draw_OpaqueSprite(&m_Boss.assets->backdrop, 0, left, top);
    if (m_Boss.opponent->fill_backdrop != nullptr) {
        m_Boss.opponent->fill_backdrop(color);
    }
}

void Boss_DrawSecondBackdrop(const int16_t left, const int16_t top)
{
    Draw_OpaqueSprite(&m_Boss.assets->alternate_backdrop, 0, left, top);
}

RESULT Boss_DrawEntranceMask(const uint8_t cel, const uint8_t color)
{
    FAIL_IF(cel >= 16, "Boss mask cursor outside owned bank");
    Background_SetMaskColor(color);
    Background_DrawMask(&m_Boss.assets->masks, cel);
    return OK;
}

RESULT Boss_DrawTransitionBackground(
    const BOSS_FIGHT *const fight, const int16_t left, const int16_t top,
    const uint8_t color, BOSS_TILES *const tiles)
{
    *tiles = BOSS_TILES_NONE;
    const BOSS_STATE *const state = &fight->state;
    if (state->phase == BOSS_PHASE_HP_FILL) {
        *tiles =
            state->phase_frame <= 2 ? BOSS_TILES_ALL : BOSS_TILES_INVALIDATE;
    } else if (state->phase == BOSS_PHASE_ENTRANCE) {
        Boss_DrawBackdrop(left, top, color);
        const uint16_t cel = (uint16_t)state->phase_frame / 2;
        FAIL_IF(cel >= 16, "Boss mask cursor outside owned bank");
        Background_InvalidateMask(&m_Boss.assets->masks, (uint8_t)cel);
        Background_DrawInvalidated();
    } else if (state->phase < BOSS_PHASE_EXPLODE_BIG) {
        Boss_DrawBackdrop(left, top, color);
    } else if (state->phase == BOSS_PHASE_EXPLODE_BIG) {
        *tiles = BOSS_TILES_ALL;
    } else {
        *tiles =
            state->phase_frame <= 2 ? BOSS_TILES_ALL : BOSS_TILES_INVALIDATE;
    }
    return OK;
}

RESULT Boss_DrawOpaqueBackground(
    const BOSS_FIGHT *const fight, const int16_t left, const int16_t top,
    const uint8_t color, const uint8_t mask_color, BOSS_TILES *const tiles)
{
    *tiles = BOSS_TILES_NONE;
    const BOSS_STATE *const state = &fight->state;
    if (state->phase == BOSS_PHASE_ENTRANCE) {
        const uint16_t cel = (uint16_t)state->phase_frame / 4;
        FAIL_IF(cel >= 16, "Boss mask cursor outside owned bank");
        if (cel < 8) {
            Background_DrawAll();
        } else {
            Boss_DrawBackdrop(left, top, color);
        }
        return Boss_DrawEntranceMask((uint8_t)cel, mask_color);
    }
    return Boss_DrawTransitionBackground(fight, left, top, color, tiles);
}

RESULT Boss_DrawPattern(
    const BFNT_PATTERN_IMAGE patterns[256], const uint16_t pattern,
    const int16_t left, const int16_t top, const BOSS_PATTERN kind)
{
    BFNT_PATTERN_IMAGE image = {};
    MUST(M_GetPattern(patterns, pattern, &image));
    if (kind == BOSS_PATTERN_LARGE) {
        FAIL_IF(
            image.bank->width < 8 || image.bank->width > 2040
                || image.bank->width % 8 != 0 || image.bank->height == 0
                || image.bank->height > 255,
            "Boss pattern outside scaled geometry domain");
        Draw_PackedLargePattern(image.bank, image.image, left, top);
    } else if (kind == BOSS_PATTERN_ROLL) {
        Draw_PackedPattern(image.bank, image.image, left, top, true);
    } else if (kind == BOSS_PATTERN_WHITE) {
        Draw_PackedPatternMask(
            image.bank, image.image, left, top, 0, 15, false);
    } else {
        Draw_PackedPattern(image.bank, image.image, left, top, false);
    }
    return OK;
}

RESULT Boss_DrawExplosions(
    const BFNT_PATTERN_IMAGE patterns[256], bool *const palette_changed)
{
    MUST(M_DrawSmall(patterns));
    return M_DrawBig(patterns, palette_changed);
}

void Boss_AddFirewave(const int16_t amplitude, const bool right)
{
    for (size_t i = 0; i < 2; i++) {
        BOSS_FIREWAVE *const wave = &m_Boss.firewaves[i];
        if (!wave->alive) {
            *wave = (BOSS_FIREWAVE) {
                .alive = true,
                .right = right,
                .bottom = 16,
                .amplitude = amplitude,
            };
            return;
        }
    }
}

void Boss_UpdateFirewaves(MATH16_VECTOR player, bool *const player_hit)
{
    for (size_t i = 0; i < 2; i++) {
        BOSS_FIREWAVE *const wave = &m_Boss.firewaves[i];
        if (!wave->alive) {
            continue;
        }
        wave->bottom += 4;
        if (wave->bottom >= 384 + 224) {
            wave->alive = false;
        }
    }
    const int16_t column = (int16_t)(player.x / 16);
    for (size_t i = 0; i < 2; i++) {
        const BOSS_FIREWAVE *const wave = &m_Boss.firewaves[i];
        int16_t tops[16] = {};
        int16_t edges[16] = {};
        const size_t count =
            wave->alive ? M_FirewaveBands(wave, tops, edges) : 0;
        for (size_t band = 0; band < count; band++) {
            const uint16_t row = (uint16_t)(player.y / 16 - tops[band]);
            const int16_t reach = wave->right //
                ? (int16_t)(edges[band] + 16 - 32)
                : (int16_t)(edges[band] - 32);
            const bool inside = wave->right ? column > reach : column < reach;
            if (row < 16 && inside) {
                *player_hit = true;
            }
        }
    }
}

RESULT Boss_DrawFirewaves(const BFNT_PATTERN_IMAGE patterns[256], uint8_t color)
{
    const CLIP screen = { 0, 0, 639, 399 };
    for (size_t i = 0; i < 2; i++) {
        const BOSS_FIREWAVE *const wave = &m_Boss.firewaves[i];
        int16_t tops[16] = {};
        int16_t edges[16] = {};
        const size_t count =
            wave->alive ? M_FirewaveBands(wave, tops, edges) : 0;
        BFNT_PATTERN_IMAGE image = {};
        if (count != 0) {
            MUST(M_GetPattern(patterns, 168 + wave->right, &image));
        }
        for (size_t band = 0; band < count; band++) {
            const int16_t top = tops[band];
            const int16_t bottom = (int16_t)(top + 15);
            if (!wave->right && edges[band] > 32) {
                const int16_t right = (int16_t)((edges[band] - 1) / 8 * 8 + 7);
                Draw_BoxFill(&screen, 32, top, right, bottom, color);
            } else if (wave->right && edges[band] + 16 < 416) {
                const int16_t left = (int16_t)((edges[band] + 16) / 8 * 8);
                Draw_BoxFill(&screen, left, top, 415, bottom, color);
            }
            Draw_PackedTinyPattern(
                image.bank, image.image, edges[band], top, 16);
            color = Draw_PackedTinyColor(image.bank, image.image, 16, color);
        }
    }
    return OK;
}
