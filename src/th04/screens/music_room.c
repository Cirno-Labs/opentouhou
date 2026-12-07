#include "th04/screens/music_room.h"

#include "th04/assets/loaders/pictures.h"
#include "th04/audio.h"
#include "th04/display/draw.h"
#include "th04/display/palette.h"
#include "th04/display/text.h"
#include "th04/display/video.h"
#include "th04/random.h"

#include "core/base/assert.h"
#include "core/base/cp932.h"

#include <string.h>

typedef struct {
    MATH16_VECTOR center;
    MATH16_VECTOR velocity;
    uint8_t angle;
    uint8_t angular_speed;
} POLYGON;

typedef enum {
    MUSIC_INITIAL,
    MUSIC_INITIAL_SECOND,
    MUSIC_ENTRY_RELEASE,
    MUSIC_CONTROLS,
    MUSIC_UNPUT_SECOND,
    MUSIC_COMMENT_EFFECT,
    MUSIC_COMMENT_FINAL,
    MUSIC_EXIT_RELEASE,
    MUSIC_EXIT_FADE,
    MUSIC_COMPLETE,
} MUSIC_PHASE;

static const char *const m_Choices[] = {
    "No.1   幻想郷  ～ Lotus Land Story", "No.2         Witching Dream       ",
    "No.3         Selene's light       ", "No.4  装飾戦　～ Decoration Battle",
    "No.5        Break the Sabbath     ", "No.6   紅響曲  ～ Scarlet Phoneme ",
    "No.7           Bad Apple!!        ", "No.8    霊戦　～ Perdition crisis ",
    "No.9        アリスマエステラ      ", "No.10   少女綺想曲　～ Capriccio  ",
    "No.11  星の器　～ Casket of Star  ", "No.12          Lotus Love         ",
    "No.13 眠れる恐怖 ～Sleeping Terror", "No.14          Dream Land         ",
    "No.15   幽夢　～ Inanimate Dream  ", "No.16     禁じざるをえない遊戯    ",
    "No.17 メイド幻想　～ Icemilk Magic", "No.18  かわいい悪魔　～ Innocence ",
    "No.19             Days            ", "No.20           Peaceful          ",
    "No.21        Arcadian Dream       ", "No.22          幻想の住人         ",
    "                                  ", "            　　Ｑｕｉｔ          ",
};

static const char *const m_Songs[] = {
    "op",    "st00",  "st10",  "st00b", "st01",  "st01b", "st02",  "st02b",
    "st03",  "st03c", "st03b", "st04",  "st04b", "st05",  "st05b", "st06",
    "st06b", "st06c", "end1",  "end2",  "staff", "name",
};

static struct {
    POLYGON polygons[16];
    uint8_t playing;
    bool initialized;
    bool active;
} m_Process;

static struct {
    const MUSIC_ROOM_ASSETS *assets;
    WAIT_CLOCK *clock;
    INPUT_FRAME *input;
    WAIT wait;
    PALETTE_FADE fade;
    MUSIC_PHASE phase;
    uint8_t background[VIDEO_VISIBLE_SIZE];
    uint8_t blue[VIDEO_VISIBLE_SIZE / 8];
    uint16_t keys;
    uint8_t selected;
    uint8_t page;
    uint8_t effect_step;
    bool waiting;
    bool failed;
} m_Music;

static void M_Text(
    const FONTS_TEXT *const text, const int16_t left, const int16_t top,
    const uint8_t color, const uint8_t effect)
{
    Draw_Text(text->glyphs, text->count, left, top, color, effect, 16);
}

static void M_Track(const uint8_t track, const uint8_t color)
{
    Video_AccessPage(1 - m_Music.page);
    M_Text(&m_Music.assets->choices[track], 16, 8 + track * 16, color, 2);
    Video_AccessPage(m_Music.page);
    M_Text(&m_Music.assets->choices[track], 16, 8 + track * 16, color, 2);
}

static void M_BlueRestore(void)
{
    for (size_t i = 0; i < sizeof(m_Music.blue); i++) {
        Video_WritePlaneByte(0, i, m_Music.blue[i]);
    }
}

