#include "tests/test.h"
#include "tests/test_allocator.h"
#include "th04/audio.h"
#include "th04/background.h"
#include "th04/bosses/boss.h"
#include "th04/bullets.h"
#include "th04/display/draw.h"
#include "th04/display/video.h"
#include "th04/effects.h"
#include "th04/hud.h"
#include "th04/items.h"
#include "th04/lasers.h"
#include "th04/midboss.h"
#include "th04/player.h"
#include "th04/point_numbers.h"
#include "th04/score.h"
#include "th04/shots.h"
#include "th04/sparks.h"
#include "th04/stage.h"

#include "pc98/zun/palette.h"
#include "pc98/zun/random.h"

static BULLETS m_Bullets;

const BULLETS *const g_Bullets = &m_Bullets;

static const BACKGROUND m_Background;

const BACKGROUND *const g_Background = &m_Background;

static const SHOT_POWER m_Power = { .power = 64 };

const SHOT_POWER *const g_ShotPower = &m_Power;

static uint8_t m_Byte;
static const PATTERN_BANK m_Bank = {
    .width = 32,
    .height = 32,
    .count = 256,
    .bytes = &m_Byte,
};

static const SPRITE_PIXEL m_Pixel;
static BOSS_ASSETS m_Assets;
static BOSS_INPUT m_Input;
static PATTERN_IMAGE m_Patterns[256];
static MATH16_VECTOR m_Homing;
static bool m_PlayerHit;
static uint8_t m_Slowdown;
static uint16_t m_Damage;
static uint16_t m_OrdinaryDamage;
static size_t m_RedDraws;
static uint8_t m_YuukaBackgroundPhase;
static int16_t m_YuukaBackgroundFrame;
static int16_t m_Hp;
static int16_t m_MaxHp;
static size_t m_Hits;
static size_t m_Sounds[16];
static size_t m_Fires;
static size_t m_Points;
static size_t m_Items;
static uint32_t m_Score;
static uint8_t m_MaskColor;
static uint8_t m_Invincibility;
static bool m_BombDisabled;
static bool m_White;
static size_t m_Draws;
static size_t m_Lines;
static size_t m_LargeDraws;
static size_t m_Invalidations;
static uint8_t m_MaskCel;
static int16_t m_BackdropTop;
static const SPRITE_BANK *m_Backdrop;
static size_t m_BackdropFills;
static int16_t m_FillTop[2];
static int16_t m_FillBottom[2];
static size_t m_Fills;
static size_t m_GatherWrites;
static size_t m_Trails;
static size_t m_FullBackgrounds;
static uint8_t m_IntroBytes[32 + 48 + 128];
static uint8_t m_BackdropBytes[16 + 384 * 192 / 2];
static uint8_t m_MaskBytes[2051];
static size_t m_IntroSize;
static size_t m_BackdropSize;
static size_t m_MaskSize;
static STAGE m_LoadStage;
static bool m_AlternateShort;
static bool m_AlternateMaskShort;
static size_t m_StageStops;
static size_t m_MidbossClears;
static size_t m_LaserUpdates;
static size_t m_LaserDraws;
static LASER_TEMPLATE m_LaserTemplate;
static bool m_LaserHit;
static uint16_t m_ZoomImage;
static const PATTERN_BANK *m_ZoomBank;
static size_t m_WaveDraws;
static int16_t m_WaveLength;
static int8_t m_WaveAmplitude;
static MATH16_VECTOR m_HitRadius;

RESULT Draw_PackedWave(
    const PATTERN_BANK *bank, uint16_t image, int16_t left, int16_t top,
    const int16_t length, const int8_t amplitude, uint16_t phase)
{
    m_WaveDraws++;
    m_WaveLength = length;
    m_WaveAmplitude = amplitude;
    return OK;
}

void Stage_Stop(void)
{
    m_StageStops++;
}

void Midboss_ClearStartFrame(void)
{
    m_MidbossClears++;
}

void Lasers_SetTemplate(const LASER_TEMPLATE *const value)
{
    m_LaserTemplate = *value;
}

void Lasers_Add(void)
{
    Audio_PlayEffect(AUDIO_EFFECT_LASER);
}

bool Lasers_Update(MATH16_VECTOR player)
{
    m_LaserUpdates++;
    return m_LaserHit;
}

void Lasers_Draw(void)
{
    m_LaserDraws++;
}

void Draw_CircleFill(MATH16_VECTOR center, uint16_t radius, uint8_t color)
{
}

void Draw_StageBoxFill(
    int16_t left, int16_t top, int16_t right, int16_t bottom, uint8_t color)
{
    m_FillTop[m_Fills % 2] = top;
    m_FillBottom[m_Fills++ % 2] = bottom;
}

void Draw_PackedZoomPattern(
    const PATTERN_BANK *const bank, const uint16_t image, int16_t left,
    int16_t top, const uint16_t zoom)
{
    CHECK_EQ_INT(zoom, 3);
    m_ZoomBank = bank;
    m_ZoomImage = image;
}

void Audio_PlayEffect(const AUDIO_EFFECT id)
{
    CHECK(id >= 0 && id < 16);
    m_Sounds[id]++;
}

RESULT Background_DrawYuuka6(
    const uint8_t phase, const int16_t frame, const TRANSITION_MASKS *masks,
    const PATTERN_IMAGE patterns[256], bool *const palette_changed)
{
    m_YuukaBackgroundPhase = phase;
    m_YuukaBackgroundFrame = frame;
    *palette_changed = true;
    return OK;
}

void Background_SetMaskColor(const uint8_t color)
{
    m_MaskColor = color;
}

void Background_Invalidate(
    MATH16_VECTOR center, uint16_t width, uint16_t height)
{
    m_Invalidations++;
}

void Background_InvalidateMask(const TRANSITION_MASKS *masks, const uint8_t cel)
{
    m_MaskCel = cel;
}

void Background_DrawInvalidated(void)
{
}

void Background_DrawAll(void)
{
    m_FullBackgrounds++;
}

void Background_DrawMask(const TRANSITION_MASKS *masks, const uint8_t cel)
{
    m_MaskCel = cel;
}

void Background_InvalidateAll(void)
{
}

void Bullets_SetTemplate(const BULLET_TEMPLATE *const value)
{
    m_Bullets.template = *value;
}

void Bullets_SetGatherTemplate(const GATHER_TEMPLATE *const value)
{
    m_GatherWrites++;
    m_Bullets.gather_template = *value;
}

void Bullets_TuneTemplate(void)
{
    m_Bullets.template.velocity.x = 123;
}

RESULT Bullets_Add(
    MATH16_VECTOR player, bool special, bool fixed_speed, bool *player_hit)
{
    m_Fires++;
    m_Bullets.template.velocity.x++;
    return OK;
}

void Bullets_AddGather(void)
{
    m_GatherWrites++;
}

void Bullets_AddGatherOnly(void)
{
}

void Bullets_AddGatherStack(uint16_t frame, uint8_t color0, uint8_t color2)
{
}

void Bullets_SetSpecialControl(const uint8_t value)
{
    m_Bullets.special_control = value;
}

void Bullets_SetSpecialAngle(const uint8_t value)
{
    m_Bullets.special_angle = value;
}

void Bullets_SetZap(const uint8_t value)
{
    m_Bullets.zap = value;
}

void Bullets_SetClearTime(const uint8_t frames)
{
    m_Bullets.clear_time = frames;
}

void Bullets_Clear(void)
{
}

uint16_t Shots_Hit(
    MATH16_VECTOR center, MATH16_VECTOR radius, const bool against_boss,
    bool bombing, uint16_t frame)
{
    m_Hits++;
    m_HitRadius = radius;
    const uint16_t bomb_damage = bombing && (frame & 3) == 0 ? 5 : 0;
    return against_boss ? m_Damage : m_OrdinaryDamage + bomb_damage;
}

void Hud_UpdateHp(const int16_t current, const int16_t maximum)
{
    m_Hp = current;
    m_MaxHp = maximum;
}

void Player_SetInvincibility(const uint8_t frames)
{
    m_Invincibility = frames;
}

void Player_SetBombDisabled(const bool disabled)
{
    m_BombDisabled = disabled;
}

void Score_Add(const uint32_t points)
{
    m_Score += points;
}

void PointNumbers_Add(
    MATH16_VECTOR center, uint16_t points, bool yellow, bool times_two)
{
    m_Points++;
}

void Items_Add(MATH16_VECTOR center, ITEM_KIND kind)
{
    m_Items++;
}

void Effects_SetShakeOffset(MATH16_VECTOR offset)
{
}

void Effects_AddCircle(MATH16_VECTOR center, bool growing)
{
}

void Effects_SetCircleColor(uint8_t color)
{
}

void Sparks_AddCircle(MATH16_VECTOR center, int16_t radius, uint16_t count)
{
}

void Sparks_AddRandom(MATH16_VECTOR center, int16_t radius, uint16_t count)
{
}

void Draw_PackedPattern(
    const PATTERN_BANK *bank, uint16_t image, int16_t left, int16_t top,
    bool roll)
{
    m_White = false;
    m_Draws++;
}

