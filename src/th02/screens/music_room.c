#include "th02/screens/music_room.h"

#include "th02/display/draw.h"
#include "th02/input.h"

#include "core/base/assert.h"
#include "core/base/types.h"
#include "pc98/zun/master_rng.h"
#include "pc98/zun/math16.h"

#include <string.h>

// Shared state of the music room's renderer: the captured page snapshots
// and the polygon animation that carries over between visits.

#define MUSIC_POLYGON_COUNT 16

typedef struct {
    int16_t x;
    int16_t y_subpixel;
    int16_t velocity_x;
    int16_t velocity_y_subpixel;
    uint8_t angle;
    int8_t angular_velocity;
} MUSIC_POLYGON;

// Keeps polygon motion across visits, with pixel X, Q12.4 Y and velocity.
typedef struct {
    MUSIC_POLYGON polygons[MUSIC_POLYGON_COUNT];
    bool initialized;
} MUSIC_POLYGONS;

typedef struct {
    uint8_t blue[MUSIC_ROOM_BLUE_SIZE];
    uint8_t comment[4][MUSIC_ROOM_COMMENT_BACKGROUND_SIZE];
} MUSIC_ROOM_BUFFERS;

typedef struct {
    const MUSIC_ROOM_ASSETS *assets;
    const TITLE_ASSETS *menu;
    MUSIC_ROOM_BUFFERS buffers;
    MUSIC_POLYGONS polygons;
    uint32_t seed;
    uint8_t logical_page;
} MUSIC_ROOM_RENDER_STATE;

typedef enum {
    MUSIC_ROOM_RELEASE,
    MUSIC_ROOM_CONTROLS,
    MUSIC_ROOM_COMMENT,
    MUSIC_ROOM_EXIT_RELEASE,
    MUSIC_ROOM_DONE,
} MUSIC_ROOM_PHASE;

typedef struct {
    uint8_t playing;
    bool midi_possible;
    bool midi_active;
    MUSIC_ROOM_AUDIO audio;
    void *audio_context;
    MUSIC_ROOM_PHASE phase;
    uint16_t pending_keys;
    uint8_t selection;
    uint8_t next_visible_page;
} MUSIC_ROOM;

static MUSIC_ROOM m_Room;

static MUSIC_ROOM_RENDER_STATE m_Render;

static void M_InitPolygon(
    MUSIC_POLYGON *const polygon, uint32_t *const seed, const bool respawn)
{
    polygon->x = MasterRng_Next(seed) % 640;
    polygon->y_subpixel = respawn ? -1600 : MasterRng_Next(seed) % 6400;
    polygon->velocity_x = respawn ? 8 - (MasterRng_Next(seed) & 15)
                                  : 4 - (MasterRng_Next(seed) & 7);
    if (polygon->velocity_x == 0) {
        polygon->velocity_x = 1;
    }
    polygon->velocity_y_subpixel = 32 + (MasterRng_Next(seed) & 3) * 16;
    polygon->angle = (uint8_t)MasterRng_Next(seed);
    polygon->angular_velocity = (int8_t)(4 - (MasterRng_Next(seed) & 7));
    if (polygon->angular_velocity == 0) {
        polygon->angular_velocity = 4;
    }
}

