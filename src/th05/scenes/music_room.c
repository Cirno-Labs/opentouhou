#include "th05/scenes/music_room.h"

#include "th05/assets/state.h"
#include "th05/audio.h"
#include "th05/display/draw.h"
#include "th05/display/fade.h"
#include "th05/display/text.h"
#include "th05/display/video.h"
#include "th05/input.h"
#include "th05/piano.h"
#include "th05/session.h"
#include "th05/wait.h"

#include "core/base/assert.h"
#include "pc98/zun/palette.h"
#include "pc98/zun/random.h"

#include <string.h>

// The music room plays the tracks of all five games: left and right switch
// the game, up and down scroll a twelve-row list. Text goes on the drawing
// page and, after the next flip, on the other one; the comment fades in
// through the text effects. Every flip restores the blue plane, redraws
// the keyboard and fills 14 polygons in blue over it.

#define M_POLYGONS 14
#define M_VISIBLE_TRACKS 12
#define M_LIST_LEFT 12
#define M_LIST_TOP 96
#define M_LIST_WIDTH 288
#define M_GAME_TOP 32
#define M_COMMENT_LEFT 320
#define M_TITLE_TOP 32
#define M_COMMENT_TOP 180
#define M_SELECTED 3
#define M_TRACK 5
#define M_COMMENT 7
#define M_BOLD 2
#define M_MASK 4
#define M_JOBS 48

static_assert(PIANO_PARTS == AUDIO_NOTE_PARTS);

typedef struct {
    MATH16_VECTOR center;
    MATH16_VECTOR velocity;
    uint8_t angle;
    uint8_t angular_speed;
} POLYGON;

typedef enum {
    MUSIC_JOBS,
    MUSIC_HELD,
    MUSIC_CONTROLS,
    MUSIC_STAGES,
    MUSIC_RELEASE,
    MUSIC_EXIT_FADE,
    MUSIC_COMPLETE,
} MUSIC_PHASE;

// The checks of one controls pass, each on the keys sensed at its start.
typedef enum {
    CONTROLS_UP,
    CONTROLS_DOWN,
    CONTROLS_SIDES,
    CONTROLS_PLAY,
    CONTROLS_CANCEL,
    CONTROLS_TAIL,
} CONTROLS;

typedef enum {
    JOB_FLIP,
    JOB_TRACKLIST,
    JOB_TRACK,
    JOB_COMMENT_UNPUT,
    JOB_COMMENT_LOAD,
    JOB_COMMENT_PUT,
    JOB_EFFECT,
    JOB_FADE_SONG,
    JOB_PLAY_SONG,
    JOB_TONE,
} JOB_KIND;

// One step of drawing or sound between flips, with its arguments taken
// when the controls queued it.
typedef struct {
    JOB_KIND kind;
    uint8_t a;
    uint8_t b;
} JOB;

static const char *const m_Songs[MUSIC_ROOM_GAMES][MUSIC_ROOM_TRACKS_MAX] = {
    {
        "r_00",
        "r_01",
        "r_02",
        "r_03",
        "r_04",
        "r_05",
        "r_06",
        "r_07",
        "r_08",
        "r_09",
        "r_10",
        "r_11",
        "r_12",
        "r_13",
    },
    {
        "h_op",
        "h_st00",
        "h_st00b",
        "h_st01",
        "h_st01b",
        "h_st02",
        "h_st02b",
        "h_st03",
        "h_st03b",
        "h_st04",
        "h_st04b",
        "h_st05",
        "h_st05b",
        "h_end",
        "h_staff",
        "h_ng00",
        "h_ng01",
        "h_ng02",
    },
    {
        "y_op",    "y_select", "y_00mm",  "y_01mm",  "y_02mm",  "y_03mm",
        "y_04mm",  "y_05mm",   "y_06mm",  "y_dec",   "y_07mm",  "y_08mm",
        "y_demo1", "y_demo2",  "y_demo3", "y_demo4", "y_demo5", "y_ed",
        "y_score", "y_win",    "y_over",  "y_ng00",  "y_ng01",  "y_ng02",
    },
    {
        "g_op",    "g_st00",  "g_st10",  "g_st00b", "g_st01",  "g_st01b",
        "g_st02",  "g_st02b", "g_st03",  "g_st03c", "g_st03b", "g_st04",
        "g_st04b", "g_st05",  "g_st05b", "g_st06",  "g_st06b", "g_st06c",
        "g_end1",  "g_end2",  "g_staff", "g_name",  "g_ng00",  "g_ng01",
        "g_ng02",  "g_ng03",  "g_ng04",  "g_ng05",
    },
    {
        "op",    "st00",  "st00b", "st01", "st01b", "st02", "st02b", "st03",
        "st03b", "st03c", "st03d", "st04", "st04b", "st05", "st05b", "st06",
        "st06b", "ed00",  "ed01",  "ed02", "staff", "exed", "name",
    },
};