void Draw_PackedPatternMask(
    const PATTERN_BANK *bank, uint16_t image, int16_t left, int16_t top,
    uint8_t plane, uint8_t color, bool roll)
{
    m_White = true;
    m_Draws++;
}

void Draw_OrPackedPatternMask(
    const PATTERN_BANK *bank, uint16_t image, int16_t left, int16_t top,
    const uint8_t source_plane, const uint8_t destination_mask, const bool roll)
{
    CHECK_EQ_INT(source_plane, 0);
    CHECK(destination_mask == 9 || destination_mask == 2);
    if (destination_mask == 2) {
        m_RedDraws++;
    }
    CHECK(!roll);
    m_Trails++;
    m_Draws++;
}

void Draw_PackedLargePattern(
    const PATTERN_BANK *bank, uint16_t image, int16_t left, int16_t top)
{
    m_LargeDraws++;
}

void Draw_PackedTinyPattern(
    const PATTERN_BANK *bank, uint16_t image, int16_t left, int16_t top,
    uint8_t extent)
{
}

void Draw_DissolveMask(
    const uint8_t bytes[128], int16_t left, int16_t top, uint8_t color)
{
}

void Draw_Circle(
    const CLIP *clip, MATH16_VECTOR center, uint16_t radius, uint8_t color)
{
}

void Draw_Line(
    const CLIP *clip, MATH16_VECTOR from, MATH16_VECTOR to, uint8_t color)
{
    m_Lines++;
}

void Draw_OpaqueSprite(
    const SPRITE_BANK *const bank, uint16_t image, int16_t left,
    const int16_t top)
{
    m_Backdrop = bank;
    m_BackdropTop = top;
    m_BackdropFills = m_Fills;
}

void Draw_BoxFill(
    const CLIP *clip, int16_t left, const int16_t top, int16_t right,
    const int16_t bottom, uint8_t color)
{
    m_FillTop[m_Fills % 2] = top;
    m_FillBottom[m_Fills++ % 2] = bottom;
}

static void M_Begin(const STAGE stage, const uint8_t rank)
{
    memset(&m_Bullets, 0, sizeof(m_Bullets));
    memset(m_Sounds, 0, sizeof(m_Sounds));
    memset(&m_Input, 0, sizeof(m_Input));
    memset(&m_Assets, 0, sizeof(m_Assets));
    m_Assets.stage = stage;
    m_Assets.backdrop.pixels = &m_Pixel;
    m_Assets.alternate_backdrop.pixels = &m_Pixel;
    m_Input.player = (MATH16_VECTOR) { 3072, 5120 };
    m_Input.rank = rank;
    m_Homing.x = -15984;
    m_Homing.y = -15984;
    m_PlayerHit = false;
    m_Slowdown = 1;
    m_Damage = 0;
    m_OrdinaryDamage = 0;
    m_RedDraws = 0;
    m_Hits = 0;
    m_Fires = 0;
    m_Points = 0;
    m_Items = 0;
    m_Score = 0;
    m_MaskColor = 7;
    m_Invincibility = 0;
    m_BombDisabled = false;
    m_Draws = 0;
    m_Lines = 0;
    m_LargeDraws = 0;
    m_Invalidations = 0;
    m_Fills = 0;
    m_GatherWrites = 0;
    m_Trails = 0;
    m_FullBackgrounds = 0;
    m_StageStops = 0;
    m_MidbossClears = 0;
    m_LaserUpdates = 0;
    m_LaserDraws = 0;
    m_LaserHit = false;
    m_ZoomBank = nullptr;
    for (size_t i = 0; i < 256; i++) {
        m_Patterns[i] = (PATTERN_IMAGE) { &m_Bank, i };
    }
    Random_Init(RANDOM_RING_END_CURSOR);
    Random_Reset();
    Random_Fill(RANDOM_FILL_BACKWARD);
    Random_Rewind();
    Palette_Init(Video_SetDac);
    Transition_Begin();
    Boss_Begin();
    Boss_ResetPool();
    Boss_Reset();
    Boss_StartStage(&m_Assets, rank, CHARACTER_REIMU);
}

static BOSS_UPDATE M_Tick(void)
{
    BOSS_UPDATE out;
    CHECK(Result_Ignore(
        Boss_Update(&m_Input, &m_Homing, &m_PlayerHit, &m_Slowdown, &out)));
    m_Input.frame++;
    return out;
}

static void M_End(void)
{
    Boss_End();
    Transition_End();
}

TEST(activation_entrance_and_byte_damage_preserve_late_flash)
{
    M_Begin(STAGE_ONE, 1);
    M_Tick();
    CHECK_EQ_INT(m_Hits, 0);
    CHECK_EQ_INT(Boss_Activate(), BOSS_BACKGROUND_ORANGE);
    for (size_t i = 0; i < 352; i++) {
        M_Tick();
    }
    CHECK_EQ_INT(m_Hp, 3050);
    CHECK_EQ_INT(m_MaxHp, 3050);
    CHECK_EQ_INT(g_Boss->bombing_background, BOSS_BACKGROUND_ORANGE);
    CHECK_EQ_INT(m_MaskColor, 0);
    BOSS_TILES tiles;
    CHECK(Result_Ignore(Boss_DrawBackground(
        BOSS_BACKGROUND_ORANGE, m_Patterns, &tiles, &(bool) { false })));
    CHECK_EQ_INT(tiles, BOSS_TILES_NONE);
    CHECK_EQ_INT(m_MaskCel, 0);
    for (size_t i = 0; i < 32; i++) {
        M_Tick();
    }
    const size_t hits = m_Sounds[4];
    m_Damage = 256;
    M_Tick();
    CHECK_EQ_INT(m_Hp, 3050);
    CHECK_EQ_INT(m_Sounds[4], hits + 1);
    m_Damage = 257;
    M_Tick();
    CHECK_EQ_INT(m_Hp, 3049);
    bool palette = false;
    CHECK(Result_Ignore(Boss_DrawForeground(m_Patterns, 0, &palette)));
    CHECK(m_White);
    CHECK(Result_Ignore(Boss_DrawForeground(m_Patterns, 0, &palette)));
    CHECK(m_White);
    m_Damage = 0;
    m_OrdinaryDamage = 0;
    m_RedDraws = 0;
    M_Tick();
    CHECK(Result_Ignore(Boss_DrawForeground(m_Patterns, 0, &palette)));
    CHECK(!m_White);
    M_End();
}

TEST(all_early_ranks_reach_departure_and_resume_same_call)
{
    for (STAGE stage = STAGE_ONE; stage <= STAGE_THREE; stage++) {
        for (uint8_t rank = 0; rank < 4; rank++) {
            M_Begin(stage, rank);
            Boss_Activate();
            BOSS_UPDATE out = {};
            size_t frames = 0;
            while (frames++ < 60000
                   && out.departure.event != TRANSITION_DIALOGUE) {
                out = M_Tick();
                bool palette = false;
                CHECK(Result_Ignore(
                    Boss_DrawForeground(m_Patterns, m_Input.frame, &palette)));
            }
            CHECK_EQ_INT(out.departure.event, TRANSITION_DIALOGUE);
            CHECK(!out.defeated);
            if (out.departure.event != TRANSITION_DIALOGUE) {
                M_End();
                continue;
            }
            CHECK(out.departure.set_tone && out.departure.add_graze);
            CHECK(m_BombDisabled);
            CHECK_EQ_INT(m_Invincibility, 255);
            CHECK(m_Fires != 0 && m_LargeDraws != 0);
            CHECK_EQ_INT(g_Transition->departure_frame, 0);
            const size_t hits = m_Hits;
            const size_t gathers = m_GatherWrites;
            out = M_Tick();
            CHECK_EQ_INT(out.departure.event, TRANSITION_CONTINUE);
            CHECK(!out.departure.add_graze && !out.departure.set_tone);
            CHECK_EQ_INT(m_Hits, hits);
            CHECK_EQ_INT(m_GatherWrites, gathers);
            Boss_ResumeDeparture();
            out = M_Tick();
            CHECK_EQ_INT(out.departure.event, TRANSITION_BONUS);
            CHECK(out.defeated == (stage == STAGE_THREE));
            CHECK_EQ_INT(m_Hits, hits);
            CHECK_EQ_INT(m_GatherWrites, gathers);
            CHECK_EQ_INT(g_Transition->departure_frame, 1);
            CHECK_EQ_INT(m_Homing.x, -15984);
            while (g_Transition->departure_frame < 416) {
                M_Tick();
            }
            out = M_Tick();
            CHECK_EQ_INT(out.departure.event, TRANSITION_FADE);
            CHECK(!out.defeated);
            while (g_Transition->departure_frame < 488) {
                M_Tick();
            }
            out = M_Tick();
            CHECK_EQ_INT(out.departure.event, TRANSITION_NEXT_STAGE);
            CHECK_EQ_INT(g_Transition->departure_frame, 488);
            Boss_ResumeDeparture();
            M_Tick();
            CHECK_EQ_INT(g_Transition->departure_frame, 489);
            M_End();
        }
    }
}

