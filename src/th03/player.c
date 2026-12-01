#include "th03/player.h"

#include "th03/audio.h"
#include "th03/bomb.h"
#include "th03/charge.h"
#include "th03/collision.h"
#include "th03/cpu.h"
#include "th03/display/draw.h"
#include "th03/effects.h"
#include "th03/gauge.h"
#include "th03/input.h"
#include "th03/session.h"
#include "th03/shots.h"

#include "core/base/assert.h"

#include <string.h>

typedef enum {
    MOVE_INVALID,
    MOVE_VALID,
    MOVE_IDLE,
} MOVE_RESULT;

typedef struct {
    MATH16_VECTOR center;
    uint16_t movement_last;
    uint8_t speed[4];
    uint8_t base_speed[5];
    uint8_t character;
    uint8_t shot_release;
    uint8_t shot_mode;
    uint8_t spell_ready_frames;
    bool hyper_handler;
    uint8_t charge_thresholds[64];
    uint8_t charge_cursor;
    uint8_t movement_cel;
    uint8_t invincibility;
    int8_t halfhearts;
    uint8_t damage_next;
    uint8_t move_lock;
    uint8_t knockback_time;
    uint8_t knockback_angle;
    uint8_t knockback_length;
    uint8_t lose_time;
    bool knockback_active;
    uint16_t gauge_available;
    uint16_t gauge_charged;
    uint8_t shot_active;
    uint8_t bombs;
    bool hyper_active;
} PLAYER;

typedef struct {
    PLAYER players[2];
    MATH16_VECTOR velocity;
    MATH16_VECTOR loss_origin;
    int16_t loss_radius;
} PLAYERS;

static const uint8_t m_Speeds[9][5] = {
    { 64, 64, 48, 48, 32 }, { 72, 72, 54, 54, 20 }, { 64, 64, 48, 48, 28 },
    { 52, 52, 46, 46, 14 }, { 68, 68, 52, 52, 28 }, { 56, 56, 44, 44, 32 },
    { 72, 72, 54, 54, 16 }, { 80, 80, 64, 64, 28 }, { 80, 80, 64, 64, 20 },
};

static PLAYERS m_Players;

static int16_t M_Byte(const int16_t value)
{
    const uint8_t bits = (uint8_t)value;
    return bits < 128 ? bits : (int16_t)bits - 256;
}

static MOVE_RESULT M_Move(const uint16_t input, const uint8_t speed[4])
{
    memset(&m_Players.velocity, 0, sizeof(m_Players.velocity));
    int16_t x = 0;
    int16_t y = 0;
    switch (input) {
    case GAME_KEY_LEFT:
        x = -1;
        break;
    case GAME_KEY_DOWN | GAME_KEY_LEFT:
    case GAME_KEY_DOWN_LEFT:
        x = -1;
        y = 1;
        break;
    case GAME_KEY_DOWN:
        y = 1;
        break;
    case GAME_KEY_DOWN | GAME_KEY_RIGHT:
    case GAME_KEY_DOWN_RIGHT:
        x = 1;
        y = 1;
        break;
    case GAME_KEY_RIGHT:
        x = 1;
        break;
    case GAME_KEY_UP | GAME_KEY_RIGHT:
    case GAME_KEY_UP_RIGHT:
        x = 1;
        y = -1;
        break;
    case GAME_KEY_UP:
        y = -1;
        break;
    case GAME_KEY_UP | GAME_KEY_LEFT:
    case GAME_KEY_UP_LEFT:
        x = -1;
        y = -1;
        break;
    case 0:
        return MOVE_IDLE;
    default:
        return MOVE_INVALID;
    }
    const bool diagonal = x != 0 && y != 0;
    m_Players.velocity.x = M_Byte(x * M_Byte(speed[diagonal ? 2 : 0]));
    m_Players.velocity.y = M_Byte(y * M_Byte(speed[diagonal ? 3 : 1]));
    return MOVE_VALID;
}

static void M_Position(PLAYER *const player)
{
    int16_t x = Math16_Wrap(player->center.x + m_Players.velocity.x);
    int16_t y = Math16_Wrap(player->center.y + m_Players.velocity.y);
    x = x < 128 ? 128 : x > 4480 ? 4480 : x;
    y = y < 384 ? 384 : y > 5632 ? 5632 : y;
    player->center = (MATH16_VECTOR) { x, y };
}

