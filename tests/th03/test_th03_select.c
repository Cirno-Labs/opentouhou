#include "tests/test.h"
#include "tests/th03/fakes/fake.h"
#include "tests/th03/fakes/input.h"
#include "tests/th03/fakes/program.h"
#include "tests/th03/fakes/scene.h"
#include "th03/display/text.h"
#include "th03/display/video.h"
#include "th03/scenes/select.h"

#include "core/base/arena.h"
#include "pc98/zun/palette.h"

#include <string.h>

typedef struct {
    ARENA arena;
} FIXTURE;

// Enters the character select the session's mode asks for, from the title.
static void M_Begin(void)
{
    CHECK(Result_Ignore(g_SceneSelect.begin(SCENE_TITLE)));
}

// Starts a story or a versus mode with the settings and, when unlocked,
// all characters.
static void M_Session(
    const SESSION_MODE mode, const SETTINGS *const settings,
    const bool unlocked)
{
    Settings_Set(settings);
    Session_Init();
    if (unlocked) {
        Session_UnlockCharacters();
    }
    if (mode == SESSION_STORY) {
        Session_BeginStory();
    } else {
        CHECK(Result_Ignore(Session_BeginVersus(mode - SESSION_VERSUS_CPU)));
    }
}

static void M_Init(FIXTURE *const fixture, const SESSION_MODE mode)
{
    memset(fixture, 0, sizeof(*fixture));
    memset(&fake_Assets, 0, sizeof(fake_Assets));
    Wait_BeginApplication();
    Fake_Reset();
    Arena_Create(&fixture->arena, "TH03 select test", 2 * 1024 * 1024);
    Video_Init(Arena_Allocator(&fixture->arena));
    Palette_Init(Video_SetDac);
    Text_InitRam();
    SELECT_ASSETS *const assets = &fake_Assets.select;
    TEXT_GLYPH *const gaiji = fake_Assets.title.gaiji;
    const SPRITE_PIXEL *const pixels =
        Arena_AllocZ(&fixture->arena, 192 * 192 * 2 * sizeof(SPRITE_PIXEL));
    const SPRITE_BANK portrait = { 192, 192, 2, pixels };
    for (size_t i = 0; i < 9; i++) {
        assets->portraits[i] = portrait;
    }
    assets->question = portrait;
    assets->stats = portrait;
    assets->extra = portrait;
    assets->extras = (SPRITE_BANK) { 32, 44, 9, pixels };
    assets->names = (BFNT) {
        .width = 64,
        .height = 16,
        .count = 18,
        .bits_per_pixel = 4,
        .pixels = Arena_AllocZ(&fixture->arena, 64 * 16 * 18),
    };
    for (size_t i = 0; i < 256; i++) {
        gaiji[i].advance = 16;
    }
    gaiji[0x12].rows[0] = 0x8000;
    gaiji[0x16].rows[0] = 0x8000;
    M_Session(mode, &(const SETTINGS) {}, true);
    Select_Init();
    M_Begin();
}

// What one update did: the event it notified, FAKE_SCENE_NO_EVENT for none, and
// whether it kept its input.
typedef struct {
    SCENE_EVENT next;
    bool sensed;
} STEP;

// Updates the scene with input held.
static STEP M_Poll(const INPUT_FRAME input)
{
    fake_Input = input;
    Fake_Reset();
    g_SceneSelect.update();
    return (STEP) {
        .next = Fake_CallCount("Scene_Notify") > 0 //
            ? fake_Scene.event
            : FAKE_SCENE_NO_EVENT,
        .sensed = Fake_CallCount("Input_Keep") > 0,
    };
}

static STEP M_Edge(const INPUT_FRAME input)
{
    Wait_VSync();
    return M_Poll(input);
}

static STEP M_Edges(const size_t count, const INPUT_FRAME input)
{
    STEP step = { .next = FAKE_SCENE_NO_EVENT };
    for (size_t i = 0; i < count; i++) {
        step = M_Edge(input);
    }
    return step;
}

