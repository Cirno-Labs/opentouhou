#include "replay/recorder.h"

#include "replay/recorder/steer.h"
#include "replay/th09/harness.h"
#include "th09/buttons.h"
#include "th09/game.h"
#include "th09/gui.h"
#include "th09/main.h"
#include "th09/replay.h"
#include "th09/scene.h"
#include "th09/scenes/title.h"
#include "th09/session.h"
#include "th09/settings.h"

#include "core/base/hook.h"
#include "core/base/utils.h"
#include "core/host.h"
#include "core/host/null.h"
#include "core/host/sdl/fonts.h"
#include "core/io/reader.h"
#include "core/io/writer.h"
#include "stg/random.h"
#include "stg/replay_files.h"

// Authors P1 story inputs through the real menus. P2 is always an empty
// sample; the game joins P1 into the system input and plays P2 by CPU.

static const char *const m_Stages[] = {
    "1", "2", "3", "4", "5", "6", "7", "8", "9",
};

static const char *const m_Scenes[SCENE_COUNT] = {
    [SCENE_TITLE] = "title",
    [SCENE_GAMEPLAY] = "gameplay",
    [SCENE_OPTIONS] = "options",
    [SCENE_SELECT] = "select",
    [SCENE_SCORES] = "scores",
    [SCENE_REPLAYS] = "replays",
    [SCENE_MUSIC_ROOM] = "music_room",
    [SCENE_ENDING] = "ending",
    [SCENE_GAME_OVER] = "game_over",
    [SCENE_PAUSE] = "pause",
    [SCENE_SCORE_ENTRY] = "score_entry",
};

static const RECORDER_VALUE m_Difficulties[] = {
    { "easy", 3 },
    { "normal", 0 },
    { "hard", 1 },
    { "lunatic", 2 },
};

// Positions in the story menu, which puts Aya and Medicine before Yuuka.
static const RECORDER_VALUE m_Characters[] = {
    { "reimu", 0 },    { "marisa", 1 }, { "sakuya", 2 },    { "youmu", 3 },
    { "reisen", 4 },   { "cirno", 5 },  { "lyrica", 6 },    { "mystia", 7 },
    { "tewi", 8 },     { "aya", 9 },    { "medicine", 10 }, { "yuuka", 11 },
    { "komachi", 12 }, { "eiki", 13 },
};

static const RECORDER_PARAM m_DifficultyParams[] = {
    { "difficulty", m_Difficulties, ARRAY_SIZE(m_Difficulties) },
};

static const RECORDER_PARAM m_CharacterParams[] = {
    { "character", m_Characters, ARRAY_SIZE(m_Characters) },
};

static const RECORDER_PARAM m_ExtraParams[] = { { .name = "character" } };

static const RECORDER_PARAM m_StartParams[] = {
    { .name = "character" },
    { .name = "difficulty" },
};

static const RECORDER_EXPANSION m_Expansions[] = {
    {
        .name = "title",
        .body = "wait until frame 120\nwait until scene title\n",
    },
    RECORDER_EXPANSION_OF(
        "difficulty", m_DifficultyParams,
        "wait until scene select\nwait 60\n"
        "tap down repeat $difficulty wait 18\n"
        "tap shoot wait 60\n"),
    RECORDER_EXPANSION_OF(
        "character", m_CharacterParams,
        "tap right repeat $character wait 18\n"
        "tap shoot\nwait until scene gameplay\n"),
    RECORDER_EXPANSION_OF(
        "start", m_StartParams,
        "title\ntap shoot wait 60\n"
        "difficulty $difficulty\ncharacter $character\n"),
    RECORDER_EXPANSION_OF(
        "extra", m_ExtraParams,
        "title\ntap down wait 18\ntap shoot wait 60\n"
        "tap shoot wait 60\ncharacter $character\n"),
    {
        .name = "cheat",
        .body = "title\ntap down repeat 3 wait 18\n"
                "tap shoot wait 80\n"
                "tap cheat repeat 3 wait 18\n"
                "tap unlock_end repeat 4 wait 18\n"
                "tap quit wait 18\ntap retry repeat 2 wait 18\n"
                "tap bomb wait 80\ntap up repeat 4 wait 18\n",
    },
    {
        .name = "continue",
        .body = "wait until scene game_over\nwait 30\n"
                "tap up wait 18\ntap shoot wait 30\n",
    },
    {
        .name = "finish",
        .body = "tap shoot until scene score_entry wait 28\n"
                "wait 60\ntap menu wait 40\n"
                "tap shoot wait 40\ntap right wait 18\n"
                "tap shoot wait 40\nwait until scene title\n",
    },
};

static bool m_Started;
static int32_t m_Setbacks;
static float m_LostLives;
static bool m_LossCounted;
static bool m_Tracking;
static int32_t m_Round;
static uint32_t m_RoundFrames;
static uint32_t m_InputBase;

