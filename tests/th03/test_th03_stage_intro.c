#include "tests/test.h"
#include "th03/display/palette.h"
#include "th03/display/text.h"
#include "th03/display/video.h"
#include "th03/screens/stage_intro.h"

#include "core/base/arena.h"

#include <string.h>

typedef struct {
    ARENA arena;
    STAGE_INTRO_ASSETS assets;
    GAMEPLAY_ASSETS battle;
    SELECTION_ASSETS portraits;
    SESSION session;
    WAIT_CLOCK clock;
} FIXTURE;

static PI_IMAGE M_Picture(
    ARENA *const arena, const int32_t width, const int32_t height,
    const uint8_t color)
{
    PI_IMAGE image = { .width = width, .height = height };
    image.pixels = Arena_Alloc(arena, (size_t)width * height);
    memset(image.pixels, color, (size_t)width * height);
    image.palette[0] = (GFX_COLOR) { 0x50, 0x60, 0x70, 255 };
    return image;
}

static void M_Init(FIXTURE *const fixture)
{
    memset(fixture, 0, sizeof(*fixture));
    Arena_Init(&fixture->arena, "TH03 stage intro test", 8 * 1024 * 1024);
    Video_Init(Arena_Allocator(&fixture->arena));
    Palette_Init();
    Text_InitRam();
    for (size_t i = 0; i < 6; i++) {
        fixture->assets.backgrounds[i] = M_Picture(
            &fixture->arena, 640, i == 0 ? 400 : 96, (uint8_t)(i + 2));
    }
    fixture->battle.frame = M_Picture(&fixture->arena, 640, 48, 3);
    for (size_t i = 0; i < 5; i++) {
        fixture->assets.enemies[i] = M_Picture(&fixture->arena, 640, 192, 4);
    }
    for (size_t i = 0; i < 18; i++) {
        fixture->battle.shots[i][0] = M_Picture(&fixture->arena, 320, 16, 1);
        fixture->battle.shots[i][1] = M_Picture(&fixture->arena, 320, 128, 2);
    }
    SPRITE_PIXEL *const pixels =
        Arena_AllocZ(&fixture->arena, 192 * 192 * 2 * sizeof(SPRITE_PIXEL));
    pixels[0] = (SPRITE_PIXEL) { .clear = true, .color = 10, .active = true };
    pixels[192 * 192] =
        (SPRITE_PIXEL) { .clear = true, .color = 11, .active = true };
    for (size_t i = 0; i < 9; i++) {
        fixture->portraits.portraits[i] = (SPRITE_BANK) { 192, 192, 2, pixels };
    }
    SPRITE_PIXEL *const numbers =
        Arena_AllocZ(&fixture->arena, 32 * 34 * 10 * sizeof(SPRITE_PIXEL));
    for (uint8_t i = 0; i < 10; i++) {
        numbers[i * 32 * 34] =
            (SPRITE_PIXEL) { .clear = true, .color = 15 - i, .active = true };
    }
    fixture->assets.numbers = (SPRITE_BANK) { 32, 34, 10, numbers };
    TEXT_GLYPH *const glyph = Arena_AllocZ(&fixture->arena, sizeof(TEXT_GLYPH));
    glyph->advance = 8;
    glyph->rows[0] = 0x1000;
    for (size_t i = 0; i < 9; i++) {
        fixture->assets.titles[i] = (FONTS_TEXT) { glyph, 1 };
        fixture->assets.names[i] = (FONTS_TEXT) { glyph, 1 };
    }
    fixture->session.mode = SESSION_STORY;
    fixture->session.paletted[0] = fixture->session.paletted[1] = 1;
}

static void M_Begin(FIXTURE *const fixture)
{
    StageIntro_Begin(
        &fixture->assets, &fixture->battle, &fixture->portraits,
        &fixture->session, &fixture->clock);
}

static STAGE_INTRO_EVENTS M_Edge(
    FIXTURE *const fixture, const INPUT_FRAME input)
{
    Wait_VSync(&fixture->clock);
    return StageIntro_Update(&input);
}

static STAGE_INTRO_EVENTS M_Edges(
    FIXTURE *const fixture, const size_t count, const INPUT_FRAME input)
{
    STAGE_INTRO_EVENTS events = {};
    for (size_t i = 0; i < count; i++) {
        events = M_Edge(fixture, input);
    }
    return events;
}

