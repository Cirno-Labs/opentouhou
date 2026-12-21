#include "th09/player/character.h"

#include "th09/anm.h"
#include "th09/ascii.h"
#include "th09/buttons.h"
#include "th09/effect_pool.h"
#include "th09/enemy/pool.h"
#include "th09/game_time.h"
#include "th09/gui.h"
#include "th09/playfield.h"
#include "th09/session.h"
#include "th09/settings.h"
#include "th09/sound.h"
#include "th09/spell_card.h"

#include "core/base/assert.h"
#include "core/base/color.h"
#include "core/base/hook.h"
#include "core/math/common.h"
#include "core/math/x87.h"
#include "stg/angle.h"
#include "stg/chain.h"
#include "stg/random.h"

#include <math.h>
#include <string.h>

#define M_CALC_PRIORITY 0xf
#define M_DRAW_PRIORITY 0xc
#define M_DRAW2_PRIORITY 0xe
#define M_SPARE PLAYER_AREA_COUNT
#define M_ENTRY_FRAMES 30
// The etama.anm script of the drop of kind 0; the others follow.
#define M_DROP_SCRIPT (EFFECT_FIRST_SCRIPT + 0x46)
#define M_DEATH_FRAMES 60
#define M_FOCUS_EFFECT 7
#define M_RESERVED_FOCUS 0
#define M_RESERVED_FOCUS_CHARACTER 2
#define M_LEVEL_MAX 16

// The original's per-character tables at 0x4a19d0 to 0x4a1bd0, one
// entry per file in characters/.
const PLAYER_CHARACTER *const g_PlayerCharacters[16] = {
    [CHARACTER_REIMU] = &g_PlayerCharacterReimu,
    [CHARACTER_MARISA] = &g_PlayerCharacterMarisa,
    [CHARACTER_SAKUYA] = &g_PlayerCharacterSakuya,
    [CHARACTER_YOUMU] = &g_PlayerCharacterYoumu,
    [CHARACTER_REISEN] = &g_PlayerCharacterReisen,
    [CHARACTER_CIRNO] = &g_PlayerCharacterCirno,
    [CHARACTER_LYRICA] = &g_PlayerCharacterLyrica,
    [CHARACTER_MYSTIA] = &g_PlayerCharacterMystia,
    [CHARACTER_TEWI] = &g_PlayerCharacterTewi,
    [CHARACTER_YUUKA] = &g_PlayerCharacterYuuka,
    [CHARACTER_AYA] = &g_PlayerCharacterAya,
    [CHARACTER_MEDICINE] = &g_PlayerCharacterMedicine,
    [CHARACTER_KOMACHI] = &g_PlayerCharacterKomachi,
    [CHARACTER_EIKI] = &g_PlayerCharacterEiki,
    [CHARACTER_MERLIN] = &g_PlayerCharacterMerlin,
    [CHARACTER_LUNASA] = &g_PlayerCharacterLunasa,
};

// The speed of the bullets that attacks and drops send, by difficulty: so
// much per rank, plus a base.
static const float m_AttackSpeeds[DIFFICULTY_COUNT][2] = {
    { 0.04f, 0.9f }, { 0.05f, 1.1f }, { 0.08f, 1.3f },
    { 0.11f, 1.3f }, { 0.04f, 1.6f },
};

static const float m_DropSpeeds[DIFFICULTY_COUNT][2] = {
    { 0.04f, 0.9f }, { 0.05f, 1.1f }, { 0.08f, 1.3f },
    { 0.1f, 1.7f },  { 0.08f, 1.5f },
};

typedef struct {
    CHAIN_ELEM calc;
    CHAIN_ELEM draw;
    CHAIN_ELEM draw2;
    SIDE_ID side;
    SHOT_TYPE shot_type;
} M_ELEMS;

static PLAYER m_Players[SIDE_SHARED];
static M_ELEMS m_Elems[SIDE_SHARED];

const PLAYER *const g_Players = m_Players;

static PLAYER *M_Get(const SIDE_ID side)
{
    ASSERT(side == SIDE_P1 || side == SIDE_P2);
    return &m_Players[side];
}

static void M_PlaySound(const SIDE_ID side, const int32_t sound)
{
    const int32_t pan = side == SIDE_P1 ? -SOUND_SIDE_PAN : SOUND_SIDE_PAN;
    Sound_PlayEffectPanned(sound, pan);
}

static int32_t M_Frames(const TIMER *const timer)
{
    return timer->current;
}

// Hit areas

static void M_ResetArea(PLAYER_AREA *const area)
{
    *area = (PLAYER_AREA) { .damage_interval = 1 };
}

// Takes the last free area, or the spare when one is left.
static PLAYER_AREA *M_AllocArea(
    PLAYER *const player, const VEC3 pos, const int32_t frames_left,
    const int32_t delay)
{
    PLAYER_AREA *area = &player->areas.items[M_SPARE];
    if (player->areas.free_count > 1) {
        player->areas.free_count--;
        area = player->areas.free[player->areas.free_count];
        player->areas.free[player->areas.free_count] = nullptr;
        player->areas.active[player->areas.active_count] = area;
        player->areas.active_count++;
    }
    M_ResetArea(area);
    area->active = true;
    area->x = pos.x;
    area->y = pos.y;
    area->frames_left = frames_left;
    area->delay = delay;
    return area;
}

PLAYER_AREA *Player_AddArea(
    const SIDE_ID side, const PLAYER_AREA_KIND kind, const VEC3 pos,
    const float width, const float height, const int32_t damage,
    const int32_t frames_left, const int32_t delay)
{
    PLAYER_AREA *const area = M_AllocArea(M_Get(side), pos, frames_left, delay);
    area->width = width * 0.5f;
    area->height = height * 0.5f;
    area->damage = damage;
    area->kind = kind;
    return area;
}

PLAYER_AREA *Player_AddAreaCircle(
    const SIDE_ID side, const PLAYER_AREA_KIND kind, const VEC3 pos,
    const float radius, const float growth, const int32_t damage,
    const int32_t frames_left, const int32_t delay)
{
    PLAYER_AREA *const area = M_AllocArea(M_Get(side), pos, frames_left, delay);
    area->radius = radius;
    area->radius_growth = growth;
    area->damage = damage;
    area->kind = kind;
    return area;
}

// Returns whether the area ends this frame.
static bool M_StepArea(PLAYER_AREA *const area)
{
    if (area->delay > 0) {
        area->delay--;
        return false;
    }
    area->frames_left--;
    area->radius += area->radius_growth;
    area->width += area->width_growth;
    area->height += area->height_growth;
    return area->frames_left <= 0;
}

// Runs the areas in use, freeing those that end. The spare runs too and
// ends the list while it is active, except while it waits: then the end
// of the list stays as it was.
static void M_UpdateAreas(PLAYER *const player)
{
    int32_t i = 0;
    while (i < player->areas.active_count) {
        PLAYER_AREA *const area = player->areas.active[i];
        if (!M_StepArea(area)) {
            i++;
            continue;
        }
        area->active = false;
        player->areas.free[player->areas.free_count] = area;
        player->areas.free_count++;
        // The list ends with nullptr, which moves up too.
        for (int32_t j = i; player->areas.active[j] != nullptr; j++) {
            player->areas.active[j] = player->areas.active[j + 1];
        }
        player->areas.active_count--;
    }
    PLAYER_AREA *const spare = &player->areas.items[M_SPARE];
    if (!spare->active) {
        player->areas.active[player->areas.active_count] = nullptr;
        return;
    }
    if (spare->delay > 0) {
        spare->delay--;
        return;
    }
    if (M_StepArea(spare)) {
        spare->active = false;
    } else {
        player->areas.active[player->areas.active_count] = spare;
    }
}

// Turns in by +angle into out, as Rotate2D (0x42af40): Angle_Rotate2D by
// -angle up to rounding. cos stays unrounded into its multiplies and sin
// is rounded first. out may be in: the new y then uses the new x.
static void M_Turn2D(VEC3 *const out, const VEC3 *const in, const float angle)
{
    const float s = X87_Sin(angle);
    float c_x = 0.0f;
    float c_y = 0.0f;
    float unused = 0.0f;
    X87_SinCosScale(angle, in->y, &c_y, &unused);
    X87_SinCosScale(angle, in->x, &c_x, &unused);
    out->x = c_x - s * in->y;
    out->y = c_y + s * in->x;
}

static bool M_AreaTouches(const PLAYER_AREA *const area, const VEC3 pos)
{
    if (area->radius != 0.0f) {
        const float dx = pos.x - area->x;
        const float dy = pos.y - area->y;
        return dx * dx + dy * dy < area->radius * area->radius;
    }
    if (area->angle != 0.0f) {
        const VEC3 d = { pos.x - area->x, pos.y - area->y, 0.0f };
        VEC3 rot = {};
        M_Turn2D(&rot, &d, -area->angle);
        return -area->width <= rot.x && rot.x <= area->width
            && -area->height <= rot.y && rot.y <= area->height;
    }
    const float min_x = area->x - area->width;
    const float min_y = area->y - area->height;
    const float max_x = area->width + area->x;
    const float max_y = area->height + area->y;
    return !(min_x > pos.x || max_x < pos.x || min_y > pos.y || max_y < pos.y);
}

