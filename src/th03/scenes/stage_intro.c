#include "th03/scenes/stage_intro.h"

#include "th03/assets/loaders/data.h"
#include "th03/assets/loaders/pictures.h"
#include "th03/assets/loaders/stage_intro.h"
#include "th03/assets/state.h"
#include "th03/audio.h"
#include "th03/display/draw.h"
#include "th03/display/text.h"
#include "th03/display/video.h"
#include "th03/gameplay.h"
#include "th03/input.h"
#include "th03/scenes/select.h"
#include "th03/settings.h"
#include "th03/wait.h"

#include "core/base/assert.h"
#include "core/host.h"
#include "pc98/zun/palette.h"

#include <stdio.h>
#include <string.h>

typedef struct {
    MUSIC_ID music;
    uint8_t enemy;
    bool load_music;
    bool clear_single;
    bool sensed;
    bool complete;
} M_EVENTS;

typedef enum {
    STAGE_INTRO_BLACK_IN,
    STAGE_INTRO_HOLD,
    STAGE_INTRO_WHITE_OUT,
    STAGE_INTRO_WHITE_IN,
    STAGE_INTRO_COMPLETE,
} STAGE_INTRO_PHASE;

typedef struct {
    STAGE_INTRO_PHASE phase;
    uint8_t enemy;
    const STAGE_INTRO_ASSETS *assets;
    const GAMEPLAY_ASSETS *battle;
    const SESSION *session;
    PALETTE_FADE fade;
    VSYNC_WAIT edge;
    uint8_t characters[2];
} STAGE_INTRO;

static STAGE_INTRO m_Intro;
static const uint8_t m_Enemies[9] = { 0, 0, 1, 2, 1, 2, 0, 3, 4 };
static const MUSIC_ID m_Music[9] = {
    MUSIC_REIMU, MUSIC_MIMA,   MUSIC_MARISA,  MUSIC_ELLEN,  MUSIC_KOTOHIME,
    MUSIC_KANA,  MUSIC_RIKAKO, MUSIC_CHIYURI, MUSIC_YUMEMI,
};

static uint8_t M_Background(const SESSION *const session)
{
    const int32_t opponent = Session_GetCharacter(session->paletted[1]);
    ASSERT(opponent >= 0);
    return session->mode != SESSION_STORY //
        ? 5
        : opponent == CHARACTER_CHIYURI //
            ? 3
            : opponent == CHARACTER_YUMEMI //
                ? 2
                : session->stage == STAGE_7 //
                    ? 4
                    : 1;
}

static void M_Text(
    const FONTS_TEXT *const text, const int16_t left, const int16_t top)
{
    Draw_Text(
        text->glyphs, text->count, left, top, 15 | 0x20,
        g_Settings->fix_bold_text);
}

static void M_PrepareBattle(void)
{
    const STAGE_INTRO_ASSETS *const assets = m_Intro.assets;
    Wait_ResetFrame();
    Video_AccessPage(1);
    Video_Clear();
    for (uint8_t player = 0; player < 2; player++) {
        const uint8_t image = m_Intro.session->paletted[player] - 1;
        Draw_Picture(&m_Intro.battle->shots[image][0], player * 320, 200, true);
        Draw_Picture(&m_Intro.battle->shots[image][1], player * 320, 208, true);
    }
    Draw_Picture(&m_Intro.battle->frame, 0, 280, true);
    Draw_Picture(&assets->enemies[m_Intro.enemy], 0, 304, true);
}

static void M_Fade(const STAGE_INTRO_PHASE phase, const PALETTE_FADE_KIND kind)
{
    m_Intro.phase = phase;
    Wait_BeginEdge(&m_Intro.edge);
    Palette_BeginFade(&m_Intro.fade, kind, 1);
}

void StageIntro_DrawBackground(
    const STAGE_INTRO_ASSETS *const assets, const SESSION *const session)
{
    Video_ShowPage(0);
    Video_AccessPage(1);
    Draw_Picture(&assets->backgrounds[0], 0, 0, false);
    Draw_Picture(&assets->backgrounds[M_Background(session)], 0, 0, false);
}

