#include "tests/test.h"
#include "tests/th03/fakes/audio.h"
#include "tests/th03/fakes/fake.h"
#include "tests/th03/fakes/input.h"
#include "tests/th03/fakes/program.h"
#include "tests/th03/fakes/scene.h"
#include "th03/display/text.h"
#include "th03/display/video.h"
#include "th03/scenes/stage_intro.h"

#include "core/base/arena.h"
#include "pc98/zun/palette.h"

#include <string.h>

typedef struct {
    ARENA arena;
} FIXTURE;

// Returns how many songs were loaded.
static size_t M_Loads(void)
{
    return FakeAudio_Count(FAKE_AUDIO_LOAD_SONG, FAKE_AUDIO_ANY);
}

// Returns the song loaded last.
static int16_t M_Song(void)
{
    return FakeAudio_GetValue(FAKE_AUDIO_LOAD_SONG, M_Loads() - 1);
}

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

// Starts a story or a two-player battle at stage with the character IDs.
static void M_Session(
    const SESSION_MODE mode, const uint8_t stage, const uint8_t first,
    const uint8_t second)
{
    if (mode == SESSION_STORY) {
        Session_BeginStory();
    } else {
        CHECK(Result_Ignore(Session_BeginVersus(1)));
    }
    Session_SelectCharacter(0, first);
    Session_SelectCharacter(1, second);
    for (uint8_t i = 0; i < stage; i++) {
        Session_AdvanceStage();
    }
}

static void M_Init(FIXTURE *const fixture)
{
    Settings_Set(&(const SETTINGS) {});
    Session_Init();
    memset(&fake_Assets, 0, sizeof(fake_Assets));
    Wait_BeginApplication();
    Fake_Reset();
    FakeAudio_Reset();
    memset(fixture, 0, sizeof(*fixture));
    Arena_Create(&fixture->arena, "TH03 stage intro test", 8 * 1024 * 1024);
    Video_Init(Arena_Allocator(&fixture->arena));
    Palette_Bind(Video_SetDac);
    Text_InitRam();
    for (size_t i = 0; i < 6; i++) {
        fake_Assets.stage_intro.backgrounds[i] = M_Picture(
            &fixture->arena, 640, i == 0 ? 400 : 96, (uint8_t)(i + 2));
    }
    fake_Assets.battle.frame = M_Picture(&fixture->arena, 640, 48, 3);
    for (size_t i = 0; i < 5; i++) {
        fake_Assets.stage_intro.enemies[i] =
            M_Picture(&fixture->arena, 640, 192, 4);
    }
    for (size_t i = 0; i < 18; i++) {
        fake_Assets.battle.shots[i][0] = M_Picture(&fixture->arena, 320, 16, 1);
        fake_Assets.battle.shots[i][1] =
            M_Picture(&fixture->arena, 320, 128, 2);
    }
    SPRITE_PIXEL *const pixels =
        Arena_AllocZ(&fixture->arena, 192 * 192 * 2 * sizeof(SPRITE_PIXEL));
    pixels[0] = (SPRITE_PIXEL) { .clear = true, .color = 10, .active = true };
    pixels[192 * 192] =
        (SPRITE_PIXEL) { .clear = true, .color = 11, .active = true };
    for (size_t i = 0; i < 9; i++) {
        fake_Assets.select.portraits[i] = (SPRITE_BANK) { 192, 192, 2, pixels };
    }
    SPRITE_PIXEL *const numbers =
        Arena_AllocZ(&fixture->arena, 32 * 34 * 10 * sizeof(SPRITE_PIXEL));
    for (uint8_t i = 0; i < 10; i++) {
        numbers[i * 32 * 34] =
            (SPRITE_PIXEL) { .clear = true, .color = 15 - i, .active = true };
    }
    fake_Assets.stage_intro.numbers = (SPRITE_BANK) { 32, 34, 10, numbers };
    TEXT_GLYPH *const glyph = Arena_AllocZ(&fixture->arena, sizeof(TEXT_GLYPH));
    glyph->advance = 8;
    glyph->rows[0] = 0x1000;
    for (size_t i = 0; i < 9; i++) {
        fake_Assets.stage_intro.titles[i] = (FONTS_TEXT) { glyph, 1 };
        fake_Assets.stage_intro.names[i] = (FONTS_TEXT) { glyph, 1 };
    }
    M_Session(SESSION_STORY, 0, 1, 1);
}

// Introduces the next round after a winner screen.
static void M_Begin(void)
{
    CHECK(Result_Ignore(g_SceneStageIntro.begin(SCENE_WINNER)));
}

// What one update did: the event it notified, FAKE_SCENE_NO_EVENT for none,
// whether it kept its input, loaded music or cleared the single input.
typedef struct {
    SCENE_EVENT next;
    bool sensed;
    bool load_music;
    bool clear_single;
} STEP;

