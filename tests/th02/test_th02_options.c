#include "tests/test.h"
#include "tests/th02/fakes/tram.h"
#include "th02/display/video.h"
#include "th02/input.h"
#include "th02/screens/main_menu.h"

#include "core/base/arena.h"

#include <string.h>

typedef struct {
    OPTIONS_MENU_SOUND_EVENT events[16];
    size_t count;
} TRACE;

static void M_RecordSound(
    void *const context, const OPTIONS_MENU_SOUND_EVENT *const event)
{
    TRACE *const trace = context;
    if (trace->count < 16) {
        trace->events[trace->count++] = *event;
    }
}

static void M_Begin(
    TH02_SESSION *const session, TH02_SETTINGS *const settings,
    OPTIONS_MENU_SOUND *const sound)
{
    MainMenu_Init();
    MainMenu_Begin(
        session, settings, nullptr, nullptr, sound, nullptr, false, 1);
    MainMenu_Update(0);
    for (int i = 0; i < 2; i++) {
        MainMenu_Update(GAME_KEY_DOWN);
        MainMenu_Update(0);
    }
    CHECK_EQ_INT(MainMenu_Update(GAME_KEY_SHOT).action, MAIN_MENU_OPTIONS);
    CHECK(MainMenu_Sample().in_options);
}

static void M_Select(const int row)
{
    for (int i = 0; i < row; i++) {
        Options_Update(GAME_KEY_DOWN);
        Options_Update(0);
    }
}

TEST(option_gate_requires_release_and_does_not_reset_idle)
{
    TH02_SESSION session = {};
    TH02_SETTINGS settings = { 1, 1, 3, 2, false, true };
    OPTIONS_MENU_SOUND sound = {};
    M_Begin(&session, &settings, &sound);
    const int32_t before = session.frame;
    OPTIONS_MENU_EVENTS events = Options_Update(GAME_KEY_RIGHT);
    CHECK(events.wait_frame && !events.return_main);
    CHECK_EQ_INT(settings.difficulty, 1);
    Options_Update(GAME_KEY_CANCEL);
    CHECK(MainMenu_Sample().in_options);
    Options_Update(0);
    Options_Update(GAME_KEY_RIGHT | GAME_KEY_LEFT);
    CHECK_EQ_INT(settings.difficulty, 1);
    CHECK_EQ_INT(session.frame, before + 4);
    CHECK(!Options_Sample().input);
}

TEST(music_changes_preserve_probe_latch_and_both_direction_requests)
{
    TH02_SESSION session = {};
    TH02_SETTINGS settings = { 1, 1, 3, 2, false, true };
    TRACE trace = {};
    OPTIONS_MENU_SOUND sound = {
        .midi_possible = true,
        .fm_possible = true,
        .active = true,
        .emit = M_RecordSound,
        .context = &trace,
    };
    M_Begin(&session, &settings, &sound);
    Options_Update(0);
    M_Select(1);
    Options_Update(GAME_KEY_RIGHT | GAME_KEY_LEFT);
    CHECK_EQ_INT(settings.music, TH02_MUSIC_FM);
    CHECK_EQ_INT(trace.count, 6);
    for (size_t i = 0; i < trace.count; i++) {
        CHECK_EQ_INT(trace.events[i].action, i % 3);
    }
    CHECK(!trace.events[0].midi_active && trace.events[0].active);
    CHECK(trace.events[1].midi_active && trace.events[2].midi_active);
    CHECK(trace.events[3].midi_active && trace.events[3].active);
    CHECK(!trace.events[5].midi_active && !trace.events[5].active);
    CHECK(sound.fm_possible && !sound.active && !sound.midi_active);
    settings.music = TH02_MUSIC_MIDI;
    sound.active = sound.midi_active = true;
    trace.count = 0;
    Options_Update(0);
    Options_Update(GAME_KEY_RIGHT);
    CHECK_EQ_INT(settings.music, TH02_MUSIC_OFF);
    CHECK_EQ_INT(trace.count, 1);
    CHECK_EQ_INT(trace.events[0].action, OPTIONS_MENU_SOUND_STOP);
    CHECK(trace.events[0].midi_active && trace.events[0].active);
    CHECK(!trace.events[0].fm_possible);
    CHECK(sound.midi_active && !sound.active && !sound.fm_possible);
}

