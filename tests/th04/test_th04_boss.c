#include "tests/test.h"
#include "tests/test_allocator.h"
#include "th04/audio.h"
#include "th04/background.h"
#include "th04/bosses/boss.h"
#include "th04/bullets.h"
#include "th04/display/draw.h"
#include "th04/display/palette.h"
#include "th04/effects.h"
#include "th04/hud.h"
#include "th04/items.h"
#include "th04/player.h"
#include "th04/point_numbers.h"
#include "th04/random.h"
#include "th04/score.h"
#include "th04/shots.h"
#include "th04/sparks.h"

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
static size_t m_LargeDraws;
static size_t m_Invalidations;
static uint8_t m_MaskCel;
static int16_t m_BackdropTop;
static const SPRITE_BANK *m_Backdrop;
static int16_t m_FillTop[2];
static int16_t m_FillBottom[2];
static size_t m_Fills;
static size_t m_GatherWrites;
static uint8_t m_IntroBytes[32 + 48 + 128];
static uint8_t m_BackdropBytes[16 + 24576];
static uint8_t m_MaskBytes[2051];
static size_t m_IntroSize;
static size_t m_BackdropSize;
static size_t m_MaskSize;
static STAGE m_LoadStage;

void Audio_PlayEffect(const int16_t id)
{
    CHECK(id >= 0 && id < 16);
    m_Sounds[id]++;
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
    return against_boss ? m_Damage : 0;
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
}

void Draw_OpaqueSprite(
    const SPRITE_BANK *const bank, uint16_t image, int16_t left,
    const int16_t top)
{
    m_Backdrop = bank;
    m_BackdropTop = top;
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
    m_Input.player = (MATH16_VECTOR) { 3072, 5120 };
    m_Input.rank = rank;
    m_Homing.x = -15984;
    m_Homing.y = -15984;
    m_PlayerHit = false;
    m_Slowdown = 1;
    m_Damage = 0;
    m_Hits = 0;
    m_Fires = 0;
    m_Points = 0;
    m_Items = 0;
    m_Score = 0;
    m_MaskColor = 7;
    m_Invincibility = 0;
    m_BombDisabled = false;
    m_Draws = 0;
    m_LargeDraws = 0;
    m_Invalidations = 0;
    m_Fills = 0;
    m_GatherWrites = 0;
    for (size_t i = 0; i < 256; i++) {
        m_Patterns[i] = (PATTERN_IMAGE) { &m_Bank, i };
    }
    Random_Reset();
    Random_Fill();
    Palette_Init();
    Transition_Begin();
    Boss_Begin();
    Boss_ResetPool();
    Boss_Reset();
    Boss_StartStage(&m_Assets, rank);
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
    CHECK(Result_Ignore(Boss_DrawBackground(BOSS_BACKGROUND_ORANGE, &tiles)));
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
    Boss_StartStage(&next, 1);
    CHECK_EQ_INT(Boss_Activate(), BOSS_BACKGROUND_KURUMI);
    CHECK_EQ_INT(g_Boss->bombing_background, BOSS_BACKGROUND_ORANGE);
    for (size_t i = 0; i < 321; i++) {
        M_Tick();
    }
    BOSS_TILES tiles;
    CHECK(Result_Ignore(Boss_DrawBackground(BOSS_BACKGROUND_ORANGE, &tiles)));
    CHECK_EQ_INT(tiles, BOSS_TILES_NONE);
    CHECK(m_Backdrop == &next.backdrop);
    CHECK_EQ_INT(m_BackdropTop, 136);
    CHECK_EQ_INT(m_FillTop[0], 208);
    CHECK_EQ_INT(m_FillBottom[0], 399);
    CHECK_EQ_INT(m_FillTop[1], 16);
    CHECK_EQ_INT(m_FillBottom[1], 95);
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
        Reader_OpenBuffer(reader, m_BackdropBytes, m_BackdropSize, path);
    } else {
        Reader_OpenBuffer(reader, m_MaskBytes, m_MaskSize, path);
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
    Palette_Init();
    const PALETTE_STATE before = *g_Palette;
    for (STAGE stage = STAGE_ONE; stage <= STAGE_THREE; stage++) {
        m_LoadStage = stage;
        const uint16_t height = stage == STAGE_ONE ? 128 : 112;
        const uint16_t plane_size = 48 * height;
        memset(m_BackdropBytes, 0, sizeof(m_BackdropBytes));
        M_Word(m_BackdropBytes, 0, plane_size);
        M_Word(m_BackdropBytes, 2, 384);
        M_Word(m_BackdropBytes, 4, height);
        M_Word(m_BackdropBytes, 8, 12);
        m_BackdropBytes[10] = 1;
        for (size_t failure = 0; failure < 4; failure++) {
            m_IntroSize = failure == 0 ? 31 : sizeof(m_IntroBytes);
            m_BackdropSize = failure == 1 ? 16 : 16 + plane_size * 4;
            m_MaskSize = failure == 2 ? 2047 : sizeof(m_MaskBytes);
            BOSS_ASSETS assets;
            const bool success = Result_Ignore(
                Boss_Load(files, stage, &memory.allocator, &assets));
            CHECK(success == (failure == 3));
            if (success) {
                CHECK_EQ_INT(assets.stage, stage);
                CHECK(assets.intro.has_palette);
                CHECK_EQ_INT(assets.intro.palette[0].red, 34);
                CHECK_EQ_INT(assets.intro.palette[0].green, 51);
                CHECK_EQ_INT(assets.intro.palette[0].blue, 17);
                CHECK_EQ_INT(assets.masks.bytes[15][127], 0xa5);
                CHECK_EQ_INT(assets.backdrop.height, height);
                CHECK_EQ_INT(memory.live_blocks, 2);
            } else {
                CHECK(assets.intro.bytes == nullptr);
                CHECK(assets.backdrop.pixels == nullptr);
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
