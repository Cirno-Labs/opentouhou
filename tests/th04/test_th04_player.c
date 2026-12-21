#include "tests/test.h"
#include "tests/th04/th04_session.h"
#include "th04/audio.h"
#include "th04/background.h"
#include "th04/bomb.h"
#include "th04/bullet_pool.h"
#include "th04/display/draw.h"
#include "th04/display/video.h"
#include "th04/hud.h"
#include "th04/item_pool.h"
#include "th04/performance.h"
#include "th04/player.h"

#include "pc98/zun/palette.h"

static uint8_t m_HeroBytes[3 * 960];
static uint8_t m_DeathBytes[1440];
static uint8_t m_SmallBytes[12 * 160];
static const BFNT_PATTERN_BANK m_Hero = {
    .width = 32,
    .height = 48,
    .count = 3,
    .bytes = m_HeroBytes,
};

static const BFNT_PATTERN_BANK m_Death = {
    .width = 48,
    .height = 48,
    .count = 1,
    .bytes = m_DeathBytes,
};

static const BFNT_PATTERN_BANK m_Small = {
    .width = 16,
    .height = 16,
    .count = 12,
    .bytes = m_SmallBytes,
};

static const PLAYER_ASSETS m_Assets = {
    .hero = &m_Hero,
    .death = &m_Death,
    .small_patterns = &m_Small,
};

static BACKGROUND m_Background;

const BACKGROUND *const g_Background = &m_Background;

static BOMB m_Bomb;

const BOMB *const g_Bomb = &m_Bomb;

static SHOT_POWER m_Power;

const SHOT_POWER *const g_ShotPower = &m_Power;

static SESSION *m_Session;
static SHOT_TAIL_VALUES m_Tail;
static char m_Events[256];
static size_t m_EventCount;
static unsigned m_Misses;
static unsigned m_PerformanceMisses;
static unsigned m_Limits;
static unsigned m_FireSounds;
static MATH16_VECTOR m_FirePosition;
static MATH16_VECTOR m_FireOptions;
static unsigned m_Masks;
static unsigned m_Patterns;
static unsigned m_Options;
static uint16_t m_Image;
static int16_t m_Left;
static int16_t m_Top;
static unsigned m_Invalidations;
static uint16_t m_Widths[8];

static void M_Event(const char event)
{
    CHECK(m_EventCount + 1 < sizeof(m_Events));
    m_Events[m_EventCount++] = event;
    m_Events[m_EventCount] = 0;
}

void ShotPool_LimitLaser(void)
{
    M_Event('K');
    m_Limits++;
}

bool ShotPool_UpdateFire(
    const bool pressed, const MATH16_VECTOR player, const MATH16_VECTOR options,
    const MATH16_VECTOR homing, SHOT_TAIL_VALUES *const tail)
{
    CHECK_EQ_INT(homing.y, -15984);
    m_FirePosition = player;
    m_FireOptions = options;
    if (pressed) {
        tail->mask_color++;
    }
    return pressed;
}

void ShotPool_ResetOverflow(void)
{
    M_Event('O');
    m_Power.overflow = 0;
}

void ShotPool_SetPower(const uint8_t power)
{
    M_Event('P');
    m_Power.power = power;
}

void ShotPool_RefreshLevel(void)
{
    M_Event('H');
}

void ItemPool_AddMiss(const MATH16_VECTOR player)
{
    CHECK_EQ_INT(m_Power.overflow, 0);
    CHECK_EQ_INT(m_Power.power, 100);
    m_Misses++;
    M_Event('M');
}

void ItemPool_LoseDream(void)
{
    M_Event('D');
}

void Performance_RecordMiss(void)
{
    CHECK_EQ_INT(m_Session->misses, 0);
    m_PerformanceMisses++;
    M_Event('R');
}

void Hud_DrawLives(const uint8_t lives)
{
    CHECK_EQ_INT(lives, m_Session->lives);
    M_Event('L');
}

void Hud_DrawBombs(const uint8_t bombs)
{
    CHECK_EQ_INT(bombs, m_Session->bombs);
    M_Event('B');
}

void Bomb_Start(void)
{
    CHECK(!m_Bomb.active);
    m_Bomb.active = true;
    M_Event('S');
}

void BulletPool_SetClearTime(const uint8_t frames)
{
    CHECK(frames == 32 || frames == 192);
    if (frames == 192) {
        CHECK_EQ_INT(g_Player->invincibility, 255);
    }
    M_Event('C');
}

void Audio_PlayEffect(const AUDIO_EFFECT id)
{
    CHECK(id == 1 || id == 2 || id == 13);
    if (id == 1) {
        m_FireSounds++;
    } else {
        M_Event(id == 2 ? '2' : '3');
    }
}

void ItemPool_SetPull(const bool active)
{
    CHECK(active);
    M_Event('I');
}

