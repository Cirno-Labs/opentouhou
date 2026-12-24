#include "replay/recorder.h"

#include "replay/th06/harness.h"
#include "th06/buttons.h"
#include "th06/game.h"
#include "th06/gui.h"
#include "th06/main.h"
#include "th06/player.h"
#include "th06/progress.h"
#include "th06/replay.h"
#include "th06/saves.h"
#include "th06/scene.h"
#include "th06/scenes/title.h"
#include "th06/session.h"
#include "th06/settings.h"

#include "core/base/hook.h"
#include "core/base/utils.h"
#include "core/host.h"
#include "core/host/null.h"
#include "core/host/sdl/fonts.h"
#include "core/io/reader.h"
#include "core/io/writer.h"
#include "stg/random.h"

// Records a th06 run as th06record, from the title that the game boots
// into on a fresh save. `title` clears every stage first, so that each
// entry and practice stage is open; `start` keeps the fresh save.

static const char *const m_Stages[] = { "1", "2", "3", "4", "5", "6", "extra" };

static const char *const m_Scenes[SCENE_COUNT] = {
    [SCENE_TITLE] = "title",
    [SCENE_GAMEPLAY] = "gameplay",
    [SCENE_SCORE_BROWSE] = "score_browse",
    [SCENE_SCORE_ENTRY] = "score_entry",
    [SCENE_MUSIC_ROOM] = "music_room",
    [SCENE_ENDING] = "ending",
    [SCENE_PAUSE] = "pause",
    [SCENE_OPTIONS] = "options",
    [SCENE_SELECT] = "select",
    [SCENE_GAME_OVER] = "game_over",
    [SCENE_BONUS] = "bonus",
};

// Gives the downs from Start that pick each entry of the title menu, all
// open as `unlock` clears every stage.
static const RECORDER_VALUE m_TitleEntries[] = {
    { "start", 0 }, { "extra", 1 },      { "practice", 2 }, { "replay", 3 },
    { "score", 4 }, { "music_room", 5 }, { "option", 6 },   { "quit", 7 },
};

// Gives the downs from Normal that pick each difficulty; Extra is the
// only one of its menu.
static const RECORDER_VALUE m_Difficulties[] = {
    { "easy", 3 },    { "normal", 0 }, { "hard", 1 },
    { "lunatic", 2 }, { "extra", 0 },
};

// Gives the rights that pick each character on the character menu.
static const RECORDER_VALUE m_Characters[] = {
    { "reimu", 0 },
    { "marisa", 1 },
};

static const RECORDER_PARAM m_TitleParams[] = {
    { "entry", m_TitleEntries, ARRAY_SIZE(m_TitleEntries) },
};

static const RECORDER_PARAM m_DifficultyParams[] = {
    { "difficulty", m_Difficulties, ARRAY_SIZE(m_Difficulties) },
};

static const RECORDER_PARAM m_CharacterParams[] = {
    { "character", m_Characters, ARRAY_SIZE(m_Characters) },
};

static const RECORDER_PARAM m_ShotParams[] = {
    { "shot", g_RecorderShotTypes, ARRAY_SIZE(g_RecorderShotTypes) },
};

static const RECORDER_PARAM m_StageParams[] = {
    {
        "stage",
        g_RecorderPracticeStages,
        ARRAY_SIZE(g_RecorderPracticeStages),
    },
};

static const RECORDER_PARAM m_ReplayParams[] = { { .name = "slot" } };

static const RECORDER_PARAM m_StartParams[] = {
    { .name = "character" },
    { "shot", g_RecorderShotTypes, ARRAY_SIZE(g_RecorderShotTypes) },
    { .name = "difficulty" },
};

static const RECORDER_PARAM m_PracticeParams[] = {
    { .name = "character" },
    { .name = "shot" },
    { .name = "difficulty" },
    { .name = "stage" },
};

