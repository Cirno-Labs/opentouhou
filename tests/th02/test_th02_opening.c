#include "tests/test.h"
#include "tests/th02/th02_palette.h"
#include "th02/assets/saves.h"
#include "th02/display/draw.h"
#include "th02/display/text.h"
#include "th02/display/video.h"
#include "th02/input.h"
#include "th02/screens/opening.h"
#include "th02/screens/title.h"
#include "th02/session.h"
#include "th02/wait.h"

#include "core/base/arena.h"
#include "core/base/utils.h"

#include <string.h>

typedef struct {
    ARENA arena;
    GAIJI gaiji;
    SESSION session;
    SETTINGS settings;
    HIGH_SCORES scores;
    OPENING_ASSETS assets;
    OPTIONS_MENU_SOUND sound;
    TITLE_AUDIO_REQUEST audio[16];
    size_t audio_count;
    MUSIC_ROOM_AUDIO_REQUEST music_audio[6];
    size_t music_audio_count;
    size_t saves;
} FIXTURE;

static void M_SaveSettings(void *const context)
{
    FIXTURE *const fixture = context;
    fixture->saves++;
    CHECK_EQ_INT(fixture->session.shot_type, 2);
}

static void M_MusicAudio(
    void *const context, const MUSIC_ROOM_AUDIO_REQUEST *const request)
{
    FIXTURE *const fixture = context;
    CHECK(fixture->music_audio_count < ARRAY_SIZE(fixture->music_audio));
    fixture->music_audio[fixture->music_audio_count++] = *request;
}

static void M_RecordAudio(
    void *const context, const TITLE_AUDIO_REQUEST *const request)
{
    FIXTURE *const fixture = context;
    CHECK(fixture->audio_count < ARRAY_SIZE(fixture->audio));
    fixture->audio[fixture->audio_count++] = *request;
}

static void M_Begin(FIXTURE *const fixture, const HIGH_SCORES *const scores)
{
    const OPENING_AUDIO audio = { .title = M_RecordAudio,
                                  .music = M_MusicAudio,
                                  .save_settings = M_SaveSettings,
                                  .context = fixture };
    Opening_Begin(
        &fixture->assets, &fixture->session, &fixture->settings, scores,
        &fixture->sound, nullptr, &audio, 1);
}

static void M_Init(FIXTURE *const fixture)
{
    TestPalette_Zero();
    memset(&g_VSync, 0, sizeof(g_VSync));
    memset(fixture, 0, sizeof(*fixture));
    Arena_Init(&fixture->arena, "opening scene", 1024 * 1024);
    const ALLOCATOR *const allocator = Arena_Allocator(&fixture->arena);
    Video_Init(allocator);
    Text_InitRam();
    Draw_ClipReset();
    Draw_ChargerInit();
    Palette_Init();
    fixture->settings = (SETTINGS) { .difficulty = SETTINGS_DIFFICULTY_NORMAL,
                                     .music = SETTINGS_MUSIC_FM,
                                     .bombs = 3,
                                     .lives = 2 };
    Session_Init(&fixture->session);
    fixture->assets.logo = (BFNT) { .width = 64, .height = 16, .count = 16 };
    fixture->assets.logo.pixels = Allocator_AllocZ(allocator, 64 * 16 * 16);
    static const uint8_t pixels[16] = {};
    const TITLE_IMAGE image = { .view = { pixels, 16, 1 } };
    fixture->assets.title.menu_background =
        fixture->assets.title.title_background = image;
    for (size_t i = 0; i < 3; i++) {
        fixture->assets.title.flash[i] = image.view;
    }
    fixture->assets.title.glyphs = &fixture->gaiji;
    for (size_t i = 0; i < 2; i++) {
        fixture->assets.scores.logo[i] =
            (PATTERN) { .size = 0x0210,
                        .data = Allocator_AllocZ(allocator, 160),
                        .storage_size = 160 };
    }
    fixture->sound = (OPTIONS_MENU_SOUND) { .fm_available = true,
                                            .fm_possible = true,
                                            .active = true };
    M_Begin(fixture, nullptr);
}

static MAIN_MENU_EVENTS M_Edge(const uint16_t keys)
{
    Wait_VSync();
    return Opening_Update(true, keys, false).menu;
}

