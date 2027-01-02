#include "th11/scenes/gameplay.h"

#include "th11/anm.h"
#include "th11/ascii.h"
#include "th11/bomb.h"
#include "th11/bullet_pool.h"
#include "th11/buttons.h"
#include "th11/enemy/ecl/file.h"
#include "th11/enemy/pool.h"
#include "th11/frame_timer.h"
#include "th11/frame_timing.h"
#include "th11/game_time.h"
#include "th11/gui/state.h"
#include "th11/hint.h"
#include "th11/item_pool.h"
#include "th11/laser_pool.h"
#include "th11/loading.h"
#include "th11/player/character.h"
#include "th11/popup_pool.h"
#include "th11/progress.h"
#include "th11/render.h"
#include "th11/replay.h"
#include "th11/scene.h"
#include "th11/scenes/pause.h"
#include "th11/screen_effect.h"
#include "th11/session.h"
#include "th11/sound.h"
#include "th11/spell_card.h"
#include "th11/stage.h"

#include "core/base/assert.h"
#include "core/base/hook.h"
#include "core/base/log.h"
#include "core/base/utils.h"

#include <string.h>

// Names the calc chain priority that the stage runs at.
#define M_CALC_PRIORITY 10
// Names the calc on which a next stage begins, while the stage before it
// fades.
#define M_SWITCH_FRAME 30
// Names the interrupt that each load sends to the primary composite.
#define M_LOAD_INTERRUPT 2
// Names the calc from which the stage's audio state reads as playing.
#define M_AUDIO_FRAME 5
// Names the audio state of a stage that plays, which the pause menu saves
// and puts back.
#define M_AUDIO_STATE_PLAYING 2
// Names the stage script's sub that runs the whole stage.
#define M_MAIN_SUB "main"
// Names the stage script's ANM file that holds the portraits and the boss
// title.
#define M_PORTRAIT_ANM_FILE 2
// Names the buttons that end a demo.
#define M_DEMO_END_BUTTONS                                                     \
    (BUTTONS_MASK_shoot | BUTTONS_MASK_bomb | BUTTONS_MASK_menu                \
     | BUTTONS_MASK_confirm)
// Names the calc on which a demo starts to fade out.
#define M_DEMO_FADE_FRAME 3540
// Names how many calcs the demo's fade-out lasts.
#define M_DEMO_FADE_FRAMES 60
// Names the draw priority of the demo's fade-out.
#define M_DEMO_FADE_PRIORITY 57
// Names the calc on which a demo ends.
#define M_DEMO_END_FRAME 3600
// Names the calc from which the gauge follows the player's height.
#define M_GAUGE_FRAME 90

static GAMEPLAY m_Gameplay;
const GAMEPLAY *const g_Gameplay = &m_Gameplay;

// Marks that the pause menu holds the stage still.
static bool m_Paused;
// Tells the pause menu whether the stage plays live or plays a replay
// back.
static PAUSE_MODE m_Mode;
// Holds the audio state that the pause menu saves and puts back.
static int32_t m_AudioState;
// Tells the pause menu whether the run is a practice or a demo.
static uint32_t m_StageFlags;
// Lets the pause menu open once the stage has begun.
static uint32_t m_StateFlags;
// Holds the program's runtime flags, which the pause menu, the replay and
// the frame timing read. The scene sets none of them.
static uint32_t m_RuntimeFlags;
// Holds the input preferences that the replay reads. None is on, so the
// replay never focuses by itself.
static const uint32_t m_InputFlags;
// Keeps the configuration block that a recording saves and playback puts
// back.
static uint8_t m_Config[REPLAY_CONFIG_SIZE];
// Lends the bullet pool the player's hit tests and the spell card.
static BULLET_INPUT m_BulletInput;
// Lends the item pool the player's collect and attract boxes.
static ITEM_PLAYER m_ItemPlayer;
// Lends the laser pool the player's state and the interface's.
static LASER_INPUT m_LaserInput;
// Lends the special the player, the spell card and the enemy clears.
static BOMB_INPUT m_BombInput;

// Answers the dialogue's start by clearing the field, as the original's
// dialogue setup does. ECL instruction 0x152 clears it too.
static void M_StartMsg(void *const arg, void *const data)
{
    BulletPool_ClearAll();
    LaserPool_CancelAll();
    EnemyPool_KillAll();
}

static void M_ClearPlayer(void *const arg, void *const data)
{
    Player_ClearStage();
}

static void M_NextStage(void *const arg, void *const data)
{
    Scene_Notify(SCENE_EVENT_NEXT_STAGE);
}