// Returns pos in the camera's play area on the screen, moved by up to
// scatter each way.
static VEC3 M_ScatterOnScreen(const VEC3 pos, const float scatter)
{
    VEC3 at = Playfield_ToScreen(g_Playfield->camera, pos);
    at.x += Random_F32SignedInRange(scatter);
    at.y += Random_F32SignedInRange(scatter);
    at.z = 0.0f;
    return at;
}

// Returns a random point of the top 128 rows of a play area, where sent
// effects go.
static VEC3 M_RandomTarget(void)
{
    VEC3 target = {};
    target.x = Random_F32SignedInRange(g_Playfield->area.width * 0.5f - 8.0f);
    target.y = Random_F32InRange(128.0f);
    return target;
}

// Sends a cleared bullet with look to the other side and counts it.
static void M_SendBullet(
    PLAYER *const player, const SIDE_ID side, const VEC3 pos,
    const PLAYER_BULLET_LOOK *const look)
{
    VEC3 at = Playfield_ToScreen(g_Playfield->camera, pos);
    at.z = 0.0f;
    const EFFECT_SEND send = {
        .from = (SIDE_ID)look->side,
        .sprite = look->sprite,
        .color = look->color,
        .speed = look->speed,
        .sent_count = (int8_t)look->kind,
    };
    EffectPool_Send(EFFECT_SEND_BULLET, at, M_RandomTarget(), &send);
    Playfield_SetCamera(side);
    Player_AddGauge(side, 0.2f);
    M_PlaySound(side, SOUND_EFFECT_ERASE);
    const int32_t kills = player->combo.kills;
    const int32_t attack =
        (g_Session->run.difficulty >= DIFFICULTY_LUNATIC ? 1 : 0) + 2;
    Player_AddCombo(side, pos, attack, 2, 0, kills > 100 ? 1000 : kills * 10);
    Session_AddScore(side, 50);
}

// CheckHitAreas differs from the original's by 32 bytes in the decomp, all
// layout: the asm takes the same branches in the same order.
PLAYER_CONTACT Player_CheckHitAreas(
    const SIDE_ID side, const VEC3 pos, const PLAYER_BULLET_LOOK *const look)
{
    PLAYER *const player = M_Get(side);
    for (int32_t i = 0;; i++) {
        PLAYER_AREA *const area = player->areas.active[i];
        if (area == nullptr) {
            return PLAYER_CONTACT_NONE;
        }
        if (area->kind != PLAYER_AREA_CLEAR && area->kind != PLAYER_AREA_SEND
            && area->kind != PLAYER_AREA_SEND_ALSO) {
            continue;
        }
        if (area->delay > 0 || !M_AreaTouches(area, pos)) {
            continue;
        }
        if (area->kind == PLAYER_AREA_CLEAR) {
            area->hits++;
            return PLAYER_CONTACT_CLEARED;
        }
        if (look != nullptr && look->sprite == 0) {
            M_SendBullet(player, side, pos, look);
            area->hits++;
            return PLAYER_CONTACT_CLEARED;
        }
    }
}

PLAYER_CONTACT Player_CheckGraze(
    const SIDE_ID side, const VEC3 pos, const VEC3 size,
    const PLAYER_BULLET_LOOK *const look)
{
    if (Player_CheckHitAreas(side, pos, look) != PLAYER_CONTACT_NONE) {
        return PLAYER_CONTACT_CLEARED;
    }
    const PLAYER *const player = M_Get(side);
    const float start_x = pos.x - size.x / 2.0f - 60.0f;
    const float start_y = pos.y - size.y / 2.0f - 60.0f;
    const float end_x = size.x / 2.0f + pos.x + 60.0f;
    const float end_y = size.y / 2.0f + pos.y + 60.0f;
    if (player->box.graze_min.x > end_x || player->box.graze_max.x < start_x
        || player->box.graze_min.y > end_y
        || player->box.graze_max.y < start_y) {
        return PLAYER_CONTACT_NONE;
    }
    return PLAYER_CONTACT_BOX;
}

// Gauge

void Player_AddGauge(const SIDE_ID side, const float amount)
{
    PLAYER *const player = M_Get(side);
    const int32_t before = (int32_t)player->shots.gauge / 100;
    player->shots.gauge += amount;
    if (g_Session->run.characters[side] == CHARACTER_MARISA) {
        player->shots.gauge += amount * 0.15f;
    }
    if (player->shots.gauge >= PLAYER_GAUGE_MAX) {
        player->shots.gauge = PLAYER_GAUGE_MAX;
    }
    const int32_t after = (int32_t)player->shots.gauge / 100;
    if (before != after) {
        Gui_ShowLevel(side, after);
    }
}

void Player_SubGauge(const SIDE_ID side, const float amount)
{
    PLAYER *const player = M_Get(side);
    if (player->shots.gauge - amount < 1.0f) {
        player->shots.gauge = 1.0f;
    } else {
        player->shots.gauge -= amount;
    }
}

// Clears around the player for frames, with the boss attack of level.
static void M_StartClearCircle(PLAYER *const player, const int32_t level)
{
    static const int32_t frames[3] = { 0x30, 0x40, 0x80 };
    static const float growths[3] = { 4.0f, 4.0f, 3.5f };
    const SIDE_ID side = (SIDE_ID)(player - m_Players);
    Player_AddAreaCircle(
        side, PLAYER_AREA_CLEAR, player->pos, 0.0f, growths[level], 0,
        frames[level], 0);
    Player_AddAreaCircle(
        side, PLAYER_AREA_SPELL, player->pos, 0.0f, growths[level], 2,
        frames[level], 0);
    player->state.value = PLAYER_INVULNERABLE;
    Timer_Set(&player->state.timer, frames[level]);
    EffectPool_Spawn(
        side, (EFFECT_TYPE)(13 + level), player->pos, 1, COLOR_WHITE);
}

// Starts the boss attack of level on the other side and clears around the
// player.
// Returns whether a boss of level 3 runs on the side other than side.
static bool M_OtherHasBoss(const SIDE_ID side)
{
    const SIDE_ID other = side == SIDE_P1 ? SIDE_P2 : SIDE_P1;
    return EnemyPool_FindAttack(other, 3) != nullptr;
}

static void M_StartBossAttack(PLAYER *const player, const int32_t level)
{
    const SIDE_ID side = (SIDE_ID)(player - m_Players);
    const SIDE_ID other = side == SIDE_P1 ? SIDE_P2 : SIDE_P1;
    SpellCard_Start(other, (SPELL_CARD_LEVEL)level);
    M_StartClearCircle(player, level);
}

// Combo

static uint32_t M_ComboColor(const int32_t value)
{
    if (value >= 300000) {
        return COLOR_ARGB(0xff, 0xff, 0xff, 0x00);
    }
    if (value >= 100000) {
        return COLOR_ARGB(0xff, 0xff, 0xff, 0xc0);
    }
    return COLOR_WHITE;
}

// Sends a spirit of level 1 from pos to the other side, while it has
// fewer than 25.
static void M_SendSpirit(const SIDE_ID side, const VEC3 pos, const int32_t rank)
{
    const SIDE_ID other = side == SIDE_P1 ? SIDE_P2 : SIDE_P1;
    if (g_EnemyPools[other].spirit_count >= 25) {
        return;
    }
    const VEC3 at = M_ScatterOnScreen(pos, 32.0f);
    const EFFECT_SEND sent = { .from = side, .color = 1 };
    EFFECT *const effect =
        EffectPool_Send(EFFECT_SEND_SPIRIT, at, M_RandomTarget(), &sent);
    Playfield_SetCamera(side);
    effect->send.load.speed =
        Random_F32InRange(0.5f) * 0.016666668f + (float)rank * 0.0016666667f;
}

// Starts boss attacks on the other side as the combo's value passes
// 500000: level 3, and the boss too while none runs there; 300000: the
// boss while none runs there; 100000: the boss.
static void M_SendComboAttacks(
    const SIDE_ID side, const int32_t before, const int32_t value)
{
    const SIDE_ID other = side == SIDE_P1 ? SIDE_P2 : SIDE_P1;
    if (value >= 500000 && before < 500000) {
        SpellCard_Start(other, SPELL_CARD_LEVEL_3);
        if (!M_OtherHasBoss(side)) {
            SpellCard_Start(other, SPELL_CARD_BOSS);
        }
    } else if (value >= 300000 && before < 300000) {
        if (!M_OtherHasBoss(side)) {
            SpellCard_Start(other, SPELL_CARD_BOSS);
        }
    } else if (value >= 100000 && before < 100000) {
        SpellCard_Start(other, SPELL_CARD_BOSS);
    }
}

