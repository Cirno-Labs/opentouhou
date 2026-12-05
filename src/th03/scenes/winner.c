#include "th03/scenes/winner.h"

#include "th03/assets/loaders/pictures.h"
#include "th03/assets/state.h"
#include "th03/audio.h"
#include "th03/display/draw.h"
#include "th03/display/palette.h"
#include "th03/display/text.h"
#include "th03/display/video.h"
#include "th03/program.h"
#include "th03/scenes/stage_intro.h"

#include "core/base/assert.h"
#include "core/base/cp932.h"

#include <stdio.h>
#include <string.h>

typedef struct {
    bool caption_ready;
    bool sensed;
    bool complete;
} M_EVENTS;

typedef enum {
    WINNER_BLACK_IN,
    WINNER_FIRST_MEASURE,
    WINNER_LOGO,
    WINNER_SECOND_MEASURE,
    WINNER_FLASH,
    WINNER_WHITE_IN,
    WINNER_TEXT,
    WINNER_INPUT,
    WINNER_BLACK_OUT,
    WINNER_DONE,
} WINNER_PHASE;

typedef struct {
    const WINNER_ASSETS *assets;
    const SELECTION_ASSETS *portraits;
    WAIT_CLOCK *clock;
    WAIT wait;
    PALETTE_FADE fade;
    uint64_t edge;
    WINNER_PHASE phase;
    uint8_t character;
    uint8_t palette;
    uint8_t message;
    uint8_t cel;
    bool input_locked;
} WINNER;

static WINNER m_Winner;

static RESULT M_Sprites(
    VFS *const files, const char *const path, const uint16_t count,
    const ALLOCATOR *const allocator, SPRITE_BANK *const out)
{
    READER reader;
    MUST(Vfs_Open(files, path, VFS_STREAM, &reader));
    const RESULT result = Sprites_LoadCdg(&reader, allocator, out);
    Reader_Close(&reader);
    MUST(result);
    FAIL_IF(
        out->width != 256 || out->height != 72 || out->count != count,
        "Invalid winner logo geometry: %s", path);
    return OK;
}

static RESULT M_Messages(
    READER *const reader, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, FONTS_TEXT out[11][3])
{
    FAIL_IF(
        Reader_Remaining(reader) != 11 * 3 * 60,
        "Invalid winner message extent");
    for (size_t message = 0; message < 11; message++) {
        for (size_t line = 0; line < 3; line++) {
            char bytes[60];
            Reader_ReadBytes(reader, bytes, sizeof(bytes));
            MUST(Reader_Result(reader));
            size_t length = 0;
            while (length < sizeof(bytes) && bytes[length] != '\0') {
                length++;
            }
            while (
                length != 0
                && (bytes[length - 1] == '\r' || bytes[length - 1] == '\n')) {
                length--;
            }
            char *text;
            MUST(Cp932_Decode(bytes, length, &text));
            const RESULT result =
                Fonts_LoadText(font, text, allocator, &out[message][line]);
            Mem_Free(text);
            MUST(result);
        }
    }
    return OK;
}

RESULT Winner_Load(
    VFS *const files, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, WINNER_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    MUST(M_Sprites(files, "LOGO.CD2", 5, allocator, &out->logo));
    MUST(M_Sprites(files, "LOGO5.CDG", 1, allocator, &out->final_logo));
    MUST(Pictures_LoadPalette(files, "LOGO0.RGB", out->palette[0]));
    MUST(Pictures_LoadPalette(files, "LOGO1.RGB", out->palette[1]));
    for (size_t character = 0; character < CHARACTER_COUNT; character++) {
        char path[16];
        snprintf(path, sizeof(path), "@%02zuTX.TXT", character);
        READER reader;
        MUST(Vfs_Open(files, path, VFS_STREAM, &reader));
        const RESULT result =
            M_Messages(&reader, font, allocator, out->messages[character]);
        Reader_Close(&reader);
        MUST(result, "%s", path);
    }
    return OK;
}