// Walks the title's menus as a player would, one expansion per menu: the
// title from boot, then the select's difficulty, character, shot and
// practice stage, or the replay menu's slot, whose replay plays from its
// first stage. `start` and `practice` walk them into a run; `start` picks
// the shot itself, so that it ends on the first stage's first frame,
// where `rpy` begins.
static const RECORDER_EXPANSION m_Expansions[] = {
    RECORDER_EXPANSION_OF(
        "title", m_TitleParams,
        "unlock\n"
        "wait until frame 200\n"
        "tap shoot wait 70\n"
        "tap down repeat $entry wait 32\n"
        "tap shoot wait 110\n"),
    RECORDER_EXPANSION_OF(
        "difficulty", m_DifficultyParams,
        "wait until scene select\n"
        "tap down repeat $difficulty wait 10\n"
        "tap shoot wait 60\n"),
    RECORDER_EXPANSION_OF(
        "character", m_CharacterParams,
        "wait until scene select\n"
        "tap right repeat $character wait 10\n"
        "tap shoot wait 60\n"),
    RECORDER_EXPANSION_OF(
        "shot", m_ShotParams,
        "tap down repeat $shot wait 10\n"
        "tap shoot wait 60\n"),
    RECORDER_EXPANSION_OF(
        "stage", m_StageParams,
        "tap down repeat $stage wait 10\n"
        "tap shoot\n"),
    RECORDER_EXPANSION_OF(
        "replay", m_ReplayParams,
        "tap down repeat $slot wait 10\n"
        "tap shoot wait 60\n"
        "tap shoot\n"),
    RECORDER_EXPANSION_OF(
        "start", m_StartParams,
        "wait until frame 200\n"
        "tap shoot wait 70\n"
        "tap shoot wait 110\n"
        "difficulty $difficulty\n"
        "character $character\n"
        "tap down repeat $shot wait 10\n"
        "tap shoot\n"
        "wait until scene gameplay\n"),
    // Plays from the last stage's clear through the ending and the staff
    // roll, then the score entry as continue_no_name_entry_save does: a
    // name typed with a byte erased and ended with Menu, the statistics,
    // the replay prompt left with Bomb.
    {
        .name = "finish",
        .body = "tap shoot until scene ending wait 28\n"
                "tap shoot until scene score_entry wait 58\n"
                "wait 60\n"
                "tap shoot wait 14\n"
                "tap right wait 14\n"
                "tap shoot wait 14\n"
                "tap right wait 14\n"
                "tap shoot wait 14\n"
                "tap bomb wait 14\n"
                "tap menu wait 198\n"
                "tap shoot wait 118\n"
                "tap bomb wait 2\n"
                "wait until scene title\n"
                "wait 60\n",
    },
    RECORDER_EXPANSION_OF(
        "practice", m_PracticeParams,
        "title practice\n"
        "difficulty $difficulty\n"
        "character $character\n"
        "shot $shot\n"
        "stage $stage\n"
        "wait until scene gameplay\n"),
};

static bool m_Started;
static int32_t m_Deaths;
static int32_t m_Setbacks;
static bool m_DeathCounted;

static void M_OnGameStart(void *const arg [[maybe_unused]], void *const data)
{
    START_STATE *const start = data;
    start->rng_seed = 0;
    start->settings.music = SETTINGS_MUSIC_OFF;
    start->settings.sound = false;
}

static RESULT M_Load(const RECORDER_SESSION *const session)
{
    const HOOK_SUBSCRIPTION hook = {
        GAME_EVENT_START,
        M_OnGameStart,
        nullptr,
    };
    MUST(Hook_SubscribeAll(&hook, 1));
    // The game reads its text from the built-in strings.txt.
    MUST(SdlHost_MountBuiltinFiles(Host_GetFiles()));
    Settings_Reset();
    MUST(g_GameDesc.init());
    m_Started = true;
    const BUTTONS_SAMPLE none = {};
    for (int32_t i = 0;
         i < 600 && !(Scene_IsOpen(SCENE_TITLE) && Title_IsIdle()); i++) {
        FAIL_IF(!g_GameDesc.tick(&none), "the game quit while booting");
        NullHost_EndTick();
    }
    FAIL_IF(
        !Scene_IsOpen(SCENE_TITLE) || !Title_IsIdle(),
        "the game did not reach the title");
    m_Deaths = (int32_t)g_Session->stats.deaths;
    m_Setbacks = 0;
    m_DeathCounted = false;
    return OK;
}