TEST(reset_restores_defaults_and_the_resident_reset_marker)
{
    TH02_SESSION session = { .score = 1234,
                             .reduce_effects = true,
                             .unused_2 = -7 };
    TH02_SETTINGS settings = { 3, 0, 0, 4, true, false };
    TRACE trace = {};
    OPTIONS_MENU_SOUND sound = {
        .fm_available = true,
        .midi_possible = true,
        .midi_active = true,
        .emit = M_RecordSound,
        .context = &trace,
    };
    M_Begin(&session, &settings, &sound);
    Options_Update(0);
    M_Select(5);
    Options_Update(GAME_KEY_SHOT);
    CHECK_EQ_INT(settings.difficulty, 1);
    CHECK_EQ_INT(settings.music, 1);
    CHECK_EQ_INT(settings.bombs, 3);
    CHECK_EQ_INT(settings.lives, 2);
    CHECK(!settings.fix_bomb_transition_overread);
    CHECK(!settings.reduce_effects && !session.reduce_effects);
    CHECK_EQ_INT(session.unused_2, 1);
    CHECK_EQ_INT(session.score, 1234);
    CHECK_EQ_INT(trace.count, 3);
    CHECK(trace.events[0].midi_active && !trace.events[0].active);
    CHECK(!trace.events[2].midi_active && trace.events[2].active);
    CHECK(sound.fm_possible && sound.active && !sound.midi_active);
}

TEST(cancel_returns_to_main_after_the_frame_and_requires_release_again)
{
    TH02_SESSION session = {};
    TH02_SETTINGS settings = { 1, 1, 3, 2, false, true };
    OPTIONS_MENU_SOUND sound = {};
    M_Begin(&session, &settings, &sound);
    const int32_t before = session.frame;
    Options_Update(0);
    const OPTIONS_MENU_EVENTS events = Options_Update(GAME_KEY_CANCEL);
    CHECK(events.wait_frame && events.return_main);
    CHECK(!MainMenu_Sample().in_options && !Options_Sample().ready);
    CHECK_EQ_INT(MainMenu_Sample().selection, 3);
    CHECK_EQ_INT(session.frame, before + 2);
    CHECK(!Options_Update(GAME_KEY_CANCEL).wait_frame);
    const MAIN_MENU_EVENTS back = MainMenu_Update(GAME_KEY_CANCEL);
    CHECK(back.wait_frame && !back.quit);
    CHECK_EQ_INT(MainMenu_Sample().idle_frame, 1);
    CHECK_EQ_INT(session.frame, before + 3);
}

typedef struct {
    ARENA arena;

    GAIJI glyphs;
    TITLE_ASSETS assets;
    TH02_SESSION session;
    TH02_SETTINGS settings;
    OPTIONS_MENU_TEXT text[3];
    OPTIONS_MENU_SOUND sound;
    TRAM_CONSOLE console;
    MENU_NAV nav;
    uint16_t idle_frame;
    OPTIONS_MENU_CONTEXT context;
} RENDER_FIXTURE;

static void M_RenderInit(RENDER_FIXTURE *const f, const int8_t selection)
{
    Draw_ChargerInit();
    Text_InitRam();
    memset(f, 0, sizeof(*f));
    Arena_Init(&f->arena, "Options renderer test", 1024 * 1024);
    Video_Init(Arena_Allocator(&f->arena));
    memset(g_Video.pages[0], 9, VIDEO_PAGE_SIZE);
    memset(g_Video.pages[1], 6, VIDEO_PAGE_SIZE);
    memset(&fake_Tram, 0x99, sizeof(fake_Tram));
    f->settings = (TH02_SETTINGS) { 1, 1, 3, 2, false, true };
    f->assets.glyphs = &f->glyphs;
    Text_ConsoleInit(&f->console, 0x81);
    f->console.cursor_column = 31;
    f->console.cursor_row = 7;
    f->nav = (MENU_NAV) { .selection = selection, .in_option = true };
    f->context = (OPTIONS_MENU_CONTEXT) {
        .session = &f->session,
        .settings = &f->settings,
        .assets = &f->assets,
        .text = f->text,
        .sound = &f->sound,
        .console = &f->console,
        .clear_attribute = 5,
        .nav = &f->nav,
        .idle_frame = &f->idle_frame,
    };
    Options_Init();
    Options_Begin(&f->context);
}

TEST(options_clear_uses_the_shared_console_cursor_and_live_attribute)
{
    RENDER_FIXTURE f;
    M_RenderInit(&f, 0);
    f.console.cursor_visible = f.console.system_line_visible = false;
    Menu_Clear(&f.console, 5);
    CHECK_EQ_INT(f.console.cursor_column, 0);
    CHECK_EQ_INT(f.console.cursor_row, 0);
    CHECK_EQ_INT(fake_Tram.attributes[0], 0x81);
    CHECK_EQ_INT(fake_Tram.attributes[2000], 0x9999);
    CHECK_EQ_INT(g_Video.pages[0][0], 9);
    CHECK(!f.console.cursor_visible && !f.console.system_line_visible);
    Arena_Free(&f.arena);
}