TEST(background_priority_covers_all_opponents_and_special_stages)
{
    FIXTURE fixture;
    M_Init(&fixture);
    static const uint8_t enemies[9] = { 0, 0, 1, 2, 1, 2, 0, 3, 4 };
    for (uint8_t character = 0; character < 9; character++) {
        for (uint8_t stage = 0; stage < 9; stage++) {
            fixture.session.paletted[1] = character * 2 + 1;
            fixture.session.stage = stage;
            M_Begin(&fixture);
            const uint8_t expected = character == 7 //
                ? 3
                : character == 8 //
                    ? 2
                    : stage == 6 //
                        ? 4
                        : 1;
            CHECK_EQ_INT(g_Video->pages[1][0], expected + 2);
            CHECK_EQ_INT(
                g_Video->pages[0][46 * 640 + 384],
                expected == 1 ? 14 - stage : expected + 2);
            const STAGE_INTRO_EVENTS events =
                M_Edges(&fixture, 151, (INPUT_FRAME) {});
            CHECK(events.complete);
            CHECK_EQ_INT(events.enemy, enemies[character]);
        }
        fixture.session.mode = SESSION_TWO_PLAYER;
        M_Begin(&fixture);
        CHECK_EQ_INT(g_Video->pages[1][0], 7);
        CHECK_EQ_INT(g_Video->pages[0][46 * 640 + 384], 7);
        fixture.session.mode = SESSION_STORY;
    }
    Arena_Free(&fixture.arena);
}

TEST(portrait_palettes_flip_right_without_changing_the_hidden_background)
{
    FIXTURE fixture;
    M_Init(&fixture);
    for (uint8_t first = 0; first < 2; first++) {
        for (uint8_t second = 0; second < 2; second++) {
            fixture.session.paletted[0] = 1 + first;
            fixture.session.paletted[1] = 17 + second;
            M_Begin(&fixture);
            CHECK_EQ_INT(g_Video->visible_page, 0);
            CHECK_EQ_INT(g_Video->drawing_page, 0);
            CHECK_EQ_INT(g_Video->pages[0][96 * 640 + 96], 10 + first);
            CHECK_EQ_INT(g_Video->pages[0][96 * 640 + 543], 10 + second);
            CHECK_EQ_INT(g_Video->pages[1][96 * 640 + 96], 2);
            CHECK_EQ_INT(g_Video->pages[1][0], 4);
            CHECK_EQ_INT(g_Palette->tone, 0);
        }
    }
    Arena_Free(&fixture.arena);
}

TEST(black_in_precedes_hold_and_prepares_both_players_on_the_hidden_page)
{
    FIXTURE fixture;
    M_Init(&fixture);
    fixture.clock.count1 = 900;
    fixture.clock.count2 = 1200;
    fixture.session.stage = 6;
    fixture.session.mode = SESSION_TWO_PLAYER;
    M_Begin(&fixture);
    CHECK(!StageIntro_Update(&(INPUT_FRAME) {}).load_music);
    CHECK(!M_Edges(&fixture, 17, (INPUT_FRAME) {}).load_music);
    CHECK_EQ_INT(fixture.clock.count1, 917);
    const STAGE_INTRO_EVENTS events = M_Edge(&fixture, (INPUT_FRAME) {});
    CHECK(events.load_music);
    CHECK(events.clear_single);
    CHECK_EQ_INT(events.music, MUSIC_DECISIVE);
    CHECK_EQ_INT(g_Palette->tone, 100);
    CHECK_EQ_INT(fixture.clock.count1, 0);
    CHECK_EQ_INT(fixture.clock.count2, 1218);
    CHECK_EQ_INT(g_Video->visible_page, 0);
    CHECK_EQ_INT(g_Video->drawing_page, 1);
    CHECK_EQ_INT(g_Video->pages[1][0], 0);
    for (size_t side = 0; side < 2; side++) {
        CHECK_EQ_INT(g_Video->pages[1][200 * 640 + side * 320], 1);
        CHECK_EQ_INT(g_Video->pages[1][208 * 640 + side * 320], 2);
    }
    CHECK_EQ_INT(g_Video->pages[1][272 * 640], 0);
    CHECK_EQ_INT(g_Video->pages[1][280 * 640], 3);
    CHECK_EQ_INT(g_Video->pages[1][304 * 640], 4);
    CHECK(!StageIntro_Update(&(INPUT_FRAME) {}).load_music);
    CHECK(!StageIntro_Update(&(INPUT_FRAME) {}).clear_single);
    Arena_Free(&fixture.arena);
}

TEST(held_interface_input_skips_only_at_33_and_preserves_the_battle_page)
{
    FIXTURE fixture;
    M_Init(&fixture);
    M_Begin(&fixture);
    M_Edges(&fixture, 18, (INPUT_FRAME) {});
    const INPUT_FRAME held = { .players = { GAME_KEY_SHOT, 0 } };
    CHECK(!M_Edges(&fixture, 32, held).sensed);
    CHECK_EQ_INT(g_Palette->tone, 100);
    CHECK(M_Edge(&fixture, held).sensed);
    CHECK(
        !StageIntro_Update(&(INPUT_FRAME) { .single = GAME_KEY_SHOT }).sensed);
    M_Edges(&fixture, 18, (INPUT_FRAME) {});
    CHECK(!StageIntro_Update(&(INPUT_FRAME) {}).complete);
    CHECK_EQ_INT(g_Video->pages[0][96 * 640 + 96], 0);
    CHECK_EQ_INT(g_Video->pages[1][304 * 640], 4);
    CHECK_EQ_INT(g_Palette->tone, 200);
    CHECK(!M_Edges(&fixture, 17, (INPUT_FRAME) {}).complete);
    CHECK(M_Edge(&fixture, (INPUT_FRAME) {}).complete);
    CHECK_EQ_INT(fixture.clock.edges, 87);
    CHECK_EQ_INT(g_Palette->tone, 100);
    CHECK_EQ_INT(g_Palette->colors[0][0], 0x50);
    CHECK_EQ_INT(g_Video->palette[0].green, 0x66);
    CHECK_EQ_INT(g_Text->cells[0][0].attribute, TEXT_BLACK | TEXT_REVERSE);
    CHECK(StageIntro_Update(&(INPUT_FRAME) {}).complete);
    Arena_Free(&fixture.arena);
}

