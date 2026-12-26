#include "th05/player.h"

#include "th05/audio.h"
#include "th05/background.h"
#include "th05/bomb.h"
#include "th05/bullet_pool.h"
#include "th05/display/draw.h"
#include "th05/hud.h"
#include "th05/item_pool.h"
#include "th05/performance.h"
#include "th05/shot_pool.h"

#include "core/base/assert.h"
#include "core/base/utils.h"
#include "pc98/zun/palette.h"

#include <string.h>

#define M_OPTION_IMAGE 6

typedef struct {
    int16_t aligned;
    int16_t diagonal;
} M_SPEED;

static const M_SPEED m_Speeds[CHARACTER_COUNT] = {
    [CHARACTER_REIMU] = { 56, 40 },
    [CHARACTER_MARISA] = { 64, 48 },
    [CHARACTER_MIMA] = { 72, 52 },
    [CHARACTER_YUUKA] = { 56, 40 },
};

static struct {
    PLAYER view;
    MATH16_VECTOR previous;
    MATH16_VECTOR velocity;
    MATH16_VECTOR previous_options;
    const PLAYER_ASSETS *assets;
    M_SPEED speed;
    uint16_t previous_input;
    uint16_t explosion_radius;
    uint8_t explosion_angle;
    uint8_t respawn_time;
    bool bomb_disabled;
    bool begun;
} m_Player;

const PLAYER *const g_Player = &m_Player.view;

static void M_SetVelocity(const int16_t x, const int16_t y)
{
    if (x != 0 && y != 0) {
        m_Player.velocity.x = (int16_t)(x * m_Player.speed.diagonal);
        m_Player.velocity.y = (int16_t)(y * m_Player.speed.diagonal);
    } else if (x != 0) {
        m_Player.velocity.x = (int16_t)(x * m_Player.speed.aligned);
    } else if (y != 0) {
        m_Player.velocity.y = (int16_t)(y * m_Player.speed.aligned);
    }
}

static bool M_Move(const uint16_t input)
{
    switch (input) {
    case 0:
        break;
    case GAME_KEY_LEFT:
        M_SetVelocity(-1, 0);
        break;
    case GAME_KEY_DOWN | GAME_KEY_LEFT:
    case GAME_KEY_DOWN_LEFT:
        M_SetVelocity(-1, 1);
        break;
    case GAME_KEY_DOWN:
        M_SetVelocity(0, 1);
        break;
    case GAME_KEY_DOWN | GAME_KEY_RIGHT:
    case GAME_KEY_DOWN_RIGHT:
        M_SetVelocity(1, 1);
        break;
    case GAME_KEY_RIGHT:
        M_SetVelocity(1, 0);
        break;
    case GAME_KEY_UP | GAME_KEY_RIGHT:
    case GAME_KEY_UP_RIGHT:
        M_SetVelocity(1, -1);
        break;
    case GAME_KEY_UP:
        M_SetVelocity(0, -1);
        break;
    case GAME_KEY_UP | GAME_KEY_LEFT:
    case GAME_KEY_UP_LEFT:
        M_SetVelocity(-1, -1);
        break;
    default:
        return false;
    }
    return true;
}

static void M_MovePosition(void)
{
    m_Player.previous = m_Player.view.position;
    m_Player.view.position.x =
        Math16_Wrap(m_Player.view.position.x + m_Player.velocity.x);
    m_Player.view.position.y =
        Math16_Wrap(m_Player.view.position.y + m_Player.velocity.y);
}

static void M_Bomb(void)
{
    const SESSION *const session = g_Session;
    if (g_Bomb->active || session->bombs == 0 || m_Player.bomb_disabled) {
        return;
    }
    if (m_Player.view.miss_time != 0) {
        if (m_Player.view.miss_time <= 32) {
            return;
        }
        m_Player.view.miss_time = 0;
        m_Player.view.hit = false;
        m_Player.respawn_time = 0;
    }
    Session_SetResources(session->lives, (uint8_t)(session->bombs - 1));
    Hud_DrawBombs(session->bombs);
    m_Player.view.invincibility = Bomb_Start();
    Session_RecordPlayerStatistics(
        session->misses, (uint8_t)(session->bombs_used + 1));
    Performance_Lower(1);
}

static void M_StartMiss(void)
{
    const SESSION *const session = g_Session;
    m_Player.velocity.x = 0;
    m_Player.velocity.y = 0;
    ShotPool_ResetOverflow();
    m_Player.explosion_radius = 0;
    ItemPool_AddMiss(m_Player.view.position);
    const uint8_t power = g_ShotPower->power;
    ShotPool_SetPower(power - MIN(power / 4, 16));
    ShotPool_RefreshLevel();
    Audio_PlayEffect(AUDIO_EFFECT_MISS);
    Performance_RecordMiss();
    Session_RecordPlayerStatistics(
        (uint8_t)(session->misses + 1), session->bombs_used);
}