static void M_Menu(void)
{
    for (size_t i = 0; i < 250 && !Opening_Sample().in_menu; i++) {
        Wait_VSync();
        const MAIN_MENU_EVENTS events =
            Opening_Update(true, 0, Opening_Sample().logo).menu;
        CHECK_EQ_INT(events.action, MAIN_MENU_NONE);
    }
    CHECK(Opening_Sample().in_menu);
}

TEST(logo_title_and_menu_follow_the_clock_and_emit_audio_before_drawing)
{
    FIXTURE fixture;
    M_Init(&fixture);
    VSYNC_CLOCK clock = {};
    uint64_t ticks = 0;
    while (!Opening_Sample().in_menu && ticks < 800) {
        ticks++;
        const bool edge = VSync_Advance(&clock);
        if (edge) {
            Wait_VSync();
        }
        const OPENING_EVENTS opening = Opening_Update(edge, 0, false);
        const MAIN_MENU_EVENTS events = opening.menu;
        CHECK_EQ_INT(opening.hide_text, Opening_Sample().logo);
        CHECK_EQ_INT(events.action, MAIN_MENU_NONE);
        CHECK(!events.quit);
    }
    CHECK_EQ_INT(ticks, 693);
    CHECK_EQ_INT(g_VSync.edges, 651);
    CHECK_EQ_INT(g_VSync.count2, 189);
    CHECK_EQ_INT(fixture.session.frame, 1);
    CHECK_EQ_INT(fixture.audio_count, 5);
    CHECK_EQ_INT(fixture.audio[0].action, TITLE_STOP_SONG);
    for (size_t i = 1; i < fixture.audio_count; i++) {
        CHECK_EQ_INT(fixture.audio[i].action, i - 1);
    }
    CHECK_EQ_INT(fixture.audio[3].effect, 6);
    CHECK_EQ_INT(Opening_Sample().menu.selection, 0);
    CHECK_EQ_INT(g_VSync.count1, 0);
    Arena_Free(&fixture.arena);
}

TEST(logo_skip_polls_after_two_waits_and_quit_observes_its_last_wait)
{
    FIXTURE fixture;
    M_Init(&fixture);
    Opening_Update(false, 0, true);
    Opening_Update(false, 0, false);
    CHECK(Opening_Sample().logo);
    Wait_VSync();
    Opening_Update(true, 0, true);
    CHECK(Opening_Sample().logo);
    M_Edge(0);
    CHECK(Opening_Sample().logo);
    M_Menu();
    const MAIN_MENU_EVENTS pending = M_Edge(GAME_KEY_CANCEL);
    CHECK(pending.wait_frame);
    CHECK(!pending.quit);
    CHECK(Opening_Sample().in_menu);
    CHECK(!Opening_Update(false, 0, false).menu.quit);
    CHECK(M_Edge(0).quit);
    CHECK(!Opening_Sample().in_menu);
    CHECK(Opening_Update(false, 0, false).menu.quit);
    Arena_Free(&fixture.arena);
}

TEST(logo_skip_resets_the_visible_page_for_title)
{
    FIXTURE fixture;
    M_Init(&fixture);
    for (size_t i = 0; i < 3; i++) {
        M_Edge(0);
    }
    Wait_VSync();
    Opening_Update(true, 0, true);
    CHECK(!Opening_Sample().logo);
    CHECK(!Opening_Sample().in_menu);
    CHECK_EQ_INT(g_Video.visible_page, 0);
    Arena_Free(&fixture.arena);
}

TEST(logo_palette_advances_before_the_next_wait)
{
    FIXTURE fixture;
    M_Init(&fixture);
    fixture.assets.logo.palette[1] = (GFX_COLOR) { 255, 255, 255, 255 };
    for (size_t i = 0; i < 6; i++) {
        M_Edge(0);
    }
    CHECK_EQ_INT(g_Video.palette[1].red, 17);
    Opening_Update(false, 0, false);
    CHECK_EQ_INT(g_Video.palette[1].red, 17);
    Arena_Free(&fixture.arena);
}

