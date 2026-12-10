#include "tests/test.h"
#include "th05/curve_bullets.h"
#include "th05/display/video.h"

#include "core/base/utils.h"

#include <string.h>

static CURVE_BULLET_SPRITES m_Sprites;
static CURVE_BULLET_SLOTS m_Slots;
static uint8_t m_File[2050];
static bool m_Truncated;

static bool M_Contains(const VFS_SOURCE *source, const char *const path)
{
    return strcmp(path, "ls00.bb") == 0;
}

static RESULT M_Open(
    VFS_SOURCE *source, const char *const path, VFS_MODE mode,
    READER *const out)
{
    const size_t size = m_Truncated ? 2047 : sizeof(m_File);
    Reader_OpenBuffer(out, m_File, size, path);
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
    .name = "authored cels",
};

static uint8_t M_Pixel(const size_t x, const size_t y)
{
    return g_Video->pages[0][y * VIDEO_WIDTH + x];
}

static void M_Begin(const CURVE_BULLET_TEMPLATE *const value)
{
    memset(&m_Sprites, 0, sizeof(m_Sprites));
    for (size_t i = 0; i < CURVE_BULLET_CELS; i++) {
        m_Sprites.bytes[i][0] = 0x80;
    }
    memset(&m_Slots, 0, sizeof(m_Slots));
    m_Slots.template = *value;
    Video_Init(&g_HeapAllocator);
    CurveBullets_Begin(&m_Sprites);
}

static void M_End(void)
{
    CurveBullets_End();
    Video_Shutdown();
}

static bool M_Update(const MATH16_VECTOR player, const uint16_t frame)
{
    bool hit = false;
    CurveBullets_Update(&m_Slots, player, frame, &hit);
    return hit;
}

TEST(load_reads_sixteen_cels_and_fails_on_short_files)
{
    for (size_t i = 0; i < sizeof(m_File); i++) {
        m_File[i] = (uint8_t)(i / 128 + i);
    }
    VFS *const files = Vfs_Create(&g_HeapAllocator);
    Vfs_MountSource(files, "main", &m_Source, 0);
    CURVE_BULLET_SPRITES sprites = {};
    m_Truncated = false;
    CHECK(Result_Ignore(CurveBullets_Load(files, &sprites)));
    CHECK_EQ_INT(sprites.bytes[0][1], 1);
    CHECK_EQ_INT(sprites.bytes[15][127], (uint8_t)(15 + 2047));
    m_Truncated = true;
    CHECK(!Result_Ignore(CurveBullets_Load(files, &sprites)));
    Vfs_Destroy(files);
}

TEST(add_takes_the_first_slot_whose_head_and_trail_are_free)
{
    const CURVE_BULLET_TEMPLATE value = {
        .angle = 64,
        .origin = { 3072, 1024 },
        .color = 0x10b,
        .speed = 48,
    };
    M_Begin(&value);
    m_Slots.heads[0].age = 5;
    m_Slots.heads[1].state = 1;
    CurveBullets_Add(&m_Slots);
    CurveBullets_Add(&m_Slots);
    const CURVE_BULLET_HEAD *const head = &m_Slots.heads[0];
    CHECK_EQ_INT(head->angle, 64);
    CHECK_EQ_INT(head->speed, 48);
    CHECK_EQ_INT(head->velocity.x, 0);
    CHECK_EQ_INT(head->velocity.y, 48);
    CHECK_EQ_INT(head->position.y, 1024);
    CHECK_EQ_INT(head->sprite, 8);
    CHECK_EQ_INT(head->age, 5);
    CHECK_EQ_INT(m_Slots.heads[1].speed, 0);
    CHECK_EQ_INT(m_Slots.heads[2].speed, 48);
    const uint8_t angles[] = { 0, 124, 125, 200 };
    const int16_t sprites[] = { 0, 15, 0, 9 };
    for (size_t i = 0; i < ARRAY_SIZE(angles); i++) {
        m_Slots.template.angle = angles[i];
        CurveBullets_Add(&m_Slots);
        CHECK_EQ_INT(m_Slots.heads[3 + i].sprite, sprites[i]);
    }
    CurveBullets_Add(&m_Slots);
    CHECK_EQ_INT(m_Slots.heads[6].angle, 200);
    CHECK_EQ_INT(m_Slots.heads[1].sprite, 0);
    CHECK(!M_Update((MATH16_VECTOR) { 0, 0 }, 0));
    CHECK_EQ_INT(head->age, 6);
    CHECK_EQ_INT(m_Slots.heads[1].age, 0);
    M_End();
}