// Opens the ending once the last stage's clear has faded out.
static void M_OpenEnding(void *const arg, void *const data)
{
    Scene_Notify(SCENE_EVENT_OPEN_ENDING);
}

// Holds the dialogue events that gameplay answers while a stage runs.
static const HOOK_SUBSCRIPTION m_Subscriptions[] = {
    { GUI_EVENT_MSG_START, M_StartMsg, nullptr },
    { GUI_EVENT_STAGE_CLEAR_PLAYER, M_ClearPlayer, nullptr },
    { GUI_EVENT_NEXT_STAGE, M_NextStage, nullptr },
    { GUI_EVENT_CLEAR_FINISHED, M_OpenEnding, nullptr },
};

static void M_SetPaused(const bool paused)
{
    m_Paused = paused;
    // A pause opened while a stage clear shows leaves the replay running until
    // the hold ends; M_Update pauses it then.
    if (!paused || !Gui_IsStageClearHeld()) {
        Replay_SetPaused(paused);
    }
}

static void M_SetAudioState(const int32_t state)
{
    m_AudioState = state;
}

static void M_Exit(const PAUSE_RESULT result)
{
    switch (result) {
    case PAUSE_RESULT_CONTINUE:
        // A continue starts the stage it ended on again, as a retry starts
        // the first one.
        Session_Continue();
        [[fallthrough]];
    case PAUSE_RESULT_RETRY:
    case PAUSE_RESULT_REPLAY_RETRY:
        Scene_NotifyWith(
            SCENE_EVENT_RETRY, &m_Gameplay.start, sizeof(m_Gameplay.start));
        break;
    case PAUSE_RESULT_TITLE:
    case PAUSE_RESULT_DEMO_RETURN:
        Scene_Notify(SCENE_EVENT_DONE);
        break;
    }
}

static void M_ClearFlags(const uint32_t mask)
{
    m_RuntimeFlags &= ~mask;
}

static void M_OpenReplayEnd(void)
{
    Result_Log(Pause_Open(PAUSE_ENTRY_REPLAY_END), LOG_LEVEL_WARNING);
}

static const PAUSE_GAME m_PauseGame = {
    .runtime_flags = &m_RuntimeFlags,
    .stage_flags = &m_StageFlags,
    .state_flags = &m_StateFlags,
    .mode = &m_Mode,
    .frames = &m_Gameplay.timer.current,
    .audio_state = &m_AudioState,
    .set_paused = M_SetPaused,
    .set_audio_state = M_SetAudioState,
    .exit = M_Exit,
};

static const REPLAY_GAME m_ReplayGame = {
    .flags = &m_RuntimeFlags,
    .config = m_Config,
    .input_flags = &m_InputFlags,
    .continue_menu = M_OpenReplayEnd,
};

static const FRAME_TIMING_GAME m_FrameTimingGame = {
    .flags = &m_RuntimeFlags,
    .clear_flags = M_ClearFlags,
};

static RESULT M_NewGame(void)
{
    MUST(Player_Register(), "player");
    const int32_t character = g_Session->run.character;
    const int32_t partner = g_Session->run.partner;
    const SCORE_RECORD *const record = Progress_GetRecord(character, partner);
    const HIGH_SCORE *const best =
        &record->high_scores[g_Session->run.difficulty][0];
    MUST(Session_StartGame(best->score, best->continues), "run counters");
    Player_StartGame();
    if (!g_Session->run.in_replay) {
        Progress_CountPlay(character, partner);
    }
    return OK;
}

static RESULT M_RegisterPools(void)
{
    const PLAYER *const player = g_Player;
    memset(&m_BulletInput, 0, sizeof(m_BulletInput));
    m_BulletInput.player_pos = &player->movement.pos;
    m_BulletInput.check_rectangle = Player_CheckRectangle;
    m_BulletInput.check_circle = Player_CheckCircle;
    m_BulletInput.spell_active = &g_SpellCard->active;
    m_BulletInput.spell_id = &g_SpellCard->card;
    MUST(BulletPool_Register(&m_BulletInput), "bullets");
    memset(&m_ItemPlayer, 0, sizeof(m_ItemPlayer));
    m_ItemPlayer.collect_min = &player->collect_min;
    m_ItemPlayer.collect_max = &player->collect_max;
    m_ItemPlayer.attract_min = &player->attract_min;
    m_ItemPlayer.attract_max = &player->attract_max;
    m_ItemPlayer.focused_min = &player->focused_min;
    m_ItemPlayer.focused_max = &player->focused_max;
    m_ItemPlayer.attraction_speed = player->sizes.item_speed;
    m_ItemPlayer.mode = &player->mode;
    MUST(ItemPool_Register(Player_GetMovement(), &m_ItemPlayer), "items");
    memset(&m_LaserInput, 0, sizeof(m_LaserInput));
    m_LaserInput.shots = Player_GetShots();
    m_LaserInput.player_pos = &player->movement.pos;
    m_LaserInput.player_half_size = &player->half_size;
    m_LaserInput.begin_collision = Player_BeginCollision;
    m_LaserInput.player_mode = &player->mode;
    m_LaserInput.player_flags = &player->flags;
    m_LaserInput.invulnerable_frames = &player->invulnerable_timer.current;
    MUST(LaserPool_Register(&m_LaserInput), "lasers");
    MUST(PopupPool_Register(&player->movement.pos), "score popups");
    return OK;
}