// Moves the music room's drifting background polygons and draws their
// previous shapes.
static void M_UpdateAndRenderPolygons(
    MUSIC_POLYGONS *const state, uint32_t *const seed)
{
    if (!state->initialized) {
        for (size_t i = 0; i < MUSIC_POLYGON_COUNT; i++) {
            M_InitPolygon(&state->polygons[i], seed, false);
        }
        state->initialized = true;
    }
    for (size_t i = 0; i < MUSIC_POLYGON_COUNT; i++) {
        MUSIC_POLYGON *const polygon = &state->polygons[i];
        MATH16_VECTOR vertices[7];
        const uint8_t count = i / 4 + 3;
        const int16_t radius = (i & 3) * 16 + 64;
        const int16_t y = Math16_ToPixel(polygon->y_subpixel);
        for (uint8_t point = 0; point < count; point++) {
            const uint8_t angle =
                (uint8_t)((point * 256 / count) + polygon->angle);
            vertices[point] =
                (MATH16_VECTOR) { Math16_PolarX(polygon->x, radius, angle),
                                  Math16_PolarY(y, radius, angle) };
        }
        vertices[count] = vertices[0];
        polygon->x = Math16_Wrap((int32_t)polygon->x + polygon->velocity_x);
        polygon->y_subpixel = Math16_Wrap(
            (int32_t)polygon->y_subpixel + polygon->velocity_y_subpixel);
        polygon->angle = (uint8_t)(polygon->angle + polygon->angular_velocity);
        if (polygon->x <= 0 || polygon->x >= 639) {
            polygon->velocity_x = Math16_Wrap(-(int32_t)polygon->velocity_x);
        }
        if (polygon->y_subpixel >= 8000) {
            M_InitPolygon(polygon, seed, true);
        }
        Draw_PolygonFill(g_Clip, vertices, count);
    }
}

static void M_Clear(void)
{
    Draw_ChargerSetColor(0);
    Draw_ChargerOff();
    Video_Clear();
}

static void M_Image(const TITLE_IMAGE *const image)
{
    Palette_Import(image->palette);
    Palette_Show();
    Video_PutImage8(
        g_Clip, image->view.pixels, image->view.width, image->view.height, 0,
        0);
}

static void M_Blue(const bool capture)
{
    for (uint16_t offset = 0; offset < MUSIC_ROOM_BLUE_SIZE; offset++) {
        if (capture) {
            m_Render.buffers.blue[offset] =
                Video_ReadPlaneByte(g_Video->drawing_page, 0, offset);
        } else {
            Video_WritePlaneByte(0, offset, m_Render.buffers.blue[offset]);
        }
    }
}

static void M_CommentBackground(const bool capture)
{
    size_t position = 0;
    for (int region = 0; region < 2; region++) {
        const int16_t left = region == 0 ? 20 : 38;
        const int16_t top = region == 0 ? 64 : 80;
        const int16_t bottom = region == 0 ? 80 : 384;
        for (int16_t y = top; y < bottom; y++) {
            for (int16_t x = left; x < left + 40; x++) {
                const uint16_t offset = y * 80 + x;
                for (uint8_t plane = 0; plane < 4; plane++) {
                    uint8_t *const byte =
                        &m_Render.buffers.comment[plane][position];
                    if (capture) {
                        *byte = Video_ReadPlaneByte(
                            g_Video->drawing_page, plane, offset);
                    } else {
                        Video_WritePlaneByte(plane, offset, *byte);
                    }
                }
                position++;
            }
        }
    }
}

static void M_Track(const uint8_t selection, const uint8_t color)
{
    if (m_Render.assets == nullptr) {
        return;
    }
    ASSERT(selection <= MUSIC_ROOM_QUIT);
    const DRAW_TEXT *const text = &m_Render.assets->choices[selection];
    Video_AccessPage(1 - m_Render.logical_page);
    Draw_Text(
        text->glyphs, text->count, 16, (selection + 6) * 16, color | 0x20);
    Video_AccessPage(m_Render.logical_page);
    Draw_Text(
        text->glyphs, text->count, 16, (selection + 6) * 16, color | 0x20);
}

static void M_Comment(const uint8_t selection)
{
    if (m_Render.assets == nullptr) {
        return;
    }
    ASSERT(selection < MUSIC_ROOM_TRACK_COUNT);
    M_Blue(false);
    M_CommentBackground(false);
    for (int line = 0; line < MUSIC_ROOM_COMMENT_LINES; line++) {
        const DRAW_TEXT *const text =
            &m_Render.assets->comments[selection][line];
        Draw_Text(
            text->glyphs, text->count, line == 0 ? 160 : 304,
            line == 0 ? 64 : (line + 4) * 16, line == 0 ? 0x1f : 0x1d);
    }
    M_Blue(true);
}

