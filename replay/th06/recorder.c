#include "replay/bot/recorder.h"

#include "th06/buttons.h"
#include "th06/data.h"
#include "th06/game.h"
#include "th06/game_time.h"
#include "th06/main.h"
#include "th06/playfield.h"
#include "th06/progress.h"
#include "th06/replay.h"
#include "th06/scene.h"
#include "th06/scenes/title.h"
#include "th06/session.h"
#include "th06/settings.h"

#include "core/base/hook.h"
#include "core/base/memory.h"
#include "core/base/string.h"
#include "core/base/utils.h"
#include "core/host/null.h"
#include "core/ini.h"
#include "core/io/writer.h"
#include "stg/random.h"

#include <stdio.h>
#include <string.h>

// Records a th06 practice stage as th06record. The start values
// difficulty, stage, character and shot choose it, as the title's practice
// menu does.
//
// stage=all plays a whole game from the title instead, as a person does:
// the title's menus choose the difficulty, character and shot (difficulty
// extra first unlocks the Extra Start in the score browser), and
// continue=yes sets one life in the options, loses it in stage 1 and
// takes a continue before the bot plays. The run ends at the ending, or
// at the score entry after the Extra stage; the save then plays the
// ending, the staff roll and the score entry to the title with scripted
// presses and writes the whole run as an input script for tools/harness
// capture, every frame from the first.
//
// The score is the stage progress, then the boss phases passed, the
// damage dealt to enemies since the last one, the margin to the nearest
// bullet or laser, and the pull towards the nearest enemy, as
// replay/th02/recorder.c scores a run but without the per-stage reset: a
// practice run plays one stage.

typedef enum {
    M_START_DIFFICULTY,
    M_START_STAGE,
    M_START_CHARACTER,
    M_START_SHOT,
    M_START_CONTINUE,
    M_START_COUNT,
} M_START_INDEX;

// Names a start value and its values, in the order of their numbers.
typedef struct {
    const char *name;
    const char *const *values;
    int32_t count;
} M_START;

static const char *const m_Difficulties[] = {
    "easy", "normal", "hard", "lunatic", "extra",
};

static const char *const m_Stages[] = {
    "1", "2", "3", "4", "5", "6", "extra", "all",
};

static const char *const m_Continues[] = { "no", "yes" };

// The index of stage=all among m_Stages.
#define M_STAGE_ALL 7
static const char *const m_Characters[] = { "reimu", "marisa" };
static const char *const m_ShotTypes[] = { "a", "b" };

static const M_START m_StartNames[M_START_COUNT] = {
    { "difficulty", m_Difficulties, ARRAY_SIZE(m_Difficulties) },
    { "stage", m_Stages, ARRAY_SIZE(m_Stages) },
    { "character", m_Characters, ARRAY_SIZE(m_Characters) },
    { "shot", m_ShotTypes, ARRAY_SIZE(m_ShotTypes) },
    { "continue", m_Continues, ARRAY_SIZE(m_Continues) },
};

// Holds each start value as its index among the names of its choice, or -1
// while it is unset. continue is optional.
static int32_t m_Starts[M_START_COUNT] = { -1, -1, -1, -1, 0 };
static bool m_Started;
static int32_t m_Lives;
static int32_t m_Setbacks;

static RESULT M_SetStart(const char *const name, const char *const value)
{
    for (int32_t i = 0; i < M_START_COUNT; i++) {
        const M_START *const start = &m_StartNames[i];
        if (strcmp(start->name, name) != 0) {
            continue;
        }
        char names[128] = "";
        for (int32_t j = 0; j < start->count; j++) {
            if (Str_EqualIgnoreCase(start->values[j], value)) {
                m_Starts[i] = j;
                return OK;
            }
            snprintf(
                names + strlen(names), sizeof(names) - strlen(names), "%s%s",
                j > 0 ? ", " : "", start->values[j]);
        }
        return FAIL("%s takes one of %s, not %s", name, names, value);
    }
    return FAIL(
        "there is no start value %s: give difficulty, stage, character, "
        "shot and optionally continue",
        name);
}

