#include "th03/scenes/music_room.h"

#include "th03/assets/loaders/pictures.h"
#include "th03/assets/state.h"
#include "th03/audio.h"
#include "th03/display/draw.h"
#include "th03/display/palette.h"
#include "th03/display/text.h"
#include "th03/display/video.h"
#include "th03/program.h"

#include "core/base/cp932.h"
#include "pc98/zun/master_rng.h"

#include <string.h>

typedef struct {
    bool sensed;
    bool complete;
} M_EVENTS;

typedef struct {
    int16_t x;
    int16_t y;
    int16_t velocity_x;
    int16_t velocity_y;
    uint8_t angle;
    int8_t angular_velocity;
} MUSIC_POLYGON;

typedef enum {
    MUSIC_RELEASE,
    MUSIC_CONTROLS,
    MUSIC_COMMENT,
    MUSIC_EXIT_RELEASE,
    MUSIC_DONE,
} MUSIC_PHASE;

typedef struct {
    const MUSIC_ROOM_ASSETS *assets;
    WAIT_CLOCK *clock;
    WAIT wait;
    MUSIC_POLYGON polygons[16];
    uint32_t seed;
    bool initialized;
    uint8_t playing;
    uint8_t selection;
    uint8_t back;
    uint16_t pending_keys;
    MUSIC_PHASE phase;
    uint8_t blue[VIDEO_VISIBLE_SIZE];
    uint8_t comment[320 * 320];
} MUSIC_ROOM;

static MUSIC_ROOM m_Room;

static const MUSIC_ID m_Songs[MUSIC_ROOM_TRACK_COUNT] = {
    MUSIC_OP,      MUSIC_SELECT,   MUSIC_REIMU,  MUSIC_MIMA,   MUSIC_MARISA,
    MUSIC_ELLEN,   MUSIC_KOTOHIME, MUSIC_KANA,   MUSIC_RIKAKO, MUSIC_DECISIVE,
    MUSIC_CHIYURI, MUSIC_YUMEMI,   MUSIC_DEMO1,  MUSIC_DEMO2,  MUSIC_DEMO3,
    MUSIC_DEMO4,   MUSIC_DEMO5,    MUSIC_ENDING, MUSIC_SCORE,
};

static const char *const m_Choices[] = {
    "NO.1     　夢は時空を越えて     ", "NO.2    　 　 Selection         ",
    "NO.3          東方妖恋談        ", "NO.4        Reincarnation       ",
    "NO.5          Dim. Dream        ", "NO.6   Tabula rasa　～空白少女  ",
    "NO.7   　  Maniacal Princess    ", "NO.8      夢消失  ～Lost Dream  ",
    "NO.9     夢幻遊戯  ～Dream War  ", "NO.10  魔法決戦！～Fight it out!",
    "NO.11    　 Sailor of Time      ", "NO.12     Strawberry Crisis!!   ",
    "NO.13      非統一魔法世界論     ", "NO.14        　魔法鐘愛         ",
    "NO.15        　久遠の夢         ", "NO.16        東方の青い空       ",
    "NO.17         永遠の満月        ", "NO.18       Maple Dream...      ",
    "NO.19         霊人の休日        ", "           　　                 ",
    "           　　Ｑｕｉｔ         ",
};

static RESULT M_Comments(
    READER *const reader, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, MUSIC_ROOM_ASSETS *const out)
{
    for (size_t track = 0; track < MUSIC_ROOM_TRACK_COUNT; track++) {
        for (size_t line = 0; line < MUSIC_ROOM_COMMENT_LINES; line++) {
            char bytes[42];
            Reader_ReadBytes(reader, bytes, sizeof(bytes));
            MUST(Reader_Result(reader));
            size_t length = 0;
            while (length < 40 && bytes[length] != '\0') {
                length++;
            }
            if (length == 0) {
                continue;
            }
            char *text;
            MUST(Cp932_Decode(bytes, length, &text));
            const RESULT result = Fonts_LoadText(
                font, text, allocator, &out->comments[track][line]);
            Mem_Free(text);
            MUST(result);
        }
    }
    return OK;
}

RESULT MusicRoom_Load(
    VFS *const files, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, MUSIC_ROOM_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    MUST(Pictures_Load(files, "OP3.PI", allocator, &out->background));
    FAIL_IF(
        out->background.width != 640 || out->background.height != 400,
        "Invalid Music Room picture dimensions");
    for (size_t i = 0; i < ARRAY_SIZE(m_Choices); i++) {
        MUST(Fonts_LoadText(font, m_Choices[i], allocator, &out->choices[i]));
    }
    READER reader;
    MUST(Vfs_Open(files, "MUSIC.TXT", VFS_STREAM, &reader));
    const RESULT result = M_Comments(&reader, font, allocator, out);
    Reader_Close(&reader);
    return result;
}