TEST(heads_decelerate_to_a_quarter_pixel_then_speed_up_by_frame_parity)
{
    const CURVE_BULLET_TEMPLATE value = {
        .angle = 64,
        .origin = { 3072, 1024 },
        .speed = 6,
    };
    M_Begin(&value);
    CurveBullets_Add(&m_Slots);
    const CURVE_BULLET_HEAD *const head = &m_Slots.heads[0];
    const MATH16_VECTOR player = { 3072, 5000 };
    CHECK(!M_Update(player, 1));
    CHECK_EQ_INT(head->position.y, 1030);
    CHECK_EQ_INT(head->previous.y, 1024);
    CHECK_EQ_INT(head->speed, 5);
    CHECK_EQ_INT(head->velocity.y, 5);
    CHECK(!M_Update(player, 1));
    CHECK_EQ_INT(head->position.y, 1035);
    CHECK_EQ_INT(head->speed, 4);
    CHECK(!M_Update(player, 1));
    CHECK_EQ_INT(head->position.y, 1039);
    CHECK_EQ_INT(head->speed, 6);
    CHECK(!M_Update(player, 0));
    CHECK_EQ_INT(head->position.y, 1045);
    CHECK_EQ_INT(head->speed, 7);
    CHECK_EQ_INT(head->angle, 64);
    M_End();
}

TEST(a_zero_speed_wraps_and_decelerates_on_from_255)
{
    const CURVE_BULLET_TEMPLATE value = {
        .angle = 64,
        .origin = { 3072, 1024 },
    };
    M_Begin(&value);
    CurveBullets_Add(&m_Slots);
    const CURVE_BULLET_HEAD *const head = &m_Slots.heads[0];
    CHECK(!M_Update((MATH16_VECTOR) { 3072, 5000 }, 0));
    CHECK_EQ_INT(head->speed, 255);
    CHECK(!M_Update((MATH16_VECTOR) { 3072, 5000 }, 0));
    CHECK_EQ_INT(head->speed, 254);
    CHECK_EQ_INT(head->position.y, 1024 + 255);
    M_End();
}

TEST(heads_turn_one_step_towards_the_player_or_snap_within_two)
{
    const CURVE_BULLET_TEMPLATE value = {
        .origin = { 3072, 3072 },
        .speed = 32,
    };
    // Each case puts the player straight below, straight above or ahead
    // of the head's next position.
    const uint8_t angles[] = { 0, 0, 2, 254, 3 };
    const MATH16_VECTOR offsets[] = {
        { 0, 1000 }, { 0, -1000 }, { 1000, 0 }, { 1000, 0 }, { 1000, 0 },
    };
    const uint8_t turned[] = { 1, 255, 0, 0, 2 };
    for (size_t i = 0; i < ARRAY_SIZE(angles); i++) {
        M_Begin(&value);
        m_Slots.template.angle = angles[i];
        CurveBullets_Add(&m_Slots);
        const CURVE_BULLET_HEAD *const head = &m_Slots.heads[0];
        const MATH16_VECTOR player = {
            (int16_t)(3072 + head->velocity.x + offsets[i].x),
            (int16_t)(3072 + head->velocity.y + offsets[i].y),
        };
        CHECK(!M_Update(player, 0));
        CHECK_EQ_INT(head->angle, turned[i]);
        CHECK_EQ_INT(head->speed, 31);
        CHECK_EQ_INT(head->velocity.x, 31);
        M_End();
    }
}

