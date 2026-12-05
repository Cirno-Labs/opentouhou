#include "th03/scenes/game_over.h"

#include "th03/assets/loaders/pictures.h"
#include "th03/assets/state.h"
#include "th03/audio.h"
#include "th03/display/draw.h"
#include "th03/display/palette.h"
#include "th03/display/video.h"
#include "th03/program.h"

#include "core/base/assert.h"

#include <string.h>

typedef enum {
    M_WAIT,
    M_RESUME,
    M_EXIT,
} M_RESULT;

typedef struct {
    bool sensed;
    M_RESULT result;
} M_EVENTS;

typedef enum {
    GAME_OVER_CHOICE_IN,
    GAME_OVER_CHOICE,
    GAME_OVER_CHOICE_OUT,
    GAME_OVER_BLACK_IN,
    GAME_OVER_MEASURE,
    GAME_OVER_BLACK_OUT,
    GAME_OVER_DONE,
} GAME_OVER_PHASE;

typedef struct {
    const GAME_OVER_ASSETS *assets;
    SESSION *session;
    WAIT_CLOCK *clock;
    WAIT wait;
    PALETTE_FADE fade;
    uint64_t edge;
    GAME_OVER_PHASE phase;
    M_RESULT result;
    bool selected;
    bool held;
    bool confirm_locked;
} GAME_OVER;

static GAME_OVER m_GameOver;
static const CLIP m_Screen = { 0, 0, 639, 399 };

RESULT GameOver_Load(
    VFS *const files, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, GAME_OVER_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    MUST(Pictures_Load(files, "CONTI.PI", allocator, &out->continuing));
    MUST(Pictures_Load(files, "OVER.PI", allocator, &out->over));
    FAIL_IF(
        out->continuing.width != 640 || out->continuing.height != 400
            || out->over.width != 640 || out->over.height != 400,
        "Invalid continue background geometry");
    READER reader;
    MUST(Vfs_Open(files, "CONTI.CD2", VFS_STREAM, &reader));
    const RESULT result = Sprites_LoadCdg(&reader, allocator, &out->choices);
    Reader_Close(&reader);
    MUST(result);
    FAIL_IF(
        out->choices.width != 96 || out->choices.height != 41
            || out->choices.count != 4,
        "Invalid continue choices geometry");
    for (uint8_t digit = 0; digit < 4; digit++) {
        const char text[2] = { (char)('0' + digit), '\0' };
        MUST(Fonts_LoadGlyph(font, text, &out->digits[digit]));
    }
    return OK;
}

static void M_Fade(const GAME_OVER_PHASE phase, const PALETTE_FADE_KIND kind)
{
    m_GameOver.phase = phase;
    m_GameOver.edge = m_GameOver.clock->edges;
    Palette_BeginFade(&m_GameOver.fade, kind, 1);
}

static void M_Background(const PI_IMAGE *const image)
{
    Video_AccessPage(0);
    Video_ShowPage(0);
    Palette_SetTone(0);
    Palette_Import(image->palette);
    Palette_Show();
    Draw_Picture(image, 0, 0, false);
}

static void M_Choices(void)
{
    Draw_Sprite(
        &m_GameOver.assets->choices, m_GameOver.selected ? 0 : 2, 192, 272,
        false, false);
    Draw_Sprite(
        &m_GameOver.assets->choices, m_GameOver.selected ? 3 : 1, 352, 272,
        false, false);
}

static void M_Credits(void)
{
    ASSERT(m_GameOver.session->credits < 4);
    Draw_Text(
        &m_GameOver.assets->digits[m_GameOver.session->credits], 1, 576, 371,
        15 | 0x20);
}

static void M_Over(void)
{
    Audio_StopSong();
    Audio_LoadSong(MUSIC_GAME_OVER);
    Audio_StartSong();
    M_Fade(GAME_OVER_BLACK_IN, PALETTE_BLACK_IN);
}

static void M_Start(
    const GAME_OVER_ASSETS *const assets, SESSION *const session,
    WAIT_CLOCK *const clock)
{
    memset(&m_GameOver, 0, sizeof(m_GameOver));
    m_GameOver.assets = assets;
    m_GameOver.session = session;
    m_GameOver.clock = clock;
    m_GameOver.selected = true;
    m_GameOver.confirm_locked = session->options.fix_debouncing;
    memset(session->scores, 0, sizeof(session->scores));
    if (session->credits == 0) {
        M_Background(&assets->over);
        M_Over();
    } else {
        M_Background(&assets->continuing);
        M_Choices();
        M_Credits();
        M_Fade(GAME_OVER_CHOICE_IN, PALETTE_BLACK_IN);
    }
}

