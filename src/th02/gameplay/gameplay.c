#include "th02/gameplay.h"

#include "th02/assets/sprites.h"
#include "th02/audio.h"
#include "th02/background.h"
#include "th02/bomb.h"
#include "th02/bosses/boss.h"
#include "th02/bullets.h"
#include "th02/effects.h"
#include "th02/enemies.h"
#include "th02/hud.h"
#include "th02/items.h"
#include "th02/pause_menu.h"
#include "th02/pillars.h"
#include "th02/player.h"
#include "th02/shots.h"
#include "th02/stage.h"
#include "th02/wait.h"

#include "core/base/assert.h"
#include "pc98/zun/math16.h"

#include <string.h>

// The three recorded demos that the title screen plays: 7000 input words
// each, played from frame 18 of their stage until live input or the
// closing fade.
#define DEMO_PLAY_COUNT (DEMO_INPUT_COUNT - 50)

typedef struct {
    const DEMO_RECORD *record;
    uint16_t frame;
    bool ending;
} DEMO;

typedef enum {
    STAGE_RUNNING,
    STAGE_INPUT,
    STAGE_PAUSE_INPUT,
    STAGE_PAUSE_FRAME,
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

typedef struct {
    TH02_SESSION *session;
    const GAMEPLAY_ASSETS *source_assets;
    const STAGE_ASSETS *stage;
    const BOMB_ASSETS *bomb;
    const uint8_t *bomb_transition_tail;
    bool fix_bomb_transition_overread;
    GAMEPLAY_MUSIC music;
    GAMEPLAY_ASSETS assets;
    STAGE_LOOP loop;
    DEMO demo;
    bool demo_fading;
    WAIT wait;
    GAMEPLAY_PHASE phase;
    uint8_t bomb_tail[72];
    HUD_WIPE reveal;
    TH02_INPUT dialogue_input;
} GAMEPLAY;

#define CONTINUE_INVINCIBILITY_FRAMES 200

#define M_PARAGRAPHS (288000 / 16)
#define M_BLOCK_LIMIT 1024

typedef struct {
    uint16_t first;
    uint16_t end;
    bool used;
} M_BLOCK;

typedef struct {
    M_BLOCK blocks[M_BLOCK_LIMIT];
    uint16_t count;
    uint16_t top;
    uint16_t patterns[PATTERN_LIMIT];
    uint16_t columns[49];
    uint16_t tiles;
    uint16_t files[2];
    uint16_t faces[6];
    bool active;
    bool sprite_buffer;
} M_MEMORY;

static M_MEMORY m_Memory;

static void M_MemoryInsert(const uint16_t index, const M_BLOCK block)
{
    ASSERT(m_Memory.count < M_BLOCK_LIMIT);
    memmove(
        &m_Memory.blocks[index + 1], &m_Memory.blocks[index],
        (m_Memory.count - index) * sizeof(M_BLOCK));
    m_Memory.blocks[index] = block;
    m_Memory.count++;
}

static void M_MemoryRemove(const uint16_t index)
{
    m_Memory.count--;
    memmove(
        &m_Memory.blocks[index], &m_Memory.blocks[index + 1],
        (m_Memory.count - index) * sizeof(M_BLOCK));
}

static uint16_t M_MemoryAllocate(const size_t bytes)
{
    if (bytes == 0) {
        return 0;
    }
    const size_t paragraphs = (bytes + 15) / 16 + 1;
    for (uint16_t i = 0; i < m_Memory.count; i++) {
        M_BLOCK *const block = &m_Memory.blocks[i];
        if (block->used || (size_t)(block->end - block->first) < paragraphs) {
            continue;
        }
        const uint16_t first = block->first;
        const uint16_t end = block->end;
        block->used = true;
        if (end - first - paragraphs > 1) {
            block->end = first + paragraphs;
            M_MemoryInsert(i + 1, (M_BLOCK) { block->end, end, false });
        }
        return first + 1;
    }
    ASSERT(paragraphs <= m_Memory.top);
    m_Memory.top -= paragraphs;
    M_MemoryInsert(
        0, (M_BLOCK) { m_Memory.top, m_Memory.top + paragraphs, true });
    return m_Memory.top + 1;
}

static void M_MemoryFree(const uint16_t handle)
{
    if (handle == 0) {
        return;
    }
    uint16_t index = 0;
    while (index < m_Memory.count
           && m_Memory.blocks[index].first + 1 != handle) {
        index++;
    }
    ASSERT(index < m_Memory.count && m_Memory.blocks[index].used);
    m_Memory.blocks[index].used = false;
    if (index > 0 && !m_Memory.blocks[index - 1].used) {
        m_Memory.blocks[index - 1].end = m_Memory.blocks[index].end;
        M_MemoryRemove(index--);
    }
    if (index + 1 < m_Memory.count && !m_Memory.blocks[index + 1].used) {
        m_Memory.blocks[index].end = m_Memory.blocks[index + 1].end;
        M_MemoryRemove(index + 1);
    }
    if (index == 0) {
        m_Memory.top = m_Memory.blocks[0].end;
        M_MemoryRemove(0);
    }
}

static void M_MemoryOpenFile(void)
{
    m_Memory.files[0] = M_MemoryAllocate(32);
    m_Memory.files[1] = M_MemoryAllocate(528);
}

static void M_MemoryCloseFile(void)
{
    M_MemoryFree(m_Memory.files[1]);
    M_MemoryFree(m_Memory.files[0]);
    memset(m_Memory.files, 0, sizeof(m_Memory.files));
}

static void M_MemoryReadFile(void)
{
    M_MemoryOpenFile();
    M_MemoryCloseFile();
}

static void M_MemoryImage(const PI_IMAGE *const image)
{
    M_MemoryOpenFile();
    M_MemoryAllocate((size_t)image->width * (image->height + 2) / 2);
    M_MemoryCloseFile();
}

static void M_MemoryPatterns(
    const PATTERN_BANK *const bank, const uint16_t first, const uint16_t end)
{
    bool open = false;
    for (uint16_t slot = first; slot < end; slot++) {
        const PATTERN *const pattern = &bank->entries[slot];
        if (pattern->size == 0) {
            continue;
        }
        if (!open || pattern->sheet_start) {
            if (open) {
                M_MemoryCloseFile();
            }
            M_MemoryOpenFile();
            open = true;
        }
        const size_t bytes =
            (size_t)(pattern->size >> 8) * (pattern->size & 255) * 5;
        const uint16_t handle = M_MemoryAllocate(bytes);
        if (!m_Memory.sprite_buffer) {
            M_MemoryAllocate(9216);
            m_Memory.sprite_buffer = true;
        }
        M_MemoryFree(m_Memory.patterns[slot]);
        m_Memory.patterns[slot] = handle;
    }
    if (open) {
        M_MemoryCloseFile();
    }
}

static void M_MemoryBegin(
    const GAMEPLAY_ASSETS *const assets, const BOMB_ASSETS *const bomb,
    const bool demo)
{
    memset(&m_Memory, 0, sizeof(m_Memory));
    m_Memory.active = true;
    m_Memory.top = M_PARAGRAPHS;
    for (size_t i = 0; i < ARRAY_SIZE(m_Memory.faces); i++) {
        m_Memory.faces[i] = assets->bosses.stages[i].faces.count;
    }
    if (demo) {
        M_MemoryAllocate(DEMO_INPUT_COUNT * 2);
    }
    M_MemoryImage(&assets->backdrop.image);
    M_MemoryPatterns(&assets->patterns, 0, 128);
    M_MemoryAllocate(8192);
    M_MemoryReadFile();
    M_MemoryOpenFile();
    M_MemoryAllocate(0x438);
    M_MemoryCloseFile();
    M_MemoryImage(&bomb->illustration);
    if (bomb->shot_type == 1) {
        M_MemoryOpenFile();
        M_MemoryAllocate(0x1440);
        M_MemoryCloseFile();
    }
}

static void M_MemoryLoadStage(
    const STAGE_ASSETS *const stage, const PATTERN_BANK *const patterns)
{
    if (!m_Memory.active) {
        return;
    }
    for (uint16_t slot = 193; slot-- > 128;) {
        M_MemoryFree(m_Memory.patterns[slot]);
        m_Memory.patterns[slot] = 0;
    }
    M_MemoryPatterns(
        patterns, stage->pattern_first,
        stage->pattern_first + stage->pattern_count);
    M_MemoryReadFile();
    M_MemoryOpenFile();
    M_MemoryFree(m_Memory.tiles);
    m_Memory.tiles =
        M_MemoryAllocate((size_t)stage->background.tiles.count * 128);
    M_MemoryCloseFile();
    for (size_t i = 0; i < ARRAY_SIZE(m_Memory.columns); i++) {
        M_MemoryFree(m_Memory.columns[i]);
    }
    M_MemoryOpenFile();
    const uint16_t data = M_MemoryAllocate(stage->data.payload_size);
    M_MemoryCloseFile();
    for (size_t i = 0; i < ARRAY_SIZE(m_Memory.columns); i++) {
        m_Memory.columns[i] =
            M_MemoryAllocate((size_t)stage->data.declared_line_count * 2);
    }
    M_MemoryFree(data);
    M_MemoryReadFile();
    M_MemoryFree(m_Memory.tiles);
    M_MemoryOpenFile();
    m_Memory.tiles =
        M_MemoryAllocate((size_t)m_Memory.faces[stage->stage] * 128);
    M_MemoryCloseFile();
}

static void M_MemoryShutdown(void)
{
    memset(&m_Memory, 0, sizeof(m_Memory));
}

void Gameplay_SelectPatterns(const PATTERN_BANK *const patterns)
{
    if (!m_Memory.active) {
        return;
    }
    for (uint16_t slot = 128; slot < PATTERN_LIMIT; slot++) {
        M_MemoryFree(m_Memory.patterns[slot]);
        m_Memory.patterns[slot] = 0;
    }
    M_MemoryPatterns(patterns, 128, patterns->next);
}

RESULT Gameplay_CopyPage(const uint8_t destination)
{
    FAIL_IF(
        m_Memory.active && m_Memory.top * 16u < 32000,
        "Insufficient page-copy scratch memory");
    Video_CopyPage(destination);
    return OK;
}

static GAMEPLAY m_Gameplay;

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
        if (!Wait_Ready(&m_Gameplay.wait, nullptr, 0)) {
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
    Background_InitScrollPages();
}

static STAGE_EVENT M_Pause(const uint16_t keys)
{
    const PAUSE_MENU_EVENT event = PauseMenu_Update(keys);
    const PAUSE_MENU_RESULT result = event.result;
    Stage_SetKeys(event.keys);
    if (result == PAUSE_MENU_FRAME) {
        Stage_SetVSyncCount(0);
        return m_Gameplay.loop.wait = STAGE_PAUSE_FRAME;
    }
    if (result == PAUSE_MENU_INPUT) {
        return m_Gameplay.loop.wait = STAGE_PAUSE_INPUT;
    }
    if (result == PAUSE_MENU_QUIT) {
        Stage_Quit();
    }
    m_Gameplay.loop.phase = STAGE_TICK_FINISH;
    return m_Gameplay.loop.wait = STAGE_RUNNING;
}

static STAGE_EVENT M_Step(const uint16_t keys)
{
    if (m_Gameplay.loop.wait == STAGE_QUIT
        || m_Gameplay.loop.wait == STAGE_NEXT) {
        return m_Gameplay.loop.wait;
    }
    const BOSS_MUSIC *const music = &m_Gameplay.music.bosses;
    TH02_SESSION *const session = m_Gameplay.session;
    for (;;) {
        switch (m_Gameplay.loop.phase) {
        case STAGE_TICK_BEGIN:
            if (g_Stage->world.quit != 0) {
                Score_Commit();
                Stage_ClearQuit();
                return m_Gameplay.loop.wait = STAGE_QUIT;
            }
            Audio_UpdateEffects();
            Stage_UpdateTitle(g_Stage->world.frame);
            Stage_UpdateMusicTitle();
            Background_BeginScroll();
            Stage_InvalidateBoss(session->stage, session->reduce_effects);
            if (g_Stage->world.midboss_active != 0) {
                Stage_SetMidbossActive(
                    Boss_HasMidboss(session->stage)
                    && Boss_InvalidateMidboss(session->stage));
            }
            Stage_InvalidateEnemies();
            Player_Invalidate(
                Background_ScrollPages(), session->reduce_effects);
            Bullets_Invalidate(Background_ScrollPages());
            Pillars_Invalidate(Background_ScrollPages(), g_Stage->world.frame);
            Items_Invalidate(Background_ScrollPages());
            Effects_InvalidateSparks(Background_ScrollPages());
            Bomb_Invalidate(Background_ScrollPages(), m_Gameplay.bomb);
            if (g_Background->pages.row_changed != 0) {
                Enemies_Spawn(
                    &m_Gameplay.stage->data, g_Background->pages.back,
                    (int16_t)g_Background->pages.rows,
                    g_Stage->world.midboss_active);
                Background_ClearRowChange();
            }
            Effects_InvalidateWeather(Background_ScrollPages());
            Background_RepaintDirty();
            Stage_UpdateEffects();
            Draw_ChargerOff();
            if ((uint16_t)g_Stage->world.midboss_row
                == g_Background->pages.rows) {
                Stage_SetMidbossActive(true);
            }
            Background_AdvanceScroll();
            m_Gameplay.loop.phase = STAGE_TICK_INPUT;
            return m_Gameplay.loop.wait = STAGE_INPUT;

        case STAGE_TICK_INPUT:
            Stage_SetKeys(keys);
            m_Gameplay.loop.phase = STAGE_TICK_DEMO;
            break;

        case STAGE_TICK_DEMO:
            if (!M_DemoInput()) {
                return m_Gameplay.loop.wait = STAGE_EXTERNAL;
            }
            Player_Controls(Background_ScrollPages(), g_Stage->world.keys);
            uint8_t slowdown = g_Stage->world.slowdown;
            Bomb_Update(
                Background_ScrollPages(), m_Gameplay.bomb, &slowdown,
                session->reduce_effects, m_Gameplay.bomb_tail,
                m_Gameplay.fix_bomb_transition_overread);
            Stage_SetSlowdown(slowdown);
            Stage_UpdateEnemies(
                &m_Gameplay.stage->data, &m_Gameplay.assets.patterns,
                (uint8_t)session->rank);
            m_Gameplay.loop.phase = STAGE_TICK_BOSS;
            break;

        case STAGE_TICK_BOSS: {
            g_VSync.count1 = g_Stage->world.vsync_count;
            const STAGE_FLOW_RESULT result = Stage_UpdateBoss(
                &m_Gameplay.assets.patterns, &m_Gameplay.assets.bosses, music,
                session, &m_Gameplay.dialogue_input);
            Stage_SetVSyncCount(g_VSync.count1);
            if (result == STAGE_FLOW_WAIT) {
                return m_Gameplay.loop.wait = STAGE_EXTERNAL;
            }
            if (g_Stage->world.midboss_active != 0
                && Boss_HasMidboss(session->stage)) {
                Boss_UpdateMidboss(
                    &m_Gameplay.assets.patterns, session->stage,
                    (uint8_t)session->rank);
            }
            if (Player_Update(
                    Background_ScrollPages(), g_Stage->world.frame,
                    session->reduce_effects, &m_Gameplay.assets.patterns,
                    session->start_bombs)) {
                Stage_Quit();
            }
            Items_Update(
                Background_ScrollPages(), (uint8_t)session->rank,
                &m_Gameplay.assets.patterns, &m_Gameplay.assets.numbers);
            Pillars_Update(
                Background_ScrollPages(), g_Stage->world.frame,
                &m_Gameplay.assets.patterns);
            Bullets_Update(
                Background_ScrollPages(), g_Stage->world.frame,
                &m_Gameplay.assets.patterns, &m_Gameplay.assets.bullets);
            Effects_UpdateSparks(
                Background_ScrollPages(), &m_Gameplay.assets.sparks);
            if ((g_Stage->world.keys & GAME_KEY_CANCEL) != 0) {
                PauseMenu_Begin(&m_Gameplay.assets.pause, g_Stage->world.keys);
                m_Gameplay.loop.phase = STAGE_TICK_PAUSE;
                const STAGE_EVENT event = M_Pause(0);
                if (event != STAGE_RUNNING) {
                    return event;
                }
            } else {
                m_Gameplay.loop.phase = STAGE_TICK_FINISH;
            }
            break;
        }

        case STAGE_TICK_PAUSE: {
            uint16_t pause_keys = 0;
            if (m_Gameplay.loop.wait == STAGE_PAUSE_FRAME) {
                if (g_Stage->world.vsync_count < 1) {
                    return STAGE_PAUSE_FRAME;
                }
            } else if (m_Gameplay.loop.wait == STAGE_PAUSE_INPUT) {
                Stage_SetKeys(keys);
                pause_keys = keys;
            }
            const STAGE_EVENT event = M_Pause(pause_keys);
            if (event != STAGE_RUNNING) {
                return event;
            }
            break;
        }

        case STAGE_TICK_FINISH:
            Background_FinishScroll();
            if (g_Stage->world.slowdown == 1) {
                Stage_SetVSyncCount(0);
            }
            m_Gameplay.loop.phase = STAGE_TICK_WAIT;
            break;

        case STAGE_TICK_WAIT:
            if (g_Stage->world.slowdown > g_Stage->world.vsync_count) {
                return m_Gameplay.loop.wait = STAGE_FRAME_WAIT;
            }
            Stage_SetVSyncCount(0);
            Background_SwapScroll();
            m_Gameplay.loop.phase = STAGE_TICK_ENTER;
            break;

        case STAGE_TICK_ENTER: {
            g_VSync.count1 = g_Stage->world.vsync_count;
            const STAGE_FLOW_RESULT result = Stage_EnterBoss(
                &m_Gameplay.assets.patterns, &m_Gameplay.assets.bosses, music,
                session, &m_Gameplay.dialogue_input);
            Stage_SetVSyncCount(g_VSync.count1);
            if (result == STAGE_FLOW_BOSS_STARTED) {
                Stage_BeginBossTitle();
            }
            if (result == STAGE_FLOW_WAIT) {
                return m_Gameplay.loop.wait = STAGE_EXTERNAL;
            }
            session->frame = (int32_t)((uint32_t)session->frame + 1u);
            Stage_AdvanceFrame();
            m_Gameplay.loop.phase = STAGE_TICK_EXIT;
            break;
        }

        case STAGE_TICK_EXIT: {
            g_VSync.count1 = g_Stage->world.vsync_count;
            const STAGE_FLOW_RESULT result = Stage_EndBoss(
                &m_Gameplay.assets.patterns, &m_Gameplay.assets.bosses, music,
                session, &m_Gameplay.dialogue_input);
            Stage_SetVSyncCount(g_VSync.count1);
            if (result == STAGE_FLOW_WAIT) {
                return m_Gameplay.loop.wait = STAGE_EXTERNAL;
            }
            if (result == STAGE_FLOW_CLEARED && g_Stage->world.quit == 0) {
                return m_Gameplay.loop.wait = STAGE_NEXT;
            }
            Performance_Advance(g_Stage->world.frame);
            Score_Update(session->reduce_effects);
            m_Gameplay.loop.phase = STAGE_TICK_BEGIN;
            break;
        }
        }
    }
}

static void M_Stage(void)
{
    const STAGE_ASSETS *const stage = m_Gameplay.stage;
    Palette_SetToneQuiet(100);
    Palette_Import(stage->background.tiles.palette);
    Palette_Show();
    Text_FillAttributes(4, 1, 51, 23, 0x05);
    Background_ShowStage();
    if (m_Gameplay.session->demo_num == 0
        && m_Gameplay.music.stage != nullptr) {
        m_Gameplay.music.stage(m_Gameplay.music.bosses.context);
    }
    for (uint8_t page = 0; page < 2; page++) {
        Video_AccessPage(page);
        Draw_ChargerSetColor(11);
        Draw_BoxFill(g_Clip, 416, 0, 575, 399);
        Draw_ChargerOff();
    }
    Hud_WipePlayfield();
    Video_ShowPage(1);
    Video_AccessPage(0);
    Background_ResetPages();
    Hud_BeginWipe(&m_Gameplay.reveal, false);
    m_Gameplay.phase = GAMEPLAY_REVEAL;
}

static void M_FinishStageSetup(void)
{
    Items_ResetStage((uint8_t)m_Gameplay.session->rank);
    Score_InitExtends();
    m_Gameplay.phase = GAMEPLAY_PREPARE;
}

static void M_BeginStage(
    const STAGE_ASSETS *const stage, const PATTERN_BANK *const patterns,
    const BOMB_ASSETS *const bomb)
{
    TH02_SESSION *const session = m_Gameplay.session;
    ASSERT(session->stage < 6);
    ASSERT(stage->stage == session->stage);
    ASSERT(stage->data.map_count >= 3);
    ASSERT(session->shot_type < 3);
    ASSERT(bomb->shot_type == session->shot_type);
    m_Gameplay.stage = stage;
    m_Gameplay.bomb = bomb;
    Boss_BeginTalkStage();
    if (!m_Gameplay.fix_bomb_transition_overread) {
        ASSERT(m_Gameplay.bomb_transition_tail != nullptr);
        memcpy(
            m_Gameplay.bomb_tail, m_Gameplay.bomb_transition_tail,
            sizeof(m_Gameplay.bomb_tail));
    }
    m_Gameplay.assets = *m_Gameplay.source_assets;
    m_Gameplay.assets.patterns = *patterns;
    Stage_BeginTitle(
        &m_Gameplay.assets.titles, session->stage, session->demo_num != 0);
    m_Gameplay.phase = GAMEPLAY_MUSIC_FADE;
    Draw_ChargerOff();
    ASSERT(
        g_Clip->left == 0 && g_Clip->top == 0 && g_Clip->right == 639
        && g_Clip->bottom == 399);
    Video_SetSplit(400, 0, 0);
    for (uint8_t page = 0; page < 2; page++) {
        Video_AccessPage(page);
        Video_Clear();
    }
    Video_AccessPage(0);
    Video_ShowPage(0);
    Text_Fill(' ', 0x05);
    Player_ResetPosition();
    Bomb_ResetStage();
    Stage_Reset();
    Random_Seed((uint32_t)session->frame);
    Shots_SetWeaponLevel(Hud_Put(
        g_Score, session->continues_used, (uint8_t)session->rank,
        g_Player->power));
    Hud_WipePlayfield();
    Background_DrawBackdrop(&m_Gameplay.assets.backdrop);
    Bullets_ResetStage(session->rank, session->reduce_effects);
    Audio_ResetEffects();
    Boss_BeginFightStage();
    Random_Fill();
    Palette_SetTone(100);
    Stage_SetSlowdown(1);
    Stage_BeginFlow(session->stage, session->reduce_effects);
    Stage_Begin(session->stage, session->reduce_effects);
    Background_Reset();
    Background_ResetScroll();
    Background_SetMap(
        &stage->background.map, stage->data.map, stage->data.map_count);
    Background_SetSources(&stage->background.tiles);
    Player_ResetStage(m_Gameplay.session->shot_type);
    Stage_ClearQuit();
    Enemies_ResetStage();
    Wait_Delay(&m_Gameplay.wait, 100);
    if (m_Gameplay.music.entry == nullptr
        || Audio_WaitReady(m_Gameplay.music.entry)) {
        M_FinishStageSetup();
    }
}

static void M_ContinueReset(void)
{
    Player_ResetPosition();
    Player_ResetStage(m_Gameplay.session->shot_type);
    Stage_ClearQuit();
    Player_BeginInvincibility(CONTINUE_INVINCIBILITY_FRAMES);
    Video_AccessPage(g_Background->pages.front);
    Background_RepaintAll();
    Video_AccessPage(g_Background->pages.back);
    Background_RepaintAll();
    Bullets_RemoveAll(Background_ScrollPages());
    Palette_SetTone(100);
    Hud_BeginWipe(&m_Gameplay.reveal, false);
    m_Gameplay.phase = GAMEPLAY_CONTINUE_REVEAL;
}

static GAMEPLAY_RESULT M_Result(void)
{
    if (m_Gameplay.session->stage == 127) {
        return GAMEPLAY_ENDING;
    }
    if (m_Gameplay.phase != GAMEPLAY_DONE) {
        return GAMEPLAY_RUNNING;
    }
    if (m_Gameplay.session->demo_num != 0) {
        return GAMEPLAY_DEMO_END;
    }
    return m_Gameplay.loop.wait == STAGE_NEXT ? GAMEPLAY_CLEAR
                                              : GAMEPLAY_GAME_OVER;
}

void Gameplay_Begin(
    TH02_SESSION *const session, const GAMEPLAY_ASSETS *const assets,
    const GAMEPLAY_MUSIC *const music, const DEMO_RECORD *const demo,
    const int32_t highest_record, const bool fix_bomb_transition_overread,
    const uint8_t *const bomb_transition_tail)
{
    M_MemoryShutdown();
    memset(&m_Gameplay, 0, sizeof(m_Gameplay));
    m_Gameplay.session = session;
    m_Gameplay.source_assets = assets;
    if (music != nullptr) {
        m_Gameplay.music = *music;
    }
    m_Gameplay.fix_bomb_transition_overread = fix_bomb_transition_overread;
    m_Gameplay.bomb_transition_tail = bomb_transition_tail;
    PauseMenu_Init();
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
        M_MemoryBegin(
            m_Gameplay.source_assets, bomb, m_Gameplay.demo.record != nullptr);
    }
    M_MemoryLoadStage(stage, patterns);
    M_BeginStage(stage, patterns, bomb);
}