TEST(copied_background_uses_current_backdrop_and_fill_dispatch)
{
    M_Begin(STAGE_ONE, 1);
    Boss_Activate();
    Boss_SetBombingBackground(BOSS_BACKGROUND_ORANGE);
    Boss_Reset();
    CHECK_EQ_INT(g_Boss->bombing_background, BOSS_BACKGROUND_ORANGE);
    BOSS_ASSETS next = m_Assets;
    next.stage = STAGE_TWO;
    Boss_StartStage(&next, 1, CHARACTER_REIMU);
    CHECK_EQ_INT(Boss_Activate(), BOSS_BACKGROUND_KURUMI);
    CHECK_EQ_INT(g_Boss->bombing_background, BOSS_BACKGROUND_ORANGE);
    for (size_t i = 0; i < 321; i++) {
        M_Tick();
    }
    BOSS_TILES tiles;
    CHECK(Result_Ignore(Boss_DrawBackground(
        BOSS_BACKGROUND_ORANGE, m_Patterns, &tiles, &(bool) { false })));
    CHECK_EQ_INT(tiles, BOSS_TILES_NONE);
    CHECK(m_Backdrop == &next.backdrop);
    CHECK_EQ_INT(m_BackdropTop, 136);
    CHECK_EQ_INT(m_FillTop[0], 208);
    CHECK_EQ_INT(m_FillBottom[0], 399);
    CHECK_EQ_INT(m_FillTop[1], 16);
    CHECK_EQ_INT(m_FillBottom[1], 95);
    M_End();
}

TEST(opponent_selection_keeps_mask_color_and_uses_character_backdrop)
{
    for (CHARACTER player = CHARACTER_REIMU; player < CHARACTER_COUNT;
         player++) {
        M_Begin(STAGE_FOUR, 1);
        Boss_Reset();
        Boss_StartStage(&m_Assets, 1, player);
        CHECK_EQ_INT(Boss_Activate(), BOSS_BACKGROUND_OPPONENT);
        for (size_t frame = 0; frame < 97; frame++) {
            M_Tick();
        }
        CHECK_EQ_INT(m_MaskColor, 15);
        BOSS_TILES tiles;
        CHECK(Result_Ignore(Boss_DrawBackground(
            BOSS_BACKGROUND_OPPONENT, m_Patterns, &tiles, &(bool) { false })));
        CHECK_EQ_INT(tiles, BOSS_TILES_NONE);
        CHECK_EQ_INT(m_FullBackgrounds, 1);
        CHECK_EQ_INT(m_MaskCel, 0);
        for (size_t frame = 0; frame < 32; frame++) {
            M_Tick();
        }
        Background_SetMaskColor(6);
        CHECK(Result_Ignore(Boss_DrawBackground(
            BOSS_BACKGROUND_OPPONENT, m_Patterns, &tiles, &(bool) { false })));
        CHECK_EQ_INT(m_MaskCel, 8);
        CHECK_EQ_INT(m_MaskColor, 6);
        CHECK_EQ_INT(m_Fills, 4);
        CHECK_EQ_INT(m_BackdropTop, 72);
        const SPRITE_BANK *const backdrop = player == CHARACTER_REIMU
            ? &m_Assets.alternate_backdrop
            : &m_Assets.backdrop;
        CHECK(m_Backdrop == backdrop);
        CHECK_EQ_INT(m_Invalidations, 0);
        M_End();
    }
}

TEST(both_opponents_reach_defeat_with_real_shared_departure)
{
    for (CHARACTER player = CHARACTER_REIMU; player < CHARACTER_COUNT;
         player++) {
        for (uint8_t rank = 0; rank < 4; rank++) {
            M_Begin(STAGE_FOUR, rank);
            Boss_Reset();
            Boss_StartStage(&m_Assets, rank, player);
            Boss_Activate();
            m_Damage = 255;
            BOSS_UPDATE out = {};
            size_t frames = 0;
            while (frames++ < 40000
                   && out.departure.event != TRANSITION_DIALOGUE) {
                out = M_Tick();
                bool palette = false;
                CHECK(Result_Ignore(
                    Boss_DrawForeground(m_Patterns, m_Input.frame, &palette)));
            }
            CHECK_EQ_INT(out.departure.event, TRANSITION_DIALOGUE);
            CHECK(m_Points > 0);
            CHECK(m_Items > 0);
            CHECK(m_Score > 0);
            CHECK_EQ_INT(m_Invalidations, 0);
            CHECK(m_LargeDraws > 0);
            const size_t hits = m_Hits;
            Boss_ResumeDeparture();
            out = M_Tick();
            CHECK_EQ_INT(out.departure.event, TRANSITION_BONUS);
            CHECK(out.defeated);
            CHECK_EQ_INT(m_Hits, hits);
            M_End();
        }
    }
}

TEST(reimu_movement_uses_plane_preserving_trail_draws)
{
    M_Begin(STAGE_FOUR, 1);
    Boss_Reset();
    Boss_StartStage(&m_Assets, 1, CHARACTER_MARISA);
    Boss_Activate();
    for (size_t frame = 0; frame < 320; frame++) {
        M_Tick();
        bool palette = false;
        CHECK(Result_Ignore(
            Boss_DrawForeground(m_Patterns, m_Input.frame, &palette)));
    }
    CHECK(m_Trails > 0);
    CHECK_EQ_INT(m_Score, 0);
    CHECK_EQ_INT(m_Items, 0);
    M_End();
}

TEST(opponent_source_division_faults_retain_preceding_writes)
{
    M_Begin(STAGE_FOUR, 1);
    BOSS_FIGHT fight = {};
    fight.state.phase = 8;
    fight.state.phase_frame = 32;
    fight.state.current = (MATH16_VECTOR) { 3072, 1024 };
    BOSS_UPDATE out = {};
    CHECK(!Result_Ignore(g_BossReimu.update(
        &fight, &m_Input, &m_Homing, &m_PlayerHit, &m_Slowdown, &out)));
    CHECK_EQ_INT(fight.state.sprite, 136);
    CHECK_EQ_INT(fight.reimu.scratch.move_speed, 56);
    CHECK_EQ_INT(fight.reimu.scratch.center.x, 3072);
    CHECK_EQ_INT(m_Sounds[8], 1);
    CHECK_EQ_INT(m_Hits, 0);
    M_End();

    M_Begin(STAGE_FOUR, 1);
    memset(&fight, 0, sizeof(fight));
    fight.state.phase = 2;
    fight.state.mode = 1;
    fight.state.phase_frame = 148;
    fight.state.current = (MATH16_VECTOR) { 3071, -30976 };
    fight.state.velocity = (MATH16_VECTOR) { 17, 29 };
    fight.extra[15] = 150;
    CHECK(!Result_Ignore(g_BossMarisa.update(
        &fight, &m_Input, &m_Homing, &m_PlayerHit, &m_Slowdown, &out)));
    CHECK_EQ_INT(fight.state.velocity.x, -1);
    CHECK_EQ_INT(fight.state.velocity.y, 29);
    CHECK_EQ_INT(fight.extra[13], 0);
    CHECK_EQ_INT(m_Hits, 0);
    M_End();
}

TEST(marisa_flystep_fault_retains_aimed_template)
{
    M_Begin(STAGE_FOUR, 1);
    BOSS_FIGHT fight = {};
    fight.state.phase = 2;
    fight.state.mode = 2;
    fight.state.phase_frame = 148;
    fight.state.current = (MATH16_VECTOR) { 3072, 1024 };
    fight.extra[15] = 148;
    m_Bullets.template.angle = 222;
    BOSS_UPDATE out = {};
    CHECK(!Result_Ignore(g_BossMarisa.update(
        &fight, &m_Input, &m_Homing, &m_PlayerHit, &m_Slowdown, &out)));
    CHECK_EQ_INT(m_Bullets.template.angle, 64);
    CHECK_EQ_INT(fight.extra[13], 0);
    CHECK_EQ_INT(m_Hits, 0);
    M_End();
}

TEST(marisa_unknown_bit_fire_retains_pattern_count)
{
    M_Begin(STAGE_FOUR, 1);
    BOSS_FIGHT fight = {};
    fight.state.phase = 2;
    fight.state.mode = 4;
    fight.state.phase_frame = 96;
    fight.marisa.alive = 1;
    fight.marisa.fire = 0xdead;
    fight.bits[0].flag = 1;
    m_Bullets.template.count = 77;
    BOSS_UPDATE out = {};
    CHECK(!Result_Ignore(g_BossMarisa.update(
        &fight, &m_Input, &m_Homing, &m_PlayerHit, &m_Slowdown, &out)));
    CHECK_EQ_INT(m_Bullets.template.count, 22);
    CHECK_EQ_INT(m_Fires, 0);
    CHECK_EQ_INT(m_Hits, 0);
    M_End();
}

