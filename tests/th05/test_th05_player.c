#include "tests/test.h"
#include "tests/th05/th05_session.h"
#include "th05/audio.h"
#include "th05/background.h"
#include "th05/bomb.h"
#include "th05/bullet_pool.h"
#include "th05/display/draw.h"
#include "th05/display/video.h"
#include "th05/hud.h"
#include "th05/item_pool.h"
#include "th05/performance.h"
#include "th05/player.h"
#include "th05/shot_pool.h"

#include "pc98/zun/palette.h"

#include <stdlib.h>
#include <string.h>

static uint8_t m_HeroBytes[3 * 960];
static uint8_t m_DeathBytes[1440];
static uint8_t m_SmallBytes[16 * 160];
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
    .count = 16,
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

static ITEM_POOL m_Items;

const ITEM_POOL *const g_ItemPool = &m_Items;

static SESSION *m_Session;
static char m_Events[256];
static size_t m_EventCount;
static unsigned m_FireSounds;
static unsigned m_Fires;
static MATH16_VECTOR m_FirePosition;
static unsigned m_DreamDraws;
static unsigned m_Masks;
static unsigned m_Patterns;
static unsigned m_Options;
static uint16_t m_Image;
static int16_t m_Left;
static int16_t m_Top;
static unsigned m_Invalidations;
static MATH16_VECTOR m_Centers[8];
static uint16_t m_Widths[8];

static void M_Event(const char event)
{
    CHECK(m_EventCount + 1 < sizeof(m_Events));
    m_Events[m_EventCount++] = event;
    m_Events[m_EventCount] = 0;
}

static void M_ClearEvents(void)
{
    m_EventCount = 0;
    m_Events[0] = 0;
}

bool ShotPool_UpdateFire(const bool pressed, const MATH16_VECTOR player)
{
    m_Fires++;
    m_FirePosition = player;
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
    CHECK_EQ_INT(player.x, g_Player->position.x);
    M_Event('M');
}

void ItemPool_SetDream(const uint8_t dream)
{
    m_Items.dream = dream;
    m_DreamDraws++;
}

void Performance_RecordMiss(void)
{
    CHECK_EQ_INT(m_Session->misses, 0);
    M_Event('R');
}