void Player_AddCombo(
    const SIDE_ID side, const VEC3 pos, int32_t attack, const int32_t spirit,
    const int32_t extra, const int32_t value)
{
    PLAYER *const player = M_Get(side);
    PLAYER_COMBO *const combo = &player->combo;
    const int32_t before = combo->value;
    if (g_Gui->round.decided) {
        return;
    }
    combo->idle_frames = 0;
    combo->count++;
    if (combo->max_count < combo->count) {
        combo->max_count = combo->count;
    }
    combo->value += g_Session->rank.value * value / 10 + value;
    if (combo->value % 10 != 0) {
        combo->value = combo->value - combo->value % 10 + 10;
    }
    if (combo->value > 999990) {
        combo->value = 999990;
        Session_AddScore(side, 5000);
    }
    M_SendComboAttacks(side, before, combo->value);
    const int32_t shown = combo->value >= 999990 ? -1 : combo->value;
    const int32_t every = combo->count < 10 ? 2 : combo->count < 30 ? 5 : 10;
    if (combo->count % every == 0) {
        Ascii_AddPopup(side, pos, shown, M_ComboColor(combo->value));
    }
    if (attack != 0) {
        if (g_Session->run.difficulty == DIFFICULTY_HARD) {
            attack = attack * 5 / 4;
        } else if (g_Session->run.difficulty == DIFFICULTY_LUNATIC) {
            attack = attack * 4 / 3;
        }
        combo->attack_points += attack;
        combo->spirit_points += spirit;
        combo->extra_points += extra;
        if (player->character->combo != nullptr) {
            player->character->combo(side, pos, combo);
        }
        // Each threshold passed sends a spirit or a bullet to the other
        // side.
        const int32_t rank = g_Session->rank.value;
        while (combo->spirit_points >= 60 - rank * 3 / 2) {
            M_SendSpirit(side, pos, rank);
            combo->spirit_points += rank * 2 - 60;
            combo->attack_points -= 10;
            if (combo->attack_points < 0) {
                combo->attack_points = 0;
            }
        }
        while (combo->attack_points >= (30 - rank) * 4) {
            const VEC3 at = M_ScatterOnScreen(pos, 32.0f);
            const float *const speed =
                m_AttackSpeeds[g_Session->run.difficulty];
            const EFFECT_SEND bullet = {
                .from = side,
                .color = 4,
                .speed = (float)rank * speed[0] + speed[1],
            };
            EffectPool_Send(EFFECT_SEND_BULLET, at, M_RandomTarget(), &bullet);
            Playfield_SetCamera(side);
            combo->attack_points += rank * 4 - 120;
        }
    }
    const int32_t frames = M_Frames(&combo->timer);
    if (frames < 60) {
        const int32_t added = frames < 30 ? 30 : frames < 50 ? 5 : 2;
        Timer_AddAt(&combo->timer, added, GameTime_GetSpeed());
    }
    if (combo->bonus <= combo->value) {
        combo->bonus = combo->value;
        Timer_Set(&combo->bonus_timer, M_Frames(&combo->timer) + 45);
    }
}

static void M_EndCombo(const SIDE_ID side, PLAYER_COMBO *const combo)
{
    Timer_Set(&combo->timer, 0);
    combo->count = 0;
    combo->kills = 0;
    Session_AddScore(side, combo->bonus);
    combo->bonus = 0;
    combo->value = 0;
    Timer_Set(&combo->bonus_timer, 0);
}

static void M_UpdateCombo(const SIDE_ID side, PLAYER_COMBO *const combo)
{
    if (M_Frames(&combo->timer) > 0) {
        combo->idle_frames = 0;
        Timer_SubAt(&combo->timer, 1, GameTime_GetSpeed());
        if (M_Frames(&combo->timer) <= 0) {
            Timer_Set(&combo->timer, 0);
            combo->count = 0;
            combo->kills = 0;
        }
    }
    if (M_Frames(&combo->bonus_timer) > 0) {
        Timer_SubAt(&combo->bonus_timer, 1, GameTime_GetSpeed());
        if (M_Frames(&combo->bonus_timer) <= 0) {
            Session_AddScore(side, combo->bonus);
            combo->bonus = 0;
            combo->value = 0;
            Timer_Set(&combo->bonus_timer, 0);
        }
    }
}

// Drops

void Player_AddDrop(const SIDE_ID side, const int32_t kind, const VEC3 pos)
{
    if (g_Gui->round.state != GUI_ROUND_PLAYING) {
        return;
    }
    PLAYER *const player = M_Get(side);
    for (int32_t i = 0; i < PLAYER_DROP_COUNT; i++) {
        PLAYER_DROP *const drop = &player->drops[i];
        if (drop->shown) {
            continue;
        }
        drop->kind = kind;
        drop->pos = pos;
        drop->velocity = (VEC3) { 0.0f, -1.5f, 0.0f };
        drop->shown = true;
        Anm_StartScriptAtOrigin(&drop->vm, M_DROP_SCRIPT + kind);
        return;
    }
}

void Player_CountKill(
    const SIDE_ID side, const VEC3 pos, const int32_t attack,
    const int32_t spirit, const int32_t extra, const int32_t value)
{
    M_Get(side)->combo.kills++;
    Player_AddCombo(side, pos, attack, spirit, extra, value);
}

void Player_RestartCombo(const SIDE_ID side)
{
    PLAYER_COMBO *const combo = &M_Get(side)->combo;
    Timer_Set(&combo->timer, 0);
    combo->count = 0;
    combo->kills = 0;
}

void Player_OfferTarget(const SIDE_ID side, const VEC3 pos)
{
    PLAYER *const player = M_Get(side);
    const VEC3 kept = Vec3_Sub(player->orb_target, player->pos);
    const VEC3 offered = Vec3_Sub(pos, player->pos);
    if (kept.x * kept.x + kept.y * kept.y
        > offered.x * offered.x + offered.y * offered.y) {
        player->orb_target = pos;
    }
}

void Player_SetInvulnerable(const SIDE_ID side, const int32_t frames)
{
    PLAYER *const player = M_Get(side);
    Timer_Set(&player->state.timer, frames);
    player->state.value = PLAYER_INVULNERABLE;
}

// Sends rank + 10 + difficulty * 2 bullets to the other side from around
// the player, each 2 frames after the one before.
static void M_SendDropBullets(const PLAYER *const player, const SIDE_ID side)
{
    const int32_t difficulty = g_Session->run.difficulty;
    const int32_t count = g_Session->rank.value + 10 + difficulty * 2;
    const float *const speed = m_DropSpeeds[difficulty];
    Playfield_SetCamera(side);
    for (int32_t i = 0; i < count; i++) {
        const VEC3 at = M_ScatterOnScreen(player->pos, 64.0f);
        const EFFECT_SEND bullet = {
            .from = side,
            .sprite = 3,
            .color = 4,
            .speed = (float)g_Session->rank.value * speed[0] + speed[1],
            .wait = (float)i * 2.0f,
        };
        EffectPool_Send(EFFECT_SEND_BULLET, at, M_RandomTarget(), &bullet);
    }
}

static void M_CollectDrop(
    PLAYER *const player, const SIDE_ID side, int32_t kind)
{
    switch (kind) {
    case 0:
        Player_AddGauge(side, PLAYER_GAUGE_MAX);
        break;
    case 1:
        M_SendDropBullets(player, side);
        break;
    case 2:
        Player_AddCombo(side, player->pos, 1, 0, 400, 0);
        break;
    case 3:
        Player_AddCombo(side, player->pos, 0, 0, 0, 70000);
        break;
    default:
        break;
    }
}

static void M_UpdateDrops(PLAYER *const player, const SIDE_ID side)
{
    const float near = player->shot_type->near_size;
    const VEC3 size = { near, near, 16.0f };
    player->drop_x = -1000.0f;
    for (int32_t i = 0; i < PLAYER_DROP_COUNT; i++) {
        PLAYER_DROP *const drop = &player->drops[i];
        if (!drop->shown) {
            continue;
        }
        drop->pos = Vec3_Add(drop->pos, drop->velocity);
        if (drop->pos.y >= 464.0f) {
            drop->shown = false;
            continue;
        }
        drop->velocity.y =
            drop->velocity.y < 3.0f ? drop->velocity.y + 0.03f : 3.0f;
        if (Player_TouchesNearBox(side, drop->pos, size)) {
            M_CollectDrop(player, side, drop->kind);
            drop->shown = false;
            M_PlaySound(side, SOUND_EFFECT_POWER_UP);
            // The original's particles reuse i, which ends the loop after
            // a drop of kind 1.
            if (drop->kind == 1) {
                return;
            }
            continue;
        }
        player->drop_x = drop->pos.x;
        player->drop_y = 400.0f - (400.0f - drop->pos.y) * 0.5f;
    }
}

// Tests

float Player_GetAngleFrom(const SIDE_ID side, const VEC3 pos)
{
    const PLAYER *const player = M_Get(side);
    const float dx = player->pos.x - pos.x;
    const float dy = player->pos.y - pos.y;
    if (dy == 0.0f && dx == 0.0f) {
        return MATH_HALF_PI;
    }
    return X87_Atan2(dy, dx);
}

float Player_GetAngleTo(const SIDE_ID side, const VEC3 pos)
{
    const PLAYER *const player = M_Get(side);
    const float dx = pos.x - player->pos.x;
    const float dy = pos.y - player->pos.y;
    if (dy == 0.0f && dx == 0.0f) {
        return MATH_HALF_PI;
    }
    return X87_Atan2(dy, dx);
}

static bool M_BoxesTouch(
    const VEC3 start, const VEC3 end, const VEC3 min, const VEC3 max)
{
    return !(
        min.x > end.x || max.x < start.x || min.y > end.y || max.y < start.y);
}

bool Player_CheckHitBox(const SIDE_ID side, const VEC3 pos, const VEC3 size)
{
    const PLAYER *const player = M_Get(side);
    const VEC3 start = { pos.x - size.x, pos.y - size.y, 0.0f };
    const VEC3 end = { pos.x + size.x, size.y + pos.y, 0.0f };
    return M_BoxesTouch(
        start, end, player->box.hitbox_min, player->box.hitbox_max);
}