static void M_PolygonInit(MUSIC_POLYGON *const polygon, const bool respawn)
{
    polygon->x = MasterRng_Next(&m_Room.seed) % 640;
    polygon->y = respawn ? -1600 : MasterRng_Next(&m_Room.seed) % 6400;
    polygon->velocity_x = respawn //
        ? 8 - (MasterRng_Next(&m_Room.seed) & 15)
        : 4 - (MasterRng_Next(&m_Room.seed) & 7);
    if (polygon->velocity_x == 0) {
        polygon->velocity_x = 1;
    }
    polygon->velocity_y = 32 + (MasterRng_Next(&m_Room.seed) & 3) * 16;
    polygon->angle = (uint8_t)MasterRng_Next(&m_Room.seed);
    polygon->angular_velocity =
        (int8_t)(4 - (MasterRng_Next(&m_Room.seed) & 7));
    if (polygon->angular_velocity == 0) {
        polygon->angular_velocity = 4;
    }
}

static void M_Blue(const bool capture)
{
    const uint8_t *const page = g_Video->pages[g_Video->drawing_page];
    for (size_t i = 0; i < VIDEO_VISIBLE_SIZE; i++) {
        if (capture) {
            m_Room.blue[i] = page[i] & 1;
        } else {
            Video_WritePixel(i, 14, m_Room.blue[i]);
        }
    }
}

static void M_CommentBackground(const bool capture)
{
    const uint8_t *const page = g_Video->pages[g_Video->drawing_page];
    size_t position = 0;
    for (size_t y = 64; y < 384; y++) {
        for (size_t x = 304; x < 624; x++) {
            const size_t offset = y * 640 + x;
            if (capture) {
                m_Room.comment[position] = page[offset];
            } else {
                Video_WritePixel(offset, 0, m_Room.comment[position]);
            }
            position++;
        }
    }
}

static void M_Track(const uint8_t selection, const uint8_t color)
{
    const FONTS_TEXT *const text = &m_Room.assets->choices[selection];
    Video_AccessPage(m_Room.back ^ 1);
    Draw_Text(text->glyphs, text->count, 16, 40 + selection * 16, color | 0x20);
    Video_AccessPage(m_Room.back);
    Draw_Text(text->glyphs, text->count, 16, 40 + selection * 16, color | 0x20);
}

static void M_Comment(void)
{
    M_Blue(false);
    M_CommentBackground(false);
    for (size_t line = 0; line < MUSIC_ROOM_COMMENT_LINES; line++) {
        const FONTS_TEXT *const text =
            &m_Room.assets->comments[m_Room.playing][line];
        Draw_Text(
            text->glyphs, text->count, 304, 64 + line * 16,
            line == 0 ? 0x1f : 0x1d);
    }
    M_Blue(true);
}

static void M_Animate(void)
{
    M_Blue(false);
    if (!m_Room.initialized) {
        for (size_t i = 0; i < ARRAY_SIZE(m_Room.polygons); i++) {
            M_PolygonInit(&m_Room.polygons[i], false);
        }
        m_Room.initialized = true;
    }
    for (size_t i = 0; i < ARRAY_SIZE(m_Room.polygons); i++) {
        MUSIC_POLYGON *const polygon = &m_Room.polygons[i];
        MATH16_VECTOR vertices[6];
        const uint8_t count = i / 4 + 3;
        const int16_t radius = (i & 3) * 16 + 64;
        for (uint8_t v = 0; v < count; v++) {
            const uint8_t angle = (uint8_t)(v * 256 / count + polygon->angle);
            vertices[v] = (MATH16_VECTOR) {
                Math16_PolarX(polygon->x, radius, angle),
                Math16_PolarY(Math16_ToPixel(polygon->y), radius, angle),
            };
        }
        polygon->x = Math16_Wrap(polygon->x + polygon->velocity_x);
        polygon->y = Math16_Wrap(polygon->y + polygon->velocity_y);
        polygon->angle = (uint8_t)(polygon->angle + polygon->angular_velocity);
        if (polygon->x <= 0 || polygon->x >= 639) {
            polygon->velocity_x = Math16_Wrap(-(int32_t)polygon->velocity_x);
        }
        if (polygon->y >= 8000) {
            M_PolygonInit(polygon, true);
        }
        Draw_Polygon(vertices, count, 1, DRAW_OR);
    }
    Video_ShowPage(m_Room.back);
    m_Room.back ^= 1;
    Video_AccessPage(m_Room.back);
    Wait_Delay(&m_Room.wait, m_Room.clock, 1);
}

void MusicRoom_Init(void)
{
    memset(&m_Room, 0, sizeof(m_Room));
    m_Room.seed = 1;
}