void Gameplay_EndCredit(const bool resume)
{
    ASSERT(m_Gameplay.phase == GAMEPLAY_DONE);
    TH02_SESSION *const session = m_Gameplay.session;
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
    Hud_BeginWipe(&m_Gameplay.reveal, true);
    m_Gameplay.phase = GAMEPLAY_CONTINUE_COVER;
}

GAMEPLAY_RESULT Gameplay_Update(const TH02_INPUT *const input)
{
    ASSERT(m_Gameplay.phase != GAMEPLAY_READY);
    if (m_Gameplay.phase == GAMEPLAY_DONE || m_Gameplay.session->stage == 127) {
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
        if (!Audio_WaitReady(m_Gameplay.music.entry)) {
            return GAMEPLAY_RUNNING;
        }
        M_FinishStageSetup();
    }
    if (m_Gameplay.phase == GAMEPLAY_PREPARE) {
        if (!Wait_Ready(&m_Gameplay.wait, nullptr, 0)) {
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
    Stage_SetVSyncCount(g_VSync.count1);
    const uint16_t keys = Input_Sense(input);
    STAGE_EVENT event = M_Step(keys);
    while (event == STAGE_INPUT || event == STAGE_PAUSE_INPUT) {
        event = M_Step(keys);
    }
    g_VSync.count1 = g_Stage->world.vsync_count;
    if (event == STAGE_QUIT || event == STAGE_NEXT) {
        m_Gameplay.phase = GAMEPLAY_DONE;
    }
    return M_Result();
}

void Gameplay_Shutdown(void)
{
    M_MemoryShutdown();
    memset(&m_Gameplay, 0, sizeof(m_Gameplay));
    PauseMenu_Init();
}
