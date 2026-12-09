#include "tests/test.h"
#include "tests/th03/fakes/audio.h"
#include "th03/bomb.h"
#include "th03/display/video.h"
#include "th03/effect_pool.h"
#include "th03/input.h"
#include "th03/player.h"

#include "core/base/arena.h"
#include "pc98/zun/palette.h"
#include "pc98/zun/random.h"

static GFX_COLOR m_Colors[16];
static int16_t m_Shifts[2];

static void M_Begin(const uint8_t character)
{
    const uint8_t characters[2] = { character, character };
    Bomb_Init(characters);
    EffectPool_Init();
    Player_Init(characters);
    Random_Reset();
    Random_Seed(0x12345678);
    Player_BeginRound((const uint16_t[2]) { 0, 0 });
    Random_Fill(RANDOM_FILL_BACKWARD);
    const SETTINGS settings = {};
    Settings_Set(&settings);
    Session_Init();
    FakeAudio_Reset();
    memset(m_Shifts, 0, sizeof(m_Shifts));
    for (size_t i = 0; i < 16; i++) {
        m_Colors[i] = (GFX_COLOR) {
            .red = (uint8_t)(i * 15 + 7),
            .green = (uint8_t)(i * 15 + 12),
            .blue = (uint8_t)(i * 15 + 17),
        };
    }
    Palette_Init(Video_SetDac);
    Palette_Import(m_Colors);
}

static void M_Advance(const uint8_t player, const size_t ticks)
{
    for (size_t i = 0; i < ticks; i++) {
        Bomb_Update(player, m_Colors);
    }
}

static BOMB_IMAGES M_Images(ARENA *const arena)
{
    Arena_Create(arena, "Bomb images test", 2 * 1024 * 1024);
    Video_Init(Arena_Allocator(arena));
    PI_IMAGE *const normal = Arena_AllocZ(arena, sizeof(*normal));
    normal->width = 320;
    normal->height = 16;
    normal->pixels = Arena_AllocZ(arena, 320 * 16);
    PI_IMAGE *const extra = Arena_AllocZ(arena, sizeof(*extra));
    extra->width = 320;
    extra->height = 144;
    extra->pixels = Arena_AllocZ(arena, 320 * 144);
    SPRITE_BANK *const portrait = Arena_AllocZ(arena, sizeof(*portrait));
    portrait->width = 288;
    portrait->height = 184;
    portrait->count = 1;
    portrait->pixels = Arena_AllocZ(arena, 288 * 184 * sizeof(SPRITE_PIXEL));
    return (BOMB_IMAGES) { normal, extra, portrait };
}

TEST(all_nine_bombs_expire_on_update_180_and_restore_their_field_color)
{
    for (uint8_t c = 0; c < 9; c++) {
        for (uint8_t p = 0; p < 2; p++) {
            M_Begin(c);
            Bomb_Activate(p);
            M_Advance(p, 1);
            CHECK_EQ_INT(
                FakeAudio_Count(FAKE_AUDIO_PLAY_EFFECT, FAKE_AUDIO_ANY), 1);
            const AUDIO_EFFECT start =
                c == 3 ? AUDIO_EFFECT_ELLEN_BOMB : AUDIO_EFFECT_BOMB;
            CHECK_EQ_INT(FakeAudio_GetValue(FAKE_AUDIO_PLAY_EFFECT, 0), start);
            M_Advance(p, 178);
            CHECK(Bomb_IsActive(p));
            Palette_SetColor(p, 120, 0, 120);
            M_Advance(p, 1);
            CHECK(!Bomb_IsActive(p));
            CHECK_EQ_INT(g_Palette->colors[p][0], m_Colors[p].red);
            CHECK_EQ_INT(g_Palette->colors[p][1], m_Colors[p].green);
            CHECK_EQ_INT(g_Palette->colors[p][2], m_Colors[p].blue);
            CHECK_EQ_INT(g_Random->cursor, c == 1 ? 8 : 0);
        }
    }
}

