#include "tests/test.h"
#include "th05/audio.h"
#include "th05/background.h"
#include "th05/bomb.h"
#include "th05/bullet_pool.h"
#include "th05/display/draw.h"
#include "th05/display/video.h"
#include "th05/effect_pool.h"
#include "th05/item_pool.h"
#include "th05/shot_pool.h"
#include "th05/spark_pool.h"

#include "core/base/arena.h"
#include "pc98/zun/palette.h"
#include "pc98/zun/random.h"

#include <stdio.h>
#include <string.h>

// The first global pattern of the test bank, which covers the shape.
#define FIRST 170

typedef struct {
    int16_t left;
    int16_t top;
    uint8_t color;
} DRAWN;

static uint8_t m_PatternBytes[10 * 160];
static const BFNT_PATTERN_BANK m_Patterns = {
    .width = 16,
    .height = 16,
    .count = 10,
    .bytes = m_PatternBytes,
};

static SPRITE_PIXEL m_PicturePixels[16];
static BOMB_ASSETS m_Assets;
static CHARACTER m_Character;
static ITEM_POOL m_ItemPool;
const ITEM_POOL *const g_ItemPool = &m_ItemPool;

static unsigned m_Cels[16];
static unsigned m_Pictures;
static unsigned m_Backdrops;
static unsigned m_Bands;
static unsigned m_Edges;
static unsigned m_LaserBoxes;
static unsigned m_Rings;
static unsigned m_Discs;
static unsigned m_Shapes;
static unsigned m_Circles;
static unsigned m_Blasts;
static unsigned m_Volleys;
static unsigned m_BombSounds;
static unsigned m_Dreams;
static unsigned m_Blocks;
static unsigned m_Sparks;
static uint8_t m_ClearTime;
static uint8_t m_CircleColor;
static uint8_t m_MaskColor;
static bool m_Pulling;
static MATH16_VECTOR m_Player;
static DRAWN m_Drawn[64];
static size_t m_DrawnCount;
static MATH16_VECTOR m_CircleCenters[8];
static size_t m_CircleCount;
static uint8_t m_MaskBytes[2048];
static uint8_t m_CdgBytes[16 + 13152 * 4];
static char m_Opened[4][16];
static size_t m_OpenCount;

static void M_Record(const int16_t left, const int16_t top, const uint8_t color)
{
    if (m_DrawnCount < ARRAY_SIZE(m_Drawn)) {
        m_Drawn[m_DrawnCount] = (DRAWN) { left, top, color };
    }
    m_DrawnCount++;
}

static bool M_Contains(const VFS_SOURCE *source, const char *const path)
{
    return strncmp(path, "bb", 2) == 0;
}

