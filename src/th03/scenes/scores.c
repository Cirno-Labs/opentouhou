#include "th03/scenes/scores.h"

#include "th03/assets/loaders/pictures.h"
#include "th03/assets/loaders/saves.h"
#include "th03/assets/state.h"
#include "th03/audio.h"
#include "th03/display/draw.h"
#include "th03/display/palette.h"
#include "th03/display/text.h"
#include "th03/display/video.h"
#include "th03/program.h"
#include "th03/session.h"

#include "core/base/assert.h"
#include "shell/game/files.h"

#include <stdio.h>
#include <string.h>

typedef struct {
    bool sensed;
    bool save_scores;
    bool complete;
} M_EVENTS;

typedef enum {
    SCORES_FADE_IN,
    SCORES_NAME,
    SCORES_NAME_FINISH,
    SCORES_RELEASE,
    SCORES_PRESS,
    SCORES_FADE_OUT,
    SCORES_VOLUME,
    SCORES_DONE,
} SCORES_PHASE;

static struct {
    const SCORES_ASSETS *assets;
    HIGH_SCORE_LIST *list;
    const SESSION *session;
    PALETTE_FADE fade;
    SCORES_PHASE phase;
    uint64_t edge;
    uint32_t seed;
    int16_t holds[4];
    int8_t place;
    uint8_t letter;
    uint8_t position;
    bool enter_locked;
    bool back_locked;
    bool name_first;
    bool fade_music;
} m_Scores;

static HIGH_SCORES m_HighScores;
static bool m_SavePending;

const HIGH_SCORES *const g_Scores = &m_HighScores;

static const char m_Alphabet[] =
    "ABCDEFGHIJKLM   NOPQRSTUVWXYZ   0123456789.,!?";

// clang-format off
static const char *const m_DefaultNames[] = {
    "REIMU   ",
    "MIMA    ",
    "MARISA  ",
    "ELEN    ",
    "KOTOHIME",
    "KANA    ",
    "RIKAKO  ",
    "CHIYURI ",
    "YUMEMI  ",
};
// clang-format on

static const char *const m_Characters[] = {
    "  No Entry! ", "　　靈夢　　", "　　魅魔　　", " 　魔理沙　 ",
    " 　エレン　 ", " 　小兎姫　 ", " 　 カナ    ", " 　理香子   ",
    " 　ちゆり　 ", " 　 夢美　  ",
};

RESULT Scores_Load(
    VFS *const files, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, SCORES_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    MUST(Pictures_Load(files, "REGIB.PI", allocator, &out->background));
    FAIL_IF(
        out->background.width != 640 || out->background.height != 400,
        "Invalid score background geometry");
    memcpy(out->palette, out->background.palette, sizeof(out->palette));
    for (size_t difficulty = 0; difficulty < DIFFICULTY_COUNT; difficulty++) {
        char path[16];
        snprintf(path, sizeof(path), "RFT%zu.CDG", difficulty);
        READER reader;
        MUST(Vfs_Open(files, path, VFS_STREAM, &reader));
        const RESULT result =
            Sprites_LoadCdg(&reader, allocator, &out->difficulties[difficulty]);
        Reader_Close(&reader);
        MUST(result);
        FAIL_IF(
            out->difficulties[difficulty].width != 320
                || out->difficulties[difficulty].height != 88
                || out->difficulties[difficulty].count != 1,
            "Invalid score rank picture");
    }
    const char *const paths[] = { "REGI2.BFT", "REGI1.BFT" };
    for (size_t bank = 0; bank < 2; bank++) {
        READER reader;
        MUST(Vfs_Open(files, paths[bank], VFS_STREAM, &reader));
        const RESULT result =
            Bfnt_Load(&reader, allocator, &out->alphabet[bank]);
        Reader_Close(&reader);
        MUST(result);
        const BFNT *const alphabet = &out->alphabet[bank];
        FAIL_IF(
            alphabet->width != 32 || alphabet->height != 32
                || alphabet->first != 0 || alphabet->count != 49
                || alphabet->bits_per_pixel != 4,
            "Invalid score alphabet");
        if (alphabet->has_palette) {
            memcpy(out->palette, alphabet->palette, sizeof(out->palette));
        }
    }
    for (size_t character = 0; character < 10; character++) {
        MUST(Fonts_LoadText(
            font, m_Characters[character], allocator,
            &out->characters[character]));
    }
    return OK;
}

