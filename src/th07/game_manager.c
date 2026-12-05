#include "th07/game_manager.h"

#include "th07/anm.h"
#include "th07/bullet.h"
#include "th07/buttons.h"
#include "th07/effect.h"
#include "th07/enemy.h"
#include "th07/game_time.h"
#include "th07/gui.h"
#include "th07/item.h"
#include "th07/player.h"
#include "th07/playfield.h"
#include "th07/progress.h"
#include "th07/replay.h"
#include "th07/saves.h"
#include "th07/scene.h"
#include "th07/screen_effect.h"
#include "th07/session.h"
#include "th07/settings.h"
#include "th07/sound.h"
#include "th07/stage.h"

#include "core/base/assert.h"
#include "core/base/log.h"
#include "core/base/memory.h"
#include "core/base/utils.h"
#include "core/io/writer.h"
#include "core/math/x87.h"
#include "stg/random.h"

#include <string.h>

static GAME_MANAGER m_GameManager;

const GAME_MANAGER *const g_GameManager = &m_GameManager;

#define M_CALC_PRIORITY 2

static CHAIN_ELEM m_CalcElem;

// Runs the player in its slot of the update chain, and applies what it
// asks of the bullets and items between its two steps.
static CHAIN_STATUS M_CalcPlayer(void *const arg)
{
    const PLAYER_RESULT result = Player_UpdateState();
    if (result.out_of_lives) {
        Session_SetOutOfLives(true);
    }
    if (result.collect_items) {
        Item_CollectAll();
    }
    if (result.drop_items) {
        Item_DropDeathItems(result.drop_pos, result.last_life);
    }
    if (result.clear_bullets) {
        Bullet_ClearAll();
    }
    Player_UpdateMove();
    return CHAIN_CONTINUE;
}

// Runs the items and the bullets in the bullets' slot of the update
// chain, clearing the bullets whenever the items ask for it.
static CHAIN_STATUS M_CalcBullets(void *const arg)
{
    while (Item_Update().clear_bullets) {
        const BULLET_DROPS drops = Bullet_ClearAllToItems();
        Item_SpawnDrops(drops.drops, drops.count);
    }
    const BULLET_DROPS drops = Bullet_Update();
    Item_SpawnDrops(drops.drops, drops.count);
    return CHAIN_CONTINUE;
}

// Draws the items between the lasers and the bullets.
static CHAIN_STATUS M_DrawBullets(void *const arg)
{
    Bullet_DrawLasers();
    Item_Draw();
    Bullet_DrawBullets();
    return CHAIN_CONTINUE;
}

// Writes the replay being played to path again if its score changed.
static void M_ResaveReplay(const char *const path)
{
    WRITER writer;
    Writer_OpenBuffer(&writer, &g_HeapAllocator, path);
    const bool saved =
        Result_Log(Replay_ResaveIfScoreChanged(&writer), LOG_LEVEL_WARNING);
    size_t size;
    uint8_t *const data = Writer_TakeBuffer(&writer, &size);
    Result_Ignore(Writer_Close(&writer));
    if (saved && size != 0) {
        Saves_PutReplayFile(path, data, size);
    } else if (data != nullptr) {
        Allocator_Free(&g_HeapAllocator, data, size);
    }
}

// Goes on from a stage whose dialogue ended: shows the whole score, then
// enters the score in practice and after Extra, shows the loading screen
// of the next stage, or ends the replay or the game.
static void M_EndStage(const GAME_MANAGER *const gm)
{
    Session_ShowScore();
    if (g_Session->run.in_practice) {
        Scene_Notify(SCENE_EVENT_ENTER_SCORE);
    } else if (g_Session->run.stage < STAGE_6) {
        if (g_Session->run.in_replay
            && !Replay_HasStage(g_Session->run.stage + 1)) {
            Scene_Notify(SCENE_EVENT_REPLAY_END);
            return;
        }
        Gui_ShowNextStage();
    } else if (!g_Session->run.in_replay) {
        if (g_Session->run.difficulty == DIFFICULTY_EXTRA) {
            Progress_MarkCleared(
                g_Session->run.shot_index, DIFFICULTY_EXTRA, false);
        }
        if (g_Session->run.difficulty >= DIFFICULTY_EXTRA) {
            Progress_CountClear();
        }
        Session_MarkCleared();
        Scene_Notify(
            g_Session->run.difficulty >= DIFFICULTY_EXTRA
                ? SCENE_EVENT_ENTER_SCORE
                : SCENE_EVENT_GAME_CLEAR);
    } else {
        // Only a Phantasm replay is saved again, as in the original.
        if (g_Session->run.stage == STAGE_PHANTASM) {
            M_ResaveReplay(gm->mode.replay_path);
        }
        Scene_Notify(SCENE_EVENT_REPLAY_END);
    }
}