TEST(timeout_checks_96_before_exiting_at_97_without_an_input_scan)
{
    FIXTURE fixture;
    M_Init(&fixture);
    fixture.session.paletted[1] = 15;
    M_Begin(&fixture);
    const STAGE_INTRO_EVENTS music = M_Edges(&fixture, 18, (INPUT_FRAME) {});
    CHECK_EQ_INT(music.music, MUSIC_CHIYURI);
    CHECK(M_Edges(&fixture, 96, (INPUT_FRAME) {}).sensed);
    CHECK_EQ_INT(g_Palette->tone, 100);
    CHECK(!M_Edge(&fixture, (INPUT_FRAME) {}).sensed);
    CHECK(
        !StageIntro_Update(&(INPUT_FRAME) { .single = GAME_KEY_SHOT }).sensed);
    CHECK(M_Edges(&fixture, 36, (INPUT_FRAME) {}).complete);
    CHECK_EQ_INT(fixture.clock.edges, 151);
    Arena_Free(&fixture.arena);
}

TEST(draws_bold_titles_names_and_the_one_based_stage_number)
{
    FIXTURE fixture;
    M_Init(&fixture);
    M_Begin(&fixture);
    CHECK_EQ_INT(g_Video->pages[0][46 * 640 + 384], 14);
    CHECK_EQ_INT(g_Video->pages[1][46 * 640 + 384], 3);
    for (size_t player = 0; player < 2; player++) {
        const size_t offset = player * 256;
        CHECK_EQ_INT(g_Video->pages[0][292 * 640 + 82 + offset], 15);
        CHECK_EQ_INT(g_Video->pages[0][292 * 640 + 83 + offset], 15);
        CHECK_EQ_INT(g_Video->pages[0][308 * 640 + 130 + offset], 15);
        CHECK_EQ_INT(g_Video->pages[0][308 * 640 + 131 + offset], 15);
        CHECK_EQ_INT(g_Video->pages[0][308 * 640 + 129 + offset], 2);
    }
    fixture.session.stage = 1;
    M_Begin(&fixture);
    CHECK_EQ_INT(g_Video->pages[0][46 * 640 + 384], 13);
    fixture.session.mode = SESSION_TWO_PLAYER;
    M_Begin(&fixture);
    CHECK_EQ_INT(g_Video->pages[0][46 * 640 + 384], 7);
    Arena_Free(&fixture.arena);
}

TEST(hidden_background_draw_keeps_the_winner_and_scene_state_unchanged)
{
    FIXTURE fixture;
    M_Init(&fixture);
    M_Begin(&fixture);
    M_Edges(&fixture, 7, (INPUT_FRAME) {});
    fixture.session.stage = 6;
    fixture.session.paletted[1] = 17;
    Video_AccessPage(0);
    Video_WritePixel(300 * 640 + 100, 0, 9);
    const PALETTE_STATE palette = *g_Palette;
    const WAIT_CLOCK clock = fixture.clock;
    uint8_t *const visible = Arena_Alloc(&fixture.arena, VIDEO_VISIBLE_SIZE);
    memcpy(visible, g_Video->pages[0], VIDEO_VISIBLE_SIZE);
    StageIntro_DrawBackground(&fixture.assets, &fixture.session);
    CHECK_EQ_INT(g_Video->drawing_page, 1);
    CHECK_EQ_INT(g_Video->visible_page, 0);
    CHECK_EQ_INT(g_Video->pages[1][0], 4);
    CHECK_EQ_INT(g_Video->pages[1][300 * 640 + 100], 2);
    CHECK_EQ_INT(memcmp(visible, g_Video->pages[0], VIDEO_VISIBLE_SIZE), 0);
    CHECK_EQ_INT(memcmp(&palette, g_Palette, sizeof(palette)), 0);
    CHECK_EQ_INT(memcmp(&clock, &fixture.clock, sizeof(clock)), 0);
    const STAGE_INTRO_EVENTS music = M_Edges(&fixture, 11, (INPUT_FRAME) {});
    CHECK(music.load_music);
    CHECK_EQ_INT(music.music, MUSIC_DECISIVE);
    const STAGE_INTRO_EVENTS complete =
        M_Edges(&fixture, 133, (INPUT_FRAME) {});
    CHECK(complete.complete);
    CHECK_EQ_INT(complete.enemy, 0);
    CHECK_EQ_INT(fixture.clock.edges, 151);
    Arena_Free(&fixture.arena);
}