// Counts a death as soon as its bomb window cannot rescue it, so search
// never keeps a dying endpoint merely because the life drops later.
static bool M_Tick(const void *const input)
{
    const bool running = g_GameDesc.tick(input);
    NullHost_EndTick();
    const int32_t deaths = (int32_t)g_Session->stats.deaths;
    if (deaths < m_Deaths) {
        m_Deaths = deaths;
        m_DeathCounted = false;
    }
    const int32_t lost = deaths - m_Deaths;
    m_Setbacks += MAX(0, lost - (m_DeathCounted ? 1 : 0));
    m_DeathCounted |= lost > 0;
    const bool pending = Scene_IsOpen(SCENE_GAMEPLAY)
        && g_Player->state.value == PLAYER_DYING
        && (g_Player->state.bomb_window == 0
            || (int32_t)g_Session->player.bombs == 0);
    if (pending && !m_DeathCounted) {
        m_Setbacks++;
        m_DeathCounted = true;
    }
    if (g_Player->state.value != PLAYER_DYING
        && g_Player->state.value != PLAYER_RESPAWNING) {
        m_DeathCounted = false;
    }
    m_Deaths = deaths;
    return running;
}

// Gives whether the stage was cleared, then the game's own score: a run
// scores by killing, collecting and getting on through the stage, and a
// dialogue or any wait adds nothing to it.
static RECORDER_SCORE M_GetScore(void)
{
    return (RECORDER_SCORE) {
        .values = {
            g_Session->run.game_cleared ? 1 : 0,
            g_Session->score.value,
        },
        .count = 2,
    };
}

// Ends the run at the result scene, which practice reaches both after a
// clear and after the last life.
static RECORDER_STATE M_Sample(void)
{
    return (RECORDER_STATE) {
        .playing = Scene_IsOpen(SCENE_GAMEPLAY),
        .stage = g_Session->run.stage - 1,
        .ended = Scene_IsOpen(SCENE_SCORE_ENTRY),
        .setbacks = m_Setbacks,
        .score = M_GetScore(),
    };
}

static RESULT M_Save(
    const char *const path, const void *const inputs, const int32_t frames)
{
    // Replay_Save writes nothing after the recording was discarded. Do not
    // replace an output file until a complete recording is available.
    WRITER buffer;
    Writer_OpenBuffer(&buffer, &g_HeapAllocator, path);
    const REPLAY_SAVE_INFO info = { .name = "", .date = "01/01/01" };
    const RESULT result = Replay_Save(&buffer, &info);
    size_t size = 0;
    uint8_t *const bytes = Writer_TakeBuffer(&buffer, &size);
    Result_Ignore(Writer_Close(&buffer));
    if (!IS_OK(result) || size == 0) {
        Mem_Free(bytes);
        MUST(result);
        return FAIL("no recorded replay to save");
    }
    WRITER writer;
    const RESULT opened = Writer_OpenFile(&writer, path);
    if (IS_OK(opened)) {
        Writer_WriteBytes(&writer, bytes, size);
    }
    Mem_Free(bytes);
    const RESULT closed = Writer_Close(&writer);
    MUST(opened);
    return closed;
}

// Reads an rpy, whose stages, by stage number, hold a word from each frame
// that changes it.
static RESULT M_LoadReplay(
    const void *const data, const size_t size, ARENA *const arena,
    RECORDER_REPLAY *const out)
{
    READER reader;
    Reader_OpenBuffer(&reader, data, size, "rpy");
    REPLAY_FILE *rpy = nullptr;
    const RESULT load = Replay_Load(&reader, &rpy);
    Reader_Close(&reader);
    MUST(load);
    for (int32_t s = STAGE_1; s < (int32_t)ARRAY_SIZE(rpy->stages); s++) {
        const REPLAY_STAGE *const stage = rpy->stages[s];
        if (stage == nullptr || stage->frame_count < 2) {
            continue;
        }
        out->lives = out->lives < 0 ? stage->lives : out->lives;
        // The last entry marks the end, at the stage's last frame.
        const int32_t count = stage->frames[stage->frame_count - 2].frame + 1;
        uint32_t *const presses =
            Arena_AllocArrZ(arena, (size_t)count, sizeof(uint32_t));
        for (int32_t i = 0, at = 0; i < count; i++) {
            while (at + 1 < stage->frame_count
                   && stage->frames[at + 1].frame <= i) {
                at++;
            }
            presses[i] =
                stage->frames[at].buttons & ~(uint32_t)BUTTONS_MASK_menu;
        }
        out->stages[s - STAGE_1] = (RECORDER_REPLAY_STAGE) {
            .present = true,
            .seed = stage->rng_seed,
            .presses = presses,
            .count = count,
        };
    }
    Replay_Free(rpy);
    return OK;
}

