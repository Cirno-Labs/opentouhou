#include "th01/scenes/title.h"

#include "th01/assets/state.h"
#include "th01/audio.h"
#include "th01/display/colors.h"
#include "th01/display/draw.h"
#include "th01/high_scores.h"
#include "th01/input.h"
#include "th01/scenes/options.h"
#include "th01/session.h"
#include "th01/settings.h"
#include "th01/strings.h"
#include "th01/wait.h"

#include "core/base/assert.h"
#include "core/base/hook.h"
#include "pc98/zun/menu.h"
#include "pc98/zun/random.h"

#include <string.h>

typedef enum {
    M_FADE,
    M_HOLD,
    M_LINES,
    M_PROMPT,
    M_MAIN,
    M_EXIT_FADE,
    M_QUIT_BEGIN,
    M_QUIT_FADE,
    M_QUIT_DONE,
} M_PHASE;

static const STRING m_MainMenuItems[4] = {
    STRING_TITLE_START,
    STRING_TITLE_CONTINUE,
    STRING_TITLE_OPTION,
    STRING_TITLE_QUIT,
};

static struct {
    M_PHASE phase;
    COLORS_FADE fade;
    SESSION_BEGIN exit_kind;
    int32_t line_count;
    int32_t line_y[2];
    int32_t prompt_frame;
    bool drawn_rows[VIDEO_HEIGHT];
} m_Title;

static void M_Image(const PI_IMAGE *const image, const int32_t key)
{
    const VIDEO_IMAGE view = {
        .pixels = image->pixels,
        .width = image->width,
        .height = image->height,
        .stride = image->width,
        .key = key,
    };
    Video_Blit(&view, (GFX_RECT) { 0, 0, image->width, image->height }, 0, 0);
}

static void M_Text(
    const char *const text, const int32_t left, const int32_t top,
    const uint8_t color, const DRAW_TEXT_WEIGHT weight)
{
    const DRAW_TEXT_STYLE style = { .weight = weight };
    Draw_Text(&g_Assets->title.font, text, left, top, color, &style);
}

static int32_t M_Top(const int32_t count)
{
    return 316 - count * 10;
}

static void M_Choice(const int32_t choice, const uint8_t color)
{
    M_Text(
        g_Strings[m_MainMenuItems[choice]], 244, M_Top(4) + choice * 20, color,
        DRAW_TEXT_BLACK);
}

static void M_Lines(void)
{
    for (int32_t i = 0; i < 2; i++) {
        Video_RestoreRect16(0, m_Title.line_y[i], VIDEO_WIDTH, 1);
    }
    for (int32_t i = 0; i < 2; i++) {
        int32_t y;
        do {
            y = Random_U15() % VIDEO_HEIGHT;
        } while (m_Title.drawn_rows[y]);
        m_Title.drawn_rows[y] = true;
        m_Title.line_y[i] = y;
        Video_HorizontalLine(0, VIDEO_WIDTH - 1, y, 15);
    }
    m_Title.line_count++;
}

static void M_Window(void)
{
    Video_CopyRect(1, 0, 0, VIDEO_WIDTH, VIDEO_HEIGHT, 0, 0, 0);
    M_Image(&g_Assets->title.window, 15);
    Colors_ImportResource(g_Assets->title.window.palette);
    Video_CopyRect(0, 0, 0, VIDEO_WIDTH, VIDEO_HEIGHT, 1, 0, 0);
    m_Title.phase = M_MAIN;
    Random_Seed(g_Session->frame_rand);
    Menu_Begin(MENU_PAGE_MAIN, 4, 0, 0, true);
}

static void M_MainMenu(void)
{
    const MENU_EVENTS events = Menu_Update(Input_Sense(g_InputSample));
    const int8_t selection = g_Menu->selection;
    if (events.redraw) {
        Video_RestoreRect16(220, M_Top(5), 176, 5 * 20);
        for (int32_t i = 0; i < 4; i++) {
            M_Choice(i, 5);
        }
        M_Choice(selection, 15);
    } else if (events.moved_from >= 0) {
        M_Choice(events.moved_from, 5);
        M_Choice(selection, 15);
    }
    if (events.chosen == 0 || events.chosen == 1) {
        m_Title.exit_kind =
            events.chosen == 0 ? SESSION_START : SESSION_CONTINUE;
        m_Title.phase = M_EXIT_FADE;
        Menu_End();
        Colors_BeginFade(&m_Title.fade, COLORS_FADE_BLACK_OUT);
        Audio_ForceFadeSong(1);
        return;
    }
    Session_AdvanceFrame();
    Input_ClearIntro();
    // Cancel wins over the options.
    if (events.cancel || events.chosen == 3) {
        m_Title.phase = M_QUIT_BEGIN;
    } else if (events.chosen == 2) {
        Scene_Notify(SCENE_EVENT_OPEN_OPTIONS);
    }
}

