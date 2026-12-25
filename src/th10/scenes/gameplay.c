#include "th10/scenes/gameplay.h"

#include "th10/anm.h"
#include "th10/ascii.h"
#include "th10/bomb.h"
#include "th10/bullet_pool.h"
#include "th10/buttons.h"
#include "th10/effect_pool.h"
#include "th10/enemy/ecl/file.h"
#include "th10/enemy/pool.h"
#include "th10/game_time.h"
#include "th10/gui.h"
#include "th10/hint.h"
#include "th10/item_pool.h"
#include "th10/laser_pool.h"
#include "th10/player.h"
#include "th10/progress.h"
#include "th10/replay.h"
#include "th10/scene.h"
#include "th10/screen_effect.h"
#include "th10/session.h"
#include "th10/sound.h"
#include "th10/spell_card.h"
#include "th10/stage.h"

#include "core/base/assert.h"
#include "core/base/log.h"

#include <string.h>

#define M_CALC_PRIORITY 10
#define M_MAIN_SUB "main"

// The calc from which faith drains, outside bosses.
#define M_FAITH_DECAY_FRAME 90
// The calc from which the pause opens.
#define M_PAUSE_FRAME 30
// The calc of a next stage on which the stage before it gives way.
#define M_SWITCH_FRAME 30
// The loading sprite of ascii.anm that a next stage, a retry or the
// title after a game shows until it runs, and where.
#define M_LOADING_SCRIPT 6
// Where a next stage shows it: low in the play area (0x00417C80, next
// mode 11).
static const VEC3 m_LoadingPos = { 224.0f, 416.0f, 0.0f };
// Where a retry or the title after a game shows it: at the bottom right
// of the screen, as the menus do (0x00417C80, next modes 4, 10 and 13).
static const VEC3 m_CornerLoadingPos = { 480.0f, 392.0f, 0.0f };

// front.anm's demo sign, which the interface shows over a demo.
#define M_DEMO_SIGN_SCRIPT 113
#define M_DEMO_SIGN_LAYER 15

// The calc at which a demo fades out to black, over M_DEMO_FADE_CALCS
// calcs at draw priority M_DEMO_FADE_PRIORITY, and the calc that ends it.
#define M_DEMO_FADE_CALC 2940
#define M_DEMO_FADE_CALCS 60
#define M_DEMO_FADE_PRIORITY 43
#define M_DEMO_END_CALC 3000

static GAMEPLAY m_Gameplay;
static ANM_ID m_DemoSign;

const GAMEPLAY *const g_Gameplay = &m_Gameplay;

// Sets up the counters of a new game: Extra plays on its difficulty, and
// the best entry of the shot's list on that difficulty is the high score.
// Outside replays, counts the play in the shot's record.
static void M_NewGame(void)
{
    if (g_Session->run.stage == STAGE_EXTRA) {
        Session_SetDifficulty(DIFFICULTY_EXTRA);
    }
    const int32_t character = g_Session->run.character;
    const int32_t shot_type = g_Session->run.shot_type;
    const SCORE_RECORD *const record = Progress_GetRecord(character, shot_type);
    const HIGH_SCORE *const best =
        &record->high_scores[g_Session->run.difficulty][0];
    Session_StartGame(best->score, best->continues);
    if (!g_Session->run.in_replay) {
        Progress_CountPlay(character, shot_type);
    }
}

// Loads the stage in its loading order: the game's counters, which a next
// stage keeps but for the high score that its score raises, the replay's
// recording or playback, the background, the effects, the bomb, the player,
// the bullets, the items, the lasers, the enemies, the spell card, the
// interface and its popups, the hints and the demo sign, then stops the
// title's music outside demos. A next stage keeps the player, the items,
// the lasers, the interface, its popups and the hints of the stage before,
// and loads the interface's files of the stage.
static RESULT M_StartStage(void)
{
    GameTime_Resume();
    const bool cleared = g_Session->run.stage_cleared;
    if (cleared) {
        Session_KeepHighScore();
    } else {
        M_NewGame();
    }
    Session_StartStage();
    if (g_Session->run.in_replay) {
        MUST(Replay_Register(REPLAY_PLAY, m_Gameplay.replay_path), "replay");
    } else {
        MUST(Replay_Register(REPLAY_RECORD, nullptr), "replay");
    }
    MUST(Stage_Load(g_Session->run.stage), "stage background");
    MUST(Stage_Register(), "stage background");
    MUST(EffectPool_Register(), "effects");
    MUST(Bomb_Register(), "bomb");
    if (!cleared) {
        MUST(Player_Register(), "player");
    }
    MUST(BulletPool_Register(), "bullets");
    if (!cleared) {
        MUST(ItemPool_Register(), "items");
        MUST(LaserPool_Register(), "lasers");
    }
    MUST(EnemyPool_Register(g_Session->run.stage), "enemies");
    MUST(SpellCard_Register(), "spell card");
    if (cleared) {
        MUST(Gui_LoadStage(), "interface");
    } else {
        MUST(Gui_Register(), "interface");
        MUST(Gui_RegisterDraw(), "interface");
        MUST(Gui_RegisterPopups(), "score popups");
        MUST(Hint_Register(), "hints");
    }
    if (g_Session->run.in_demo) {
        m_DemoSign = Anm_Spawn(
            ANM_SPAWN_PRIMARY_BACK, GUI_SLOT, M_DEMO_SIGN_SCRIPT,
            M_DEMO_SIGN_LAYER);
    } else {
        Sound_StopMusic();
    }
    FrameTimer_Reset(&m_Gameplay.timer);
    m_Gameplay.switching = cleared;
    return OK;
}

