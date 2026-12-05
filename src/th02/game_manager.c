#include "th02/game_manager.h"

#include "th02/assets/loaders/sprites.h"
#include "th02/audio.h"
#include "th02/background.h"
#include "th02/bomb.h"
#include "th02/bosses/boss.h"
#include "th02/bullets.h"
#include "th02/effects.h"
#include "th02/enemies.h"
#include "th02/heap.h"
#include "th02/hud.h"
#include "th02/items.h"
#include "th02/pillars.h"
#include "th02/player.h"
#include "th02/playfield.h"
#include "th02/session.h"
#include "th02/shots.h"
#include "th02/stage.h"
#include "th02/wait.h"

#include "core/base/assert.h"
#include "pc98/zun/math16.h"

#include <string.h>

// Each recorded demo holds 7000 input words and plays from frame 18 of
// its stage until live input or the closing fade.
#define DEMO_PLAY_COUNT (DEMO_INPUT_COUNT - 50)

typedef struct {
    const DEMO_RECORD *record;
    uint16_t frame;
    bool ending;
} DEMO;

typedef enum {
    STAGE_RUNNING,
    STAGE_INPUT,
    STAGE_PAUSED,
    STAGE_FRAME_WAIT,
    STAGE_EXTERNAL,
    STAGE_QUIT,
    STAGE_NEXT,
} STAGE_EVENT;

typedef enum {
    GAME_MANAGER_READY,
    GAME_MANAGER_MUSIC_FADE,
    GAME_MANAGER_PREPARE,
    GAME_MANAGER_STAGE,
    GAME_MANAGER_DONE,
    GAME_MANAGER_REVEAL,
    GAME_MANAGER_CONTINUE_COVER,
    GAME_MANAGER_CONTINUE_REVEAL,
} GAME_MANAGER_PHASE;

typedef enum {
    STAGE_TICK_BEGIN,
    STAGE_TICK_INPUT,
    STAGE_TICK_DEMO,
    STAGE_TICK_BOSS,
    STAGE_TICK_PAUSE,
    STAGE_TICK_FINISH,
    STAGE_TICK_WAIT,
    STAGE_TICK_ENTER,
    STAGE_TICK_EXIT,
} STAGE_TICK_PHASE;

typedef struct {
    STAGE_TICK_PHASE phase;
    STAGE_EVENT wait;
} STAGE_LOOP;

typedef struct {
    SESSION *session;
    const GAMEPLAY_ASSETS *source_assets;
    const STAGE_ASSETS *stage;
    const BOMB_ASSETS *bomb;
    bool fix_bomb_transition_overread;
    GAMEPLAY_ASSETS assets;
    STAGE_LOOP loop;
    DEMO demo;
    bool demo_fading;
    WAIT wait;
    GAME_MANAGER_PHASE phase;
    uint8_t bomb_tail[72];
    HUD_WIPE reveal;
    INPUT_SAMPLE dialogue_input;
} GAME_MANAGER;

#define CONTINUE_INVINCIBILITY_FRAMES 200

static GAME_MANAGER m_GameManager;
static FONTS_TRAM_LOADER m_Font;
static uint8_t m_BombSlack[BOMB_TAIL_SLACK];
static uint8_t m_BombTail[BOMB_TAIL_SIZE];
static const uint8_t m_NoSlack[BOMB_TAIL_SLACK];

static void M_DemoBegin(DEMO *const demo, const DEMO_RECORD *const record)
{
    memset(demo, 0, sizeof(*demo));
    demo->record = record;
}

static bool M_DemoRead(DEMO *const demo, uint16_t *const keys)
{
    if (!demo->ending) {
        ASSERT(demo->frame < DEMO_PLAY_COUNT);
        if (*keys == 0) {
            *keys = demo->record->keys[demo->frame++];
            if (demo->frame < DEMO_PLAY_COUNT) {
                return true;
            }
        }
        demo->ending = true;
    }
    *keys = 0;
    return false;
}