TEST(story_wait_and_confirmation_keep_counter_and_draw_order)
{
    FIXTURE fixture;
    M_Init(&fixture, SESSION_STORY);
    const INPUT_FRAME shot = { .players = { GAME_KEY_SHOT, 0 } };
    CHECK(!M_Edges(29, shot).sensed);
    CHECK(M_Edge(shot).sensed);
    CHECK_EQ_INT(g_Video->pages[g_Video->drawing_page][128 * 640 + 240], 8);
    CHECK_EQ_INT(g_Session->paletted[0], 1);
    CHECK_EQ_INT(g_Session->seed, 0);
    CHECK_EQ_INT(g_Video->visible_page, 0);
    CHECK_EQ_INT(g_WaitVSync->count1, 30);
    M_Edge((INPUT_FRAME) {});
    CHECK_EQ_INT(g_Palette->tone, 200);
    M_Poll((INPUT_FRAME) {});
    CHECK_EQ_INT(g_Palette->tone, 200);
    M_Edges(16, (INPUT_FRAME) {});
    CHECK(!M_Poll((INPUT_FRAME) {}).sensed);
    CHECK_EQ_INT(g_WaitVSync->count1, 47);
    CHECK(M_Edge((INPUT_FRAME) {}).sensed);
    CHECK_EQ_INT(g_Video->pages[g_Video->drawing_page][128 * 640 + 240], 15);
    CHECK_EQ_INT(g_Palette->tone, 100);
    CHECK_EQ_INT(M_Poll((INPUT_FRAME) {}).next, FAKE_SCENE_NO_EVENT);
    CHECK_EQ_INT(g_Session->seed, 1);
    CHECK_EQ_INT(g_Video->visible_page, 1);
    CHECK_EQ_INT(g_WaitVSync->count1, 0);
    STEP events = { .next = FAKE_SCENE_NO_EVENT };
    for (size_t i = 0; i < 110 && events.next == FAKE_SCENE_NO_EVENT; i++) {
        events = M_Edge((INPUT_FRAME) {});
    }
    CHECK_EQ_INT(events.next, SCENE_EVENT_START);
    CHECK_EQ_INT(g_Session->seed, 33);
    CHECK_EQ_INT(g_Palette->tone, 2);
    CHECK_EQ_INT(M_Poll((INPUT_FRAME) {}).next, SCENE_EVENT_START);
    CHECK_EQ_INT(g_Session->seed, 33);
    Arena_Free(&fixture.arena);
}

TEST(two_player_confirmation_buttons_run_four_serial_flashes)
{
    FIXTURE fixture;
    M_Init(&fixture, SESSION_TWO_PLAYER);
    const INPUT_FRAME both = {
        .players = {
            GAME_KEY_SHOT | GAME_KEY_BOMB,
            GAME_KEY_SHOT | GAME_KEY_BOMB,
        },
    };
    CHECK(!M_Edges(30, both).sensed);
    CHECK_EQ_INT(g_WaitVSync->count1, 0);
    CHECK(!M_Edges(15, both).sensed);
    CHECK(M_Edge(both).sensed);
    CHECK_EQ_INT(g_WaitVSync->count1, 16);
    CHECK_EQ_INT(g_Session->paletted[0], 1);
    M_Edges(18, (INPUT_FRAME) {});
    CHECK_EQ_INT(g_Palette->tone, 200);
    CHECK_EQ_INT(g_Session->paletted[0], 2);
    CHECK_EQ_INT(g_Session->paletted[1], 0);
    M_Edges(18, (INPUT_FRAME) {});
    CHECK_EQ_INT(g_Session->paletted[1], 1);
    CHECK_EQ_INT(g_Palette->tone, 200);
    M_Edges(18, (INPUT_FRAME) {});
    CHECK_EQ_INT(g_Palette->tone, 200);
    CHECK_EQ_INT(g_Session->paletted[1], 2);
    CHECK_EQ_INT(g_Session->seed, 0);
    M_Edges(18, (INPUT_FRAME) {});
    CHECK_EQ_INT(g_Session->paletted[0], 2);
    CHECK_EQ_INT(g_Session->paletted[1], 1);
    CHECK_EQ_INT(g_Session->seed, 1);
    CHECK_EQ_INT(g_Palette->tone, 100);
    Arena_Free(&fixture.arena);
}