// Counts the hints' frames from 0, starts the stage's inputs and spawns the
// enemy that runs the stage's main subroutine at the origin.
static void M_SpawnMain(void)
{
    Hint_ResetFrames();
    Replay_StartStage();
    const ENEMY_SPAWN spawn = {};
    EnemyPool_Spawn(&spawn, EnemyEcl_FindSub(M_MAIN_SUB));
}

static void M_PlayMusic(void)
{
    const SESSION_STAGE_ROUTE *const route = Session_GetRoute();
    Sound_PlayMusic(route->music_paths[0]);
    Progress_MarkBgmHeard(route->bgm[0]);
}

// Ends a demo on a live wake button and at M_DEMO_END_CALC, after its
// fade out.
static void M_RunDemo(void)
{
    if ((g_Buttons->word & BUTTONS_MASK_wake) != 0) {
        Scene_Notify(SCENE_EVENT_DONE);
    }
    if (m_Gameplay.timer.current == M_DEMO_FADE_CALC) {
        ScreenEffect_FadeOut(M_DEMO_FADE_PRIORITY, M_DEMO_FADE_CALCS, 0);
    } else if (m_Gameplay.timer.current == M_DEMO_END_CALC) {
        Scene_Notify(SCENE_EVENT_DONE);
    }
}

// Runs the stage's first calc: sets the player up for the stage, which
// leaves it alive where it stands, spawns the enemy that runs the stage's
// main subroutine at the origin, shows the stage's captions, starts the
// stage's song and ends the loading sprite. A next stage instead starts
// the fade from the background before it and ends the spell card's
// caption, and the stage before it plays on until M_SWITCH_FRAME.
static void M_StartFirstCalc(void)
{
    if (m_Gameplay.switching) {
        Stage_BeginFade();
        Gui_EndCaption();
        return;
    }
    Player_StartStage();
    M_SpawnMain();
    Gui_StartStage();
    if (!g_Session->run.in_demo) {
        M_PlayMusic();
    }
    Ascii_StopLoadingSprite();
}

// Starts a next stage at M_SWITCH_FRAME, as the first calc starts any
// other: clears the bullets and the bullet.anm effects of the stage
// before, sets the player up for the stage, clears the enemies, the items
// and the lasers, spawns the main enemy, shows
// the stage's captions, starts the song, ends the loading sprite and
// counts the calcs from 0 again.
static void M_EndSwitch(void)
{
    m_Gameplay.switching = false;
    BulletPool_Reset();
    Player_StartStage();
    EnemyPool_Reset();
    ItemPool_Reset();
    LaserPool_Reset();
    M_SpawnMain();
    Gui_StartStage();
    M_PlayMusic();
    Ascii_StopLoadingSprite();
    FrameTimer_Set(&m_Gameplay.timer, 0);
}

static CHAIN_STATUS M_Update(void)
{
    if (g_Player->out_of_lives) {
        return CHAIN_STOP;
    }
    if (!Scene_IsOpen(SCENE_PAUSE) && !g_Session->run.in_demo
        && !m_Gameplay.switching && m_Gameplay.timer.current >= M_PAUSE_FRAME
        && Buttons_IsPressed(BUTTONS_MASK_menu)) {
        Scene_Notify(SCENE_EVENT_PAUSE);
    }
    if (Scene_IsOpen(SCENE_PAUSE)) {
        // The original's game calc climbs the score shown while paused,
        // and shows it (0x00417040).
        Gui_UpdateScore();
        Gui_StepScore(g_Gui->displayed_score);
        return CHAIN_STOP;
    }
    const int32_t frame = m_Gameplay.timer.current;
    if (frame == 0) {
        M_StartFirstCalc();
    } else if (m_Gameplay.switching && frame == M_SWITCH_FRAME) {
        M_EndSwitch();
    }
    Stage_FreeFaded();
    if (g_Session->run.in_demo) {
        M_RunDemo();
    }
    if (g_Session->run.in_replay && Replay_HasPlayedStage()) {
        Scene_Notify(SCENE_EVENT_DONE);
        return CHAIN_CONTINUE;
    }
    if (!g_Session->run.in_replay) {
        Progress_CountPlayFrame(
            g_Session->run.character, g_Session->run.shot_type);
    }
    Gui_UpdateScore();
    const float speed = GameTime_GetSpeed();
    // The faith holds while a boss is up or a dialogue runs (0x00418190).
    if (g_EnemyPool->bosses[0] == nullptr && !Gui_IsMsgRunning()
        && m_Gameplay.timer.current >= M_FAITH_DECAY_FRAME) {
        Session_DecayFaith(speed);
    }
    Hint_CountFrame();
    FrameTimer_Tick(&m_Gameplay.timer, speed);
    return CHAIN_CONTINUE;
}