static void M_Pose(PLAYER *const player)
{
    player->movement_cel = m_Players.velocity.x == 0 ? 0
        : m_Players.velocity.x < 0                   ? 1
                                                     : 2;
}

static int16_t M_Damage(
    const uint8_t index, SESSION *const session,
    const uint8_t cpu_damage_additional)
{
    PLAYER *const player = &m_Players.players[index];
    int16_t damage = M_Byte(
        player->damage_next
        + (session->cpu[index] ? cpu_damage_additional : 0));
    player->damage_next = 3;
    PLAYER *const other = &m_Players.players[index ^ 1];
    if (other->damage_next > 3) {
        other->damage_next--;
    }
    if (player->halfhearts > 1 && player->halfhearts - damage <= 0) {
        damage = player->halfhearts - 1;
    }
    Session_ReduceSkill(session, index);
    return damage;
}

static void M_DrawLoss(
    const uint8_t index, const PI_IMAGE *const enemy,
    const int16_t foreground_shift)
{
    ASSERT(enemy->width == 640 && enemy->height == 192);
    const SPRITE_VIEW sprite = {
        .pixels = enemy->pixels + 128 * 640 + 416,
        .width = 48,
        .height = 24,
        .stride = 1280,
    };
    const CLIP clip = { index * 320, 0, index * 320 + 319, 399 };
    for (uint8_t ring = 0; ring < 3; ring++) {
        uint8_t angle =
            (uint8_t)((ring == 1 ? -1 : 1) * (m_Players.loss_radius / 4));
        const int16_t phase = ring == 0 ? 32 : ring == 1 ? -32 : 0;
        for (uint8_t i = 0; i < 16; i++, angle += 16) {
            const int16_t left = Math16_Wrap(
                Math16_PolarX(
                    m_Players.loss_origin.x, m_Players.loss_radius, angle)
                + foreground_shift);
            const int16_t top = Math16_PolarY(
                m_Players.loss_origin.y, m_Players.loss_radius, angle + phase);
            Draw_BattleSprite(
                &sprite, &clip, left, top, -1, DRAW_REPLACE, 0xffff);
        }
    }
}

static void M_HumanMovement(PLAYER *const player, const uint16_t keys)
{
    uint16_t movement = keys & 0x0f0f;
    bool first = true;
    while (true) {
        const MOVE_RESULT result = M_Move(movement, player->speed);
        if (result == MOVE_INVALID && first
            && player->movement_last != movement) {
            movement &= (uint16_t)~player->movement_last;
            first = false;
            continue;
        }
        if (result == MOVE_VALID) {
            M_Position(player);
        }
        break;
    }
    if (first) {
        player->movement_last = movement;
    }
}

static void M_Knockback(const uint8_t index, RANDOM *const random)
{
    PLAYER *const player = &m_Players.players[index];
    if (player->knockback_time == 64) {
        Audio_PlayEffect(2);
        player->knockback_angle = Random_Ring(random) & 63;
        if (player->center.x < 2304) {
            if (player->center.y > 2944) {
                player->knockback_angle += 192;
            }
        } else {
            player->knockback_angle += player->center.y < 2944 ? 64 : 128;
        }
        player->knockback_length = 64;
    }
    if (player->knockback_time > 32) {
        player->knockback_length -= 2;
        const MATH16_VECTOR vector =
            Math16_Vector(player->knockback_length, player->knockback_angle);
        m_Players.velocity =
            (MATH16_VECTOR) { M_Byte(vector.x), M_Byte(vector.y) };
        M_Position(player);
    } else if (player->knockback_time == 0) {
        player->knockback_active = false;
    }
    player->knockback_time--;
    player->gauge_charged = 0;
    Cpu_ResetFrame(index);
}

static void M_ApplyCharge(const uint8_t index, const CHARGE_RESULT charge)
{
    PLAYER *const player = &m_Players.players[index];
    if (charge.clear_charge) {
        player->gauge_charged = 0;
    }
    if (charge.stop_shooting) {
        player->shot_active = 0;
    }
    if (charge.resume_shooting) {
        player->shot_active = 1;
    }
    Audio_PlayEffect(charge.sound);
}