// Holds a scripted word: it holds from its frame until the next one's.
typedef struct {
    int32_t frame;
    uint16_t word;
} M_PRESS;

// Names how far the script of stage=all has led the run.
typedef enum {
    M_PHASE_MENU, // the title's menus, by m_Menu
    M_PHASE_RETURN, // waits for the title after the unlock
    M_PHASE_ENTER, // waits for gameplay
    M_PHASE_DIE, // loses the one life, for continue=yes
    M_PHASE_CONTINUE, // answers the continue prompt Yes
    M_PHASE_BOT, // the bot plays
} M_PHASE;

// Holds the words of a script being written, one per frame.
typedef struct {
    uint16_t *words;
    int32_t count;
    int32_t capacity;
} M_SCRIPT;

static const struct {
    uint16_t mask;
    const char *name;
} m_ButtonNames[] = {
#define M_BUTTON_NAME(field_, mask_, ...) { mask_, #field_ },
#define M_STICK_NAME(...)
    BUTTONS_ACTIONS(M_BUTTON_NAME, M_STICK_NAME)
#undef M_BUTTON_NAME
#undef M_STICK_NAME
};

static M_PRESS m_Menu[96];
static int32_t m_MenuCount;
// Gives the frame after the menus' last press.
static int32_t m_MenuEnd;
// Tells that the Extra selects wait for the title, after the unlock.
static bool m_ExtraPending;
static M_PHASE m_Phase;
// Gives the frame on which the phase began.
static int32_t m_PhaseFrame;
static bool m_Failed;
// Counts the frames that the game played since it started.
static int32_t m_Frame;
// Gives the bot's first frame, which the first run's script finds.
static int32_t m_BotFrame = INT32_MAX;

static bool M_IsGame(void)
{
    return m_Starts[M_START_STAGE] == M_STAGE_ALL;
}

// Presses word at frame for two frames.
static void M_Tap(const int32_t frame, const uint16_t word)
{
    m_Menu[m_MenuCount++] = (M_PRESS) { frame, word };
    m_Menu[m_MenuCount++] = (M_PRESS) { frame + 2, 0 };
}

// Lays out the selects from the press that opens them, at frame, with the
// timing of the title_start_* cases.
static void M_AddSelects(const int32_t frame)
{
    const int32_t difficulty = m_Starts[M_START_DIFFICULTY];
    M_Tap(frame, BUTTONS_MASK_shoot);
    int32_t at = frame + 112;
    // The cursor starts on Normal; Extra has one row.
    for (int32_t d = DIFFICULTY_NORMAL;
         difficulty < DIFFICULTY_EXTRA && d != difficulty;) {
        const bool up = difficulty < d;
        M_Tap(at, up ? BUTTONS_MASK_up : BUTTONS_MASK_down);
        d += up ? -1 : 1;
        at += 16;
    }
    M_Tap(at, BUTTONS_MASK_shoot);
    at += 62;
    if (m_Starts[M_START_CHARACTER] == CHARACTER_MARISA) {
        M_Tap(at, BUTTONS_MASK_left);
        at += 22;
    }
    M_Tap(at, BUTTONS_MASK_shoot);
    at += 62;
    if (m_Starts[M_START_SHOT] == SHOT_TYPE_B) {
        M_Tap(at, BUTTONS_MASK_down);
        at += 22;
    }
    M_Tap(at, BUTTONS_MASK_shoot);
    m_MenuEnd = at + 2;
}