TEST(option_values_restore_the_source_width_and_select_page_zero)
{
    RENDER_FIXTURE f;
    M_RenderInit(&f, 2);
    f.glyphs.rows[0xa3][0] = 0x8000;
    g_Video.drawing_page = g_Video.visible_page = 1;
    CHECK(Options_Update(0).wait_frame);
    CHECK_EQ_INT(g_Video.drawing_page, 0);
    CHECK_EQ_INT(g_Video.visible_page, 0);
    CHECK_EQ_INT(fake_Tram.codes[18 * 80 + 49], 0x2357);
    CHECK_EQ_INT(fake_Tram.attributes[18 * 80 + 49], TRAM_WHITE);
    CHECK_EQ_INT(fake_Tram.attributes[19 * 80 + 49], TRAM_YELLOW);
    memset(g_Video.pages[1], 3, VIDEO_PAGE_SIZE);
    Options_Update(GAME_KEY_DOWN);
    CHECK_EQ_INT(fake_Tram.attributes[18 * 80 + 49], TRAM_YELLOW);
    CHECK_EQ_INT(fake_Tram.attributes[19 * 80 + 49], TRAM_WHITE);
    for (size_t i = 0; i < VIDEO_PAGE_SIZE; i++) {
        const bool restored =
            i / 640 >= 292 && i / 640 < 324 && i % 640 >= 392 && i % 640 < 424;
        CHECK_EQ_INT(
            g_Video.pages[0][i],
            i == 292 * 640 + 396 || i == 308 * 640 + 396 ? 0
                : restored                               ? 3
                : i < VIDEO_VISIBLE_SIZE                 ? 6
                                                         : 9);
        CHECK_EQ_INT(g_Video.pages[1][i], 3);
    }
    Arena_Free(&f.arena);
}

TEST(option_rank_and_music_keep_source_alignment_and_swapped_font_slots)
{
    RENDER_FIXTURE f;
    M_RenderInit(&f, 1);
    f.settings.music = TH02_MUSIC_MIDI;
    Options_Update(0);
    CHECK_EQ_INT(fake_Tram.codes[16 * 80 + 42], 0x4f57);
    CHECK_EQ_INT(fake_Tram.codes[16 * 80 + 44], 0x3657);
    CHECK_EQ_INT(fake_Tram.codes[16 * 80 + 50], 0x3757);
    CHECK_EQ_INT(fake_Tram.attributes[16 * 80 + 50], TRAM_YELLOW);
    CHECK_EQ_INT(fake_Tram.codes[17 * 80 + 24], 0x3757);
    CHECK_EQ_INT(fake_Tram.codes[17 * 80 + 47], 0x3757);
    CHECK_EQ_INT(fake_Tram.codes[17 * 80 + 53], 0x3257);
    CHECK_EQ_INT(fake_Tram.attributes[17 * 80 + 54], TRAM_WHITE);
    Arena_Free(&f.arena);
}

TEST(option_commands_preserve_charger_and_init_keeps_hidden_tails)
{
    RENDER_FIXTURE f;
    M_RenderInit(&f, 5);
    Draw_ChargerSetColor(7);
    Draw_ChargerSetPlanes(1);
    Options_Update(0);
    CHECK_EQ_INT(fake_Tram.codes[21 * 80 + 35], 0x3b57);
    CHECK_EQ_INT(fake_Tram.attributes[21 * 80 + 35], TRAM_WHITE);
    CHECK_EQ_INT(fake_Tram.codes[23 * 80 + 36], 0x3a57);
    CHECK_EQ_INT(fake_Tram.attributes[23 * 80 + 36], TRAM_YELLOW);
    CHECK_EQ_INT(g_Video.drawing_page, 0);
    CHECK_EQ_INT(g_Video.visible_page, 0);
    CHECK_EQ_INT(g_Grcg->mode, 0);
    for (size_t i = 0; i < VIDEO_PAGE_SIZE; i++) {
        CHECK_EQ_INT(g_Video.pages[0][i], i < VIDEO_VISIBLE_SIZE ? 6 : 9);
        CHECK_EQ_INT(g_Video.pages[1][i], 6);
    }
    CHECK_EQ_INT(fake_Tram.codes[0], ' ');
    CHECK_EQ_INT(fake_Tram.attributes[0], 0x81);
    for (size_t i = 2000; i < TRAM_PLANE_CELLS; i++) {
        CHECK_EQ_INT(fake_Tram.codes[i], 0x9999);
        CHECK_EQ_INT(fake_Tram.attributes[i], 0x9999);
    }
    Arena_Free(&f.arena);
}