static RESULT M_RegisterBomb(void)
{
    memset(&m_BombInput, 0, sizeof(m_BombInput));
    m_BombInput.movement = Player_GetMovement();
    m_BombInput.shots = Player_GetShots();
    m_BombInput.player_flags = &g_Player->flags;
    m_BombInput.spell_active = &g_SpellCard->active;
    m_BombInput.player_mode = &g_Player->mode;
    m_BombInput.spell_age = &g_SpellCard->timer.current;
    m_BombInput.spell_id = &g_SpellCard->card;
    m_BombInput.set_player_flags = Player_SetFlags;
    m_BombInput.set_player_mode = Player_SetMode;
    m_BombInput.set_invulnerable_frames = Player_SetInvulnerableFrames;
    m_BombInput.lose_capture = SpellCard_LoseCapture;
    m_BombInput.count_bomb = EnemyPool_CountBomb;
    m_BombInput.clear_enemies_in_radius = EnemyPool_ClearCircle;
    m_BombInput.clear_enemies_with_retaliation =
        EnemyPool_ClearCircleWithRetaliation;
    m_BombInput.clear_enemies_in_band = EnemyPool_ClearBand;
    MUST(Bomb_Register(&m_BombInput), "special");
    return OK;
}

static RESULT M_StartStage(void)
{
    GameTime_Resume();
    // Each load, of a new game or of a next stage, starts by sending the
    // primary composite its interrupt and stepping it.
    Render_InterruptPrimary(M_LOAD_INTERRUPT);
    Render_StepPrimary();
    const bool cleared = g_Session->run.stage_cleared;
    if (cleared) {
        Session_KeepHighScore();
    } else {
        MUST(M_NewGame());
    }
    Session_StartStage();
    const bool in_replay = g_Session->run.in_replay;
    m_Mode = in_replay ? PAUSE_MODE_REPLAY : PAUSE_MODE_LIVE;
    m_StageFlags = (g_Session->run.practice ? PAUSE_STAGE_PRACTICE : 0)
        | (g_Session->run.in_demo ? PAUSE_STAGE_DEMO : 0);
    m_StateFlags = 0;
    const REPLAY_MODE mode = in_replay ? REPLAY_PLAY : REPLAY_RECORD;
    const char *const path = in_replay ? m_Gameplay.start.replay_path : nullptr;
    MUST(Replay_Register(mode, path, &m_ReplayGame, !cleared), "replay");
    MUST(Stage_Load(g_Session->run.stage), "stage background");
    MUST(Stage_Register(), "stage background");
    if (cleared) {
        MUST(Gui_LoadStage(), "interface");
    } else {
        MUST(Gui_Register(&g_Player->movement.pos), "interface");
        MUST(M_RegisterPools());
    }
    MUST(EnemyPool_Register(g_Session->run.stage), "enemies");
    Gui_SetEnemyAnmSlot(EnemyEcl_GetAnmSlot(M_PORTRAIT_ANM_FILE));
    Gui_SetReplayPractice(in_replay && g_Replay->practice);
    MUST(M_RegisterBomb());
    MUST(SpellCard_Register(&g_Player->movement.pos), "spell card");
    if (!cleared) {
        MUST(Pause_Register(&m_PauseGame), "pause menu");
        MUST(Hint_Register(&g_Player->movement.pos), "hints");
        MUST(Hook_SubscribeAll(m_Subscriptions, ARRAY_SIZE(m_Subscriptions)));
    }
    MUST(FrameTiming_SetGame(&m_FrameTimingGame), "frame timing");
    FrameTimer_Reset(&m_Gameplay.timer);
    m_Gameplay.switching = cleared;
    return OK;
}