// Lays out the title's presses of stage=all up to the selects, with the
// timing of the menu cases: continue_yes sets one life in the options. The
// Extra Start first needs the unlock sequence on the score browser's Extra
// page; M_GameInput lays out the rest once the title is back.
static void M_BuildMenu(void)
{
    m_MenuCount = 0;
    m_ExtraPending = false;
    M_Tap(200, BUTTONS_MASK_shoot);
    if (m_Starts[M_START_CONTINUE] != 0) {
        // Options: the player stock down to one life, then back up to the
        // Game Start row.
        for (int32_t i = 0; i < 5; i++) {
            M_Tap(272 + 14 * i, BUTTONS_MASK_down);
        }
        M_Tap(362, BUTTONS_MASK_shoot);
        M_Tap(434, BUTTONS_MASK_left);
        M_Tap(456, BUTTONS_MASK_left);
        M_Tap(478, BUTTONS_MASK_bomb);
        M_Tap(500, BUTTONS_MASK_shoot);
        for (int32_t i = 0; i < 5; i++) {
            M_Tap(562 + 16 * i, BUTTONS_MASK_up);
        }
        M_AddSelects(672);
        return;
    }
    if (m_Starts[M_START_DIFFICULTY] != DIFFICULTY_EXTRA) {
        M_AddSelects(272);
        return;
    }
    // Result, then its Extra page: the menu's cursor starts on Normal.
    M_Tap(272, BUTTONS_MASK_down);
    M_Tap(286, BUTTONS_MASK_down);
    M_Tap(300, BUTTONS_MASK_down);
    M_Tap(334, BUTTONS_MASK_shoot);
    M_Tap(426, BUTTONS_MASK_down);
    M_Tap(442, BUTTONS_MASK_down);
    M_Tap(458, BUTTONS_MASK_down);
    M_Tap(474, BUTTONS_MASK_shoot);
    static const uint16_t unlock[] = {
        BUTTONS_MASK_unlock_start, BUTTONS_MASK_unlock_start,
        BUTTONS_MASK_unlock_start, BUTTONS_MASK_unlock_start,
        BUTTONS_MASK_unlock_start, BUTTONS_MASK_quit,
        BUTTONS_MASK_quit,         BUTTONS_MASK_unlock_end,
        BUTTONS_MASK_unlock_end,   BUTTONS_MASK_unlock_end,
    };
    m_Menu[m_MenuCount++] = (M_PRESS) { 536, BUTTONS_MASK_focus };
    for (size_t i = 0; i < ARRAY_SIZE(unlock); i++) {
        const int32_t frame = 540 + 6 * (int32_t)i;
        m_Menu[m_MenuCount++] = (M_PRESS) {
            frame,
            (uint16_t)(BUTTONS_MASK_focus | unlock[i]),
        };
        m_Menu[m_MenuCount++] = (M_PRESS) { frame + 3, BUTTONS_MASK_focus };
    }
    // Back to the menu, onto its last row and out.
    m_Menu[m_MenuCount++] = (M_PRESS) { 620, 0 };
    M_Tap(660, BUTTONS_MASK_bomb);
    M_Tap(720, BUTTONS_MASK_bomb);
    M_Tap(740, BUTTONS_MASK_shoot);
    m_MenuEnd = 742;
    m_ExtraPending = true;
}

static uint16_t M_MenuWord(const int32_t frame)
{
    uint16_t word = 0;
    for (int32_t i = 0; i < m_MenuCount && m_Menu[i].frame <= frame; i++) {
        word = m_Menu[i].word;
    }
    return word;
}

static void M_GameStartHook(void *const arg [[maybe_unused]], void *const data)
{
    START_STATE *const start = data;
    // Matches replay/th06/native_port.c.
    start->rng_seed = 0;
    start->settings.lives = 2;
    start->settings.bombs = 3;
    start->settings.difficulty = DIFFICULTY_NORMAL;
    start->settings.music = SETTINGS_MUSIC_OFF;
    start->settings.sound = false;
    start->settings.color = SETTINGS_COLOR_32;
}