// Updates the intro with input held.
static STEP M_Poll(const INPUT_FRAME input)
{
    fake_Input = input;
    Fake_Reset();
    const size_t loads = M_Loads();
    g_SceneStageIntro.update();
    return (STEP) {
        .next = Fake_CallCount("Scene_Notify") > 0 //
            ? fake_Scene.event
            : FAKE_SCENE_NO_EVENT,
        .sensed = Fake_CallCount("Input_Keep") > 0,
        .load_music = M_Loads() > loads,
        .clear_single = Fake_CallCount("Input_ClearSingle") > 0,
    };
}

static STEP M_Edge(const INPUT_FRAME input)
{
    Wait_VSync();
    return M_Poll(input);
}

// Runs count edges with input held; returns what the last one did and
// whether any of them loaded music.
static STEP M_Edges(const size_t count, const INPUT_FRAME input)
{
    STEP step = { .next = FAKE_SCENE_NO_EVENT };
    bool load_music = false;
    for (size_t i = 0; i < count; i++) {
        step = M_Edge(input);
        load_music |= step.load_music;
    }
    step.load_music = load_music;
    return step;
}

// Sets the counters through the wait verbs, as the VSyncs would.
static void M_SetCounters(const uint16_t count1, const uint16_t count2)
{
    Wait_BeginProgram();
    for (uint16_t edge = count1; edge < count2; edge++) {
        Wait_VSync();
    }
    Wait_ResetFrame();
    for (uint16_t edge = 0; edge < count1; edge++) {
        Wait_VSync();
    }
}

TEST(background_priority_covers_all_opponents_and_special_stages)
{
    FIXTURE fixture;
    M_Init(&fixture);
    static const uint8_t enemies[9] = { 0, 0, 1, 2, 1, 2, 0, 3, 4 };
    for (uint8_t character = 0; character < 9; character++) {
        for (uint8_t stage = 0; stage < 9; stage++) {
            M_Session(SESSION_STORY, stage, 1, character * 2 + 1);
            M_Begin();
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
            const STEP events = M_Edges(151, (INPUT_FRAME) {});
            CHECK_EQ_INT(events.next, SCENE_EVENT_INTRO_END);
            CHECK_EQ_INT(StageIntro_GetEnemy(), enemies[character]);
        }
        M_Session(SESSION_TWO_PLAYER, 8, 1, character * 2 + 1);
        M_Begin();
        CHECK_EQ_INT(g_Video->pages[1][0], 7);
        CHECK_EQ_INT(g_Video->pages[0][46 * 640 + 384], 7);
    }
    Arena_Free(&fixture.arena);
}