TEST(all_characters_and_palette_choices_avoid_confirmed_opponents_palette)
{
    for (uint8_t player = 0; player < 2; player++) {
        for (uint8_t character = 0; character < 9; character++) {
            for (uint8_t palette = 0; palette < 2; palette++) {
                FIXTURE fixture;
                M_Init(&fixture, SESSION_TWO_PLAYER);
                const uint8_t id = character * 2 + 1 + palette;
                Session_SelectCharacter(0, id);
                Session_SelectCharacter(1, id);
                M_Begin();
                INPUT_FRAME input = {};
                input.players[1 - player] =
                    palette == 0 ? GAME_KEY_SHOT : GAME_KEY_BOMB;
                M_Edges(46, input);
                M_Edges(18, (INPUT_FRAME) {});
                input.players[1 - player] = 0;
                input.players[player] =
                    palette == 0 ? GAME_KEY_SHOT : GAME_KEY_BOMB;
                M_Edges(3, input);
                M_Edges(18, (INPUT_FRAME) {});
                CHECK_EQ_INT(g_Session->paletted[1 - player], id);
                CHECK_EQ_INT(
                    g_Session->paletted[player],
                    palette == 0 ? id + 1 : id - 1);
                Arena_Free(&fixture.arena);
            }
        }
    }
}

TEST(cancel_runs_after_confirmation_and_reentry_retains_process_state)
{
    FIXTURE fixture;
    M_Init(&fixture, SESSION_STORY);
    M_Edges(
        30,
        (INPUT_FRAME) {
            .single = GAME_KEY_DOWN | GAME_KEY_SHOT | GAME_KEY_CANCEL,
        });
    CHECK_EQ_INT(g_Session->paletted[0], 3);
    uint8_t *const fresh = Arena_Alloc(&fixture.arena, VIDEO_VISIBLE_SIZE);
    memcpy(fresh, g_Video->pages[g_Video->drawing_page], VIDEO_VISIBLE_SIZE);
    CHECK_EQ_INT(M_Edges(18, (INPUT_FRAME) {}).next, SCENE_EVENT_DONE);
    CHECK_EQ_INT(g_Session->paletted[0], 3);
    CHECK_EQ_INT(g_Session->seed, 0);
    CHECK_EQ_INT(g_Video->visible_page, 0);
    M_Begin();
    CHECK(M_Edges(30, (INPUT_FRAME) { .single = GAME_KEY_SHOT }).sensed);
    CHECK_EQ_INT(g_Session->paletted[0], 3);
    CHECK_EQ_INT(g_Palette->tone, 100);
    CHECK(
        memcmp(fresh, g_Video->pages[g_Video->drawing_page], VIDEO_VISIBLE_SIZE)
        != 0);
    M_Edges(3, (INPUT_FRAME) {});
    M_Edges(3, (INPUT_FRAME) { .single = GAME_KEY_OK });
    CHECK_EQ_INT(g_Session->paletted[0], 3);
    CHECK_EQ_INT(g_Palette->tone, 100);
    M_Edges(3, (INPUT_FRAME) {});
    M_Edges(3, (INPUT_FRAME) { .single = GAME_KEY_SHOT });
    CHECK_EQ_INT(g_Session->paletted[0], 1);
    CHECK_EQ_INT(g_Palette->tone, 200);
    Select_Init();
    M_Begin();
    M_Edges(30, (INPUT_FRAME) { .single = GAME_KEY_SHOT });
    CHECK_EQ_INT(g_Palette->tone, 200);
    CHECK_EQ_INT(
        memcmp(
            fresh, g_Video->pages[g_Video->drawing_page], VIDEO_VISIBLE_SIZE),
        0);
    Arena_Free(&fixture.arena);
}

TEST(locked_choices_wrap_with_independent_direction_branches)
{
    for (uint8_t sequence = 0; sequence < 4; sequence++) {
        FIXTURE fixture;
        M_Init(&fixture, SESSION_STORY);
        M_Session(SESSION_STORY, &(const SETTINGS) {}, false);
        M_Begin();
        M_Edges(30, (INPUT_FRAME) { .single = GAME_KEY_UP });
        if (sequence >= 1) {
            M_Edges(3, (INPUT_FRAME) { .single = GAME_KEY_UP });
        }
        if (sequence >= 2) {
            M_Edges(3, (INPUT_FRAME) {});
            M_Edges(3, (INPUT_FRAME) { .single = GAME_KEY_UP | GAME_KEY_DOWN });
        }
        if (sequence >= 3) {
            M_Edges(3, (INPUT_FRAME) {});
            M_Edges(3, (INPUT_FRAME) { .single = GAME_KEY_DOWN });
        }
        M_Edges(3, (INPUT_FRAME) {});
        M_Edges(3, (INPUT_FRAME) { .single = GAME_KEY_SHOT });
        CHECK_EQ_INT(g_Session->paletted[0], sequence == 3 ? 1 : 13);
        CHECK_EQ_INT(g_Palette->tone, 200);
        Arena_Free(&fixture.arena);
    }
}