static void M_Start(
    const STAGE_INTRO_ASSETS *const assets, const GAMEPLAY_ASSETS *const battle,
    const SELECT_ASSETS *const portraits, const SESSION *const session)
{
    memset(&m_Intro, 0, sizeof(m_Intro));
    m_Intro.assets = assets;
    m_Intro.battle = battle;
    m_Intro.session = session;
    for (uint8_t player = 0; player < 2; player++) {
        const int32_t character =
            Session_GetCharacter(session->paletted[player]);
        ASSERT(character >= 0);
        m_Intro.characters[player] = (uint8_t)character;
    }
    const uint8_t opponent = m_Intro.characters[1];
    m_Intro.enemy = m_Enemies[opponent];
    const uint8_t background_index = M_Background(session);
    const PI_IMAGE *const background = &assets->backgrounds[background_index];
    Video_SetMode(VIDEO_400_LINES);
    Text_Clear(TEXT_WHITE);
    StageIntro_DrawBackground(assets, session);
    Palette_SetTone(0);
    Palette_Import(background->palette);
    Palette_Show();
    Video_CopyPage(0);
    // Titles on two rows push the portraits and the stage number up.
    const bool two_rows = assets->two_rows;
    const int16_t portrait_top = two_rows ? 80 : 96;
    for (uint8_t player = 0; player < 2; player++) {
        const uint8_t character = m_Intro.characters[player];
        const uint8_t palette = (session->paletted[player] - 1) & 1;
        const SPRITE_BANK *const portrait = &portraits->portraits[character];
        if (player == 0) {
            Draw_Sprite(portrait, palette, 96, portrait_top);
        } else {
            Draw_FlippedSprite(portrait, palette, 352, portrait_top);
        }
    }
    if (background_index == 1) {
        ASSERT(session->stage <= STAGE_9);
        const int16_t number_top = two_rows ? 23 : 46;
        Draw_Sprite(&assets->numbers, session->stage + 1, 384, number_top);
    }
    for (uint8_t player = 0; player < 2; player++) {
        const uint8_t character = m_Intro.characters[player];
        const int16_t left = player == 0 ? 80 : 336;
        if (two_rows) {
            M_Text(&assets->titles[character], left, 276);
            M_Text(&assets->second_titles[character], left, 292);
            M_Text(&assets->names[character], left, 308);
        } else {
            M_Text(&assets->titles[character], left, 292);
            M_Text(&assets->names[character], left + 48, 308);
        }
    }
    M_Fade(STAGE_INTRO_BLACK_IN, PALETTE_FADE_FROM_BLACK);
}

static M_EVENTS M_Step(const INPUT_FRAME *const input)
{
    M_EVENTS events = {};
    if (m_Intro.phase == STAGE_INTRO_COMPLETE) {
        events.complete = true;
        return events;
    }
    if (m_Intro.phase == STAGE_INTRO_HOLD) {
        if (Wait_Frames() <= 32) {
            return events;
        }
        if (Wait_Frames() <= 96) {
            events.sensed = true;
            if ((input->single | input->players[0]) == 0) {
                return events;
            }
        }
        M_Fade(STAGE_INTRO_WHITE_OUT, PALETTE_FADE_TO_WHITE);
        return events;
    }
    if (!Wait_EdgeReady(&m_Intro.edge)) {
        return events;
    }
    Wait_BeginEdge(&m_Intro.edge);
    if (!Palette_FadeVSync(&m_Intro.fade)) {
        return events;
    }
    switch (m_Intro.phase) {
    case STAGE_INTRO_BLACK_IN:
        M_PrepareBattle();
        events.music = m_Intro.session->stage == STAGE_7
            ? MUSIC_DECISIVE
            : m_Music[m_Intro.characters[1]];
        events.load_music = true;
        events.clear_single = true;
        m_Intro.phase = STAGE_INTRO_HOLD;
        break;
    case STAGE_INTRO_WHITE_OUT:
        Video_AccessPage(0);
        Video_Clear();
        M_Fade(STAGE_INTRO_WHITE_IN, PALETTE_FADE_FROM_WHITE);
        break;
    case STAGE_INTRO_WHITE_IN:
        Text_Clear(TEXT_BLACK | TEXT_REVERSE);
        Palette_Import(m_Intro.assets->enemies[m_Intro.enemy].palette);
        Palette_Show();
        m_Intro.phase = STAGE_INTRO_COMPLETE;
        events.complete = true;
        break;
    case STAGE_INTRO_HOLD:
    case STAGE_INTRO_COMPLETE:
        ASSERT(false);
        break;
    }
    return events;
}

static void M_Update(void)
{
    const M_EVENTS events = M_Step(g_Input);
    if (events.load_music) {
        Audio_StopSong();
        Audio_LoadSong(events.music);
    }
    if (events.clear_single) {
        Input_ClearSingle();
    }
    if (events.complete) {
        Scene_Notify(SCENE_EVENT_INTRO_END);
    } else if (events.sensed) {
        Input_KeepMerged(g_Input);
    }
}

static RESULT M_Begin(const SCENE from)
{
    const SESSION *const session = g_Session;
    if (from == SCENE_SELECT) {
        if (session->mode == SESSION_STORY) {
            ASSERT(Result_Ignore(Session_ChooseOpponents()));
        } else {
            Session_ClearScores();
        }
    }
    Audio_StopSong();
    Host_RequestSaveSettings();
    M_Start(
        &g_Assets->stage_intro, &g_Assets->battle, &g_Assets->select, session);
    return OK;
}

uint8_t StageIntro_GetEnemy(void)
{
    return m_Intro.enemy;
}

const SCENE_STRATEGY g_SceneStageIntro = {
    .begin = M_Begin,
    .update = M_Update,
};
