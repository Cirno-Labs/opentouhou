#include "th095/scenes/pause.h"

#include "th095/anm.h"
#include "th095/buttons.h"
#include "th095/engine_config.h"
#include "th095/game_time.h"
#include "th095/progress.h"
#include "th095/render.h"
#include "th095/replay.h"
#include "th095/replay_save.h"
#include "th095/result_menu.h"
#include "th095/session.h"
#include "th095/sound.h"

#include "core/base/cp932.h"
#include "core/base/memory.h"
#include "core/base/string.h"
#include "core/host.h"
#include "core/vfs.h"

#include <stdlib.h>
#include <string.h>

// Runs the menu that its event names at calc priority 5 and draws it at
// draw priority 27. The pause menu offers resume, retry and quit, and the
// menu button resumes too; the failed menu offers retry, quit and save
// replay, and shows the next of the labels from sprt/help.txt. A choice
// acts 8 frames after it is made, and the record file is saved: resume
// gives the game back its speed, retry starts the scene again as a
// restarted run, quit returns to the title and save replay opens the save
// replay screens, which give the failed menu back on cancel. Over a
// replay, the pause menu offers resume, replay and end, and the failed
// menu replay and end, with the cursor on end and no label: replay plays
// the replay again and end returns to the title's replay browser.

#define M_CALC_PRIORITY 5
#define M_DRAW_PRIORITY 27

typedef enum {
    M_PAUSE_RESUME,
    M_PAUSE_RETRY,
    M_PAUSE_QUIT,
    M_PAUSE_COUNT,
} M_PAUSE_CHOICE;

typedef enum {
    M_FAILED_RETRY,
    M_FAILED_QUIT,
    M_FAILED_SAVE_REPLAY,
    M_FAILED_COUNT,
} M_FAILED_CHOICE;

typedef enum {
    M_PLAYBACK_REPLAY,
    M_PLAYBACK_END,
    M_PLAYBACK_COUNT,
} M_PLAYBACK_CHOICE;

typedef enum {
    M_OPENING,
    M_PAUSE_MENU,
    M_PAUSE_EXIT,
    M_FAILED_MENU,
    M_FAILED_EXIT,
    M_FAILED_SAVE, // the save replay screens show
    M_PLAYBACK_MENU, // the failed menu over a replay
    M_PLAYBACK_EXIT,
    M_CLOSED, // the choice has acted
} M_STATE;

// The two lines of a label from sprt/help.txt that the failed menu shows,
// in text.anm's scripts 9 and 10, light blue (0xBBGGRR) over a dark blue
// shadow. Every scene shows the labels of the first group, in turn.
#define M_TEXT_SLOT 0
#define M_LABEL_SCRIPT 9
#define M_LABEL_LINES 2
#define M_LABEL_LINE_BYTES 0x2c
#define M_LABEL_GROUPS 11
#define M_LABEL_COUNT 10
#define M_LABEL_GROUP 0
#define M_LABEL_GLYPH_SIZE 18
#define M_LABEL_COLOR 0xffe0c0u
#define M_LABEL_SHADOW 0x300000u
#define M_HELP_LINE_BYTES 64

typedef struct {
    M_STATE state;
    bool failed; // the failed menu shows, not the pause menu
    ANM_VM label_vms[M_LABEL_LINES];
    bool labels_started;
    uint32_t date; // as the failed menu opened, which a saved replay keeps
} M_PAUSE;

// The lines of each group's labels, and how many labels it has, read as
// the failed menu begins.
typedef struct {
    char lines[M_LABEL_GROUPS][M_LABEL_COUNT * M_LABEL_LINES]
              [M_LABEL_LINE_BYTES];
    int32_t counts[M_LABEL_GROUPS];
} M_LABELS;

static M_PAUSE m_Pause;
static M_LABELS m_Labels;

