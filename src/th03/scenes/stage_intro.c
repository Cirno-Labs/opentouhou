#include "th03/scenes/stage_intro.h"

#include "th03/assets/state.h"
#include "th03/audio.h"
#include "th03/display/draw.h"
#include "th03/display/palette.h"
#include "th03/display/text.h"
#include "th03/display/video.h"
#include "th03/program.h"

#include "core/base/assert.h"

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
    WAIT_CLOCK *clock;
    PALETTE_FADE fade;
    uint64_t edge;
    uint8_t characters[2];
} STAGE_INTRO;

static STAGE_INTRO m_Intro;
static const uint8_t m_Enemies[9] = { 0, 0, 1, 2, 1, 2, 0, 3, 4 };
static const MUSIC_ID m_Music[9] = {
    MUSIC_REIMU, MUSIC_MIMA,   MUSIC_MARISA,  MUSIC_ELLEN,  MUSIC_KOTOHIME,
    MUSIC_KANA,  MUSIC_RIKAKO, MUSIC_CHIYURI, MUSIC_YUMEMI,
};

static const char *const m_Titles[9] = {
    "   夢と伝統を保守する巫女   ", " 久遠の夢に運命を任せる精神 ",
    "   魔法と紅夢からなる存在   ", "はたらきもので恋を夢見る魔女",
    "     弾幕に美を夢みる姫     ", "     夢を失った少女騒霊     ",
    "  　　　夢を探す科学        ", "　  時をかける夢幻の住人    ",
    "　  　　　夢幻伝説　　　    ",
};

static const char *const m_Names[9] = {
    "   博麗　靈夢",  "     魅 魔",      "  霧雨　魔理沙 ",
    "　　エレン",     "    小兎姫",      "カナ・アナベラル",
    "　朝倉　理香子", " 北白河　ちゆり", " 　岡崎　夢美",
};

static RESULT M_Picture(
    VFS *const files, const char *const path, const ALLOCATOR *const allocator,
    const int32_t width, const int32_t height, PI_IMAGE *const out)
{
    MUST(Pictures_Load(files, path, allocator, out));
    FAIL_IF(
        out->width != width || out->height != height,
        "Invalid stage-intro picture geometry: %s", path);
    return OK;
}

RESULT StageIntro_Load(
    VFS *const files, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, STAGE_INTRO_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    for (size_t i = 0; i < 6; i++) {
        char path[16];
        snprintf(path, sizeof(path), "STNX%u.PI", (unsigned)i);
        MUST(M_Picture(
            files, path, allocator, 640, i == 0 ? 400 : 96,
            &out->backgrounds[i]));
    }
    for (size_t i = 0; i < 5; i++) {
        char path[16];
        snprintf(path, sizeof(path), "ENEMY%02u.PI", (unsigned)i);
        MUST(M_Picture(files, path, allocator, 640, 192, &out->enemies[i]));
    }
    READER reader;
    MUST(Vfs_Open(files, "ST.CD2", VFS_STREAM, &reader));
    const RESULT result = Sprites_LoadCdg(&reader, allocator, &out->numbers);
    Reader_Close(&reader);
    MUST(result);
    FAIL_IF(
        out->numbers.width != 32 || out->numbers.height != 34
            || out->numbers.count != 10,
        "Invalid stage-number sprites");
    for (size_t i = 0; i < 9; i++) {
        MUST(Fonts_LoadText(font, m_Titles[i], allocator, &out->titles[i]));
        MUST(Fonts_LoadText(font, m_Names[i], allocator, &out->names[i]));
    }
    return OK;
}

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
    Draw_Text(text->glyphs, text->count, left, top, 15 | 0x20);
}

static void M_PrepareBattle(void)
{
    const STAGE_INTRO_ASSETS *const assets = m_Intro.assets;
    Wait_ResetFrame(m_Intro.clock);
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
    m_Intro.edge = m_Intro.clock->edges;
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
    const SELECTION_ASSETS *const portraits, const SESSION *const session,
    WAIT_CLOCK *const clock)
{
    memset(&m_Intro, 0, sizeof(m_Intro));
    m_Intro.assets = assets;
    m_Intro.battle = battle;
    m_Intro.session = session;
    m_Intro.clock = clock;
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
    for (uint8_t player = 0; player < 2; player++) {
        const uint8_t character = m_Intro.characters[player];
        const uint8_t palette = (session->paletted[player] - 1) & 1;
        Draw_Sprite(
            &portraits->portraits[character], palette, player == 0 ? 96 : 352,
            96, true, player != 0);
    }
    if (background_index == 1) {
        ASSERT(session->stage <= STAGE_9);
        Draw_Sprite(&assets->numbers, session->stage + 1, 384, 46, true, false);
    }
    for (uint8_t player = 0; player < 2; player++) {
        const uint8_t character = m_Intro.characters[player];
        M_Text(&assets->titles[character], player == 0 ? 80 : 336, 292);
        M_Text(&assets->names[character], player == 0 ? 128 : 384, 308);
    }
    M_Fade(STAGE_INTRO_BLACK_IN, PALETTE_BLACK_IN);
}

static M_EVENTS M_Step(const INPUT_FRAME *const input)
{
    M_EVENTS events = {};
    if (m_Intro.phase == STAGE_INTRO_COMPLETE) {
        events.complete = true;
        return events;
    }
    if (m_Intro.phase == STAGE_INTRO_HOLD) {
        if (m_Intro.clock->count1 <= 32) {
            return events;
        }
        if (m_Intro.clock->count1 <= 96) {
            events.sensed = true;
            if ((input->single | input->players[0]) == 0) {
                return events;
            }
        }
        M_Fade(STAGE_INTRO_WHITE_OUT, PALETTE_WHITE_OUT);
        return events;
    }
    if (m_Intro.edge == m_Intro.clock->edges) {
        return events;
    }
    m_Intro.edge = m_Intro.clock->edges;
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
        M_Fade(STAGE_INTRO_WHITE_IN, PALETTE_WHITE_IN);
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
        Scene_Request(SCENE_BATTLE);
    } else if (events.sensed) {
        Input_Keep(g_Input, true);
    }
}

static RESULT M_Begin(const SCENE from)
{
    SESSION *const session = &g_Program.run.session;
    if (from == SCENE_SELECTION) {
        if (session->mode == SESSION_STORY) {
            ASSERT(Result_Ignore(Session_ChooseOpponents(session)));
        } else {
            memset(session->scores, 0, sizeof(session->scores));
        }
    }
    Program_Enter(from);
    Audio_StopSong();
    Shell_RequestSaveSettings();
    M_Start(
        &g_Assets->stage_intro, &g_Assets->battle, &g_Assets->selection,
        session, &g_Program.run.clock);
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
