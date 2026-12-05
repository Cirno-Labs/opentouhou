#include "th03/scenes/ending.h"

#include "th03/assets/loaders/pictures.h"
#include "th03/assets/state.h"
#include "th03/audio.h"
#include "th03/cutscene.h"
#include "th03/display/draw.h"
#include "th03/display/palette.h"
#include "th03/display/text.h"
#include "th03/display/video.h"
#include "th03/program.h"

#include "core/base/assert.h"
#include "pc98/zun/master_rng.h"
#include "pc98/zun/math16.h"

#include <string.h>

typedef struct {
    bool sensed;
    bool complete;
} M_EVENTS;

typedef enum {
    ENDING_WAIT,
    ENDING_STORY,
    ENDING_BLACK_OUT,
    ENDING_VOLUME,
    ENDING_SYNC,
    ENDING_ROLL,
    ENDING_DONE,
} ENDING_PHASE;

typedef enum {
    STAFF_INITIAL,
    STAFF_ENTER,
    STAFF_LEAVE,
    STAFF_HOLD,
    STAFF_CLEAR,
    STAFF_GALLERY,
    STAFF_VERDICT,
} STAFF_PHASE;

typedef struct {
    MATH16_VECTOR position;
    MATH16_VECTOR velocity;
    uint8_t cel;
    bool alive;
} FLAKE;

typedef struct {
    const ENDING_ASSETS *assets;
    const CUTSCENE_SCRIPT *story;
    const SESSION *session;
    WAIT_CLOCK *clock;
    WAIT wait;
    PALETTE_FADE fade;
    uint64_t edge;
    ENDING_PHASE phase;
    STAFF_PHASE staff;
    FLAKE flakes[80];
    uint32_t seed;
    int16_t frame;
    int16_t centers[2];
    int16_t speed;
    int16_t duration;
    int16_t center_limit;
    int16_t height_offset;
    int16_t secondary_y;
    uint16_t keys;
    bool key_held;
    uint8_t back;
    uint8_t segment;
    uint8_t secondary_slot;
    uint8_t clears;
    uint8_t limit;
    uint8_t skill;
    uint8_t score[9];
    uint8_t fade_tone;
    bool alpha_enabled;
    bool alpha_requested;
    bool auto_adjust;
    bool prepared;
} ENDING;

typedef struct {
    uint8_t picture;
    uint8_t enter_measure;
    uint8_t leave_measure;
} STAFF_SEGMENT;

static ENDING m_Ending;
static const CLIP m_Screen = { 0, 0, 639, 399 };
static const uint16_t m_Flakes[4][8] = {
    { 0x003c, 0x007e, 0x00ff, 0x00ff, 0x00ff, 0x00ff, 0x007e, 0x003c },
    { 0, 0x0018, 0x003c, 0x007e, 0x007e, 0x003c, 0x0018, 0 },
    { 0, 0, 0x0018, 0x003c, 0x003c, 0x0018, 0, 0 },
    { 0, 0, 0, 0x0018, 0x0018, 0, 0, 0 },
};

static const uint16_t m_Dissolve[8][4] = {
    { 0xffff, 0xffff, 0xffff, 0xffff }, { 0x2222, 0x5555, 0x8888, 0x5555 },
    { 0xaaaa, 0x5555, 0xaaaa, 0x5555 }, { 0xeeee, 0x5555, 0xbbbb, 0x5555 },
    { 0xeeee, 0x7777, 0xbbbb, 0xdddd }, { 0xffff, 0x5555, 0xffff, 0x5555 },
    { 0xffff, 0xeeee, 0xffff, 0xbbbb }, { 0xffff, 0x7777, 0xffff, 0xffff },
};

static const STAFF_SEGMENT m_Segments[] = {
    { 0, 8, 10 },   { 1, 16, 20 }, { 2, 22, 24 }, { 3, 32, 34 },  { 4, 36, 38 },
    { 11, 42, 44 }, { 5, 48, 50 }, { 6, 54, 56 }, { 10, 60, 62 },
};

static const char *const m_Names[] = {
    "   博麗　靈夢",  "     魅 魔",      "  霧雨　魔理沙 ",
    "　　エレン",     "    小兎姫",      "カナ・アナベラル",
    "　朝倉　理香子", " 北白河　ちゆり", " 　岡崎　夢美",
};

