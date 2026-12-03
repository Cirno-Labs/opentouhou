#include "th04/player.h"

#include "th04/audio.h"
#include "th04/background.h"
#include "th04/bomb.h"
#include "th04/bullets.h"
#include "th04/display/draw.h"
#include "th04/display/palette.h"
#include "th04/hud.h"
#include "th04/items.h"
#include "th04/performance.h"

#include "core/base/assert.h"
#include "core/base/utils.h"

#include <string.h>

static struct {
    PLAYER view;
    MATH16_VECTOR previous;
    MATH16_VECTOR velocity;
    MATH16_VECTOR previous_options;
    SESSION *session;
    const PLAYER_ASSETS *assets;
    uint16_t previous_input;
    uint16_t explosion_radius;
    uint8_t explosion_angle;
    uint8_t respawn_time;
    uint16_t stage_defaults[4];
    uint8_t option_image;
    bool bomb_disabled;
    bool begun;
} m_Player;

const PLAYER *const g_Player = &m_Player.view;

static bool M_Move(const uint16_t input)
{
    int16_t x = 0;
    int16_t y = 0;
    switch (input) {
    case 0:
        break;
    case GAME_KEY_LEFT:
        x = -64;
        break;
    case GAME_KEY_DOWN | GAME_KEY_LEFT:
    case GAME_KEY_DOWN_LEFT:
        x = -48;
        y = 48;
        break;
    case GAME_KEY_DOWN:
        y = 64;
        break;
    case GAME_KEY_DOWN | GAME_KEY_RIGHT:
    case GAME_KEY_DOWN_RIGHT:
        x = 48;
        y = 48;
        break;
    case GAME_KEY_RIGHT:
        x = 64;
        break;
    case GAME_KEY_UP | GAME_KEY_RIGHT:
    case GAME_KEY_UP_RIGHT:
        x = 48;
        y = -48;
        break;
    case GAME_KEY_UP:
        y = -64;
        break;
    case GAME_KEY_UP | GAME_KEY_LEFT:
    case GAME_KEY_UP_LEFT:
        x = -48;
        y = -48;
        break;
    default:
        return false;
    }
    m_Player.velocity.x = x;
    m_Player.velocity.y = y;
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
    SESSION *const session = m_Player.session;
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
    Session_SetResources(
        session, session->lives, (uint8_t)(session->bombs - 1));
    Hud_DrawBombs(session->bombs);
    Bomb_Start();
    m_Player.view.invincibility = 255;
    Bullets_SetClearTime(192);
    Audio_PlayEffect(13);
    Items_SetPull(true);
    Session_RecordPlayerStatistics(
        session, session->misses, (uint8_t)(session->bombs_used + 1));
}