static PLAYER_UPDATE M_Miss(
    const uint16_t stage_frame, const uint8_t boss_phase)
{
    PLAYER_UPDATE result = {};
    m_Player.view.miss_time--;
    if (m_Player.view.miss_time > 32) {
        return result;
    }
    if (m_Player.view.miss_time == 32) {
        M_StartMiss();
    }
    const uint8_t dream = g_ItemPool->dream;
    if (dream <= 2) {
        ItemPool_SetDream(1);
    } else if (boss_phase == 0 || (stage_frame & 1) != 0) {
        ItemPool_SetDream((uint8_t)(dream - 2));
    } else {
        ItemPool_SetDream(dream);
    }
    m_Player.explosion_radius = (uint16_t)(m_Player.explosion_radius + 112);
    m_Player.explosion_angle += 8;
    if (m_Player.view.miss_time >= 4) {
        return result;
    }
    const SESSION *const session = g_Session;
    if (session->lives > 1) {
        Palette_SetToneQuiet((m_Player.view.miss_time & 1) != 0 ? 150 : 100);
        result.palette_changed = true;
    }
    if (m_Player.view.miss_time != 0) {
        return result;
    }
    m_Player.view.position.x = m_Player.previous.x = 192 * 16;
    m_Player.view.position.y = m_Player.previous.y = 368 * 16;
    m_Player.velocity.x = 0;
    m_Player.velocity.y = -32;
    if (session->lives > 1) {
        Session_SetResources((uint8_t)(session->lives - 1), session->bombs);
        Hud_DrawLives(session->lives);
        Session_SetResources(session->lives, session->credit_bombs);
        Hud_DrawBombs(session->bombs);
        BulletPool_SetClearTime(32);
    } else {
        result.result = PLAYER_GAME_OVER;
    }
    return result;
}

static int16_t M_PhysicalY(const int16_t y, const bool scroll_active)
{
    int16_t top = Math16_ToPixel(y);
    if (scroll_active) {
        top = Math16_Wrap(top + g_Background->scroll_line);
    }
    if (top < 0) {
        top += 400;
    } else if (top >= 400) {
        top -= 400;
    }
    return top;
}

static MATH16_VECTOR M_ExplosionPoint(const int16_t radius, const uint8_t angle)
{
    return (MATH16_VECTOR) {
        Math16_PolarX(m_Player.view.position.x, radius, angle),
        Math16_PolarY(m_Player.view.position.y, radius, angle),
    };
}

static bool M_ExplosionVisible(const MATH16_VECTOR point)
{
    return point.y >= -128 && point.y < 376 * 16 && point.x >= -128
        && point.x < 392 * 16;
}

static uint8_t M_DrawOptions(const bool scroll_active, const uint8_t color)
{
    const int16_t left = Math16_ToPixel(m_Player.view.options.x);
    const int16_t top =
        M_PhysicalY(Math16_Wrap(m_Player.view.options.y + 128), scroll_active);
    const BFNT_PATTERN_BANK *const bank = m_Player.assets->small_patterns;
    Draw_PackedTinyPattern(bank, M_OPTION_IMAGE, left, top, 16);
    Draw_PackedTinyPattern(bank, M_OPTION_IMAGE, left + 48, top, 16);
    return Draw_PackedTinyColor(bank, M_OPTION_IMAGE, 16, color);
}

void Player_Begin(const PLAYER_ASSETS *const assets)
{
    const SESSION *const session = g_Session;
    ASSERT(!m_Player.begun);
    ASSERT(session->character >= 0 && session->character < CHARACTER_COUNT);
    ASSERT(assets->hero->width == 32 && assets->hero->height == 48);
    ASSERT(assets->hero->count >= 3 && assets->hero->bytes != nullptr);
    ASSERT(assets->death->width == 48 && assets->death->height == 48);
    ASSERT(assets->death->count >= 1 && assets->death->bytes != nullptr);
    ASSERT(
        assets->small_patterns->width == 16
        && assets->small_patterns->height == 16);
    ASSERT(
        assets->small_patterns->count > M_OPTION_IMAGE
        && assets->small_patterns->bytes != nullptr);
    memset(&m_Player, 0, sizeof(m_Player));
    m_Player.assets = assets;
    m_Player.speed = m_Speeds[session->character];
    m_Player.begun = true;
}

void Player_End(void)
{
    memset(&m_Player, 0, sizeof(m_Player));
}

void Player_ResetStage(void)
{
    ASSERT(m_Player.begun);
    m_Player.view.position.x = m_Player.previous.x = 192 * 16;
    m_Player.view.position.y = m_Player.previous.y = 320 * 16;
    m_Player.respawn_time = 0;
    m_Player.view.miss_time = 0;
    m_Player.view.hit = false;
    m_Player.view.invincibility = 64;
}

void Player_MarkHit(void)
{
    ASSERT(m_Player.begun);
    m_Player.view.hit = true;
}

void Player_SetBombDisabled(const bool disabled)
{
    ASSERT(m_Player.begun);
    m_Player.bomb_disabled = disabled;
}

void Player_SetInvincibility(const uint8_t frames)
{
    ASSERT(m_Player.begun);
    m_Player.view.invincibility = frames;
}