void Performance_Lower(const int8_t amount)
{
    CHECK_EQ_INT(amount, 1);
    M_Event('-');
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

uint8_t Bomb_Start(void)
{
    CHECK(!m_Bomb.active);
    m_Bomb.active = true;
    M_Event('S');
    return 160;
}

void BulletPool_SetClearTime(const uint8_t frames)
{
    CHECK_EQ_INT(frames, 32);
    M_Event('C');
}

void Audio_PlayEffect(const AUDIO_EFFECT id)
{
    CHECK(id == AUDIO_EFFECT_SHOT || id == AUDIO_EFFECT_MISS);
    if (id == AUDIO_EFFECT_SHOT) {
        m_FireSounds++;
    } else {
        M_Event('2');
    }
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
    CHECK(bank == &m_Small && image == 6 && extent == 16);
    CHECK(left == 192 || left == 240);
    CHECK_EQ_INT(top, 327);
    m_Options++;
}

uint8_t Draw_PackedTinyColor(
    const BFNT_PATTERN_BANK *const bank, const uint16_t image,
    const uint8_t extent, const uint8_t color)
{
    CHECK(bank == &m_Small && image == 6 && extent == 16);
    return color == 15 ? 7 : 5;
}

void Background_Invalidate(
    const MATH16_VECTOR center, const uint16_t width, const uint16_t height)
{
    CHECK(m_Invalidations < 8);
    m_Centers[m_Invalidations] = center;
    m_Widths[m_Invalidations++] = width;
    CHECK(height == 48 || height == 16);
}

static PLAYER_UPDATE M_UpdateAt(
    const uint16_t actions, const uint16_t frame, const uint8_t boss_phase)
{
    const INPUT_FRAME input = { .actions = actions };
    return Player_Update(input, frame, boss_phase);
}

static PLAYER_UPDATE M_Update(const uint16_t actions, const bool focus)
{
    const INPUT_FRAME input = { .actions = actions, .focus = focus };
    return Player_Update(input, 1, 0);
}

static void M_Begin(const CHARACTER character)
{
    m_Session = TestSession_Edit();
    memset(m_Session, 0, sizeof(*m_Session));
    m_Session->character = character;
    m_Session->lives = m_Session->bombs = 3;
    m_Session->credit_bombs = 2;
    memset(&m_Power, 0, sizeof(m_Power));
    m_Power.power = 100;
    m_Power.overflow = 42;
    memset(&m_Items, 0, sizeof(m_Items));
    m_Items.dream = 40;
    memset(&m_Bomb, 0, sizeof(m_Bomb));
    memset(&m_Background, 0, sizeof(m_Background));
    M_ClearEvents();
    m_FireSounds = m_Fires = m_DreamDraws = 0;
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

TEST(movement_retries_against_previous_input_and_clamps_to_the_field)
{
    M_Begin(CHARACTER_REIMU);
    M_Update(GAME_KEY_RIGHT, false);
    CHECK_EQ_INT(g_Player->position.x, 192 * 16 + 56);
    CHECK_EQ_INT(g_Player->options.x, 192 * 16);
    M_Update(GAME_KEY_LEFT | GAME_KEY_RIGHT, false);
    CHECK_EQ_INT(g_Player->position.x, 192 * 16);
    M_Update(GAME_KEY_UP_RIGHT, true);
    CHECK_EQ_INT(g_Player->position.x, 192 * 16 + 20);
    CHECK_EQ_INT(g_Player->position.y, 320 * 16 - 20);
    for (unsigned frame = 0; frame < 100; frame++) {
        M_Update(GAME_KEY_RIGHT | GAME_KEY_UP, false);
    }
    CHECK_EQ_INT(g_Player->position.x, 376 * 16);
    CHECK_EQ_INT(g_Player->position.y, 320 * 16 - 20 - 100 * 40);
    for (unsigned frame = 0; frame < 20; frame++) {
        M_Update(GAME_KEY_UP, false);
    }
    CHECK_EQ_INT(g_Player->position.y, 8 * 16);
    M_End();
}

TEST(each_character_moves_at_its_own_speed_and_focus_halves_it)
{
    static const int16_t aligned[CHARACTER_COUNT] = { 56, 64, 72, 56 };
    static const int16_t diagonal[CHARACTER_COUNT] = { 40, 48, 52, 40 };
    for (int character = 0; character < CHARACTER_COUNT; character++) {
        M_Begin((CHARACTER)character);
        M_Update(GAME_KEY_LEFT, false);
        CHECK_EQ_INT(g_Player->position.x, 192 * 16 - aligned[character]);
        M_Update(GAME_KEY_DOWN_LEFT, false);
        CHECK_EQ_INT(g_Player->position.y, 320 * 16 + diagonal[character]);
        M_Update(GAME_KEY_UP | GAME_KEY_LEFT, true);
        CHECK_EQ_INT(g_Player->position.y, 320 * 16 + diagonal[character] / 2);
        M_End();
    }
}

TEST(firing_takes_the_moved_position_and_plays_the_reported_sound)
{
    M_Begin(CHARACTER_MARISA);
    M_Update(GAME_KEY_RIGHT | GAME_KEY_SHOT, false);
    CHECK_EQ_INT(m_Fires, 1);
    CHECK_EQ_INT(m_FirePosition.x, 192 * 16 + 64);
    CHECK_EQ_INT(m_FireSounds, 1);
    M_Update(0, false);
    CHECK_EQ_INT(m_Fires, 2);
    CHECK_EQ_INT(m_FireSounds, 1);
    M_End();
}

TEST(a_hit_on_the_last_invincible_frame_is_dropped)
{
    M_Begin(CHARACTER_REIMU);
    for (unsigned frame = 0; frame < 63; frame++) {
        M_Update(0, false);
    }
    CHECK_EQ_INT(g_Player->invincibility, 1);
    Player_MarkHit();
    M_Update(0, false);
    CHECK_EQ_INT(g_Player->invincibility, 0);
    CHECK_EQ_INT(g_Player->miss_time, 0);
    CHECK(!g_Player->hit);
    Player_MarkHit();
    M_Update(0, false);
    CHECK_EQ_INT(g_Player->miss_time, 39);
    CHECK_EQ_INT(g_Player->invincibility, 192);
    M_End();
}

TEST(deathbomb_cancels_the_miss_and_takes_the_bombs_invincibility)
{
    M_Begin(CHARACTER_MIMA);
    M_ExpireInvincibility();
    Player_MarkHit();
    M_Update(0, false);
    M_ClearEvents();
    for (unsigned frame = 0; frame < 6; frame++) {
        M_Update(0, false);
    }
    CHECK_EQ_INT(g_Player->miss_time, 33);
    Player_SetBombDisabled(true);
    M_Update(GAME_KEY_BOMB, false);
    CHECK(!m_Bomb.active);
    Player_SetBombDisabled(false);
    CHECK_EQ_INT(g_Player->miss_time, 32);
    M_ClearEvents();
    M_Update(GAME_KEY_BOMB, false);
    CHECK(!m_Bomb.active);
    M_End();

    M_Begin(CHARACTER_MIMA);
    M_ExpireInvincibility();
    Player_MarkHit();
    M_Update(0, false);
    M_ClearEvents();
    M_Update(GAME_KEY_BOMB, false);
    CHECK_EQ_INT(g_Player->miss_time, 0);
    CHECK_EQ_INT(g_Player->invincibility, 160);
    CHECK(!g_Player->hit && m_Bomb.active);
    CHECK_EQ_INT(m_Session->bombs, 2);
    CHECK_EQ_INT(m_Session->bombs_used, 1);
    CHECK_EQ_STR(m_Events, "BS-");
    M_Update(GAME_KEY_UP, false);
    CHECK_EQ_INT(g_Player->position.y, 320 * 16 - 72);
    M_End();
}

TEST(miss_takes_power_and_decays_dream_until_the_respawn)
{
    M_Begin(CHARACTER_REIMU);
    M_ExpireInvincibility();
    Player_MarkHit();
    M_Update(0, false);
    M_ClearEvents();
    while (g_Player->miss_time > 33) {
        M_Update(0, false);
    }
    CHECK_EQ_INT(m_DreamDraws, 0);
    M_UpdateAt(0, 2, 1);
    CHECK_EQ_STR(m_Events, "OMPH2R");
    CHECK_EQ_INT(m_Power.power, 84);
    CHECK_EQ_INT(m_Session->misses, 1);
    CHECK_EQ_INT(m_Items.dream, 40);
    CHECK_EQ_INT(m_DreamDraws, 1);
    M_UpdateAt(0, 3, 1);
    CHECK_EQ_INT(m_Items.dream, 38);
    M_UpdateAt(0, 4, 0);
    CHECK_EQ_INT(m_Items.dream, 36);
    m_Items.dream = 2;
    M_UpdateAt(0, 5, 1);
    CHECK_EQ_INT(m_Items.dream, 1);
    M_ClearEvents();
    while (g_Player->miss_time != 0) {
        CHECK_EQ_INT(M_Update(0, false).result, PLAYER_RUNNING);
    }
    CHECK_EQ_INT(m_DreamDraws, 33);
    CHECK_EQ_STR(m_Events, "LBC");
    CHECK_EQ_INT(m_Session->lives, 2);
    CHECK_EQ_INT(m_Session->bombs, 2);
    CHECK_EQ_INT(g_Player->position.y, 368 * 16);
    CHECK_EQ_INT(g_Palette->tone, 100);
    M_Update(GAME_KEY_LEFT, false);
    CHECK_EQ_INT(g_Player->position.y, 368 * 16 - 32);
    CHECK_EQ_INT(g_Player->position.x, 192 * 16);
    Player_ResetStage();
    M_Update(GAME_KEY_UP, false);
    CHECK_EQ_INT(g_Player->position.y, 320 * 16 - 56);
    M_End();
}

TEST(last_life_returns_game_over_after_the_completed_update)
{
    M_Begin(CHARACTER_YUUKA);
    m_Session->lives = 1;
    M_ExpireInvincibility();
    Player_MarkHit();
    M_Update(0, false);
    while (g_Player->miss_time > 1) {
        const PLAYER_UPDATE update = M_Update(0, false);
        CHECK_EQ_INT(update.result, PLAYER_RUNNING);
        CHECK(!update.palette_changed);
    }
    const PLAYER_UPDATE last = M_Update(0, false);
    CHECK_EQ_INT(last.result, PLAYER_GAME_OVER);
    CHECK_EQ_INT(g_Player->miss_time, 0);
    CHECK_EQ_INT(g_Player->position.y, 368 * 16);
    CHECK_EQ_INT(m_Session->lives, 1);
    CHECK_EQ_INT(m_Session->bombs, 3);
    M_End();
}

TEST(first_deathbomb_window_invalidates_only_the_inner_boxes)
{
    M_Begin(CHARACTER_REIMU);
    M_ExpireInvincibility();
    Player_MarkHit();
    M_Update(0, false);
    Player_Invalidate();
    CHECK_EQ_INT(m_Invalidations, 4);
    for (size_t i = 0; i < 4; i++) {
        CHECK_EQ_INT(m_Widths[i], 48);
        CHECK(abs(m_Centers[i].x - 192 * 16) <= 112);
        CHECK(abs(m_Centers[i].y - 320 * 16) <= 112);
    }
    M_End();
}

TEST(explosion_draws_eight_sprites_around_the_player)
{
    M_Begin(CHARACTER_REIMU);
    M_ExpireInvincibility();
    Player_MarkHit();
    while (g_Player->miss_time != 31) {
        M_Update(0, false);
    }
    CHECK_EQ_INT(Player_Draw(0, false), -1);
    CHECK_EQ_INT(m_Patterns, 8);
    CHECK_EQ_INT(m_Image, 0);
    m_Invalidations = 0;
    Player_Invalidate();
    CHECK_EQ_INT(m_Invalidations, 8);
    M_End();
}

TEST(hero_flash_options_and_invalidation_use_their_source_positions)
{
    M_Begin(CHARACTER_REIMU);
    m_Power.level = 2;
    M_Update(GAME_KEY_LEFT, false);
    m_Background.scroll_line = 399;
    CHECK_EQ_INT(Player_Draw(0, true), 7);
    CHECK_EQ_INT(m_Masks, 1);
    CHECK_EQ_INT(m_Image, 1);
    CHECK_EQ_INT(m_Left, 204);
    CHECK_EQ_INT(m_Top, 311);
    CHECK_EQ_INT(m_Options, 2);
    CHECK_EQ_INT(Player_Draw(1, true), 5);
    CHECK_EQ_INT(m_Patterns, 1);
    Player_Invalidate();
    CHECK_EQ_INT(m_Invalidations, 2);
    CHECK_EQ_INT(m_Widths[0], 32);
    CHECK_EQ_INT(m_Widths[1], 64);
    M_End();
}
