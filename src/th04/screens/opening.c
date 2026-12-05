#include "th04/screens/opening.h"

#include "th04/audio.h"
#include "th04/display/palette.h"
#include "th04/display/text.h"
#include "th04/saves.h"
#include "th04/scene.h"

#include "core/base/assert.h"
#include "pc98/zun/math16.h"

#include <string.h>

typedef enum {
    OPENING_SETUP,
    OPENING_LOGO,
    OPENING_TITLE,
    OPENING_MENU,
    OPENING_WAIT,
    OPENING_FOREIGN,
    OPENING_DEMO_FADE,
    OPENING_DEMO_HANDOFF,
    OPENING_EXIT,
    OPENING_FAILED,
} OPENING_PHASE;

static struct {
    const OPENING_ASSETS *assets;
    SESSION *session;
    WAIT_CLOCK *clock;
    INPUT_FRAME *input;
    WAIT wait;
    PALETTE_FADE demo_fade;
    OPENING_PHASE phase;
    int16_t idle;
    bool audio_started;
    bool returned;
    bool quit;
} m_Opening;

static RESULT M_LoadBank(
    VFS *const files, const char *const name, const ALLOCATOR *const allocator,
    BFNT *const out)
{
    READER reader;
    MUST(Vfs_Open(files, name, VFS_STREAM, &reader));
    const RESULT result = Bfnt_Load(&reader, allocator, out);
    Reader_Close(&reader);
    return result;
}

static void M_Title(void)
{
    m_Opening.phase = OPENING_TITLE;
    Title_Begin(
        &m_Opening.assets->title, m_Opening.clock,
        m_Opening.session->demo != 0);
}

static RESULT M_StartSound(void)
{
    MUST(Audio_BeginProcess(PROGRAM_OPENING, &m_Opening.session->options));
    m_Opening.audio_started = true;
    if (!m_Opening.session->logo_shown) {
        m_Opening.phase = OPENING_LOGO;
        MUST(Logo_Begin(
            &m_Opening.assets->logo, m_Opening.clock, m_Opening.input));
    } else {
        M_Title();
    }
    return OK;
}

static void M_ActivateBank(const BFNT *const bank)
{
    if (bank->has_palette) {
        Palette_Import(bank->palette);
    }
}

static RESULT M_Menu(void)
{
    MAIN_MENU_EVENTS events;
    const RESULT result = MainMenu_Update(m_Opening.input->actions, &events);
    g_Settings = m_Opening.session->options;
    MUST(result);
    if (events.action != MAIN_MENU_NONE) {
        m_Opening.phase = OPENING_FOREIGN;
        switch (events.action) {
        case MAIN_MENU_GAME:
        case MAIN_MENU_EXTRA:
            Session_PrepareSelection(
                m_Opening.session, events.action == MAIN_MENU_EXTRA);
            Scene_Notify(SCENE_EVENT_OPEN_SELECTION);
            break;
        case MAIN_MENU_SCORES:
            Scene_Notify(SCENE_EVENT_OPEN_SCORES);
            break;
        case MAIN_MENU_MUSIC:
            Scene_Notify(SCENE_EVENT_OPEN_MUSIC);
            break;
        case MAIN_MENU_NONE:
            break;
        }
        if (m_Opening.returned) {
            MainMenu_Return(m_Opening.input->actions);
            m_Opening.returned = false;
            return M_Menu();
        }
        return OK;
    }
    if (events.main_iteration && m_Opening.idle >= 640) {
        Session_PrepareDemo(m_Opening.session);
        Palette_BeginFade(
            &m_Opening.demo_fade, m_Opening.clock, PALETTE_BLACK_OUT, 1);
        m_Opening.phase = OPENING_DEMO_FADE;
        return OK;
    }
    m_Opening.idle = m_Opening.input->actions == 0
        ? Math16_Wrap((int32_t)m_Opening.idle + 1)
        : 0;
    Session_AdvanceMenuSeed(m_Opening.session);
    m_Opening.quit = events.quit;
    Wait_Delay(&m_Opening.wait, m_Opening.clock, 1);
    m_Opening.phase = OPENING_WAIT;
    return OK;
}