// Runs the interface in its slot of the update chain: begins the next
// stage, opens the stage clear bonus and ends the stage as the dialogue
// asks.
static CHAIN_STATUS M_CalcGui(void *const arg)
{
    const GUI_RESULT result = Gui_Update();
    if (result.next_stage) {
        Scene_Notify(SCENE_EVENT_NEXT_STAGE);
    }
    if (result.stage_cleared) {
        Scene_Notify(SCENE_EVENT_STAGE_CLEAR);
    }
    if (result.stage_ended) {
        M_EndStage(&m_GameManager);
    }
    return CHAIN_CONTINUE;
}

static RESULT M_NewGame(GAME_MANAGER *const gm)
{
    // The original allocates a block of random size, then fills its
    // checksum keys.
    Random_U32InRange(0xffff);
    const int32_t cherry_offset = (int32_t)Random_U32InRange(100000) + 6543;
    for (int32_t i = 0; i < 29; i++) {
        Random_U32InRange(100000);
    }
    Session_StartGame(
        cherry_offset, (uint8_t)g_Settings->lives, g_Settings->slowdown);
    MUST(Player_Register(M_CalcPlayer), "player");
    if (!g_Session->run.in_replay) {
        Session_SetLives((float)g_Session->run.start_lives);
        Session_DrawChecksumKeys();
        Session_SetBombs((float)X87_Ftol(g_Player.shot_type.bombs));
    }
    Playfield_ResetArea();
    Session_SetPower(0.0f);
    Session_DrawChecksumKeys();
    Session_ResetScore();
    Progress_Save();
    Progress_LoadGameProgress();
    Session_ResetRank();
    Session_ResetStats();
    Session_SetUpCherry();
    if (g_Session->run.in_replay) {
        Session_SetScoreDisabled(false);
    } else if (!g_Session->run.score_disabled) {
        Progress_CountPlay();
    }
    return OK;
}

static RESULT M_Added(void *const arg)
{
    GAME_MANAGER *const gm = arg;
    Session_UpdateShotIndex();
    Progress_StartPlayTime();
    GameTime_Resume();
    if (!g_Session->run.stage_cleared) {
        MUST(M_NewGame(gm));
    } else {
        MUST(Player_Register(M_CalcPlayer), "player");
    }
    Session_StartStage();
    Progress_MarkStageReached();
    if (g_Session->run.in_practice && g_Session->run.stage != STAGE_1) {
        Session_SetPower(128.0f);
        Session_DrawChecksumKeys();
    }
    bool replay_failed = false;
    if (g_Session->run.in_replay) {
        Session_ResetRank();
        replay_failed = !Result_Log(
            Replay_Register(REPLAY_PLAY, gm->mode.replay_path),
            LOG_LEVEL_ERROR);
        // The draws count in generated, but the seed goes back.
        const uint16_t seed = g_Random->seed;
        Session_DrawChecksumKeys();
        Random_RestoreSeed(seed);
    }
    Session_SetRngSeed(g_Random->seed);
    MUST(Stage_Register(), "stage background");
    MUST(Bullet_Register(M_CalcBullets, M_DrawBullets), "bullets");
    Item_Reset();
    MUST(Enemy_Register(), "enemies");
    MUST(Enemy_Load(), "enemy scripts");
    MUST(Effect_Register(), "effects");
    MUST(Gui_Register(M_CalcGui), "interface");
    MUST(Gui_RegisterDraw(), "interface");
    if (!g_Session->run.in_replay) {
        Result_Ignore(Replay_Register(REPLAY_RECORD, "replay/th7_00.rpy"));
    }
    if (g_Session->run.stage == STAGE_6) {
        Sound_StopMusic();
    } else if (g_Stage->data.song_paths[0] != nullptr) {
        Sound_PlayMusic(g_Stage->data.song_paths[0]);
    }
    Session_SetOutOfLives(false);
    gm->mode.playing = true;
    if (!g_Session->run.stage_cleared) {
        Saves_ResetFrames();
    }
    Session_OpenStage();
    gm->mode.calc_dropped = false;
    // Keeps a stage that begins again with a replay that failed to load:
    // the original switches scenes at most twice in a frame.
    if (replay_failed && g_SceneStack->event != SCENE_EVENT_NEXT_STAGE
        && g_SceneStack->event != SCENE_EVENT_RETRY) {
        Scene_Notify(SCENE_EVENT_ABORT_GAME);
    }
    return OK;
}

static void M_Deleted(void *const arg)
{
    GAME_MANAGER *const gm = arg;
    Sound_StopMusic();
    Stage_Remove();
    Bullet_Remove();
    Player_Remove();
    Enemy_Remove();
    Enemy_Free();
    Effect_Remove();
    Gui_Remove();
    Gui_RemoveDraw();
    Replay_EndStage();
    Progress_StopPlayTime();
    gm->mode.playing = false;
    gm->mode.calc_dropped = false;
    gm->stage_frames = 0;
}

