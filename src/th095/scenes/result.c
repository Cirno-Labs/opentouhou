#include "th095/scenes/result.h"

#include "th095/anm.h"
#include "th095/ascii.h"
#include "th095/buttons.h"
#include "th095/game_time.h"
#include "th095/photo/print.h"
#include "th095/player.h"
#include "th095/progress.h"
#include "th095/render.h"
#include "th095/replay.h"
#include "th095/replay_save.h"
#include "th095/result_menu.h"
#include "th095/saves.h"
#include "th095/session.h"
#include "th095/sound.h"

#include "core/base/color.h"
#include "core/host.h"

#include <string.h>

// Runs the screen at calc priority 5 and draws it at draw priority 27. It
// shows the best print, which left and right turn from, and offers retry,
// next scene, return and save replay, with the cursor on return; next
// scene is skipped after the last scene of a level. S saves the print
// shown as the scene's best shot. A choice acts 8 frames after it is made,
// and the record file is saved: retry starts the scene again as a
// restarted run, next scene starts the level's next one, return goes back
// to the title and save replay opens the save replay screens, which give
// the menu back on cancel. Over a replay it offers replay and end, with
// the cursor on end, keeps no record and turns no print: replay plays the
// replay again and end returns to the title's replay browser.

#define M_CALC_PRIORITY 5
#define M_DRAW_PRIORITY 27

typedef enum {
    M_RETRY,
    M_NEXT_SCENE,
    M_RETURN,
    M_SAVE_REPLAY,
    M_CHOICE_COUNT,
} M_CHOICE;

typedef enum {
    M_PLAYBACK_REPLAY,
    M_PLAYBACK_END,
    M_PLAYBACK_COUNT,
} M_PLAYBACK_CHOICE;

typedef enum {
    M_OPENING,
    M_MENU,
    M_EXIT,
    M_SAVE, // the save replay screens show
    M_PLAYBACK_MENU, // the menu over a replay
    M_PLAYBACK_EXIT,
    M_CLOSED, // the choice has acted
} M_STATE;

// photo.anm's scripts: two per print slot, the second of which shows the
// print here, sized from its sprite's UVs on the 256-pixel texture.
#define M_PRINT_SCRIPTS 2
#define M_PRINT_SCRIPT 1
#define M_PRINT_TEXTURE_SIZE 256.0f
// The interrupts of the print shown: it leaves, leaves to the left or to
// the right, or comes in from the left or from the right.
#define M_PHOTO_DISMISS 1
#define M_PHOTO_EXIT_LEFT 7
#define M_PHOTO_ENTER_FROM_LEFT 9

// The text: the run's score, the scene's high score, the total of every
// scene's and the slow rate, then the best shot's score. It fades in over
// its first 30 frames.
#define M_STATS_X 230.0f
#define M_SCORE_Y 40.0f
#define M_HIGH_SCORE_Y 54.0f
#define M_TOTAL_SCORE_Y 68.0f
#define M_SLOW_RATE_Y 82.0f
#define M_SHOT_Y 290.0f
#define M_STATS_FADE_FRAMES 30
#define M_SLOW_RATE_COLOR COLOR_ARGB(0xff, 0xd0, 0xd0, 0xe0)
// The game keeps its frame rate, so no run is slowed.
#define M_SLOW_RATE 0.0f
// The notice that S saved the best shot shows for 120 draws.
#define M_NOTICE_X 212.0f
#define M_NOTICE_Y 224.0f
#define M_NOTICE_FRAMES 120
#define M_NOTICE_COLOR COLOR_ARGB(0xff, 0xff, 0xff, 0x00)

typedef struct {
    M_STATE state;
    ANM_VM photo_vm; // the print shown, the best one first
    bool photo_started;
    ANM_VM leaving_vm; // the print that left as left or right was pressed
    bool leaving_started;
    int32_t photo; // the slot of the print shown
    int32_t notice_frames; // the draws left of the saved notice
    uint32_t date; // as the menu opened, which a saved replay keeps
} M_RESULT;