TEST(marisa_invalid_packed_center_retains_preceding_lines)
{
    M_Begin(STAGE_FOUR, 1);
    BOSS_FIGHT fight = {};
    fight.state.phase = 2;
    fight.state.sprite = 128;
    fight.state.current = (MATH16_VECTOR) { 3072, 1024 };
    fight.state.damage = 7;
    fight.marisa.alive = 5;
    bool palette = false;
    CHECK(!Result_Ignore(
        g_BossMarisa.draw_foreground(&fight, m_Patterns, 0, &palette)));
    CHECK_EQ_INT(m_Draws, 1);
    CHECK_EQ_INT(fight.state.damage, 0);
    CHECK_EQ_INT(m_Lines, 3);
    M_End();
}

TEST(first_missing_current_pattern_returns_failure)
{
    M_Begin(STAGE_THREE, 1);
    Boss_Activate();
    m_Patterns[134].bank = nullptr;
    bool palette = false;
    CHECK(!Result_Ignore(Boss_DrawForeground(m_Patterns, 0, &palette)));
    CHECK_EQ_INT(m_Draws, 0);
    M_End();
}

static bool M_Contains(const VFS_SOURCE *source, const char *const path)
{
    return strstr(path, ".bmt") != nullptr || strstr(path, ".cdg") != nullptr
        || strstr(path, ".bb") != nullptr;
}

static RESULT M_Open(
    VFS_SOURCE *source, const char *const path, VFS_MODE mode,
    READER *const reader)
{
    CHECK_EQ_INT(path[3], '0' + m_LoadStage);
    if (strstr(path, ".bmt") != nullptr) {
        Reader_OpenBuffer(reader, m_IntroBytes, m_IntroSize, path);
    } else if (strstr(path, ".cdg") != nullptr) {
        Reader_OpenBuffer(
            reader, m_BackdropBytes,
            m_AlternateShort && strstr(path, "bk2") != nullptr //
                ? 16
                : m_BackdropSize,
            path);
    } else {
        Reader_OpenBuffer(
            reader, m_MaskBytes,
            m_AlternateMaskShort && strstr(path, "st06b.bb") != nullptr
                ? 2047
                : m_MaskSize,
            path);
    }
    return OK;
}

static void M_Close(VFS_SOURCE *source)
{
}

static const VFS_SOURCE_FUNCS m_SourceFuncs = {
    .contains = M_Contains,
    .open = M_Open,
    .close = M_Close,
};

static VFS_SOURCE m_Source = {
    .funcs = &m_SourceFuncs,
    .name = "authored boss banks",
};

static void M_Word(uint8_t *const bytes, const size_t at, const uint16_t value)
{
    bytes[at] = (uint8_t)value;
    bytes[at + 1] = (uint8_t)(value >> 8);
}

TEST(loader_preserves_palette_allows_mask_tail_and_frees_each_failure)
{
    memset(m_IntroBytes, 0, sizeof(m_IntroBytes));
    memcpy(m_IntroBytes, "BFNT\x1a", 5);
    m_IntroBytes[5] = 0x83;
    M_Word(m_IntroBytes, 8, 16);
    M_Word(m_IntroBytes, 10, 16);
    m_IntroBytes[32] = 17;
    m_IntroBytes[33] = 34;
    m_IntroBytes[34] = 51;
    memset(m_MaskBytes, 0xa5, sizeof(m_MaskBytes));
    VFS *const files = Vfs_Create(&g_HeapAllocator);
    Vfs_MountSource(files, "main", &m_Source, 0);
    TEST_ALLOCATOR memory;
    TestAllocator_Init(&memory);
    Palette_Init(Video_SetDac);
    const PALETTE_STATE before = *g_Palette;
    for (STAGE stage = STAGE_ONE; stage <= STAGE_FOUR; stage++) {
        m_LoadStage = stage;
        const uint16_t height = stage == STAGE_FOUR //
            ? 256
            : stage == STAGE_ONE //
                ? 128
                : 112;
        const uint16_t width = stage == STAGE_FOUR ? 256 : 384;
        const uint16_t plane_size = width / 8 * height;
        memset(m_BackdropBytes, 0, sizeof(m_BackdropBytes));
        M_Word(m_BackdropBytes, 0, plane_size);
        M_Word(m_BackdropBytes, 2, width);
        M_Word(m_BackdropBytes, 4, height);
        M_Word(m_BackdropBytes, 8, width / 32);
        m_BackdropBytes[10] = 1;
        const size_t complete = stage == STAGE_FOUR ? 4 : 3;
        for (size_t failure = 0; failure <= complete; failure++) {
            m_AlternateShort = stage == STAGE_FOUR && failure == 3;
            m_IntroSize = failure == 0 ? 31 : sizeof(m_IntroBytes);
            m_BackdropSize = failure == 1 ? 16 : 16 + plane_size * 4;
            m_MaskSize = failure == 2 ? 2047 : sizeof(m_MaskBytes);
            BOSS_ASSETS assets;
            const bool success = Result_Ignore(
                Boss_Load(files, stage, &memory.allocator, &assets));
            CHECK(success == (failure == complete));
            if (success) {
                CHECK_EQ_INT(assets.stage, stage);
                CHECK(assets.intro.has_palette);
                CHECK_EQ_INT(assets.intro.palette[0].red, 34);
                CHECK_EQ_INT(assets.intro.palette[0].green, 51);
                CHECK_EQ_INT(assets.intro.palette[0].blue, 17);
                CHECK_EQ_INT(assets.masks.bytes[15][127], 0xa5);
                CHECK_EQ_INT(assets.backdrop.height, height);
                CHECK_EQ_INT(memory.live_blocks, stage == STAGE_FOUR ? 3 : 2);
                if (stage == STAGE_FOUR) {
                    CHECK_EQ_INT(assets.alternate_backdrop.width, 256);
                    CHECK_EQ_INT(assets.alternate_backdrop.height, 256);
                }
            } else {
                CHECK(assets.intro.bytes == nullptr);
                CHECK(assets.backdrop.pixels == nullptr);
                CHECK(assets.alternate_backdrop.pixels == nullptr);
                CHECK_EQ_INT(memory.live_blocks, 0);
            }
            Boss_Free(&assets, &memory.allocator);
            Boss_Free(&assets, &memory.allocator);
            CHECK_EQ_INT(memory.live_blocks, 0);
        }
    }
    CHECK_EQ_INT(
        memcmp(g_Palette->colors, before.colors, sizeof(before.colors)), 0);
    CHECK_EQ_INT(g_Palette->tone, before.tone);
    CHECK_EQ_INT(g_Palette->output, before.output);
    CHECK_EQ_INT(memory.size_errors, 0);
    Vfs_Destroy(files);
}

TEST(yuuka5_retains_setup_state_and_stops_scheduler_at_first_active_update)
{
    M_Begin(STAGE_FIVE, 3);
    CHECK_EQ_INT(Boss_GetPhase(), 0);
    M_Tick();
    CHECK_EQ_INT(m_StageStops, 0);
    CHECK_EQ_INT(m_LaserUpdates, 0);
    CHECK_EQ_INT(Boss_Activate(), BOSS_BACKGROUND_YUUKA5);
    M_Tick();
    CHECK_EQ_INT(m_StageStops, 1);
    CHECK_EQ_INT(m_MidbossClears, 1);
    CHECK_EQ_INT(m_LaserUpdates, 1);
    CHECK_EQ_INT(m_Homing.x, 3072);
    CHECK_EQ_INT(m_Homing.y, 1024);
    for (size_t i = 0; i < 128; i++) {
        M_Tick();
    }
    CHECK_EQ_INT(Boss_GetPhase(), 1);
    CHECK_EQ_INT(m_MaskColor, 15);
    CHECK_EQ_INT(g_Boss->bombing_background, BOSS_BACKGROUND_YUUKA5);
    CHECK_EQ_INT(m_StageStops, 1);
    BOSS_FIGHT fight = {};
    fight.state.hp = 77;
    fight.state.angle = 88;
    fight.extra[15] = 99;
    fight.yuuka5.cloud_accumulator = 123;
    g_BossYuuka5.start_stage(&fight, 3);
    CHECK_EQ_INT(fight.state.hp, 77);
    CHECK_EQ_INT(fight.state.angle, 88);
    CHECK_EQ_INT(fight.extra[0], 180);
    CHECK_EQ_INT(fight.extra[15], 99);
    CHECK_EQ_INT(fight.yuuka5.cloud_accumulator, 123);
    CHECK_EQ_INT(fight.hit_radius.x, 416);
    M_End();
}

