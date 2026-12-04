#include "th01/scenes/title.h"

#include "th01/assets.h"
#include "th01/music.h"
#include "th01/palette.h"
#include "th01/program.h"
#include "th01/session.h"
#include "th01/settings.h"
#include "th01/sound.h"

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

static TITLE_MENU m_Menu;
const TITLE_MENU *const g_TitleMenu = &m_Menu;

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
    char characters[256];
    strcpy(characters, m_Prompt);
    for (int32_t i = 0; i < 4; i++) {
        strcat(characters, m_MainMenuItems[i]);
    }
    return GameText_Load(rom, characters, allocator, &out->font);
}

TITLE_MENU *Title_GetMenu(void)
{
    return &m_Menu;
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
    GameText_Draw(&g_Assets->title.font, text, left, top, color, &style);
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
        Video_Restore16((GFX_RECT) { 0, m_Title.line_y[i], VIDEO_WIDTH, 1 });
    }
    for (int32_t i = 0; i < 2; i++) {
        int32_t y;
        do {
            y = MasterRng_Next(&m_Menu.random) % VIDEO_HEIGHT;
        } while (m_Title.drawn_rows[y]);
        m_Title.drawn_rows[y] = true;
        m_Title.line_y[i] = y;
        Video_HorizontalLine(0, VIDEO_WIDTH - 1, y, 15);
    }
    m_Title.line_count++;
}

static void M_Window(void)
{
    Video_Copy(1, (GFX_RECT) { 0, 0, VIDEO_WIDTH, VIDEO_HEIGHT }, 0, 0, 0);
    M_Image(&g_Assets->title.window, 15);
    Palette_Import(&m_Title.palette.resource, g_Assets->title.window.palette);
    Video_Copy(0, (GFX_RECT) { 0, 0, VIDEO_WIDTH, VIDEO_HEIGHT }, 1, 0, 0);
    m_Menu.random = m_Menu.frame_rand;
    m_Title.phase = M_MAIN;
    m_Menu.entering = true;
    m_Menu.in_main = true;
}

static void M_MainMenu(void)
{
    const int32_t previous = m_Menu.selection;
    m_Menu.selection = GameInput_SenseMenu(
        &m_Menu.input, g_Tick->raw, MENU_INPUT_MAIN, 4, m_Menu.selection);
    if (m_Menu.entering) {
        m_Menu.entering = false;
        Video_Restore16((GFX_RECT) { 220, M_Top(5), 176, 5 * 20 });
        for (int32_t i = 0; i < 4; i++) {
            M_Choice(i, 5);
        }
        M_Choice(m_Menu.selection, 15);
    } else if (previous != m_Menu.selection) {
        M_Choice(previous, 5);
        M_Choice(m_Menu.selection, 15);
    }
    const bool confirm = m_Menu.input.ok || m_Menu.input.shot;
    if (confirm && m_Menu.selection < 2) {
        m_Title.exit_kind =
            m_Menu.selection == 0 ? SESSION_START : SESSION_CONTINUE;
        m_Title.phase = M_EXIT_FADE;
        m_Menu.in_main = false;
        Palette_BeginFade(
            &m_Title.fade, &m_Title.palette, PALETTE_FADE_BLACK_OUT);
        Music_Fade();
        return;
    }
    m_Menu.frame_rand++;
    Program_ClearIntro();
    // Cancel wins over the options.
    if (m_Menu.input.cancel || (confirm && m_Menu.selection == 3)) {
        Scene_Request(SCENE_NONE);
    } else if (confirm && m_Menu.selection == 2) {
        Scene_Push(SCENE_OPTIONS);
    }
}

static void M_ExitFade(void)
{
    Palette_FadeStep(&m_Title.fade, &m_Title.palette);
    if (m_Title.fade.remaining != 0) {
        return;
    }
    Session_Begin(m_Title.exit_kind, &g_Settings, m_Menu.frame_rand);
    if (m_Title.exit_kind == SESSION_START) {
        Hook_Call(PROGRAM_EVENT_START, nullptr);
    }
    Score_SyncSession();
    Scene_Request(SCENE_GAMEPLAY);
}

static void M_Prompt(void)
{
    if (m_Menu.count1 != 0) {
        m_Menu.count1 = 0;
        if (m_Title.prompt_frame % 70 < 50) {
            M_Text(m_Prompt, 244, M_Top(1), 15, GAME_TEXT_BOLD);
        } else {
            Video_Restore16((GFX_RECT) { 244, M_Top(1), 120, 16 });
        }
        m_Title.prompt_frame = (m_Title.prompt_frame + 1) % 70;
    }
}

static RESULT M_Begin(const SCENE from)
{
    const TITLE_ASSETS *const assets = &g_Assets->title;
    memset(&m_Menu, 0, sizeof(m_Menu));
    memset(&m_Title, 0, sizeof(m_Title));
    Video_SetScroll(0);
    m_Title.phase = M_FADE;
    m_Menu.random = 1;
    m_Menu.option_item_count = 4;
    m_Menu.music_mode = g_Settings.music;
    Palette_Init(&m_Title.palette);
    Video_SelectDrawingPage(1);
    Video_SelectVisiblePage(0);
    M_Image(&assets->title, -1);
    Palette_Import(&m_Title.palette.resource, assets->title.palette);
    Palette_Set(&m_Title.palette, &m_Title.palette.resource);
    Palette_ShowSolid(0, 0, 0);
    Video_Copy(1, (GFX_RECT) { 0, 0, VIDEO_WIDTH, VIDEO_HEIGHT }, 0, 0, 0);
    M_Image(&assets->revealed, -1);
    Palette_Import(&m_Title.palette.resource, assets->revealed.palette);
    Video_SelectDrawingPage(0);
    Palette_BeginFade(&m_Title.fade, &m_Title.palette, PALETTE_FADE_BLACK_IN);
    Program_ClearIntro();
    Sound_Load(M_THEME_SONG);
    Music_Play(M_THEME_SONG);
    // OP starts after a program switch, unless the logo ran first: count
    // the VSync that the switch latched.
    if (from != SCENE_LOGO) {
        m_Menu.count1 = 1;
    }
    return OK;
}

// Holds while the options run over it.
static void M_Update(void)
{
    if (!g_Tick->reference_edge || Scene_GetTop() != SCENE_TITLE) {
        return;
    }
    if (m_Title.phase == M_EXIT_FADE) {
        M_ExitFade();
        return;
    }
    m_Menu.count1++;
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
        if (m_Menu.count1 >= 100) {
            m_Menu.count1 = 0;
            m_Title.phase = M_LINES;
            M_Lines();
        }
        return;
    case M_LINES:
        m_Menu.count1 = 0;
        if (m_Title.line_count < 100) {
            M_Lines();
            return;
        }
        Video_Copy(1, (GFX_RECT) { 0, 0, VIDEO_WIDTH, VIDEO_HEIGHT }, 0, 0, 0);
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
    m_Menu.count1 = 0;
    M_MainMenu();
}

const SCENE_STRATEGY g_SceneTitle = {
    .begin = M_Begin,
    .update = M_Update,
};