// Boots the whole game as the native backend does, before its first frame.
static RESULT M_StartGame(void)
{
    INI *defaults;
    MUST(Ini_Parse("", 0, &g_HeapAllocator, &defaults));
    g_GameDesc.load_settings(defaults);
    Ini_Free(defaults);
    const HOOK_SUBSCRIPTION hook = {
        GAME_EVENT_START,
        M_GameStartHook,
        nullptr,
    };
    MUST(Hook_SubscribeAll(&hook, 1));
    m_Started = true;
    MUST(g_GameDesc.init());
    M_BuildMenu();
    m_Phase = M_PHASE_MENU;
    m_PhaseFrame = 0;
    m_Frame = 0;
    m_Failed = false;
    m_Lives = g_Session->player.lives;
    m_Setbacks = 0;
    return OK;
}

static RESULT M_Start(void)
{
    for (int32_t i = 0; i < M_START_COUNT; i++) {
        FAIL_IF(
            m_Starts[i] < 0, "the start value %s is missing",
            m_StartNames[i].name);
    }
    if (M_IsGame()) {
        return M_StartGame();
    }
    FAIL_IF(m_Starts[M_START_CONTINUE] != 0, "continue=yes needs stage=all");
    MUST(Data_Mount());
    Random_Seed(0);
    GameTime_Freeze(false);
    Playfield_Reset();
    Progress_Reset();
    Session_Reset();
    m_Started = true;
    MUST(Game_Init());
    const BUTTONS_SAMPLE none = {};
    FAIL_IF(!Game_Tick(&none), "the game quit at boot");
    FAIL_IF(!Scene_IsOpen(SCENE_TITLE), "the game did not reach the title");
    // Sets practice up as the title's practice menu does.
    Session_SetCharacter((uint8_t)m_Starts[M_START_CHARACTER]);
    Session_SetShotType((uint8_t)m_Starts[M_START_SHOT]);
    Session_SetDifficulty(m_Starts[M_START_DIFFICULTY]);
    Session_SetStage(m_Starts[M_START_STAGE]);
    Session_SetPractice(true);
    Session_SetLives(2);
    Session_SetBombs(3);
    const SCENE_EVENT_START_ARGS start = { .kind = SCENE_EVENT_START_GAME };
    Scene_NotifyWith(SCENE_EVENT_START, &start, sizeof(start));
    m_Lives = g_Session->player.lives;
    m_Setbacks = 0;
    return OK;
}

static void M_Fail(const int32_t frame, const char *const what)
{
    fprintf(stderr, "th06record: frame %d: %s; scenes open:", frame, what);
    for (int32_t i = SCENE_TITLE; i < SCENE_COUNT; i++) {
        if (Scene_IsOpen((SCENE)i)) {
            fprintf(stderr, " %d", i);
        }
    }
    fprintf(
        stderr, "; difficulty %d, character %d, shot %d\n",
        g_Session->run.difficulty, g_Session->run.character,
        g_Session->run.shot_type);
    m_Failed = true;
}

// Returns whether the run started with the start values.
static bool M_HasChoices(void)
{
    return g_Session->run.difficulty == m_Starts[M_START_DIFFICULTY]
        && g_Session->run.character == m_Starts[M_START_CHARACTER]
        && g_Session->run.shot_type == m_Starts[M_START_SHOT];
}