bool Player_CheckHitCircle(
    const SIDE_ID side, const VEC3 pos, const float radius)
{
    const PLAYER *const player = M_Get(side);
    const float dx = player->pos.x - pos.x;
    const float dy = player->pos.y - pos.y;
    const float reach = radius + player->shot_type->hitbox_size;
    return dx * dx + dy * dy < reach * reach;
}

bool Player_TouchesNearBox(const SIDE_ID side, const VEC3 pos, const VEC3 size)
{
    const PLAYER *const player = M_Get(side);
    if (player->state.value != PLAYER_ALIVE
        && player->state.value != PLAYER_INVULNERABLE) {
        return false;
    }
    const VEC3 start = { pos.x - size.x / 2.0f, pos.y - size.y / 2.0f, 0.0f };
    const VEC3 end = { pos.x + size.x / 2.0f, pos.y + size.y / 2.0f, 0.0f };
    return M_BoxesTouch(start, end, player->box.near_min, player->box.near_max);
}

PLAYER_CONTACT Player_CheckLaserHit(
    const SIDE_ID side, const VEC3 pos, const VEC3 size, const VEC3 origin,
    const float angle, const bool can_graze)
{
    const PLAYER *const player = M_Get(side);
    const VEC3 from_origin = Vec3_Sub(player->pos, origin);
    VEC3 turned = {};
    M_Turn2D(&turned, &from_origin, -angle);
    turned.z = 0.0f;
    const VEC3 at = Vec3_Add(turned, origin);
    const VEC3 box_min = Vec3_Sub(at, player->box.hitbox_size);
    const VEC3 box_max = Vec3_Add(at, player->box.hitbox_size);
    VEC3 start = Vec3_Sub(pos, size);
    VEC3 end = Vec3_Add(pos, size);
    if (M_BoxesTouch(start, end, box_min, box_max)) {
        return PLAYER_CONTACT_BOX;
    }
    if (!can_graze) {
        return PLAYER_CONTACT_NONE;
    }
    start.x -= 48.0f;
    start.y -= 48.0f;
    end.x += 48.0f;
    end.y += 48.0f;
    if (!M_BoxesTouch(start, end, box_min, box_max)) {
        return PLAYER_CONTACT_NONE;
    }
    return PLAYER_CONTACT_GRAZE;
}

// Shots

void Player_FireShot(
    const SIDE_ID side, PLAYER_BULLET *const bullet, const SHOT *const shot)
{
    const PLAYER *const player = M_Get(side);
    bullet->pos =
        shot->option == 0 ? player->pos : player->options[shot->option - 1].pos;
    bullet->pos.x += shot->offset_x;
    bullet->pos.y += shot->offset_y;
    bullet->pos.z = 0.495f;
    bullet->size = (VEC3) { shot->size_x, shot->size_y, 1.0f };
    bullet->angle = shot->angle;
    bullet->speed = shot->speed;
    X87_SinCosScale(
        shot->angle, shot->speed, &bullet->velocity.x, &bullet->velocity.y);
    Timer_Set(&bullet->timer, 0);
    bullet->type = shot->type;
    bullet->damage = shot->damage;
    bullet->script = shot->script;
    if (shot->sound >= 0) {
        Sound_PlayEffectAt(shot->sound, player->pos.x);
    }
    Anm_StartScript(&bullet->vm, PLAYER_FIRST_SPRITE(side) + shot->script + 5);
    bullet->hit_blue = false;
}

// Fires the shots of table on frame into the free bullets: each bullet
// takes the first shot from the last one tried that fires.
static void M_FireShots(
    PLAYER *const player, const int32_t frame, const int32_t table)
{
    const SIDE_ID side = (SIDE_ID)(player - m_Players);
    const SHOT_TABLE *const shots = &player->shot_type->tables[table];
    int32_t s = 0;
    for (int32_t i = 0; i < PLAYER_BULLET_COUNT; i++) {
        PLAYER_BULLET *const bullet = &player->bullets[i];
        if (bullet->state != PLAYER_BULLET_FREE) {
            continue;
        }
        bool fired = false;
        while (!fired) {
            const SHOT *const shot = &shots->shots[s];
            if (shot->fire != nullptr) {
                fired = shot->fire(side, bullet, frame, shot);
            } else if (frame == shot->frame) {
                Player_FireShot(side, bullet, shot);
                fired = true;
            }
            if (fired) {
                bullet->state = PLAYER_BULLET_FLYING;
                bullet->shot = shot;
            }
            s++;
            if (s >= shots->count) {
                return;
            }
        }
    }
}

void Player_FireShots(
    const SIDE_ID side, const int32_t frame, const int32_t table)
{
    M_FireShots(M_Get(side), frame, table);
}

static void M_UpdateBullets(PLAYER *const player, const SIDE_ID side)
{
    if (g_Session->match.frozen[side]) {
        return;
    }
    const float speed = GameTime_GetSpeed();
    for (int32_t i = 0; i < PLAYER_BULLET_COUNT; i++) {
        PLAYER_BULLET *const bullet = &player->bullets[i];
        if (bullet->state == PLAYER_BULLET_FREE) {
            continue;
        }
        if (bullet->shot->update != nullptr
            && bullet->shot->update(side, bullet)) {
            bullet->state = PLAYER_BULLET_FREE;
            continue;
        }
        bullet->pos.x += speed * bullet->velocity.x;
        bullet->pos.y += speed * bullet->velocity.y;
        const ANM_SPRITE *const sprite = Anm_GetSpriteEntry(bullet->vm.sprite);
        if (bullet->type != 2 && sprite != nullptr
            && !Playfield_IsInArea(
                bullet->pos.x, bullet->pos.y, sprite->width, sprite->height)) {
            bullet->state = PLAYER_BULLET_FREE;
        }
        if (Anm_Step(&bullet->vm)) {
            bullet->state = PLAYER_BULLET_FREE;
        }
        Timer_TickAt(&bullet->timer, speed);
    }
}

// The bullets that hit stop and turn to their hit script; an exploding one
// starts a damage circle at the first bullet, as the original does.
static int32_t M_BulletDamage(
    PLAYER *const player, const SIDE_ID side, const VEC3 pos,
    const VEC3 enemy_min, const VEC3 enemy_max)
{
    int32_t damage = 0;
    for (int32_t i = 0; i < PLAYER_BULLET_COUNT; i++) {
        PLAYER_BULLET *const bullet = &player->bullets[i];
        if (bullet->state != PLAYER_BULLET_FLYING) {
            continue;
        }
        const VEC3 half = Vec3_Scale(bullet->size, 0.5f);
        const VEC3 min = Vec3_Sub(bullet->pos, half);
        const VEC3 max = Vec3_Add(bullet->pos, half);
        if (min.y > enemy_max.y || min.x > enemy_max.x || max.y < enemy_min.y
            || max.x < enemy_min.x) {
            continue;
        }
        if (bullet->type == 2 && bullet->timer.current % 2 != 0) {
            continue;
        }
        if (bullet->shot->hit != nullptr
            && bullet->shot->hit(side, bullet, pos)) {
            continue;
        }
        damage += bullet->damage;
        if (bullet->type == 2 || bullet->type == 3) {
            continue;
        }
        const float rotation = bullet->vm.rotation.z;
        Anm_StartScript(
            &bullet->vm, PLAYER_FIRST_SPRITE(side) + bullet->script + 6);
        bullet->vm.rotation.z = rotation;
        bullet->pos.z = 0.1f;
        bullet->state = PLAYER_BULLET_HIT;
        bullet->velocity.x /= 8.0f;
        bullet->velocity.y /= 8.0f;
        if (bullet->type == 4) {
            const VEC3 at = player->bullets[0].pos;
            EffectPool_SpawnReserved(side, 0x22, at, 6, COLOR_WHITE);
            Player_AddAreaCircle(
                side, PLAYER_AREA_DAMAGE, at, 0.0f, 1.6f, 6, 0x46, 0);
            M_PlaySound(side, SOUND_EFFECT_LASER_0);
        }
    }
    return damage;
}

static bool M_AreaDamages(
    const PLAYER_AREA *const area, const VEC3 pos, const VEC3 size,
    const VEC3 enemy_min, const VEC3 enemy_max)
{
    if (area->radius != 0.0f) {
        const float dx = area->x - pos.x;
        const float dy = area->y - pos.y;
        return area->radius * area->radius >= dx * dx + dy * dy;
    }
    if (area->angle == 0.0f) {
        return !(
            area->x - area->width > enemy_max.x
            || area->width + area->x < enemy_min.x
            || area->y - area->height > enemy_max.y
            || area->height + area->y < enemy_min.y);
    }
    const VEC3 from_area = { pos.x - area->x, pos.y - area->y, 0.0f };
    VEC3 turned = {};
    M_Turn2D(&turned, &from_area, -area->angle);
    return !(
        -area->width > size.x / 2.0f + turned.x
        || area->width < turned.x - size.x / 2.0f
        || -area->height > size.y / 2.0f + turned.y
        || area->height < turned.y - size.y / 2.0f);
}