// Reads a line of at most M_HELP_LINE_BYTES - 1 bytes from text, a
// two-byte character whole, and skips the line ends after it. Returns
// where the next line starts.
static const char *M_ReadHelpLine(
    char line[M_HELP_LINE_BYTES], const char *text, const char *const end)
{
    memset(line, 0, M_HELP_LINE_BYTES);
    int32_t length = 0;
    while (text < end && *text != '\n' && *text != '\r') {
        const uint8_t byte = (uint8_t)*text;
        const bool wide =
            (byte >= 0x81 && byte <= 0x9f) || (byte >= 0xe0 && byte <= 0xfc);
        const int32_t size = wide && text + 1 < end ? 2 : 1;
        if (length + size < M_HELP_LINE_BYTES) {
            memcpy(&line[length], text, (size_t)size);
            length += size;
        }
        text += size;
    }
    while (text < end && (*text == '\n' || *text == '\r')) {
        text++;
    }
    return text;
}

// Reads the labels of sprt/help.txt: "level:N" starts a label of group N,
// whose next two lines are its lines; "#" starts a comment and "end" ends
// the file.
static void M_ReadLabels(const char *text, const char *const end)
{
    int32_t group = -1;
    int32_t index = 0;
    char line[M_HELP_LINE_BYTES];
    while (text < end) {
        text = M_ReadHelpLine(line, text, end);
        if (line[0] == '#' || line[0] == '\0') {
            continue;
        }
        if (strncmp(line, "end", 3) == 0) {
            break;
        }
        if (strncmp(line, "level:", 6) == 0) {
            group = (int32_t)atol(line + 6);
            if (group < 0 || group >= M_LABEL_GROUPS
                || m_Labels.counts[group] >= M_LABEL_COUNT) {
                group = -1;
                continue;
            }
            m_Labels.counts[group]++;
            index = 0;
            continue;
        }
        if (group < 0 || index >= M_LABEL_LINES) {
            continue;
        }
        const int32_t label = m_Labels.counts[group] - 1;
        char *const dest = m_Labels.lines[group][label * M_LABEL_LINES + index];
        size_t length = strlen(line);
        if (length > M_LABEL_LINE_BYTES - 1) {
            length = M_LABEL_LINE_BYTES - 1;
        }
        memcpy(dest, line, length);
        index++;
    }
}

// Reads the labels of sprt/help.txt; a file that fails to open leaves none.
static void M_LoadLabels(void)
{
    memset(&m_Labels, 0, sizeof(m_Labels));
    READER reader;
    const RESULT opened =
        Vfs_Open(Host_GetFiles(), "sprt/help.txt", VFS_IN_MEMORY, &reader);
    if (!Result_Log(opened, LOG_LEVEL_WARNING)) {
        return;
    }
    const size_t size = Reader_Remaining(&reader);
    const char *const text = Reader_Borrow(&reader, size);
    if (text != nullptr) {
        M_ReadLabels(text, text + size);
    }
    Reader_Close(&reader);
}

static void M_OpenPause(void)
{
    Sound_PlayEffect(SOUND_EFFECT_PAUSE);
    const RESULT_MENU_KIND kind =
        Replay_IsPlaying() ? RESULT_MENU_PAUSE_PLAYBACK : RESULT_MENU_PAUSE;
    ResultMenu_Open(kind, M_PAUSE_RESUME, M_PAUSE_COUNT);
    m_Pause.state = M_PAUSE_MENU;
    ResultMenu_StartChoice(M_PAUSE_RESUME);
    ResultMenu_StartChoice(M_PAUSE_QUIT);
    ResultMenu_StartChoice(M_PAUSE_RETRY);
}