TEST(yuuka5_movement_skips_hit_wrapper_and_moves_on_closing_frame)
{
    M_Begin(STAGE_FIVE, 1);
    BOSS_FIGHT fight = {};
    fight.state.phase = 2;
    fight.state.mode = 255;
    fight.state.phase_frame = 64;
    fight.state.current = (MATH16_VECTOR) { 3000, 1000 };
    fight.state.velocity = (MATH16_VECTOR) { -17, 29 };
    fight.yuuka5.move_state = 2;
    BOSS_UPDATE out = {};
    CHECK(Result_Ignore(g_BossYuuka5.update(
        &fight, &m_Input, &m_Homing, &m_PlayerHit, &m_Slowdown, &out)));
    CHECK_EQ_INT(fight.state.current.x, 2983);
    CHECK_EQ_INT(fight.state.current.y, 1029);
    CHECK_EQ_INT(fight.state.previous.x, 3000);
    CHECK_EQ_INT(fight.yuuka5.move_state, 3);
    CHECK_EQ_INT(fight.state.phase_frame, 1);
    CHECK_EQ_INT(m_Hits, 0);
    CHECK_EQ_INT(m_Bullets.template.origin.x, 3000);
    CHECK_EQ_INT(m_Bullets.template.origin.y, 1256);
    CHECK_EQ_INT(m_Homing.y, 1029);
    M_End();
}

TEST(yuuka5_aim_fault_preserves_origin_before_attack_and_tail)
{
    M_Begin(STAGE_FIVE, 1);
    BOSS_FIGHT fight = {};
    fight.state.phase = 11;
    fight.state.mode = 1;
    fight.state.phase_frame = 1;
    fight.state.current = (MATH16_VECTOR) { 3072, -27904 };
    m_Bullets.template.angle = 222;
    m_Bullets.template.spawn_type = BULLET_PELLET;
    BOSS_UPDATE out = {};
    CHECK(!Result_Ignore(g_BossYuuka5.update(
        &fight, &m_Input, &m_Homing, &m_PlayerHit, &m_Slowdown, &out)));
    CHECK_EQ_INT(m_Bullets.template.origin.y, -27648);
    CHECK_EQ_INT(m_Bullets.template.angle, 222);
    CHECK_EQ_INT(m_Bullets.template.spawn_type, BULLET_PELLET);
    CHECK_EQ_INT(fight.state.phase_frame, 1);
    CHECK_EQ_INT(m_Hits, 0);
    CHECK_EQ_INT(m_LaserUpdates, 0);
    M_End();
}

TEST(yuuka5_laser_creation_updates_and_merges_incoming_hit)
{
    M_Begin(STAGE_FIVE, 2);
    BOSS_FIGHT fight = {};
    g_BossYuuka5.start_stage(&fight, 2);
    fight.state.phase = 13;
    fight.state.phase_frame = 96;
    fight.state.hp = 1234;
    m_PlayerHit = true;
    BOSS_UPDATE out = {};
    CHECK(Result_Ignore(g_BossYuuka5.update(
        &fight, &m_Input, &m_Homing, &m_PlayerHit, &m_Slowdown, &out)));
    CHECK_EQ_INT(m_LaserTemplate.origin.y, 1280);
    CHECK_EQ_INT(m_LaserTemplate.maximum_radius, 168);
    CHECK_EQ_INT(m_LaserTemplate.static_frames, 144);
    CHECK_EQ_INT(m_LaserTemplate.line_frames, 32);
    CHECK_EQ_INT(m_Sounds[5], 1);
    CHECK_EQ_INT(m_LaserUpdates, 1);
    CHECK_EQ_INT(m_MaxHp, 9000);
    CHECK(m_PlayerHit);
    m_PlayerHit = false;
    m_LaserHit = true;
    CHECK(Result_Ignore(g_BossYuuka5.update(
        &fight, &m_Input, &m_Homing, &m_PlayerHit, &m_Slowdown, &out)));
    CHECK(m_PlayerHit);
    fight.state.phase = 254;
    CHECK(Result_Ignore(g_BossYuuka5.update(
        &fight, &m_Input, &m_Homing, &m_PlayerHit, &m_Slowdown, &out)));
    CHECK_EQ_INT(m_LaserUpdates, 2);
    M_End();
}

TEST(yuuka5_death_uses_bound_death_bank_and_partial_idle_keeps_damage)
{
    M_Begin(STAGE_FIVE, 1);
    BOSS_FIGHT fight = {};
    fight.state.phase = 254;
    fight.state.sprite = 4;
    fight.state.current = (MATH16_VECTOR) { 3072, 1024 };
    bool palette = false;
    const PATTERN_BANK death = {
        .width = 32,
        .height = 32,
        .count = 8,
        .bytes = &m_Byte,
    };
    m_Patterns[4] = (PATTERN_IMAGE) { &death, 0 };
    CHECK(Result_Ignore(
        g_BossYuuka5.draw_foreground(&fight, m_Patterns, 0, &palette)));
    CHECK(m_ZoomBank == &death);
    CHECK_EQ_INT(m_ZoomImage, 0);
    CHECK_EQ_INT(m_LaserDraws, 1);
    fight.state.phase = 2;
    fight.state.damage = 7;
    m_Patterns[130].bank = nullptr;
    CHECK(!Result_Ignore(
        g_BossYuuka5.draw_foreground(&fight, m_Patterns, 0, &palette)));
    CHECK_EQ_INT(m_Draws, 1);
    CHECK_EQ_INT(fight.state.damage, 7);
    CHECK_EQ_INT(m_LaserDraws, 1);
    M_End();
}

TEST(extra_background_preserves_entrance_and_active_draw_order)
{
    M_Begin(STAGE_FIVE, 2);
    Boss_Activate();
    BOSS_TILES tiles;
    bool palette = false;
    for (size_t frame = 0; frame < 4; frame++) {
        CHECK(Result_Ignore(Boss_DrawBackground(
            BOSS_BACKGROUND_EXTRA, m_Patterns, &tiles, &palette)));
        CHECK_EQ_INT(
            tiles, frame <= 2 ? BOSS_TILES_ALL : BOSS_TILES_INVALIDATE);
        M_Tick();
    }
    for (size_t frame = 0; frame < 256 && Boss_GetPhase() == 0; frame++) {
        M_Tick();
    }
    CHECK_EQ_INT(Boss_GetPhase(), 1);
    for (size_t frame = 0; frame < 64; frame++) {
        const size_t full = m_FullBackgrounds;
        const size_t fills = m_Fills;
        CHECK(Result_Ignore(Boss_DrawBackground(
            BOSS_BACKGROUND_EXTRA, m_Patterns, &tiles, &palette)));
        CHECK_EQ_INT(tiles, BOSS_TILES_NONE);
        CHECK_EQ_INT(m_MaskCel, frame / 4);
        CHECK_EQ_INT(m_FullBackgrounds, full + (frame < 32));
        CHECK_EQ_INT(m_Fills, fills + (frame >= 32));
        if (frame >= 32) {
            CHECK(m_Backdrop == &m_Assets.backdrop);
            CHECK_EQ_INT(m_BackdropTop, 16);
            CHECK_EQ_INT(m_BackdropFills, m_Fills);
            CHECK_EQ_INT(m_FillTop[(m_Fills - 1) % 2], 208);
            CHECK_EQ_INT(m_FillBottom[(m_Fills - 1) % 2], 383);
        }
        M_Tick();
    }
    CHECK_EQ_INT(Boss_GetPhase(), 2);
    CHECK(Result_Ignore(Boss_DrawBackground(
        BOSS_BACKGROUND_EXTRA, m_Patterns, &tiles, &palette)));
    CHECK_EQ_INT(tiles, BOSS_TILES_NONE);
    CHECK_EQ_INT(m_BackdropFills + 1, m_Fills);
    CHECK(!palette);
    Boss_SetBombingBackground(BOSS_BACKGROUND_EXTRA);
    CHECK_EQ_INT(g_Boss->bombing_background, BOSS_BACKGROUND_EXTRA);
    M_End();
}

TEST(gengetsu_wave_completion_uses_each_phases_original_selection_order)
{
    M_Begin(STAGE_FIVE, 2);
    for (uint8_t phase = 2; phase <= 5; phase++) {
        BOSS_FIGHT fight = {};
        fight.state = (BOSS_STATE) {
            .phase = phase,
            .phase_frame = 64,
            .mode = 255,
            .phase_state = 4,
            .hp = 20000,
            .sprite = 128,
            .current = { 3072, 1536 },
        };
        fight.gengetsu.wave_amplitude = 2;
        BOSS_UPDATE out = {};
        CHECK(Result_Ignore(g_BossGengetsu.update(
            &fight, &m_Input, &m_Homing, &m_PlayerHit, &m_Slowdown, &out)));
        CHECK_EQ_INT(fight.state.mode, phase == 2 ? 1 : 0);
        CHECK_EQ_INT(fight.state.phase_state, 5);
        CHECK_EQ_INT(fight.state.phase_frame, 1);
        CHECK_EQ_INT(fight.gengetsu.wave_amplitude, 0);
    }
    BOSS_FIGHT fight = {};
    fight.state = (BOSS_STATE) {
        .phase = 4,
        .phase_frame = 81,
        .mode = 1,
        .hp = 20000,
        .sprite = 130,
    };
    BOSS_UPDATE out = {};
    CHECK(Result_Ignore(g_BossGengetsu.update(
        &fight, &m_Input, &m_Homing, &m_PlayerHit, &m_Slowdown, &out)));
    CHECK_EQ_INT(fight.state.sprite, 130);
    fight.state.phase_frame = 144;
    CHECK(Result_Ignore(g_BossGengetsu.update(
        &fight, &m_Input, &m_Homing, &m_PlayerHit, &m_Slowdown, &out)));
    CHECK_EQ_INT(fight.state.sprite, 132);
    M_End();
}

