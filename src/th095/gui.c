#include "th095/gui.h"

#include "th095/anm.h"
#include "th095/ascii.h"
#include "th095/photo/print.h"
#include "th095/player.h"
#include "th095/progress.h"
#include "th095/render.h"
#include "th095/session.h"
#include "th095/strings.h"

#include "core/base/color.h"
#include "stg/chain.h"

#include <string.h>

#define M_CALC_PRIORITY 17
#define M_TIMER_DRAW_PRIORITY 20
#define M_TEXT_DRAW_PRIORITY 2

// front.anm's scripts: the four sides of the frame, the timer's sprites
// from the hundreds on, and the music titles.
#define M_SCRIPT_FRAME 0
#define M_FRAME_COUNT 4
#define M_SCRIPT_TIMER 4
#define M_SCRIPT_MUSIC_TITLE 13
// The interrupt of the frame's sides in a run that a retry started.
#define M_FRAME_RESTART 2
#define M_SPRITE_TIMER_DIGIT_0 4

// Names the sprites of the timer: the seconds in three digits, the point,
// then the tenths and the hundredths.
typedef enum {
    M_TIMER_HUNDREDS,
    M_TIMER_TENS,
    M_TIMER_ONES,
    M_TIMER_POINT,
    M_TIMER_TENTHS,
    M_TIMER_HUNDREDTHS,
    M_TIMER_COUNT,
} M_TIMER_SPRITE;

// The timer's interrupts as 10 and 5 seconds are left.
#define M_TIMER_WARNING 7
#define M_TIMER_URGENT 8
#define M_WARNING_SECONDS 10
#define M_URGENT_SECONDS 5
#define M_FRAMES_PER_SECOND 60
#define M_TIMER_MAX_SECONDS 999

// The timer and the text rows fade while Aya is near the top: to this
// alpha above the first y, from opaque at the second.
#define M_FADED_Y 64.0f
#define M_OPAQUE_Y 128.0f
#define M_FADED_ALPHA 0x40u
#define M_OPAQUE_ALPHA 0xffu
#define M_FADE_SHIFT 6

#define M_TEXT_LEFT_X 128.0f
#define M_TEXT_PHOTOS_X 409.0f
#define M_TEXT_SCENE_X 472.0f
#define M_TEXT_FIRST_ROW_Y 19.0f
#define M_TEXT_SECOND_ROW_Y 32.0f
#define M_TEXT_COLOR 0xffffffu
#define M_PHOTOS_COLOR 0xdfefffu

// The music titles of front.anm, from M_SCRIPT_MUSIC_TITLE.
typedef enum {
    M_TITLE_WIND_TOUR,
    M_TITLE_BLACK_EYES,
    M_TITLE_SLEEPLESS_EASTERN_NIGHT,
    M_TITLE_RETROSPECTIVE_KYOTO,
    M_TITLE_WIND_GOD_GIRL,
} M_TITLE;

// The music title of each level's scenes; the last scene of level 10
// plays M_TITLE_WIND_GOD_GIRL instead.
static const int8_t m_LevelTitles[SCORE_LEVEL_COUNT] = {
    M_TITLE_WIND_TOUR,
    M_TITLE_WIND_TOUR,
    M_TITLE_BLACK_EYES,
    M_TITLE_BLACK_EYES,
    M_TITLE_BLACK_EYES,
    M_TITLE_SLEEPLESS_EASTERN_NIGHT,
    M_TITLE_SLEEPLESS_EASTERN_NIGHT,
    M_TITLE_RETROSPECTIVE_KYOTO,
    M_TITLE_RETROSPECTIVE_KYOTO,
    M_TITLE_RETROSPECTIVE_KYOTO,
    M_TITLE_SLEEPLESS_EASTERN_NIGHT,
    M_TITLE_SLEEPLESS_EASTERN_NIGHT,
};
#define M_LAST_LEVEL 9
#define M_LAST_LEVEL_FINAL_SCENE 7

static ANM_VM m_Timer[M_TIMER_COUNT];

static CHAIN_ELEM m_CalcElem;
static CHAIN_ELEM m_TimerDrawElem;
static CHAIN_ELEM m_TextDrawElem;