static RESULT M_Open(
    VFS_SOURCE *source, const char *const path, VFS_MODE mode,
    READER *const out)
{
    CHECK(m_OpenCount < ARRAY_SIZE(m_Opened));
    snprintf(m_Opened[m_OpenCount++], sizeof(m_Opened[0]), "%s", path);
    if (strstr(path, ".cdg") != nullptr) {
        Reader_OpenBuffer(out, m_CdgBytes, sizeof(m_CdgBytes), path);
    } else {
        Reader_OpenBuffer(out, m_MaskBytes, sizeof(m_MaskBytes), path);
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
    .name = "authored bomb data",
};

void Background_SetMaskColor(const uint8_t color)
{
    m_MaskColor = color;
}

void Background_DrawMask(const TRANSITION_MASKS *const masks, const uint8_t cel)
{
    CHECK(masks == &m_Assets.masks && cel < 16);
    CHECK_EQ_INT(m_MaskColor, 15);
    m_Cels[cel]++;
}

void BulletPool_SetClearTime(const uint8_t frames)
{
    m_ClearTime = frames;
}

void ShotPool_BlockFiring(void)
{
    m_Blocks++;
}

void SparkPool_AddCircle(
    const MATH16_VECTOR center, const int16_t radius, const uint16_t count)
{
    CHECK_EQ_INT(center.x, m_Player.x);
    CHECK_EQ_INT(center.y, m_Player.y);
    CHECK_EQ_INT(radius, 192);
    CHECK_EQ_INT(count, 24);
    m_Sparks++;
}

void Draw_OpaqueSprite(
    const SPRITE_BANK *const bank, const uint16_t image, const int16_t left,
    const int16_t top)
{
    static const int16_t lefts[CHARACTER_COUNT] = { 80, 112, 64, 96 };
    CHECK(bank == &m_Assets.picture);
    CHECK_EQ_INT(image, 0);
    CHECK_EQ_INT(left, lefts[m_Character]);
    CHECK_EQ_INT(top, m_Character == CHARACTER_MIMA ? 64 : 16);
    m_Pictures++;
}

void Draw_BoxFill(
    const CLIP *const clip, const int16_t left, const int16_t top,
    const int16_t right, const int16_t bottom, const uint8_t color)
{
    if (clip->left == 0) {
        m_Backdrops++;
        return;
    }
    CHECK_EQ_INT(clip->left, 32);
    CHECK_EQ_INT(clip->bottom, 383);
    if (m_Character == CHARACTER_MIMA) {
        CHECK_EQ_INT(left, right);
        m_Edges++;
        return;
    }
    CHECK_EQ_INT(top, 16);
    M_Record(left, bottom, color);
    M_Record(right, bottom, color);
    m_LaserBoxes++;
}

void Draw_Band(const int16_t top, const uint8_t color)
{
    CHECK(top == 16 || top == 336);
    CHECK_EQ_INT(color, 1);
    m_Bands++;
}

void Draw_Circle(
    const CLIP *const clip, const MATH16_VECTOR center, const uint16_t radius,
    const uint8_t color)
{
    CHECK_EQ_INT(clip->left, 32);
    CHECK_EQ_INT(center.x, 224);
    CHECK_EQ_INT(center.y, 117);
    CHECK_EQ_INT(color, 15);
    M_Record(0, (int16_t)radius, color);
    m_Rings++;
}

void Draw_CircleFill(
    const MATH16_VECTOR center, const uint16_t radius, const uint8_t color)
{
    CHECK_EQ_INT(color, 15);
    M_Record(center.x, center.y, (uint8_t)radius);
    m_Discs++;
}

void Draw_PackedPatternErase(
    const BFNT_PATTERN_BANK *const bank, const uint16_t image,
    const int16_t left, const int16_t top, const uint8_t plane,
    const uint8_t planes, const bool roll)
{
    CHECK(bank == &m_Patterns);
    CHECK_EQ_INT(image, BOMB_SHAPE_PATTERN - FIRST);
    CHECK_EQ_INT(plane, 0);
    CHECK(roll);
    M_Record(left, top, planes);
    m_Shapes++;
}

void Draw_PackedPatternMask(
    const BFNT_PATTERN_BANK *const bank, const uint16_t image,
    const int16_t left, const int16_t top, const uint8_t plane,
    const uint8_t color, const bool roll)
{
    CHECK(bank == &m_Patterns);
    CHECK_EQ_INT(image, BOMB_SHAPE_PATTERN - FIRST);
    CHECK_EQ_INT(plane, 0);
    CHECK_EQ_INT(color, 15);
    CHECK(roll);
    M_Record(left, top, color);
    m_Shapes++;
}

void EffectPool_SetCircleColor(const uint8_t color)
{
    m_CircleColor = color;
}

void EffectPool_AddCircle(const MATH16_VECTOR center, const bool growing)
{
    CHECK(growing);
    if (m_CircleCount < ARRAY_SIZE(m_CircleCenters)) {
        m_CircleCenters[m_CircleCount] = center;
    }
    m_CircleCount++;
    m_Circles++;
}

void Audio_PlayEffect(const AUDIO_EFFECT id)
{
    if (id == AUDIO_EFFECT_BLAST) {
        m_Blasts++;
    } else if (id == AUDIO_EFFECT_VOLLEY) {
        m_Volleys++;
    } else {
        CHECK_EQ_INT(id, AUDIO_EFFECT_BOMB);
        m_BombSounds++;
    }
}

void ItemPool_SetPull(const bool active)
{
    m_Pulling = active;
}

void ItemPool_SetDream(const uint8_t dream)
{
    m_ItemPool.dream = dream;
    m_Dreams++;
}

static void M_Begin(const CHARACTER character)
{
    m_Character = character;
    memset(&m_Assets, 0, sizeof(m_Assets));
    m_Assets.patterns = &m_Patterns;
    m_Assets.first = FIRST;
    m_Assets.picture.width = 4;
    m_Assets.picture.height = 4;
    m_Assets.picture.count = 1;
    m_Assets.picture.layout = CDG_COLORS;
    m_Assets.picture.pixels = m_PicturePixels;
    memset(m_Cels, 0, sizeof(m_Cels));
    m_Pictures = m_Backdrops = m_Bands = m_Edges = m_LaserBoxes = 0;
    m_Rings = m_Discs = m_Shapes = m_Circles = 0;
    m_Blasts = m_Volleys = m_BombSounds = m_Dreams = m_Blocks = 0;
    m_Sparks = 0;
    m_ClearTime = 0;
    m_CircleColor = 13;
    m_Pulling = false;
    m_ItemPool.dream = 100;
    m_Player.x = 100 * 16;
    m_Player.y = 200 * 16;
    Random_Init(RANDOM_RING_END_CURSOR);
    Random_Reset();
    Random_Seed(318);
    Random_Fill(RANDOM_FILL_BACKWARD);
    Random_Rewind();
    Video_Init(&g_HeapAllocator);
    Palette_Bind(Video_SetDac);
    Video_ScrollUp(199);
    Bomb_Begin(&m_Assets, character);
}

static void M_End(void)
{
    Bomb_End();
    Video_Shutdown();
}

static BOMB_FRAME_RESULT M_Frame(const uint8_t boss_phase)
{
    m_DrawnCount = 0;
    m_CircleCount = 0;
    const uint16_t stage_frame = (uint16_t)(g_Bomb->frame + 1);
    return Bomb_UpdateAndDraw(stage_frame, 199, m_Player, boss_phase);
}

typedef struct {
    uint8_t invincibility;
    uint8_t clear_time;
    uint8_t stop;
    uint8_t fade;
    uint8_t end;
    uint8_t scroll;
    unsigned pictures;
    unsigned dreams;
} PHASES;

// The frames of player_bomb() and of each bomb_*() control function.
static const PHASES m_Phases[CHARACTER_COUNT] = {
    [CHARACTER_REIMU] = { 192, 192, 32, 128, 160, 130, 96, 48 },
    [CHARACTER_MARISA] = { 160, 128, 2, 80, 96, 82, 80, 40 },
    [CHARACTER_MIMA] = { 144, 96, 2, 64, 80, 66, 64, 32 },
    [CHARACTER_YUUKA] = { 224, 192, 32, 160, 192, 161, 128, 64 },
};

TEST(every_bomb_runs_its_phases_and_restores_the_scroll)
{
    for (CHARACTER character = CHARACTER_REIMU; character < CHARACTER_COUNT;
         character++) {
        const PHASES *const phases = &m_Phases[character];
        M_Begin(character);
        Bomb_ResetStage(2);
        CHECK_EQ_INT(Bomb_Start(), phases->invincibility);
        CHECK_EQ_INT(m_ClearTime, phases->clear_time);
        CHECK_EQ_INT(m_BombSounds, 1);
        CHECK(m_Pulling);
        CHECK(g_Bomb->active);
        CHECK_EQ_INT(g_Bomb->background, BOMB_BACKGROUND_CAPTURED);
        for (unsigned frame = 0; frame <= phases->end; frame++) {
            CHECK_EQ_INT(g_Bomb->frame, frame);
            const BOMB_FRAME_RESULT result = M_Frame(0);
            BOMB_SCROLL_CHANGE scroll = BOMB_SCROLL_KEEP;
            if (frame == phases->stop) {
                scroll = BOMB_SCROLL_STOP;
            } else if (frame == phases->fade) {
                scroll = BOMB_SCROLL_RESUME;
            }
            CHECK_EQ_INT(result.scroll, scroll);
            if (frame < phases->stop) {
                CHECK_EQ_INT(g_Video->scroll, 199);
                CHECK_EQ_INT(g_Bomb->background, BOMB_BACKGROUND_CAPTURED);
            } else if (frame < phases->fade) {
                CHECK_EQ_INT(g_Video->scroll, 0);
                CHECK_EQ_INT(g_Bomb->background, BOMB_BACKGROUND_NONE);
                CHECK(m_Pulling);
            } else if (frame < phases->end) {
                CHECK_EQ_INT(g_Video->scroll, frame < phases->scroll ? 0 : 199);
                CHECK_EQ_INT(g_Bomb->background, BOMB_BACKGROUND_CURRENT);
                CHECK_EQ_INT(
                    g_Palette->tone,
                    192 - (frame - phases->fade) * (phases->stop == 2 ? 6 : 3));
                CHECK(result.palette_changed);
                CHECK(!m_Pulling);
            }
        }
        CHECK(!g_Bomb->active);
        CHECK_EQ_INT(g_Palette->tone, 100);
        CHECK_EQ_INT(m_Pictures, phases->pictures);
        CHECK_EQ_INT(m_Dreams, phases->dreams);
        CHECK_EQ_INT(m_ItemPool.dream, 100 - phases->dreams);
        for (size_t cel = 0; cel < 16; cel++) {
            CHECK_EQ_INT(m_Cels[cel], phases->stop == 32 ? 2 : 0);
        }
        const uint8_t cursor = g_Random->cursor;
        const BOMB_FRAME_RESULT idle = M_Frame(0);
        CHECK(!idle.palette_changed);
        CHECK_EQ_INT(idle.scroll, BOMB_SCROLL_KEEP);
        CHECK_EQ_INT(g_Random->cursor, cursor);
        M_End();
    }
}

TEST(stage_six_keeps_the_scroll_stopped_and_bosses_slow_the_dream_drain)
{
    M_Begin(CHARACTER_MARISA);
    Bomb_ResetStage(5);
    m_ItemPool.dream = 30;
    Bomb_Start();
    for (unsigned frame = 0; frame <= 96; frame++) {
        const BOMB_FRAME_RESULT result = M_Frame(3);
        CHECK_EQ_INT(
            result.scroll, frame == 2 ? BOMB_SCROLL_STOP : BOMB_SCROLL_KEEP);
    }
    CHECK_EQ_INT(g_Video->scroll, 0);
    // Frames 2, 6, ..., 78 drain while a boss fights, down to 1.
    CHECK_EQ_INT(m_Dreams, 20);
    CHECK_EQ_INT(m_ItemPool.dream, 10);
    M_End();
}

TEST(stage_reset_cancels_the_bomb_without_restoring_anything)
{
    M_Begin(CHARACTER_REIMU);
    Bomb_Start();
    for (unsigned frame = 0; frame <= 40; frame++) {
        M_Frame(0);
    }
    const uint8_t cursor = g_Random->cursor;
    Bomb_ResetStage(0);
    CHECK(!g_Bomb->active);
    CHECK_EQ_INT(g_Bomb->background, BOMB_BACKGROUND_NONE);
    CHECK(!M_Frame(0).palette_changed);
    CHECK_EQ_INT(g_Video->scroll, 0);
    CHECK_EQ_INT(g_Random->cursor, cursor);
    M_End();
}

// The stars' screen pixels, as reimu_stars_update_and_render() divides.
static void M_CheckStar(
    const DRAWN *const drawn, const MATH16_VECTOR position,
    const uint8_t planes)
{
    CHECK_EQ_INT(drawn->left, position.x / 16);
    CHECK_EQ_INT(drawn->top, position.y / 16);
    CHECK_EQ_INT(drawn->color, planes);
}

TEST(reimu_stars_start_with_the_original_broken_trails)
{
    M_Begin(CHARACTER_REIMU);
    Bomb_Start();
    while (g_Bomb->frame < 32) {
        M_Frame(0);
    }
    RANDOM_STATE random = *g_Random;
    MATH16_VECTOR heads[6];
    MATH16_VECTOR velocities[6];
    for (size_t i = 0; i < 6; i++) {
        heads[i].x = (int16_t)(512 + RandomState_RingU16(&random) % 5120);
        heads[i].y = (int16_t)(RandomState_RingU16(&random) % 5888);
        const int16_t speed =
            (int16_t)(160 + (RandomState_RingU16(&random) & 127));
        const uint8_t offset =
            (uint8_t)(RandomState_RingU16(&random) % 48 - 24);
        velocities[i] = Math16_ToVector(speed, (uint8_t)(0x40 + offset));
    }
    // Which head the copies leave in nodes 6, 4 and 2 after the shift;
    // -1 is a node they never reach. Head 2 holds head 3's position and
    // head 3 head 5's, with their own velocities.
    static const int8_t nodes[6][3] = {
        { 1, 0, 0 },  { 3, 2, 2 },    { 5, 4, 4 },
        { -1, 5, 5 }, { -1, -1, -1 }, { -1, -1, -1 },
    };
    static const uint8_t starts[6] = { 0, 1, 3, 5, 4, 5 };
    M_Frame(0);
    CHECK_EQ_INT(m_DrawnCount, 24);
    const MATH16_VECTOR zero = {};
    for (size_t i = 0; i < 6; i++) {
        for (size_t k = 0; k < 3; k++) {
            const int8_t head = nodes[i][k];
            M_CheckStar(&m_Drawn[i * 4 + k], head < 0 ? zero : heads[head], 6);
        }
        const MATH16_VECTOR moved = {
            (int16_t)(heads[starts[i]].x + velocities[i].x),
            (int16_t)(heads[starts[i]].y + velocities[i].y),
        };
        M_CheckStar(&m_Drawn[i * 4 + 3], moved, 7);
    }
    // Stage frame 33 picks trail 1, which drops its circle at node 22,
    // still head 5's copy, 16 pixels down.
    CHECK_EQ_INT(m_CircleCount, 1);
    CHECK_EQ_INT(m_CircleCenters[0].x, heads[5].x);
    CHECK_EQ_INT(m_CircleCenters[0].y, heads[5].y + 256);
    CHECK_EQ_INT(m_CircleColor, 9);
    M_End();
}

TEST(reimu_last_trail_drops_its_circle_at_the_stray_node)
{
    M_Begin(CHARACTER_REIMU);
    Bomb_SetStrayNode((MATH16_VECTOR) { 0x1200, 0x0101 });
    Bomb_Start();
    while (g_Bomb->frame < 36) {
        M_Frame(0);
    }
    // Stage frame 37 picks trail 5.
    M_Frame(0);
    CHECK_EQ_INT(m_CircleCount, 1);
    CHECK_EQ_INT(m_CircleCenters[0].x, 0x1200);
    CHECK_EQ_INT(m_CircleCenters[0].y, 0x0201);
    while (g_Bomb->active) {
        M_Frame(0);
    }
    // Stage frames 33..113 with a remainder below 6 modulo 8, and blasts on
    // frames 67, 71, ..., 111.
    CHECK_EQ_INT(m_Circles, 61);
    CHECK_EQ_INT(m_Blasts, 12);
    CHECK_EQ_INT(m_Shapes, 96 * 24);
    CHECK_EQ_INT(m_CircleColor, 9);
    M_End();
}

TEST(marisa_fires_lasers_from_the_player_and_blocks_her_shots)
{
    M_Begin(CHARACTER_MARISA);
    Bomb_Start();
    while (g_Bomb->frame < 16) {
        CHECK(M_Frame(0).palette_changed);
        CHECK_EQ_INT(g_Palette->tone, 196 - (g_Bomb->frame - 1) * 6);
    }
    CHECK(M_Frame(0).palette_changed);
    CHECK_EQ_INT(g_Palette->tone, 170);
    // Three nested columns up from the player's screen pixel 132, 216, and
    // a disc of radius 24.
    CHECK_EQ_INT(m_DrawnCount, 7);
    static const DRAWN columns[6] = {
        { 120, 216, 8 }, { 144, 216, 8 },  { 121, 216, 9 },
        { 143, 216, 9 }, { 122, 216, 15 }, { 142, 216, 15 },
    };
    for (size_t i = 0; i < 6; i++) {
        CHECK_EQ_INT(m_Drawn[i].left, columns[i].left);
        CHECK_EQ_INT(m_Drawn[i].top, columns[i].top);
        CHECK_EQ_INT(m_Drawn[i].color, columns[i].color);
    }
    CHECK_EQ_INT(m_Drawn[6].left, 132);
    CHECK_EQ_INT(m_Drawn[6].top, 216);
    CHECK_EQ_INT(m_Drawn[6].color, 24);
    CHECK(!M_Frame(0).palette_changed);
    CHECK_EQ_INT(g_Palette->tone, 100);
    CHECK_EQ_INT(m_Drawn[6].color, 23);
    while (g_Bomb->active) {
        M_Frame(0);
    }
    // Lasers on frames 16, 20, ..., 76 last 21 frames, cut at frame 80.
    CHECK_EQ_INT(m_Sparks, 16);
    CHECK_EQ_INT(m_Discs, 11 * 21 + 20 + 16 + 12 + 8 + 4);
    CHECK_EQ_INT(m_LaserBoxes, 3 * m_Discs);
    CHECK_EQ_INT(m_Volleys, 17);
    CHECK_EQ_INT(m_Blocks, 64);
    CHECK_EQ_INT(m_Backdrops, 2 * 80);
    M_End();
}

TEST(mima_draws_stale_circles_before_clearing_them)
{
    M_Begin(CHARACTER_MIMA);
    Bomb_Start();
    M_Frame(0);
    // Frame 0 seeds slot 4; the seven zeroed slots draw as points.
    CHECK_EQ_INT(m_Discs, 8);
    for (size_t i = 0; i < 8; i++) {
        if (i == 4) {
            CHECK_EQ_INT(m_Drawn[i].color, 128);
            continue;
        }
        CHECK_EQ_INT(m_Drawn[i].left, 224);
        CHECK_EQ_INT(m_Drawn[i].top, 117);
        CHECK_EQ_INT(m_Drawn[i].color, 0);
    }
    CHECK_EQ_INT(m_Drawn[8].top, 224);
    M_Frame(0);
    CHECK_EQ_INT(m_Discs, 8);
    CHECK_EQ_INT(m_Drawn[0].top, 223);
    CHECK_EQ_INT(g_Palette->tone, 101);
    while (g_Bomb->active) {
        M_Frame(0);
    }
    // Seeds on frames 4..48 draw 16 times, those on 52, 56 and 60 until
    // frame 63.
    CHECK_EQ_INT(m_Discs, 8 + 12 * 16 + 12 + 8 + 4);
    CHECK_EQ_INT(m_Rings, 64);
    CHECK_EQ_INT(m_Bands, 2 * 64);
    CHECK_EQ_INT(m_Edges, 8 * 64);
    CHECK_EQ_INT(m_Backdrops, 4 * 64);
    // The next bomb draws the three discs still alive, then its seed.
    Bomb_Start();
    M_Frame(0);
    CHECK_EQ_INT(m_DrawnCount, 5);
    CHECK_EQ_INT(m_Drawn[0].color, 32);
    CHECK_EQ_INT(m_Drawn[1].color, 64);
    CHECK_EQ_INT(m_Drawn[2].color, 96);
    CHECK_EQ_INT(m_Drawn[3].color, 128);
    M_End();
}

TEST(yuuka_spins_her_ring_and_flashes)
{
    M_Begin(CHARACTER_YUUKA);
    Bomb_Start();
    while (g_Bomb->frame < 32) {
        M_Frame(0);
    }
    M_Frame(0);
    CHECK_EQ_INT(m_DrawnCount, 16);
    CHECK_EQ_INT(m_Drawn[0].left, 208);
    CHECK_EQ_INT(m_Drawn[0].top, 160);
    CHECK_EQ_INT(m_Drawn[4].left, 192);
    CHECK_EQ_INT(m_Drawn[4].top, 176);
    M_Frame(0);
    CHECK_EQ_INT(m_Drawn[0].left, Math16_PolarX(192, 18, 2));
    CHECK_EQ_INT(m_Drawn[0].top, Math16_PolarY(160, 18, 2));
    while (g_Bomb->frame <= 68) {
        M_Frame(0);
    }
    CHECK_EQ_INT(g_Palette->tone, 150);
    M_Frame(0);
    CHECK_EQ_INT(g_Palette->tone, 150);
    M_Frame(0);
    CHECK_EQ_INT(g_Palette->tone, 100);
    while (g_Bomb->active) {
        M_Frame(0);
    }
    // Frames 68, 72, ..., 156.
    CHECK_EQ_INT(m_Blasts, 23);
    CHECK_EQ_INT(m_CircleColor, 9);
    CHECK_EQ_INT(m_Backdrops, 2 * 128);
    M_End();
}

TEST(loader_opens_each_character_files)
{
    memset(m_CdgBytes, 0, sizeof(m_CdgBytes));
    m_CdgBytes[0] = 0x60;
    m_CdgBytes[1] = 0x33;
    m_CdgBytes[2] = 0x80;
    m_CdgBytes[3] = 1;
    m_CdgBytes[4] = 0x12;
    m_CdgBytes[5] = 1;
    m_CdgBytes[8] = 12;
    m_CdgBytes[10] = 1;
    m_CdgBytes[16 + 273 * 48] = 0x80;
    VFS *const files = Vfs_Create(&g_HeapAllocator);
    Vfs_MountSource(files, "main", &m_Source, 0);
    ARENA memory;
    Arena_Create(&memory, "TH05 test", 64 * 1024 * 1024);
    static const char *const names[CHARACTER_COUNT][2] = {
        { "bb0.bb", "bb0.cdg" },
        { "bb1.bb", "bb1.cdg" },
        { "bb2.bb", "bb2.cdg" },
        { "bb3.bb", "bb3.cdg" },
    };
    for (CHARACTER character = CHARACTER_REIMU; character < CHARACTER_COUNT;
         character++) {
        m_OpenCount = 0;
        BOMB_ASSETS assets;
        CHECK(Result_Ignore(Bomb_Load(
            files, character, &m_Patterns, FIRST, Arena_Allocator(&memory),
            &assets)));
        CHECK_EQ_INT(m_OpenCount, 2);
        CHECK_EQ_STR(m_Opened[0], names[character][0]);
        CHECK_EQ_STR(m_Opened[1], names[character][1]);
        CHECK(assets.patterns == &m_Patterns);
        CHECK_EQ_INT(assets.first, FIRST);
        CHECK_EQ_INT(assets.picture.pixels[0].color, 1);
    }
    BOMB_ASSETS assets;
    CHECK(!Result_Ignore(Bomb_Load(
        files, CHARACTER_COUNT, &m_Patterns, FIRST, Arena_Allocator(&memory),
        &assets)));
    Vfs_Destroy(files);
    Arena_Free(&memory);
}