TEST(gengetsu_shield_discards_damage_and_wave_suppresses_contact)
{
    M_Begin(STAGE_FIVE, 2);
    BOSS_FIGHT fight = {};
    fight.state.sprite = 128;
    fight.state.damage = 7;
    fight.bomb_invincibility = 2;
    m_Damage = 9;
    BOSS_UPDATE out = {};
    CHECK(Result_Ignore(g_BossGengetsu.update(
        &fight, &m_Input, &m_Homing, &m_PlayerHit, &m_Slowdown, &out)));
    CHECK_EQ_INT(m_HitRadius.x, 768);
    CHECK_EQ_INT(m_HitRadius.y, 768);
    CHECK_EQ_INT(fight.state.damage, 7);
    CHECK_EQ_INT(fight.state.hp, 18700);
    CHECK_EQ_INT(m_Sounds[10], 1);
    const size_t hits = m_Hits;
    fight.gengetsu.wave_amplitude = 1;
    CHECK(Result_Ignore(g_BossGengetsu.update(
        &fight, &m_Input, &m_Homing, &m_PlayerHit, &m_Slowdown, &out)));
    CHECK_EQ_INT(m_Hits, hits);
    CHECK_EQ_INT(fight.state.phase_frame, 2);
    M_End();
}

TEST(gengetsu_wave_pair_advances_angle_only_after_both_draws)
{
    M_Begin(STAGE_FIVE, 2);
    BOSS_FIGHT fight = {};
    fight.state.sprite = 128;
    fight.state.phase = 2;
    fight.state.angle = 252;
    fight.gengetsu.wave_amplitude = 64;
    m_WaveDraws = 0;
    bool palette = false;
    CHECK(Result_Ignore(
        g_BossGengetsu.draw_foreground(&fight, m_Patterns, 0, &palette)));
    CHECK_EQ_INT(m_WaveDraws, 2);
    CHECK_EQ_INT(m_WaveLength, 16);
    CHECK_EQ_INT(m_WaveAmplitude, 64);
    CHECK_EQ_INT(fight.state.angle, 0);
    m_Patterns[129].bank = nullptr;
    CHECK(!Result_Ignore(
        g_BossGengetsu.draw_foreground(&fight, m_Patterns, 0, &palette)));
    CHECK_EQ_INT(m_WaveDraws, 3);
    CHECK_EQ_INT(fight.state.angle, 0);
    M_End();
}

TEST(gengetsu_extended_attacks_and_timeout_keep_the_defeat_fact)
{
    M_Begin(STAGE_FIVE, 2);
    BOSS_FIGHT fight = {};
    fight.state.phase = 3;
    fight.state.phase_frame = 81;
    fight.state.sprite = 132;
    fight.state.hp = 20000;
    fight.state.current.y = 1536;
    m_Input.frame = 1;
    BOSS_UPDATE out = {};
    for (size_t sample = 0; sample < 16; sample++) {
        CHECK(Result_Ignore(g_BossGengetsu.update(
            &fight, &m_Input, &m_Homing, &m_PlayerHit, &m_Slowdown, &out)));
        CHECK(g_Bullets->template.origin.y >= 1024);
        CHECK(g_Bullets->template.origin.y < 1536);
    }
    m_Input.frame = 0;
    m_Fires = 0;
    fight.state = (BOSS_STATE) {
        .phase = 8,
        .phase_frame = 3000,
        .hp = 20000,
        .sprite = 128,
        .current = { 3072, 1536 },
    };
    CHECK(Result_Ignore(g_BossGengetsu.update(
        &fight, &m_Input, &m_Homing, &m_PlayerHit, &m_Slowdown, &out)));
    CHECK_EQ_INT(m_Fires, 4);
    CHECK(Result_Ignore(g_BossGengetsu.update(
        &fight, &m_Input, &m_Homing, &m_PlayerHit, &m_Slowdown, &out)));
    CHECK_EQ_INT(m_Fires, 5);
    fight.state.phase_frame = 4999;
    CHECK(Result_Ignore(g_BossGengetsu.update(
        &fight, &m_Input, &m_Homing, &m_PlayerHit, &m_Slowdown, &out)));
    CHECK_EQ_INT(fight.state.phase, 9);
    CHECK_EQ_INT(fight.state.phase_state, 0);
    fight.state.phase_frame = 31;
    CHECK(Result_Ignore(g_BossGengetsu.update(
        &fight, &m_Input, &m_Homing, &m_PlayerHit, &m_Slowdown, &out)));
    CHECK_EQ_INT(fight.state.phase, 254);
    CHECK_EQ_INT(m_Bullets.zap, 0);
    CHECK_EQ_INT(m_Invincibility, 255);
    M_End();
}

TEST(yuuka6_setup_retains_case_state_and_background_uses_live_phase)
{
    M_Begin(STAGE_SIX, 3);
    CHECK_EQ_INT(Boss_Activate(), BOSS_BACKGROUND_YUUKA6);
    M_Tick();
    CHECK_EQ_INT(m_StageStops, 1);
    CHECK_EQ_INT(m_MidbossClears, 1);
    CHECK_EQ_INT(m_MaxHp, 13300);
    CHECK_EQ_INT(m_Homing.y, 1280);
    BOSS_TILES tiles;
    bool palette = false;
    CHECK(Result_Ignore(Boss_DrawBackground(
        BOSS_BACKGROUND_YUUKA6, m_Patterns, &tiles, &palette)));
    CHECK(palette);
    CHECK_EQ_INT(tiles, BOSS_TILES_NONE);
    CHECK_EQ_INT(m_YuukaBackgroundPhase, 0);
    CHECK_EQ_INT(m_YuukaBackgroundFrame, 1);
    for (size_t i = 0; i < 128; i++) {
        M_Tick();
    }
    CHECK_EQ_INT(Boss_GetPhase(), 1);
    CHECK_EQ_INT(g_Boss->bombing_background, BOSS_BACKGROUND_YUUKA6);
    CHECK_EQ_INT(m_MaskColor, 15);
    BOSS_FIGHT fight = {};
    fight.state.hp = 77;
    fight.yuuka6.body_flash = 123;
    fight.yuuka6.mirror_state = 2;
    fight.extra[15] = 99;
    g_BossYuuka6.start_stage(&fight, 3);
    CHECK_EQ_INT(fight.state.hp, 77);
    CHECK_EQ_INT(fight.extra[0], 96);
    CHECK_EQ_INT(fight.extra[1], 4);
    CHECK_EQ_INT(fight.extra[15], 99);
    CHECK_EQ_INT(fight.yuuka6.body_flash, 123);
    CHECK_EQ_INT(fight.yuuka6.mirror_state, 2);
    CHECK_EQ_INT(fight.hit_radius.y, 768);
    M_End();
}

TEST(yuuka6_body_mirror_and_cross_use_their_own_damage_widths)
{
    M_Begin(STAGE_SIX, 1);
    BOSS_FIGHT fight = {};
    g_BossYuuka6.start_stage(&fight, 1);
    fight.state.phase = 8;
    fight.state.phase_frame = 65;
    fight.state.hp = 1000;
    fight.state.end_hp = 0;
    fight.yuuka6.mirror_state = 2;
    fight.crosses[0].flag = 1;
    fight.crosses[0].center = (MATH16_VECTOR) { 2000, 2000 };
    fight.crosses[0].age = 56;
    fight.crosses[0].hp = 1000;
    m_Input.frame = 1;
    m_Damage = 256;
    m_OrdinaryDamage = 256;
    BOSS_UPDATE out = {};
    CHECK(Result_Ignore(g_BossYuuka6.update(
        &fight, &m_Input, &m_Homing, &m_PlayerHit, &m_Slowdown, &out)));
    CHECK_EQ_INT(fight.state.hp, 1000);
    CHECK_EQ_INT(fight.state.damage, 0);
    CHECK_EQ_INT(fight.yuuka6.mirror_damage, 0);
    CHECK_EQ_INT(fight.crosses[0].damage, 256);
    CHECK_EQ_INT(fight.crosses[0].hp, 744);
    CHECK_EQ_INT(m_Sounds[4], 2);
    CHECK_EQ_INT(m_Hits, 3);
    M_End();
}

