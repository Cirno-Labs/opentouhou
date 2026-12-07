#include "th02/player.h"

#include "th02/audio.h"
#include "th02/background.h"
#include "th02/bomb.h"
#include "th02/display/draw.h"
#include "th02/effect_pool.h"
#include "th02/hud.h"
#include "th02/performance.h"
#include "th02/score.h"
#include "th02/shot_pool.h"

#include "core/base/assert.h"
#include "core/base/utils.h"
#include "pc98/zun/math16.h"

#include <string.h>

#define BOMB_END_INVINCIBILITY_FRAMES 70
#define MISS_INVINCIBILITY_FRAMES 220

static PLAYER m_Player;
const PLAYER *const g_Player = &m_Player;

static MISS m_Miss;
const MISS *const g_PlayerMiss = &m_Miss;

static const uint8_t m_Power[] = { 1, 1, 4, 8, 16, 24, 32, 40, 52, 64 };
static const int8_t m_StageSpeeds[] = { 5, 4, 3 };
static const int8_t m_StageDiagonals[] = { 4, 3, 3 };

static void M_Protect(void)
{
    if (m_Player.bomb_invincible != 0
        || (m_Player.invincibility != 0 && m_Miss.active == 0)) {
        m_Player.hit = 0;
    }
}

// Draws a body or tiny option sprite at position plus scroll, which wraps
// to a word and drops 400 once.
static void M_PutPlayer(
    const PATTERN_BANK *const patterns, const ENTITY_POINT position,
    const int16_t scroll, const uint16_t sprite, const bool tiny)
{
    int16_t top = Math16_Wrap(position.y + scroll);
    if (top >= 400) {
        top -= 400;
    }
    ASSERT(sprite < PATTERN_LIMIT);
    const PATTERN *const pattern = &patterns->entries[sprite];
    ASSERT(pattern->data != nullptr);
    if (tiny) {
        Draw_SpriteRollTiny(pattern, position.x, top);
    } else {
        Draw_SpriteRoll(pattern, position.x, top);
    }
}

static void M_MissSparks(const uint8_t back, const int16_t count)
{
    const ENTITY_POINT position = m_Player.position[back];
    EffectPool_AddSparks(
        back, Math16_Wrap(position.x + 16), (uint16_t)(position.y + 24), 128,
        count, true);
}

static void M_MissItems(
    PLAYER_RESULT *const result, const uint8_t back, const bool last_life)
{
    result->drop_items = true;
    result->last_life = last_life;
    result->drop_pos = m_Player.position[back];
}

static void M_InitMiss(void)
{
    memset(&m_Miss, 0, sizeof(m_Miss));
}

void Player_Init(void)
{
    memset(&m_Player, 0, sizeof(m_Player));
    m_Player.power = 1;
    m_Player.option_sprite = 72;
    M_InitMiss();
    ShotPool_Init();
    Bomb_Init();
}

static void M_ResetMissStage(void)
{
    m_Miss.stage_misses = 0;
    m_Miss.frame = 0;
    m_Miss.active = 0;
}

void Player_BeginStage(const uint8_t type)
{
    ASSERT(type < 3);
    for (size_t page = 0; page < 2; page++) {
        m_Player.position[page] = (ENTITY_POINT) { 208, 336 };
    }
    m_Player.shot_type = type;
    ShotPool_BeginStage(type);
    m_Player.invincibility = 0;
    m_Player.bomb_invincible = 0;
    M_ResetMissStage();
    m_Player.hit = 0;
    m_Player.option_sprite = 72 + type;
    m_Player.speed_x = m_Player.speed_y = m_StageSpeeds[type];
    m_Player.diagonal_x = m_Player.diagonal_y = m_StageDiagonals[type];
}

static void M_Move(const uint8_t back, const int16_t dx, const int16_t dy)
{
    ASSERT(back < 2);
    int16_t y = Math16_Wrap(m_Player.position[back].y + dy);
    y = CLAMP(y, 16, 344);
    m_Player.current.y = m_Player.position[back].y = y;
    int16_t x = Math16_Wrap(m_Player.position[back].x + dx);
    x = CLAMP(x, 28, 390);
    m_Player.current.x = m_Player.position[back].x = x;
}

void Player_Invalidate(const bool reduce_effects)
{
    ASSERT(g_PlayfieldPages->back < 2 && g_PlayfieldPages->front < 2);
    ShotPool_Invalidate(reduce_effects);
    Background_Mark(
        g_PlayfieldPages->scroll, m_Player.position[g_PlayfieldPages->back].x,
        m_Player.position[g_PlayfieldPages->back].y, 32, 48);
    Background_Mark(
        g_PlayfieldPages->scroll, m_Player.option[g_PlayfieldPages->back].x,
        m_Player.option[g_PlayfieldPages->back].y, 16, 16);
    const ENTITY_POINT right = {
        Math16_Wrap(m_Player.option[g_PlayfieldPages->back].x + 48),
        m_Player.option[g_PlayfieldPages->back].y,
    };
    Background_Mark(g_PlayfieldPages->scroll, right.x, right.y, 16, 16);
    m_Player.position[g_PlayfieldPages->back] =
        m_Player.position[g_PlayfieldPages->front];
}

