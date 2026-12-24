#include "th01/scenes/options.h"

#include "th01/assets/state.h"
#include "th01/audio.h"
#include "th01/display/draw.h"
#include "th01/input.h"
#include "th01/session.h"
#include "th01/settings.h"
#include "th01/strings.h"
#include "th01/wait.h"

#include "core/base/memory.h"
#include "core/base/string.h"
#include "pc98/zun/menu.h"

#include <stdio.h>
#include <string.h>

#define M_TRACK_COUNT 15

typedef enum {
    M_OPTIONS,
    M_MUSIC,
    M_WAIT_OPTIONS,
    M_WAIT_MAIN,
    M_DONE,
} M_PHASE;

static const STRING m_OptionItems[5] = {
    STRING_OPTION_RANK,       STRING_OPTION_MUSIC, STRING_OPTION_PLAYER,
    STRING_OPTION_MUSIC_TEST, STRING_OPTION_QUIT,
};

static const STRING m_Difficulties[4] = {
    STRING_OPTION_DIFFICULTY_EASY,
    STRING_OPTION_DIFFICULTY_NORMAL,
    STRING_OPTION_DIFFICULTY_HARD,
    STRING_OPTION_DIFFICULTY_LUNATIC,
};

static const STRING m_MusicModes[2] = {
    STRING_OPTION_MUSIC_OFF,
    STRING_OPTION_MUSIC_FM,
};

// clang-format off
static const char *const m_Lives[5] = {
    "   3  ",
    "   4  ",
    "   5  ",
    "   6  ",
    "   7  ",
};

// clang-format on

static const STRING m_TrackTitles[15] = {
    STRING_MUSIC_ROOM_TRACK_1,  STRING_MUSIC_ROOM_TRACK_2,
    STRING_MUSIC_ROOM_TRACK_3,  STRING_MUSIC_ROOM_TRACK_4,
    STRING_MUSIC_ROOM_TRACK_5,  STRING_MUSIC_ROOM_TRACK_6,
    STRING_MUSIC_ROOM_TRACK_7,  STRING_MUSIC_ROOM_TRACK_8,
    STRING_MUSIC_ROOM_TRACK_9,  STRING_MUSIC_ROOM_TRACK_10,
    STRING_MUSIC_ROOM_TRACK_11, STRING_MUSIC_ROOM_TRACK_12,
    STRING_MUSIC_ROOM_TRACK_13, STRING_MUSIC_ROOM_TRACK_14,
    STRING_MUSIC_ROOM_TRACK_15,
};

static const MUSIC_ID m_Songs[M_TRACK_COUNT] = {
    MUSIC_REIMU, MUSIC_ZIPANGU, MUSIC_ST0,    MUSIC_ST1,      MUSIC_ST2,
    MUSIC_ST3,   MUSIC_ST4,     MUSIC_ST5,    MUSIC_POSITIVE, MUSIC_LEGEND,
    MUSIC_KAMI,  MUSIC_TENSI,   MUSIC_SYUGEN, MUSIC_ALICE,    MUSIC_IRIS,
};

static M_PHASE m_Phase;
static int32_t m_Wait;
static int32_t m_Track;
// The music mode that played as the options began.
static int32_t m_MusicMode;
// Holds the music test's confirm from its last update.
static bool m_ConfirmLocked;

const int32_t *const g_MusicTestTrack = &m_Track;

void Options_Init(void)
{
    m_Track = 0;
    m_ConfirmLocked = false;
}

static void M_Play(const int32_t track)
{
    Audio_LoadSong(m_Songs[track]);
    Audio_ForceStartSong();
}

static void M_Text(
    const char *const text, const int32_t left, const int32_t top,
    const uint8_t color)
{
    const DRAW_TEXT_STYLE style = { .weight = DRAW_TEXT_BLACK };
    Draw_Text(&g_Assets->options.font, text, left, top, color, &style);
}

static int32_t M_Top(const int32_t count)
{
    return 316 - count * 10;
}

static void M_Choice(const int32_t choice, const uint8_t color)
{
    const bool music = m_Phase == M_MUSIC;
    const int32_t top = music ? M_Top(3) + choice * 40 : M_Top(5) + choice * 20;
    Video_RestoreRect16(228, top, 176, 16);
    if (music) {
        if (choice == 0) {
            Video_RestoreRect16(228, top + 20, 192, 16);
            const char *const format = g_Strings[STRING_MUSIC_ROOM_NUMBER];
            char *const text = Str_Format(format, m_Track);
            M_Text(text, 228, top, color);
            Mem_Free(text);
            M_Text(g_Strings[m_TrackTitles[m_Track]], 228, top + 20, color);
        } else {
            M_Text(g_Strings[STRING_MUSIC_ROOM_QUIT], 228, top, color);
        }
        return;
    }
    const char *value = "";
    if (choice == 0) {
        value = g_Strings[m_Difficulties[g_Settings->difficulty]];
    } else if (choice == 1) {
        value = g_Strings[m_MusicModes[g_Settings->music]];
    } else if (choice == 2) {
        value = m_Lives[g_Settings->lives_extra];
    }
    const char *const label = g_Strings[m_OptionItems[choice]];
    char *const text = Str_Format("%s%s", label, value);
    M_Text(text, 228, top, color);
    Mem_Free(text);
}

