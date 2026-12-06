#include "th01/scenes/title.h"

#include "th01/assets/state.h"
#include "th01/display/palette.h"
#include "th01/input.h"
#include "th01/menu.h"
#include "th01/music.h"
#include "th01/program.h"
#include "th01/rng.h"
#include "th01/scenes/options.h"
#include "th01/session.h"
#include "th01/settings.h"
#include "th01/sound.h"
#include "th01/wait.h"

#include "core/base/assert.h"
#include "core/base/hook.h"
#include "pc98/zun/master_rng.h"
#include "pc98/zun/pf.h"

#include <string.h>

#define M_THEME_SONG 15

typedef enum {
    M_FADE,
    M_HOLD,
    M_LINES,
    M_PROMPT,
    M_MAIN,
    M_EXIT_FADE,
} M_PHASE;

static const char *const m_MainMenuItems[4] = {
    "   ＳＴＡＲＴ   ",
    "ＣＯＮＴＩＮＵＥ",
    "　ＯＰＴＩＯＮ　",
    "　　ＱＵＩＴ　　",
};

static const char m_Prompt[] = " ＨＩＴ　ＫＥＹ";

static struct {
    M_PHASE phase;
    PALETTE_STATE palette;
    PALETTE_FADE fade;
    SESSION_BEGIN exit_kind;
    int32_t line_count;
    int32_t line_y[2];
    int32_t prompt_frame;
    bool drawn_rows[VIDEO_HEIGHT];
} m_Title;

static RESULT M_LoadImage(
    VFS *const vfs, const char *const name, const ALLOCATOR *const allocator,
    PI_IMAGE *const out)
{
    READER reader;
    MUST(Vfs_Open(vfs, name, VFS_IN_MEMORY, &reader));
    RESULT result = Pi_Load(&reader, allocator, out);
    Reader_Close(&reader);
    if (IS_OK(result)
        && (out->width != VIDEO_WIDTH || out->height != VIDEO_HEIGHT)) {
        result = FAIL("%s must be a 640 by 400 image", name);
    }
    return result;
}

RESULT Title_MountArchive(VFS *const vfs)
{
    const char *name = "東方靈異.伝";
    if (!Vfs_Exists(vfs, name)) {
        name = "\x93\x8c\x95\xfb\xe8\xcb\x88\xd9.\x93\x60";
    }
    FAIL_IF(!Vfs_Exists(vfs, name), "Missing TH01 data archive: 東方靈異.伝");
    READER file;
    MUST(Vfs_Open(vfs, name, VFS_STREAM, &file));
    VFS_SOURCE *source;
    MUST(Pf_Open(&file, PF_TH01, name, &g_HeapAllocator, &source));
    Vfs_MountSource(vfs, "", source, 1);
    return OK;
}

RESULT Title_LoadAssets(
    VFS *const vfs, const FONT_ROM *const rom, const ALLOCATOR *const allocator,
    TITLE_ASSETS *const out)
{
    *out = (TITLE_ASSETS) {};
    MUST(M_LoadImage(vfs, "REIIDEN2.grp", allocator, &out->title));
    MUST(M_LoadImage(vfs, "REIIDEN3.grp", allocator, &out->revealed));
    MUST(M_LoadImage(vfs, "op_win.grp", allocator, &out->window));
    char code_points[256];
    strcpy(code_points, m_Prompt);
    for (int32_t i = 0; i < 4; i++) {
        strcat(code_points, m_MainMenuItems[i]);
    }
    return Text_Load(rom, code_points, allocator, &out->font);
}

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
    const uint8_t color, const GAME_TEXT_WEIGHT weight)
{
    const GAME_TEXT_STYLE style = { .weight = weight };
    Text_Draw(&g_Assets->title.font, text, left, top, color, &style);
}

static int32_t M_Top(const int32_t count)
{
    return 316 - count * 10;
}

static void M_Choice(const int32_t choice, const uint8_t color)
{
    M_Text(
        m_MainMenuItems[choice], 244, M_Top(4) + choice * 20, color,
        GAME_TEXT_BLACK);
}

static void M_Lines(void)
{
    for (int32_t i = 0; i < 2; i++) {
        Video_RestoreRect16(
            (GFX_RECT) { 0, m_Title.line_y[i], VIDEO_WIDTH, 1 });
    }
    for (int32_t i = 0; i < 2; i++) {
        int32_t y;
        do {
            y = MasterRng_Next(&g_Rng) % VIDEO_HEIGHT;
        } while (m_Title.drawn_rows[y]);
        m_Title.drawn_rows[y] = true;
        m_Title.line_y[i] = y;
        Video_HorizontalLine(0, VIDEO_WIDTH - 1, y, 15);
    }
    m_Title.line_count++;
}