TEST(a_wrapped_speed_up_divisor_turns_by_the_whole_quotient)
{
    const CURVE_BULLET_TEMPLATE value = {
        .origin = { 3072, 3072 },
        .speed = 5,
    };
    M_Begin(&value);
    CurveBullets_Add(&m_Slots);
    CURVE_BULLET_HEAD *const head = &m_Slots.heads[0];
    CHECK(!M_Update((MATH16_VECTOR) { 3077, 4000 }, 0));
    CHECK_EQ_INT(head->speed, 4);
    CHECK_EQ_INT(head->angle, 1);
    head->angle = 0;
    head->velocity = (MATH16_VECTOR) { 0, 0 };
    head->speed = 0xdf;
    CHECK(!M_Update((MATH16_VECTOR) { 3077, 2000 }, 1));
    CHECK_EQ_INT(head->speed, 0xe1);
    CHECK_EQ_INT(head->angle, 192);
    CHECK_EQ_INT(head->velocity.x, 0);
    CHECK_EQ_INT(head->velocity.y, -225);
    CHECK_EQ_INT(head->sprite, 8);
    M_End();
}

TEST(trails_hit_within_six_pixels_behind_the_first_node_heads_within_eight)
{
    const CURVE_BULLET_TEMPLATE value = {
        .angle = 64,
        .origin = { 3072, 3072 },
        .speed = 64,
    };
    const MATH16_VECTOR players[] = {
        { 3072, 2976 }, { 3072, 2975 }, { 3168, 3000 }, { 3169, 3000 },
        { 3200, 3136 }, { 3201, 3136 }, { 3072, 3264 }, { 3072, 3265 },
    };
    for (size_t i = 0; i < ARRAY_SIZE(players); i++) {
        M_Begin(&value);
        CurveBullets_Add(&m_Slots);
        CHECK(M_Update(players[i], 0) == (i % 2 == 0));
        M_End();
    }
}

TEST(trails_free_once_their_last_node_leaves_the_playfield)
{
    const CURVE_BULLET_TEMPLATE value = {
        .angle = 64,
        .origin = { 3072, 6100 },
        .speed = 255,
    };
    M_Begin(&value);
    CurveBullets_Add(&m_Slots);
    for (int32_t i = 0; i < 16; i++) {
        CHECK(!M_Update((MATH16_VECTOR) { 0, 0 }, 0));
    }
    CHECK_EQ_INT(m_Slots.heads[0].age, 16);
    const MATH16_VECTOR position = m_Slots.heads[0].position;
    CHECK(!M_Update((MATH16_VECTOR) { 0, 0 }, 0));
    CHECK_EQ_INT(m_Slots.heads[0].age, 17);
    CHECK_EQ_INT(m_Slots.heads[0].position.y, position.y);
    CurveBullets_Add(&m_Slots);
    CHECK_EQ_INT(m_Slots.heads[0].position.y, 6100);
    CHECK_EQ_INT(m_Slots.heads[1].speed, 0);
    M_End();
}

TEST(draw_puts_odd_trail_nodes_and_the_head_in_the_trail_color)
{
    const CURVE_BULLET_TEMPLATE value = {
        .angle = 64,
        .origin = { 3072, 1024 },
        .color = 0x10b,
        .speed = 64,
    };
    M_Begin(&value);
    CurveBullets_Add(&m_Slots);
    CHECK(!M_Update((MATH16_VECTOR) { 0, 0 }, 0));
    CurveBullets_Draw(&m_Slots);
    CHECK_EQ_INT(M_Pixel(208, 64), 11);
    CHECK_EQ_INT(M_Pixel(208, 68), 11);
    CHECK_EQ_INT(M_Pixel(209, 64), 0);
    CHECK_EQ_INT(M_Pixel(208, 65), 0);
    M_End();
    const int16_t ys[] = { -208, -272, 6128, 6144 };
    const int16_t xs[] = { -256, -257, 6384, 6400 };
    for (size_t i = 0; i < ARRAY_SIZE(ys); i++) {
        M_Begin(&value);
        m_Slots.template.origin.y = ys[i];
        CurveBullets_Add(&m_Slots);
        CurveBullets_Draw(&m_Slots);
        CHECK_EQ_INT(M_Pixel(208, 387), i == 0 ? 11 : 0);
        CHECK_EQ_INT(M_Pixel(208, 383), i == 2 ? 11 : 0);
        M_End();
        M_Begin(&value);
        m_Slots.template.origin.x = xs[i];
        CurveBullets_Add(&m_Slots);
        CurveBullets_Draw(&m_Slots);
        CHECK_EQ_INT(M_Pixel(0, 64), i == 0 ? 11 : 0);
        CHECK_EQ_INT(M_Pixel(415, 64), i == 2 ? 11 : 0);
        M_End();
    }
}