static void M_PlayMusic(void)
{
    // The scene's start and the switch to a next stage stop the music
    // before they queue the stage's.
    Sound_StopMusic();
    const SESSION_STAGE_ROUTE *const route = Session_GetRoute();
    Sound_PlayMusic(route->music_paths[0]);
    Progress_MarkBgmHeard(route->bgm[0]);
}

// Starts the stage's actors as its first calc runs, or as the stage before
// it has given way.
static void M_BeginStage(void)
{
    // Also ends the effects on bullet.anm, which stay alive through a stage
    // clear until this reset.
    BulletPool_Reset();
    Player_StartStage();
    LaserPool_Reset();
    Session_StartClock();
    const bool first = !g_Session->run.stage_cleared;
    const RESULT started = Replay_StartStage(Player_GetMovement(), first);
    Result_Log(started, LOG_LEVEL_WARNING);
    const ENEMY_SPAWN spawn = {};
    EnemyPool_Spawn(&spawn, EnemyEcl_FindSub(M_MAIN_SUB));
    Replay_SetPaused(false);
    EnemyPool_SetEnabled(true);
    SpellCard_SetEnabled(true);
    BulletPool_SetEnabled(true);
    ItemPool_SetEnabled(true);
    LaserPool_SetEnabled(true);
    Hint_SetEnabled(true);
    const bool skip_logo = false;
    Gui_StartStage(skip_logo, first);
    Gui_SetEnabled(true);
    if (!g_Session->run.in_demo) {
        M_PlayMusic();
    }
    Ascii_StopLoadingSprite();
    m_StateFlags |= PAUSE_STATE_ALLOWED;
}

// Ends the demo at a button or after its last calc, with a fade before it.
static void M_RunDemo(void)
{
    if ((g_Buttons->word & M_DEMO_END_BUTTONS) != 0) {
        Scene_Notify(SCENE_EVENT_DONE);
    }
    if (m_Gameplay.timer.current == M_DEMO_FADE_FRAME) {
        ScreenEffect_FadeOut(M_DEMO_FADE_PRIORITY, M_DEMO_FADE_FRAMES, 0);
    } else if (m_Gameplay.timer.current == M_DEMO_END_FRAME) {
        Scene_Notify(SCENE_EVENT_DONE);
    }
}

static CHAIN_STATUS M_Update(void)
{
    // The stage before holds a next stage back while it shows its result.
    // The original checks this before its pause, so a pause opened during the
    // hold stops the game only once the hold ends.
    if (Gui_IsStageClearHeld()) {
        return CHAIN_CONTINUE;
    }
    // The original climbs the shown score before it returns on its pause
    // flag (0x10), so the score keeps climbing under the pause menu.
    if (m_Paused) {
        Replay_SetPaused(true);
        Gui_UpdateScore();
        return CHAIN_STOP;
    }
    // A first stage begins on its first calc. A next stage fades the stage
    // before it on its first calc, begins on its 30th, and counts its calcs
    // again from there.
    const int32_t frame = m_Gameplay.timer.current;
    if (frame == 0) {
        Gui_EndStageClear();
        Stage_SetEnabled(true);
        if (m_Gameplay.switching) {
            Stage_BeginFade();
            Gui_EndCaption();
        } else {
            M_BeginStage();
        }
    } else if (m_Gameplay.switching && frame == M_SWITCH_FRAME) {
        m_Gameplay.switching = false;
        M_BeginStage();
        FrameTimer_Set(&m_Gameplay.timer, 0);
    }
    if (m_Gameplay.timer.current == M_AUDIO_FRAME) {
        m_AudioState = M_AUDIO_STATE_PLAYING;
    }
    Stage_FreeFaded();
    if (g_Session->run.in_demo) {
        M_RunDemo();
    }
    if (!g_Session->run.in_replay) {
        Progress_CountPlayFrame(
            g_Session->run.character, g_Session->run.partner);
    }
    Gui_UpdateScore();
    const float speed = GameTime_GetSpeed();
    if (!Gui_IsMsgRunning() && m_Gameplay.timer.current >= M_GAUGE_FRAME) {
        Session_UpdateGauge(g_Player->movement.pos.y, speed);
    }
    Session_AdvanceClock();
    FrameTimer_Tick(&m_Gameplay.timer, speed);
    return CHAIN_CONTINUE;
}