static void M_Hyper(
    const uint8_t index, RANDOM *const random, const uint32_t frame)
{
    PLAYER *const player = &m_Players.players[index];
    if (!player->hyper_handler) {
        player->shot_mode = 1;
        if (player->hyper_active) {
            player->hyper_handler = true;
        }
        return;
    }
    if (!player->hyper_active) {
        player->hyper_handler = false;
        Charge_EndHyper(index);
        return;
    }
    switch (player->character) {
    case CHARACTER_REIMU:
        player->shot_mode = 4;
        break;
    case CHARACTER_MIMA:
        player->shot_mode = 2;
        player->shot_active = 2;
        break;
    case CHARACTER_MARISA:
        player->shot_mode = 0;
        M_ApplyCharge(index, Charge_AddHyper(index, player->center, random));
        break;
    case CHARACTER_ELLEN:
        player->shot_mode = 1;
        if ((frame & 3) == 0) {
            M_ApplyCharge(
                index, Charge_AddHyper(index, player->center, random));
        }
        return;
    case CHARACTER_RIKAKO:
        if (player->gauge_available > 4000) {
            M_ApplyCharge(
                index, Charge_AddHyper(index, player->center, random));
        }
        break;
    default:
        player->shot_mode = 3;
        break;
    }
    const bool slow = player->character == CHARACTER_MARISA
        || player->character == CHARACTER_RIKAKO;
    for (size_t i = 0; i < 4; i++) {
        const int16_t adjustment = i < 2 ? (slow ? -16 : 32)
            : slow ? (player->character == CHARACTER_MARISA ? -12 : -8)
                   : 24;
        player->speed[i] = (uint8_t)(player->speed[i] + adjustment);
    }
}

static void M_AddShots(const uint8_t index, RANDOM *const random)
{
    const PLAYER *const player = &m_Players.players[index];
    if (player->shot_mode == 0) {
        return;
    }
    MATH16_VECTOR center = player->center;
    if (player->shot_mode == 4) {
        center.y = Math16_Wrap(center.y - 16);
        MATH16_VECTOR amulet = { Math16_Wrap(center.x - 384), center.y };
        M_ApplyCharge(index, Charge_AddHyper(index, amulet, random));
        amulet.x = Math16_Wrap(center.x + 384);
        M_ApplyCharge(index, Charge_AddHyper(index, amulet, random));
    }
    Audio_PlayEffect(1);
    Shots_Add(
        index, center,
        player->shot_mode == 3       ? 4
            : player->shot_mode == 2 ? 2
                                     : 1);
}

static bool M_UseBomb(
    const uint8_t index, SESSION *const session, const int16_t foreground_shift)
{
    ASSERT(index < 2);
    PLAYER *const player = &m_Players.players[index];
    if (Bomb_IsActive(index) || player->hyper_active) {
        return false;
    }
    bool hyper = false;
    if (player->bombs != 0) {
        Bomb_Activate(index);
        player->bombs--;
        player->invincibility = 180;
    } else {
        if (player->gauge_available < 4080) {
            return false;
        }
        Audio_PlayEffect(7);
        player->hyper_active = true;
        Effects_AddExplosion(index, player->center, foreground_shift);
        hyper = true;
    }
    Session_ReduceSkill(session, index);
    return hyper;
}

static uint16_t M_CpuInput(
    const uint8_t index, uint16_t keys, RANDOM *const random,
    SESSION *const session, const PLAYER_INPUT *const input,
    PLAYER_ACTION *const action)
{
    PLAYER *const player = &m_Players.players[index];
    const CPU_ACTION cpu = Cpu_Update(
        index, random,
        (CPU_INPUT) {
            .boss_target = input->boss_target,
            .result_frame = input->result_frame,
            .gauge_charged = player->gauge_charged,
            .palette_tone = input->palette_tone,
            .protected = player->invincibility != 0 || player->hyper_active,
        });
    if (cpu.bomb && M_UseBomb(index, session, input->foreground_shift)) {
        action->damage_all = true;
    }
    const uint16_t period = cpu.formation == 0 ? 6
        : cpu.formation == 255                 ? 32
        : cpu.formation == 254                 ? 7
                                               : 10;
    if (input->result_frame % period == 0) {
        player->shot_release = 4;
        keys = GAME_KEY_SHOT;
    }
    if (cpu.hit) {
        player->shot_release = 4;
        return 0;
    }
    if ((player->bombs != 0 || player->halfhearts > 3)
        && (player->charge_thresholds[player->charge_cursor]
                < (player->gauge_available >> 4)
            || player->gauge_available == 4080)) {
        player->shot_release = 0;
        keys = GAME_KEY_SHOT;
        if (player->gauge_charged >= player->gauge_available) {
            player->shot_release = 4;
            keys = 0;
            player->charge_cursor = (player->charge_cursor + 1) % 64;
        }
    }
    return keys;
}