static const CLIP m_Screen = { 0, 0, VIDEO_WIDTH - 1, VIDEO_HEIGHT - 1 };

static struct {
    POLYGON polygons[M_POLYGONS];
    uint8_t game;
    bool initialized;
    bool active;
} m_Process;

static struct {
    const MUSIC_ROOM_ASSETS *assets;
    WAIT wait;
    FADE fade;
    MUSIC_PHASE phase;
    MUSIC_PHASE after_jobs;
    CONTROLS stage;
    JOB jobs[M_JOBS];
    uint8_t job_count;
    uint8_t job_next;
    uint8_t background[VIDEO_VISIBLE_SIZE];
    uint8_t blue[VIDEO_VISIBLE_SIZE / 8];
    uint16_t keys;
    int16_t held_frames;
    int16_t top;
    uint8_t selected;
    uint8_t playing;
    uint8_t count;
    uint8_t comment_game;
    uint8_t comment_track;
    uint8_t effect;
    uint8_t page;
    bool comment_shown;
    bool waiting;
} m_Music;

static void M_Text(
    const FONTS_TEXT *const text, const int16_t left, const int16_t top,
    const uint8_t color)
{
    Draw_Text(
        text->glyphs, text->count, left, top, color, m_Music.effect, 16,
        g_Session->options.fix_bold_text);
}

// Copies a rectangle of the picture, keyboard and empty list back onto the
// drawing page.
static void M_Restore(
    const int16_t left, const int16_t top, const int16_t width,
    const int16_t height)
{
    for (int32_t y = top; y < top + height; y++) {
        for (int32_t x = left; x < left + width; x++) {
            const uint32_t index = (uint32_t)(y * VIDEO_WIDTH + x);
            Video_WritePixel(index, 0, m_Music.background[index]);
        }
    }
}

static void M_RestoreBlue(void)
{
    for (size_t i = 0; i < sizeof(m_Music.blue); i++) {
        Video_WritePlaneByte(0, (uint16_t)i, m_Music.blue[i]);
    }
}

static void M_Track(const uint8_t track, const bool put)
{
    const int16_t row = (int16_t)((track - m_Music.top) * 16);
    if (row < 0 || row >= M_VISIBLE_TRACKS * 16) {
        return;
    }
    const int16_t top = M_LIST_TOP + row;
    if (put) {
        const int16_t right = M_LIST_LEFT + M_LIST_WIDTH;
        const int16_t bottom = top + 15;
        Draw_BoxFill(&m_Screen, M_LIST_LEFT, top, right, top, M_TRACK);
        Draw_BoxFill(&m_Screen, M_LIST_LEFT, bottom, right, bottom, M_TRACK);
        Draw_BoxFill(&m_Screen, M_LIST_LEFT, top, M_LIST_LEFT, bottom, M_TRACK);
        Draw_BoxFill(&m_Screen, right, top, right, bottom, M_TRACK);
    } else {
        M_Restore(0, top, 320, 16);
    }
    if (track > m_Music.count) {
        return;
    }
    const uint8_t color = track == m_Music.playing ? M_SELECTED : M_TRACK;
    const FONTS_TEXT *const choice =
        &m_Music.assets->choices[m_Process.game][track];
    M_Text(choice, M_LIST_LEFT, top, color);
}

