#include "th02/gameplay.h"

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
#include "th02/score.h"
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
    GAMEPLAY_READY,
    GAMEPLAY_MUSIC_FADE,
    GAMEPLAY_PREPARE,
    GAMEPLAY_STAGE,
    GAMEPLAY_DONE,
    GAMEPLAY_REVEAL,
    GAMEPLAY_CONTINUE_COVER,
    GAMEPLAY_CONTINUE_REVEAL,
} GAMEPLAY_PHASE;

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

// Says which steps of the stage frame run.
typedef struct {
    bool enemy_updates; // until the boss fight
    bool after_tile_effect; // the weather; stage 4's stops at its boss
} STAGE_FLOW;

typedef struct {
    const GAMEPLAY_ASSETS *source_assets;
    const STAGE_ASSETS *stage;
    const BOMB_ASSETS *bomb;
    bool fix_bomb_transition_overread;
    GAMEPLAY_ASSETS assets;
    STAGE_LOOP loop;
    STAGE_FLOW flow;
    DEMO demo;
    bool demo_fading;
    WAIT wait;
    GAMEPLAY_PHASE phase;
    uint8_t bomb_tail[72];
    HUD_WIPE reveal;
    INPUT_SAMPLE dialogue_input;
} GAMEPLAY;

#define CONTINUE_INVINCIBILITY_FRAMES 200