static bool M_ReleaseCharge(const uint8_t index, RANDOM *const random)
{
    PLAYER *const player = &m_Players.players[index];
    const uint16_t charged = player->gauge_charged;
    if (charged >= 1024) {
        M_ApplyCharge(index, Charge_Add(index, player->center, random));
        if (charged >= 2048) {
            player->gauge_available =
                Gauge_ReleaseCharge(index, charged, player->gauge_available);
        }
        player->invincibility += 6;
    }
    player->gauge_charged = 0;
    return charged >= 1024;
}

void Player_Init(const uint8_t characters[2])
{
    memset(&m_Players, 0, sizeof(m_Players));
    for (size_t i = 0; i < 2; i++) {
        ASSERT(characters[i] < CHARACTER_COUNT);
        memcpy(m_Players.players[i].speed, m_Speeds[characters[i]], 4);
        memcpy(m_Players.players[i].base_speed, m_Speeds[characters[i]], 5);
        m_Players.players[i].character = characters[i];
        m_Players.players[i].gauge_available = 1024;
    }
}

void Player_BeginRound(RANDOM *const random)
{
    for (size_t i = 0; i < 2; i++) {
        PLAYER *const player = &m_Players.players[i];
        player->center = (MATH16_VECTOR) { 2304, 5376 };
        for (size_t j = 0; j < 64; j++) {
            player->charge_thresholds[j] =
                (uint8_t)(((Random_Next(random) & 3) << 6) + 63);
        }
        player->charge_cursor = 0;
        player->invincibility = 50;
        player->halfhearts = 10;
        player->damage_next = 1;
        player->move_lock = 0;
        player->knockback_time = 0;
        player->knockback_active = false;
        player->lose_time = 0;
        player->hyper_active = false;
        player->hyper_handler = false;
        player->gauge_charged = 0;
        player->shot_active = 1;
        player->shot_mode = 1;
        player->bombs = 2;
    }
}

PLAYER_ACTION Player_Update(
    const uint8_t index, uint16_t keys, RANDOM *const random,
    SESSION *const session, const PLAYER_INPUT *const input)
{
    ASSERT(index < 2);
    PLAYER *const player = &m_Players.players[index];
    PLAYER_ACTION action = {};
    const uint8_t bombs = player->bombs;
    if (player->invincibility != 0) {
        player->invincibility--;
    }
    if (!input->banner && player->lose_time == 0) {
        memcpy(player->speed, player->base_speed, 4);
        M_Hyper(index, random, input->frame);
        if (player->move_lock == 0) {
            if (session->cpu[index]) {
                keys = M_CpuInput(index, keys, random, session, input, &action);
            } else {
                M_HumanMovement(player, keys);
            }
        } else {
            player->move_lock--;
        }
        if (player->knockback_active) {
            M_Knockback(index, random);
            action.suppress_collision = true;
        } else if (player->shot_release <= 2 && !player->hyper_active) {
            if (player->gauge_charged < player->gauge_available) {
                player->gauge_charged += player->base_speed[4];
                if (player->gauge_charged > player->gauge_available) {
                    player->gauge_charged = player->gauge_available;
                    player->spell_ready_frames = 0;
                }
                if (player->gauge_charged == 384) {
                    Audio_PlayEffect(9);
                }
            } else if (++player->spell_ready_frames >= 128) {
                action.suppress_collision = M_ReleaseCharge(index, random);
            }
        } else if (player->shot_release <= 4) {
            action.suppress_collision = M_ReleaseCharge(index, random);
        }
        if (player->shot_active == 2) {
            keys = 0;
        }
        if (player->move_lock == 0 && player->shot_active != 0) {
            if (((keys & GAME_KEY_SHOT) != 0 || player->shot_active == 2)
                && player->shot_release > 2) {
                M_AddShots(index, random);
                player->shot_release = 0;
            } else if (
                (keys & GAME_KEY_SHOT) == 0 && player->shot_release < 8) {
                player->shot_release++;
            }
            if ((keys & GAME_KEY_BOMB) != 0
                && M_UseBomb(index, session, input->foreground_shift)) {
                action.damage_all = true;
            }
            if (player->shot_active == 2) {
                player->shot_active = 1;
            }
        }
        if (player->hyper_active) {
            if (player->gauge_available > 1024) {
                player->gauge_available -= 6;
            } else {
                player->hyper_active = false;
                player->gauge_available = 1024;
            }
            action.suppress_collision = true;
        }
    }
    M_Pose(player);
    action.spent_bomb = player->bombs != bombs;
    return action;
}