static void M_InitRender(void)
{
    memset(&m_Render, 0, sizeof(m_Render));
    m_Render.seed = 1;
}

static void M_BeginRender(
    const MUSIC_ROOM_ASSETS *const assets, const TITLE_ASSETS *const menu,
    const uint8_t selection)
{
    m_Render.assets = assets;
    m_Render.menu = menu;
    if (assets == nullptr) {
        return;
    }
    ASSERT(
        assets->background.view.width == VIDEO_WIDTH
        && assets->background.view.height == VIDEO_HEIGHT);
    ASSERT(
        menu->menu_background.view.width == VIDEO_WIDTH
        && menu->menu_background.view.height == VIDEO_HEIGHT);
    ASSERT(selection < MUSIC_ROOM_TRACK_COUNT);
    m_Render.logical_page = 1;
    Palette_SetTone(0);
    Video_ShowPage(0);
    Video_AccessPage(0);
    M_Clear();
    Video_AccessPage(1);
    M_Image(&m_Render.assets->background);
    for (uint8_t i = 0; i <= MUSIC_ROOM_QUIT; i++) {
        M_Track(i, i == selection ? 15 : 3);
    }
    Video_CopyPage(0);
    Video_AccessPage(1);
    Video_ShowPage(0);
    M_Blue(true);
    M_CommentBackground(true);
    Video_AccessPage(1);
    M_Comment(selection);
    Video_AccessPage(0);
    M_Comment(selection);
    Palette_SetTone(100);
}

static void M_Frame(void)
{
    if (m_Render.assets == nullptr) {
        return;
    }
    M_Blue(false);
    Draw_ChargerSetColor(15);
    Draw_ChargerSetPlanes(1);
    M_UpdateAndRenderPolygons(&m_Render.polygons, &m_Render.seed);
    Draw_ChargerOff();
}

static void M_Flip(const uint8_t drawing_page, const uint8_t visible_page)
{
    if (m_Render.assets == nullptr) {
        return;
    }
    Video_ShowPage(visible_page);
    m_Render.logical_page = drawing_page;
    Video_AccessPage(drawing_page);
}

static void M_End(void)
{
    if (m_Render.assets == nullptr) {
        return;
    }
    Video_ShowPage(0);
    Video_AccessPage(0);
    M_Clear();
    Video_AccessPage(1);
    M_Image(&m_Render.menu->menu_background);
    Palette_Import(m_Render.menu->menu_palette);
    Palette_Show();
    Video_CopyPage(0);
    Video_AccessPage(0);
}

static MUSIC_ROOM_EVENTS M_Animate(void)
{
    M_Frame();
    const uint8_t visible_page = m_Room.next_visible_page;
    m_Room.next_visible_page ^= 1;
    M_Flip(m_Room.next_visible_page, visible_page);
    return (MUSIC_ROOM_EVENTS) { .wait_frame = true };
}

static void M_Audio(const MUSIC_ROOM_AUDIO_ACTION action)
{
    if (m_Room.audio != nullptr) {
        const MUSIC_ROOM_AUDIO_REQUEST request = { action, m_Room.selection,
                                                   m_Room.midi_active };
        m_Room.audio(m_Room.audio_context, &request);
    }
}

static void M_Play(void)
{
    const bool midi_active = m_Room.midi_active;
    m_Room.midi_active = m_Room.midi_possible;
    M_Audio(MUSIC_ROOM_LOAD);
    m_Room.midi_active = false;
    M_Audio(MUSIC_ROOM_LOAD);
    m_Room.midi_active = midi_active;
    M_Audio(MUSIC_ROOM_PLAY);
    m_Room.playing = m_Room.selection;
}