int32_t Player_CalcDamage(
    const SIDE_ID side, const VEC3 pos, const VEC3 size,
    int32_t *const bullet_damage, int32_t *const spell_damage)
{
    PLAYER *const player = M_Get(side);
    if (!Timer_HasTicked(&player->state.timer)) {
        return 0;
    }
    const VEC3 half = Vec3_Scale(size, 0.5f);
    const VEC3 enemy_min = Vec3_Sub(pos, half);
    const VEC3 enemy_max = Vec3_Add(pos, half);
    int32_t damage = M_BulletDamage(player, side, pos, enemy_min, enemy_max);
    *bullet_damage = damage;
    for (PLAYER_AREA **it = player->areas.active; *it != nullptr; it++) {
        PLAYER_AREA *const area = *it;
        if (area->kind != PLAYER_AREA_DAMAGE && area->kind != PLAYER_AREA_SEND
            && area->kind != PLAYER_AREA_SPELL) {
            continue;
        }
        if (area->delay > 0 || area->frames_left % area->damage_interval != 0) {
            continue;
        }
        if (!M_AreaDamages(area, pos, size, enemy_min, enemy_max)) {
            continue;
        }
        damage += area->damage;
        area->hits += area->damage;
        if (area->max_damage > 0 && area->max_damage <= area->hits) {
            area->damage = 0;
            damage -= area->hits - area->max_damage;
        }
        if (area->kind == PLAYER_AREA_SPELL) {
            *spell_damage += area->damage;
        }
    }
    return damage;
}

// Starts a boss attack by the charge, which releases with 100 or more.
static void M_ReleaseCharge(PLAYER *const player, const SIDE_ID side)
{
    if (player->shots.charge >= 100.0f) {
        player->shots.charging = true;
        Timer_Set(&player->shots.charge_shot, 0);
        Timer_Set(&player->state.release_guard, 8);
        // The top level needs no boss of level 3 on the other side.
        if (player->shots.charge >= 400.0f && !M_OtherHasBoss(side)) {
            M_StartBossAttack(player, 2);
            Player_SubGauge(side, 300.0f);
        } else if (player->shots.charge >= 300.0f) {
            M_StartBossAttack(player, 1);
            Player_SubGauge(side, 200.0f);
        } else if (player->shots.charge >= 200.0f) {
            Player_SubGauge(side, 100.0f);
            M_StartBossAttack(player, 0);
        }
    }
    Gui_HideCharge(side);
    Timer_Set(&player->shots.charge_hold, -1);
    player->shots.charge = 0.0f;
    if (M_Frames(&player->shots.shot_cooldown) > 0) {
        Timer_SubAt(&player->shots.shot_cooldown, 1, GameTime_GetSpeed());
    }
}

// Raises the charge while it is held. Returns whether it releases.
static bool M_HoldCharge(PLAYER *const player, const SIDE_ID side)
{
    const float speed = GameTime_GetSpeed();
    Timer_TickAt(&player->shots.charge_hold, speed);
    if (M_Frames(&player->shots.charge_hold) < 10 || player->shots.charging) {
        return false;
    }
    if (player->shots.charge == 0.0f) {
        M_PlaySound(side, SOUND_EFFECT_CHARGE_0);
        Gui_ShowCharge(side);
    }
    const int32_t before = (int32_t)player->shots.charge / 100;
    player->shots.charge += speed * player->shot_type->charge_speed;
    if (player->shots.charge >= player->shots.gauge) {
        player->shots.charge = player->shots.gauge;
        Timer_TickAt(&player->shots.full_frames, speed);
        if (M_Frames(&player->shots.full_frames) >= 300) {
            return true;
        }
    } else {
        Timer_Set(&player->shots.full_frames, 0);
    }
    if (before < (int32_t)player->shots.charge / 100) {
        M_PlaySound(side, SOUND_EFFECT_CHARGE_UP);
    }
    return false;
}

// Starts the shot table as shoot is pressed, after a cooldown of 3.
static void M_PressShoot(PLAYER *const player)
{
    TIMER *const shot = &player->shots.shot;
    if (M_Frames(&player->shots.shot_cooldown) == 0) {
        if (M_Frames(shot) < 0) {
            Timer_Set(shot, 0);
        } else if (M_Frames(shot) >= 10) {
            Timer_SubAt(shot, 10, GameTime_GetSpeed());
        } else if (M_Frames(shot) >= 5) {
            Timer_SubAt(shot, 5, GameTime_GetSpeed());
        }
        Timer_Set(&player->shots.shot_cooldown, 3);
        Timer_Set(&player->shots.charge_hold, 1);
    } else if (M_Frames(&player->shots.shot_cooldown) > 0) {
        Timer_SubAt(&player->shots.shot_cooldown, 1, GameTime_GetSpeed());
    }
}

static void M_RunShotTables(PLAYER *const player)
{
    const float speed = GameTime_GetSpeed();
    if (player->shots.charging) {
        TIMER *const timer = &player->shots.charge_shot;
        if (Timer_HasTicked(timer)) {
            M_FireShots(player, M_Frames(timer), 1);
        }
        Timer_TickAt(timer, speed);
        if (Timer_GetFloat(timer) >= player->shot_type->charge_frames) {
            Timer_Set(timer, 0);
            player->shots.charging = false;
        }
    }
    TIMER *const shot = &player->shots.shot;
    if (M_Frames(shot) >= 0) {
        if (Timer_HasTicked(shot)) {
            M_FireShots(player, M_Frames(shot), 0);
        }
        Timer_TickAt(shot, speed);
        if (M_Frames(shot) >= 15) {
            Timer_Set(shot, -1);
        }
    }
}

// UpdateShotInput differs from the original's by 13 bytes in the decomp,
// all layout: the asm takes the same branches in the same order. With the
// charge setting, shoot fires and focus charges; else holding shoot
// charges.
static void M_UpdateShotInput(PLAYER *const player, const SIDE_ID side)
{
    const PLAYER_INPUT *const input = &player->input;
    const bool charge_button =
        g_Session->run.charges[side] == SETTINGS_CHARGE_CHARGE;
    const bool focus = (input->held & BUTTONS_MASK_focus) != 0;
    const bool shoot = (input->held & BUTTONS_MASK_shoot) != 0;
    const bool pressed = (input->pressed & BUTTONS_MASK_shoot) != 0;
    if ((pressed && !(charge_button && focus))
        || (charge_button && shoot && !focus)) {
        M_PressShoot(player);
        if (charge_button) {
            M_ReleaseCharge(player, side);
        }
    } else if (charge_button ? focus : shoot) {
        if (M_HoldCharge(player, side)) {
            M_ReleaseCharge(player, side);
        }
    } else {
        M_ReleaseCharge(player, side);
    }
    M_RunShotTables(player);
}

// Movement

// Returns the direction and the move angle of held.
static int32_t M_Direction(const uint16_t held)
{
    const uint16_t up = BUTTONS_MASK_up;
    const uint16_t down = BUTTONS_MASK_down;
    const uint16_t left = BUTTONS_MASK_left;
    const uint16_t right = BUTTONS_MASK_right;
    if ((held & (up | left)) == (up | left)) {
        return 5;
    }
    if ((held & (down | left)) == (down | left)) {
        return 7;
    }
    if ((held & (up | right)) == (up | right)) {
        return 6;
    }
    if ((held & (down | right)) == (down | right)) {
        return 8;
    }
    if (held & down) {
        return 2;
    }
    if (held & up) {
        return 1;
    }
    if (held & left) {
        return 3;
    }
    return held & right ? 4 : 0;
}

// Sets the move of direction at speed and diagonal, and its angle.
static VEC2 M_Delta(
    PLAYER *const player, const int32_t direction, const float speed,
    const float diagonal)
{
    switch (direction) {
    case 4:
        player->move.angle = 0.0f;
        return (VEC2) { speed, 0.0f };
    case 3:
        player->move.angle = MATH_PI;
        return (VEC2) { -speed, 0.0f };
    case 1:
        player->move.angle = -MATH_HALF_PI;
        return (VEC2) { 0.0f, -speed };
    case 2:
        player->move.angle = MATH_HALF_PI;
        return (VEC2) { 0.0f, speed };
    case 5:
        player->move.angle = -MATH_PI_RATIO(3, 4);
        return (VEC2) { -diagonal, -diagonal };
    case 7:
        player->move.angle = MATH_PI_RATIO(3, 4);
        return (VEC2) { -diagonal, diagonal };
    case 6:
        player->move.angle = -MATH_QUARTER_PI;
        return (VEC2) { diagonal, -diagonal };
    case 8:
        player->move.angle = MATH_QUARTER_PI;
        return (VEC2) { diagonal, diagonal };
    default:
        return (VEC2) {};
    }
}

static float M_Clamp(const float value, const float min, const float size)
{
    if (value < min) {
        return min;
    }
    return value > min + size ? min + size : value;
}

static void M_ClampToArea(PLAYER *const player)
{
    const PLAY_RECT area = g_Playfield->player_area;
    player->pos.x = M_Clamp(player->pos.x, area.x, area.width);
    player->pos.y = M_Clamp(player->pos.y, area.y, area.height);
}

static void M_StopFocus(PLAYER *const player)
{
    if (player->effects.focus == nullptr) {
        return;
    }
    Anm_SendInterrupt(&player->effects.focus->vm, 1, 1);
    player->effects.focus = nullptr;
    player->effects.focus_character->active = false;
    player->effects.focus_character = nullptr;
}