PLAYER_HIT Player_CheckHit(
    const uint8_t index, SESSION *const session,
    const uint8_t cpu_damage_additional, const int16_t tone,
    const int16_t foreground_shift, const bool suppressed)
{
    ASSERT(index < 2);
    PLAYER *const player = &m_Players.players[index];
    PLAYER_HIT result = { .halfhearts = player->halfhearts };
    if (suppressed || player->invincibility != 0 || player->hyper_active
        || player->lose_time != 0) {
        return result;
    }
    MATH16_VECTOR collision;
    if (!Collision_Query(index, player->center, 4, tone, &collision)
        || player->halfhearts == 0) {
        return result;
    }
    Effects_AddPlayerHit(index, player->center, foreground_shift);
    const int16_t damage = M_Damage(index, session, cpu_damage_additional);
    player->halfhearts = (int8_t)M_Byte(player->halfhearts - damage);
    if (player->halfhearts < 0) {
        player->halfhearts = 0;
    }
    if (player->halfhearts == 0) {
        player->lose_time = 48;
    } else {
        player->knockback_active = true;
        player->knockback_time = 64;
        player->invincibility = 110;
        player->move_lock = 64;
    }
    result.hit = true;
    result.halfhearts = player->halfhearts;
    result.defeated = player->halfhearts == 0;
    return result;
}

PLAYER_LOSS Player_UpdateLoss(
    const uint8_t index, const int16_t foreground_shift,
    const uint16_t result_frame)
{
    ASSERT(index < 2);
    PLAYER *const player = &m_Players.players[index];
    PLAYER_LOSS loss = {};
    if (player->lose_time == 0 || player->lose_time == 255) {
        return loss;
    }
    loss.active = true;
    if (player->lose_time == 48) {
        loss.started = true;
        m_Players.loss_origin.x = Math16_Wrap(
            16 + index * 320 + Math16_ToPixel(player->center.x)
            + foreground_shift - 24);
        m_Players.loss_origin.y = Math16_ToPixel(player->center.y) - 8;
        m_Players.loss_radius = 0;
    } else {
        m_Players.loss_radius = Math16_Wrap(m_Players.loss_radius + 9);
    }
    loss.foreground_shift = (player->lose_time & 3) < 2 ? 6 : -6;
    player->lose_time--;
    if (player->lose_time == 0) {
        memset(&m_Players.loss_origin, 0, sizeof(m_Players.loss_origin));
        m_Players.loss_radius = 0;
        player->lose_time = 255;
        loss.foreground_shift = 0;
        loss.palette_tone = 100;
        loss.finished = true;
    } else {
        loss.palette_tone = 100 + (result_frame & 1) * 30;
    }
    return loss;
}

MATH16_VECTOR Player_GetCenter(const uint8_t player)
{
    ASSERT(player < 2);
    return m_Players.players[player].center;
}

void Player_AddGauge(const uint8_t index, const uint8_t amount)
{
    ASSERT(index < 2);
    PLAYER *const player = &m_Players.players[index];
    if (!player->hyper_active && player->gauge_available < 4080) {
        player->gauge_available += amount;
        if (player->gauge_available > 4080) {
            player->gauge_available = 4080;
        }
    }
}

void Player_UpdateCharge(const uint8_t index, const MATH16_VECTOR *const boss)
{
    ASSERT(index < 2);
    M_ApplyCharge(
        index, Charge_Update(index, m_Players.players[index].center, boss));
}