static const char *const m_Ranks[] = {
    "   Ｅａｓｙ",
    " Ｎｏｒｍａｌ",
    "   Ｈａｒｄ",
    "Ｌｕｎａｔｉｃ",
};

static const char *const m_Digits[] = {
    "０", "１", "２", "３", "４", "５", "６", "７", "８", "９",
};

// clang-format off
static const char *const m_PicturePaths[] = {
    "STF1.CDG",
    "STF11.CDG",
    "STF3.CDG",
    "STF4.CDG",
    "STF5.CDG",
    "STF6.CDG",
    "STF7.CDG",
    "STF8.CDG",
    "STF9.CDG",
    "STF10.CDG",
    "STF2.CDG",
    "STF12.CDG",
};
// clang-format on

RESULT Ending_Load(
    VFS *const files, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, ENDING_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    MUST(Pictures_LoadPalette(files, "EDBK1.RGB", out->palette));
    for (size_t i = 0; i < ARRAY_SIZE(m_PicturePaths); i++) {
        READER reader;
        MUST(Vfs_Open(files, m_PicturePaths[i], VFS_STREAM, &reader));
        const RESULT result =
            Sprites_LoadCdg(&reader, allocator, &out->pictures[i]);
        Reader_Close(&reader);
        MUST(result, "%s", m_PicturePaths[i]);
        FAIL_IF(
            out->pictures[i].count != 1 || out->pictures[i].width > 640
                || out->pictures[i].height > 400,
            "Invalid Staff Roll picture geometry: %s", m_PicturePaths[i]);
    }
    for (size_t i = 0; i < ARRAY_SIZE(m_Names); i++) {
        MUST(Fonts_LoadText(font, m_Names[i], allocator, &out->names[i]));
    }
    for (size_t i = 0; i < ARRAY_SIZE(m_Ranks); i++) {
        MUST(Fonts_LoadText(font, m_Ranks[i], allocator, &out->ranks[i]));
    }
    for (size_t i = 0; i < ARRAY_SIZE(m_Digits); i++) {
        MUST(Fonts_LoadGlyph(font, m_Digits[i], &out->digits[i]));
    }
    return Fonts_LoadGlyph(font, "点", &out->unit);
}

static void M_ClearSnow(void)
{
    for (uint32_t pixel = 0; pixel < VIDEO_VISIBLE_SIZE; pixel++) {
        Video_WritePixel(pixel, 14, 0);
    }
}

static void M_ClearInterior(void)
{
    Draw_BoxFill(&m_Screen, 8, 8, 631, 391, 0);
}

static void M_EraseTail(
    const int16_t center_x, const int16_t center_y, const uint8_t slot)
{
    const SPRITE_BANK *const image = &m_Ending.assets->pictures[slot];
    const int16_t left = (center_x - image->width / 2) / 8 * 8;
    const int16_t top = center_y + image->height / 2 - 2;
    for (int32_t y = top; y < top + 3; y++) {
        for (int32_t x = left; x < left + image->width / 16 * 16; x++) {
            if (x >= 0 && x < 640 && y >= 0 && y < 400) {
                Video_WritePixel(y * 640 + x, 7, 0);
            }
        }
    }
}

static void M_Picture(
    const int16_t center_x, const int16_t center_y, const uint8_t slot,
    const int16_t strength)
{
    const SPRITE_BANK *const image = &m_Ending.assets->pictures[slot];
    const int16_t left = center_x - image->width / 2;
    const int16_t top = center_y - image->height / 2;
    Draw_Sprite(
        image, 0, left, top, m_Ending.alpha_enabled && m_Ending.alpha_requested,
        false);
    const uint8_t mask = strength & 7;
    if (mask == 0) {
        return;
    }
    const int16_t aligned = left / 8 * 8;
    for (int32_t y = top; y < top + image->height; y++) {
        for (int32_t x = 0; x < image->width / 16 * 16; x++) {
            if (y >= 0 && y < 400 && aligned + x >= 0 && aligned + x < 640
                && (m_Dissolve[mask][y & 3] & (1u << ((x & 8) + 7 - (x & 7))))
                    != 0) {
                Video_WritePixel(y * 640 + aligned + x, 7, 0);
            }
        }
    }
}