// Plays the script of stage=all up to the bot's first frame.
static bool M_GameInput(const int32_t frame, BUTTONS_SAMPLE *const input)
{
    uint16_t word = 0;
    switch (m_Phase) {
    case M_PHASE_MENU:
        if (frame < m_MenuEnd) {
            word = M_MenuWord(frame);
            break;
        }
        m_Phase = m_ExtraPending ? M_PHASE_RETURN : M_PHASE_ENTER;
        m_PhaseFrame = frame;
        if (m_ExtraPending) {
            break;
        }
        [[fallthrough]];
    case M_PHASE_RETURN:
        if (m_Phase == M_PHASE_RETURN) {
            if (!(Scene_IsOpen(SCENE_TITLE) && Title_IsIdle())) {
                if (frame - m_PhaseFrame > 600) {
                    M_Fail(frame, "the score browser did not lead back");
                    return false;
                }
                break;
            }
            if (!Progress_IsAnyExtraUnlocked()) {
                M_Fail(frame, "the unlock sequence did not unlock Extra");
                return false;
            }
            // The title's key, then from the Result row up to Extra Start.
            M_Tap(frame + 40, BUTTONS_MASK_shoot);
            M_Tap(frame + 112, BUTTONS_MASK_up);
            M_Tap(frame + 128, BUTTONS_MASK_up);
            M_Tap(frame + 144, BUTTONS_MASK_up);
            M_AddSelects(frame + 178);
            m_ExtraPending = false;
            m_Phase = M_PHASE_MENU;
            break;
        }
        [[fallthrough]];
    case M_PHASE_ENTER:
        if (!Scene_IsOpen(SCENE_GAMEPLAY)) {
            if (frame - m_PhaseFrame > 600) {
                M_Fail(frame, "the menus did not start a run");
                return false;
            }
            break;
        }
        if (!M_HasChoices()) {
            fprintf(
                stderr,
                "th06record: the run is difficulty %d, character %d, "
                "shot %d\n",
                g_Session->run.difficulty, g_Session->run.character,
                g_Session->run.shot_type);
            M_Fail(frame, "the menus chose another run");
            return false;
        }
        if (m_Starts[M_START_CONTINUE] == 0) {
            m_Phase = M_PHASE_BOT;
            m_BotFrame = frame;
            return false;
        }
        m_Phase = M_PHASE_DIE;
        m_PhaseFrame = frame;
        [[fallthrough]];
    case M_PHASE_DIE:
        if (!g_Session->run.out_of_lives) {
            const int32_t t = frame - m_PhaseFrame;
            if (t > 20000) {
                M_Fail(frame, "stage 1 did not take the life");
                return false;
            }
            // Sways from side to side, as continue_yes does.
            const int32_t sway = t % 360;
            word = BUTTONS_MASK_shoot;
            if (sway >= 90 && sway < 180) {
                word |= BUTTONS_MASK_left;
            } else if (sway >= 270) {
                word |= BUTTONS_MASK_right;
            }
            break;
        }
        m_Phase = M_PHASE_CONTINUE;
        m_PhaseFrame = frame;
        [[fallthrough]];
    case M_PHASE_CONTINUE: {
        const int32_t t = frame - m_PhaseFrame;
        if (t >= 200 && t < 202) {
            word = BUTTONS_MASK_down;
        } else if (t >= 220 && t < 222) {
            word = BUTTONS_MASK_shoot;
        } else if (t >= 222 && !g_Session->run.out_of_lives) {
            if (g_Session->stats.continues_used != 1) {
                M_Fail(frame, "the continue prompt did not continue");
            }
            m_Phase = M_PHASE_BOT;
            m_BotFrame = frame;
            return false;
        } else if (t > 1200) {
            M_Fail(frame, "the continue prompt stayed open");
            return false;
        }
        break;
    }
    case M_PHASE_BOT:
        return false;
    }
    *input = Buttons_DecodeWord(word);
    return true;
}

static bool M_ScriptInput(const int32_t frame, void *const input)
{
    return M_IsGame() && M_GameInput(frame, input);
}

// Counts each life lost as a setback.
static bool M_Tick(const void *const input)
{
    bool running;
    if (M_IsGame()) {
        // Holds every button once the bot has lost the last life: its
        // presses would answer the prompts, and could reach the title's
        // Quit. Such a run has a setback and is never kept.
        const BUTTONS_SAMPLE none = {};
        const bool lost = m_Frame >= m_BotFrame && g_Session->run.out_of_lives;
        running = g_GameDesc.tick(lost ? &none : input);
        NullHost_EndTick();
        m_Frame++;
    } else {
        running = Game_Tick(input);
    }
    const int32_t lives = g_Session->player.lives;
    m_Setbacks += lives < m_Lives ? m_Lives - lives : 0;
    m_Lives = lives;
    return running;
}