uint8_t Player_HitAttack(
    const uint8_t player, const MATH16_VECTOR center,
    const MATH16_VECTOR radius, const bool bomb, const bool banner,
    RANDOM *const random, const PLAYFIELD_FRAME *const frame)
{
    ASSERT(player < 2);
    if (center.y < 0 || banner) {
        return 0;
    }
    uint8_t damage =
        Shots_Hit(player, center, radius, frame->foreground_shift[player]);
    const CHARGE_HIT charge = Charge_Hit(
        player, center, radius, frame->result_frame, random,
        frame->foreground_shift[player]);
    Audio_PlayEffect(charge.sound);
    damage += charge.damage;
    if (bomb && (frame->result_frame & 1) == 0) {
        damage++;
    }
    return damage;
}

void Player_RestoreCenter(const uint8_t player, const MATH16_VECTOR center)
{
    ASSERT(player < 2);
    m_Players.players[player].center = center;
}

bool Player_Move(const uint8_t index, const uint16_t direction)
{
    ASSERT(index < 2);
    PLAYER *const player = &m_Players.players[index];
    const MOVE_RESULT result = M_Move(direction, player->speed);
    if (result == MOVE_VALID) {
        M_Position(player);
    }
    M_Pose(player);
    return result == MOVE_VALID;
}

void Player_Draw(
    const BFNT *const patterns[2], const BFNT *const rings,
    const PI_IMAGE *const enemy, const int16_t foreground_shift[2],
    const uint16_t result_frame, const bool page_back)
{
    const CLIP clip = { 0, 0, 639, 399 };
    for (uint8_t i = 0; i < 2; i++) {
        const BFNT *const bank = patterns[i];
        ASSERT(
            bank->width == 32 && bank->height == 32 && bank->count == 9
            && bank->bits_per_pixel == 4);
        const PLAYER *const player = &m_Players.players[i];
        if (player->lose_time != 0) {
            if (player->lose_time != 255) {
                M_DrawLoss(i, enemy, foreground_shift[i]);
            }
            continue;
        }
        if (page_back && (player->hyper_active || player->invincibility != 0)) {
            continue;
        }
        const SPRITE_VIEW sprite = {
            .pixels = bank->pixels + player->movement_cel * 3 * 32 * 32,
            .width = 32,
            .height = 32,
            .stride = 32,
        };
        Draw_BattleSprite(
            &sprite, &clip,
            Math16_Wrap(
                i * 320 + Math16_ToPixel(player->center.x)
                + foreground_shift[i]),
            Math16_ToPixel(player->center.y) - 16, -1, DRAW_REPLACE, 0xffff);
    }
    for (uint8_t i = 0; i < 2; i++) {
        const PLAYER *const player = &m_Players.players[i];
        if (player->lose_time != 0) {
            continue;
        }
        const int16_t left = Math16_Wrap(
            i * 320 + Math16_ToPixel(player->center.x) + foreground_shift[i]);
        const int16_t top = player->center.y >= 0
            ? player->center.y / 32
            : -((-player->center.y + 31) / 32);
        if (page_back && (player->hyper_active || player->invincibility != 0)) {
            const uint8_t glow = player->hyper_active ? 2 : 1;
            Draw_Pattern(
                patterns[i], player->movement_cel * 3 + glow, left, top - 8);
        }
        if (player->gauge_charged >= 256) {
            ASSERT(
                rings->width == 32 && rings->height == 16
                && rings->count == 16);
            const uint8_t level = player->gauge_charged < 1024 ? 0
                : player->gauge_charged < 2048                 ? 4
                : player->gauge_charged < 4080                 ? 8
                                                               : 12;
            Draw_Pattern(
                rings, level + ((result_frame >> 2) & 3), left, top - 15);
        }
    }
}

PLAYER_HUD Player_GetHud(const uint8_t player)
{
    ASSERT(player < 2);
    const PLAYER *const state = &m_Players.players[player];
    return (PLAYER_HUD) {
        .gauge_available = state->gauge_available,
        .gauge_charged = state->gauge_charged,
        .halfhearts = state->halfhearts,
        .bombs = state->bombs,
        .hyper_active = state->hyper_active,
    };
}

void Player_AdvanceDamage(void)
{
    for (uint8_t p = 0; p < 2; p++) {
        if (m_Players.players[p].damage_next < 6) {
            m_Players.players[p].damage_next++;
        }
    }
}