static void M_OnGameStart(void *const arg, void *const data)
{
    START_STATE *const start = data;
    start->rng_seed = 0;
    start->date = 20000101;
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
    m_Setbacks = 0;
    m_LostLives = 0;
    m_LossCounted = false;
    m_Tracking = false;
    m_Round = 0;
    m_RoundFrames = 0;
    m_InputBase = 0;
    return OK;
}

static bool M_Tick(const void *const input)
{
    const bool running = g_GameDesc.tick(input);
    NullHost_EndTick();
    const float lost = g_Session->sides[SIDE_P1].lives_lost;
    if (lost < m_LostLives) {
        m_LostLives = lost;
        m_LossCounted = false;
    }
    const int32_t losses = (int32_t)(lost - m_LostLives);
    m_Setbacks += MAX(0, losses - (m_LossCounted ? 1 : 0));
    m_LossCounted |= losses > 0;
    const bool decided = Scene_IsOpen(SCENE_GAMEPLAY) && g_Gui->round.decided
        && g_Gui->round.winner == SIDE_P2;
    if (decided && !m_LossCounted) {
        m_Setbacks++;
        m_LossCounted = true;
    }
    if (!g_Gui->round.decided) {
        m_LossCounted = false;
    }
    m_LostLives = lost;
    // Recording appends across a lost subround, while Session_ResetRound
    // resets run.frames in the calc that still records its final input.
    const uint32_t frames = g_Session->run.frames;
    const int32_t round = g_Session->story.round;
    if (!Scene_IsOpen(SCENE_GAMEPLAY) || !g_Session->run.playing
        || g_Session->run.out_of_lives) {
        m_Tracking = false;
        m_InputBase = 0;
    } else if (!m_Tracking || round != m_Round) {
        m_Tracking = true;
        m_InputBase = 0;
    } else if (frames < m_RoundFrames) {
        m_InputBase += m_RoundFrames + 1;
    }
    m_RoundFrames = frames;
    m_Round = round;
    return running;
}

static RECORDER_STATE M_Sample(void)
{
    const bool cleared = Scene_IsOpen(SCENE_ENDING);
    return (RECORDER_STATE) {
        .playing = Scene_IsOpen(SCENE_GAMEPLAY) && g_Session->run.playing,
        .stage = g_Session->story.round,
        .ended = cleared || Scene_IsOpen(SCENE_GAME_OVER)
            || Scene_IsOpen(SCENE_SCORE_ENTRY),
        .setbacks = m_Setbacks,
        .score = {
            .values = {
                cleared ? 1 : 0,
                g_Session->story.round,
                g_Session->sides[SIDE_P1].score.value,
                g_Session->rank.clock_frames,
            },
            .count = 4,
        },
    };
}

static RESULT M_Save(
    const char *const path, const void *const inputs, const int32_t frames)
{
    FAIL_IF(g_Session->run.continued, "continued runs require save script");
    const char *const cache = "replay/th9_recorder.rpy";
    MUST(Replay_Save(cache, ""));
    size_t size = 0;
    const uint8_t *const data = ReplayFiles_Find(cache, &size);
    FAIL_IF(data == nullptr || size == 0, "recorded replay is empty");
    WRITER writer;
    MUST(Writer_OpenFile(&writer, path));
    Writer_WriteBytes(&writer, data, size);
    return Writer_Close(&writer);
}

static RESULT M_LoadReplay(
    const void *const data, const size_t size, ARENA *const arena,
    RECORDER_REPLAY *const out)
{
    READER reader;
    Reader_OpenBuffer(&reader, data, size, "rpy");
    REPLAY_FILE *rpy = nullptr;
    const RESULT loaded = Replay_Load(&reader, &rpy);
    Reader_Close(&reader);
    MUST(loaded);
    if (rpy->mode != SESSION_MODE_STORY && rpy->mode != SESSION_MODE_EXTRA) {
        Replay_Free(rpy);
        return FAIL("only story and Extra replay authoring is supported");
    }
    out->lives = -1;
    for (int32_t s = 0; s < RECORDER_STAGES_MAX; s++) {
        const REPLAY_ROUND *const round = rpy->rounds[s];
        if (round == nullptr) {
            continue;
        }
        const REPLAY_STREAM *const p1 = &round->streams[SIDE_P1];
        const REPLAY_STREAM *const p2 = &round->streams[SIDE_P2];
        const REPLAY_STREAM *const shared = &round->streams[SIDE_SHARED];
        if (out->lives < 0) {
            out->lives = p1->lives;
        }
        if (p1->cpu != 0 || p2->cpu == 0
            || p1->frame_count != shared->frame_count
            || p1->frame_count != p2->frame_count) {
            Replay_Free(rpy);
            return FAIL("replay needs aligned human P1 and CPU P2 streams");
        }
        uint32_t *const presses =
            Arena_AllocArrZ(arena, (size_t)p1->frame_count, sizeof(uint32_t));
        for (int32_t i = 0; i < p1->frame_count; i++) {
            presses[i] = p1->frames[i].buttons;
            if (i < shared->frame_count) {
                presses[i] |= shared->frames[i].buttons;
            }
            presses[i] &= ~(uint32_t)BUTTONS_MASK_menu;
        }
        out->stages[s] = (RECORDER_REPLAY_STAGE) {
            .present = true,
            .seed = p1->rng_seed,
            .presses = presses,
            .count = p1->frame_count,
        };
    }
    Replay_Free(rpy);
    return OK;
}