static void M_Snow(void)
{
    for (size_t i = 0; i < m_Ending.limit; i++) {
        FLAKE *const flake = &m_Ending.flakes[i];
        if (flake->alive || (int32_t)(i * 8) > m_Ending.frame) {
            continue;
        }
        flake->alive = true;
        if ((i & 3) != 0) {
            flake->position.x = MasterRng_Next(&m_Ending.seed) % 10112;
            flake->position.y = 0;
        } else {
            flake->position.x = 10112;
            flake->position.y = MasterRng_Next(&m_Ending.seed) % 6272;
        }
        const uint8_t angle = MasterRng_Next(&m_Ending.seed) % 32 + 80;
        const int16_t length = MasterRng_Next(&m_Ending.seed) % 64 + 48;
        flake->cel = MasterRng_Next(&m_Ending.seed) & 3;
        flake->velocity = Math16_Vector(length, angle);
    }
    for (size_t i = 0; i < m_Ending.limit; i++) {
        FLAKE *const flake = &m_Ending.flakes[i];
        if (!flake->alive) {
            continue;
        }
        flake->position.x = Math16_Wrap(flake->position.x + flake->velocity.x);
        flake->position.y = Math16_Wrap(flake->position.y + flake->velocity.y);
        if (flake->position.x <= 0) {
            flake->position.x = Math16_Wrap(flake->position.x + 10112);
        }
        if (flake->position.y >= 6272) {
            flake->position.y = Math16_Wrap(flake->position.y - 6272);
        }
        const int16_t left = Math16_ToPixel(flake->position.x);
        const int16_t top = Math16_ToPixel(flake->position.y);
        const uint16_t origin = (uint16_t)(top * 80 + (left >> 3));
        const uint8_t shift = left & 7;
        for (uint8_t y = 0; y < 8; y++) {
            const uint16_t raw = m_Flakes[flake->cel][y];
            const uint16_t bits =
                (uint16_t)((raw >> shift) | ((uint32_t)raw << (16 - shift)));
            for (uint8_t x = 0; x < 16; x++) {
                if ((bits & (1u << ((x & 8) + 7 - (x & 7)))) != 0) {
                    Video_WritePixel(
                        (uint16_t)(origin + y * 80) * 8 + x, 15, 1);
                }
            }
        }
    }
}

static void M_Number(const int16_t x, const int16_t y, const uint8_t digit)
{
    ASSERT(digit < 10);
    Draw_Text(&m_Ending.assets->digits[digit], 1, x, y, 15 | 0x20);
}

static void M_Verdict(void)
{
    const SESSION *const session = m_Ending.session;
    const FONTS_TEXT *const name =
        &m_Ending.assets->names[Session_GetCharacter(session->paletted[0])];
    const FONTS_TEXT *const rank =
        &m_Ending.assets->ranks[session->options.rank];
    Draw_Text(name->glyphs, name->count, 352, 174, 15 | 0x20);
    Draw_Text(rank->glyphs, rank->count, 360, 199, 15 | 0x20);
    int16_t x = 408;
    bool seen = false;
    for (int16_t place = 8; place > 0; place--) {
        const uint8_t digit = m_Ending.score[place];
        if (!seen && digit != 0) {
            x -= place * 8;
            seen = true;
        }
        if (seen) {
            M_Number(x, 224, digit);
            x += 16;
        }
    }
    M_Number(x, 224, m_Ending.score[0]);
    M_Number(408, 248, m_Ending.score[0]);
    x = 408;
    seen = false;
    if (m_Ending.skill / 100 != 0) {
        x -= 16;
        seen = true;
        M_Number(x, 291, m_Ending.skill / 100);
        x += 16;
    }
    const uint8_t tens = m_Ending.skill % 100 / 10;
    if (tens != 0 && !seen) {
        seen = true;
        x -= 8;
    }
    if (seen) {
        M_Number(x, 291, tens);
        x += 16;
    }
    M_Number(x, 291, m_Ending.skill % 10);
    Draw_Text(&m_Ending.assets->unit, 1, x + 16, 291, 15 | 0x20);
}