void Draw_PackedPatternMask(
    const BFNT_PATTERN_BANK *const bank, const uint16_t image,
    const int16_t left, const int16_t top, const uint8_t plane,
    const uint8_t color, const bool roll)
{
    CHECK(bank == &m_Hero && plane == 0 && color == 15 && roll);
    m_Masks++;
    m_Image = image;
    m_Left = left;
    m_Top = top;
}

void Draw_PackedPattern(
    const BFNT_PATTERN_BANK *const bank, const uint16_t image,
    const int16_t left, const int16_t top, const bool roll)
{
    CHECK((bank == &m_Hero || bank == &m_Death) && roll);
    m_Patterns++;
    m_Image = image;
    m_Left = left;
    m_Top = top;
}

void Draw_PackedTinyPattern(
    const BFNT_PATTERN_BANK *const bank, const uint16_t image,
    const int16_t left, const int16_t top, const uint8_t extent)
{
    CHECK(bank == &m_Small && image == 10 && extent == 16);
    CHECK(left == 192 || left == 240);
    CHECK_EQ_INT(top, 327);
    m_Options++;
}

void Background_Invalidate(
    const MATH16_VECTOR center, const uint16_t width, const uint16_t height)
{
    CHECK(m_Invalidations < 8);
    m_Widths[m_Invalidations++] = width;
    CHECK(height == 48 || height == 16);
}

static PLAYER_UPDATE M_Update(const uint16_t actions, const bool focus)
{
    return Player_Update(
        (INPUT_FRAME) { .actions = actions, .focus = focus },
        (MATH16_VECTOR) { 0, -15984 }, &m_Tail);
}

static void M_Begin(void)
{
    m_Session = TestSession_Edit();
    memset(m_Session, 0, sizeof(*m_Session));
    m_Session->character = CHARACTER_REIMU;
    m_Session->lives = m_Session->bombs = 3;
    m_Session->credit_bombs = 2;
    memset(&m_Tail, 0, sizeof(m_Tail));
    memset(&m_Power, 0, sizeof(m_Power));
    m_Power.power = 100;
    m_Power.overflow = 42;
    memset(&m_Bomb, 0, sizeof(m_Bomb));
    memset(&m_Background, 0, sizeof(m_Background));
    m_EventCount = 0;
    m_Events[0] = 0;
    m_Misses = m_PerformanceMisses = m_Limits = m_FireSounds = 0;
    m_Masks = m_Patterns = m_Options = m_Invalidations = 0;
    Video_Init(&g_HeapAllocator);
    Palette_Bind(Video_SetDac);
    Player_Begin(&m_Assets);
    Player_ResetStage();
}

static void M_End(void)
{
    Player_End();
    Player_End();
    Video_Shutdown();
}

static void M_ExpireInvincibility(void)
{
    for (unsigned frame = 0; frame < 64; frame++) {
        CHECK_EQ_INT(M_Update(0, false).result, PLAYER_RUNNING);
    }
    CHECK_EQ_INT(g_Player->invincibility, 0);
}

TEST(movement_retries_against_previous_input_and_focus_keeps_signed_steps)
{
    M_Begin();
    M_Update(GAME_KEY_RIGHT, false);
    CHECK_EQ_INT(g_Player->position.x, 196 * 16);
    CHECK_EQ_INT(g_Player->options.x, 192 * 16);
    M_Update(GAME_KEY_LEFT | GAME_KEY_RIGHT, false);
    CHECK_EQ_INT(g_Player->position.x, 192 * 16);
    M_Update(GAME_KEY_UP_RIGHT, true);
    CHECK_EQ_INT(g_Player->position.x, 192 * 16 + 24);
    CHECK_EQ_INT(g_Player->position.y, 320 * 16 - 24);
    for (unsigned frame = 0; frame < 100; frame++) {
        M_Update(GAME_KEY_RIGHT | GAME_KEY_UP, false);
    }
    CHECK_EQ_INT(g_Player->position.x, 376 * 16);
    CHECK_EQ_INT(g_Player->position.y, 320 * 16 - 24 - 100 * 48);
    for (unsigned frame = 0; frame < 10; frame++) {
        M_Update(GAME_KEY_UP, false);
    }
    CHECK_EQ_INT(g_Player->position.y, 8 * 16);
    M_End();
}

TEST(
    firing_uses_old_options_and_returns_the_shots_tail_before_the_next_consumer)
{
    M_Begin();
    M_Update(GAME_KEY_RIGHT | GAME_KEY_SHOT, false);
    CHECK_EQ_INT(m_FirePosition.x, 196 * 16);
    CHECK_EQ_INT(m_FireOptions.x, 0);
    CHECK_EQ_INT(m_Tail.mask_color, 1);
    CHECK_EQ_INT(m_FireSounds, 1);
    CHECK_EQ_INT(g_Player->options.x, 192 * 16);
    M_Update(0, false);
    CHECK_EQ_INT(m_FireOptions.x, 192 * 16);
    CHECK_EQ_INT(m_FireSounds, 1);
    M_End();
}