static RECORDER_STAGE_STATE M_SampleStage(void)
{
    return (RECORDER_STAGE_STATE) {
        .running = Scene_IsOpen(SCENE_GAMEPLAY) && g_Session->run.playing,
        .input_index = (int32_t)(m_InputBase + g_Session->run.frames),
        .seed = g_Session->run.rng_seed,
        .lives = (int32_t)g_Session->sides[SIDE_P1].lives,
        .out_of_lives = g_Session->run.out_of_lives,
        .cleared = Scene_IsOpen(SCENE_ENDING),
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

// TH09 has no pause retry hotkey. Leave through both real confirmations.
static RESULT M_Restart(RECORDER_SESSION *const session)
{
    const int32_t character = g_Session->run.characters[SIDE_P1];
    const int32_t difficulty = g_Session->run.difficulty;
    const int32_t mode = g_Session->run.mode;
    const int32_t health = g_Session->run.lives[SIDE_P1];
    const int32_t variant = g_Session->run.variants[SIDE_P1];
    const int32_t opponent_variant = g_Session->run.variants[SIDE_P2];
    for (int32_t i = 0; !Scene_IsOpen(SCENE_PAUSE); i++) {
        FAIL_IF(i >= 120, "the pause menu did not open");
        RecorderSession_Step(session, i % 2 == 0 ? BUTTONS_MASK_menu : 0);
    }
    RecorderSession_StepN(session, 0, 20);
    RecorderSession_Tap(session, BUTTONS_MASK_down, 2, 18);
    RecorderSession_Tap(session, BUTTONS_MASK_shoot, 2, 18);
    RecorderSession_Tap(session, BUTTONS_MASK_up, 2, 18);
    RecorderSession_Tap(session, BUTTONS_MASK_shoot, 2, 18);
    for (int32_t i = 0; !(Scene_IsOpen(SCENE_TITLE) && Title_IsIdle()); i++) {
        FAIL_IF(i >= 600, "quitting did not reach the title");
        RecorderSession_Step(session, 0);
    }
    RecorderSession_StepN(session, 0, 30);
    RecorderSession_Tap(session, BUTTONS_MASK_shoot, 2, 60);
    RecorderSession_Tap(
        session, BUTTONS_MASK_shoot | BUTTONS_MASK_focus, 2, 60);
    for (int32_t i = health; i < 10; i++) {
        RecorderSession_Tap(
            session, BUTTONS_MASK_focus | BUTTONS_MASK_left, 2, 18);
    }
    const uint32_t confirm = BUTTONS_MASK_shoot
        | (variant != 0 ? BUTTONS_MASK_focus : 0)
        | (opponent_variant != 0 ? BUTTONS_MASK_retry : 0);
    RecorderSession_Step(session, confirm);
    for (int32_t i = 0; !M_SampleStage().running; i++) {
        FAIL_IF(i >= 600, "the menus did not restart the run");
        RecorderSession_Step(session, 0);
    }
    FAIL_IF(
        g_Session->run.characters[SIDE_P1] != character
            || g_Session->run.difficulty != difficulty
            || g_Session->run.mode != mode
            || g_Session->run.lives[SIDE_P1] != health
            || g_Session->run.variants[SIDE_P1] != variant
            || g_Session->run.variants[SIDE_P2] != opponent_variant,
        "the menus restarted a different run");
    return OK;
}

static uint32_t M_Handover(const int32_t next)
{
    return BUTTONS_MASK_shoot | BUTTONS_MASK_skip;
}

static const RECORDER_REPLAY_HOOKS m_ReplayHooks = {
    .load = M_LoadReplay,
    .sample = M_SampleStage,
    .rng_seed = M_GetSeed,
    .rng_next = M_GetNextSeed,
    .restart = M_Restart,
    .handover = M_Handover,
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
        .program = "th09record",
        .input_schema = &g_InputSchema,
        .harness = &g_Th09Harness,
        .desc = &g_GameDesc,
        .bot_ini = "replay/th09/bot.ini",
        .max_frames = 400000,
        .stages = m_Stages,
        .stage_count = ARRAY_SIZE(m_Stages),
        .scenes = m_Scenes,
        .scene_count = SCENE_COUNT,
        .expansions = m_Expansions,
        .expansion_count = ARRAY_SIZE(m_Expansions),
        .load = M_Load,
        .tick = M_Tick,
        .sample = M_Sample,
        .save = M_Save,
        .unload = M_Unload,
        .replay = &m_ReplayHooks,
    };
    return Recorder_Main(&game, argc, argv);
}