static bool M_DemoInput(void)
{
    if (m_GameManager.demo.record != nullptr) {
        if (!m_GameManager.demo_fading) {
            uint16_t keys = g_Stage->world.keys;
            const bool playing = M_DemoRead(&m_GameManager.demo, &keys);
            Stage_SetKeys(keys);
            if (playing) {
                return true;
            }
            m_GameManager.demo_fading = true;
            Wait_Fade(&m_GameManager.wait, PALETTE_BLACK_OUT, 10);
        }
        if (!Wait_Ready(&m_GameManager.wait, nullptr, 0)) {
            return false;
        }
        Stage_Quit();
        Audio_ResetEffects();
        return true;
    }
    return true;
}

static void M_BeginLoop(void)
{
    m_GameManager.loop.phase = STAGE_TICK_BEGIN;
    m_GameManager.loop.wait = STAGE_RUNNING;
    Background_ClearPageLines();
}

// Each tick phase returns STAGE_RUNNING to run the next phase in the same
// step, or the event that ends the step.
static STAGE_EVENT M_BeginTick(void)
{
    const SESSION *const session = m_GameManager.session;
    if (g_Stage->world.quit != 0) {
        Score_Commit();
        Stage_ClearQuit();
        return m_GameManager.loop.wait = STAGE_QUIT;
    }
    Audio_UpdateEffects();
    Stage_UpdateTitle(g_Stage->world.frame);
    Stage_UpdateMusicTitle();
    Background_BeginScroll();
    if (g_Stage->phase == STAGE_PHASE_FIGHT) {
        Boss_InvalidateFight(session->stage, session->reduce_effects);
    }
    if (g_Stage->world.midboss_active != 0) {
        Stage_SetMidbossActive(
            Boss_HasMidboss(session->stage)
            && Boss_InvalidateMidboss(session->stage));
    }
    Stage_InvalidateEnemies();
    Player_Invalidate(session->reduce_effects);
    Bullets_Invalidate();
    Pillars_Invalidate(g_Stage->world.frame);
    Items_Invalidate();
    Effects_InvalidateSparks();
    Bomb_Invalidate(m_GameManager.bomb);
    if (g_Background->page_scroll.row_changed != 0) {
        Enemies_Spawn(
            &m_GameManager.stage->data, g_PlayfieldPages->back,
            (int16_t)g_Background->page_scroll.rows,
            g_Stage->world.midboss_active);
        Background_ClearRowChange();
    }
    Effects_InvalidateWeather();
    Background_RepaintDirty();
    Stage_UpdateEffects();
    Draw_ChargerDisable();
    if ((uint16_t)g_Stage->world.midboss_row
        == g_Background->page_scroll.rows) {
        Stage_SetMidbossActive(true);
    }
    Background_AdvanceScroll();
    m_GameManager.loop.phase = STAGE_TICK_INPUT;
    return m_GameManager.loop.wait = STAGE_INPUT;
}

static STAGE_EVENT M_Control(void)
{
    const SESSION *const session = m_GameManager.session;
    if (!M_DemoInput()) {
        return m_GameManager.loop.wait = STAGE_EXTERNAL;
    }
    Player_Control(g_Stage->world.keys);
    uint8_t slowdown = g_Stage->world.slowdown;
    Bomb_Update(
        m_GameManager.bomb, &slowdown, session->reduce_effects,
        m_GameManager.bomb_tail, m_GameManager.fix_bomb_transition_overread);
    Stage_SetSlowdown(slowdown);
    Stage_UpdateEnemies(
        &m_GameManager.stage->data, &m_GameManager.assets.patterns,
        (uint8_t)session->rank);
    m_GameManager.loop.phase = STAGE_TICK_BOSS;
    return STAGE_RUNNING;
}