static M_RESULT m_Result;

// Starts the photo VM on the print of slot.
static void M_StartPhoto(const int32_t slot)
{
    ANM_VM *const vm = &m_Result.photo_vm;
    const int32_t script = slot * M_PRINT_SCRIPTS + M_PRINT_SCRIPT;
    Anm_StartScript(vm, PHOTO_PRINT_ANM_SLOT, script);
    if (vm->sprite_data != nullptr) {
        vm->sprite_width = vm->sprite_data->u1 * M_PRINT_TEXTURE_SIZE;
        vm->sprite_height = vm->sprite_data->v1 * M_PRINT_TEXTURE_SIZE;
    }
    m_Result.photo_started = true;
}

// Shows the best print.
static void M_ShowBestShot(void)
{
    m_Result.photo = PhotoPrint_FindBestShot();
    if (m_Result.photo != PHOTO_PRINT_NO_SLOT) {
        M_StartPhoto(m_Result.photo);
        PhotoPrint_Pulse(m_Result.photo, true);
    }
}

// Starts the menu's choices and shows the best print.
static void M_StartMenu(void)
{
    m_Result.state = M_MENU;
    ResultMenu_StartChoice(M_RETURN);
    ResultMenu_StartChoice(M_SAVE_REPLAY);
    ResultMenu_StartChoice(M_RETRY);
    ResultMenu_StartChoice(M_NEXT_SCENE);
    const int32_t level = g_Session->level;
    if (g_Session->scene >= Saves_CountScenes(level) - 1) {
        ResultMenu_DisableChoice(M_NEXT_SCENE);
    }
    M_ShowBestShot();
}

static void M_OpenPlayback(void)
{
    ResultMenu_Open(
        RESULT_MENU_CLEARED_PLAYBACK, M_PLAYBACK_END, M_PLAYBACK_COUNT);
    m_Result.state = M_PLAYBACK_MENU;
    ResultMenu_StartChoice(M_PLAYBACK_REPLAY);
    ResultMenu_StartChoice(M_PLAYBACK_END);
    M_ShowBestShot();
}

// Opens the menu and keeps the run in the scene's record.
static void M_Open(void)
{
    ResultMenu_Open(RESULT_MENU_CLEARED, M_RETURN, M_CHOICE_COUNT);
    Progress_RecordClear(
        g_Session->level, g_Session->scene, g_Session->score, M_SLOW_RATE);
    M_StartMenu();
    m_Result.date = (uint32_t)Host_GetDate();
}

// Shows the print of slot in place of the print shown, which leaves in
// direction, -1 to the left or 1 to the right; the album's pulse moves to
// it.
static void M_TurnPhoto(const int32_t slot, const int32_t direction)
{
    const int32_t previous = m_Result.photo;
    m_Result.leaving_vm = m_Result.photo_vm;
    m_Result.leaving_vm.pending_interrupt =
        (int16_t)(M_PHOTO_EXIT_LEFT + (direction <= 0));
    m_Result.leaving_started = true;
    M_StartPhoto(slot);
    m_Result.photo_vm.pending_interrupt =
        (int16_t)(M_PHOTO_ENTER_FROM_LEFT + (direction > 0));
    m_Result.photo = slot;
    PhotoPrint_Pulse(previous, false);
    PhotoPrint_Pulse(slot, true);
    Sound_PlayEffect(SOUND_EFFECT_SELECT);
}