static void M_Fade(
    const WINNER_PHASE phase, const PALETTE_FADE_KIND kind, const int16_t speed)
{
    m_Winner.phase = phase;
    m_Winner.edge = m_Winner.clock->edges;
    Palette_BeginFade(&m_Winner.fade, kind, speed);
}

static void M_Measure(
    const WINNER_PHASE phase, const uint16_t measure, const uint16_t fallback)
{
    m_Winner.phase = phase;
    Wait_Measure(
        &m_Winner.wait, m_Winner.clock, measure, Audio_IsMusicOn(), fallback);
}

static void M_Start(
    const WINNER_ASSETS *const assets, const SELECTION_ASSETS *const portraits,
    const SESSION *const session, const uint8_t played[2],
    WAIT_CLOCK *const clock)
{
    memset(&m_Winner, 0, sizeof(m_Winner));
    ASSERT(session->winner < 2);
    const int32_t character = Session_GetCharacter(played[session->winner]);
    const int32_t loser = Session_GetCharacter(played[session->winner ^ 1]);
    ASSERT(character >= 0 && loser >= 0);
    m_Winner.assets = assets;
    m_Winner.portraits = portraits;
    m_Winner.clock = clock;
    m_Winner.input_locked = session->options.fix_debouncing;
    m_Winner.character = (uint8_t)character;
    m_Winner.palette = (played[session->winner] - 1) & 1;
    m_Winner.message = session->winner == 0 && session->stage == STAGE_7 //
        ? 9
        : session->winner == 0 && session->stage == STAGE_8 //
            ? 10
            : (uint8_t)loser;
    Video_SetMode(VIDEO_400_LINES);
    Text_Clear(TEXT_WHITE);
    Video_AccessPage(1);
    Video_Clear();
    Video_AccessPage(0);
    Video_Clear();
    Video_ShowPage(0);
    Palette_Import(assets->palette[0]);
    Palette_SetTone(0);
    Palette_Show();
    Draw_Sprite(&assets->logo, 0, 352, 300, false, false);
    Audio_StartSong();
    M_Fade(WINNER_BLACK_IN, PALETTE_BLACK_IN, 2);
}