void Player_Control(const uint16_t keys)
{
    const uint8_t back = g_PlayfieldPages->back;
    ASSERT(back < 2);
    M_Protect();
    if (m_Player.hit != 0) {
        return;
    }
    uint16_t direction;
    switch (keys & 0xf000) {
    case GAME_KEY_UP_LEFT:
        direction = GAME_KEY_UP | GAME_KEY_LEFT;
        break;
    case GAME_KEY_UP_RIGHT:
        direction = GAME_KEY_UP | GAME_KEY_RIGHT;
        break;
    case GAME_KEY_DOWN_LEFT:
        direction = GAME_KEY_DOWN | GAME_KEY_LEFT;
        break;
    case GAME_KEY_DOWN_RIGHT:
        direction = GAME_KEY_DOWN | GAME_KEY_RIGHT;
        break;
    default:
        direction = keys & 15;
    }
    int16_t dx = 0;
    int16_t dy = 0;
    m_Player.sprite = 0;
    switch (direction) {
    case GAME_KEY_UP:
        dy = -m_Player.speed_y;
        break;
    case GAME_KEY_DOWN:
        dy = m_Player.speed_y;
        break;
    case GAME_KEY_LEFT:
        dx = -m_Player.speed_x;
        m_Player.sprite = 2;
        break;
    case GAME_KEY_RIGHT:
        dx = m_Player.speed_x;
        m_Player.sprite = 3;
        break;
    case GAME_KEY_UP | GAME_KEY_LEFT:
    case GAME_KEY_DOWN | GAME_KEY_LEFT:
        dx = -m_Player.diagonal_x;
        dy = direction == (GAME_KEY_UP | GAME_KEY_LEFT) //
            ? -m_Player.diagonal_y
            : m_Player.diagonal_y;
        m_Player.sprite = 2;
        break;
    case GAME_KEY_UP | GAME_KEY_RIGHT:
    case GAME_KEY_DOWN | GAME_KEY_RIGHT:
        dx = m_Player.diagonal_x;
        dy = direction == (GAME_KEY_UP | GAME_KEY_RIGHT) //
            ? -m_Player.diagonal_y
            : m_Player.diagonal_y;
        m_Player.sprite = 3;
        break;
    default:
        break;
    }
    if (m_Player.speed_x == 5) {
        dx += dx < 0 ? back : dx > 0 ? -back : 0;
        dy += dy < 0 ? back : dy > 0 ? -back : 0;
    }
    M_Move(back, dx, dy);
    m_Player.option[back].x = Math16_Wrap(m_Player.current.x - 16 - dx);
    m_Player.option[back].y = Math16_Wrap(m_Player.current.y + 16 - dy);
    ShotPool_Fire(
        back, keys, m_Player.shot_type, m_Player.current,
        m_Player.option[back]);
    if ((keys & GAME_KEY_BOMB) != 0) {
        if (Bomb_Activate()) {
            m_Player.bomb_invincible = 1;
        }
    }
}

static void M_ClearHit(void)
{
    m_Player.hit = 0;
}

static void M_Kill(void)
{
    m_Player.hit = 255;
}

static void M_MoveMissY(const uint8_t back, const int16_t dy)
{
    m_Player.position[back].y = Math16_Wrap(m_Player.position[back].y + dy);
}

static void M_Respawn(void)
{
    for (size_t page = 0; page < 2; page++) {
        m_Player.position[page] = (ENTITY_POINT) { 208, 366 };
    }
}

static void M_SyncCurrent(const uint8_t back)
{
    m_Player.current = m_Player.position[back];
}