static void M_Tracklist(const uint8_t selected)
{
    for (uint8_t track = 0; track < m_Music.count + 2; track++) {
        M_Track(track, track == selected);
    }
    M_Text(&m_Music.assets->up, M_LIST_LEFT, M_LIST_TOP - 16, M_TRACK);
    M_Text(
        &m_Music.assets->down, M_LIST_LEFT, M_LIST_TOP + M_VISIBLE_TRACKS * 16,
        M_TRACK);
    const FONTS_TEXT *const game = &m_Music.assets->games[m_Process.game];
    M_Text(game, M_LIST_LEFT, M_GAME_TOP, M_SELECTED);
}

static void M_RedrawTracklist(const uint8_t selected)
{
    M_Restore(0, M_GAME_TOP, M_COMMENT_LEFT, 16);
    M_Restore(0, M_LIST_TOP, M_COMMENT_LEFT, M_VISIBLE_TRACKS * 16);
    M_Tracklist(selected);
}

static void M_PutComment(void)
{
    const FONTS_TEXT *const lines =
        m_Music.assets->comments[m_Music.comment_game][m_Music.comment_track];
    M_Text(&lines[0], M_COMMENT_LEFT, M_TITLE_TOP, M_COMMENT);
    for (int16_t line = 1; line < MUSIC_ROOM_COMMENT_LINES; line++) {
        const int16_t top = M_COMMENT_TOP + (line - 1) * 16;
        M_Text(&lines[line], M_COMMENT_LEFT, top, M_COMMENT);
    }
}

static void M_UnputComment(void)
{
    const int16_t width = VIDEO_WIDTH - M_COMMENT_LEFT;
    M_Restore(M_COMMENT_LEFT, M_TITLE_TOP, width, 16);
    M_Restore(
        M_COMMENT_LEFT, M_COMMENT_TOP, width,
        (MUSIC_ROOM_COMMENT_LINES - 1) * 16);
}

static void M_InitPolygon(POLYGON *const polygon, const bool initial)
{
    polygon->center.x = Random_U15() % VIDEO_WIDTH;
    polygon->center.y = initial ? Random_U15() % (VIDEO_HEIGHT * 16) : -1600;
    int16_t speed = (initial ? 4 : 8) - (Random_U15() & (initial ? 7 : 15));
    polygon->velocity.x = speed == 0 ? 1 : speed;
    polygon->velocity.y = 32 + ((Random_U15() & 3) << 4);
    polygon->angle = (uint8_t)Random_U15();
    polygon->angular_speed = (uint8_t)(4 - (Random_U15() & 7));
    if (polygon->angular_speed == 0) {
        polygon->angular_speed = 4;
    }
}