TEST(yumemi_draw_shows_tone_before_the_next_palette_presentation)
{
    for (uint8_t p = 0; p < 2; p++) {
        ARENA arena;
        const BOMB_IMAGES images = M_Images(&arena);
        M_Begin(CHARACTER_YUMEMI);
        Video_SetMode(VIDEO_200_LINES);
        Palette_SetColor(2, 0x70, 0x30, 0xf0);
        Palette_SetTone(100);
        Bomb_Activate(p);
        M_Advance(p, 104);
        CHECK_EQ_INT(g_Video->palette[2].red, 119);
        Bomb_Draw(p, &images, m_Shifts);
        CHECK_EQ_INT(g_Palette->tone, 140);
        CHECK_EQ_INT(g_Video->palette[2].red, 187);
        CHECK_EQ_INT(g_Video->palette[2].green, 136);
        CHECK_EQ_INT(g_Video->palette[2].blue, 255);
        M_Advance(p, 1);
        Bomb_Draw(p, &images, m_Shifts);
        CHECK_EQ_INT(g_Palette->tone, 60);
        CHECK_EQ_INT(g_Video->palette[2].red, 68);
        CHECK_EQ_INT(g_Video->palette[2].green, 17);
        CHECK_EQ_INT(g_Video->palette[2].blue, 153);
        M_Advance(p, 39);
        Palette_SetColor(p, 0x20, 0x40, 0x60);
        Bomb_Draw(p, &images, m_Shifts);
        CHECK_EQ_INT(g_Palette->tone, 100);
        CHECK_EQ_INT(g_Video->palette[p].red, 34);
        CHECK_EQ_INT(g_Video->palette[p].green, 68);
        CHECK_EQ_INT(g_Video->palette[p].blue, 102);
        CHECK_EQ_INT(g_Palette->colors[p][0], 127);
        CHECK_EQ_INT(g_Palette->colors[p][1], 127);
        CHECK_EQ_INT(g_Palette->colors[p][2], 127);
        Arena_Free(&arena);
    }
}

TEST(the_activation_draw_precedes_initialization_and_keeps_a_reused_frame)
{
    ARENA arena;
    const BOMB_IMAGES images = M_Images(&arena);
    M_Begin(0);
    Bomb_Activate(0);
    Bomb_Draw(0, &images, m_Shifts);
    CHECK_EQ_INT(g_Random->cursor, 2);
    M_Advance(0, 180);
    Bomb_Activate(0);
    Bomb_Draw(0, &images, m_Shifts);
    CHECK_EQ_INT(g_Random->cursor, 2);
    CHECK_EQ_INT(g_Palette->colors[0][0], 95);
    M_Advance(0, 1);
    Bomb_Draw(0, &images, m_Shifts);
    CHECK_EQ_INT(g_Random->cursor, 4);
    CHECK_EQ_INT(FakeAudio_Count(FAKE_AUDIO_PLAY_EFFECT, FAKE_AUDIO_ANY), 2);
    Arena_Free(&arena);
}

static bool M_Request(const uint8_t player, const int16_t shift)
{
    const PLAYER_INPUT input = {
        .palette_tone = 100,
        .foreground_shift = shift,
    };
    return Player_Update(player, GAME_KEY_BOMB, &input).damage_all;
}

TEST(bomb_and_hyper_requests_preserve_stock_guards_and_skill_penalties)
{
    for (uint8_t p = 0; p < 2; p++) {
        M_Begin(0);
        CHECK(Result_Ignore(Session_BeginVersus(1)));
        CHECK(!M_Request(p, 0));
        CHECK(Bomb_IsActive(p));
        CHECK(!M_Request(p, 0));
        CHECK_EQ_INT(g_Session->skill, p == 0 ? 69 : 70);
        M_Advance(p, 180);
        CHECK(!M_Request(p, 0));
        CHECK(Bomb_IsActive(p));
        M_Advance(p, 180);
        CHECK(!M_Request(p, 0));
        CHECK(!Bomb_IsActive(p));
        for (size_t i = 0; i < 16; i++) {
            Player_AddGauge(p, 255);
        }
        CHECK(M_Request(p, 6));
        CHECK_EQ_INT(
            FakeAudio_GetValue(
                FAKE_AUDIO_PLAY_EFFECT,
                FakeAudio_Count(FAKE_AUDIO_PLAY_EFFECT, FAKE_AUDIO_ANY) - 1),
            AUDIO_EFFECT_BURST);
        CHECK(!M_Request(p, 0));
        CHECK_EQ_INT(g_Session->skill, p == 0 ? 67 : 70);
        CHECK(!Bomb_IsActive(p));
    }
}

TEST(draw_skipping_keeps_render_randomness_out_of_controller_updates)
{
    ARENA arena;
    const BOMB_IMAGES images = M_Images(&arena);
    const uint8_t draws[9] = { 0, 8, 2, 0, 0, 0, 1, 4, 0 };
    for (uint8_t c = 0; c < 9; c++) {
        M_Begin(c);
        Bomb_Activate(0);
        M_Advance(0, 64);
        Bomb_Draw(0, &images, m_Shifts);
        CHECK_EQ_INT(g_Random->cursor, draws[c]);
    }
    Arena_Free(&arena);
}

TEST(player_round_entry_does_not_reset_the_independent_bomb_controller)
{
    M_Begin(1);
    Bomb_Activate(0);
    M_Advance(0, 170);
    Player_BeginRound((const uint16_t[2]) { 0, 0 });
    CHECK(Bomb_IsActive(0));
    M_Advance(0, 9);
    CHECK(Bomb_IsActive(0));
    M_Advance(0, 1);
    CHECK(!Bomb_IsActive(0));
}