static void M_Start(const SCENE_EVENT_START_ARGS *const start)
{
    Session_SetCharacter(start->character);
    Session_SetPartner(start->partner);
    Session_SetDifficulty(start->difficulty);
    Session_SetPractice(start->practice);
    Session_SetReplay(start->kind != SCENE_EVENT_START_GAME);
    Session_SetDemo(start->kind == SCENE_EVENT_START_DEMO);
    // A continue keeps the stage the run ended on.
    if (!g_Session->run.continuing) {
        Session_SetStage(start->stage);
    }
}

static void M_EndStage(void)
{
    const bool cleared = g_Session->run.stage_cleared;
    Result_Ignore(FrameTiming_SetGame(nullptr));
    if (cleared) {
        // The replay's frame rate stays hidden until the next stage begins.
        Replay_SetAuxiliaryEnabled(false);
        Gui_EndStage();
    } else {
        for (size_t i = 0; i < ARRAY_SIZE(m_Subscriptions); i++) {
            Hook_Unsubscribe(
                m_Subscriptions[i].event, m_Subscriptions[i].fn,
                m_Subscriptions[i].arg);
        }
        Hint_Remove();
        Pause_Remove();
    }
    SpellCard_Remove();
    Bomb_Remove();
    EnemyPool_Remove();
    if (cleared) {
        LaserPool_Reset();
        ItemPool_Reset();
    } else {
        PopupPool_Remove();
        LaserPool_Remove();
        ItemPool_Remove();
        BulletPool_Remove();
        Gui_Remove(false);
        Stage_Remove();
    }
    const SCENE_EVENT event = g_SceneStack->event;
    const bool to_score =
        event == SCENE_EVENT_OPEN_ENDING || event == SCENE_EVENT_ENTER_NAME;
    if (to_score && !g_Session->run.in_replay) {
        Replay_StopRecording();
    } else if (!cleared) {
        Replay_Discard();
    }
    if (!cleared) {
        Player_Remove();
    }
}

// The original loads each stage in a calc of its own, in which the
// secondary animations still run. After a clear, the replay, the player,
// the HUD and the primary animations of the stage before run too, in
// chain order. The calc's frame is drawn too, and drawing the overlay
// resets its tint, which a pause left on it.
static void M_RunLoadingCalc(void)
{
    const bool cleared = g_Session->run.stage_cleared;
    Render_ClearOverlayColor();
    Anm_UpdateSecondary();
    if (cleared) {
        Replay_Step();
        Player_Update();
        Gui_UpdateLoading();
        Anm_UpdatePrimary();
    } else {
        Gui_TickStageClear();
    }
}

static RESULT M_Begin(const SCENE from)
{
    ScreenEffect_Freeze(false);
    m_Paused = false;
    if (g_SceneStack->event != SCENE_EVENT_NEXT_STAGE) {
        Session_SetStageCleared(false);
        ASSERT(g_SceneStack->payload != nullptr);
        ASSERT(g_SceneStack->payload_size == sizeof(SCENE_EVENT_START_ARGS));
        m_Gameplay.start =
            *(const SCENE_EVENT_START_ARGS *)g_SceneStack->payload;
        M_Start(&m_Gameplay.start);
    }
    // A new game steps the primary animations before its load, so the
    // ones the load creates first step on the stage's frame 0.
    if (!g_Session->run.stage_cleared) {
        Anm_UpdatePrimary();
    }
    const RESULT started = M_StartStage();
    if (!IS_OK(started)) {
        Session_SetStageCleared(false);
        M_EndStage();
    } else {
        M_RunLoadingCalc();
    }
    return started;
}

static void M_End(const SCENE to)
{
    ScreenEffect_Freeze(true);
    const SCENE_EVENT event = g_SceneStack->event;
    const bool cleared = event == SCENE_EVENT_NEXT_STAGE;
    Session_SetStageCleared(cleared);
    M_EndStage();
    // The calc that loads the next stage still runs the stage before it.
    if (cleared) {
        Stage_Step();
    }
    // The scene's end shows the loading sprite for the stage that comes
    // next, and for the title.
    if (cleared || event == SCENE_EVENT_RETRY || to == SCENE_TITLE) {
        Loading_StartSprite();
    }
    if (!g_Session->run.in_demo) {
        Sound_StopMusic();
    }
}

void Gameplay_Reset(void)
{
    memset(&m_Gameplay, 0, sizeof(m_Gameplay));
}

const SCENE_STRATEGY g_SceneGameplay = {
    .begin = M_Begin,
    .update = M_Update,
    .end = M_End,
    .calc_priority = M_CALC_PRIORITY,
};