// Starts the label VMs on the next label of the group, in turn.
static void M_StartLabels(void)
{
    const int32_t count = m_Labels.counts[M_LABEL_GROUP];
    const int32_t label = Progress_TakeNextLabel(M_LABEL_GROUP, count);
    for (int32_t i = 0; i < M_LABEL_LINES; i++) {
        ANM_VM *const vm = &m_Pause.label_vms[i];
        Anm_StartScript(vm, M_TEXT_SLOT, M_LABEL_SCRIPT + i);
        vm->font_width = M_LABEL_GLYPH_SIZE;
        vm->font_height = M_LABEL_GLYPH_SIZE;
        // A cursor that the file left past the labels shows none.
        const char *const line = label < M_LABEL_COUNT
            ? m_Labels.lines[M_LABEL_GROUP][label * M_LABEL_LINES + i]
            : "";
        char *utf8 = nullptr;
        if (!Result_Log(
                Cp932_DecodeText(line, strlen(line), &utf8),
                LOG_LEVEL_WARNING)) {
            continue;
        }
        // The file writes each line as a printf format, so "%%" shows "%".
        Str_UnescapePercents(utf8);
        const char *const text = EngineConfig_GetFailedLabel(label, i, utf8);
        RESULT result;
        if (g_EngineConfig->pause_layout.labels_centered) {
            result = Anm_RenderTextCentered(
                vm, M_LABEL_COLOR, M_LABEL_SHADOW, "%s", text);
        } else {
            result =
                Anm_RenderText(vm, M_LABEL_COLOR, M_LABEL_SHADOW, "%s", text);
        }
        Result_Log(result, LOG_LEVEL_WARNING);
        Mem_Free(utf8);
    }
    m_Pause.labels_started = true;
}

static void M_StartFailedChoices(void)
{
    m_Pause.state = M_FAILED_MENU;
    ResultMenu_StartChoice(M_FAILED_QUIT);
    ResultMenu_StartChoice(M_FAILED_SAVE_REPLAY);
    ResultMenu_StartChoice(M_FAILED_RETRY);
}

static void M_OpenFailed(void)
{
    ResultMenu_Open(RESULT_MENU_FAILED, M_FAILED_RETRY, M_FAILED_COUNT);
    M_StartFailedChoices();
    M_StartLabels();
    m_Pause.date = (uint32_t)Host_GetDate();
}

static void M_OpenPlaybackFailed(void)
{
    ResultMenu_Open(
        RESULT_MENU_FAILED_PLAYBACK, M_PLAYBACK_END, M_PLAYBACK_COUNT);
    m_Pause.state = M_PLAYBACK_MENU;
    ResultMenu_StartChoice(M_PLAYBACK_REPLAY);
    ResultMenu_StartChoice(M_PLAYBACK_END);
}

// Leaves the scene for the title, or for its replay browser after a
// replay.
static void M_Quit(void)
{
    if (Replay_IsPlaying()) {
        Scene_Notify(SCENE_EVENT_QUIT_REPLAY);
    } else {
        Scene_Notify(SCENE_EVENT_QUIT_SCENE);
    }
}

static void M_UpdatePause(void)
{
    if (ResultMenu_UpdateCursor()) {
        return;
    }
    if (Buttons_IsPressed(BUTTONS_MASK_menu)) {
        Sound_PlayEffect(SOUND_EFFECT_CANCEL);
        m_Pause.state = M_PAUSE_EXIT;
        ResultMenu_Choose(M_PAUSE_RESUME);
        ResultMenu_FadeOutAll();
    } else if (Buttons_IsPressed(BUTTONS_MASK_ok)) {
        m_Pause.state = M_PAUSE_EXIT;
        ResultMenu_Choose(ResultMenu_GetChoice());
        if (ResultMenu_GetChoice() == M_PAUSE_RESUME) {
            ResultMenu_FadeOutAll();
            Sound_PlayEffect(SOUND_EFFECT_CANCEL);
        } else {
            Sound_PlayEffect(SOUND_EFFECT_OK);
        }
    }
}

// Starts the scene again, as a restarted run.
static void M_Restart(void)
{
    Session_SetRestarted(true);
    Scene_Notify(SCENE_EVENT_RETRY_SCENE);
}

static void M_ExitPause(void)
{
    if (ResultMenu_GetFrames() < RESULT_MENU_EXIT_FRAMES) {
        return;
    }
    Progress_Save();
    ResultMenu_Close();
    m_Pause.state = M_CLOSED;
    switch (ResultMenu_GetChoice()) {
    case M_PAUSE_RESUME:
        Scene_Notify(SCENE_EVENT_RESUME_SCENE);
        break;
    case M_PAUSE_RETRY:
        GameTime_Resume();
        M_Restart();
        break;
    default:
        GameTime_Resume();
        M_Quit();
        break;
    }
}