// Turns through the scene's prints with left and right, wrapping, when
// the best one is in the album, and saves the print shown as the scene's
// best shot with S.
static void M_UpdatePhotos(void)
{
    const int32_t limit = g_PlayerCamera->photo_limit;
    if (m_Result.photo < limit) {
        int32_t slot = m_Result.photo;
        int32_t direction = 0;
        if (Buttons_IsRepeated(BUTTONS_MASK_left)) {
            slot = slot > 0 ? slot - 1 : limit - 1;
            direction = -1;
        }
        if (Buttons_IsRepeated(BUTTONS_MASK_right)) {
            slot = slot < limit - 1 ? slot + 1 : 0;
            direction = 1;
        }
        if (slot != m_Result.photo) {
            M_TurnPhoto(slot, direction);
        }
    }
    if (Buttons_IsPressed(BUTTONS_MASK_pick)) {
        PhotoPrint_SaveBestShot(m_Result.photo);
        Progress_Save();
        Sound_PlayEffect(SOUND_EFFECT_SHUTTER);
        m_Result.notice_frames = M_NOTICE_FRAMES;
    }
}

static void M_UpdateMenu(void)
{
    if (ResultMenu_UpdateCursor()) {
        return;
    }
    M_UpdatePhotos();
    if (!Buttons_IsPressed(BUTTONS_MASK_ok)) {
        return;
    }
    m_Result.state = M_EXIT;
    ResultMenu_Choose(ResultMenu_GetChoice());
    ResultMenu_FadeOut();
    m_Result.photo_vm.pending_interrupt = M_PHOTO_DISMISS;
    Sound_PlayEffect(SOUND_EFFECT_OK);
}

static void M_Exit(void)
{
    if (ResultMenu_GetFrames() < RESULT_MENU_EXIT_FRAMES) {
        return;
    }
    Progress_Save();
    GameTime_Resume();
    m_Result.state = M_CLOSED;
    switch (ResultMenu_GetChoice()) {
    case M_SAVE_REPLAY:
        ReplaySave_Open(m_Result.date);
        m_Result.state = M_SAVE;
        break;
    case M_RETRY:
        Session_SetRestarted(true);
        Scene_Notify(SCENE_EVENT_RETRY_SCENE);
        break;
    case M_NEXT_SCENE: {
        const int32_t level = g_Session->level;
        const int32_t scene = g_Session->scene + 1;
        Progress_SetLastScene(level, scene);
        Session_SetScene(level, scene);
        Scene_Notify(SCENE_EVENT_NEXT_SCENE);
        break;
    }
    default:
        Scene_Notify(SCENE_EVENT_QUIT_SCENE);
        break;
    }
}

static void M_UpdateSave(void)
{
    if (ReplaySave_Update()) {
        return;
    }
    ResultMenu_Reopen(RESULT_MENU_CLEARED, M_SAVE_REPLAY, M_CHOICE_COUNT);
    M_StartMenu();
}

static void M_UpdatePlayback(void)
{
    if (ResultMenu_UpdateCursor()) {
        return;
    }
    if (Buttons_IsPressed(BUTTONS_MASK_ok)) {
        m_Result.state = M_PLAYBACK_EXIT;
        ResultMenu_Choose(ResultMenu_GetChoice());
        Sound_PlayEffect(SOUND_EFFECT_OK);
    }
}

static void M_ExitPlayback(void)
{
    if (ResultMenu_GetFrames() < RESULT_MENU_EXIT_FRAMES) {
        return;
    }
    GameTime_Resume();
    m_Result.state = M_CLOSED;
    if (ResultMenu_GetChoice() == M_PLAYBACK_REPLAY) {
        Session_SetRestarted(true);
        Scene_Notify(SCENE_EVENT_RETRY_SCENE);
    } else {
        Scene_Notify(SCENE_EVENT_QUIT_REPLAY);
    }
}

static RESULT M_Begin(const SCENE from)
{
    memset(&m_Result, 0, sizeof(m_Result));
    return OK;
}