RESULT Gui_Load(void)
{
    return Anm_LoadCached(PHOTO_PRINT_FRONT_SLOT, "front.anm");
}

static int32_t M_MusicTitle(const int32_t level, const int32_t scene)
{
    if (level == M_LAST_LEVEL && scene == M_LAST_LEVEL_FINAL_SCENE) {
        return M_TITLE_WIND_GOD_GIRL;
    }
    return m_LevelTitles[level];
}

// Returns the alpha of the timer and the text rows for Aya's height.
static uint32_t M_FadeAlpha(void)
{
    const float y = g_Player->pos.y;
    if (y < M_FADED_Y) {
        return M_FADED_ALPHA;
    }
    if (y < M_OPAQUE_Y) {
        const uint32_t band = (uint32_t)(y - M_FADED_Y);
        return (band * (M_OPAQUE_ALPHA - M_FADED_ALPHA) >> M_FADE_SHIFT)
            + M_FADED_ALPHA;
    }
    return M_OPAQUE_ALPHA;
}

static void M_SetTimerSprite(const M_TIMER_SPRITE timer, const int32_t digit)
{
    Anm_SetSprite(&m_Timer[timer], digit + M_SPRITE_TIMER_DIGIT_0);
}

static void M_InterruptTimer(const int16_t interrupt)
{
    for (int32_t i = 0; i < M_TIMER_COUNT; i++) {
        m_Timer[i].pending_interrupt = interrupt;
    }
}

// Shows the time left in seconds with two decimals, up to 999.99, and
// sends the timer its interrupt as 10 and then 5 seconds are left.
static void M_StepTimer(void)
{
    const FRAME_TIMER *const left = &g_Session->time_left;
    int32_t seconds = left->current / M_FRAMES_PER_SECOND;
    if (seconds > M_TIMER_MAX_SECONDS) {
        seconds = M_TIMER_MAX_SECONDS;
    }
    M_SetTimerSprite(M_TIMER_HUNDREDS, seconds / 100 % 10);
    M_SetTimerSprite(M_TIMER_TENS, seconds / 10 % 10);
    M_SetTimerSprite(M_TIMER_ONES, seconds % 10);
    // The hundredths come from the fraction of the count, its product
    // kept unrounded.
    const double whole = (double)seconds * M_FRAMES_PER_SECOND;
    const double rest = (double)left->elapsed - whole;
    const int32_t hundredths = (int32_t)(rest * 100.0 / M_FRAMES_PER_SECOND);
    M_SetTimerSprite(M_TIMER_TENTHS, hundredths / 10 % 10);
    M_SetTimerSprite(M_TIMER_HUNDREDTHS, hundredths % 10);
    for (int32_t i = 0; i < M_TIMER_COUNT; i++) {
        Anm_Step(&m_Timer[i]);
    }

    const uint32_t alpha = M_FadeAlpha();
    if (m_Timer[M_TIMER_HUNDREDS].interp_end[ANM_INTERP_ALPHA].current == 0) {
        for (int32_t i = 0; i < M_TIMER_COUNT; i++) {
            ANM_VM *const vm = &m_Timer[i];
            vm->color = (vm->color & 0x00ffffffu) | alpha << 24;
        }
    }

    if (left->current <= 0) {
        return;
    }
    const int32_t now = left->current / M_FRAMES_PER_SECOND;
    const int32_t next = (left->current + 1) / M_FRAMES_PER_SECOND;
    if (now < M_WARNING_SECONDS && next >= M_WARNING_SECONDS) {
        M_InterruptTimer(M_TIMER_WARNING);
    } else if (now < M_URGENT_SECONDS && next >= M_URGENT_SECONDS) {
        M_InterruptTimer(M_TIMER_URGENT);
    }
}