static STAGE_EVENT M_UpdateEntities(void)
{
    SESSION *const session = m_GameManager.session;
    if (g_Stage->phase == STAGE_PHASE_FIGHT) {
        const BOSS_RESULT result = Boss_Update(&m_GameManager.dialogue_input);
        if (result == BOSS_WAIT) {
            return m_GameManager.loop.wait = STAGE_EXTERNAL;
        }
        Stage_SetProgression((uint8_t)result);
    } else {
        Stage_SetProgression(0);
    }
    if (g_Stage->world.midboss_active != 0 && Boss_HasMidboss(session->stage)) {
        Boss_UpdateMidboss(
            &m_GameManager.assets.patterns, session->stage,
            (uint8_t)session->rank);
    }
    if (Player_Update(
            g_Stage->world.frame, session->reduce_effects,
            &m_GameManager.assets.patterns, session->start_bombs)) {
        Stage_Quit();
    }
    Items_Update(
        (uint8_t)session->rank, &m_GameManager.assets.patterns,
        &m_GameManager.assets.numbers);
    Pillars_Update(g_Stage->world.frame, &m_GameManager.assets.patterns);
    Bullets_Update(
        g_Stage->world.frame, &m_GameManager.assets.patterns,
        &m_GameManager.assets.bullets);
    Effects_UpdateSparks(&m_GameManager.assets.sparks);
    if ((g_Stage->world.keys & GAME_KEY_CANCEL) == 0) {
        m_GameManager.loop.phase = STAGE_TICK_FINISH;
        return STAGE_RUNNING;
    }
    m_GameManager.loop.phase = STAGE_TICK_PAUSE;
    return m_GameManager.loop.wait = STAGE_PAUSED;
}

static STAGE_EVENT M_FinishTick(void)
{
    Background_FinishScroll();
    if (g_Stage->world.slowdown == 1) {
        Wait_ResetFrame();
    }
    m_GameManager.loop.phase = STAGE_TICK_WAIT;
    return STAGE_RUNNING;
}

static STAGE_EVENT M_WaitTick(void)
{
    if (g_Stage->world.slowdown > g_WaitVSync->count1) {
        return m_GameManager.loop.wait = STAGE_FRAME_WAIT;
    }
    Wait_ResetFrame();
    Playfield_Flip();
    m_GameManager.loop.phase = STAGE_TICK_ENTER;
    return STAGE_RUNNING;
}

static STAGE_EVENT M_EnterBoss(void)
{
    SESSION *const session = m_GameManager.session;
    const BOSS_FIGHT fight = {
        .patterns = &m_GameManager.assets.patterns,
        .assets = &m_GameManager.assets.bosses,
        .session = session,
    };
    Stage_EnterBoss();
    if (g_Stage->phase == STAGE_PHASE_ENTER) {
        if (!Boss_BeginFight(&fight, &m_GameManager.dialogue_input)) {
            return m_GameManager.loop.wait = STAGE_EXTERNAL;
        }
        Stage_FightBoss();
        Stage_BeginBossTitle();
    }
    session->frame = (int32_t)((uint32_t)session->frame + 1u);
    Stage_AdvanceFrame();
    m_GameManager.loop.phase = STAGE_TICK_EXIT;
    return STAGE_RUNNING;
}

static STAGE_EVENT M_EndTick(void)
{
    const SESSION *const session = m_GameManager.session;
    Stage_LeaveBoss();
    if (g_Stage->phase == STAGE_PHASE_LEAVE) {
        if (!Boss_EndFight(&m_GameManager.dialogue_input)) {
            return m_GameManager.loop.wait = STAGE_EXTERNAL;
        }
        Stage_ClearBoss();
    }
    if (g_Stage->phase == STAGE_PHASE_DONE && g_Stage->world.quit == 0) {
        return m_GameManager.loop.wait = STAGE_NEXT;
    }
    Performance_Advance(g_Stage->world.frame);
    Score_Update(session->reduce_effects);
    m_GameManager.loop.phase = STAGE_TICK_BEGIN;
    return STAGE_RUNNING;
}

static STAGE_EVENT M_Step(const uint16_t keys)
{
    if (m_GameManager.loop.wait == STAGE_QUIT
        || m_GameManager.loop.wait == STAGE_NEXT) {
        return m_GameManager.loop.wait;
    }
    STAGE_EVENT event = STAGE_RUNNING;
    while (event == STAGE_RUNNING) {
        switch (m_GameManager.loop.phase) {
        case STAGE_TICK_BEGIN:
            event = M_BeginTick();
            break;
        case STAGE_TICK_INPUT:
            Stage_SetKeys(keys);
            m_GameManager.loop.phase = STAGE_TICK_DEMO;
            break;
        case STAGE_TICK_DEMO:
            event = M_Control();
            break;
        case STAGE_TICK_BOSS:
            event = M_UpdateEntities();
            break;
        case STAGE_TICK_PAUSE:
            event = STAGE_PAUSED;
            break;
        case STAGE_TICK_FINISH:
            event = M_FinishTick();
            break;
        case STAGE_TICK_WAIT:
            event = M_WaitTick();
            break;
        case STAGE_TICK_ENTER:
            event = M_EnterBoss();
            break;
        case STAGE_TICK_EXIT:
            event = M_EndTick();
            break;
        }
    }
    return event;
}