static CHAIN_STATUS M_Update(void)
{
    ResultMenu_MakeCopy();
    switch (m_Result.state) {
    case M_OPENING:
        if (Replay_IsPlaying()) {
            M_OpenPlayback();
        } else {
            M_Open();
        }
        break;
    case M_MENU:
        M_UpdateMenu();
        break;
    case M_EXIT:
        M_Exit();
        break;
    case M_SAVE:
        M_UpdateSave();
        break;
    case M_PLAYBACK_MENU:
        M_UpdatePlayback();
        break;
    case M_PLAYBACK_EXIT:
        M_ExitPlayback();
        break;
    case M_CLOSED:
        break;
    }
    ResultMenu_Step();
    if (m_Result.photo_started) {
        Anm_Step(&m_Result.photo_vm);
    }
    if (m_Result.leaving_started) {
        Anm_Step(&m_Result.leaving_vm);
    }
    return CHAIN_CONTINUE;
}

// Sets the ascii text's colour, faded in over the menu's first frames.
static void M_SetStatsColor(const uint32_t color)
{
    const int32_t frames = ResultMenu_GetFrames();
    if (frames < M_STATS_FADE_FRAMES) {
        const uint32_t alpha = (uint32_t)(frames * 255 / 32);
        Ascii_SetColor(alpha << 24 | (color & 0xffffffu));
    } else {
        Ascii_SetColor(color);
    }
}

static void M_DrawStats(void)
{
    const int32_t level = g_Session->level;
    const SCORE_RECORD *const record =
        Progress_GetRecord(level, g_Session->scene);
    M_SetStatsColor(COLOR_WHITE);
    const int32_t shot = PhotoPrint_GetScore(m_Result.photo);
    const VEC3 shot_pos = { M_STATS_X, M_SHOT_Y, 0.0f };
    if (m_Result.photo == PhotoPrint_FindBestShot()) {
        Ascii_AddFormat(shot_pos, "  Best Shot   %.6d", shot);
    } else {
        Ascii_AddFormat(shot_pos, "       Shot   %.6d", shot);
    }
    Ascii_AddFormat(
        (VEC3) { M_STATS_X, M_SCORE_Y, 0.0f }, "      Score  %.7d",
        g_Session->score);
    Ascii_AddFormat(
        (VEC3) { M_STATS_X, M_HIGH_SCORE_Y, 0.0f }, " High Score  %.7d",
        record->high_score);
    Ascii_AddFormat(
        (VEC3) { M_STATS_X, M_TOTAL_SCORE_Y, 0.0f }, "Total Score %.8d",
        Progress_GetTotalScore());
    M_SetStatsColor(M_SLOW_RATE_COLOR);
    Ascii_AddFormat(
        (VEC3) { M_STATS_X, M_SLOW_RATE_Y, 0.0f }, "  Slow Rate      %2.0f%%",
        (double)record->high_score_slowdown);
    Ascii_SetColor(COLOR_WHITE);
    if (m_Result.notice_frames > 0) {
        Ascii_SetColor(M_NOTICE_COLOR);
        Ascii_AddFormat(
            (VEC3) { M_NOTICE_X, M_NOTICE_Y, 0.0f },
            "BestShot was overwrited!");
        Ascii_SetColor(COLOR_WHITE);
        m_Result.notice_frames--;
    }
}

static void M_Draw(void)
{
    ResultMenu_Draw();
    if (m_Result.photo_started) {
        Anm_DrawSprite(&m_Result.photo_vm, Render_GetDraw());
    }
    if (m_Result.leaving_started) {
        Anm_DrawSprite(&m_Result.leaving_vm, Render_GetDraw());
    }
    if (m_Result.state == M_MENU) {
        M_DrawStats();
    } else if (m_Result.state == M_SAVE) {
        ReplaySave_Draw();
    }
}

static void M_End(const SCENE next)
{
    memset(&m_Result, 0, sizeof(m_Result));
}

const SCENE_STRATEGY g_SceneResult = {
    .begin = M_Begin,
    .update = M_Update,
    .draw = M_Draw,
    .end = M_End,
    .calc_priority = M_CALC_PRIORITY,
    .draw_priority = M_DRAW_PRIORITY,
};