static void M_StartFocus(PLAYER *const player, const SIDE_ID side)
{
    if (player->effects.focus != nullptr) {
        return;
    }
    player->effects.focus = EffectPool_SpawnReserved(
        side, M_FOCUS_EFFECT, player->pos, M_RESERVED_FOCUS + (int32_t)side,
        COLOR_WHITE);
    player->effects.focus_character = EffectPool_SpawnReserved(
        side, player->character->focus_effect, player->pos,
        M_RESERVED_FOCUS_CHARACTER + (int32_t)side, COLOR_WHITE);
}

void Player_ScaleMove(const SIDE_ID side, const float scale)
{
    PLAYER *const player = M_Get(side);
    player->move.character_scale_x = scale;
    player->move.character_scale_y = scale;
}

void Player_SlowFrame(const SIDE_ID side, const float scale)
{
    PLAYER *const player = M_Get(side);
    player->move.frame_scale_x *= scale;
    player->move.frame_scale_y *= scale;
}

bool Player_IsInFocusCircle(const SIDE_ID side, const VEC3 pos)
{
    const PLAYER *const player = M_Get(side);
    const float dx = player->pos.x - pos.x;
    const float dy = player->pos.y - pos.y;
    const float radius = player->effects.focus_character->radius;
    return dx * dx + dy * dy < radius * radius;
}

bool Player_IsInFocusArc(const SIDE_ID side, const VEC3 pos)
{
    if (!Player_IsInFocusCircle(side, pos)) {
        return false;
    }
    const EFFECT *const area = M_Get(side)->effects.focus_character;
    float angle = Player_GetAngleTo(side, pos) - area->angle;
    if (fabsf(angle) > MATH_PI) {
        angle = angle > 0.0f ? angle - MATH_TWO_PI : angle + MATH_TWO_PI;
    }
    return fabsf(angle) <= area->spread * 0.5f;
}

static void M_Move(PLAYER *const player, const SIDE_ID side)
{
    if (player->state.lives == 0) {
        return;
    }
    const PLAYER_INPUT *const input = &player->input;
    player->move.direction = M_Direction(input->held);
    if (g_Session->run.charges[side] == SETTINGS_CHARGE_CHARGE) {
        player->move.focused = input->shoot_frames >= 8;
    } else {
        player->move.focused = (input->held & BUTTONS_MASK_focus) != 0;
    }
    const SHOT_TYPE *const shot_type = player->shot_type;
    VEC2 delta = {};
    if (player->move.focused) {
        M_StartFocus(player, side);
        delta = M_Delta(
            player, player->move.direction, shot_type->speed_focused,
            shot_type->speed_diagonal_focused);
    } else {
        M_StopFocus(player);
        delta = M_Delta(
            player, player->move.direction, shot_type->speed,
            shot_type->speed_diagonal);
    }
    delta.x *= player->move.frame_scale_x * player->move.character_scale_x;
    delta.y *= player->move.frame_scale_y * player->move.character_scale_y;
    const int32_t first = PLAYER_FIRST_SPRITE(side);
    if (delta.x < 0.0f && player->move.velocity_x >= 0.0f) {
        Anm_StartScript(&player->vm, first + 1);
    } else if (delta.x == 0.0f && player->move.velocity_x < 0.0f) {
        Anm_StartScript(&player->vm, first + 2);
    }
    if (delta.x > 0.0f && player->move.velocity_x <= 0.0f) {
        Anm_StartScript(&player->vm, first + 3);
    } else if (delta.x == 0.0f && player->move.velocity_x > 0.0f) {
        Anm_StartScript(&player->vm, first + 4);
    }
    player->move.velocity_x = delta.x;
    player->move.velocity_y = delta.y;
    const float speed = GameTime_GetSpeed();
    player->move.delta.x = delta.x * speed;
    player->move.delta.y = delta.y * speed;
    player->pos.x += player->move.delta.x;
    player->pos.y += player->move.delta.y;
    M_ClampToArea(player);
    player->box.hitbox_min = Vec3_Sub(player->pos, player->box.hitbox_size);
    player->box.hitbox_max = Vec3_Add(player->pos, player->box.hitbox_size);
    player->box.graze_min = Vec3_Sub(player->pos, player->box.graze_size);
    player->box.graze_max = Vec3_Add(player->pos, player->box.graze_size);
    player->box.near_min = Vec3_Sub(player->pos, player->box.near_size);
    player->box.near_max = Vec3_Add(player->pos, player->box.near_size);
    for (int32_t i = 0; i < PLAYER_OPTION_COUNT; i++) {
        PLAYER_OPTION *const option = &player->options[i];
        if (option->update != nullptr) {
            option->update(side, option);
            Anm_Step(&option->vm);
            Timer_TickAt(&option->timer, speed);
        }
    }
    if (delta.y != 0.0f || delta.x != 0.0f) {
        memmove(
            &player->history[1], &player->history[0],
            sizeof(player->history) - sizeof(player->history[0]));
        player->history[0] = player->pos;
    }
}

// States

void Player_SetState(const SIDE_ID side, const PLAYER_STATE state)
{
    M_Get(side)->state.value = state;
}

void Player_SetLevel(const SIDE_ID side, const int32_t level)
{
    PLAYER *const player = M_Get(side);
    player->state.level = level;
    player->state.base_level = level;
}

void Player_RaiseLevel(const SIDE_ID side)
{
    Player_RaiseShotLevel(side);
    Player_RaiseBaseLevel(side);
}

void Player_RaiseShotLevel(const SIDE_ID side)
{
    PLAYER *const player = M_Get(side);
    if (player->state.level < M_LEVEL_MAX) {
        player->state.level++;
    }
}

void Player_RaiseBaseLevel(const SIDE_ID side)
{
    PLAYER *const player = M_Get(side);
    if (player->state.base_level < M_LEVEL_MAX) {
        player->state.base_level++;
    }
}

void Player_Enter(const SIDE_ID side)
{
    PLAYER *const player = M_Get(side);
    player->state.value = PLAYER_RESPAWNING;
    Timer_Set(&player->state.timer, 0);
}

void Player_EndCombo(const SIDE_ID side)
{
    M_EndCombo(side, &M_Get(side)->combo);
}

// Spends a gauge of 200 or more on the boss attack that it holds. At 400,
// a boss of level 3 on the other side starts level 1 and keeps 100.
static void M_SpendGauge(PLAYER *const player, const SIDE_ID side)
{
    const float gauge = player->shots.gauge;
    if (gauge < 200.0f) {
        return;
    }
    int32_t level = gauge >= 400.0f ? 2 : gauge >= 300.0f ? 1 : 0;
    float kept = 0.0f;
    if (level == 2 && M_OtherHasBoss(side)) {
        level = 1;
        kept = 100.0f;
    }
    player->shots.charge = kept;
    player->shots.gauge = kept;
    M_StartBossAttack(player, level);
}

void Player_Die(const SIDE_ID side)
{
    if (g_Gui->round.decided) {
        return;
    }
    PLAYER *const player = M_Get(side);
    Sound_PlayEffectAt(SOUND_EFFECT_PLAYER_DEATH, player->pos.x);
    // The rank's tier, plus the CPU level's rank for a CPU side.
    const int32_t loss = g_Session->rank.tier
        + (g_Session->run.cpu[side] ? g_Session->rank.cpu : 0);
    if (player->state.lives <= 1) {
        // Tewi spends a gauge of 200 or more in place of losing.
        const bool tewi = g_Session->run.characters[side] == CHARACTER_TEWI;
        if (tewi && player->shots.gauge >= 200.0f) {
            M_SpendGauge(player, side);
            return;
        }
        player->state.lives = 0;
        Gui_CountRoundWin((SIDE_ID)(1 - side));
        EffectPool_SpawnReserved(
            side, 0x13, player->pos, 4, COLOR_ARGB(0xff, 0x40, 0x40, 0xff));
    } else if (player->state.lives - loss > 1) {
        player->state.lives -= loss;
    } else {
        M_PlaySound(side, SOUND_EFFECT_LIFE);
        Gui_ShowAlarm(side, GUI_ALARM_LAST_LIFE);
        player->state.lives = 1;
    }
    player->state.value = PLAYER_DYING;
    Timer_Set(&player->state.timer, 0);
    const float angle = Random_F32SignedInRange(MATH_PI);
    player->move.angle = angle;
    X87_SinCosScale(angle, 1.0f, &player->move.delta.x, &player->move.delta.y);
    Gui_FlashOutline(side);
    M_StopFocus(player);
    Session_LowerRankOnDeath();
    M_EndCombo(side, &player->combo);
    player->strategy->reset(side);
}

// Blows the player along its last move, slowing for 60 frames and fading,
// then gives the gauge back by the lives and clears around the player.
static void M_UpdateDying(PLAYER *const player, const SIDE_ID side)
{
    const float frames = Timer_GetFloat(&player->state.timer);
    if (frames < (float)M_DEATH_FRAMES) {
        // As D3DX's vector operators: scaled by the frames left, then by
        // 1 / 20, which the division multiplies with.
        const VEC3 scaled =
            Vec3_Scale(player->move.delta, (float)M_DEATH_FRAMES - frames);
        player->pos = Vec3_Add(player->pos, Vec3_Scale(scaled, 1.0f / 20.0f));
        M_ClampToArea(player);
        const uint32_t alpha =
            (uint32_t)(M_Frames(&player->state.timer) * 255 / 10);
        player->vm.color = alpha << 24 | 0xffffff;
        return;
    }
    const int32_t lives = player->state.lives;
    Player_AddGauge(side, lives == 1 ? 400.0f : 130.0f - (float)lives * 10.0f);
    player->state.value = PLAYER_INVULNERABLE;
    Timer_Set(&player->state.timer, 60);
    Player_AddAreaCircle(
        side, PLAYER_AREA_CLEAR, player->pos, 16.0f, 20.0f, 0, 8, 0);
    Player_AddAreaCircle(
        side, PLAYER_AREA_SPELL, player->pos, 16.0f, 20.0f, 10, 8, 0);
}