TEST(yuuka6_bomb_damage_reaches_mirror_and_cross_on_four_frame_ticks)
{
    M_Begin(STAGE_SIX, 1);
    BOSS_FIGHT fight = {};
    g_BossYuuka6.start_stage(&fight, 1);
    fight.state.phase = 8;
    fight.state.phase_frame = 65;
    fight.state.hp = 1000;
    fight.state.end_hp = 0;
    fight.yuuka6.mirror_state = 2;
    fight.crosses[0].flag = 1;
    fight.crosses[0].center = (MATH16_VECTOR) { 2000, 2000 };
    fight.crosses[0].age = 56;
    fight.crosses[0].hp = 100;
    m_Input.bombing = true;
    m_Input.frame = 3;
    BOSS_UPDATE out = {};
    CHECK(Result_Ignore(g_BossYuuka6.update(
        &fight, &m_Input, &m_Homing, &m_PlayerHit, &m_Slowdown, &out)));
    CHECK_EQ_INT(fight.state.hp, 1000);
    CHECK_EQ_INT(fight.crosses[0].hp, 100);
    m_Input.frame = 4;
    CHECK(Result_Ignore(g_BossYuuka6.update(
        &fight, &m_Input, &m_Homing, &m_PlayerHit, &m_Slowdown, &out)));
    CHECK_EQ_INT(fight.state.hp, 995);
    CHECK_EQ_INT(fight.yuuka6.mirror_damage, 5);
    CHECK_EQ_INT(fight.crosses[0].hp, 95);
    CHECK_EQ_INT(fight.crosses[0].damage, 5);
    m_Input.bombing = false;
    m_Input.frame = 8;
    CHECK(Result_Ignore(g_BossYuuka6.update(
        &fight, &m_Input, &m_Homing, &m_PlayerHit, &m_Slowdown, &out)));
    CHECK_EQ_INT(fight.state.hp, 995);
    CHECK_EQ_INT(fight.crosses[0].hp, 95);
    M_End();
}

TEST(yuuka6_offscreen_cross_finishes_hit_iteration_and_preserves_backing_slot)
{
    M_Begin(STAGE_SIX, 1);
    BOSS_FIGHT fight = {};
    fight.state.phase = 5;
    fight.crosses[0].flag = 1;
    fight.crosses[0].angle = 128;
    fight.crosses[0].speed = 32;
    fight.crosses[0].center = (MATH16_VECTOR) { -255, 3000 };
    fight.crosses[0].age = 56;
    fight.crosses[0].hp = 100;
    fight.crosses[32].flag = 77;
    fight.crosses[32].hp = 1234;
    m_OrdinaryDamage = 100;
    BOSS_UPDATE out = {};
    CHECK(Result_Ignore(g_BossYuuka6.update(
        &fight, &m_Input, &m_Homing, &m_PlayerHit, &m_Slowdown, &out)));
    CHECK_EQ_INT(fight.crosses[0].flag, 16);
    CHECK_EQ_INT(fight.crosses[0].age, 1);
    CHECK_EQ_INT(fight.crosses[0].center.x, -287);
    CHECK_EQ_INT(m_Score, 3000);
    CHECK_EQ_INT(m_Items, 1);
    CHECK_EQ_INT(fight.crosses[32].flag, 77);
    CHECK_EQ_INT(fight.crosses[32].hp, 1234);
    M_End();
}

TEST(yuuka6_angle_and_divisor_failures_retain_the_actual_prefix)
{
    M_Begin(STAGE_SIX, 1);
    BOSS_FIGHT fight = {};
    fight.state.phase = 5;
    fight.crosses[0].flag = 1;
    fight.crosses[0].center = m_Input.player;
    fight.crosses[0].center.x = Math16_Wrap(m_Input.player.x - 32768);
    m_PlayerHit = true;
    BOSS_UPDATE out = {};
    CHECK(!Result_Ignore(g_BossYuuka6.update(
        &fight, &m_Input, &m_Homing, &m_PlayerHit, &m_Slowdown, &out)));
    CHECK(m_PlayerHit);
    CHECK_EQ_INT(m_LaserUpdates, 1);
    CHECK_EQ_INT(m_Hits, 0);
    CHECK_EQ_INT(fight.crosses[0].age, 0);
    CHECK_EQ_INT(fight.crosses[0].flag, 0);
    M_End();
    M_Begin(STAGE_SIX, 1);
    memset(&fight, 0, sizeof(fight));
    fight.state.phase = 8;
    fight.state.mode = 1;
    fight.state.phase_frame = 64;
    fight.state.current.y = 1000;
    const uint8_t cursor = g_Random->cursor;
    CHECK(!Result_Ignore(g_BossYuuka6.update(
        &fight, &m_Input, &m_Homing, &m_PlayerHit, &m_Slowdown, &out)));
    CHECK_EQ_INT(g_Random->cursor, (uint8_t)(cursor + 2));
    CHECK_EQ_INT(m_Bullets.template.origin.y, 1512);
    CHECK_EQ_INT(m_Bullets.template.count, 5);
    CHECK_EQ_INT(fight.state.sprite, 140);
    CHECK_EQ_INT(fight.state.phase_frame, 64);
    CHECK_EQ_INT(m_LaserUpdates, 0);
    M_End();
}

TEST(yuuka6_body_pair_commits_flash_only_after_both_draws)
{
    M_Begin(STAGE_SIX, 1);
    BOSS_FIGHT fight = {};
    fight.state.phase = 8;
    fight.state.sprite = 128;
    fight.state.damage = 7;
    fight.yuuka6.mirror_state = 2;
    fight.yuuka6.mirror_damage = 9;
    bool palette = false;
    m_Patterns[129].bank = nullptr;
    CHECK(!Result_Ignore(
        g_BossYuuka6.draw_foreground(&fight, m_Patterns, 0, &palette)));
    CHECK_EQ_INT(m_RedDraws, 1);
    CHECK_EQ_INT(fight.state.damage, 7);
    CHECK_EQ_INT(fight.yuuka6.body_flash, 0);
    CHECK_EQ_INT(m_LaserDraws, 0);
    m_Patterns[129] = (PATTERN_IMAGE) { &m_Bank, 129 };
    CHECK(Result_Ignore(
        g_BossYuuka6.draw_foreground(&fight, m_Patterns, 0, &palette)));
    CHECK_EQ_INT(m_RedDraws, 5);
    CHECK_EQ_INT(fight.state.damage, 0);
    CHECK_EQ_INT(fight.yuuka6.body_flash, 1);
    CHECK_EQ_INT(fight.yuuka6.mirror_damage, 0);
    CHECK_EQ_INT(fight.yuuka6.mirror_flash, 1);
    fight.state.sprite = 0;
    fight.state.damage = 3;
    fight.yuuka6.mirror_damage = 4;
    fight.crosses[0].flag = 16;
    CHECK(Result_Ignore(
        g_BossYuuka6.draw_foreground(&fight, m_Patterns, 0, &palette)));
    CHECK_EQ_INT(fight.state.damage, 3);
    CHECK_EQ_INT(fight.yuuka6.mirror_damage, 4);
    CHECK_EQ_INT(fight.crosses[0].flag, 17);
    const size_t tails = m_LaserDraws;
    fight.state.phase = 254;
    fight.state.sprite = 4;
    CHECK(Result_Ignore(
        g_BossYuuka6.draw_foreground(&fight, m_Patterns, 0, &palette)));
    CHECK_EQ_INT(m_ZoomImage, 4);
    CHECK_EQ_INT(m_LaserDraws, tails);
    CHECK_EQ_INT(fight.crosses[0].flag, 17);
    M_End();
}

TEST(yuuka6_last_phase_marks_real_defeat_before_the_common_tail)
{
    M_Begin(STAGE_SIX, 1);
    BOSS_FIGHT fight = {};
    fight.state.phase = 17;
    fight.state.phase_frame = 31;
    fight.state.phase_state = 1;
    BOSS_UPDATE out = {};
    CHECK(Result_Ignore(g_BossYuuka6.update(
        &fight, &m_Input, &m_Homing, &m_PlayerHit, &m_Slowdown, &out)));
    CHECK_EQ_INT(fight.state.phase, 254);
    CHECK_EQ_INT(fight.state.phase_frame, 0);
    CHECK_EQ_INT(m_Bullets.zap, 1);
    CHECK_EQ_INT(m_Score, (uint16_t)(70 * 1280));
    CHECK_EQ_INT(m_Invincibility, 255);
    CHECK(out.palette_changed);
    CHECK_EQ_INT(m_LaserUpdates, 1);
    CHECK(Result_Ignore(g_BossYuuka6.update(
        &fight, &m_Input, &m_Homing, &m_PlayerHit, &m_Slowdown, &out)));
    CHECK_EQ_INT(m_LaserUpdates, 1);
    M_End();
}