static void M_UpdateMiss(
    PLAYER_RESULT *const result, const PATTERN_BANK *const patterns,
    const uint8_t start_bombs)
{
    ASSERT(g_PlayfieldPages->back < 2);

    if (m_Miss.frame == 0) {
        Audio_PlayEffect(AUDIO_EFFECT_BOSS_HEAVY_HIT);
        m_Miss.active = 1;
        m_Miss.stage_misses++;
        Score_Commit();
        Performance_CountMiss();
        M_MissSparks(g_PlayfieldPages->back, 16);
    }
    M_SyncCurrent(g_PlayfieldPages->back);
    m_Miss.frame++;
    if (m_Miss.frame < 24) {
        M_PutPlayer(
            patterns, m_Player.position[g_PlayfieldPages->back],
            g_PlayfieldPages->scroll, 4 + (m_Miss.frame >> 2), false);
    } else if (m_Miss.frame == 24) {
        Player_BeginInvincibility(MISS_INVINCIBILITY_FRAMES);
        Performance_ApplyMissPenalty();
        M_MissSparks(g_PlayfieldPages->back, 32);
        if (g_Score->lives == 0) {
            m_Miss.frame = 0;
            M_MissItems(result, g_PlayfieldPages->back, true);
            M_Kill();
        } else {
            ASSERT(g_ShotPool->weapon.level < sizeof(m_Power));
            Player_SetPower(m_Power[g_ShotPool->weapon.level]);
            ShotPool_SetWeaponLevel(Hud_DrawPower(m_Player.power));
            M_MissItems(result, g_PlayfieldPages->back, false);
        }
    } else if (m_Miss.frame < 43) {
        M_MoveMissY(g_PlayfieldPages->back, 4);
    } else if (m_Miss.frame == 43) {
        Score_LoseLife((int8_t)start_bombs);
        Hud_DrawLives(g_Score->lives);
        Hud_DrawBombs(g_Score->bombs);
        M_MissSparks(g_PlayfieldPages->back, 16);
        M_Respawn();
    } else if (m_Miss.frame < 68) {
        M_MoveMissY(g_PlayfieldPages->back, -2);
        M_PutPlayer(
            patterns, m_Player.position[g_PlayfieldPages->back],
            g_PlayfieldPages->scroll, 0, false);
    } else {
        m_Miss.frame = 0;
        m_Miss.active = 0;
        M_ClearHit();
    }
}

PLAYER_RESULT Player_Update(
    const uint32_t frame, const bool reduce_effects,
    const PATTERN_BANK *const patterns, const uint8_t start_bombs)
{
    ASSERT(g_PlayfieldPages->back < 2);
    PLAYER_RESULT result = { 0 };
    M_Protect();
    if (m_Player.invincibility != 0) {
        m_Player.invincibility--;
    }
    ShotPool_Update(reduce_effects, frame, patterns);
    if (m_Player.hit != 0) {
        M_UpdateMiss(&result, patterns, start_bombs);
        if (m_Player.hit == 255) {
            m_Player.hit = 0;
            result.game_over = true;
        }
        return result;
    }
    if ((m_Player.invincibility & 3u) < 3) {
        M_PutPlayer(
            patterns, m_Player.current, g_PlayfieldPages->scroll,
            (uint16_t)m_Player.sprite, false);
    }
    if (m_Player.power >= 8) {
        M_PutPlayer(
            patterns, m_Player.option[g_PlayfieldPages->back],
            g_PlayfieldPages->scroll, m_Player.option_sprite, true);
        const ENTITY_POINT right = {
            Math16_Wrap(m_Player.option[g_PlayfieldPages->back].x + 48),
            m_Player.option[g_PlayfieldPages->back].y,
        };
        M_PutPlayer(
            patterns, right, g_PlayfieldPages->scroll, m_Player.option_sprite,
            true);
    }
    return result;
}

void Player_Hit(void)
{
    m_Player.hit = 1;
}

void Player_BeginInvincibility(const uint8_t frames)
{
    m_Player.invincibility = frames;
}

void Player_SetPower(const uint8_t power)
{
    m_Player.power = power;
}

void Player_AddPower(const int16_t delta)
{
    m_Player.power = (uint8_t)(m_Player.power + delta);
}

void Player_SyncOptions(const uint8_t from, const uint8_t to)
{
    m_Player.option[to] = m_Player.option[from];
}

void Player_EndBomb(void)
{
    m_Player.bomb_invincible = 0;
    m_Player.invincibility = BOMB_END_INVINCIBILITY_FRAMES;
}

void Player_SyncPositionY(const uint8_t page)
{
    m_Player.position[page].y = m_Player.current.y;
}

void Player_PlaceOption(const uint8_t page)
{
    m_Player.option[page] = (ENTITY_POINT) {
        Math16_Wrap(m_Player.current.x - 16),
        Math16_Wrap(m_Player.current.y + 16),
    };
}

void Player_DrawScene(const PATTERN_BANK *const patterns)
{
    const int16_t scroll = g_PlayfieldPages->scroll;
    M_PutPlayer(patterns, m_Player.current, scroll, 0, false);
    const ENTITY_POINT option = m_Player.option[g_PlayfieldPages->back];
    M_PutPlayer(patterns, option, scroll, 72, true);
    M_PutPlayer(
        patterns,
        (ENTITY_POINT) { .x = Math16_Wrap(option.x + 48), .y = option.y },
        scroll, 72, true);
}