static void M_Glyph(
    const uint8_t glyph, const int16_t left, const int16_t top,
    const bool highlight)
{
    const BFNT *const bank = &m_Scores.assets->alphabet[highlight ? 1 : 0];
    Draw_Pattern(bank, glyph, left, top);
    if (glyph % 16 == 14) {
        Draw_Pattern(bank, glyph + 1, left + 32, top);
    }
}

static void M_Row(const size_t place)
{
    const HIGH_SCORE *const entry = &m_Scores.list->entries[place];
    const int16_t top = 104 + (int16_t)place * 20;
    const bool highlight =
        m_Scores.place < 0 || m_Scores.place == (int8_t)place;
    if (place == 9) {
        M_Glyph(33, 16, top, highlight);
        M_Glyph(32, 32, top, highlight);
    } else {
        M_Glyph(33 + place, 24, top, highlight);
    }
    for (size_t letter = 0; letter < HIGH_SCORE_NAME_LENGTH; letter++) {
        const char byte = entry->name[letter];
        if (byte != ' ') {
            const char *const glyph = strchr(m_Alphabet, byte);
            ASSERT(glyph != nullptr);
            M_Glyph(
                (uint8_t)(glyph - m_Alphabet), 72 + (int16_t)letter * 24, top,
                highlight);
        }
    }
    uint8_t digits[10];
    digits[0] = entry->continues;
    uint32_t score = entry->score;
    for (size_t digit = 1; digit <= 8; digit++) {
        digits[digit] = score % 10;
        score /= 10;
    }
    digits[9] = entry->leading_digit;
    bool leading = true;
    for (int32_t digit = 9; digit >= 0; digit--) {
        leading &= digits[digit] == 0;
        if (!leading) {
            M_Glyph(32 + digits[digit], 280 + (9 - digit) * 16, top, highlight);
        }
    }
    const FONTS_TEXT *const name =
        &m_Scores.assets->characters[entry->character];
    Draw_Text(
        name->glyphs, name->count, 456, top + 8, (highlight ? 15 : 4) | 0x20);
    M_Glyph(
        entry->stage == STAGE_CLEAR ? 48 : 32 + entry->stage, 568, top,
        highlight);
}

static void M_Rows(void)
{
    Video_CopyPage(0);
    for (size_t place = 0; place < HIGH_SCORE_LIST_SIZE; place++) {
        M_Row(place);
    }
}

static int8_t M_Insert(void)
{
    if (m_Scores.session->stage == STAGE_NONE) {
        return -1;
    }
    uint32_t score = 0;
    for (int32_t digit = 7; digit >= 0; digit--) {
        score = score * 10 + m_Scores.session->scores[0][digit];
    }
    for (size_t place = 0; place < HIGH_SCORE_LIST_SIZE; place++) {
        if (score <= m_Scores.list->entries[place].score) {
            continue;
        }
        HIGH_SCORE *const entries = m_Scores.list->entries;
        memmove(
            &entries[place + 1], &entries[place],
            (HIGH_SCORE_LIST_SIZE - place - 1) * sizeof(*entries));
        HIGH_SCORE *const entry = &entries[place];
        memset(entry->name, ' ', HIGH_SCORE_NAME_LENGTH);
        entry->score = score;
        ASSERT(m_Scores.session->credits <= 3);
        entry->continues = 3 - m_Scores.session->credits;
        const int32_t character =
            Session_GetCharacter(m_Scores.session->paletted[0]);
        ASSERT(character >= 0);
        entry->character = (uint8_t)character + 1;
        entry->stage = m_Scores.session->stage;
        return (int8_t)place;
    }
    return -1;
}

static void M_Alphabet(const uint8_t letter, const bool highlight)
{
    M_Glyph(letter, 64 + letter % 16 * 32, 320 + letter / 16 * 24, highlight);
}

static void M_Blank(void)
{
    const int16_t left = 72 + m_Scores.position * 24;
    const int16_t top = 104 + m_Scores.place * 20;
    Video_CopyRect(1, left, top, 32, 32, left, top);
    m_Scores.list->entries[m_Scores.place].name[m_Scores.position] = ' ';
}

static void M_Backspace(void)
{
    M_Blank();
    if (m_Scores.position != 0) {
        m_Scores.position--;
    }
}