TEST(external_menu_actions_suspend_once_and_resume_before_the_outer_wait)
{
    FIXTURE fixture;
    M_Init(&fixture);
    M_Menu();
    M_Edge(GAME_KEY_DOWN);
    CHECK_EQ_INT(Opening_Sample().menu.selection, 2);
    M_Edge(0);
    const int32_t before = fixture.session.frame;
    CHECK_EQ_INT(M_Edge(GAME_KEY_OK).action, MAIN_MENU_SCORES);
    CHECK(!Opening_Sample().in_menu);
    CHECK_EQ_INT(M_Edge(0).action, MAIN_MENU_NONE);
    CHECK_EQ_INT(fixture.session.frame, before);
    const MAIN_MENU_EVENTS resumed = Opening_Resume(0);
    CHECK(resumed.wait_frame);
    CHECK_EQ_INT(fixture.session.frame, before + 1);
    CHECK(Opening_Sample().in_menu);
    CHECK(!Opening_Sample().menu.main_ready);
    Opening_Update(false, 0, false);
    CHECK(!Opening_Sample().menu.main_ready);
    M_Edge(0);
    CHECK(Opening_Sample().menu.main_ready);
    CHECK_EQ_INT(fixture.session.frame, before + 2);
    CHECK_EQ_INT(Opening_Resume(0).action, MAIN_MENU_NONE);
    Arena_Free(&fixture.arena);
}

TEST(options_enter_after_the_menu_wait_and_return_after_their_own_wait)
{
    FIXTURE fixture;
    M_Init(&fixture);
    M_Menu();
    M_Edge(GAME_KEY_DOWN);
    M_Edge(0);
    M_Edge(GAME_KEY_DOWN);
    M_Edge(0);
    CHECK_EQ_INT(Opening_Sample().menu.selection, 3);
    CHECK_EQ_INT(M_Edge(GAME_KEY_OK).action, MAIN_MENU_NONE);
    CHECK(Opening_Sample().menu.in_options);
    CHECK(!Opening_Sample().menu.options_ready);
    Opening_Update(false, 0, false);
    CHECK(!Opening_Sample().menu.options_ready);
    M_Edge(GAME_KEY_OK);
    CHECK(Opening_Sample().menu.options_ready);
    CHECK(!Opening_Sample().menu.options_input);
    M_Edge(0);
    M_Edge(GAME_KEY_RIGHT);
    CHECK_EQ_INT(fixture.settings.difficulty, SETTINGS_DIFFICULTY_HARD);
    M_Edge(0);
    M_Edge(GAME_KEY_CANCEL);
    CHECK(!Opening_Sample().menu.in_options);
    CHECK_EQ_INT(Opening_Sample().menu.selection, 3);
    CHECK(!Opening_Sample().menu.main_ready);
    Opening_Update(false, 0, false);
    CHECK(!Opening_Sample().menu.main_ready);
    M_Edge(0);
    CHECK(Opening_Sample().menu.main_ready);
    CHECK_EQ_INT(fixture.settings.difficulty, SETTINGS_DIFFICULTY_HARD);
    Arena_Free(&fixture.arena);
}

TEST(score_viewer_holds_twenty_frames_then_resumes_with_zero_keys)
{
    FIXTURE fixture;
    M_Init(&fixture);
    Saves_DefaultScores(&fixture.scores);
    M_Begin(&fixture, &fixture.scores);
    M_Menu();
    M_Edge(GAME_KEY_DOWN);
    M_Edge(0);
    const int32_t before = fixture.session.frame;
    CHECK_EQ_INT(M_Edge(GAME_KEY_OK).action, MAIN_MENU_NONE);
    CHECK(!Opening_Sample().in_menu);
    CHECK_EQ_INT(fixture.session.frame, before);
    Opening_Update(false, 0, false);
    M_Edge(0);
    M_Edge(GAME_KEY_CANCEL);
    for (int frame = 0; frame < 19; frame++) {
        CHECK(!M_Edge(GAME_KEY_CANCEL).quit);
        CHECK(!Opening_Sample().in_menu);
        CHECK_EQ_INT(fixture.session.frame, before);
    }
    CHECK(!M_Edge(GAME_KEY_CANCEL).quit);
    CHECK(Opening_Sample().in_menu);
    CHECK_EQ_INT(fixture.session.frame, before + 1);
    CHECK(!Opening_Sample().menu.main_ready);
    M_Edge(GAME_KEY_CANCEL);
    CHECK(Opening_Sample().menu.main_ready);
    CHECK(!Opening_Sample().menu.main_input);
    M_Edge(0);
    CHECK(Opening_Sample().menu.main_input);
    CHECK(M_Edge(GAME_KEY_CANCEL).wait_frame);
    CHECK(M_Edge(0).quit);
    Arena_Free(&fixture.arena);
}