static void M_Stage(void)
{
    const STAGE_ASSETS *const stage = m_GameManager.stage;
    Palette_SetToneQuiet(100);
    Palette_Import(stage->background.tiles.palette);
    Palette_Show();
    Text_FillAttributes(4, 1, 51, 23, 0x05);
    Background_ShowStage();
    if (m_GameManager.session->demo_num == 0) {
        Audio_SwitchSong(
            (MUSIC_ID)(MUSIC_STAGE0 + m_GameManager.session->stage));
    }
    for (uint8_t page = 0; page < 2; page++) {
        Video_AccessPage(page);
        Draw_ChargerSetColor(11);
        Draw_BoxFill(g_DrawClip, 416, 0, 575, 399);
        Draw_ChargerDisable();
    }
    Hud_WipePlayfield();
    Video_ShowPage(1);
    Video_AccessPage(0);
    Playfield_ResetPages();
    Hud_BeginWipe(&m_GameManager.reveal, false);
    m_GameManager.phase = GAME_MANAGER_REVEAL;
}

static void M_FinishStageSetup(void)
{
    Items_BeginStage((uint8_t)m_GameManager.session->rank);
    Score_InitExtends();
    m_GameManager.phase = GAME_MANAGER_PREPARE;
}

static void M_BeginStage(
    const STAGE_ASSETS *const stage, const PATTERN_BANK *const patterns,
    const BOMB_ASSETS *const bomb)
{
    SESSION *const session = m_GameManager.session;
    ASSERT(session->stage < STAGE_COUNT);
    ASSERT(stage->stage == session->stage);
    ASSERT(stage->data.map_count >= 3);
    ASSERT(session->shot_type < SHOT_TYPE_COUNT);
    ASSERT(bomb->shot_type == session->shot_type);
    m_GameManager.stage = stage;
    m_GameManager.bomb = bomb;
    if (!m_GameManager.fix_bomb_transition_overread) {
        memcpy(m_GameManager.bomb_tail, m_BombTail, sizeof(m_BombTail));
    }
    m_GameManager.assets = *m_GameManager.source_assets;
    m_GameManager.assets.patterns = *patterns;
    m_GameManager.phase = GAME_MANAGER_MUSIC_FADE;
    Draw_ChargerDisable();
    ASSERT(
        g_DrawClip->left == 0 && g_DrawClip->top == 0
        && g_DrawClip->right == 639 && g_DrawClip->bottom == 399);
    Video_SetSplit(400, 0, 0);
    for (uint8_t page = 0; page < 2; page++) {
        Video_AccessPage(page);
        Video_Clear();
    }
    Video_AccessPage(0);
    Video_ShowPage(0);
    Text_Fill(' ', 0x05);
    Bomb_BeginStage();
    Random_Seed((uint32_t)session->frame);
    Shots_SetWeaponLevel(Hud_Put(
        g_Score, session->continues_used, (uint8_t)session->rank,
        g_Player->power));
    Hud_WipePlayfield();
    Background_DrawBackdrop(&m_GameManager.assets.backdrop);
    Effects_BeginStage(session->stage, session->reduce_effects);
    Bullets_BeginStage(session->rank);
    Audio_ResetEffects();
    Boss_BeginStage();
    Random_Fill();
    Palette_SetTone(100);
    Stage_Begin(
        &m_GameManager.assets.titles, session->stage, session->demo_num != 0,
        session->reduce_effects);
    Background_BeginStage(
        &stage->background.map, stage->data.map, stage->data.map_count,
        &stage->background.tiles);
    Player_BeginStage(session->shot_type);
    Enemies_BeginStage();
    Wait_Delay(&m_GameManager.wait, 100);
    if (session->demo_num != 0 || Audio_IsSongFaded()) {
        M_FinishStageSetup();
    }
}