static void M_UpdateFailed(void)
{
    if (ResultMenu_UpdateCursor()) {
        return;
    }
    if (!Buttons_IsPressed(BUTTONS_MASK_ok)) {
        return;
    }
    m_Pause.state = M_FAILED_EXIT;
    ResultMenu_Choose(ResultMenu_GetChoice());
    ResultMenu_FadeOut();
    if (ResultMenu_GetChoice() == M_FAILED_RETRY) {
        Sound_PlayEffect(SOUND_EFFECT_CANCEL);
    } else {
        Sound_PlayEffect(SOUND_EFFECT_OK);
    }
}

static void M_ExitFailed(void)
{
    if (ResultMenu_GetFrames() < RESULT_MENU_EXIT_FRAMES) {
        return;
    }
    Progress_Save();
    GameTime_Resume();
    m_Pause.state = M_CLOSED;
    switch (ResultMenu_GetChoice()) {
    case M_FAILED_RETRY:
        M_Restart();
        break;
    case M_FAILED_SAVE_REPLAY:
        ReplaySave_Open(m_Pause.date);
        m_Pause.state = M_FAILED_SAVE;
        break;
    default:
        Scene_Notify(SCENE_EVENT_QUIT_SCENE);
        break;
    }
}

static void M_UpdateFailedSave(void)
{
    if (ReplaySave_Update()) {
        return;
    }
    ResultMenu_Reopen(RESULT_MENU_FAILED, M_FAILED_SAVE_REPLAY, M_FAILED_COUNT);
    M_StartFailedChoices();
}

static void M_UpdatePlayback(void)
{
    if (ResultMenu_UpdateCursor()) {
        return;
    }
    if (Buttons_IsPressed(BUTTONS_MASK_ok)) {
        m_Pause.state = M_PLAYBACK_EXIT;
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
    m_Pause.state = M_CLOSED;
    if (ResultMenu_GetChoice() == M_PLAYBACK_REPLAY) {
        M_Restart();
    } else {
        M_Quit();
    }
}

static RESULT M_Begin(const SCENE from)
{
    memset(&m_Pause, 0, sizeof(m_Pause));
    m_Pause.failed = g_SceneStack->event == SCENE_EVENT_SCENE_FAILED;
    if (m_Pause.failed && !Replay_IsPlaying()) {
        M_LoadLabels();
    }
    return OK;
}

static CHAIN_STATUS M_Update(void)
{
    ResultMenu_MakeCopy();
    switch (m_Pause.state) {
    case M_OPENING:
        if (m_Pause.failed && Replay_IsPlaying()) {
            M_OpenPlaybackFailed();
        } else if (m_Pause.failed) {
            M_OpenFailed();
        } else {
            M_OpenPause();
        }
        break;
    case M_PAUSE_MENU:
        M_UpdatePause();
        break;
    case M_PAUSE_EXIT:
        M_ExitPause();
        break;
    case M_FAILED_MENU:
        M_UpdateFailed();
        break;
    case M_FAILED_EXIT:
        M_ExitFailed();
        break;
    case M_FAILED_SAVE:
        M_UpdateFailedSave();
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
    if (m_Pause.labels_started) {
        for (int32_t i = 0; i < M_LABEL_LINES; i++) {
            Anm_Step(&m_Pause.label_vms[i]);
        }
    }
    return CHAIN_CONTINUE;
}

static void M_Draw(void)
{
    ResultMenu_Draw();
    if (m_Pause.state == M_FAILED_MENU && m_Pause.labels_started) {
        for (int32_t i = 0; i < M_LABEL_LINES; i++) {
            Anm_DrawSprite(&m_Pause.label_vms[i], Render_GetDraw());
        }
    }
    if (m_Pause.state == M_FAILED_SAVE) {
        ReplaySave_Draw();
    }
}

static void M_End(const SCENE next)
{
    memset(&m_Labels, 0, sizeof(m_Labels));
    memset(&m_Pause, 0, sizeof(m_Pause));
}

const SCENE_STRATEGY g_ScenePause = {
    .begin = M_Begin,
    .update = M_Update,
    .draw = M_Draw,
    .end = M_End,
    .calc_priority = M_CALC_PRIORITY,
    .draw_priority = M_DRAW_PRIORITY,
};