PLAYER_UPDATE Player_Update(
    const INPUT_FRAME input, const uint16_t stage_frame,
    const uint8_t boss_phase)
{
    ASSERT(m_Player.begun);
    if (m_Player.view.invincibility != 0) {
        m_Player.view.invincibility--;
        m_Player.view.hit = false;
    } else if (m_Player.view.hit) {
        m_Player.view.miss_time = 40;
        m_Player.view.hit = false;
        m_Player.view.invincibility = 192;
        m_Player.respawn_time = 72;
        m_Player.velocity.x = 0;
        m_Player.velocity.y = 0;
    }
    if (m_Player.respawn_time == 0) {
        m_Player.velocity.x = 0;
        m_Player.velocity.y = 0;
        uint16_t movement = input.actions & 0x0f0f;
        bool retry = true;
        while (true) {
            if (M_Move(movement) || !retry
                || m_Player.previous_input == movement) {
                break;
            }
            movement &= (uint16_t)~m_Player.previous_input;
            retry = false;
        }
        if (input.focus) {
            m_Player.velocity.x /= 2;
            m_Player.velocity.y /= 2;
        }
        M_MovePosition();
        m_Player.view.position.x =
            MAX(8 * 16, MIN(m_Player.view.position.x, 376 * 16));
        m_Player.view.position.y =
            MAX(8 * 16, MIN(m_Player.view.position.y, 352 * 16));
        if (retry) {
            m_Player.previous_input = movement;
        }
        const bool pressed = (input.actions & GAME_KEY_SHOT) != 0;
        if (ShotPool_UpdateFire(pressed, m_Player.view.position)) {
            Audio_PlayEffect(AUDIO_EFFECT_SHOT);
        }
    } else {
        M_MovePosition();
        m_Player.respawn_time--;
    }
    m_Player.previous_options = m_Player.view.options;
    m_Player.view.options.x =
        Math16_Wrap(m_Player.view.position.x - m_Player.velocity.x);
    m_Player.view.options.y =
        Math16_Wrap(m_Player.view.position.y - m_Player.velocity.y);
    if ((input.actions & GAME_KEY_BOMB) != 0) {
        M_Bomb();
    }
    if (m_Player.view.miss_time != 0) {
        return M_Miss(stage_frame, boss_phase);
    }
    return (PLAYER_UPDATE) {};
}

void Player_Invalidate(void)
{
    ASSERT(m_Player.begun);
    if (m_Player.view.miss_time == 0) {
        Background_Invalidate(m_Player.previous, 32, 48);
        Background_Invalidate(m_Player.previous_options, 64, 16);
        return;
    }
    // Halved as unsigned here but as signed in the draw, as in the original.
    uint16_t radius = (uint16_t)(m_Player.explosion_radius - 112);
    uint8_t angle = m_Player.explosion_angle - 8;
    for (size_t i = 0; i < 8; i++, angle += 64) {
        if (i == 4) {
            radius /= 2;
            angle = (uint8_t)-angle;
        }
        const MATH16_VECTOR point = M_ExplosionPoint((int16_t)radius, angle);
        if (M_ExplosionVisible(point)) {
            Background_Invalidate(point, 48, 48);
        }
    }
}

int16_t Player_Draw(const uint16_t frame, const bool scroll_active)
{
    ASSERT(m_Player.begun);
    int16_t color = -1;
    if (m_Player.view.miss_time == 0 || m_Player.view.miss_time > 32) {
        const int16_t left = Math16_ToPixel(m_Player.view.position.x) + 16;
        const int16_t top = M_PhysicalY(
            Math16_Wrap(m_Player.view.position.y - 128), scroll_active);
        const uint16_t image = m_Player.velocity.x < 0 //
            ? 1
            : m_Player.velocity.x != 0 //
                ? 2
                : 0;
        const BFNT_PATTERN_BANK *const hero = m_Player.assets->hero;
        if (m_Player.view.invincibility != 0 && (frame & 3) == 0) {
            Draw_PackedPatternMask(hero, image, left, top, 0, 15, true);
            color = 15;
        } else {
            Draw_PackedPattern(hero, image, left, top, true);
        }
        if (g_ShotPower->level >= 2) {
            const uint8_t held = color < 0 ? 0 : (uint8_t)color;
            color = M_DrawOptions(scroll_active, held);
        }
        return color;
    }
    if (m_Player.view.miss_time <= 1) {
        return color;
    }
    int16_t radius = Math16_Wrap(m_Player.explosion_radius);
    uint8_t angle = m_Player.explosion_angle;
    for (size_t i = 0; i < 8; i++, angle += 64) {
        if (i == 4) {
            radius /= 2;
            angle = (uint8_t)-angle;
        }
        const MATH16_VECTOR point = M_ExplosionPoint(radius, angle);
        if (M_ExplosionVisible(point)) {
            Draw_PackedPattern(
                m_Player.assets->death, 0, Math16_ToPixel(point.x) + 8,
                M_PhysicalY(Math16_Wrap(point.y - 128), scroll_active), true);
        }
    }
    return color;
}