static void M_Setup(void)
{
    const SESSION *const session = m_Ending.session;
    Audio_StopSong();
    Audio_LoadSong(MUSIC_ENDING);
    memcpy(m_Ending.score + 1, session->scores[0], 8);
    m_Ending.score[0] = 3 - session->credits;
    m_Ending.skill = session->skill;
    if (m_Ending.score[7] == 3) {
        m_Ending.skill = (uint8_t)(m_Ending.skill + m_Ending.score[6] / 2 + 2);
    }
    if (m_Ending.score[7] == 3 || m_Ending.score[7] == 4) {
        m_Ending.skill = (uint8_t)(m_Ending.skill + m_Ending.score[6] / 2 + 7);
    }
    if (m_Ending.score[7] >= 5) {
        m_Ending.skill = (uint8_t)(m_Ending.skill + 15);
    }
    if (m_Ending.score[8] != 0 || m_Ending.skill > 100) {
        m_Ending.skill = 100;
    }
    Palette_SetTone(0);
    Palette_Import(m_Ending.assets->palette);
    Palette_Show();
    for (int32_t page = 1; page >= 0; page--) {
        Video_AccessPage(page);
        Draw_BoxFill(&m_Screen, 0, 0, 639, 399, 8);
        M_ClearInterior();
    }
    Video_ShowPage(1);
    m_Ending.seed = session->seed;
    m_Ending.limit = 80;
    m_Ending.alpha_requested = true;
    m_Ending.auto_adjust = true;
    m_Ending.speed = 2;
    m_Ending.duration = 65;
    m_Ending.center_limit = 200;
    Palette_SetTone(100);
    Audio_StartSong();
    m_Ending.phase = ENDING_SYNC;
    Wait_Delay(&m_Ending.wait, m_Ending.clock, 1);
}

static void M_BeginSegment(void)
{
    m_Ending.staff = STAFF_ENTER;
    m_Ending.frame = 0;
    switch (m_Ending.segment) {
    case 1:
        m_Ending.speed = 1;
        m_Ending.duration = 161;
        m_Ending.auto_adjust = false;
        break;
    case 2:
        m_Ending.height_offset = 32;
        m_Ending.center_limit = 168;
        break;
    case 3:
        m_Ending.secondary_slot = 7;
        m_Ending.height_offset = -16;
        m_Ending.center_limit = 216;
        break;
    case 4:
        m_Ending.secondary_slot = 0;
        m_Ending.height_offset = 0;
        m_Ending.center_limit = 200;
        break;
    default:
        break;
    }
    if (m_Ending.speed == 2) {
        m_Ending.centers[m_Ending.back] = 264;
        m_Ending.centers[m_Ending.back ^ 1] = 263;
    } else {
        m_Ending.centers[0] = m_Ending.centers[1] =
            280 - m_Ending.height_offset;
    }
}

static void M_Enter(void)
{
    M_ClearSnow();
    if (m_Ending.frame > m_Ending.duration) {
        return;
    }
    const uint8_t slot = m_Segments[m_Ending.segment].picture;
    M_EraseTail(320, m_Ending.centers[m_Ending.back], slot);
    if (m_Ending.centers[m_Ending.back] > m_Ending.center_limit) {
        m_Ending.centers[m_Ending.back] -= m_Ending.speed;
        if (m_Ending.centers[m_Ending.back] < m_Ending.center_limit) {
            m_Ending.centers[m_Ending.back] = m_Ending.center_limit;
        }
    }
    int16_t strength = 7 - m_Ending.frame / (m_Ending.duration / 8);
    if (strength < 0) {
        strength = 0;
    }
    if (m_Ending.alpha_requested && m_Ending.secondary_slot != 0) {
        M_Picture(504, 200, m_Ending.secondary_slot, strength);
        m_Ending.alpha_enabled = true;
    }
    M_Picture(320, m_Ending.centers[m_Ending.back], slot, strength);
    m_Ending.alpha_enabled = false;
}

static void M_Leave(void)
{
    M_ClearSnow();
    if (m_Ending.frame > 161) {
        return;
    }
    if (m_Ending.frame >= 160) {
        M_ClearInterior();
        return;
    }
    const uint8_t slot = m_Segments[m_Ending.segment].picture;
    M_EraseTail(320, m_Ending.centers[m_Ending.back], slot);
    m_Ending.centers[m_Ending.back]--;
    int16_t strength = m_Ending.frame / 20;
    if (strength > 7) {
        strength = 7;
    }
    if (m_Ending.alpha_requested && m_Ending.secondary_slot != 0) {
        M_Picture(504, 200, m_Ending.secondary_slot, strength);
        m_Ending.alpha_enabled = true;
    }
    M_Picture(320, m_Ending.centers[m_Ending.back], slot, strength);
    m_Ending.alpha_enabled = false;
}