// Brings the player in from below over 30 frames, stretched and fading in.
static void M_UpdateRespawning(PLAYER *const player, const SIDE_ID side)
{
    player->state.respawn_guard = 60;
    const float t =
        1.0f - Timer_GetFloat(&player->state.timer) * (1.0f / 30.0f);
    player->vm.scale_y = t + t + 1.0f;
    player->vm.scale_x = 1.0f - t;
    player->vm.blend_mode = ANM_BLEND_ADD;
    player->move.character_scale_x = 1.0f;
    player->move.character_scale_y = 1.0f;
    const uint32_t alpha =
        (uint32_t)(M_Frames(&player->state.timer) * 255 / 30);
    player->vm.color = alpha << 24 | 0xffffff;
    player->pos.x = t * (side == SIDE_P1 ? -176.0f : 176.0f);
    player->pos.y = t * 64.0f + 384.0f;
    if (M_Frames(&player->state.timer) >= M_ENTRY_FRAMES) {
        player->state.value = PLAYER_INVULNERABLE;
        player->vm.scale_x = 1.0f;
        player->vm.scale_y = 1.0f;
        player->vm.color = COLOR_WHITE;
        player->vm.blend_mode = ANM_BLEND_ALPHA;
        player->pos.x = 0.0f;
        player->pos.y = 384.0f;
    }
}

static void M_UpdateInvulnerable(PLAYER *const player)
{
    const float speed = GameTime_GetSpeed();
    if (player->state.respawn_guard != 0) {
        player->state.respawn_guard--;
    }
    TIMER *const timer = &player->state.timer;
    if (player->state.value == PLAYER_INVULNERABLE) {
        if (player->effects.clear != nullptr) {
            player->effects.clear->pos = player->pos;
        }
        Timer_SubAt(timer, 1, speed);
        if (M_Frames(timer) <= 0) {
            if (player->effects.clear != nullptr) {
                player->effects.clear->active = false;
                player->effects.clear = nullptr;
            }
            player->state.value = PLAYER_ALIVE;
            Timer_Set(timer, 0);
            player->vm.color = COLOR_WHITE;
        } else {
            player->vm.color = M_Frames(timer) % 8 < 2
                ? COLOR_ARGB(0xff, 0xf0, 0x20, 0x20)
                : COLOR_WHITE;
        }
    } else {
        Timer_TickAt(timer, speed);
    }
    TIMER *const guard = &player->state.release_guard;
    if (M_Frames(guard) > 0) {
        player->vm.color = M_Frames(timer) % 4 < 2
            ? COLOR_ARGB(0xff, 0xf0, 0x20, 0x20)
            : COLOR_WHITE;
        Timer_SubAt(guard, 1, speed);
        if (M_Frames(guard) <= 0) {
            Timer_Set(guard, 0);
            player->vm.color = COLOR_WHITE;
        }
    }
}

// A press of bomb starts the boss attack that the gauge holds, using it.
static void M_UpdateSpellInput(PLAYER *const player, const SIDE_ID side)
{
    if (g_Gui->round.state != GUI_ROUND_PLAYING
        || player->state.value == PLAYER_DYING
        || !(player->input.held & BUTTONS_MASK_bomb)) {
        return;
    }
    M_SpendGauge(player, side);
}

// Threats

static PLAYER_THREAT *M_NextThreat(PLAYER *const player)
{
    if (player->threats.count >= PLAYER_THREAT_COUNT) {
        return nullptr;
    }
    return &player->threats.items[player->threats.count++];
}

void Player_AddThreat(
    const SIDE_ID side, const VEC3 pos, const VEC3 size, void *const tag)
{
    PLAYER_THREAT *const threat = M_NextThreat(M_Get(side));
    if (threat == nullptr) {
        return;
    }
    threat->pos = pos;
    threat->size = (VEC3) { size.x / 2.0f, size.y / 2.0f, size.z };
    threat->radius = 0.0f;
    threat->angle = 0.0f;
    threat->tag = tag;
}

void Player_AddThreatTurned(
    const SIDE_ID side, const VEC3 pos, const VEC3 size, const VEC3 origin,
    const float angle)
{
    PLAYER_THREAT *const threat = M_NextThreat(M_Get(side));
    if (threat == nullptr) {
        return;
    }
    threat->pos = pos;
    threat->origin = origin;
    threat->size = (VEC3) { size.x / 2.0f, size.y / 2.0f, size.z };
    threat->radius = 0.0f;
    threat->angle = angle;
    threat->tag = nullptr;
}

void Player_AddThreatCircle(
    const SIDE_ID side, const VEC3 pos, const float radius)
{
    PLAYER_THREAT *const threat = M_NextThreat(M_Get(side));
    if (threat == nullptr) {
        return;
    }
    // The original keeps the rest of the entry as it was; the radius
    // decides alone.
    threat->pos = pos;
    threat->radius = radius;
    threat->tag = nullptr;
}

static bool M_Threatens(const SIDE_ID side, const PLAYER_THREAT *const threat)
{
    if (threat->radius != 0.0f) {
        return Player_CheckHitCircle(side, threat->pos, threat->radius);
    }
    if (threat->angle == 0.0f) {
        return Player_CheckHitBox(side, threat->pos, threat->size);
    }
    const PLAYER_CONTACT contact = Player_CheckLaserHit(
        side, threat->pos, threat->size, threat->origin, threat->angle, false);
    return contact != PLAYER_CONTACT_NONE;
}

bool Player_CheckThreatsAt(
    const SIDE_ID side, const VEC3 pos, const VEC3 size, const float margin)
{
    PLAYER *const player = M_Get(side);
    if (player->state.value != PLAYER_ALIVE
        || player->state.release_guard.current > 0) {
        return false;
    }
    const VEC3 saved_pos = player->pos;
    const VEC3 saved_size = player->box.hitbox_size;
    player->pos = pos;
    player->box.hitbox_min = Vec3_Sub(pos, size);
    player->box.hitbox_max = Vec3_Add(pos, size);
    player->box.hitbox_size = size;
    bool touched = false;
    for (int32_t i = 0; i < player->threats.count && !touched; i++) {
        PLAYER_THREAT threat = player->threats.items[i];
        if (threat.radius != 0.0f) {
            threat.radius += margin;
        }
        touched = M_Threatens(side, &threat);
    }
    player->pos = saved_pos;
    player->box.hitbox_size = saved_size;
    return touched;
}

// Kills the player on the first threat that touches its hitbox.
static void M_TestThreats(PLAYER *const player, const SIDE_ID side)
{
    if (player->state.value != PLAYER_ALIVE
        || player->state.release_guard.current > 0) {
        return;
    }
    player->box.hitbox_min = Vec3_Sub(player->pos, player->box.hitbox_size);
    player->box.hitbox_max = Vec3_Add(player->pos, player->box.hitbox_size);
    for (int32_t i = 0; i < player->threats.count; i++) {
        const PLAYER_THREAT *const threat = &player->threats.items[i];
        if (!M_Threatens(side, threat)) {
            continue;
        }
        if (threat->tag != nullptr) {
            Hook_Call(PLAYER_EVENT_STRUCK, threat->tag);
        }
        Player_Die(side);
        return;
    }
}

static CHAIN_STATUS M_Update(void *const arg)
{
    const M_ELEMS *const elems = arg;
    const SIDE_ID side = elems->side;
    PLAYER *const player = &m_Players[side];
    // pause: nothing runs while the match holds. characters: a frozen
    // side runs on for Sakuya.
    if (Session_IsHeld()) {
        return CHAIN_CONTINUE;
    }
    const bool frozen = g_Session->match.frozen[side];
    if (frozen && g_Session->run.characters[side] != CHARACTER_SAKUYA) {
        return CHAIN_CONTINUE;
    }
    if (!frozen) {
        M_UpdateDrops(player, side);
    }
    if (player->state.value == PLAYER_WAITING) {
        return CHAIN_CONTINUE;
    }
    Playfield_SetCamera(side);
    if (player->state.value == PLAYER_DYING) {
        M_UpdateDying(player, side);
    } else if (player->state.value == PLAYER_RESPAWNING) {
        M_UpdateRespawning(player, side);
    }
    M_UpdateInvulnerable(player);
    player->input = player->strategy->control(side);
    M_UpdateAreas(player);
    if (!Gui_IsMsgRunning()) {
        M_UpdateSpellInput(player, side);
    }
    if (player->state.value != PLAYER_HELD
        && player->state.value != PLAYER_DYING
        && player->state.value != PLAYER_RESPAWNING) {
        M_Move(player, side);
    }
    Anm_Step(&player->vm);
    M_UpdateBullets(player, side);
    if (!Gui_IsMsgRunning()) {
        player->combo.idle_frames++;
        if (player->state.last_life_alert) {
            M_PlaySound(side, SOUND_EFFECT_LIFE);
            Gui_ShowAlarm(side, GUI_ALARM_LAST_LIFE);
            if (g_Session->run.mode == SESSION_MODE_EXTRA && side == SIDE_P1) {
                const int32_t countdown = Player_GetCpuCountdown(SIDE_P2);
                Gui_ShowCpuTimer(side, countdown);
            }
            player->state.last_life_alert = false;
        }
        if (g_Gui->round.state == GUI_ROUND_PLAYING) {
            M_UpdateShotInput(player, side);
        }
    }
    if (!frozen && g_Gui->round.state == GUI_ROUND_PLAYING) {
        M_TestThreats(player, side);
    }
    player->orb_target = (VEC3) { -999.0f, -999.0f, 0.0f };
    player->homing_target = (VEC3) { -999.0f, -999.0f, 0.0f };
    player->target_set = false;
    player->move.frame_scale_x = 1.0f;
    player->move.frame_scale_y = 1.0f;
    if (!frozen) {
        M_UpdateCombo(side, &player->combo);
    }
    player->threats.count = 0;
    return CHAIN_CONTINUE;
}