static void M_RestoreComment(void)
{
    for (size_t y = 64; y < 384; y++) {
        for (size_t x = 320; x < VIDEO_WIDTH; x++) {
            const size_t index = y * VIDEO_WIDTH + x;
            Video_WritePixel(index, 0, m_Music.background[index]);
        }
    }
}

static void M_Comment(const uint8_t effect)
{
    for (size_t line = 0; line < MUSIC_ROOM_COMMENT_LINES; line++) {
        M_Text(
            &m_Music.assets->comments[m_Process.playing][line], 320,
            (line + 4) * 16, 7, effect);
    }
}

static void M_InitPolygon(POLYGON *const polygon, const bool initial)
{
    polygon->center.x = Random_Next() % VIDEO_WIDTH;
    polygon->center.y = initial ? Random_Next() % (VIDEO_HEIGHT * 16) : -1600;
    int16_t speed = (initial ? 4 : 8) - (Random_Next() & (initial ? 7 : 15));
    polygon->velocity.x = speed == 0 ? 1 : speed;
    polygon->velocity.y = 32 + ((Random_Next() & 3) << 4);
    polygon->angle = (uint8_t)Random_Next();
    polygon->angular_speed = (uint8_t)(4 - (Random_Next() & 7));
    if (polygon->angular_speed == 0) {
        polygon->angular_speed = 4;
    }
}

static void M_Polygons(void)
{
    if (!m_Process.initialized) {
        for (size_t i = 0; i < ARRAY_SIZE(m_Process.polygons); i++) {
            M_InitPolygon(&m_Process.polygons[i], true);
        }
        m_Process.initialized = true;
    }
    for (size_t i = 0; i < ARRAY_SIZE(m_Process.polygons); i++) {
        POLYGON *const polygon = &m_Process.polygons[i];
        MATH16_VECTOR points[7];
        const uint8_t count = 3 + i / 4;
        const int16_t radius = 64 + (i & 3) * 16;
        for (uint8_t vertex = 0; vertex < count; vertex++) {
            const uint8_t angle = vertex * 256 / count + polygon->angle;
            points[vertex].x = Math16_PolarX(polygon->center.x, radius, angle);
            points[vertex].y =
                Math16_PolarY(Math16_ToPixel(polygon->center.y), radius, angle);
        }
        points[count] = points[0];
        polygon->center.x =
            Math16_Wrap(polygon->center.x + polygon->velocity.x);
        polygon->center.y =
            Math16_Wrap(polygon->center.y + polygon->velocity.y);
        polygon->angle += polygon->angular_speed;
        if (polygon->center.x <= 0 || polygon->center.x >= VIDEO_WIDTH - 1) {
            polygon->velocity.x = Math16_Wrap(-polygon->velocity.x);
        }
        if (polygon->center.y >= 8000) {
            M_InitPolygon(polygon, false);
        }
        Draw_Polygon(points, count, 1);
    }
}

static void M_Animate(const MUSIC_PHASE next)
{
    M_BlueRestore();
    M_Polygons();
    Video_ShowPage(m_Music.page);
    m_Music.page = 1 - m_Music.page;
    Video_AccessPage(m_Music.page);
    Wait_Delay(&m_Music.wait, m_Music.clock, 1);
    m_Music.waiting = true;
    m_Music.phase = next;
}

static void M_AfterControls(void)
{
    if ((m_Music.keys & GAME_KEY_CANCEL) != 0) {
        m_Music.phase = MUSIC_EXIT_RELEASE;
    } else if (m_Music.keys == 0) {
        M_Animate(MUSIC_CONTROLS);
    } else {
        m_Music.phase = MUSIC_ENTRY_RELEASE;
    }
}