static void M_Start(
    const MUSIC_ROOM_ASSETS *const assets, WAIT_CLOCK *const clock)
{
    m_Room.assets = assets;
    m_Room.clock = clock;
    m_Room.phase = MUSIC_RELEASE;
    m_Room.selection = m_Room.playing;
    m_Room.back = 1;
    Wait_Cancel(&m_Room.wait);
    Video_SetMode(VIDEO_400_LINES);
    Text_Clear(TEXT_WHITE);
    Palette_SetTone(0);
    Palette_Show();
    Video_ShowPage(0);
    Video_AccessPage(0);
    Video_Clear();
    Video_AccessPage(1);
    Palette_Import(assets->background.palette);
    Palette_Show();
    Draw_Picture(&assets->background, 0, 0, false);
    for (uint8_t i = 0; i <= MUSIC_ROOM_QUIT; i++) {
        M_Track(i, i == m_Room.selection ? 15 : 3);
    }
    Video_CopyPage(0);
    Video_AccessPage(1);
    M_Blue(true);
    M_CommentBackground(true);
    M_Comment();
    Video_AccessPage(0);
    M_Comment();
    Palette_SetTone(100);
    Palette_Show();
}

static M_EVENTS M_Step(const INPUT_FRAME *const input)
{
    M_EVENTS events = {};
    if (!Wait_Ready(&m_Room.wait, m_Room.clock, false, 0)) {
        return events;
    }
    if (m_Room.phase == MUSIC_COMMENT) {
        M_Comment();
        m_Room.phase = (m_Room.pending_keys & GAME_KEY_CANCEL) != 0
            ? MUSIC_EXIT_RELEASE
            : MUSIC_RELEASE;
    }
    const uint16_t keys = input->single | input->players[0];
    while (true) {
        if (m_Room.phase == MUSIC_DONE) {
            events.complete = true;
            return events;
        }
        events.sensed = true;
        if (m_Room.phase == MUSIC_EXIT_RELEASE) {
            if (keys != 0) {
                M_Animate();
                return events;
            }
            Video_ShowPage(0);
            Video_AccessPage(0);
            Video_Clear();
            m_Room.phase = MUSIC_DONE;
            events.complete = true;
            return events;
        }
        if (m_Room.phase == MUSIC_RELEASE) {
            if (keys != 0) {
                M_Animate();
                return events;
            }
            m_Room.phase = MUSIC_CONTROLS;
        }
        if ((keys & GAME_KEY_UP) != 0) {
            M_Track(m_Room.selection, 3);
            m_Room.selection =
                m_Room.selection == 0 ? MUSIC_ROOM_QUIT : m_Room.selection - 1;
            if (m_Room.selection == MUSIC_ROOM_TRACK_COUNT) {
                m_Room.selection--;
            }
            M_Track(m_Room.selection, 15);
        }
        if ((keys & GAME_KEY_DOWN) != 0) {
            M_Track(m_Room.selection, 3);
            m_Room.selection =
                m_Room.selection == MUSIC_ROOM_QUIT ? 0 : m_Room.selection + 1;
            if (m_Room.selection == MUSIC_ROOM_TRACK_COUNT) {
                m_Room.selection++;
            }
            M_Track(m_Room.selection, 15);
        }
        if ((keys & (GAME_KEY_SHOT | GAME_KEY_OK)) != 0) {
            if (m_Room.selection == MUSIC_ROOM_QUIT) {
                m_Room.phase = MUSIC_EXIT_RELEASE;
                continue;
            }
            Audio_StopSong();
            Audio_LoadSong(m_Songs[m_Room.selection]);
            Audio_StartSong();
            m_Room.playing = m_Room.selection;
            m_Room.pending_keys = keys;
            M_Comment();
            m_Room.phase = MUSIC_COMMENT;
            M_Animate();
            return events;
        }
        if ((keys & GAME_KEY_CANCEL) != 0) {
            m_Room.phase = MUSIC_EXIT_RELEASE;
            continue;
        }
        if (keys == 0) {
            M_Animate();
            return events;
        }
        m_Room.phase = MUSIC_RELEASE;
    }
}

static void M_Update(void)
{
    const M_EVENTS events = M_Step(g_Input);
    if (events.sensed) {
        Input_Keep(g_Input, true);
    }
    if (events.complete) {
        Scene_Request(SCENE_TITLE);
    }
}

static RESULT M_Begin(const SCENE from)
{
    Program_Enter(from);
    M_Start(&g_Assets->music_room, &g_Program.run.clock);
    M_Update();
    return OK;
}

const SCENE_STRATEGY g_SceneMusicRoom = {
    .begin = M_Begin,
    .update = M_Update,
};