static int32_t M_Setbacks(void)
{
    return m_Setbacks;
}

// Gives whether the stage was cleared, then the game's own score: a run
// scores by killing, collecting and getting on through the stage, and a
// dialogue or any wait adds nothing to it. A whole game also scores by its
// stage, between the two.
static RECORDER_SCORE M_Score(void)
{
    if (M_IsGame()) {
        return (RECORDER_SCORE) {
            .values = {
                g_Session->run.game_cleared ? 1 : 0,
                g_Session->run.stage,
                g_Session->score.value,
            },
            .count = 3,
        };
    }
    return (RECORDER_SCORE) {
        .values = {
            g_Session->run.game_cleared ? 1 : 0,
            g_Session->score.value,
        },
        .count = 2,
    };
}

// Ends a practice run at the result scene, which practice reaches both
// after a clear and after the last life, and a whole game at the ending,
// or at the score entry after the Extra stage.
static bool M_HasEnded(void)
{
    if (M_IsGame()) {
        return m_Failed || Scene_IsOpen(SCENE_ENDING)
            || (Scene_IsOpen(SCENE_SCORE_ENTRY) && g_Session->run.game_cleared);
    }
    return Scene_IsOpen(SCENE_SCORE_ENTRY);
}

static RESULT M_Step(M_SCRIPT *const script, const uint16_t word)
{
    if (script->count >= script->capacity) {
        script->capacity = script->capacity > 0 ? script->capacity * 2 : 65536;
        script->words = Mem_ReallocArr(
            script->words, (size_t)script->capacity, sizeof(uint16_t));
    }
    script->words[script->count++] = word;
    const BUTTONS_SAMPLE input = Buttons_DecodeWord(word);
    FAIL_IF(!M_Tick(&input), "the game quit at frame %d", script->count);
    return OK;
}

// Plays the ending and the staff roll, pressing Shoot once a second, then
// the score entry as continue_no_name_entry_save does: a name typed with
// a byte erased and ended with Menu, the statistics, the replay prompt
// left with Bomb. Ends on the title.
static RESULT M_PlayEnding(M_SCRIPT *const script)
{
    for (int32_t t = 0; Scene_IsOpen(SCENE_ENDING); t++) {
        FAIL_IF(t >= 60000, "the ending ran past 60000 frames");
        MUST(M_Step(script, t % 60 < 2 ? BUTTONS_MASK_shoot : 0));
    }
    printf("the ending ended at frame %d\n", script->count);
    for (int32_t t = 0; !Scene_IsOpen(SCENE_SCORE_ENTRY); t++) {
        FAIL_IF(t >= 600, "the score entry did not open");
        MUST(M_Step(script, 0));
    }
    static const M_PRESS entry[] = {
        { 60, BUTTONS_MASK_shoot },  { 76, BUTTONS_MASK_right },
        { 92, BUTTONS_MASK_shoot },  { 108, BUTTONS_MASK_right },
        { 124, BUTTONS_MASK_shoot }, { 140, BUTTONS_MASK_bomb },
        { 156, BUTTONS_MASK_menu },  { 356, BUTTONS_MASK_shoot },
        { 476, BUTTONS_MASK_bomb },
    };
    for (int32_t t = 0; t < 480; t++) {
        uint16_t word = 0;
        for (size_t i = 0; i < ARRAY_SIZE(entry); i++) {
            if (t >= entry[i].frame && t < entry[i].frame + 2) {
                word = entry[i].word;
            }
        }
        MUST(M_Step(script, word));
    }
    for (int32_t t = 0; !(Scene_IsOpen(SCENE_TITLE) && Title_IsIdle()); t++) {
        FAIL_IF(t >= 1200, "the score entry did not lead to the title");
        MUST(M_Step(script, 0));
    }
    for (int32_t t = 0; t < 60; t++) {
        MUST(M_Step(script, 0));
    }
    return OK;
}