TEST(portrait_palettes_flip_right_without_changing_the_hidden_background)
{
    FIXTURE fixture;
    M_Init(&fixture);
    for (uint8_t first = 0; first < 2; first++) {
        for (uint8_t second = 0; second < 2; second++) {
            M_Session(SESSION_STORY, 0, 1 + first, 17 + second);
            M_Begin();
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
    M_SetCounters(900, 1200);
    M_Session(SESSION_TWO_PLAYER, 6, 1, 1);
    M_Begin();
    CHECK(!M_Poll((INPUT_FRAME) {}).load_music);
    CHECK(!M_Edges(17, (INPUT_FRAME) {}).load_music);
    CHECK_EQ_INT(g_WaitVSync->count1, 917);
    const STEP events = M_Edge((INPUT_FRAME) {});
    CHECK(events.load_music);
    CHECK(events.clear_single);
    CHECK_EQ_INT(M_Song(), MUSIC_DECISIVE);
    CHECK_EQ_INT(g_Palette->tone, 100);
    CHECK_EQ_INT(g_WaitVSync->count1, 0);
    CHECK_EQ_INT(g_WaitVSync->count2, 1218);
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
    CHECK(!M_Poll((INPUT_FRAME) {}).load_music);
    CHECK(!M_Poll((INPUT_FRAME) {}).clear_single);
    Arena_Free(&fixture.arena);
}

TEST(held_interface_input_skips_only_at_33_and_preserves_the_battle_page)
{
    FIXTURE fixture;
    M_Init(&fixture);
    M_Begin();
    M_Edges(18, (INPUT_FRAME) {});
    const INPUT_FRAME held = { .players = { GAME_KEY_SHOT, 0 } };
    CHECK(!M_Edges(32, held).sensed);
    CHECK_EQ_INT(g_Palette->tone, 100);
    CHECK(M_Edge(held).sensed);
    CHECK(!M_Poll((INPUT_FRAME) { .single = GAME_KEY_SHOT }).sensed);
    M_Edges(18, (INPUT_FRAME) {});
    CHECK_EQ_INT(M_Poll((INPUT_FRAME) {}).next, FAKE_SCENE_NO_EVENT);
    CHECK_EQ_INT(g_Video->pages[0][96 * 640 + 96], 0);
    CHECK_EQ_INT(g_Video->pages[1][304 * 640], 4);
    CHECK_EQ_INT(g_Palette->tone, 200);
    CHECK_EQ_INT(M_Edges(17, (INPUT_FRAME) {}).next, FAKE_SCENE_NO_EVENT);
    CHECK_EQ_INT(M_Edge((INPUT_FRAME) {}).next, SCENE_EVENT_INTRO_END);
    CHECK_EQ_INT(g_WaitVSync->edges, 87);
    CHECK_EQ_INT(g_Palette->tone, 100);
    CHECK_EQ_INT(g_Palette->colors[0][0], 0x50);
    CHECK_EQ_INT(g_Video->palette[0].green, 0x66);
    CHECK_EQ_INT(g_Text->cells[0][0].attribute, TEXT_BLACK | TEXT_REVERSE);
    CHECK_EQ_INT(M_Poll((INPUT_FRAME) {}).next, SCENE_EVENT_INTRO_END);
    Arena_Free(&fixture.arena);
}

TEST(timeout_checks_96_before_exiting_at_97_without_an_input_scan)
{
    FIXTURE fixture;
    M_Init(&fixture);
    M_Session(SESSION_STORY, 0, 1, 15);
    M_Begin();
    M_Edges(18, (INPUT_FRAME) {});
    CHECK_EQ_INT(M_Song(), MUSIC_CHIYURI);
    CHECK(M_Edges(96, (INPUT_FRAME) {}).sensed);
    CHECK_EQ_INT(g_Palette->tone, 100);
    CHECK(!M_Edge((INPUT_FRAME) {}).sensed);
    CHECK(!M_Poll((INPUT_FRAME) { .single = GAME_KEY_SHOT }).sensed);
    CHECK_EQ_INT(M_Edges(36, (INPUT_FRAME) {}).next, SCENE_EVENT_INTRO_END);
    CHECK_EQ_INT(g_WaitVSync->edges, 151);
    Arena_Free(&fixture.arena);
}

TEST(draws_bold_titles_names_and_the_one_based_stage_number)
{
    FIXTURE fixture;
    M_Init(&fixture);
    M_Begin();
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
    M_Session(SESSION_STORY, 1, 1, 1);
    M_Begin();
    CHECK_EQ_INT(g_Video->pages[0][46 * 640 + 384], 13);
    M_Session(SESSION_TWO_PLAYER, 1, 1, 1);
    M_Begin();
    CHECK_EQ_INT(g_Video->pages[0][46 * 640 + 384], 7);
    Arena_Free(&fixture.arena);
}

TEST(hidden_background_draw_keeps_the_winner_and_scene_state_unchanged)
{
    FIXTURE fixture;
    M_Init(&fixture);
    M_Begin();
    M_Edges(7, (INPUT_FRAME) {});
    M_Session(SESSION_STORY, 6, 1, 17);
    Video_AccessPage(0);
    Video_WritePixel(300 * 640 + 100, 0, 9);
    const PALETTE_STATE palette = *g_Palette;
    const VSYNC_COUNTERS clock = *g_WaitVSync;
    uint8_t *const visible = Arena_Alloc(&fixture.arena, VIDEO_VISIBLE_SIZE);
    memcpy(visible, g_Video->pages[0], VIDEO_VISIBLE_SIZE);
    StageIntro_DrawBackground(&fake_Assets.stage_intro, g_Session);
    CHECK_EQ_INT(g_Video->drawing_page, 1);
    CHECK_EQ_INT(g_Video->visible_page, 0);
    CHECK_EQ_INT(g_Video->pages[1][0], 4);
    CHECK_EQ_INT(g_Video->pages[1][300 * 640 + 100], 2);
    CHECK_EQ_INT(memcmp(visible, g_Video->pages[0], VIDEO_VISIBLE_SIZE), 0);
    CHECK_EQ_INT(memcmp(&palette, g_Palette, sizeof(palette)), 0);
    CHECK_EQ_INT(memcmp(&clock, g_WaitVSync, sizeof(clock)), 0);
    const STEP music = M_Edges(11, (INPUT_FRAME) {});
    CHECK(music.load_music);
    CHECK_EQ_INT(M_Song(), MUSIC_DECISIVE);
    const STEP complete = M_Edges(133, (INPUT_FRAME) {});
    CHECK_EQ_INT(complete.next, SCENE_EVENT_INTRO_END);
    CHECK_EQ_INT(StageIntro_GetEnemy(), 0);
    CHECK_EQ_INT(g_WaitVSync->edges, 151);
    Arena_Free(&fixture.arena);
}