static RECORDER_STAGE_STATE M_SampleStage(void)
{
    return (RECORDER_STAGE_STATE) {
        .running = Scene_IsOpen(SCENE_GAMEPLAY) && g_Session->run.playing,
        .input_index = g_Session->run.stage_frames,
        .seed = g_Session->run.rng_seed,
        .lives = g_Session->player.lives,
        .out_of_lives = g_Session->run.out_of_lives,
        .cleared = g_Session->run.game_cleared,
        .dialogue = Gui_IsMsgRunning(),
    };
}

static uint16_t M_GetSeed(void)
{
    return g_Random->seed;
}

static uint16_t M_GetNextSeed(const uint16_t seed)
{
    RANDOM_STATE state = { .seed = seed };
    RandomState_U16(&state);
    return state.seed;
}

// Quits from the pause menu, then passes the title's key, Game Start and
// the three selects with Shoot every 40 frames, as their cursors stay.
// Fails when the calc of play that follows the quit ends the last life:
// the original keeps its continue menu open over the title, where the
// first Shoot answers No and sends it to the result screen, so no run
// starts.
static RESULT M_Restart(RECORDER_SESSION *const session)
{
    RecorderSession_Tap(session, BUTTONS_MASK_menu, 1, 20);
    RecorderSession_Tap(session, BUTTONS_MASK_quit, 1, 0);
    for (int32_t t = 0; !(Scene_IsOpen(SCENE_TITLE) && Title_IsIdle()); t++) {
        FAIL_IF(t >= 1200, "the title did not open");
        RecorderSession_Step(session, 0);
    }
    FAIL_IF(g_Session->run.out_of_lives, "the quit ended the last life");
    RecorderSession_StepN(session, 0, 30);
    for (int32_t i = 0; i < 6; i++) {
        RecorderSession_Tap(session, BUTTONS_MASK_shoot, 2, i < 5 ? 38 : 0);
    }
    for (int32_t t = 0; !Scene_IsOpen(SCENE_GAMEPLAY); t++) {
        FAIL_IF(t >= 600, "the menus did not start a run");
        RecorderSession_Step(session, 0);
    }
    return OK;
}

static const RECORDER_REPLAY_HOOKS m_ReplayHooks = {
    .load = M_LoadReplay,
    .sample = M_SampleStage,
    .rng_seed = M_GetSeed,
    .rng_next = M_GetNextSeed,
    .restart = M_Restart,
    .skip = BUTTONS_MASK_skip,
};

static void M_Unload(void)
{
    if (m_Started) {
        g_GameDesc.shutdown();
        m_Started = false;
    }
    Hook_Clear();
}

int main(int argc, char **argv)
{
    const RECORDER_GAME game = {
        .program = "th06record",
        .input_schema = &g_InputSchema,
        .harness = &g_Th06Harness,
        .desc = &g_GameDesc,
        .bot_ini = "replay/th06/bot.ini",
        .max_frames = 216000,
        .stages = m_Stages,
        .stage_count = ARRAY_SIZE(m_Stages),
        .scenes = m_Scenes,
        .scene_count = SCENE_COUNT,
        .expansions = m_Expansions,
        .expansion_count = ARRAY_SIZE(m_Expansions),
        .load = M_Load,
        .unlock = Progress_ClearAllStages,
        .tick = M_Tick,
        .sample = M_Sample,
        .save = M_Save,
        .unload = M_Unload,
        .replay = &m_ReplayHooks,
    };
    return Recorder_Main(&game, argc, argv);
}
