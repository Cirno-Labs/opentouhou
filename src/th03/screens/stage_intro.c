#include "th03/screens/stage_intro.h"

#include "th03/display/draw.h"
#include "th03/display/palette.h"
#include "th03/display/text.h"
#include "th03/display/video.h"

#include "core/base/assert.h"

#include <stdio.h>
#include <string.h>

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
    MUST(M_Picture(files, "EN2.PI", allocator, 640, 48, &out->frame));
    for (size_t i = 0; i < 5; i++) {
        char path[16];
        snprintf(path, sizeof(path), "ENEMY%02u.PI", (unsigned)i);
        MUST(M_Picture(files, path, allocator, 640, 192, &out->enemies[i]));
    }
    for (size_t i = 0; i < 18; i++) {
        char path[16];
        snprintf(path, sizeof(path), "%02u16.PI", (unsigned)i);
        MUST(M_Picture(files, path, allocator, 320, 16, &out->shots[i][0]));
        snprintf(path, sizeof(path), "%02uEX.PI", (unsigned)i);
        const int32_t height = i < 2 || (i >= 10 && i <= 13) ? 144 : 128;
        MUST(M_Picture(files, path, allocator, 320, height, &out->shots[i][1]));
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
    return session->mode != SESSION_STORY ? 5
        : opponent == 7                   ? 3
        : opponent == 8                   ? 2
        : session->stage == 6             ? 4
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
        Draw_Picture(&assets->shots[image][0], player * 320, 200, true);
        Draw_Picture(&assets->shots[image][1], player * 320, 208, true);
    }
    Draw_Picture(&assets->frame, 0, 280, true);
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

void StageIntro_Begin(
    const STAGE_INTRO_ASSETS *const assets,
    const SELECTION_ASSETS *const portraits, const SESSION *const session,
    WAIT_CLOCK *const clock)
{
    memset(&m_Intro, 0, sizeof(m_Intro));
    m_Intro.assets = assets;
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
        ASSERT(session->stage < 9);
        Draw_Sprite(&assets->numbers, session->stage + 1, 384, 46, true, false);
    }
    for (uint8_t player = 0; player < 2; player++) {
        const uint8_t character = m_Intro.characters[player];
        M_Text(&assets->titles[character], player == 0 ? 80 : 336, 292);
        M_Text(&assets->names[character], player == 0 ? 128 : 384, 308);
    }
    M_Fade(STAGE_INTRO_BLACK_IN, PALETTE_BLACK_IN);
}

STAGE_INTRO_EVENTS StageIntro_Update(const INPUT_FRAME *const input)
{
    STAGE_INTRO_EVENTS events = {};
    if (m_Intro.phase == STAGE_INTRO_COMPLETE) {
        events.enemy = m_Intro.enemy;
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
        events.music = m_Intro.session->stage == 6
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
        events.enemy = m_Intro.enemy;
        events.complete = true;
        break;
    case STAGE_INTRO_HOLD:
    case STAGE_INTRO_COMPLETE:
        ASSERT(false);
        break;
    }
    return events;
}