void MusicRoom_Init(void)
{
    memset(&m_Room, 0, sizeof(m_Room));
    M_InitRender();
}

void MusicRoom_Reset(void)
{
    const uint8_t playing = m_Room.playing;
    memset(&m_Room, 0, sizeof(m_Room));
    m_Room.playing = playing;
}

void MusicRoom_Begin(
    const MUSIC_ROOM_ASSETS *const assets, const TITLE_ASSETS *const menu,
    const bool midi_possible, const bool midi_active,
    const MUSIC_ROOM_AUDIO audio, void *const audio_context)
{
    ASSERT(m_Room.playing < MUSIC_ROOM_TRACK_COUNT);
    const uint8_t playing = m_Room.playing;
    memset(&m_Room, 0, sizeof(m_Room));
    m_Room.playing = playing;
    m_Room.midi_possible = midi_possible;
    m_Room.midi_active = midi_active;
    m_Room.audio = audio;
    m_Room.audio_context = audio_context;
    m_Room.selection = m_Room.playing;
    m_Room.next_visible_page = 1;
    M_BeginRender(assets, menu, m_Room.selection);
}

MUSIC_ROOM_EVENTS MusicRoom_Update(const uint16_t keys)
{
    if (m_Room.phase == MUSIC_ROOM_DONE) {
        return (MUSIC_ROOM_EVENTS) { .done = true };
    }
    if (m_Room.phase == MUSIC_ROOM_COMMENT) {
        M_Comment(m_Room.selection);
        m_Room.phase = (m_Room.pending_keys & GAME_KEY_CANCEL) != 0
            ? MUSIC_ROOM_EXIT_RELEASE
            : MUSIC_ROOM_RELEASE;
    }
    for (;;) {
        if (m_Room.phase == MUSIC_ROOM_EXIT_RELEASE) {
            if (keys != 0) {
                return M_Animate();
            }
            M_End();
            m_Room.phase = MUSIC_ROOM_DONE;
            return (MUSIC_ROOM_EVENTS) { .done = true };
        }
        if (m_Room.phase == MUSIC_ROOM_RELEASE) {
            if (keys != 0) {
                return M_Animate();
            }
            m_Room.phase = MUSIC_ROOM_CONTROLS;
        }
        if ((keys & GAME_KEY_UP) != 0) {
            M_Track(m_Room.selection, 3);
            m_Room.selection =
                m_Room.selection > 0 ? m_Room.selection - 1 : MUSIC_ROOM_QUIT;
            if (m_Room.selection == MUSIC_ROOM_TRACK_COUNT) {
                m_Room.selection--;
            }
            M_Track(m_Room.selection, 15);
        }
        if ((keys & GAME_KEY_DOWN) != 0) {
            M_Track(m_Room.selection, 3);
            m_Room.selection =
                m_Room.selection < MUSIC_ROOM_QUIT ? m_Room.selection + 1 : 0;
            if (m_Room.selection == MUSIC_ROOM_TRACK_COUNT) {
                m_Room.selection++;
            }
            M_Track(m_Room.selection, 15);
        }
        if ((keys & (GAME_KEY_SHOT | GAME_KEY_OK)) != 0) {
            if (m_Room.selection == MUSIC_ROOM_QUIT) {
                m_Room.phase = MUSIC_ROOM_EXIT_RELEASE;
                continue;
            }
            M_Play();
            M_Comment(m_Room.selection);
            m_Room.pending_keys = keys;
            m_Room.phase = MUSIC_ROOM_COMMENT;
            return M_Animate();
        }
        if ((keys & GAME_KEY_CANCEL) != 0) {
            m_Room.phase = MUSIC_ROOM_EXIT_RELEASE;
            continue;
        }
        if (keys == 0) {
            return M_Animate();
        }
        m_Room.phase = MUSIC_ROOM_RELEASE;
    }
}