static RESULT M_Update(const INPUT_SAMPLE *const sample)
{
    while (true) {
        switch (m_Opening.phase) {
        case OPENING_SETUP: {
            const SETUP_EVENTS setup = Setup_Update(sample);
            SETTINGS settings = m_Opening.session->options;
            if (setup.bgm_committed) {
                settings.bgm = setup.bgm;
            }
            if (setup.sound_effects_committed) {
                settings.sound_effects = setup.sound_effects;
            }
            if (setup.complete) {
                settings.rank = 1;
                settings.setup_complete = true;
            }
            Session_ApplyOptions(m_Opening.session, &settings);
            g_Settings = settings;
            if (!setup.complete) {
                return OK;
            }
            Setup_End();
            MUST(M_StartSound());
            break;
        }
        case OPENING_LOGO:
            if (!Logo_Update(sample)) {
                return OK;
            }
            Logo_End();
            Session_MarkLogoShown(m_Opening.session);
            M_Title();
            break;
        case OPENING_TITLE: {
            bool complete;
            MUST(Title_Update(&complete));
            if (!complete) {
                return OK;
            }
            Title_End();
            MUST(Saves_ReadClearData());
            M_ActivateBank(&m_Opening.assets->score_numerals);
            M_ActivateBank(&m_Opening.assets->score_labels);
            MainMenu_Begin(
                &m_Opening.assets->menu, &m_Opening.assets->title.background,
                m_Opening.session, g_HighScores->extra_unlocked != 0);
            m_Opening.phase = OPENING_MENU;
            break;
        }
        case OPENING_MENU:
            Input_Reset(m_Opening.input, sample);
            return M_Menu();
        case OPENING_WAIT:
            if (!Wait_IsReady(&m_Opening.wait, m_Opening.clock)) {
                return OK;
            }
            if (m_Opening.quit) {
                m_Opening.phase = OPENING_EXIT;
            } else {
                m_Opening.phase = OPENING_MENU;
            }
            break;
        case OPENING_FOREIGN:
            if (!m_Opening.returned) {
                return OK;
            }
            MainMenu_Return(m_Opening.input->actions);
            m_Opening.returned = false;
            return M_Menu();
        case OPENING_DEMO_FADE:
            if (Palette_UpdateFade(&m_Opening.demo_fade, m_Opening.clock)) {
                m_Opening.phase = OPENING_DEMO_HANDOFF;
                Scene_Notify(SCENE_EVENT_START);
            }
            return OK;
        case OPENING_DEMO_HANDOFF:
            return OK;
        case OPENING_EXIT:
            Scene_Notify(SCENE_EVENT_SHUTDOWN);
            return OK;
        case OPENING_FAILED:
            ASSERT(false);
        }
    }
}

RESULT Opening_Load(
    VFS *const files, const TEXT_FONT *const font, const SESSION *const session,
    const ALLOCATOR *const allocator, OPENING_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    OPENING_ASSETS assets = {};
    assets.font = font;
    BFNT gaiji = {};
    MUST(M_LoadBank(files, "op/gameft.bft", allocator, &gaiji));
    MUST(Fonts_LoadGaiji(&gaiji, assets.gaiji));
    if (!session->options.setup_complete) {
        MUST(Setup_Load(files, font, allocator, &assets.setup));
    }
    if (!session->logo_shown) {
        MUST(Logo_Load(files, allocator, &assets.logo));
    }
    MUST(Title_Load(files, allocator, &assets.title));
    MUST(M_LoadBank(files, "op/scnum.bft", allocator, &assets.score_numerals));
    MUST(M_LoadBank(files, "op/hi_m.bft", allocator, &assets.score_labels));
    FAIL_IF(
        assets.score_numerals.width != 16 || assets.score_numerals.height != 16
            || assets.score_numerals.count < 10
            || assets.score_numerals.bits_per_pixel != 4
            || assets.score_labels.width != 64
            || assets.score_labels.height != 16
            || assets.score_labels.count < 10
            || assets.score_labels.bits_per_pixel != 4,
        "Invalid OP ranking banks");
    MUST(MainMenu_Load(files, font, allocator, &assets.menu));
    *out = assets;
    return OK;
}

RESULT Opening_Begin(
    const OPENING_ASSETS *const assets, SESSION *const session,
    WAIT_CLOCK *const clock, INPUT_FRAME *const input)
{
    ASSERT(m_Opening.assets == nullptr && session->program == PROGRAM_OPENING);
    ASSERT(
        session->options.setup_complete
        || assets->setup.picture.pixels != nullptr);
    ASSERT(session->logo_shown || assets->logo.picture.pixels != nullptr);
    memset(&m_Opening, 0, sizeof(m_Opening));
    m_Opening.assets = assets;
    m_Opening.session = session;
    m_Opening.clock = clock;
    m_Opening.input = input;
    Saves_BeginProcess(PROGRAM_OPENING);
    Text_Clear(TEXT_WHITE);
    Text_SetFont(assets->font, assets->gaiji);
    if (!session->options.setup_complete) {
        Setup_Begin(&assets->setup, clock, input);
        m_Opening.phase = OPENING_SETUP;
    } else {
        const RESULT result = M_StartSound();
        if (!IS_OK(result)) {
            m_Opening.phase = OPENING_FAILED;
            return result;
        }
    }
    return OK;
}

RESULT Opening_Update(const INPUT_SAMPLE *const sample)
{
    ASSERT(m_Opening.assets != nullptr);
    FAIL_IF(
        m_Opening.phase == OPENING_FAILED,
        "Opening requires End after failure");
    const RESULT result = M_Update(sample);
    if (!IS_OK(result)) {
        m_Opening.phase = OPENING_FAILED;
    }
    return result;
}

void Opening_Return(void)
{
    ASSERT(m_Opening.assets != nullptr && m_Opening.phase == OPENING_FOREIGN);
    ASSERT(!m_Opening.returned);
    m_Opening.returned = true;
}

void Opening_End(void)
{
    if (m_Opening.assets != nullptr) {
        Text_SetFont(nullptr, nullptr);
        Setup_End();
        Logo_End();
        Title_End();
        MainMenu_End();
        if (m_Opening.audio_started) {
            Audio_EndProcess();
        }
        Saves_EndProcess();
        memset(&m_Opening, 0, sizeof(m_Opening));
    }
}