TEST(music_room_waits_for_release_and_keeps_playing_track_across_visits)
{
    FIXTURE fixture;
    M_Init(&fixture);
    uint8_t *const pixels =
        Allocator_AllocZ(Arena_Allocator(&fixture.arena), 640 * 400);
    fixture.assets.music.background.view =
        (TITLE_FLASH_IMAGE) { pixels, 640, 400 };
    fixture.assets.title.menu_background.view =
        (TITLE_FLASH_IMAGE) { pixels, 640, 400 };
    fixture.sound.midi_possible = true;
    fixture.sound.midi_active = true;
    M_Menu();
    for (int i = 0; i < 3; i++) {
        M_Edge(GAME_KEY_DOWN);
        M_Edge(0);
    }
    CHECK_EQ_INT(Opening_Sample().menu.selection, 4);
    const int32_t before = fixture.session.frame;
    CHECK_EQ_INT(M_Edge(GAME_KEY_OK).action, MAIN_MENU_NONE);
    CHECK(!Opening_Sample().in_menu);
    CHECK_EQ_INT(fixture.music_audio_count, 0);
    CHECK_EQ_INT(fixture.session.frame, before);
    Opening_Update(false, 0, false);
    M_Edge(0);
    M_Edge(GAME_KEY_DOWN);
    M_Edge(0);
    M_Edge(GAME_KEY_OK);
    CHECK_EQ_INT(fixture.music_audio_count, 3);
    CHECK_EQ_INT(fixture.music_audio[0].action, MUSIC_ROOM_LOAD);
    CHECK(fixture.music_audio[0].midi);
    CHECK(!fixture.music_audio[1].midi);
    CHECK_EQ_INT(fixture.music_audio[2].action, MUSIC_ROOM_PLAY);
    CHECK(fixture.music_audio[2].midi);
    CHECK_EQ_INT(fixture.music_audio[2].track, 1);
    M_Edge(0);
    M_Edge(GAME_KEY_CANCEL);
    CHECK(!Opening_Sample().in_menu);
    CHECK_EQ_INT(fixture.session.frame, before);
    M_Edge(0);
    CHECK(Opening_Sample().in_menu);
    CHECK_EQ_INT(fixture.session.frame, before + 1);
    CHECK(!Opening_Sample().menu.main_ready);
    M_Edge(0);
    fixture.sound.midi_active = false;
    M_Edge(GAME_KEY_OK);
    CHECK(!Opening_Sample().in_menu);
    CHECK_EQ_INT(fixture.music_audio_count, 3);
    Arena_Free(&fixture.arena);
}

