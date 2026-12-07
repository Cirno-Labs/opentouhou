#include "tests/test.h"
#include "tests/test_allocator.h"
#include "th04/audio.h"
#include "th04/background.h"
#include "th04/bomb.h"
#include "th04/display/draw.h"
#include "th04/display/video.h"
#include "th04/effects.h"
#include "th04/items.h"

#include "pc98/zun/palette.h"
#include "pc98/zun/random.h"

static uint8_t m_PatternBytes[93 * 160];
static const PATTERN_BANK m_Patterns = {
    .width = 16,
    .height = 16,
    .count = 93,
    .bytes = m_PatternBytes,
};

static SPRITE_PIXEL m_PicturePixels[384 * 274];
static BOMB_ASSETS m_Assets;
static CHARACTER m_Character;
static unsigned m_Cels[16];
static unsigned m_Boxes;
static unsigned m_Pictures;
static unsigned m_Stars;
static unsigned m_Circles;
static unsigned m_CircleSounds;
static unsigned m_EndSounds;
static unsigned m_PullStops;
static uint8_t m_CircleColor;
static char m_Events[32];
static size_t m_EventCount;
static uint8_t m_MaskBytes[2048];
static uint8_t m_CdgBytes[16 + 13152 * 4];
static unsigned m_OpenCount;
static uint8_t m_MaskColor;

static bool M_Contains(const VFS_SOURCE *source, const char *const path)
{
    return strcmp(path, "bb0.bb") == 0 || strcmp(path, "bb0.cdg") == 0
        || strcmp(path, "bb1.bb") == 0 || strcmp(path, "bb1.cdg") == 0;
}