static void M_ContinueReset(void)
{
    Player_BeginStage(m_GameManager.session->shot_type);
    Stage_ClearQuit();
    Player_BeginInvincibility(CONTINUE_INVINCIBILITY_FRAMES);
    Video_AccessPage(g_PlayfieldPages->front);
    Background_RepaintAll();
    Video_AccessPage(g_PlayfieldPages->back);
    Background_RepaintAll();
    Bullets_RemoveAll();
    Palette_SetTone(100);
    Hud_BeginWipe(&m_GameManager.reveal, false);
    m_GameManager.phase = GAME_MANAGER_CONTINUE_REVEAL;
}

static GAME_MANAGER_RESULT M_Result(void)
{
    if (m_GameManager.session->stage == STAGE_ENDING) {
        return GAME_MANAGER_ENDING;
    }
    if (m_GameManager.phase != GAME_MANAGER_DONE) {
        return GAME_MANAGER_RUNNING;
    }
    if (m_GameManager.session->demo_num != 0) {
        return GAME_MANAGER_DEMO_END;
    }
    return m_GameManager.loop.wait == STAGE_NEXT //
        ? GAME_MANAGER_CLEAR
        : GAME_MANAGER_GAME_OVER;
}

void GameManager_Init(const FONTS_TRAM_LOADER *const font)
{
    m_Font = *font;
    memset(m_BombSlack, 0, sizeof(m_BombSlack));
    memset(m_BombTail, 0, sizeof(m_BombTail));
}

void GameManager_Begin(
    SESSION *const session, const GAMEPLAY_ASSETS *const assets,
    const DEMO_RECORD *const demo, const int32_t highest_record,
    const bool fix_bomb_transition_overread)
{
    const bool demo_run = session->demo_num != 0;
    Sprites_BuildBombTail(
        &m_Font, demo_run, demo_run ? m_NoSlack : m_BombSlack, m_BombTail);
    if (demo_run) {
        Sprites_FillDemoBombSlack(&assets->patterns, m_BombSlack);
    }
    Heap_End();
    memset(&m_GameManager, 0, sizeof(m_GameManager));
    m_GameManager.session = session;
    m_GameManager.source_assets = assets;
    m_GameManager.fix_bomb_transition_overread = fix_bomb_transition_overread;
    Score_Init();
    Player_Init();
    Effects_InitSparks();
    Items_Init();
    Bullets_Init();
    Enemies_Init();
    Boss_InitFight();
    Stage_Init();
    SESSION_ENTRY entry;
    Session_EnterMain(session, &entry);
    Player_SetPower(entry.power);
    int32_t score_value = session->demo_num != 0 ? 0 : session->score;
    if (session->continues_used != 0) {
        score_value =
            session->continues_used >= 9 ? 9 : session->continues_used;
        Items_BeginSession(session->stage);
    }
    Score_InitHighest(highest_record);
    Score_BeginSession(score_value, entry.lives, entry.bombs);
    Performance_Init(entry.rank);
    if (session->demo_num != 0) {
        Player_SetPower(80);
        Performance_BeginDemo();
        M_DemoBegin(&m_GameManager.demo, demo);
    }
    Random_Reset();
}

void GameManager_BeginStage(
    const STAGE_ASSETS *const stage, const PATTERN_BANK *const patterns,
    const BOMB_ASSETS *const bomb)
{
    ASSERT(
        m_GameManager.phase == GAME_MANAGER_READY
        || (m_GameManager.phase == GAME_MANAGER_DONE
            && m_GameManager.loop.wait == STAGE_NEXT));
    if (m_GameManager.phase != GAME_MANAGER_READY) {
        ASSERT(g_Score->delta == 0);
    }
    if (m_GameManager.phase == GAME_MANAGER_READY) {
        Heap_Begin(
            m_GameManager.source_assets, bomb,
            m_GameManager.demo.record != nullptr);
    }
    Heap_LoadStage(stage, patterns);
    M_BeginStage(stage, patterns, bomb);
}