TEST(start_and_extra_apply_the_delay_before_saving_and_observe_both_fades)
{
    for (int extra = 0; extra < 2; extra++) {
        FIXTURE fixture;
        M_Init(&fixture);
        Saves_DefaultScores(&fixture.scores);
        fixture.assets.shots.background.view =
            (TITLE_FLASH_IMAGE) { fixture.assets.logo.pixels, 16, 2 };
        for (size_t i = 0; i < 3; i++) {
            fixture.assets.shots.portraits[i] =
                fixture.assets.shots.background.view;
        }
        M_Begin(&fixture, &fixture.scores);
        for (uint8_t shot = 0; shot < 3; shot++) {
            CHECK_EQ_INT(
                Saves_RecordClear(&fixture.scores, shot, false, 0), shot);
        }
        M_Menu();
        if (extra != 0) {
            M_Edge(GAME_KEY_DOWN);
            M_Edge(0);
        }
        fixture.session.stage = 7;
        fixture.session.score = 123;
        fixture.session.shot_type = 2;
        const int32_t frame = fixture.session.frame;
        CHECK_EQ_INT(M_Edge(GAME_KEY_OK).action, MAIN_MENU_NONE);
        CHECK(!Opening_Sample().in_menu);
        CHECK_EQ_INT(fixture.audio[fixture.audio_count - 1].effect, 13);
        CHECK_EQ_INT(fixture.session.stage, 7);
        for (int i = 0; i < 19; i++) {
            M_Edge(GAME_KEY_OK);
            CHECK_EQ_INT(fixture.saves, 0);
        }
        M_Edge(0);
        CHECK_EQ_INT(fixture.saves, 1);
        CHECK_EQ_INT(fixture.session.stage, extra != 0 ? 5 : 0);
        CHECK_EQ_INT(fixture.session.rank, extra != 0 ? 4 : 1);
        CHECK_EQ_INT(fixture.session.score, 0);
        CHECK_EQ_INT(fixture.session.shot_type, 1);
        CHECK_EQ_INT(fixture.session.bombs, extra != 0 ? 1 : 3);
        CHECK_EQ_INT(fixture.session.lives, 2);
        for (int i = 0; i < 35; i++) {
            M_Edge(0);
        }
        CHECK_EQ_INT(g_Palette->tone, 100);
        M_Edge(GAME_KEY_OK);
        CHECK_EQ_INT(fixture.session.frame, frame);
        for (int i = 0; i < 17; i++) {
            CHECK_EQ_INT(M_Edge(0).action, MAIN_MENU_NONE);
        }
        CHECK_EQ_INT(
            M_Edge(0).action, extra != 0 ? MAIN_MENU_EXTRA : MAIN_MENU_START);
        CHECK_EQ_INT(g_Palette->tone, 0);
        CHECK_EQ_INT(fixture.saves, 1);
        Arena_Free(&fixture.arena);
    }
}

TEST(program_return_uses_cached_title_without_replaying_launcher_logo)
{
    FIXTURE f;
    M_Init(&f);
    f.sound.midi_possible = true;
    f.sound.midi_active = true;
    g_VSync.edges = 735;
    g_VSync.count1 = 900;
    g_VSync.count2 = 901;
    g_Video.pages[0][0] = 7;
    g_Video.pages[1][0] = 8;
    Video_ShowPage(1);
    Video_AccessPage(1);
    Video_SetSplit(23, 15080, 8);
    Title_Begin(&f.assets.title, 0, true, true);
    Opening_BeginProgram();
    CHECK(!Opening_Sample().logo);
    CHECK(!Opening_Sample().in_menu);
    CHECK_EQ_INT(g_VSync.count1, 0);
    CHECK_EQ_INT(g_VSync.count2, 0);
    CHECK_EQ_INT(g_VSync.edges, 735);
    CHECK_EQ_INT(g_Video.drawing_page, 0);
    CHECK_EQ_INT(g_Video.visible_page, 0);
    CHECK_EQ_INT(g_Video.first_lines, 400);
    CHECK_EQ_INT(g_Video.first_address, 0);
    CHECK_EQ_INT(g_Video.second_address, 0);
    CHECK_EQ_INT(g_Video.pages[0][0], 7);
    CHECK_EQ_INT(g_Video.pages[1][0], 8);
    CHECK_EQ_INT(f.audio_count, 1);
    CHECK_EQ_INT(f.audio[0].action, TITLE_STOP_SONG);
    Arena_Free(&f.arena);
}

TEST(
    demo_return_times_out_scores_before_title_without_resetting_program_counters)
{
    FIXTURE f;
    M_Init(&f);
    Saves_DefaultScores(&f.scores);
    M_Begin(&f, &f.scores);
    Opening_DemoStarted(2);
    g_VSync.edges = 400;
    Palette_SetTone(0);
    Opening_BeginDemoReturn(0);
    CHECK(!Opening_Sample().in_menu);
    CHECK_EQ_INT(g_Palette->tone, 100);
    CHECK_EQ_INT(f.audio_count, 0);
    for (unsigned edge = 0; edge < 370; edge++) {
        M_Edge(0);
        CHECK_EQ_INT(f.audio_count, 0);
    }
    M_Edge(0);
    CHECK_EQ_INT(g_VSync.count2, 371);
    CHECK_EQ_INT(g_VSync.edges, 771);
    CHECK_EQ_INT(g_Video.visible_page, 0);
    CHECK_EQ_INT(g_Video.drawing_page, 0);
    CHECK_EQ_INT(f.audio_count, 1);
    M_Menu();
    CHECK_EQ_INT(f.audio_count, 2);
    CHECK_EQ_INT(f.audio[0].action, TITLE_LOAD_EFFECTS);
    CHECK_EQ_INT(f.audio[1].action, TITLE_FORCE_EFFECT);
    Arena_Free(&f.arena);
}