static void M_ExitFade(void)
{
    Wait_ResetFrame();
    Colors_FadeStep(&m_Title.fade);
    if (m_Title.fade.remaining != 0) {
        return;
    }
    Session_Begin(m_Title.exit_kind, g_Settings);
    if (m_Title.exit_kind == SESSION_START) {
        Session_Announce();
    }
    HighScores_SyncSession();
    Scene_Notify(SCENE_EVENT_START);
}

// After the menu loop's last VSync, OP clears both pages and removes its
// counter interrupt before the shutdown palette fade.
static void M_Quit(void)
{
    if (m_Title.phase == M_QUIT_BEGIN) {
        Audio_ForceStopSong();
        Menu_End();
        Video_AccessPage(1);
        Video_Clear();
        Video_AccessPage(0);
        Video_Clear();
        Wait_Mask(true);
        Colors_BeginFade(&m_Title.fade, COLORS_FADE_BLACK_OUT);
        m_Title.phase = M_QUIT_FADE;
    }
    Wait_ResetFrame();
    Colors_FadeStep(&m_Title.fade);
    if (m_Title.fade.remaining == 0) {
        m_Title.phase = M_QUIT_DONE;
    }
}

static void M_Prompt(void)
{
    if (Wait_DelayReady(1)) {
        if (m_Title.prompt_frame % 70 < 50) {
            M_Text(
                g_Strings[STRING_TITLE_PROMPT], 244, M_Top(1), 15,
                DRAW_TEXT_BOLD);
        } else {
            Video_RestoreRect16(244, M_Top(1), 120, 16);
        }
        m_Title.prompt_frame = (m_Title.prompt_frame + 1) % 70;
    }
}

static RESULT M_Begin(const SCENE from)
{
    const TITLE_ASSETS *const assets = &g_Assets->title;
    memset(&m_Title, 0, sizeof(m_Title));
    Video_SetScroll(0);
    m_Title.phase = M_FADE;
    Menu_End();
    Session_Reseed(0);
    Random_Seed(1);
    Options_Init();
    Colors_Init();
    Video_AccessPage(1);
    Video_ShowPage(0);
    M_Image(&assets->title, -1);
    Colors_ImportResource(assets->title.palette);
    Colors_Set(&g_Colors->resource);
    Colors_ShowSolid(0, 0, 0);
    Video_CopyRect(1, 0, 0, VIDEO_WIDTH, VIDEO_HEIGHT, 0, 0, 0);
    M_Image(&assets->revealed, -1);
    Colors_ImportResource(assets->revealed.palette);
    Video_AccessPage(0);
    Colors_BeginFade(&m_Title.fade, COLORS_FADE_BLACK_IN);
    Input_ClearIntro();
    Audio_LoadSong(MUSIC_REIMU);
    Audio_ForceStartSong();
    // OP starts after a program switch, unless the logo ran first: count
    // the VSync that the switch latched.
    if (from == SCENE_LOGO) {
        Wait_ResetFrame();
    } else {
        Wait_BeginProgram();
    }
    return OK;
}

static void M_Update(void)
{
    // The fade's final delay(10) resumes on the next host tick.
    if (m_Title.phase == M_QUIT_DONE) {
        Scene_Notify(SCENE_EVENT_SHUTDOWN);
        return;
    }
    if (!Wait_TickEdge()) {
        return;
    }
    if (m_Title.phase == M_QUIT_BEGIN || m_Title.phase == M_QUIT_FADE) {
        M_Quit();
        return;
    }
    if (m_Title.phase == M_EXIT_FADE) {
        M_ExitFade();
        return;
    }
    switch (m_Title.phase) {
    case M_FADE: {
        const bool stepped = Colors_FadeStep(&m_Title.fade);
        ASSERT(stepped);
        if (m_Title.fade.remaining == 0) {
            m_Title.phase = M_HOLD;
        }
        return;
    }
    case M_HOLD:
        if (Wait_DelayReady(100)) {
            m_Title.phase = M_LINES;
            M_Lines();
        }
        return;
    case M_LINES:
        Wait_ResetFrame();
        if (m_Title.line_count < 100) {
            M_Lines();
            return;
        }
        Video_CopyRect(1, 0, 0, VIDEO_WIDTH, VIDEO_HEIGHT, 0, 0, 0);
        m_Title.phase = M_PROMPT;
        [[fallthrough]];
    case M_PROMPT:
        if (!Input_IntroPressed()) {
            M_Prompt();
            return;
        }
        M_Window();
        break;
    default:
        break;
    }
    Wait_ResetFrame();
    M_MainMenu();
}

const MENU_STRATEGY g_TitleMenu = {
    .up = GAME_KEY_UP,
    .down = GAME_KEY_DOWN,
    .left = GAME_KEY_LEFT,
    .right = GAME_KEY_RIGHT,
    .confirm = GAME_KEY_OK | GAME_KEY_SHOT,
    .cancel = GAME_KEY_CANCEL,
    .edge_keys = true,
    .edge_apart_page = MENU_PAGE_MAIN,
};

const SCENE_STRATEGY g_SceneTitle = {
    .begin = M_Begin,
    .update = M_Update,
};