static void M_Controls(const INPUT_SAMPLE *const sample)
{
    Input_Reset(m_Music.input, sample);
    m_Music.keys = m_Music.input->actions;
    if ((m_Music.keys & GAME_KEY_UP) != 0) {
        M_Track(m_Music.selected, 5);
        m_Music.selected =
            m_Music.selected == 0 ? MUSIC_ROOM_QUIT : m_Music.selected - 1;
        if (m_Music.selected == MUSIC_ROOM_TRACK_COUNT) {
            m_Music.selected--;
        }
        M_Track(m_Music.selected, 3);
    }
    if ((m_Music.keys & GAME_KEY_DOWN) != 0) {
        M_Track(m_Music.selected, 5);
        m_Music.selected =
            m_Music.selected == MUSIC_ROOM_QUIT ? 0 : m_Music.selected + 1;
        if (m_Music.selected == MUSIC_ROOM_TRACK_COUNT) {
            m_Music.selected++;
        }
        M_Track(m_Music.selected, 3);
    }
    if ((m_Music.keys & (GAME_KEY_OK | GAME_KEY_SHOT)) != 0) {
        if (m_Music.selected == MUSIC_ROOM_QUIT) {
            m_Music.phase = MUSIC_EXIT_RELEASE;
        } else {
            Audio_FadeSong(32);
            m_Process.playing = m_Music.selected;
            M_RestoreComment();
            M_Animate(MUSIC_UNPUT_SECOND);
        }
    } else {
        M_AfterControls();
    }
}

static RESULT M_Update(const INPUT_SAMPLE *const sample)
{
    while (true) {
        if (m_Music.waiting) {
            if (!Wait_IsReady(&m_Music.wait, m_Music.clock)) {
                return OK;
            }
            m_Music.waiting = false;
        }
        switch (m_Music.phase) {
        case MUSIC_INITIAL:
            M_BlueRestore();
            M_RestoreComment();
            M_Comment(2);
            M_Animate(MUSIC_INITIAL_SECOND);
            break;
        case MUSIC_INITIAL_SECOND:
            M_Comment(2);
            M_BlueRestore();
            Palette_SetTone(100);
            m_Music.phase = MUSIC_ENTRY_RELEASE;
            break;
        case MUSIC_ENTRY_RELEASE:
        case MUSIC_EXIT_RELEASE:
            Input_Reset(m_Music.input, sample);
            if (m_Music.input->actions != 0) {
                M_Animate(m_Music.phase);
            } else if (m_Music.phase == MUSIC_ENTRY_RELEASE) {
                m_Music.phase = MUSIC_CONTROLS;
            } else {
                Audio_FadeSong(16);
                Video_ShowPage(0);
                Video_AccessPage(0);
                Palette_BeginFade(
                    &m_Music.fade, m_Music.clock, PALETTE_BLACK_OUT, 1);
                m_Music.phase = MUSIC_EXIT_FADE;
            }
            break;
        case MUSIC_CONTROLS:
            M_Controls(sample);
            break;
        case MUSIC_UNPUT_SECOND:
            M_RestoreComment();
            M_BlueRestore();
            M_RestoreComment();
            m_Music.effect_step = 0;
            M_Comment(4);
            M_Animate(MUSIC_COMMENT_EFFECT);
            break;
        case MUSIC_COMMENT_EFFECT:
            m_Music.effect_step++;
            if (m_Music.effect_step < 8) {
                M_Comment(4 + m_Music.effect_step / 2);
                M_Animate(MUSIC_COMMENT_EFFECT);
            } else {
                M_Comment(2);
                M_Animate(MUSIC_COMMENT_FINAL);
            }
            break;
        case MUSIC_COMMENT_FINAL:
            M_Comment(2);
            M_BlueRestore();
            MUST(Audio_LoadSong(m_Songs[m_Process.playing]));
            Audio_StartSong();
            M_AfterControls();
            break;
        case MUSIC_EXIT_FADE:
            if (!Palette_UpdateFade(&m_Music.fade, m_Music.clock)) {
                return OK;
            }
            MUST(Audio_LoadSong("op"));
            Audio_StartSong();
            m_Music.phase = MUSIC_COMPLETE;
            break;
        case MUSIC_COMPLETE:
            return OK;
        }
    }
}