static uint8_t M_IdleDemo(FIXTURE *const fixture)
{
    fixture->audio_count = 0;
    M_Menu();
    for (unsigned edge = 0; edge < 1000; edge++) {
        fixture->audio_count = 0;
        const MAIN_MENU_EVENTS events = M_Edge(0);
        if (events.action == MAIN_MENU_DEMO) {
            return events.demo;
        }
    }
    return 0;
}

TEST(demo_rotation_follows_the_last_demo_and_restarts_after_a_game)
{
    FIXTURE f;
    M_Init(&f);
    Saves_DefaultScores(&f.scores);
    M_Begin(&f, &f.scores);
    CHECK_EQ_INT(M_IdleDemo(&f), 1);
    f.session.demo_num = 3;
    Opening_BeginProgram();
    CHECK_EQ_INT(M_IdleDemo(&f), 1);
    f.session.demo_num = 1;
    Opening_BeginProgram();
    CHECK_EQ_INT(M_IdleDemo(&f), 2);
    f.session.demo_num = 0;
    Opening_BeginProgram();
    CHECK_EQ_INT(M_IdleDemo(&f), 1);
    Arena_Free(&f.arena);
}

TEST(demo_return_keeps_held_keys_locked_until_release_and_discards_exit_key)
{
    FIXTURE f;
    M_Init(&f);
    Saves_DefaultScores(&f.scores);
    M_Begin(&f, &f.scores);
    Opening_DemoStarted(1);
    Opening_BeginDemoReturn(GAME_KEY_CANCEL);
    for (unsigned edge = 0; edge < 3; edge++) {
        M_Edge(GAME_KEY_CANCEL);
        CHECK(!Opening_Sample().in_menu);
    }
    M_Edge(0);
    M_Edge(GAME_KEY_CANCEL);
    CHECK_EQ_INT(f.audio_count, 0);
    for (unsigned edge = 0; edge < 19; edge++) {
        M_Edge(GAME_KEY_CANCEL);
        CHECK_EQ_INT(f.audio_count, 0);
    }
    M_Edge(GAME_KEY_CANCEL);
    CHECK_EQ_INT(g_VSync.count2, 25);
    CHECK_EQ_INT(f.audio_count, 1);
    M_Menu();
    Arena_Free(&f.arena);
}

TEST(program_return_refreshes_unlock_from_exact_score_markers)
{
    FIXTURE f;
    M_Init(&f);
    Saves_DefaultScores(&f.scores);
    M_Begin(&f, &f.scores);
    CHECK_EQ_INT(Saves_RecordClear(&f.scores, 0, false, 0), 0);
    CHECK_EQ_INT(Saves_RecordClear(&f.scores, 1, false, 0), 1);
    CHECK_EQ_INT(Saves_RecordClear(&f.scores, 2, false, 1), -1);
    M_Menu();
    M_Edge(0);
    M_Edge(GAME_KEY_DOWN);
    CHECK_EQ_INT(Opening_Sample().menu.selection, 2);
    CHECK_EQ_INT(Saves_RecordClear(&f.scores, 2, false, 0), 2);
    M_Edge(0);
    M_Edge(GAME_KEY_UP);
    CHECK_EQ_INT(Opening_Sample().menu.selection, 0);
    Opening_BeginProgram();
    M_Menu();
    M_Edge(0);
    M_Edge(GAME_KEY_DOWN);
    CHECK_EQ_INT(Opening_Sample().menu.selection, 1);
    M_Edge(0);
    CHECK_EQ_INT(M_Edge(GAME_KEY_OK).action, MAIN_MENU_EXTRA);
    CHECK_EQ_INT(Saves_RecordClear(&f.scores, 1, true, 0), 3);
    f.scores.sections[1].cleared++;
    Opening_BeginProgram();
    M_Menu();
    M_Edge(0);
    M_Edge(GAME_KEY_DOWN);
    CHECK_EQ_INT(Opening_Sample().menu.selection, 2);
    Arena_Free(&f.arena);
}