static CHAIN_STATUS M_Update(void *const arg)
{
    if (g_Session->time_limit != 0) {
        M_StepTimer();
    }
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_DrawTimer(void *const arg)
{
    if (PhotoPrint_IsCaptureFrame()) {
        return CHAIN_CONTINUE;
    }
    for (int32_t i = 0; i < M_TIMER_COUNT; i++) {
        Anm_DrawSprite(&m_Timer[i], Render_GetDraw());
    }
    return CHAIN_CONTINUE;
}

// Queues the text rows: the high score, which the score raises, the
// score, the scoring photos of the limit and the level and scene.
static CHAIN_STATUS M_DrawText(void *const arg)
{
    if (PhotoPrint_IsCaptureFrame()) {
        return CHAIN_CONTINUE;
    }
    const uint32_t alpha = M_FadeAlpha() << 24;
    const SCORE_RECORD *const record =
        Progress_GetRecord(g_Session->level, g_Session->scene);
    const int32_t score = g_Session->score;
    const int32_t high =
        record->high_score > score ? record->high_score : score;
    Ascii_SetColor(alpha | M_TEXT_COLOR);
    const VEC3 high_pos = { M_TEXT_LEFT_X, M_TEXT_FIRST_ROW_Y, 0.0f };
    Ascii_AddLateFormat(high_pos, g_Strings[STRING_HUD_HIGH_SCORE], high);
    const VEC3 score_pos = { M_TEXT_LEFT_X, M_TEXT_SECOND_ROW_Y, 0.0f };
    Ascii_AddLateFormat(score_pos, g_Strings[STRING_HUD_SCORE], score);

    Ascii_SetColor(alpha | M_PHOTOS_COLOR);
    const VEC3 photos_pos = { M_TEXT_PHOTOS_X, M_TEXT_FIRST_ROW_Y, 0.0f };
    const int32_t photos = g_PlayerCamera->photos;
    const int32_t limit = g_PlayerCamera->photo_limit;
    const char *const photos_format = g_Strings[STRING_HUD_PHOTOS];
    Ascii_AddLateFormat(photos_pos, photos_format, photos, limit);
    const VEC3 scene_pos = { M_TEXT_SCENE_X, M_TEXT_SECOND_ROW_Y, 0.0f };
    const int32_t scene = g_Session->scene + 1;
    if (g_Session->level != SCORE_LEVEL_EXTRA) {
        const int32_t level = g_Session->level + 1;
        const char *const format = g_Strings[STRING_HUD_SCENE];
        Ascii_AddLateFormat(scene_pos, format, level, scene);
    } else {
        const char *const format = g_Strings[STRING_HUD_SCENE_EXTRA];
        Ascii_AddLateFormat(scene_pos, format, scene);
    }
    Ascii_SetColor(COLOR_WHITE);
    return CHAIN_CONTINUE;
}

RESULT Gui_Register(void)
{
    memset(m_Timer, 0, sizeof(m_Timer));
    for (int32_t i = 0; i < M_FRAME_COUNT; i++) {
        const ANM_ID frame =
            Anm_Spawn(PHOTO_PRINT_FRONT_SLOT, M_SCRIPT_FRAME + i);
        if (g_Session->restarted) {
            Anm_Interrupt(frame, M_FRAME_RESTART);
        }
    }
    if (!g_Session->restarted) {
        const int32_t title = M_MusicTitle(g_Session->level, g_Session->scene);
        Anm_Spawn(PHOTO_PRINT_FRONT_SLOT, M_SCRIPT_MUSIC_TITLE + title);
    }
    for (int32_t i = 0; i < M_TIMER_COUNT; i++) {
        Anm_StartScript(
            &m_Timer[i], PHOTO_PRINT_FRONT_SLOT, M_SCRIPT_TIMER + i);
    }
    Chain_InitElem(&m_CalcElem, M_Update, nullptr);
    MUST(Chain_AddCalc(&m_CalcElem, M_CALC_PRIORITY));
    Chain_InitElem(&m_TimerDrawElem, M_DrawTimer, nullptr);
    MUST(Chain_AddDraw(&m_TimerDrawElem, M_TIMER_DRAW_PRIORITY));
    Chain_InitElem(&m_TextDrawElem, M_DrawText, nullptr);
    return Chain_AddDraw(&m_TextDrawElem, M_TEXT_DRAW_PRIORITY);
}

void Gui_Remove(void)
{
    Chain_Remove(&m_CalcElem);
    Chain_Remove(&m_TimerDrawElem);
    Chain_Remove(&m_TextDrawElem);
    Anm_RemoveFile(PHOTO_PRINT_FRONT_SLOT);
    memset(m_Timer, 0, sizeof(m_Timer));
}