static PLAYER_UPDATE M_Miss(void)
{
    PLAYER_UPDATE result = {};
    m_Player.view.miss_time--;
    if (m_Player.view.miss_time > 32) {
        return result;
    }
    SESSION *const session = m_Player.session;
    if (m_Player.view.miss_time == 32) {
        m_Player.velocity.x = 0;
        m_Player.velocity.y = 0;
        Shots_ResetOverflow();
        m_Player.explosion_radius = 0;
        Items_AddMiss(m_Player.view.position);
        const uint8_t power = g_ShotPower->power;
        Shots_SetPower(power - MIN(power / 4, 16));
        Items_LoseDream();
        Shots_RefreshLevel();
        Audio_PlayEffect(2);
        Performance_RecordMiss();
        Session_RecordPlayerStatistics(
            session, (uint8_t)(session->misses + 1), session->bombs_used);
    }
    m_Player.explosion_radius = (uint16_t)(m_Player.explosion_radius + 112);
    m_Player.explosion_angle += 8;
    if (m_Player.view.miss_time >= 4) {
        return result;
    }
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
        Session_SetResources(
            session, (uint8_t)(session->lives - 1), session->bombs);
        Hud_DrawLives(session->lives);
        Session_SetResources(session, session->lives, session->credit_bombs);
        Hud_DrawBombs(session->bombs);
        Bullets_SetClearTime(32);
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

static bool M_ExplosionVisible(const MATH16_VECTOR point)
{
    return point.y >= -128 && point.y < 376 * 16 && point.x >= -128
        && point.x < 392 * 16;
}

void Player_Begin(SESSION *const session, const PLAYER_ASSETS *const assets)
{
    ASSERT(!m_Player.begun && session->program == PROGRAM_MAIN);
    ASSERT(session->character >= 0 && session->character < CHARACTER_COUNT);
    ASSERT(assets->hero->width == 32 && assets->hero->height == 48);
    ASSERT(assets->hero->count >= 3 && assets->hero->bytes != nullptr);
    ASSERT(assets->death->width == 48 && assets->death->height == 48);
    ASSERT(assets->death->count >= 1 && assets->death->bytes != nullptr);
    ASSERT(
        assets->small_patterns->width == 16
        && assets->small_patterns->height == 16);
    ASSERT(
        assets->small_patterns->count >= 12
        && assets->small_patterns->bytes != nullptr);
    memset(&m_Player, 0, sizeof(m_Player));
    m_Player.session = session;
    m_Player.assets = assets;
    m_Player.option_image = session->character == CHARACTER_REIMU ? 10 : 11;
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
    m_Player.stage_defaults[0] = m_Player.stage_defaults[1] = 0x40;
    m_Player.stage_defaults[2] = m_Player.stage_defaults[3] = 0x30;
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
    const INPUT_FRAME input, const MATH16_VECTOR homing,
    SHOT_TAIL_VALUES *const tail)
{
    ASSERT(m_Player.begun);
    if (m_Player.view.invincibility != 0) {
        m_Player.view.invincibility--;
    }
    if (m_Player.view.hit) {
        if (m_Player.view.invincibility != 0) {
            m_Player.view.hit = false;
        } else {
            Shots_LimitLaser();
            m_Player.view.miss_time = 40;
            m_Player.view.hit = false;
            m_Player.view.invincibility = 192;
            m_Player.respawn_time = 72;
            m_Player.velocity.x = 0;
            m_Player.velocity.y = 0;
        }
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
        if (Shots_UpdateFire(
                (input.actions & GAME_KEY_SHOT) != 0, m_Player.view.position,
                m_Player.view.options, homing, tail)) {
            Audio_PlayEffect(1);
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
        return M_Miss();
    }
    return (PLAYER_UPDATE) {};
}

void Player_Invalidate(void)
{
    ASSERT(m_Player.begun);
    if (m_Player.view.miss_time != 0) {
        int16_t radius = Math16_Wrap(m_Player.explosion_radius - 112);
        uint8_t angle = m_Player.explosion_angle - 8;
        for (size_t i = 0; i < 8; i++, angle += 64) {
            if (i == 4) {
                radius /= 2;
                angle = (uint8_t)-angle;
            }
            const MATH16_VECTOR point = {
                Math16_PolarX(m_Player.view.position.x, radius, angle),
                Math16_PolarY(m_Player.view.position.y, radius, angle),
            };
            if (M_ExplosionVisible(point)) {
                Background_Invalidate(point, 48, 48);
            }
        }
    } else {
        Background_Invalidate(m_Player.previous, 32, 48);
        Background_Invalidate(m_Player.previous_options, 64, 16);
    }
}

void Player_Draw(const uint16_t frame, const bool scroll_active)
{
    ASSERT(m_Player.begun);
    if (m_Player.view.miss_time == 0 || m_Player.view.miss_time > 32) {
        const int16_t left = Math16_ToPixel(m_Player.view.position.x) + 16;
        const int16_t top = M_PhysicalY(
            Math16_Wrap(m_Player.view.position.y - 128), scroll_active);
        const uint16_t image = m_Player.velocity.x < 0 //
            ? 1
            : m_Player.velocity.x != 0 //
                ? 2
                : 0;
        if (m_Player.view.invincibility != 0 && (frame & 3) == 0) {
            Draw_PackedPatternMask(
                m_Player.assets->hero, image, left, top, 0, 15, true);
        } else {
            Draw_PackedPattern(m_Player.assets->hero, image, left, top, true);
        }
        if (g_ShotPower->level < 2) {
            return;
        }
        const int16_t option_left = Math16_ToPixel(m_Player.view.options.x);
        const int16_t option_top = M_PhysicalY(
            Math16_Wrap(m_Player.view.options.y + 128), scroll_active);
        Draw_PackedTinyPattern(
            m_Player.assets->small_patterns, m_Player.option_image, option_left,
            option_top, 16);
        Draw_PackedTinyPattern(
            m_Player.assets->small_patterns, m_Player.option_image,
            option_left + 48, option_top, 16);
        return;
    }
    if (m_Player.view.miss_time <= 1) {
        return;
    }
    int16_t radius = Math16_Wrap(m_Player.explosion_radius);
    uint8_t angle = m_Player.explosion_angle;
    for (size_t i = 0; i < 8; i++, angle += 64) {
        if (i == 4) {
            radius /= 2;
            angle = (uint8_t)-angle;
        }
        const MATH16_VECTOR point = {
            Math16_PolarX(m_Player.view.position.x, radius, angle),
            Math16_PolarY(m_Player.view.position.y, radius, angle),
        };
        if (M_ExplosionVisible(point)) {
            Draw_PackedPattern(
                m_Player.assets->death, 0, Math16_ToPixel(point.x) + 8,
                M_PhysicalY(Math16_Wrap(point.y - 128), scroll_active), true);
        }
    }
}