static M_EVENTS M_Step(const INPUT_FRAME *const input)
{
    M_EVENTS events = {};
    while (true) {
        switch (m_GameOver.phase) {
        case GAME_OVER_CHOICE_IN:
        case GAME_OVER_CHOICE_OUT:
        case GAME_OVER_BLACK_IN:
        case GAME_OVER_BLACK_OUT:
            if (m_GameOver.edge == m_GameOver.clock->edges) {
                return events;
            }
            m_GameOver.edge = m_GameOver.clock->edges;
            if (!Palette_FadeVSync(&m_GameOver.fade)) {
                return events;
            }
            switch (m_GameOver.phase) {
            case GAME_OVER_CHOICE_IN:
                m_GameOver.phase = GAME_OVER_CHOICE;
                break;
            case GAME_OVER_CHOICE_OUT:
                M_Background(&m_GameOver.assets->over);
                Audio_StopSong();
                Session_Continue(m_GameOver.session);
                if (m_GameOver.selected) {
                    m_GameOver.result = M_RESUME;
                    m_GameOver.phase = GAME_OVER_DONE;
                } else {
                    M_Over();
                }
                break;
            case GAME_OVER_BLACK_IN:
                m_GameOver.phase = GAME_OVER_MEASURE;
                Wait_Measure(
                    &m_GameOver.wait, m_GameOver.clock, 3, Audio_IsMusicOn(),
                    64);
                break;
            case GAME_OVER_BLACK_OUT:
                Audio_StopSong();
                m_GameOver.result = M_EXIT;
                m_GameOver.phase = GAME_OVER_DONE;
                break;
            default:
                ASSERT(false);
                break;
            }
            break;
        case GAME_OVER_CHOICE:
            if (!Wait_Ready(&m_GameOver.wait, m_GameOver.clock, false, 0)) {
                return events;
            }
            events.sensed = true;
            const uint16_t keys = input->single | input->players[0];
            const bool direction =
                (keys & (GAME_KEY_LEFT | GAME_KEY_RIGHT)) != 0;
            if (direction && !m_GameOver.held) {
                m_GameOver.selected = !m_GameOver.selected;
                M_Choices();
            }
            m_GameOver.held = direction;
            const bool confirm = (keys & (GAME_KEY_OK | GAME_KEY_SHOT)) != 0;
            m_GameOver.confirm_locked &= confirm;
            if (confirm && !m_GameOver.confirm_locked) {
                if (m_GameOver.selected) {
                    Session_UseCredit(m_GameOver.session);
                    Draw_BoxFill(&m_Screen, 576, 371, 592, 387, 0);
                    M_Credits();
                }
            } else if ((keys & GAME_KEY_CANCEL) != 0) {
                m_GameOver.selected = false;
            } else {
                Wait_Delay(&m_GameOver.wait, m_GameOver.clock, 1);
                return events;
            }
            Audio_FadeSong(3);
            M_Fade(GAME_OVER_CHOICE_OUT, PALETTE_BLACK_OUT);
            return events;
        case GAME_OVER_MEASURE:
            if (!Wait_Ready(
                    &m_GameOver.wait, m_GameOver.clock, false,
                    Audio_GetSongMeasure())) {
                return events;
            }
            M_Fade(GAME_OVER_BLACK_OUT, PALETTE_BLACK_OUT);
            break;
        case GAME_OVER_DONE:
            events.result = m_GameOver.result;
            return events;
        }
    }
}

static void M_Update(void)
{
    const M_EVENTS events = M_Step(g_Input);
    if (events.result != M_WAIT) {
        Scene_Request(
            events.result == M_RESUME ? SCENE_STAGE_INTRO : SCENE_OPENING);
    } else if (events.sensed) {
        Input_Keep(g_Input, true);
    }
}

static RESULT M_Begin(const SCENE from)
{
    Program_Enter(from);
    M_Start(&g_Assets->game_over, &g_Program.run.session, &g_Program.run.clock);
    return OK;
}

const SCENE_STRATEGY g_SceneGameOver = {
    .begin = M_Begin,
    .update = M_Update,
};