// Writes the session up for the run that start describes: a demo plays
// its replay too.
static void M_Start(const SCENE_EVENT_START_ARGS *const start)
{
    Session_SetReplay(start->kind != SCENE_EVENT_START_GAME);
    Session_SetDemo(start->kind == SCENE_EVENT_START_DEMO);
    Session_SetStage(start->stage);
    const size_t size = strlen(start->replay_path) + 1;
    ASSERT(size <= sizeof(m_Gameplay.replay_path));
    memcpy(m_Gameplay.replay_path, start->replay_path, size);
}

// Removes the stage's modules. A cleared stage keeps those that the next
// stage goes on with: the replay, whose recording or playback goes on into
// it, the player, the items, which it clears, the lasers, the interface,
// its popups and the hints, and its background, which fades out as the
// next stage starts.
static void M_EndStage(void)
{
    const bool cleared = g_Session->run.stage_cleared;
    if (cleared) {
        Gui_EndStage();
    } else {
        Hint_Remove();
        Gui_RemovePopups();
        Gui_RemoveDraw();
        Gui_Remove();
    }
    SpellCard_Remove();
    EnemyPool_Remove();
    if (cleared) {
        ItemPool_Reset();
    } else {
        LaserPool_Remove();
        ItemPool_Remove();
    }
    BulletPool_Remove();
    if (!cleared) {
        Player_Remove();
        Stage_Remove();
    }
    Bomb_Remove();
    // A cleared run keeps its recording for the replay save after the
    // score entry.
    const SCENE_EVENT event = g_SceneStack->event;
    const bool to_score =
        event == SCENE_EVENT_GAME_CLEAR || event == SCENE_EVENT_ENTER_NAME;
    if (to_score && !g_Session->run.in_replay) {
        Replay_StopRecording();
    } else if (!cleared) {
        Replay_Discard();
    }
    Anm_Remove(&m_DemoSign);
}

// Starts the run of the start event's payload, or after a cleared stage
// the next stage of the run.
static RESULT M_Begin(const SCENE from)
{
    if (g_SceneStack->event != SCENE_EVENT_NEXT_STAGE) {
        Session_SetStageCleared(false);
        ASSERT(g_SceneStack->payload != nullptr);
        ASSERT(g_SceneStack->payload_size == sizeof(SCENE_EVENT_START_ARGS));
        m_Gameplay.start =
            *(const SCENE_EVENT_START_ARGS *)g_SceneStack->payload;
        M_Start(&m_Gameplay.start);
    }
    const RESULT started = M_StartStage();
    if (!IS_OK(started)) {
        Session_SetStageCleared(false);
        M_EndStage();
    }
    return started;
}

// Ends the stage, which a cleared one has moved on to the next stage
// already, and shows the loading sprite for that stage. Stops the music,
// but for a demo's: the title's music plays on, as the title does not
// restart it.
static void M_End(const SCENE to)
{
    const bool cleared = g_SceneStack->event == SCENE_EVENT_NEXT_STAGE;
    Session_SetStageCleared(cleared);
    M_EndStage();
    if (cleared) {
        Ascii_StartLoadingSprite(M_LOADING_SCRIPT, m_LoadingPos);
        // The original ends the stage in a calc of its own, before the next
        // stage's first, which runs what the stage keeps in their order:
        // the sprites, the loading sprite among them, the replay, which
        // plays or records one input, the background, the player, who
        // moves, and the primary sprites (0x0041FF80, 0x00417C80); here
        // both are one calc.
        Anm_UpdateSecondary();
        Replay_Step();
        Stage_Step();
        Player_Update();
        Anm_UpdatePrimary();
    }
    // The original's game shows it on its way to the title too, whose
    // calc runs it at once: the switch comes first in the calc there.
    if (to == SCENE_TITLE) {
        Ascii_StartLoadingSprite(M_LOADING_SCRIPT, m_CornerLoadingPos);
    }
    // And before a retry, which the original also starts in a calc of
    // its own after the one that ends the stage: the sprites run once
    // more, the loading sprite's first step among them.
    if (g_SceneStack->event == SCENE_EVENT_RETRY) {
        Ascii_StartLoadingSprite(M_LOADING_SCRIPT, m_CornerLoadingPos);
        Anm_UpdateSecondary();
        Anm_UpdatePrimary();
    }
    if (!g_Session->run.in_demo) {
        Sound_StopMusic();
    }
}

void Gameplay_Reset(void)
{
    memset(&m_Gameplay, 0, sizeof(m_Gameplay));
    m_DemoSign = 0;
}

const SCENE_STRATEGY g_SceneGameplay = {
    .begin = M_Begin,
    .update = M_Update,
    .end = M_End,
    .calc_priority = M_CALC_PRIORITY,
};