static void M_Window(void)
{
    Video_CopyRect(1, (GFX_RECT) { 0, 0, VIDEO_WIDTH, VIDEO_HEIGHT }, 0, 0, 0);
    M_Image(&g_Assets->title.window, 15);
    Palette_Import(&m_Title.palette.resource, g_Assets->title.window.palette);
    Video_CopyRect(0, (GFX_RECT) { 0, 0, VIDEO_WIDTH, VIDEO_HEIGHT }, 1, 0, 0);
    m_Title.phase = M_MAIN;
    Rng_Seed(g_Session->frame_rand);
    Menu_Begin(MENU_PAGE_MAIN, 4, 0, 0, true);
}

static void M_MainMenu(void)
{
    const MENU_EVENTS events = Menu_Update(Input_SenseMenu(g_Tick->raw));
    const int8_t selection = g_Menu->selection;
    if (events.redraw) {
        Video_RestoreRect16((GFX_RECT) { 220, M_Top(5), 176, 5 * 20 });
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
        Palette_BeginFade(
            &m_Title.fade, &m_Title.palette, PALETTE_FADE_BLACK_OUT);
        Music_Fade();
        return;
    }
    Session_AdvanceFrame();
    Program_ClearIntro();
    // Cancel wins over the options.
    if (events.cancel || events.chosen == 3) {
        Scene_Notify(SCENE_EVENT_SHUTDOWN);
    } else if (events.chosen == 2) {
        Scene_Notify(SCENE_EVENT_OPEN_OPTIONS);
    }
}

static void M_ExitFade(void)
{
    Wait_ResetFrame();
    Palette_FadeStep(&m_Title.fade, &m_Title.palette);
    if (m_Title.fade.remaining != 0) {
        return;
    }
    Session_Begin(m_Title.exit_kind, g_Settings);
    if (m_Title.exit_kind == SESSION_START) {
        Session_Announce();
    }
    Score_SyncSession();
    Scene_Notify(SCENE_EVENT_START);
}

static void M_Prompt(void)
{
    if (Wait_DelayReady(1)) {
        if (m_Title.prompt_frame % 70 < 50) {
            M_Text(m_Prompt, 244, M_Top(1), 15, GAME_TEXT_BOLD);
        } else {
            Video_RestoreRect16((GFX_RECT) { 244, M_Top(1), 120, 16 });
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
    Rng_Seed(1);
    Options_Init();
    Palette_Init(&m_Title.palette);
    Video_SelectDrawingPage(1);
    Video_SelectVisiblePage(0);
    M_Image(&assets->title, -1);
    Palette_Import(&m_Title.palette.resource, assets->title.palette);
    Palette_Set(&m_Title.palette, &m_Title.palette.resource);
    Palette_ShowSolid(0, 0, 0);
    Video_CopyRect(1, (GFX_RECT) { 0, 0, VIDEO_WIDTH, VIDEO_HEIGHT }, 0, 0, 0);
    M_Image(&assets->revealed, -1);
    Palette_Import(&m_Title.palette.resource, assets->revealed.palette);
    Video_SelectDrawingPage(0);
    Palette_BeginFade(&m_Title.fade, &m_Title.palette, PALETTE_FADE_BLACK_IN);
    Program_ClearIntro();
    Sound_Load(M_THEME_SONG);
    Music_Play(M_THEME_SONG);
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
    if (!g_Tick->reference_edge) {
        return;
    }
    if (m_Title.phase == M_EXIT_FADE) {
        M_ExitFade();
        return;
    }
    switch (m_Title.phase) {
    case M_FADE: {
        const bool stepped = Palette_FadeStep(&m_Title.fade, &m_Title.palette);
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
        Video_CopyRect(
            1, (GFX_RECT) { 0, 0, VIDEO_WIDTH, VIDEO_HEIGHT }, 0, 0, 0);
        m_Title.phase = M_PROMPT;
        [[fallthrough]];
    case M_PROMPT:
        if (!g_Tick->intro_pressed) {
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

const SCENE_STRATEGY g_SceneTitle = {
    .begin = M_Begin,
    .update = M_Update,
};