static RESULT M_Open(
    VFS_SOURCE *source, const char *const path, VFS_MODE mode,
    READER *const out)
{
    CHECK_EQ_INT(path[2], m_Character == CHARACTER_REIMU ? '0' : '1');
    m_OpenCount++;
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

static void M_Event(const char event)
{
    CHECK(m_EventCount + 1 < sizeof(m_Events));
    m_Events[m_EventCount++] = event;
    m_Events[m_EventCount] = 0;
}

void Background_SetMaskColor(const uint8_t color)
{
    m_MaskColor = color;
}

void Background_DrawMask(const TRANSITION_MASKS *const masks, const uint8_t cel)
{
    CHECK(masks == &m_Assets.masks && cel < 16);
    CHECK_EQ_INT(m_MaskColor, m_Character == CHARACTER_REIMU ? 15 : 2);
    m_MaskColor = 255;
    m_Cels[cel]++;
}

void Draw_BoxFill(
    const CLIP *const clip, const int16_t left, const int16_t top,
    const int16_t right, const int16_t bottom, const uint8_t color)
{
    CHECK_EQ_INT(left, 32);
    CHECK_EQ_INT(right, 415);
    CHECK((top == 16 && bottom == 55) || (top == 330 && bottom == 383));
    CHECK_EQ_INT(color, m_Character == CHARACTER_REIMU ? 15 : 1);
    m_Boxes++;
}

void Draw_OpaqueSprite(
    const SPRITE_BANK *const bank, const uint16_t image, const int16_t left,
    const int16_t top)
{
    CHECK(bank == &m_Assets.picture);
    CHECK_EQ_INT(image, 0);
    CHECK_EQ_INT(left, 32);
    CHECK_EQ_INT(top, 56);
    m_Pictures++;
}

void Draw_PackedPatternMask(
    const PATTERN_BANK *const bank, const uint16_t image, const int16_t left,
    const int16_t top, const uint8_t plane, const uint8_t color,
    const bool roll)
{
    CHECK(bank == &m_Patterns);
    CHECK_EQ_INT(image, 92);
    CHECK_EQ_INT(plane, 0);
    CHECK_EQ_INT(color, m_Character == CHARACTER_REIMU ? 14 : 8);
    CHECK(!roll);
    CHECK_EQ_INT(g_Video->scroll, 0);
    m_Stars++;
}

void Effects_SetCircleColor(const uint8_t color)
{
    m_CircleColor = color;
}

void Effects_AddCircle(const MATH16_VECTOR center, const bool growing)
{
    CHECK(growing);
    m_Circles++;
}

void Audio_PlayEffect(const AUDIO_EFFECT id)
{
    CHECK(id == 9 || id == 15);
    if (id == 9) {
        m_CircleSounds++;
    } else {
        m_EndSounds++;
        M_Event('A');
    }
}

void Items_SetPull(const bool active)
{
    CHECK(!active);
    m_PullStops++;
    M_Event('I');
}

static void M_Begin(const CHARACTER character)
{
    m_Character = character;
    memset(&m_Assets, 0, sizeof(m_Assets));
    m_Assets.small_patterns = &m_Patterns;
    m_Assets.picture.width = 384;
    m_Assets.picture.height = 274;
    m_Assets.picture.count = 1;
    m_Assets.picture.layout = CDG_COLORS;
    m_Assets.picture.pixels = m_PicturePixels;
    memset(m_Cels, 0, sizeof(m_Cels));
    m_Boxes = m_Pictures = m_Stars = m_Circles = 0;
    m_CircleSounds = m_EndSounds = m_PullStops = 0;
    m_CircleColor = 13;
    m_EventCount = 0;
    m_Events[0] = 0;
    Random_Init(RANDOM_RING_END_CURSOR);
    Random_Reset();
    Random_Seed(318);
    Random_Fill(RANDOM_FILL_BACKWARD);
    Random_Rewind();
    Video_Init(&g_HeapAllocator);
    Palette_Init(Video_SetDac);
    Palette_SetColor(14, 32, 64, 96);
    Video_ScrollUp(199);
    Bomb_Begin(&m_Assets, character);
}

static void M_End(void)
{
    Bomb_End();
    Bomb_End();
    Video_Shutdown();
}

TEST(both_bombs_keep_source_phases_rng_and_synchronous_scroll)
{
    for (CHARACTER character = CHARACTER_REIMU; character < CHARACTER_COUNT;
         character++) {
        M_Begin(character);
        Bomb_Start();
        CHECK(g_Bomb->active);
        CHECK_EQ_INT(g_Bomb->background, BOMB_BACKGROUND_CAPTURED);
        for (unsigned frame = 0; frame <= 226; frame++) {
            const BOMB_FRAME_RESULT result = Bomb_UpdateAndDraw(frame + 3, 199);
            CHECK_EQ_INT(
                result.scroll,
                frame == 48 //
                    ? BOMB_SCROLL_STOP
                    : frame == 176 //
                        ? BOMB_SCROLL_RESUME
                        : BOMB_SCROLL_KEEP);
            CHECK(
                result.palette_changed
                == ((frame >= 48 && frame <= 80) || frame >= 176));
            if (frame < 48) {
                CHECK_EQ_INT(g_Random->cursor, 0);
                CHECK_EQ_INT(g_Video->scroll, 199);
            } else if (frame < 176) {
                CHECK_EQ_INT(g_Video->scroll, 0);
                CHECK_EQ_INT(g_Palette->colors[14][0], 240);
                CHECK_EQ_INT(g_Palette->colors[14][1], 176);
                CHECK_EQ_INT(g_Palette->colors[14][2], 192);
                CHECK_EQ_INT(g_Bomb->background, BOMB_BACKGROUND_NONE);
            } else {
                CHECK_EQ_INT(g_Video->scroll, frame == 176 ? 0 : 199);
                CHECK_EQ_INT(g_Palette->colors[14][0], 32);
                CHECK_EQ_INT(g_Palette->colors[14][1], 64);
                CHECK_EQ_INT(g_Palette->colors[14][2], 96);
                CHECK_EQ_INT(g_Bomb->background, BOMB_BACKGROUND_CURRENT);
            }
        }
        CHECK(!g_Bomb->active);
        CHECK_EQ_INT(m_Boxes, 256);
        CHECK_EQ_INT(m_Pictures, 128);
        CHECK_EQ_INT(m_Stars, 48 * 128);
        CHECK_EQ_INT(m_Circles, character == CHARACTER_REIMU ? 40 : 20);
        CHECK_EQ_INT(m_CircleSounds, 20);
        CHECK_EQ_INT(m_EndSounds, 1);
        CHECK_EQ_INT(m_PullStops, 1);
        CHECK_EQ_STR(m_Events, "AI");
        CHECK_EQ_INT(m_CircleColor, 13);
        CHECK_EQ_INT(g_Palette->tone, 100);
        for (size_t cel = 0; cel < 16; cel++) {
            CHECK_EQ_INT(m_Cels[cel], cel < 8 ? 4 : 2);
        }
        const uint8_t cursor = g_Random->cursor;
        const BOMB_FRAME_RESULT idle = Bomb_UpdateAndDraw(999, 300);
        CHECK(!idle.palette_changed);
        CHECK_EQ_INT(idle.scroll, BOMB_SCROLL_KEEP);
        CHECK_EQ_INT(g_Random->cursor, cursor);
        CHECK_EQ_INT(g_Video->scroll, 199);
        M_End();
    }
}

TEST(
    stage_reset_cancels_the_bomb_without_consuming_randomness_or_restoring_palette)
{
    M_Begin(CHARACTER_REIMU);
    Bomb_Start();
    for (unsigned frame = 0; frame <= 48; frame++) {
        const BOMB_FRAME_RESULT result = Bomb_UpdateAndDraw(frame, 199);
        CHECK_EQ_INT(
            result.scroll, frame == 48 ? BOMB_SCROLL_STOP : BOMB_SCROLL_KEEP);
    }
    const uint8_t cursor = g_Random->cursor;
    Bomb_ResetStage();
    CHECK(!g_Bomb->active);
    CHECK_EQ_INT(g_Bomb->background, BOMB_BACKGROUND_NONE);
    CHECK_EQ_INT(g_Palette->colors[14][0], 240);
    const BOMB_FRAME_RESULT result = Bomb_UpdateAndDraw(49, 199);
    CHECK(!result.palette_changed);
    CHECK_EQ_INT(g_Random->cursor, cursor);
    Bomb_Start();
    const BOMB_FRAME_RESULT restarted = Bomb_UpdateAndDraw(50, 199);
    CHECK(!restarted.palette_changed);
    CHECK_EQ_INT(m_Cels[0], 5);
    CHECK_EQ_INT(g_Random->cursor, cursor);
    M_End();
}

TEST(loader_selects_character_assets_and_cleans_up_rejected_picture_geometry)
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
    TEST_ALLOCATOR memory;
    TestAllocator_Init(&memory);
    for (CHARACTER character = CHARACTER_REIMU; character < CHARACTER_COUNT;
         character++) {
        m_Character = character;
        m_OpenCount = 0;
        BOMB_ASSETS assets;
        CHECK(Result_Ignore(Bomb_Load(
            files, character, &m_Patterns, &memory.allocator, &assets)));
        CHECK_EQ_INT(m_OpenCount, 2);
        CHECK(assets.small_patterns == &m_Patterns);
        CHECK_EQ_INT(assets.picture.pixels[0].color, 1);
        CHECK_EQ_INT(memory.live_blocks, 1);
        Bomb_Free(&assets, &memory.allocator);
        Bomb_Free(&assets, &memory.allocator);
        CHECK_EQ_INT(memory.live_blocks, 0);
    }
    m_CdgBytes[2] = 192;
    m_CdgBytes[3] = 0;
    m_CdgBytes[4] = 0x24;
    m_CdgBytes[5] = 2;
    m_CdgBytes[8] = 6;
    BOMB_ASSETS assets;
    CHECK(!Result_Ignore(Bomb_Load(
        files, m_Character, &m_Patterns, &memory.allocator, &assets)));
    const BOMB_ASSETS empty = {};
    CHECK_EQ_INT(memcmp(&assets, &empty, sizeof(assets)), 0);
    CHECK_EQ_INT(memory.live_blocks, 0);
    CHECK_EQ_INT(memory.size_errors, 0);
    Vfs_Destroy(files);
}