static void M_DrawBullets(
    PLAYER *const player, const SIDE_ID side, const PLAYER_BULLET_STATE state)
{
    const ANM_DRAW draw = Playfield_GetDraw(side);
    for (int32_t i = 0; i < PLAYER_BULLET_COUNT; i++) {
        PLAYER_BULLET *const bullet = &player->bullets[i];
        if (bullet->state != state) {
            continue;
        }
        if (bullet->vm.auto_rotate != 0) {
            bullet->vm.rotation.z = bullet->angle;
            bullet->vm.rotation_changed = true;
        }
        const bool flying = state == PLAYER_BULLET_FLYING;
        bullet->vm.pos = Playfield_ToScreen(side, bullet->pos);
        bullet->vm.pos.z = flying ? 0.4f : 0.2f;
        bullet->vm.color = bullet->hit_blue && !flying
            ? COLOR_ARGB(0xff, 0x40, 0x40, 0xff)
            : bullet->vm.color;
        if (!flying) {
            Anm_DrawSprite(&bullet->vm, &draw);
        } else if (bullet->shot->draw != nullptr) {
            bullet->shot->draw(side, bullet);
        } else {
            Anm_Draw(&bullet->vm, &draw);
        }
    }
}

// Draws side's flying shots, the player and its drops. A player out of
// lives draws only its shots once the round's end shows, and the continue
// menu hides every player while it holds the match.
static CHAIN_STATUS M_Draw(void *const arg)
{
    const M_ELEMS *const elems = arg;
    const SIDE_ID side = elems->side;
    PLAYER *const player = &m_Players[side];
    const ANM_DRAW draw = Playfield_GetDraw(side);
    if (player->state.value != PLAYER_WAITING) {
        M_DrawBullets(player, side, PLAYER_BULLET_FLYING);
        const bool end_shows =
            g_Gui->round.state == GUI_ROUND_SCORED || g_Gui->round.frames > 30;
        if (player->state.lives == 0 && end_shows) {
            return CHAIN_CONTINUE;
        }
        if (!g_Session->run.out_of_lives) {
            player->vm.pos = Playfield_ToScreen(side, player->pos);
            player->vm.pos.z = 0.1f;
            Anm_DrawUnrotated(&player->vm, &draw);
        }
    }
    for (int32_t i = 0; i < PLAYER_DROP_COUNT; i++) {
        PLAYER_DROP *const drop = &player->drops[i];
        if (drop->shown) {
            drop->vm.pos = Playfield_ToScreen(side, drop->pos);
            drop->vm.pos.z = 0.15f;
            Anm_DrawUnrotated(&drop->vm, &draw);
        }
    }
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_Draw2(void *const arg)
{
    const M_ELEMS *const elems = arg;
    M_DrawBullets(&m_Players[elems->side], elems->side, PLAYER_BULLET_HIT);
    return CHAIN_CONTINUE;
}

void Player_Reset(const SIDE_ID side)
{
    PLAYER *const player = M_Get(side);
    Anm_StartScript(&player->vm, PLAYER_FIRST_SPRITE(side));
    player->pos = (VEC3) { -160.0f, g_Playfield->area.height - 64.0f, 0.49f };
    for (int32_t i = 0; i < PLAYER_AREA_COUNT; i++) {
        M_ResetArea(&player->areas.items[i]);
        player->areas.free[i] = &player->areas.items[i];
        player->areas.active[i] = nullptr;
    }
    player->areas.active_count = 0;
    player->areas.free_count = PLAYER_AREA_COUNT;
    player->move.direction = 0;
    player->combo.idle_frames = 0;
    player->state.value = PLAYER_WAITING;
    Timer_Set(&player->state.timer, 120);
    for (int32_t i = 0; i < PLAYER_BULLET_COUNT; i++) {
        player->bullets[i].state = PLAYER_BULLET_FREE;
    }
    player->move.character_scale_x = 1.0f;
    player->move.character_scale_y = 1.0f;
    player->move.frame_scale_x = 1.0f;
    player->move.frame_scale_y = 1.0f;
    for (int32_t i = 0; i < PLAYER_HISTORY_COUNT; i++) {
        player->history[i] = player->pos;
    }
    player->move.focused = 2;
    Timer_Set(&player->shots.shot_cooldown, 6);
    float release = Random_F32InRange(400.0f) + 100.0f;
    if (release >= PLAYER_GAUGE_MAX) {
        release = PLAYER_GAUGE_MAX;
    }
    M_EndCombo(side, &player->combo);
    Timer_Set(&player->state.release_guard, 0);
    player->shots.charge = 0.0f;
    player->state.lives = g_Session->run.lives[side];
    const int32_t rounds = g_Session->match.rounds_played;
    const int32_t played = rounds > 2 ? 2 : rounds;
    static const int32_t base_levels[DIFFICULTY_COUNT] = { 1, 1, 4, 8, 12 };
    player->state.level = base_levels[g_Session->run.difficulty] + played;
    player->state.base_level = player->state.level;
    if (g_Session->run.difficulty == DIFFICULTY_EXTRA) {
        player->state.lives = 1;
        player->shots.gauge = PLAYER_GAUGE_MAX;
    }
    if (player->state.lives == 1) {
        player->state.last_life_alert = true;
    }
    Timer_Set(&player->shots.shot, -1);
    player->move.angle = -MATH_HALF_PI;
    player->effects.focus = nullptr;
    player->strategy->start(side, release);
    memset(player->drops, 0, sizeof(player->drops));
}

// Loads the sprites and the shot type of side's character, takes the shot
// type's boxes and the character's values, and resets.
static RESULT M_Added(void *const arg)
{
    M_ELEMS *const elems = arg;
    const SIDE_ID side = elems->side;
    PLAYER *const player = &m_Players[side];
    const PLAYER_CHARACTER *const character =
        g_PlayerCharacters[g_Session->run.characters[side]];
    const char *const sprites =
        character->anm_paths[g_Session->run.variants[side] != 0 ? 1 : 0];
    MUST(Anm_Load(ANM_SLOT_PLAYER(side), sprites, PLAYER_FIRST_SPRITE(side)));
    MUST(Player_LoadShotType(character->sht_path, &elems->shot_type));
    player->shot_type = &elems->shot_type;
    player->character = character;
    const float hitbox = elems->shot_type.hitbox_size / 2.0f;
    const float graze = elems->shot_type.graze_size / 2.0f;
    const float near = elems->shot_type.near_size / 2.0f;
    player->box.hitbox_size = (VEC3) { hitbox, hitbox, 5.0f };
    player->box.graze_size = (VEC3) { graze, graze, 5.0f };
    player->box.near_size = (VEC3) { near, near, 5.0f };
    player->shots.gauge = PLAYER_GAUGE_LEVEL;
    player->state.level = 1;
    player->state.base_level = 1;
    Player_Reset(side);
    return OK;
}

static void M_Deleted(void *const arg)
{
    M_ELEMS *const elems = arg;
    Anm_Free(ANM_SLOT_PLAYER(elems->side));
    Player_FreeShotType(&elems->shot_type);
    m_Players[elems->side].shot_type = nullptr;
}

RESULT Player_Register(
    const SIDE_ID side, const PLAYER_STRATEGY *const strategy)
{
    PLAYER *const player = M_Get(side);
    memset(player, 0, sizeof(*player));
    Timer_Set(&player->state.timer, 0);
    player->strategy = strategy;
    strategy->init(side);
    M_ELEMS *const elems = &m_Elems[side];
    elems->side = side;
    Chain_InitElem(&elems->calc, M_Update, elems);
    elems->calc.added = M_Added;
    elems->calc.deleted = M_Deleted;
    MUST(Chain_AddCalc(&elems->calc, (int16_t)(M_CALC_PRIORITY + side)));
    Chain_InitElem(&elems->draw, M_Draw, elems);
    MUST(Chain_AddDraw(&elems->draw, (int16_t)(M_DRAW_PRIORITY + side)));
    Chain_InitElem(&elems->draw2, M_Draw2, elems);
    return Chain_AddDraw(&elems->draw2, (int16_t)(M_DRAW2_PRIORITY + side));
}

void Player_Remove(const SIDE_ID side)
{
    M_ELEMS *const elems = &m_Elems[side];
    Chain_Remove(&elems->calc);
    Chain_Remove(&elems->draw);
    Chain_Remove(&elems->draw2);
}