static int32_t M_Ring(
    const int32_t value, const int32_t delta, const int32_t count)
{
    return (value + delta + count) % count;
}

static void M_Horizontal(const int32_t delta)
{
    const MENU *const menu = g_Menu;
    if (m_Phase == M_MUSIC) {
        if (menu->selection == 0) {
            m_Track = M_Ring(m_Track, delta, M_TRACK_COUNT);
        }
    } else {
        SETTINGS settings = *g_Settings;
        if (menu->selection == 0) {
            settings.difficulty = M_Ring(settings.difficulty, delta, 4);
        } else if (menu->selection == 1) {
            settings.music = M_Ring(settings.music, delta, 2);
        } else if (menu->selection == 2) {
            settings.lives_extra = M_Ring(settings.lives_extra, delta, 5);
        }
        Settings_Set(&settings);
    }
    M_Choice(menu->selection, 15);
}

// Shows the page of phase, or of the phase that its wait leads to.
static void M_Enter(const M_PHASE phase)
{
    m_Phase = phase;
    if (phase == M_MUSIC) {
        Menu_Begin(MENU_PAGE_SUB, 2, 0, 0, false);
    } else if (phase == M_WAIT_MAIN) {
        Menu_Begin(MENU_PAGE_MAIN, 4, 2, 0, true);
    } else {
        Menu_Begin(MENU_PAGE_OPTIONS, 5, 0, 0, false);
    }
}

static void M_Menu(void)
{
    const bool music = m_Phase == M_MUSIC;
    const int32_t count = music ? 2 : 5;
    const MENU_EVENTS events = Menu_Update(Input_Sense(g_InputSample));
    const int8_t selection = g_Menu->selection;
    if (events.redraw) {
        const int32_t erased = music ? 5 : 4;
        Video_RestoreRect16(220, M_Top(erased), 176, erased * 20);
        for (int32_t i = 0; i < count; i++) {
            M_Choice(i, 5);
        }
        M_Choice(selection, 15);
    } else if (events.moved_from >= 0) {
        M_Choice(events.moved_from, 5);
        M_Choice(selection, 15);
    }
    if (events.adjust == 1 || events.adjust == MENU_ADJUST_BOTH) {
        M_Horizontal(1);
    }
    if (events.adjust == -1 || events.adjust == MENU_ADJUST_BOTH) {
        M_Horizontal(-1);
    }
    if (!music) {
        if (events.chosen == 4 || events.cancel) {
            M_Enter(M_WAIT_MAIN);
        } else if (events.chosen == 3) {
            M_Enter(M_MUSIC);
        }
    } else {
        const bool quit = events.chosen == 1 || events.cancel;
        if (quit) {
            M_Enter(M_WAIT_OPTIONS);
        }
        const bool locked = m_ConfirmLocked;
        m_ConfirmLocked = events.chosen >= 0;
        if (!quit && events.chosen == 0
            && !(g_Settings->fix_debouncing && locked)) {
            M_Play(m_Track);
        }
    }
    Input_ClearIntro();
    Session_AdvanceFrame();
}

static void M_Wait(void)
{
    if (m_Wait == 0) {
        if (m_Phase == M_WAIT_MAIN && g_Settings->music != m_MusicMode) {
            m_MusicMode = g_Settings->music;
            if (m_MusicMode == SETTINGS_MUSIC_OFF) {
                Audio_ForceStopSong();
            } else {
                M_Play(0);
            }
        }
        m_Wait = 15;
        // Finish the menu loop's frame_delay(1) before its longer wait.
        Wait_ResetFrame();
        return;
    }
    if (--m_Wait == 0) {
        m_Phase = m_Phase == M_WAIT_MAIN ? M_DONE : M_OPTIONS;
        Session_AdvanceFrame();
        Wait_ResetFrame();
        Input_ClearIntro();
    }
}

static RESULT M_Begin(const SCENE from)
{
    M_Enter(M_OPTIONS);
    m_Wait = 0;
    m_MusicMode = g_Settings->music;
    return OK;
}

// Pops on the tick after its wait, so that the main menu runs that tick.
static void M_Update(void)
{
    if (!Wait_TickEdge()) {
        return;
    }
    if (m_Phase == M_DONE) {
        Scene_Notify(SCENE_EVENT_DONE);
        return;
    }
    if (m_Phase == M_WAIT_OPTIONS || m_Phase == M_WAIT_MAIN) {
        M_Wait();
        return;
    }
    Wait_ResetFrame();
    M_Menu();
}

const SCENE_STRATEGY g_SceneOptions = {
    .begin = M_Begin,
    .update = M_Update,
};