static void M_Edit(const uint16_t keys)
{
    const uint16_t directions[] = {
        GAME_KEY_UP,
        GAME_KEY_DOWN,
        GAME_KEY_LEFT,
        GAME_KEY_RIGHT,
    };
    bool redraw = m_Scores.name_first;
    m_Scores.name_first = false;
    for (size_t direction = 0; direction < 4; direction++) {
        int16_t *const held = &m_Scores.holds[direction];
        if ((keys & directions[direction]) == 0) {
            *held = 0;
            continue;
        }
        if ((*held == 0 || (*held >= 30 && *held % 4 == 0))
            && (direction >= 2 || m_Scores.letter != 45)) {
            M_Alphabet(m_Scores.letter, false);
            const uint8_t letter = m_Scores.letter;
            if (direction == 0) {
                m_Scores.letter = (letter + 32) % 48;
            } else if (direction == 1) {
                m_Scores.letter = (letter + 16) % 48;
            } else if (direction == 2) {
                m_Scores.letter = letter % 16 == 0 //
                    ? letter + 14
                    : letter == 30 || letter == 14 //
                        ? letter - 2
                        : letter - 1;
            } else {
                m_Scores.letter = letter % 16 == 14 //
                    ? letter - 14
                    : letter == 12 || letter == 28 //
                        ? letter + 2
                        : letter + 1;
            }
            redraw = true;
        }
        *held = (int16_t)((uint16_t)*held + 1u);
    }
    bool done = false;
    bool full = false;
    const bool enter = (keys & (GAME_KEY_OK | GAME_KEY_SHOT)) != 0;
    if (enter && !m_Scores.enter_locked) {
        if (m_Scores.letter == 30) {
            M_Backspace();
        } else if (m_Scores.letter == 46) {
            done = true;
        } else {
            HIGH_SCORE *const entry = &m_Scores.list->entries[m_Scores.place];
            entry->name[m_Scores.position] = m_Alphabet[m_Scores.letter];
            full = m_Scores.position == HIGH_SCORE_NAME_LENGTH - 1;
            done = full;
            if (!full) {
                m_Scores.position++;
            }
        }
        redraw = true;
    }
    m_Scores.enter_locked = enter;
    const bool back = (keys & GAME_KEY_BOMB) != 0;
    if (back && !m_Scores.back_locked) {
        if (!full) {
            M_Backspace();
        }
        redraw = true;
    }
    m_Scores.back_locked = back;
    if (redraw) {
        M_Alphabet(m_Scores.letter, true);
        if (!full) {
            M_Blank();
        }
        M_Row((size_t)m_Scores.place);
        if (!full && m_Scores.letter % 16 != 14) {
            M_Glyph(
                m_Scores.letter, 72 + m_Scores.position * 24,
                104 + m_Scores.place * 20, false);
        }
    }
    if (done) {
        m_Scores.phase = SCORES_NAME_FINISH;
    }
}

static void M_FinishName(void)
{
    HIGH_SCORE *const entry = &m_Scores.list->entries[m_Scores.place];
    bool same = true;
    for (size_t letter = 1; letter < HIGH_SCORE_NAME_LENGTH; letter++) {
        same &= entry->name[letter] == entry->name[0];
    }
    if (same) {
        memcpy(
            entry->name, m_DefaultNames[entry->character - 1],
            sizeof(entry->name));
    }
    M_Rows();
}

static void M_Start(
    const SCORES_ASSETS *const assets, HIGH_SCORES *const high_scores,
    const SESSION *const session)
{
    ASSERT(
        session->options.difficulty >= DIFFICULTY_EASY
        && session->options.difficulty <= DIFFICULTY_LUNATIC);
    memset(&m_Scores, 0, sizeof(m_Scores));
    m_Scores.assets = assets;
    m_Scores.list = &high_scores->lists[session->options.difficulty];
    m_Scores.session = session;
    m_Scores.edge = g_WaitVSync->edges;
    m_Scores.seed = session->seed;
    m_Scores.place = M_Insert();
    m_Scores.name_first = true;
    m_Scores.enter_locked = session->options.fix_debouncing;
    Audio_LoadSong(MUSIC_SCORE);
    Audio_StartSong();
    Video_SetMode(VIDEO_400_LINES);
    Text_Clear(TEXT_WHITE);
    Video_ShowPage(0);
    Video_AccessPage(0);
    Palette_SetToneQuiet(0);
    Draw_Picture(&assets->background, 0, 0, false);
    Draw_Sprite(
        &assets->difficulties[session->options.difficulty], 0, 320, 312, true,
        false);
    Palette_Import(assets->palette);
    Palette_Show();
    Video_CopyPage(1);
    Video_AccessPage(0);
    M_Rows();
    if (m_Scores.place >= 0) {
        Video_CopyPage(1);
        Video_AccessPage(0);
        for (uint8_t letter = 0; letter < 48; letter++) {
            Draw_Pattern(
                &assets->alphabet[0], letter, 64 + letter % 16 * 32,
                320 + letter / 16 * 24);
        }
    }
    Palette_BeginFade(&m_Scores.fade, PALETTE_BLACK_IN, 2);
}