void GameManager_EndCredit(const bool resume)
{
    ASSERT(m_GameManager.phase == GAME_MANAGER_DONE);
    SESSION *const session = m_GameManager.session;
    if (session->score > session->highest_score) {
        session->highest_score = session->score;
    }
    Score_Continue((int8_t)session->start_lives, (int8_t)session->start_bombs);
    Player_SetPower(1);
    session->continues_used++;
    Score_Reset();
    Items_BeginSession(session->stage);
    Items_ResetOverflow();
    Palette_SetTone(100);
    Hud_WipePlayfield();
    if (!resume) {
        return;
    }
    Shots_SetWeaponLevel(Hud_Put(
        g_Score, session->continues_used, (uint8_t)session->rank,
        g_Player->power));
    Hud_BeginWipe(&m_GameManager.reveal, true);
    m_GameManager.phase = GAME_MANAGER_CONTINUE_COVER;
}

static GAME_MANAGER_RESULT M_Update(const INPUT_SAMPLE *const input)
{
    ASSERT(m_GameManager.phase != GAME_MANAGER_READY);
    if (m_GameManager.phase == GAME_MANAGER_DONE
        || m_GameManager.session->stage == STAGE_ENDING) {
        return M_Result();
    }
    m_GameManager.dialogue_input = *input;
    if (m_GameManager.phase == GAME_MANAGER_CONTINUE_COVER) {
        if (!Hud_UpdateWipe(&m_GameManager.reveal)) {
            return GAME_MANAGER_RUNNING;
        }
        M_ContinueReset();
        return GAME_MANAGER_RUNNING;
    }
    if (m_GameManager.phase == GAME_MANAGER_CONTINUE_REVEAL) {
        if (!Hud_UpdateWipe(&m_GameManager.reveal)) {
            return GAME_MANAGER_RUNNING;
        }
        M_BeginLoop();
        m_GameManager.phase = GAME_MANAGER_STAGE;
    }
    if (m_GameManager.phase == GAME_MANAGER_MUSIC_FADE) {
        if (!Audio_IsSongFaded()) {
            return GAME_MANAGER_RUNNING;
        }
        M_FinishStageSetup();
    }
    if (m_GameManager.phase == GAME_MANAGER_PREPARE) {
        if (!Wait_Ready(&m_GameManager.wait, nullptr, 0)) {
            return GAME_MANAGER_RUNNING;
        }
        M_Stage();
    }
    if (m_GameManager.phase == GAME_MANAGER_REVEAL) {
        if (!Hud_UpdateWipe(&m_GameManager.reveal)) {
            return GAME_MANAGER_RUNNING;
        }
        Stage_RevealTitle();
        M_BeginLoop();
        m_GameManager.phase = GAME_MANAGER_STAGE;
    }
    const uint16_t keys = Input_Sense(input);
    STAGE_EVENT event = M_Step(keys);
    while (event == STAGE_INPUT) {
        event = M_Step(keys);
    }
    if (event == STAGE_QUIT || event == STAGE_NEXT) {
        m_GameManager.phase = GAME_MANAGER_DONE;
    }
    return M_Result();
}

GAME_MANAGER_EVENTS GameManager_Update(const INPUT_SAMPLE *const input)
{
    const GAME_MANAGER_RESULT result = M_Update(input);
    const bool paused = m_GameManager.loop.wait == STAGE_PAUSED;
    return (GAME_MANAGER_EVENTS) {
        .result = result,
        .paused = paused,
        .keys = paused ? g_Stage->world.keys : 0,
    };
}

GAME_MANAGER_RESULT GameManager_GetResult(void)
{
    return M_Result();
}

bool GameManager_IsPaused(void)
{
    return m_GameManager.loop.wait == STAGE_PAUSED;
}

void GameManager_Resume(const bool quit, const uint16_t keys)
{
    ASSERT(m_GameManager.loop.wait == STAGE_PAUSED);
    Stage_SetKeys(keys);
    if (quit) {
        Stage_Quit();
    }
    m_GameManager.loop.phase = STAGE_TICK_FINISH;
    m_GameManager.loop.wait = STAGE_RUNNING;
}

void GameManager_End(void)
{
    Heap_End();
    memset(&m_GameManager, 0, sizeof(m_GameManager));
}