static void M_Polygons(void)
{
    if (!m_Process.initialized) {
        for (size_t i = 0; i < M_POLYGONS; i++) {
            M_InitPolygon(&m_Process.polygons[i], true);
        }
        m_Process.initialized = true;
    }
    for (size_t i = 0; i < M_POLYGONS; i++) {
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

// Restores the blue plane and redraws the keyboard and the polygons, then
// waits a frame before M_Update shows the drawing page.
static void M_Flip(void)
{
    uint8_t notes[AUDIO_NOTE_PARTS];
    Audio_GetPartNotes(notes);
    M_RestoreBlue();
    Piano_Update(notes);
    M_Polygons();
    Wait_Delay(&m_Music.wait, 1);
    m_Music.waiting = true;
}

// Shows the page that M_Flip drew and draws on the other one.
static void M_ShowFlip(void)
{
    Video_ShowPage(m_Music.page);
    m_Music.page = 1 - m_Music.page;
    Video_AccessPage(m_Music.page);
}

static void M_Queue(const JOB_KIND kind, const uint8_t a, const uint8_t b)
{
    ASSERT(m_Music.job_count < M_JOBS);
    m_Music.jobs[m_Music.job_count++] = (JOB) { kind, a, b };
}

static void M_QueueTracklist(const uint8_t selected)
{
    M_Queue(JOB_TRACKLIST, selected, 0);
    M_Queue(JOB_FLIP, 0, 0);
    M_Queue(JOB_TRACKLIST, selected, 0);
}

static void M_QueueTrack(const uint8_t from, const uint8_t to)
{
    M_Queue(JOB_TRACK, from, to);
    M_Queue(JOB_FLIP, 0, 0);
    M_Queue(JOB_TRACK, from, to);
}

static void M_QueuePutTwice(void)
{
    M_Queue(JOB_COMMENT_PUT, 0, 0);
    M_Queue(JOB_FLIP, 0, 0);
    M_Queue(JOB_COMMENT_PUT, 0, 0);
}

// Swaps the comment: unputs the shown one on both pages, then fades the
// new one in over eight frames. The first comment of a visit appears at
// once.
static void M_QueueComment(const uint8_t track)
{
    const bool shown = m_Music.comment_shown;
    if (shown) {
        M_Queue(JOB_EFFECT, M_BOLD, 0);
        M_Queue(JOB_COMMENT_UNPUT, 0, 0);
        M_Queue(JOB_FLIP, 0, 0);
        M_Queue(JOB_COMMENT_UNPUT, 0, 0);
    }
    M_Queue(JOB_COMMENT_LOAD, m_Process.game, track);
    if (shown) {
        for (uint8_t effect = M_MASK; effect < M_MASK + 4; effect++) {
            M_Queue(JOB_EFFECT, effect, 0);
            M_QueuePutTwice();
            M_Queue(JOB_FLIP, 0, 0);
        }
        M_Queue(JOB_EFFECT, M_BOLD, 0);
    }
    m_Music.comment_shown = true;
    M_QueuePutTwice();
}

static void M_QueueSong(const uint8_t track)
{
    M_Queue(JOB_PLAY_SONG, m_Process.game, track);
}

static void M_RunJob(const JOB *const job)
{
    switch (job->kind) {
    case JOB_FLIP:
        M_Flip();
        break;
    case JOB_TRACKLIST:
        M_RedrawTracklist(job->a);
        break;
    case JOB_TRACK:
        M_Track(job->a, false);
        M_Track(job->b, true);
        break;
    case JOB_COMMENT_UNPUT:
        M_UnputComment();
        break;
    case JOB_COMMENT_LOAD:
        m_Music.comment_game = job->a;
        m_Music.comment_track = job->b;
        // Pressed keys in this rectangle show unpressed until their
        // part's note changes.
        M_RestoreBlue();
        M_Restore(M_COMMENT_LEFT, 64, VIDEO_WIDTH - M_COMMENT_LEFT, 256);
        break;
    case JOB_COMMENT_PUT:
        M_PutComment();
        break;
    case JOB_EFFECT:
        m_Music.effect = job->a;
        break;
    case JOB_FADE_SONG:
        Audio_FadeSong((int8_t)job->a);
        break;
    case JOB_PLAY_SONG:
        Audio_LoadMusicRoomSong(m_Songs[job->a][job->b]);
        Audio_StartSong();
        break;
    case JOB_TONE:
        Palette_SetTone(job->a);
        break;
    }
}

static void M_SwitchGame(void)
{
    m_Music.selected = 0;
    m_Music.playing = 0;
    m_Music.top = 0;
    m_Music.count = m_Music.assets->track_counts[m_Process.game];
    M_QueueTracklist(0);
    M_Queue(JOB_FADE_SONG, 32, 0);
    M_QueueComment(0);
    M_QueueSong(0);
}

// Returns the stage after up: the cursor scrolling at the list's top
// skips left and right.
static CONTROLS M_Up(void)
{
    const uint8_t from = m_Music.selected;
    if (m_Music.selected == 0) {
        m_Music.selected = m_Music.count;
        m_Music.top = m_Music.count - (M_VISIBLE_TRACKS - 1);
        M_QueueTracklist(m_Music.selected);
        return CONTROLS_DOWN;
    }
    m_Music.selected--;
    if (m_Music.selected < m_Music.top) {
        m_Music.top = m_Music.selected;
        M_QueueTracklist(m_Music.selected);
        return CONTROLS_PLAY;
    }
    M_QueueTrack(from, m_Music.selected);
    return CONTROLS_DOWN;
}

static CONTROLS M_Down(void)
{
    const uint8_t from = m_Music.selected;
    if (m_Music.selected == m_Music.count) {
        m_Music.selected = 0;
        m_Music.top = 0;
        M_QueueTracklist(0);
        return CONTROLS_SIDES;
    }
    m_Music.selected++;
    if (m_Music.selected >= m_Music.top + M_VISIBLE_TRACKS) {
        m_Music.top = m_Music.selected - (M_VISIBLE_TRACKS - 1);
        M_QueueTracklist(m_Music.selected);
        return CONTROLS_PLAY;
    }
    M_QueueTrack(from, m_Music.selected);
    return CONTROLS_SIDES;
}

static void M_Play(void)
{
    const uint8_t from = m_Music.playing;
    m_Music.playing = m_Music.selected;
    M_Queue(JOB_FADE_SONG, 32, 0);
    M_QueueTrack(from, m_Music.selected);
    M_QueueComment(m_Music.selected);
    M_QueueSong(m_Music.selected);
}

// Runs the controls pass from its current stage until it queues drawing
// or leaves it.
static void M_Stages(void)
{
    const uint16_t keys = m_Music.keys;
    while (m_Music.job_count == 0) {
        switch (m_Music.stage) {
        case CONTROLS_UP:
            m_Music.stage = CONTROLS_DOWN;
            if ((keys & GAME_KEY_UP) != 0) {
                m_Music.stage = M_Up();
            }
            break;
        case CONTROLS_DOWN:
            m_Music.stage = CONTROLS_SIDES;
            if ((keys & GAME_KEY_DOWN) != 0) {
                m_Music.stage = M_Down();
            }
            break;
        case CONTROLS_SIDES:
            m_Music.stage = CONTROLS_PLAY;
            if ((keys & GAME_KEY_LEFT) != 0) {
                m_Process.game = m_Process.game == 0 //
                    ? MUSIC_ROOM_GAMES - 1
                    : m_Process.game - 1;
                M_SwitchGame();
            } else if ((keys & GAME_KEY_RIGHT) != 0) {
                m_Process.game = (m_Process.game + 1) % MUSIC_ROOM_GAMES;
                M_SwitchGame();
            }
            break;
        case CONTROLS_PLAY:
            m_Music.stage = CONTROLS_CANCEL;
            if ((keys & (GAME_KEY_SHOT | GAME_KEY_OK)) == 0) {
                break;
            }
            if (m_Music.selected == m_Music.count) {
                m_Music.phase = MUSIC_RELEASE;
                return;
            }
            M_Play();
            break;
        case CONTROLS_CANCEL:
            m_Music.stage = CONTROLS_TAIL;
            if ((keys & GAME_KEY_CANCEL) != 0) {
                m_Music.phase = MUSIC_RELEASE;
                return;
            }
            break;
        case CONTROLS_TAIL:
            if (keys == 0) {
                m_Music.held_frames = 0;
                M_Flip();
                m_Music.phase = MUSIC_CONTROLS;
            } else {
                m_Music.phase = MUSIC_HELD;
            }
            return;
        }
    }
    m_Music.job_next = 0;
    m_Music.after_jobs = MUSIC_STAGES;
    m_Music.phase = MUSIC_JOBS;
}

static void M_Jobs(void)
{
    while (!m_Music.waiting && m_Music.job_next < m_Music.job_count) {
        M_RunJob(&m_Music.jobs[m_Music.job_next++]);
    }
    if (m_Music.job_next == m_Music.job_count) {
        m_Music.job_count = m_Music.job_next = 0;
        m_Music.phase = m_Music.after_jobs;
    }
}

static void M_Update(const INPUT_SAMPLE *const sample)
{
    while (true) {
        if (m_Music.waiting) {
            if (!Wait_Ready(&m_Music.wait)) {
                return;
            }
            m_Music.waiting = false;
            M_ShowFlip();
        }
        switch (m_Music.phase) {
        case MUSIC_JOBS:
            M_Jobs();
            break;
        case MUSIC_HELD:
            Input_KeepSample(sample);
            if (g_Input->actions == 0) {
                m_Music.phase = MUSIC_CONTROLS;
                break;
            }
            if (m_Music.held_frames >= 24
                && (g_Input->actions == GAME_KEY_UP
                    || g_Input->actions == GAME_KEY_DOWN)) {
                m_Music.held_frames = 20;
                m_Music.phase = MUSIC_CONTROLS;
                break;
            }
            m_Music.held_frames++;
            M_Flip();
            break;
        case MUSIC_CONTROLS:
            Input_KeepSample(sample);
            m_Music.keys = g_Input->actions;
            m_Music.stage = CONTROLS_UP;
            m_Music.phase = MUSIC_STAGES;
            break;
        case MUSIC_STAGES:
            M_Stages();
            break;
        case MUSIC_RELEASE:
            Input_KeepSample(sample);
            if (g_Input->actions != 0) {
                M_Flip();
                break;
            }
            Audio_FadeSong(16);
            Video_ShowPage(0);
            Video_AccessPage(0);
            Fade_Begin(&m_Music.fade, PALETTE_FADE_TO_BLACK, 1);
            m_Music.phase = MUSIC_EXIT_FADE;
            break;
        case MUSIC_EXIT_FADE:
            if (!Fade_Update(&m_Music.fade)) {
                return;
            }
            Audio_LoadSong(MUSIC_OP);
            Audio_StartSong();
            m_Music.phase = MUSIC_COMPLETE;
            break;
        case MUSIC_COMPLETE:
            return;
        }
    }
}

void MusicRoom_BeginProcess(void)
{
    ASSERT(m_Music.assets == nullptr && !m_Process.active);
    memset(&m_Process, 0, sizeof(m_Process));
    m_Process.game = MUSIC_ROOM_GAMES - 1;
    m_Process.active = true;
    Piano_Reset();
}

void MusicRoom_EndProcess(void)
{
    ASSERT(m_Music.assets == nullptr);
    memset(&m_Process, 0, sizeof(m_Process));
}

// Borrows assets until End. Keeps the chosen game, the polygon motion and
// the keyboard's notes across visits. Requires an active music-room
// process and initialized sound, video, text RAM and palette.
static void M_Begin(const MUSIC_ROOM_ASSETS *const assets)
{
    ASSERT(m_Music.assets == nullptr && m_Process.active);
    memset(&m_Music, 0, sizeof(m_Music));
    m_Music.assets = assets;
    m_Music.count = assets->track_counts[m_Process.game];
    m_Music.effect = M_BOLD;
    m_Music.page = 1;
    Text_Clear(TEXT_WHITE);
    Palette_SetTone(0);
    Video_ShowPage(0);
    Video_AccessPage(0);
    Video_Clear();
    Video_AccessPage(1);
    Palette_Import(assets->background.palette);
    Palette_Show();
    Draw_Picture(&assets->background, 0, 0);
    Piano_DrawAll();
    for (size_t i = 0; i < sizeof(m_Music.blue); i++) {
        m_Music.blue[i] = Video_ReadPlaneByte(1, 0, (uint16_t)i);
    }
    memcpy(m_Music.background, g_Video->pages[1], sizeof(m_Music.background));
    M_Tracklist(0);
    Video_CopyPage(0);
    Video_AccessPage(1);
    Video_ShowPage(0);
    M_QueueComment(0);
    M_Queue(JOB_TONE, 100, 0);
    m_Music.after_jobs = MUSIC_HELD;
    m_Music.phase = MUSIC_JOBS;
}

// Drains ready work through the next original wait; returns whether the
// room completed. Leaves the final blackout for the parent to restore OP1
// and the main menu.
static bool M_Step(const INPUT_SAMPLE *const sample)
{
    ASSERT(m_Music.assets != nullptr);
    M_Update(sample);
    return m_Music.phase == MUSIC_COMPLETE;
}

static void M_End(void)
{
    memset(&m_Music, 0, sizeof(m_Music));
}

static void M_SceneUpdate(void)
{
    if (M_Step(g_InputSample)) {
        Scene_Notify(SCENE_EVENT_DONE);
    }
}

static RESULT M_SceneBegin(const SCENE from)
{
    M_Begin(&g_Assets->music);
    M_SceneUpdate();
    return OK;
}

static void M_SceneEnd(const SCENE next)
{
    M_End();
}

const SCENE_STRATEGY g_SceneMusicRoom = {
    .begin = M_SceneBegin,
    .update = M_SceneUpdate,
    .end = M_SceneEnd,
};