TEST(yuuka6_defeat_enters_all_clear_and_good_ending_without_dialogue)
{
    for (size_t profile = 0; profile < 5; profile++) {
        M_Begin(STAGE_SIX, MIN(profile, 3));
        Boss_Activate();
        m_Damage = profile == 4 ? 0 : 19;
        BOSS_UPDATE out = {};
        size_t frames = 0;
        while (frames++ < 40000 && out.departure.event == TRANSITION_CONTINUE) {
            out = M_Tick();
            bool palette = false;
            CHECK(Result_Ignore(
                Boss_DrawForeground(m_Patterns, m_Input.frame, &palette)));
        }
        CHECK_EQ_INT(out.departure.event, TRANSITION_ALL_CLEAR);
        CHECK(out.defeated == (profile != 4));
        CHECK(out.departure.set_tone && out.departure.add_graze);
        CHECK_EQ_INT(g_Transition->route, DEPARTURE_FINAL);
        CHECK_EQ_INT(g_Transition->departure_frame, 1);
        CHECK(m_BombDisabled);
        CHECK_EQ_INT(m_Invincibility, 255);
        while (g_Transition->departure_frame < 416) {
            out = M_Tick();
            CHECK_EQ_INT(out.departure.event, TRANSITION_CONTINUE);
            CHECK(!out.departure.add_graze);
        }
        out = M_Tick();
        CHECK_EQ_INT(out.departure.event, TRANSITION_END_GAME);
        CHECK_EQ_INT(g_Transition->departure_frame, 416);
        CHECK_EQ_INT(g_Transition->departure, DEPARTURE_ENDED);
        M_End();
    }
}

TEST(yuuka6_frees_the_old_backdrop_borrow_and_loads_only_masks)
{
    M_Begin(STAGE_FIVE, 1);
    Boss_DrawBackdrop(96, 128, 1);
    const size_t fills = m_Fills;
    Boss_Reset();
    BOSS_ASSETS next = { .stage = STAGE_SIX };
    Boss_StartStage(&next, 1, CHARACTER_REIMU);
    m_Backdrop = nullptr;
    Boss_DrawBackdrop(96, 128, 1);
    CHECK(m_Backdrop == nullptr);
    CHECK_EQ_INT(m_Fills, fills + 2);
    M_End();
    VFS *const files = Vfs_Create(&g_HeapAllocator);
    Vfs_MountSource(files, "main", &m_Source, 0);
    TEST_ALLOCATOR memory;
    TestAllocator_Init(&memory);
    m_LoadStage = STAGE_SIX;
    m_IntroSize = 0;
    m_BackdropSize = 0;
    m_MaskSize = sizeof(m_MaskBytes);
    CHECK(Result_Ignore(Boss_Load(files, STAGE_SIX, &memory.allocator, &next)));
    CHECK(next.intro.bytes == nullptr);
    CHECK(next.backdrop.pixels == nullptr);
    CHECK_EQ_INT(memory.live_blocks, 0);
    Boss_Free(&next, &memory.allocator);
    m_MaskSize = 2047;
    CHECK(
        !Result_Ignore(Boss_Load(files, STAGE_SIX, &memory.allocator, &next)));
    CHECK_EQ_INT(memory.live_blocks, 0);
    Vfs_Destroy(files);
}

TEST(extra_loads_both_sisters_without_a_bmt_and_cleans_partial_failures)
{
    VFS *const files = Vfs_Create(&g_HeapAllocator);
    Vfs_MountSource(files, "main", &m_Source, 0);
    TEST_ALLOCATOR memory;
    TestAllocator_Init(&memory);
    m_LoadStage = STAGE_EXTRA;
    memset(m_BackdropBytes, 0, sizeof(m_BackdropBytes));
    M_Word(m_BackdropBytes, 0, 384 * 192 / 8);
    M_Word(m_BackdropBytes, 2, 384);
    M_Word(m_BackdropBytes, 4, 192);
    M_Word(m_BackdropBytes, 8, 12);
    m_BackdropBytes[10] = 1;
    memset(m_MaskBytes, 0xa5, sizeof(m_MaskBytes));
    m_IntroSize = 0;
    m_BackdropSize = sizeof(m_BackdropBytes);
    m_MaskSize = sizeof(m_MaskBytes);
    for (size_t failure = 0; failure < 3; failure++) {
        m_AlternateShort = failure == 1;
        m_AlternateMaskShort = failure == 2;
        BOSS_ASSETS assets;
        CHECK(
            Result_Ignore(
                Boss_Load(files, STAGE_EXTRA, &memory.allocator, &assets))
            == (failure == 0));
        if (failure == 0) {
            CHECK(assets.intro.bytes == nullptr);
            CHECK_EQ_INT(assets.backdrop.height, 192);
            CHECK_EQ_INT(assets.alternate_backdrop.height, 192);
            CHECK_EQ_INT(assets.alternate_masks.bytes[15][127], 0xa5);
            CHECK_EQ_INT(memory.live_blocks, 2);
        }
        Boss_Free(&assets, &memory.allocator);
        CHECK_EQ_INT(memory.live_blocks, 0);
    }
    m_AlternateShort = false;
    m_AlternateMaskShort = false;
    Vfs_Destroy(files);
}

TEST(mugetsu_sister_return_defers_the_update_and_retains_the_defeat_delay)
{
    M_Begin(STAGE_EXTRA, 4);
    CHECK_EQ_INT(Boss_Activate(), BOSS_BACKGROUND_EXTRA);
    m_Damage = 19;
    BOSS_UPDATE out = {};
    size_t frames = 0;
    while (frames++ < 20000 && out.departure.event != TRANSITION_DIALOGUE) {
        m_Input.bombing = Boss_GetPhase() >= 254;
        out = M_Tick();
        bool palette = false;
        CHECK(Result_Ignore(
            Boss_DrawForeground(m_Patterns, m_Input.frame, &palette)));
    }
    CHECK_EQ_INT(out.departure.event, TRANSITION_DIALOGUE);
    CHECK(out.departure.set_tone && out.departure.add_graze);
    CHECK_EQ_INT(out.departure.tone, 60);
    CHECK_EQ_INT(m_LaserUpdates, 0);
    CHECK_EQ_INT(m_LaserDraws, 0);
    CHECK_EQ_INT(m_Slowdown, 2);
    CHECK(m_BombDisabled);
    const MATH16_VECTOR homing = m_Homing;
    Boss_ResumeDeparture();
    CHECK(!m_BombDisabled);
    m_Input.bombing = false;
    out = M_Tick();
    CHECK(out.start_title);
    CHECK_EQ_INT(out.bgm_title, 15);
    CHECK_EQ_INT(Boss_GetPhase(), 0);
    CHECK_EQ_INT(m_MaxHp, 9400);
    CHECK_EQ_INT(m_Slowdown, 2);
    CHECK_EQ_INT(m_Homing.x, homing.x);
    CHECK_EQ_INT(m_Homing.y, homing.y);
    CHECK_EQ_INT(m_LaserUpdates, 0);
    const size_t draws = m_Draws;
    bool palette = false;
    CHECK(Result_Ignore(
        Boss_DrawForeground(m_Patterns, m_Input.frame, &palette)));
    CHECK_EQ_INT(m_Draws, draws + 4);
    CHECK_EQ_INT(m_LaserDraws, 1);
    out = M_Tick();
    CHECK(!out.start_title);
    CHECK_EQ_INT(m_MaxHp, 18700);
    CHECK_EQ_INT(m_LaserUpdates, 1);
    while (frames++ < 40000 && out.departure.event != TRANSITION_DIALOGUE) {
        out = M_Tick();
        CHECK(Result_Ignore(
            Boss_DrawForeground(m_Patterns, m_Input.frame, &palette)));
    }
    CHECK_EQ_INT(out.departure.event, TRANSITION_DIALOGUE);
    CHECK_EQ_INT(g_Transition->route, DEPARTURE_EXTRA_FINAL);
    Boss_ResumeDeparture();
    out = M_Tick();
    CHECK_EQ_INT(out.departure.event, TRANSITION_ALL_CLEAR);
    CHECK(out.defeated);
    CHECK(!out.departure.reset_homing);
    while (g_Transition->departure_frame < 416) {
        out = M_Tick();
        CHECK_EQ_INT(out.departure.event, TRANSITION_CONTINUE);
    }
    out = M_Tick();
    CHECK_EQ_INT(out.departure.event, TRANSITION_END_EXTRA);
    M_End();
}

TEST(mugetsu_timeout_still_drops_items_and_preserves_teleport_sprite)
{
    M_Begin(STAGE_EXTRA, 4);
    BOSS_FIGHT fight = {};
    g_BossMugetsu.start_stage(&fight, 4);
    fight.state.phase = 2;
    fight.state.phase_frame = 50;
    fight.state.sprite = 129;
    fight.state.hp = 9400;
    fight.state.end_hp = 3700;
    fight.mugetsu.transition = BOSS_MUGETSU_TELEPORT;
    fight.mugetsu.cycle = 36;
    fight.timed_out = true;
    BOSS_UPDATE out = {};
    CHECK(Result_Ignore(g_BossMugetsu.update(
        &fight, &m_Input, &m_Homing, &m_PlayerHit, &m_Slowdown, &out)));
    CHECK_EQ_INT(m_Items, 5);
    CHECK_EQ_INT(fight.state.phase, 3);
    CHECK(fight.timed_out);
    fight.state.phase = 2;
    fight.state.phase_frame = 65;
    fight.state.sprite = 130;
    fight.state.mode = 1;
    fight.state.hp = 9400;
    CHECK(Result_Ignore(g_BossMugetsu.update(
        &fight, &m_Input, &m_Homing, &m_PlayerHit, &m_Slowdown, &out)));
    CHECK_EQ_INT(fight.state.sprite, 130);
    M_End();
}
