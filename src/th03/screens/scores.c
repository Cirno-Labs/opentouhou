#include "th03/screens/scores.h"

#include "th03/audio.h"
#include "th03/display/draw.h"
#include "th03/display/palette.h"
#include "th03/display/text.h"
#include "th03/display/video.h"

#include "core/base/assert.h"

#include <string.h>

typedef enum {
    SCORES_FADE_IN,
    SCORES_RELEASE,
    SCORES_PRESS,
    SCORES_FADE_OUT,
    SCORES_VOLUME,
    SCORES_DONE,
} SCORES_PHASE;

static struct {
    const SCORES_ASSETS *assets;
    HIGH_SCORE_SECTION *section;
    const SESSION *session;
    WAIT_CLOCK *clock;
    PALETTE_FADE fade;
    SCORES_PHASE phase;
    uint64_t edge;
    uint32_t seed;
    bool fade_music;
} m_Scores;

static void M_Glyph(const uint8_t glyph, const int16_t left, const int16_t top)
{
    Draw_Pattern(&m_Scores.assets->alphabet[1], glyph, left, top);
}

static void M_Row(const size_t place)
{
    const HIGH_SCORE_RECORD *const record = &m_Scores.section->records[place];
    const int16_t top = 104 + (int16_t)place * 20;
    if (place == 9) {
        M_Glyph(33, 16, top);
        M_Glyph(32, 32, top);
    } else {
        M_Glyph(33 + place, 24, top);
    }
    static const char alphabet[] =
        "ABCDEFGHIJKLM   NOPQRSTUVWXYZ   0123456789.,!?";
    for (size_t letter = 0; letter < HIGH_SCORES_NAME_LENGTH; letter++) {
        const char character = record->name[letter];
        if (character != ' ') {
            const char *const glyph = strchr(alphabet, character);
            ASSERT(glyph != nullptr);
            M_Glyph(
                (uint8_t)(glyph - alphabet), 72 + (int16_t)letter * 24, top);
        }
    }
    uint8_t digits[10];
    digits[0] = record->continues;
    uint32_t score = record->score;
    for (size_t digit = 1; digit <= 8; digit++) {
        digits[digit] = score % 10;
        score /= 10;
    }
    digits[9] = record->leading_digit;
    bool leading = true;
    for (int32_t digit = 9; digit >= 0; digit--) {
        leading &= digits[digit] == 0;
        if (!leading) {
            M_Glyph(32 + digits[digit], 280 + (9 - digit) * 16, top);
        }
    }
    const FONTS_TEXT *const name =
        &m_Scores.assets->characters[record->character];
    Draw_Text(name->glyphs, name->count, 456, top + 8, 15 | 0x20);
    M_Glyph(record->stage == 99 ? 48 : 32 + record->stage, 568, top);
}

void Scores_Begin(
    const SCORES_ASSETS *const assets, HIGH_SCORES *const scores,
    const SESSION *const session, WAIT_CLOCK *const clock)
{
    ASSERT(session->options.rank >= 0 && session->options.rank < 4);
    memset(&m_Scores, 0, sizeof(m_Scores));
    m_Scores.assets = assets;
    m_Scores.section = &scores->sections[session->options.rank];
    m_Scores.session = session;
    m_Scores.clock = clock;
    m_Scores.edge = clock->edges;
    m_Scores.seed = session->seed;
    Audio_LoadSong(MUSIC_SCORE);
    Audio_StartSong();
    Video_SetMode(VIDEO_400_LINES);
    Text_Clear(TEXT_WHITE);
    Video_ShowPage(0);
    Video_AccessPage(0);
    Palette_SetToneQuiet(0);
    Draw_Picture(&assets->background, 0, 0, false);
    Draw_Sprite(
        &assets->ranks[session->options.rank], 0, 320, 312, true, false);
    Palette_Import(assets->palette);
    Palette_Show();
    Video_CopyPage(1);
    Video_AccessPage(0);
    for (size_t place = 0; place < HIGH_SCORES_PLACES; place++) {
        M_Row(place);
    }
    Palette_BeginFade(&m_Scores.fade, PALETTE_BLACK_IN, 2);
}

SCORES_EVENTS Scores_Update(const INPUT_FRAME *const input)
{
    SCORES_EVENTS events = {};
    if (m_Scores.phase == SCORES_DONE) {
        events.complete = true;
        return events;
    }
    if (m_Scores.phase == SCORES_VOLUME) {
        if (!Audio_SongFaded()) {
            return events;
        }
        Audio_StopSong();
        m_Scores.phase = SCORES_DONE;
        events.complete = true;
        return events;
    }
    if (m_Scores.edge == m_Scores.clock->edges) {
        return events;
    }
    m_Scores.edge = m_Scores.clock->edges;
    if (m_Scores.phase == SCORES_FADE_IN || m_Scores.phase == SCORES_FADE_OUT) {
        if (!Palette_FadeVSync(&m_Scores.fade)) {
            return events;
        }
        if (m_Scores.phase == SCORES_FADE_IN) {
            m_Scores.phase = SCORES_RELEASE;
        } else {
            Saves_PrepareSection(
                m_Scores.section, &m_Scores.seed, m_Scores.session->stage,
                m_Scores.session->credits);
            events.save_scores = true;
            m_Scores.phase = m_Scores.fade_music ? SCORES_VOLUME : SCORES_DONE;
            if (m_Scores.fade_music && Audio_SongFaded()) {
                Audio_StopSong();
                m_Scores.phase = SCORES_DONE;
            }
            events.complete = m_Scores.phase == SCORES_DONE;
            return events;
        }
    }
    const uint16_t keys = input->single | input->players[0];
    events.sensed = true;
    if (m_Scores.phase == SCORES_RELEASE) {
        if (keys != 0) {
            return events;
        }
        m_Scores.phase = SCORES_PRESS;
    }
    if (m_Scores.phase == SCORES_PRESS && keys != 0) {
        m_Scores.fade_music =
            m_Scores.session->credits == 0 || m_Scores.session->stage == 99;
        if (m_Scores.fade_music) {
            Audio_FadeSong(16);
        }
        Palette_BeginFade(&m_Scores.fade, PALETTE_BLACK_OUT, 2);
        m_Scores.phase = SCORES_FADE_OUT;
    }
    return events;
}