static M_EVENTS M_Step(const INPUT_FRAME *const input)
{
    M_EVENTS events = {};
    while (true) {
        switch (m_Winner.phase) {
        case WINNER_BLACK_IN:
        case WINNER_WHITE_IN:
        case WINNER_BLACK_OUT:
            if (m_Winner.edge == m_Winner.clock->edges) {
                return events;
            }
            m_Winner.edge = m_Winner.clock->edges;
            if (!Palette_FadeVSync(&m_Winner.fade)) {
                return events;
            }
            if (m_Winner.phase == WINNER_BLACK_IN) {
                M_Measure(WINNER_FIRST_MEASURE, 6, 16);
            } else if (m_Winner.phase == WINNER_WHITE_IN) {
                m_Winner.phase = WINNER_TEXT;
                Wait_Delay(&m_Winner.wait, m_Winner.clock, 8);
            } else {
                m_Winner.phase = WINNER_DONE;
            }
            break;
        case WINNER_FIRST_MEASURE:
        case WINNER_SECOND_MEASURE:
        case WINNER_FLASH:
            if (!Wait_Ready(
                    &m_Winner.wait, m_Winner.clock, false,
                    Audio_GetSongMeasure())) {
                return events;
            }
            if (m_Winner.phase == WINNER_FIRST_MEASURE) {
                m_Winner.cel = 1;
                Draw_Sprite(
                    &m_Winner.assets->logo, m_Winner.cel, 352, 300, false,
                    false);
                m_Winner.phase = WINNER_LOGO;
                Wait_Delay(&m_Winner.wait, m_Winner.clock, 6);
            } else if (m_Winner.phase == WINNER_SECOND_MEASURE) {
                Palette_SetTone(200);
                Palette_Show();
                Draw_Sprite(
                    &m_Winner.portraits->portraits[m_Winner.character],
                    m_Winner.palette, 224, 64, false, false);
                Draw_Sprite(
                    &m_Winner.assets->final_logo, 0, 352, 300, false, false);
                Palette_Import(m_Winner.assets->palette[1]);
                Palette_Show();
                M_Measure(WINNER_FLASH, 11, 4);
            } else {
                M_Fade(WINNER_WHITE_IN, PALETTE_WHITE_IN, 1);
            }
            break;
        case WINNER_LOGO:
            if (!Wait_Ready(&m_Winner.wait, m_Winner.clock, false, 0)) {
                return events;
            }
            if (m_Winner.cel < 4) {
                m_Winner.cel++;
                Draw_Sprite(
                    &m_Winner.assets->logo, m_Winner.cel, 352, 300, false,
                    false);
                Wait_Delay(&m_Winner.wait, m_Winner.clock, 6);
            } else {
                M_Measure(WINNER_SECOND_MEASURE, 10, 64);
            }
            break;
        case WINNER_TEXT:
            if (!Wait_Ready(&m_Winner.wait, m_Winner.clock, false, 0)) {
                return events;
            }
            for (size_t line = 0; line < 3; line++) {
                const FONTS_TEXT *const text =
                    &m_Winner.assets
                         ->messages[m_Winner.character][m_Winner.message][line];
                Draw_Text(
                    text->glyphs, text->count, 80, 272 + line * 16, 15 | 0x20);
            }
            m_Winner.phase = WINNER_INPUT;
            Wait_Cancel(&m_Winner.wait);
            events.caption_ready = true;
            return events;
        case WINNER_INPUT:
            if (!Wait_Ready(&m_Winner.wait, m_Winner.clock, false, 0)) {
                return events;
            }
            events.sensed = true;
            const bool pressed = (input->single | input->players[0]) != 0;
            m_Winner.input_locked &= pressed;
            if (pressed && !m_Winner.input_locked) {
                M_Fade(WINNER_BLACK_OUT, PALETTE_BLACK_OUT, 1);
            } else {
                Wait_Delay(&m_Winner.wait, m_Winner.clock, 1);
            }
            return events;
        case WINNER_DONE:
            events.complete = true;
            return events;
        }
    }
}

// Returns the scene after the match; makes the next opponent player one.
static SCENE M_Next(void)
{
    SESSION *const session = &g_Program.run.session;
    if (!Session_ChooseNextOpponent(session)) {
        return session->mode == SESSION_STORY ? SCENE_SCORES : SCENE_OPENING;
    }
    if (session->stage == STAGE_8 || session->stage == STAGE_9) {
        return SCENE_DIALOGUE;
    }
    return session->stage == STAGE_ENDING ? SCENE_ENDING : SCENE_STAGE_INTRO;
}

static void M_Update(void)
{
    M_EVENTS events = M_Step(g_Input);
    if (events.caption_ready) {
        if (M_Next() == SCENE_STAGE_INTRO) {
            StageIntro_DrawBackground(
                &g_Assets->stage_intro, &g_Program.run.session);
        }
        events = M_Step(g_Input);
    }
    if (events.complete) {
        Audio_StopSong();
        Scene_Request(M_Next());
    } else if (events.sensed) {
        Input_Keep(g_Input, true);
    }
}

// The final dialogue and the ending follow a battle without the winner.
static RESULT M_Begin(const SCENE from)
{
    SESSION *const session = &g_Program.run.session;
    const uint8_t played[2] = { session->paletted[0], session->paletted[1] };
    Program_Enter(from);
    Audio_ResetEffects();
    const SCENE next = M_Next();
    if (next == SCENE_ENDING
        || (next == SCENE_DIALOGUE && session->stage == STAGE_9)) {
        Scene_Request(next);
        return OK;
    }
    Audio_LoadSong(MUSIC_WIN);
    M_Start(
        &g_Assets->winner, &g_Assets->selection, session, played,
        &g_Program.run.clock);
    return OK;
}

const SCENE_STRATEGY g_SceneWinner = {
    .begin = M_Begin,
    .update = M_Update,
};