TEST(late_cpu_confirmation_switches_player_before_tail)
{
    FIXTURE fixture;
    M_Init(&fixture, SESSION_VERSUS_CPU);
    M_Edges(30 + 12 * 3, (INPUT_FRAME) {});
    CHECK_EQ_INT(g_Session->seed, 13);
    M_Edges(3, (INPUT_FRAME) { .single = GAME_KEY_SHOT });
    const uint32_t seed = g_Session->seed;
    CHECK_EQ_INT(g_Session->paletted[0], 1);
    CHECK_EQ_INT(g_Session->paletted[1], 0);
    M_Edges(18, (INPUT_FRAME) { .single = GAME_KEY_SHOT });
    CHECK_EQ_INT(g_Session->seed, seed);
    CHECK_EQ_INT(g_Session->paletted[0], 1);
    CHECK_EQ_INT(g_Session->paletted[1], 1);
    CHECK_EQ_INT(g_Palette->tone, 200);
    CHECK_EQ_INT(
        M_Edges(17, (INPUT_FRAME) { .single = GAME_KEY_CANCEL }).next,
        FAKE_SCENE_NO_EVENT);
    CHECK_EQ_INT(g_Session->seed, seed);
    CHECK_EQ_INT(g_Palette->tone, 104);
    const STEP events = M_Edge((INPUT_FRAME) {});
    CHECK_EQ_INT(events.next, FAKE_SCENE_NO_EVENT);
    CHECK_EQ_INT(g_Session->paletted[1], 2);
    CHECK_EQ_INT(g_Session->seed, seed + 1);
    Arena_Free(&fixture.arena);
}

TEST(debouncing_keeps_two_player_confirmations_independent)
{
    FIXTURE fixture;
    M_Init(&fixture, SESSION_TWO_PLAYER);
    M_Session(
        SESSION_TWO_PLAYER, &(const SETTINGS) { .fix_debouncing = true }, true);
    M_Begin();
    const INPUT_FRAME both = { .players = { GAME_KEY_SHOT, GAME_KEY_SHOT } };
    M_Edges(60, both);
    CHECK_EQ_INT(g_Session->paletted[0], 0);
    CHECK_EQ_INT(g_Session->paletted[1], 0);
    M_Edges(6, (INPUT_FRAME) { .players = { 0, GAME_KEY_SHOT } });
    M_Edges(30, both);
    CHECK_EQ_INT(g_Session->paletted[0], 1);
    CHECK_EQ_INT(g_Session->paletted[1], 0);
    M_Edges(6, (INPUT_FRAME) { .players = { GAME_KEY_SHOT, 0 } });
    M_Edges(30, both);
    CHECK_EQ_INT(g_Session->paletted[1], 2);
    Arena_Free(&fixture.arena);
}

TEST(debouncing_requires_a_new_cpu_opponent_confirmation)
{
    FIXTURE fixture;
    M_Init(&fixture, SESSION_VERSUS_CPU);
    M_Session(
        SESSION_VERSUS_CPU, &(const SETTINGS) { .fix_debouncing = true }, true);
    M_Begin();
    const INPUT_FRAME held = { .single = GAME_KEY_SHOT };
    M_Edges(70, held);
    CHECK_EQ_INT(g_Session->paletted[0], 0);
    M_Edges(6, (INPUT_FRAME) {});
    M_Edges(100, held);
    CHECK_EQ_INT(g_Session->paletted[0], 1);
    CHECK_EQ_INT(g_Session->paletted[1], 0);
    M_Edges(6, (INPUT_FRAME) {});
    M_Edges(30, held);
    CHECK_EQ_INT(g_Session->paletted[1], 2);
    Arena_Free(&fixture.arena);
}