static RESULT M_Comments(
    VFS *const files, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, MUSIC_ROOM_ASSETS *const assets)
{
    READER reader;
    MUST(Vfs_Open(files, "op/_music.txt", VFS_STREAM, &reader));
    uint8_t bytes[MUSIC_ROOM_TRACK_COUNT * MUSIC_ROOM_COMMENT_LINES * 40];
    Reader_ReadBytes(&reader, bytes, sizeof(bytes));
    const RESULT read = Reader_Result(&reader);
    Reader_Close(&reader);
    MUST(read);
    for (size_t track = 0; track < MUSIC_ROOM_TRACK_COUNT; track++) {
        for (size_t line = 0; line < MUSIC_ROOM_COMMENT_LINES; line++) {
            uint8_t *const text =
                bytes + (track * MUSIC_ROOM_COMMENT_LINES + line) * 40;
            text[38] = 0;
            if (text[0] == 0 || (line != 0 && text[0] == ';')) {
                continue;
            }
            char *utf8;
            MUST(Cp932_Decode(
                (const char *)text, strlen((const char *)text), &utf8));
            const RESULT loaded = Fonts_LoadText(
                font, utf8, allocator, &assets->comments[track][line]);
            Mem_Free(utf8);
            MUST(loaded);
        }
    }
    return OK;
}

RESULT MusicRoom_Load(
    VFS *const files, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, MUSIC_ROOM_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    MUSIC_ROOM_ASSETS assets = {};
    MUST(Pictures_Load(files, "op/music.pi", allocator, &assets.background));
    FAIL_IF(
        assets.background.width != VIDEO_WIDTH
            || assets.background.height != VIDEO_HEIGHT,
        "Music Room background must be 640 by 400");
    for (size_t i = 0; i < ARRAY_SIZE(m_Choices); i++) {
        MUST(Fonts_LoadText(font, m_Choices[i], allocator, &assets.choices[i]));
    }
    MUST(M_Comments(files, font, allocator, &assets));
    *out = assets;
    return OK;
}

void MusicRoom_BeginProcess(void)
{
    ASSERT(m_Music.assets == nullptr && !m_Process.active);
    memset(&m_Process, 0, sizeof(m_Process));
    m_Process.active = true;
}

void MusicRoom_EndProcess(void)
{
    ASSERT(m_Music.assets == nullptr);
    memset(&m_Process, 0, sizeof(m_Process));
}

void MusicRoom_Begin(
    const MUSIC_ROOM_ASSETS *const assets, WAIT_CLOCK *const clock,
    INPUT_FRAME *const input)
{
    ASSERT(m_Music.assets == nullptr && m_Process.active);
    memset(&m_Music, 0, sizeof(m_Music));
    m_Music.assets = assets;
    m_Music.clock = clock;
    m_Music.input = input;
    m_Music.selected = m_Process.playing;
    m_Music.page = 1;
    Text_Clear(TEXT_WHITE);
    Palette_SetTone(0);
    Video_ShowPage(0);
    Video_AccessPage(0);
    Video_Clear();
    Video_AccessPage(1);
    Palette_Import(assets->background.palette);
    Palette_Show();
    Draw_Picture(&assets->background, 0, 0, UINT16_MAX);
    for (uint8_t track = 0; track <= MUSIC_ROOM_QUIT; track++) {
        M_Track(track, track == m_Music.selected ? 3 : 5);
    }
    Video_CopyPage(0);
    memcpy(m_Music.background, g_Video->pages[0], sizeof(m_Music.background));
    Video_AccessPage(1);
    Video_ShowPage(0);
    for (size_t i = 0; i < sizeof(m_Music.blue); i++) {
        m_Music.blue[i] = Video_ReadPlaneByte(1, 0, i);
    }
}

RESULT MusicRoom_Update(const INPUT_SAMPLE *const sample, bool *const complete)
{
    ASSERT(m_Music.assets != nullptr);
    *complete = false;
    FAIL_IF(m_Music.failed, "Music Room requires End after failure");
    const RESULT result = M_Update(sample);
    m_Music.failed = !IS_OK(result);
    *complete = m_Music.phase == MUSIC_COMPLETE;
    return result;
}

void MusicRoom_End(void)
{
    memset(&m_Music, 0, sizeof(m_Music));
}