static void M_DrawFrame(const INPUT_FRAME *const input)
{
    Video_AccessPage(m_Ending.back);
    switch (m_Ending.staff) {
    case STAFF_INITIAL:
    case STAFF_HOLD:
    case STAFF_GALLERY:
    case STAFF_VERDICT:
        M_ClearSnow();
        break;
    case STAFF_CLEAR:
        M_ClearInterior();
        break;
    case STAFF_ENTER:
        M_Enter();
        if (m_Ending.segment == 3) {
            m_Ending.alpha_enabled = true;
            M_Picture(320, m_Ending.secondary_y, 2, 0);
            m_Ending.alpha_enabled = false;
        }
        break;
    case STAFF_LEAVE:
        if (m_Ending.segment == 3 && m_Ending.frame <= 161) {
            M_EraseTail(320, m_Ending.secondary_y, 2);
        }
        M_Leave();
        if (m_Ending.segment == 3 && m_Ending.frame <= 161) {
            int16_t strength = (m_Ending.frame - 1) / 20;
            if (strength > 7) {
                strength = 7;
            }
            if (m_Ending.back == 0) {
                m_Ending.secondary_y--;
            }
            m_Ending.alpha_enabled = true;
            if (m_Ending.frame < 160) {
                M_Picture(320, m_Ending.secondary_y, 2, strength);
            } else {
                M_ClearInterior();
            }
            m_Ending.alpha_enabled = false;
        }
        break;
    }
    if (m_Ending.staff == STAFF_GALLERY && m_Ending.frame <= 160) {
        const int16_t strength =
            m_Ending.frame / 20 >= 7 ? 0 : 7 - m_Ending.frame / 20;
        M_Picture(320, 128, 8, strength);
        M_Picture(192, 240, 9, strength);
    }
    if (m_Ending.staff == STAFF_VERDICT) {
        const uint16_t keys = input->single | input->players[0];
        m_Ending.keys =
            m_Ending.session->options.fix_debouncing && m_Ending.key_held
            ? 0
            : keys;
        m_Ending.key_held = keys != 0;
    }
    M_Snow();
    if (m_Ending.auto_adjust && m_Ending.clock->count1 > 1) {
        m_Ending.alpha_requested = false;
        m_Ending.limit = 50;
        m_Ending.auto_adjust = false;
    }
    m_Ending.prepared = true;
}

static bool M_Gate(const uint8_t measure)
{
    return Audio_IsMusicOn()
        ? m_Ending.frame > 192 && Audio_GetSongMeasure() >= measure
        : m_Ending.frame > 256;
}

static void M_Present(void)
{
    Wait_ResetFrame(m_Ending.clock);
    Video_ShowPage(m_Ending.back);
    m_Ending.back ^= 1;
    Video_AccessPage(m_Ending.back);
    m_Ending.prepared = false;
    if (m_Ending.staff == STAFF_CLEAR) {
        if (++m_Ending.clears == 2) {
            m_Ending.segment++;
            if (m_Ending.segment < ARRAY_SIZE(m_Segments)) {
                M_BeginSegment();
            } else {
                m_Ending.staff = STAFF_GALLERY;
                m_Ending.frame = 0;
            }
        }
        return;
    }
    m_Ending.frame = Math16_Wrap(m_Ending.frame + 1);
    if (m_Ending.staff == STAFF_VERDICT) {
        if (m_Ending.fade_tone != 0) {
            Palette_SetTone(m_Ending.fade_tone);
            if ((m_Ending.frame & 1) != 0 && --m_Ending.fade_tone == 0) {
                m_Ending.phase = ENDING_DONE;
            }
        } else if (m_Ending.keys != 0 && m_Ending.frame > 256) {
            Audio_FadeSong(8);
            m_Ending.fade_tone = 100;
            m_Ending.frame = 0;
        }
        return;
    }
    const uint8_t target = m_Ending.staff == STAFF_INITIAL //
        ? 4
        : m_Ending.staff == STAFF_GALLERY //
            ? 66
            : m_Ending.staff == STAFF_ENTER
                ? m_Segments[m_Ending.segment].enter_measure
                : m_Segments[m_Ending.segment].leave_measure;
    if (!M_Gate(target)) {
        return;
    }
    if (m_Ending.staff == STAFF_INITIAL) {
        M_BeginSegment();
    } else if (m_Ending.staff == STAFF_ENTER) {
        m_Ending.staff = m_Ending.segment == 2 ? STAFF_HOLD : STAFF_LEAVE;
        m_Ending.frame = 0;
    } else if (m_Ending.staff == STAFF_HOLD) {
        m_Ending.secondary_y = m_Ending.centers[m_Ending.back];
        m_Ending.segment++;
        M_BeginSegment();
    } else if (m_Ending.staff == STAFF_LEAVE) {
        m_Ending.staff = STAFF_CLEAR;
        m_Ending.clears = 0;
    } else {
        for (int32_t page = 1; page >= 0; page--) {
            Video_AccessPage(page);
            M_Verdict();
        }
        Video_AccessPage(m_Ending.back);
        m_Ending.staff = STAFF_VERDICT;
        m_Ending.key_held = true;
        m_Ending.frame = 0;
    }
}