static M_EVENTS M_Step(const INPUT_FRAME *const input)
{
    M_EVENTS events = {};
    if (m_Scores.phase == SCORES_DONE) {
        events.complete = true;
        return events;
    }
    if (m_Scores.phase == SCORES_VOLUME) {
        if (!Audio_IsSongFaded()) {
            return events;
        }
        Audio_StopSong();
        m_Scores.phase = SCORES_DONE;
        events.complete = true;
        return events;
    }
    if (m_Scores.edge == g_WaitVSync->edges) {
        return events;
    }
    m_Scores.edge = g_WaitVSync->edges;
    if (m_Scores.phase == SCORES_FADE_IN || m_Scores.phase == SCORES_FADE_OUT) {
        if (!Palette_FadeVSync(&m_Scores.fade)) {
            return events;
        }
        if (m_Scores.phase == SCORES_FADE_IN) {
            m_Scores.phase = m_Scores.place >= 0 ? SCORES_NAME : SCORES_RELEASE;
        } else {
            Saves_PrepareList(
                m_Scores.list, &m_Scores.seed, m_Scores.session->stage,
                m_Scores.session->credits);
            events.save_scores = true;
            m_Scores.phase = m_Scores.fade_music ? SCORES_VOLUME : SCORES_DONE;
            if (m_Scores.fade_music && Audio_IsSongFaded()) {
                Audio_StopSong();
                m_Scores.phase = SCORES_DONE;
            }
            events.complete = m_Scores.phase == SCORES_DONE;
            return events;
        }
    }
    const uint16_t keys = input->single | input->players[0];
    if (m_Scores.phase == SCORES_NAME_FINISH) {
        M_FinishName();
        m_Scores.phase = SCORES_RELEASE;
    }
    events.sensed = true;
    if (m_Scores.phase == SCORES_NAME) {
        M_Edit(keys);
        Wait_ResetFrame();
        return events;
    }
    if (m_Scores.phase == SCORES_RELEASE) {
        if (keys != 0) {
            Wait_ResetFrame();
            return events;
        }
        m_Scores.phase = SCORES_PRESS;
    }
    if (m_Scores.phase == SCORES_PRESS && keys != 0) {
        m_Scores.fade_music = m_Scores.session->credits == 0
            || m_Scores.session->stage == STAGE_CLEAR;
        if (m_Scores.fade_music) {
            Audio_FadeSong(16);
        }
        Palette_BeginFade(&m_Scores.fade, PALETTE_BLACK_OUT, 2);
        m_Scores.phase = SCORES_FADE_OUT;
    } else {
        Wait_ResetFrame();
    }
    return events;
}

RESULT Scores_FlushSaves(void)
{
    if (!m_SavePending) {
        return OK;
    }
    m_SavePending = false;
    return Saves_SaveHighScores(Shell_GetUserFiles(), &m_HighScores);
}

static SCENE_EVENT M_Next(void)
{
    const SESSION *const session = g_Session;
    if (session->stage == STAGE_CLEAR && session->credits == 3
        && session->paletted[0] < 15) {
        return SCENE_EVENT_OPEN_BONUS;
    }
    if (session->show_scores || session->stage == STAGE_CLEAR) {
        return SCENE_EVENT_DONE;
    }
    return SCENE_EVENT_CONTINUE_PROMPT;
}

static void M_Update(void)
{
    const M_EVENTS events = M_Step(g_Input);
    m_SavePending |= events.save_scores;
    if (events.complete) {
        if (Saves_CharactersUnlocked(&m_HighScores)) {
            Session_UnlockCharacters();
        }
        Scene_Notify(M_Next());
    } else if (events.sensed) {
        Input_Keep(g_Input, true);
    }
}

static RESULT M_Begin(const SCENE from)
{
    const SESSION *const session = g_Session;
    Audio_StopSong();
    Shell_RequestSaveSettings();
    Session_ShowScores(from == SCENE_TITLE);
    Program_Enter(from);
    M_Start(&g_Assets->scores, &m_HighScores, session);
    return OK;
}

// Loads the high scores and the character unlock they hold.
static RESULT M_Init(void)
{
    m_SavePending = false;
    MUST(Saves_LoadHighScores(
        Shell_GetFiles(), Shell_GetUserFiles(), &m_HighScores));
    if (Saves_CharactersUnlocked(&m_HighScores)) {
        Session_UnlockCharacters();
    }
    return OK;
}

const SCENE_STRATEGY g_SceneScores = {
    .init = M_Init,
    .begin = M_Begin,
    .update = M_Update,
};