TEST(hit_uses_post_decrement_invincibility_and_deathbomb_keeps_startup_order)
{
    M_Begin();
    for (unsigned frame = 0; frame < 63; frame++) {
        M_Update(0, false);
    }
    Player_MarkHit();
    M_Update(GAME_KEY_BOMB, false);
    CHECK_EQ_INT(g_Player->miss_time, 0);
    CHECK_EQ_INT(g_Player->invincibility, 255);
    CHECK(!g_Player->hit && m_Bomb.active);
    CHECK_EQ_INT(m_Session->bombs, 2);
    CHECK_EQ_INT(m_Session->bombs_used, 1);
    CHECK_EQ_INT(m_Misses, 0);
    CHECK_EQ_STR(m_Events, "KBSC3I");
    M_End();
}

TEST(a_hit_on_expiring_protection_commits_a_miss_without_bombs)
{
    M_Begin();
    for (unsigned frame = 0; frame < 63; frame++) {
        M_Update(0, false);
    }
    CHECK_EQ_INT(g_Player->invincibility, 1);
    m_Session->bombs = 0;
    Player_MarkHit();
    M_Update(0, false);
    CHECK_EQ_INT(g_Player->miss_time, 39);
    CHECK_EQ_INT(g_Player->invincibility, 192);
    CHECK(!g_Player->hit);
    M_End();
}

TEST(miss_loss_is_delayed_and_stage_reset_clears_respawn_motion)
{
    M_Begin();
    M_ExpireInvincibility();
    Player_MarkHit();
    M_Update(0, false);
    CHECK_EQ_INT(g_Player->miss_time, 39);
    Player_Invalidate();
    CHECK_EQ_INT(m_Invalidations, 8);
    for (size_t i = 0; i < 8; i++) {
        CHECK_EQ_INT(m_Widths[i], 48);
    }
    m_EventCount = 0;
    m_Events[0] = 0;
    while (g_Player->miss_time > 32) {
        M_Update(0, false);
    }
    CHECK_EQ_STR(m_Events, "OMPDH2R");
    CHECK_EQ_INT(m_Power.power, 84);
    CHECK_EQ_INT(m_Session->misses, 1);
    CHECK_EQ_INT(m_Session->lives, 3);
    M_Update(GAME_KEY_BOMB, false);
    CHECK(!m_Bomb.active);
    CHECK_EQ_INT(m_Session->bombs, 3);
    while (g_Player->miss_time != 0) {
        CHECK_EQ_INT(M_Update(0, false).result, PLAYER_RUNNING);
    }
    CHECK_EQ_INT(m_Session->lives, 2);
    CHECK_EQ_INT(m_Session->bombs, 2);
    CHECK_EQ_INT(g_Player->position.y, 368 * 16);
    CHECK_EQ_INT(g_Player->options.y, 320 * 16);
    CHECK_EQ_INT(g_Palette->tone, 100);
    Player_ResetStage();
    M_Update(GAME_KEY_UP, false);
    CHECK_EQ_INT(g_Player->position.y, 316 * 16);
    M_End();
}

TEST(last_life_yields_only_after_the_completed_player_update)
{
    M_Begin();
    m_Session->lives = 1;
    M_ExpireInvincibility();
    Player_MarkHit();
    M_Update(0, false);
    while (g_Player->miss_time > 1) {
        CHECK_EQ_INT(M_Update(0, false).result, PLAYER_RUNNING);
    }
    const PLAYER_UPDATE last = M_Update(0, false);
    CHECK_EQ_INT(last.result, PLAYER_GAME_OVER);
    CHECK(!last.palette_changed);
    CHECK_EQ_INT(g_Player->miss_time, 0);
    CHECK_EQ_INT(g_Player->position.y, 368 * 16);
    CHECK_EQ_INT(m_Session->lives, 1);
    CHECK_EQ_INT(m_Session->bombs, 3);
    CHECK_EQ_INT(m_Session->misses, 1);
    M_End();
}

TEST(hero_flash_options_and_invalidation_use_their_source_positions)
{
    M_Begin();
    m_Power.level = 2;
    M_Update(GAME_KEY_LEFT, false);
    m_Background.scroll_line = 399;
    Player_Draw(0, true);
    CHECK_EQ_INT(m_Masks, 1);
    CHECK_EQ_INT(m_Image, 1);
    CHECK_EQ_INT(m_Left, 204);
    CHECK_EQ_INT(m_Top, 311);
    CHECK_EQ_INT(m_Options, 2);
    Player_Draw(1, true);
    CHECK_EQ_INT(m_Patterns, 1);
    Player_Invalidate();
    CHECK_EQ_INT(m_Invalidations, 2);
    CHECK_EQ_INT(m_Widths[0], 32);
    CHECK_EQ_INT(m_Widths[1], 64);
    M_End();
}