static void M_Start(
    const ENDING_ASSETS *const assets, const CUTSCENE_SCRIPT *const story,
    const SESSION *const session, WAIT_CLOCK *const clock)
{
    ASSERT(Session_GetCharacter(session->paletted[0]) >= 0);
    ASSERT(
        session->options.rank >= DIFFICULTY_EASY
        && session->options.rank <= DIFFICULTY_LUNATIC);
    memset(&m_Ending, 0, sizeof(m_Ending));
    m_Ending.assets = assets;
    m_Ending.story = story;
    m_Ending.session = session;
    m_Ending.clock = clock;
    Video_SetMode(VIDEO_400_LINES);
    Palette_SetTone(0);
    Wait_Delay(&m_Ending.wait, clock, 96);
}

static M_EVENTS M_Step(const INPUT_FRAME *const input)
{
    M_EVENTS events = {};
    while (true) {
        switch (m_Ending.phase) {
        case ENDING_WAIT:
            if (!Wait_Ready(&m_Ending.wait, m_Ending.clock, false, 0)) {
                return events;
            }
            Video_AccessPage(0);
            Video_ShowPage(0);
            Video_Clear();
            Text_Clear(TEXT_WHITE);
            Cutscene_Begin(m_Ending.story, m_Ending.clock);
            m_Ending.phase = ENDING_STORY;
            break;
        case ENDING_STORY: {
            const CUTSCENE_EVENTS story = Cutscene_Update(input);
            events.sensed |= story.sensed;
            if (!story.complete) {
                return events;
            }
            Audio_FadeSong(16);
            Palette_BeginFade(&m_Ending.fade, PALETTE_BLACK_OUT, 4);
            m_Ending.edge = m_Ending.clock->edges;
            m_Ending.phase = ENDING_BLACK_OUT;
            break;
        }
        case ENDING_BLACK_OUT:
            if (m_Ending.edge == m_Ending.clock->edges) {
                return events;
            }
            m_Ending.edge = m_Ending.clock->edges;
            if (!Palette_FadeVSync(&m_Ending.fade)) {
                return events;
            }
            m_Ending.phase = ENDING_VOLUME;
            break;
        case ENDING_VOLUME:
            if (!Audio_IsSongFaded()) {
                return events;
            }
            M_Setup();
            break;
        case ENDING_SYNC:
            if (!Wait_Ready(&m_Ending.wait, m_Ending.clock, false, 0)) {
                return events;
            }
            Wait_ResetFrame(m_Ending.clock);
            m_Ending.phase = ENDING_ROLL;
            break;
        case ENDING_ROLL:
            if (!m_Ending.prepared) {
                events.sensed |= m_Ending.staff == STAFF_VERDICT;
                M_DrawFrame(input);
            }
            if (m_Ending.clock->count1 == 0) {
                return events;
            }
            M_Present();
            break;
        case ENDING_DONE:
            events.complete = true;
            return events;
        }
    }
}

static void M_Update(void)
{
    const M_EVENTS events = M_Step(g_Input);
    if (events.complete) {
        Session_FinishStory(&g_Program.run.session);
        Scene_Request(SCENE_SCORES);
    } else if (events.sensed) {
        Input_Keep(g_Input, true);
    }
}

static RESULT M_Begin(const SCENE from)
{
    const SESSION *const session = &g_Program.run.session;
    const int32_t character = Session_GetCharacter(session->paletted[0]);
    ASSERT(character >= 0);
    M_Start(
        &g_Assets->ending, &g_Assets->cutscenes.endings[character], session,
        &g_Program.run.clock);
    Program_Enter(from);
    return OK;
}

const SCENE_STRATEGY g_SceneEnding = {
    .begin = M_Begin,
    .update = M_Update,
};