static RESULT M_WriteScript(const char *const path, const M_SCRIPT *script)
{
    FILE *const file = fopen(path, "w");
    FAIL_IF(file == nullptr, "cannot open %s for writing", path);
    fprintf(
        file,
        "# th06record stage=all difficulty=%s character=%s shot=%s "
        "continue=%s\n",
        m_Difficulties[m_Starts[M_START_DIFFICULTY]],
        m_Characters[m_Starts[M_START_CHARACTER]],
        m_ShotTypes[m_Starts[M_START_SHOT]],
        m_Continues[m_Starts[M_START_CONTINUE]]);
    uint16_t last = 0;
    for (int32_t i = 0; i < script->count; i++) {
        const uint16_t word = script->words[i];
        if (word == last) {
            continue;
        }
        last = word;
        fprintf(file, "input %d ", i);
        if (word == 0) {
            fputs("none", file);
        }
        bool first = true;
        for (size_t j = 0; j < ARRAY_SIZE(m_ButtonNames); j++) {
            if ((word & m_ButtonNames[j].mask) != 0) {
                fprintf(file, "%s%s", first ? "" : "+", m_ButtonNames[j].name);
                first = false;
            }
        }
        fputc('\n', file);
    }
    fprintf(file, "frames %d\n", script->count);
    FAIL_IF(fclose(file) != 0, "cannot write %s", path);
    return OK;
}

// Writes a whole game as an input script, with its ending played on.
static RESULT M_SaveGame(
    const char *const path, const void *const inputs, const int32_t frames)
{
    FAIL_IF(m_Failed, "the script did not lead into the run asked for");
    FAIL_IF(!M_HasEnded(), "the bot did not clear the game");
    M_SCRIPT script = {
        .words = Mem_ReallocArr(nullptr, (size_t)frames + 1, sizeof(uint16_t)),
        .capacity = frames + 1,
    };
    const BUTTONS_SAMPLE *const samples = inputs;
    for (int32_t i = 0; i < frames; i++) {
        script.words[script.count++] = Buttons_EncodeWord(&samples[i]);
    }
    RESULT result = M_PlayEnding(&script);
    if (IS_OK(result)) {
        result = M_WriteScript(path, &script);
    }
    Mem_Free(script.words);
    return result;
}

static RESULT M_Save(
    const char *const path, const void *const inputs, const int32_t frames)
{
    if (M_IsGame()) {
        return M_SaveGame(path, inputs, frames);
    }
    WRITER writer;
    MUST(Writer_OpenFile(&writer, path));
    const REPLAY_SAVE_INFO info = { .name = "", .date = "01/01/01" };
    const RESULT result = Replay_Save(&writer, &info);
    const RESULT closed = Writer_Close(&writer);
    MUST(result);
    return closed;
}

static void M_Stop(void)
{
    if (m_Started) {
        if (M_IsGame()) {
            g_GameDesc.shutdown();
            Hook_Clear();
        } else {
            Game_Shutdown();
        }
        m_Started = false;
    }
}

int main(int argc, char **argv)
{
    const RECORDER_GAME game = {
        .program = "th06record",
        .input_schema = &g_InputSchema,
        .bot_ini = "replay/th06/bot.ini",
        .max_frames = 216000,
        .set_start = M_SetStart,
        .start = M_Start,
        .script_input = M_ScriptInput,
        .tick = M_Tick,
        .setbacks = M_Setbacks,
        .score = M_Score,
        .has_ended = M_HasEnded,
        .save = M_Save,
        .stop = M_Stop,
    };
    return Recorder_Main(&game, argc, argv);
}