// Drops calcs of a slow replay so that it plays at the frame rate it was
// recorded at.
static bool M_DropsSlowPlayback(GAME_MANAGER *const gm)
{
    if (!g_Session->run.in_replay
        || g_ReplayPlayback->speed != REPLAY_SPEED_SLOW || Gui_IsMsgRunning()) {
        return false;
    }
    gm->mode.drop_frames++;
    const int16_t fps = g_ReplayPlayback->fps;
    const uint32_t frames = gm->mode.drop_frames;
    return (fps < 20 && frames % 3 != 0)
        || (fps >= 20 && fps < 30 && frames % 2 != 0)
        || (fps >= 30 && fps < 40 && frames % 3 == 0)
        || (fps >= 40 && fps < 50 && frames % 6 == 0);
}

// Returns whether the demo ended.
static bool M_RunDemo(GAME_MANAGER *const gm)
{
    if (Buttons_Pressed(BUTTONS_MASK_any)) {
        Scene_Notify(SCENE_EVENT_DONE);
    }
    gm->mode.demo_frames++;
    const int32_t fade = gm->mode.demo_fade_frame;
    if (gm->mode.demo_frames == fade) {
        ScreenEffect_FadeOut(120, 0);
        Sound_FadeOutMusic(3.0f);
    }
    if (gm->mode.demo_frames >= fade + 120) {
        Scene_Notify(SCENE_EVENT_DONE);
        return true;
    }
    return false;
}

// Drops calcs in slow mode, more of them the more bullets show.
static bool M_DropsSlowMode(GAME_MANAGER *const gm)
{
    gm->mode.calc_dropped = false;
    gm->mode.drop_frames++;
    const int32_t bullets = Bullet_Count();
    const uint32_t frames = gm->mode.drop_frames;
    if ((bullets >= 320 && frames % 3 == 0)
        || (bullets < 320 && bullets >= 224 && frames % 4 == 0)
        || (bullets < 224 && bullets >= 128 && frames % 5 == 0)) {
        gm->mode.calc_dropped = true;
        return true;
    }
    if (bullets < 128) {
        gm->mode.drop_frames = 0;
    }
    return false;
}

static CHAIN_STATUS M_Calc(void *const arg)
{
    GAME_MANAGER *const gm = arg;
    if (!g_Session->run.out_of_lives && !Scene_IsOpen(SCENE_PAUSE)
        && !g_Session->run.in_demo && !gm->mode.calc_dropped
        && Buttons_Pressed(BUTTONS_MASK_menu)) {
        Scene_Notify(SCENE_EVENT_PAUSE);
        Playfield_ResetArea();
        Replay_MarkPause();
        if (g_Session->run.stage != STAGE_6 || g_Gui->frames >= 300) {
            Sound_PauseMusic();
        }
        Sound_Queue(SOUND_PAUSE);
        // Retail behaviour is unchecked here: a replay that the player
        // pauses adds its time too.
        Progress_AddPlayTime();
    }
    Playfield_Update();
    if (M_DropsSlowPlayback(gm)) {
        return CHAIN_STOP;
    }
    if (g_Session->run.in_demo && M_RunDemo(gm)) {
        return CHAIN_STOP;
    }
    gm->mode.playing =
        !g_Session->run.out_of_lives && !Scene_IsOpen(SCENE_PAUSE);
    if (Scene_IsOpen(SCENE_PAUSE) || g_Session->run.out_of_lives) {
        return CHAIN_STOP;
    }
    Session_CountScore();
    if (g_Session->run.score_disabled && M_DropsSlowMode(gm)) {
        return CHAIN_STOP;
    }
    gm->stage_frames++;
    return CHAIN_CONTINUE;
}

void GameManager_Reset(void)
{
    memset(&m_GameManager, 0, sizeof(m_GameManager));
    Playfield_Reset();
}

RESULT GameManager_Register(void)
{
    Chain_InitElem(&m_CalcElem, M_Calc, &m_GameManager);
    m_CalcElem.added = M_Added;
    m_CalcElem.deleted = M_Deleted;
    m_GameManager.stage_frames = 0;
    return Chain_AddCalc(&m_CalcElem, M_CALC_PRIORITY);
}

void GameManager_Remove(void)
{
    Chain_Remove(&m_CalcElem);
    Session_EndScore();
}

void GameManager_SetReplay(const char *const path)
{
    const size_t size = strlen(path) + 1;
    ASSERT(size <= sizeof(m_GameManager.mode.replay_path));
    memcpy(m_GameManager.mode.replay_path, path, size);
}

void GameManager_StartDemo(const char *const path, const int32_t fade_frame)
{
    const size_t size = strlen(path) + 1;
    ASSERT(size <= sizeof(m_GameManager.mode.replay_path));
    memcpy(m_GameManager.mode.replay_path, path, size);
    m_GameManager.mode.demo_frames = 0;
    m_GameManager.mode.demo_fade_frame = fade_frame;
}