static GAMEPLAY m_Gameplay;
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
    if (m_Gameplay.demo.record != nullptr) {
        if (!m_Gameplay.demo_fading) {
            uint16_t keys = g_Stage->world.keys;
            const bool playing = M_DemoRead(&m_Gameplay.demo, &keys);
            Stage_SetKeys(keys);
            if (playing) {
                return true;
            }
            m_Gameplay.demo_fading = true;
            Wait_Fade(&m_Gameplay.wait, PALETTE_BLACK_OUT, 10);
        }
        if (!Wait_Ready(&m_Gameplay.wait, false, 0)) {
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
    m_Gameplay.loop.phase = STAGE_TICK_BEGIN;
    m_Gameplay.loop.wait = STAGE_RUNNING;
    Background_ClearPageLines();
}

// Each tick phase returns STAGE_RUNNING to run the next phase in the same
// step, or the event that ends the step.
static STAGE_EVENT M_BeginTick(void)
{
    const SESSION *const session = g_Session;
    if (g_Stage->world.quit != 0) {
        Score_Commit();
        Stage_ClearQuit();
        return m_Gameplay.loop.wait = STAGE_QUIT;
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
    if (m_Gameplay.flow.enemy_updates) {
        Enemies_Invalidate();
    }
    Player_Invalidate(session->reduce_effects);
    Bullets_Invalidate();
    Pillars_Invalidate(g_Stage->world.frame);
    Items_Invalidate();
    Effects_InvalidateSparks();
    Bomb_Invalidate(m_Gameplay.bomb);
    if (g_Background->page_scroll.row_changed != 0) {
        Enemies_Spawn(
            &m_Gameplay.stage->data, g_PlayfieldPages->back,
            (int16_t)g_Background->page_scroll.rows,
            g_Stage->world.midboss_active);
        Background_ClearRowChange();
    }
    Effects_InvalidateWeather();
    Background_RepaintDirty();
    if (m_Gameplay.flow.after_tile_effect) {
        uint8_t slowdown = g_Stage->world.slowdown;
        Effects_UpdateWeather(
            g_Stage->index, g_Stage->reduce_effects, &slowdown);
        Stage_SetSlowdown(slowdown);
    }
    Draw_ChargerDisable();
    if ((uint16_t)g_Stage->world.midboss_row
        == g_Background->page_scroll.rows) {
        Stage_SetMidbossActive(true);
    }
    Background_AdvanceScroll();
    m_Gameplay.loop.phase = STAGE_TICK_INPUT;
    return m_Gameplay.loop.wait = STAGE_INPUT;
}

static STAGE_EVENT M_Control(void)
{
    const SESSION *const session = g_Session;
    if (!M_DemoInput()) {
        return m_Gameplay.loop.wait = STAGE_EXTERNAL;
    }
    Player_Control(g_Stage->world.keys);
    uint8_t slowdown = g_Stage->world.slowdown;
    if (Bomb_Update(
            m_Gameplay.bomb, &slowdown, session->reduce_effects,
            m_Gameplay.bomb_tail, m_Gameplay.fix_bomb_transition_overread)) {
        Player_EndBomb();
    }
    Stage_SetSlowdown(slowdown);
    if (m_Gameplay.flow.enemy_updates) {
        Enemies_Update(
            g_Background->page_scroll.moved, &m_Gameplay.stage->data,
            &m_Gameplay.assets.patterns, g_Stage->world.frame,
            (uint8_t)session->difficulty, 1);
    }
    m_Gameplay.loop.phase = STAGE_TICK_BOSS;
    return STAGE_RUNNING;
}

static STAGE_EVENT M_UpdateEntities(void)
{
    const SESSION *const session = g_Session;
    if (g_Stage->phase == STAGE_PHASE_FIGHT) {
        const BOSS_RESULT result = Boss_Update(&m_Gameplay.dialogue_input);
        if (result == BOSS_WAIT) {
            return m_Gameplay.loop.wait = STAGE_EXTERNAL;
        }
        Stage_SetProgression((uint8_t)result);
    } else {
        Stage_SetProgression(0);
    }
    if (g_Stage->world.midboss_active != 0 && Boss_HasMidboss(session->stage)) {
        Boss_UpdateMidboss(
            &m_Gameplay.assets.patterns, session->stage,
            (uint8_t)session->difficulty);
    }
    const PLAYER_RESULT player = Player_Update(
        g_Stage->world.frame, session->reduce_effects,
        &m_Gameplay.assets.patterns, session->start_bombs);
    if (player.drop_items) {
        Items_Drop(player.drop_pos.x, player.drop_pos.y, player.last_life);
    }
    if (player.game_over) {
        Stage_Quit();
    }
    Items_Update(
        (uint8_t)session->difficulty, &m_Gameplay.assets.patterns,
        &m_Gameplay.assets.numbers);
    Pillars_Update(g_Stage->world.frame, &m_Gameplay.assets.patterns);
    Bullets_Update(
        g_Stage->world.frame, &m_Gameplay.assets.patterns,
        &m_Gameplay.assets.bullets);
    Effects_UpdateSparks(&m_Gameplay.assets.sparks);
    if ((g_Stage->world.keys & GAME_KEY_CANCEL) == 0) {
        m_Gameplay.loop.phase = STAGE_TICK_FINISH;
        return STAGE_RUNNING;
    }
    m_Gameplay.loop.phase = STAGE_TICK_PAUSE;
    return m_Gameplay.loop.wait = STAGE_PAUSED;
}

static STAGE_EVENT M_FinishTick(void)
{
    Background_FinishScroll();
    if (g_Stage->world.slowdown == 1) {
        Wait_ResetFrame();
    }
    m_Gameplay.loop.phase = STAGE_TICK_WAIT;
    return STAGE_RUNNING;
}

static STAGE_EVENT M_WaitTick(void)
{
    if (g_Stage->world.slowdown > g_WaitVSync->count1) {
        return m_Gameplay.loop.wait = STAGE_FRAME_WAIT;
    }
    Wait_ResetFrame();
    Playfield_Flip();
    m_Gameplay.loop.phase = STAGE_TICK_ENTER;
    return STAGE_RUNNING;
}

static STAGE_EVENT M_EnterBoss(void)
{
    const BOSS_FIGHT fight = {
        .patterns = &m_Gameplay.assets.patterns,
        .assets = &m_Gameplay.assets.bosses,
    };
    if (Stage_EnterBoss() && g_Stage->index == STAGE_4) {
        m_Gameplay.flow.after_tile_effect = false;
    }
    if (g_Stage->phase == STAGE_PHASE_ENTER) {
        if (!Boss_BeginFight(&fight, &m_Gameplay.dialogue_input)) {
            return m_Gameplay.loop.wait = STAGE_EXTERNAL;
        }
        Stage_FightBoss();
        m_Gameplay.flow.enemy_updates = false;
        Stage_BeginBossTitle();
    }
    Session_AdvanceFrame();
    Stage_AdvanceFrame();
    m_Gameplay.loop.phase = STAGE_TICK_EXIT;
    return STAGE_RUNNING;
}

static STAGE_EVENT M_EndTick(void)
{
    const SESSION *const session = g_Session;
    Stage_LeaveBoss();
    if (g_Stage->phase == STAGE_PHASE_LEAVE) {
        if (!Boss_EndFight(&m_Gameplay.dialogue_input)) {
            return m_Gameplay.loop.wait = STAGE_EXTERNAL;
        }
        Stage_ClearBoss();
    }
    if (g_Stage->phase == STAGE_PHASE_DONE && g_Stage->world.quit == 0) {
        return m_Gameplay.loop.wait = STAGE_NEXT;
    }
    Performance_Advance(g_Stage->world.frame);
    Score_Update(session->reduce_effects);
    m_Gameplay.loop.phase = STAGE_TICK_BEGIN;
    return STAGE_RUNNING;
}

static STAGE_EVENT M_Step(const uint16_t keys)
{
    if (m_Gameplay.loop.wait == STAGE_QUIT
        || m_Gameplay.loop.wait == STAGE_NEXT) {
        return m_Gameplay.loop.wait;
    }
    STAGE_EVENT event = STAGE_RUNNING;
    while (event == STAGE_RUNNING) {
        switch (m_Gameplay.loop.phase) {
        case STAGE_TICK_BEGIN:
            event = M_BeginTick();
            break;
        case STAGE_TICK_INPUT:
            Stage_SetKeys(keys);
            m_Gameplay.loop.phase = STAGE_TICK_DEMO;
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
    const STAGE_ASSETS *const stage = m_Gameplay.stage;
    Palette_SetToneQuiet(100);
    Palette_Import(stage->background.tiles.palette);
    Palette_Show();
    Text_FillAttributes(4, 1, 51, 23, 0x05);
    Background_ShowStage();
    if (g_Session->demo_num == 0) {
        Audio_SwitchSong((MUSIC_ID)(MUSIC_STAGE0 + g_Session->stage));
    }
    for (uint8_t page = 0; page < 2; page++) {
        Video_AccessPage(page);
        Draw_ChargerSetColor(11);
        Draw_BoxFill(g_DrawClip, 416, 0, 575, 399, 11);
        Draw_ChargerDisable();
    }
    Hud_WipePlayfield();
    Video_ShowPage(1);
    Video_AccessPage(0);
    Playfield_ResetPages();
    Hud_BeginWipe(&m_Gameplay.reveal, false);
    m_Gameplay.phase = GAMEPLAY_REVEAL;
}

static void M_FinishStageSetup(void)
{
    Items_BeginStage((uint8_t)g_Session->difficulty);
    Score_InitExtends();
    m_Gameplay.phase = GAMEPLAY_PREPARE;
}

static void M_BeginStage(
    const STAGE_ASSETS *const stage, const PATTERN_BANK *const patterns,
    const BOMB_ASSETS *const bomb)
{
    const SESSION *const session = g_Session;
    ASSERT(session->stage < STAGE_COUNT);
    ASSERT(stage->stage == session->stage);
    ASSERT(stage->data.map_count >= 3);
    ASSERT(session->shot_type < SHOT_TYPE_COUNT);
    ASSERT(bomb->shot_type == session->shot_type);
    m_Gameplay.stage = stage;
    m_Gameplay.bomb = bomb;
    if (!m_Gameplay.fix_bomb_transition_overread) {
        memcpy(m_Gameplay.bomb_tail, m_BombTail, sizeof(m_BombTail));
    }
    m_Gameplay.assets = *m_Gameplay.source_assets;
    m_Gameplay.assets.patterns = *patterns;
    m_Gameplay.phase = GAMEPLAY_MUSIC_FADE;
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
    Score_Put();
    Shots_SetWeaponLevel(Hud_Put(
        session->continues_used, g_Score->highest_continues,
        (uint8_t)session->difficulty, g_Player->power));
    Hud_WipePlayfield();
    Background_DrawBackdrop(&m_Gameplay.assets.backdrop);
    Effects_BeginStage(session->stage, session->reduce_effects);
    Bullets_BeginStage(session->difficulty);
    Audio_ResetEffects();
    Boss_BeginStage();
    Random_Fill();
    Palette_SetTone(100);
    Stage_Begin(
        &m_Gameplay.assets.titles, session->stage, session->demo_num != 0,
        session->reduce_effects);
    m_Gameplay.flow.enemy_updates = true;
    m_Gameplay.flow.after_tile_effect = session->stage < STAGE_4
        || (session->stage == STAGE_4 && !session->reduce_effects);
    Background_BeginStage(
        &stage->background.map, stage->data.map, stage->data.map_count,
        &stage->background.tiles);
    Player_BeginStage(session->shot_type);
    Enemies_BeginStage();
    Wait_Delay(&m_Gameplay.wait, 100);
    if (session->demo_num != 0 || Audio_IsSongFaded()) {
        M_FinishStageSetup();
    }
}

static void M_ContinueReset(void)
{
    Player_BeginStage(g_Session->shot_type);
    Stage_ClearQuit();
    Player_BeginInvincibility(CONTINUE_INVINCIBILITY_FRAMES);
    Video_AccessPage(g_PlayfieldPages->front);
    Background_RepaintAll();
    Video_AccessPage(g_PlayfieldPages->back);
    Background_RepaintAll();
    Bullets_RemoveAll();
    Palette_SetTone(100);
    Hud_BeginWipe(&m_Gameplay.reveal, false);
    m_Gameplay.phase = GAMEPLAY_CONTINUE_REVEAL;
}

static GAMEPLAY_RESULT M_Result(void)
{
    if (g_Session->stage == STAGE_ENDING) {
        return GAMEPLAY_ENDING;
    }
    if (m_Gameplay.phase != GAMEPLAY_DONE) {
        return GAMEPLAY_RUNNING;
    }
    if (g_Session->demo_num != 0) {
        return GAMEPLAY_DEMO_END;
    }
    return m_Gameplay.loop.wait == STAGE_NEXT //
        ? GAMEPLAY_CLEAR
        : GAMEPLAY_GAME_OVER;
}

void Gameplay_Init(const FONTS_TRAM_LOADER *const font)
{
    m_Font = *font;
    memset(m_BombSlack, 0, sizeof(m_BombSlack));
    memset(m_BombTail, 0, sizeof(m_BombTail));
}

void Gameplay_Begin(
    const GAMEPLAY_ASSETS *const assets, const DEMO_RECORD *const demo,
    const int32_t high_score, const bool fix_bomb_transition_overread)
{
    const SESSION *const session = g_Session;
    const bool demo_run = session->demo_num != 0;
    Sprites_BuildBombTail(
        &m_Font, demo_run, demo_run ? m_NoSlack : m_BombSlack, m_BombTail);
    if (demo_run) {
        Sprites_FillDemoBombSlack(&assets->patterns, m_BombSlack);
    }
    Heap_End();
    memset(&m_Gameplay, 0, sizeof(m_Gameplay));
    m_Gameplay.source_assets = assets;
    m_Gameplay.fix_bomb_transition_overread = fix_bomb_transition_overread;
    Score_Init();
    Player_Init();
    Effects_InitSparks();
    Items_Init();
    Bullets_Init();
    Enemies_Init();
    Boss_InitFight();
    Stage_Init();
    SESSION_ENTRY entry;
    Session_EnterMain(&entry);
    Player_SetPower(entry.power);
    int32_t score_value = session->demo_num != 0 ? 0 : session->score;
    if (session->continues_used != 0) {
        score_value =
            session->continues_used >= 9 ? 9 : session->continues_used;
        Items_BeginSession(session->stage);
    }
    Score_InitHighest(high_score);
    Score_BeginSession(score_value, entry.lives, entry.bombs);
    Performance_Init(entry.difficulty);
    if (session->demo_num != 0) {
        Player_SetPower(80);
        Performance_BeginDemo();
        M_DemoBegin(&m_Gameplay.demo, demo);
    }
    Random_Reset();
}

void Gameplay_BeginStage(
    const STAGE_ASSETS *const stage, const PATTERN_BANK *const patterns,
    const BOMB_ASSETS *const bomb)
{
    ASSERT(
        m_Gameplay.phase == GAMEPLAY_READY
        || (m_Gameplay.phase == GAMEPLAY_DONE
            && m_Gameplay.loop.wait == STAGE_NEXT));
    if (m_Gameplay.phase != GAMEPLAY_READY) {
        ASSERT(g_Score->delta == 0);
    }
    if (m_Gameplay.phase == GAMEPLAY_READY) {
        Heap_Begin(
            m_Gameplay.source_assets, bomb, m_Gameplay.demo.record != nullptr);
    }
    Heap_LoadStage(stage, patterns);
    M_BeginStage(stage, patterns, bomb);
}

void Gameplay_EndCredit(const bool resume)
{
    ASSERT(m_Gameplay.phase == GAMEPLAY_DONE);
    const SESSION *const session = g_Session;
    Score_Continue((int8_t)session->start_lives, (int8_t)session->start_bombs);
    Player_SetPower(1);
    Session_Continue();
    Score_Reset();
    Items_BeginSession(session->stage);
    Items_ResetOverflow();
    Palette_SetTone(100);
    Hud_WipePlayfield();
    if (!resume) {
        return;
    }
    Score_Put();
    Shots_SetWeaponLevel(Hud_Put(
        session->continues_used, g_Score->highest_continues,
        (uint8_t)session->difficulty, g_Player->power));
    Hud_BeginWipe(&m_Gameplay.reveal, true);
    m_Gameplay.phase = GAMEPLAY_CONTINUE_COVER;
}

static GAMEPLAY_RESULT M_Update(const INPUT_SAMPLE *const input)
{
    ASSERT(m_Gameplay.phase != GAMEPLAY_READY);
    if (m_Gameplay.phase == GAMEPLAY_DONE || g_Session->stage == STAGE_ENDING) {
        return M_Result();
    }
    m_Gameplay.dialogue_input = *input;
    if (m_Gameplay.phase == GAMEPLAY_CONTINUE_COVER) {
        if (!Hud_UpdateWipe(&m_Gameplay.reveal)) {
            return GAMEPLAY_RUNNING;
        }
        M_ContinueReset();
        return GAMEPLAY_RUNNING;
    }
    if (m_Gameplay.phase == GAMEPLAY_CONTINUE_REVEAL) {
        if (!Hud_UpdateWipe(&m_Gameplay.reveal)) {
            return GAMEPLAY_RUNNING;
        }
        M_BeginLoop();
        m_Gameplay.phase = GAMEPLAY_STAGE;
    }
    if (m_Gameplay.phase == GAMEPLAY_MUSIC_FADE) {
        if (!Audio_IsSongFaded()) {
            return GAMEPLAY_RUNNING;
        }
        M_FinishStageSetup();
    }
    if (m_Gameplay.phase == GAMEPLAY_PREPARE) {
        if (!Wait_Ready(&m_Gameplay.wait, false, 0)) {
            return GAMEPLAY_RUNNING;
        }
        M_Stage();
    }
    if (m_Gameplay.phase == GAMEPLAY_REVEAL) {
        if (!Hud_UpdateWipe(&m_Gameplay.reveal)) {
            return GAMEPLAY_RUNNING;
        }
        Stage_RevealTitle();
        M_BeginLoop();
        m_Gameplay.phase = GAMEPLAY_STAGE;
    }
    const uint16_t keys = Input_Sense(input);
    STAGE_EVENT event = M_Step(keys);
    while (event == STAGE_INPUT) {
        event = M_Step(keys);
    }
    if (event == STAGE_QUIT || event == STAGE_NEXT) {
        m_Gameplay.phase = GAMEPLAY_DONE;
    }
    return M_Result();
}

GAMEPLAY_EVENTS Gameplay_Update(const INPUT_SAMPLE *const input)
{
    const GAMEPLAY_RESULT result = M_Update(input);
    const bool paused = m_Gameplay.loop.wait == STAGE_PAUSED;
    return (GAMEPLAY_EVENTS) {
        .result = result,
        .paused = paused,
        .keys = paused ? g_Stage->world.keys : 0,
    };
}

GAMEPLAY_RESULT Gameplay_GetResult(void)
{
    return M_Result();
}

void Gameplay_Resume(const bool quit, const uint16_t keys)
{
    ASSERT(m_Gameplay.loop.wait == STAGE_PAUSED);
    Stage_SetKeys(keys);
    if (quit) {
        Stage_Quit();
    }
    m_Gameplay.loop.phase = STAGE_TICK_FINISH;
    m_Gameplay.loop.wait = STAGE_RUNNING;
}

void Gameplay_End(void)
{
    Heap_End();
    memset(&m_Gameplay, 0, sizeof(m_Gameplay));
}
