#include "th04/gameplay.h"

#include "th04/assets/loaders/pictures.h"
#include "th04/audio.h"
#include "th04/bullet_pool.h"
#include "th04/display/draw.h"
#include "th04/display/fade.h"
#include "th04/display/text.h"
#include "th04/display/video.h"
#include "th04/effect_pool.h"
#include "th04/enemy_pool.h"
#include "th04/high_scores.h"
#include "th04/input.h"
#include "th04/item_pool.h"
#include "th04/laser_pool.h"
#include "th04/midboss.h"
#include "th04/performance.h"
#include "th04/player.h"
#include "th04/point_number_pool.h"
#include "th04/scene.h"
#include "th04/score.h"
#include "th04/shot_pool.h"
#include "th04/spark_pool.h"
#include "th04/stage.h"
#include "th04/wait.h"

#include "core/base/assert.h"
#include "core/base/utils.h"
#include "pc98/zun/palette.h"
#include "pc98/zun/random.h"

#include <string.h>

typedef enum {
    GAMEPLAY_RUNNING,
    GAMEPLAY_PAUSE,
    GAMEPLAY_GAME_OVER,
    GAMEPLAY_DIALOGUE_BEFORE_BOSS,
    GAMEPLAY_DIALOGUE_AFTER_BOSS,
    GAMEPLAY_DIALOGUE_BAD_ENDING,
    GAMEPLAY_ENDING,
    GAMEPLAY_RETURN_OPENING,
} GAMEPLAY_EVENT;

typedef enum {
    GAMEPLAY_STAGE_START,
    GAMEPLAY_EYE_FADE,
    GAMEPLAY_STAGE_LOAD,
    GAMEPLAY_EYE_HOLD,
    GAMEPLAY_STAGE_FADE,
    GAMEPLAY_LOOP_DELAY,
    GAMEPLAY_FRAME_START,
    GAMEPLAY_STD,
    GAMEPLAY_BACKGROUND,
    GAMEPLAY_PLAYER,
    GAMEPLAY_SHOTS,
    GAMEPLAY_BOSS,
    GAMEPLAY_BOSS_WAIT,
    GAMEPLAY_ITEMS,
    GAMEPLAY_DRAW,
    GAMEPLAY_FRAME_WAIT,
    GAMEPLAY_FRAME_END,
    GAMEPLAY_DEMO_FADE,
    GAMEPLAY_FINISHED,
} GAMEPLAY_PHASE;

typedef enum {
    GAMEPLAY_BG_TILES,
    GAMEPLAY_BG_TIMED_TILES,
    GAMEPLAY_BG_BOSS,
} GAMEPLAY_BACKGROUND_MODE;

static struct {
    const GAMEPLAY_ASSETS *assets;
    PLAYER_ASSETS player_assets;
    PATTERN_IMAGE patterns[256];
    SHOT_TAIL_VALUES tail;
    MATH16_VECTOR homing;
    FADE fade;
    WAIT wait;
    GAMEPLAY_PHASE phase;
    GAMEPLAY_EVENT event;
    GAMEPLAY_BACKGROUND_MODE background;
    BOSS_BACKGROUND normal_boss_background;
    BOSS_BACKGROUND bomb_background;
    STAGE stage;
    uint32_t total_frames;
    uint32_t slow_frames;
    uint16_t std_frames;
    uint16_t frame;
    uint16_t pattern_count;
    uint8_t rank;
    uint8_t eye;
    uint8_t front_page;
    uint8_t back_page;
    uint8_t slowdown;
    uint8_t full_background_time;
    bool scroll_active;
    bool palette_changed;
    bool std_active;
    bool quit;
    bool next_stage;
    bool begun;
    bool failed;
    bool irq_started;
    bool audio_started;
    bool saves_started;
    bool actors_started;
    bool score_started;
    bool performance_started;
    bool font_started;
    bool stage_started;
} m_Gameplay;

static const MUSIC_ID m_Songs[7][2] = {
    { MUSIC_ST00, MUSIC_ST10 }, { MUSIC_ST01, MUSIC_ST01 },
    { MUSIC_ST02, MUSIC_ST02 }, { MUSIC_ST03, MUSIC_ST03 },
    { MUSIC_ST04, MUSIC_ST04 }, { MUSIC_ST05, MUSIC_ST05 },
    { MUSIC_ST06, MUSIC_ST06 },
};

static const TEXT_GLYPH m_Space = { .selector = ' ', .advance = 8 };

static RESULT M_AppendPatterns(const PATTERN_BANK *const bank)
{
    FAIL_IF(
        bank->bytes == nullptr || bank->count == 0 || bank->width == 0
            || bank->width % 8 != 0 || bank->height == 0
            || bank->count > 256 - m_Gameplay.pattern_count,
        "Invalid MAIN pattern bank or capacity");
    if (bank->has_palette) {
        Palette_Import(bank->palette);
    }
    for (uint16_t i = 0; i < bank->count; i++) {
        m_Gameplay.patterns[m_Gameplay.pattern_count++] =
            (PATTERN_IMAGE) { bank, i };
    }
    return OK;
}

static void M_ClearStagePatterns(void)
{
    memset(m_Gameplay.patterns + 128, 0, 128 * sizeof(*m_Gameplay.patterns));
    if (m_Gameplay.pattern_count > 128) {
        m_Gameplay.pattern_count = 128;
    }
}

static void M_Hud(void)
{
    const SESSION *const session = g_Session;
    HUD_VALUES values = {
        .character = session->character,
        .rank = m_Gameplay.rank,
        .lives = session->lives,
        .bombs = session->bombs,
        .point_items = g_ItemPool->stage_points,
        .dream = g_ItemPool->dream_score,
        .graze = g_BulletPool->graze,
        .power = g_ShotPower->power,
        .shot_level = g_ShotPower->level,
    };
    memcpy(values.score, g_Score->digits, sizeof(values.score));
    memcpy(values.high_score, g_Score->high_score, sizeof(values.high_score));
    Hud_Draw(&values);
}

static void M_ClearPages(void)
{
    for (int page = 1; page >= 0; page--) {
        Video_AccessPage((uint8_t)page);
        for (size_t i = 0; i < VIDEO_VISIBLE_SIZE; i++) {
            Video_WritePixel(i, 0, 1);
        }
    }
}

static void M_ResetStage(void)
{
    EnemyPool_ResetPool();
    BulletPool_ResetStage();
    ItemPool_ResetPool();
    SparkPool_ResetStage();
    PointNumberPool_ResetStage();
    EffectPool_ResetStage();
    Boss_ResetPool();
    m_Gameplay.frame = 0;
    m_Gameplay.slowdown = 1;
    m_Gameplay.quit = false;
    m_Gameplay.next_stage = false;
    m_Gameplay.palette_changed = false;
    Player_SetBombDisabled(false);
    Player_ResetStage();
    ItemPool_ResetStageCounters();
    m_Gameplay.std_active = true;
    m_Gameplay.scroll_active = true;
    ShotPool_ResetPool();
    ShotPool_ResetFiring();
    ShotPool_RefreshLevel();
    Random_Fill(RANDOM_FILL_BACKWARD);
    Random_Rewind();
    ItemPool_StartStage();
    Bomb_ResetStage();
    SparkPool_SeedAngles();
    Hud_DrawScores(g_Score->digits, g_Score->high_score);
    LaserPool_ResetStage();
    PointNumberPool_ResetCursors();
    M_Hud();
    Boss_SetBombingBackground(BOSS_BACKGROUND_TILES_ALL);
}

static RESULT M_Begin(const GAMEPLAY_ASSETS *const assets)
{
    const SESSION *const session = g_Session;
    FAIL_IF(
        session->program != PROGRAM_MAIN
            || (session->stage != STAGE_ONE && session->stage != STAGE_EXTRA)
            || session->character < CHARACTER_REIMU
            || session->character >= CHARACTER_COUNT || session->shot < SHOT_A
            || session->shot >= SHOT_COUNT || session->options.rank < 0
            || session->options.rank > 3,
        "Invalid fresh MAIN session");
    Wait_BeginProgram();
    m_Gameplay.irq_started = true;
    Video_ScrollUp(0);
    Video_ShowPage(0);
    Wait_ResetCount2();
    m_Gameplay.eye = session->stage == STAGE_EXTRA ? 4 : session->options.rank;
    Text_Clear(TEXT_WHITE);
    Text_SetFont(assets->font, assets->gaiji);
    m_Gameplay.font_started = true;
    Palette_Reset();
    MUST(Audio_BeginProcess(PROGRAM_MAIN, &session->options));
    m_Gameplay.audio_started = true;
    HighScores_BeginProcess(PROGRAM_MAIN);
    m_Gameplay.saves_started = true;
    Session_InitGameplay();
    Session_SetResources(session->credit_lives, session->credit_bombs);
    for (int16_t row = 0; row < TEXT_ROWS; row++) {
        for (int16_t column = 0; column < TEXT_COLUMNS; column++) {
            Text_PutGlyph(column, row, &m_Space, TEXT_BLACK | TEXT_REVERSE);
        }
    }
    m_Gameplay.rank = session->demo != 0 //
        ? 2
        : session->stage == STAGE_EXTRA //
            ? 4
            : (uint8_t)session->options.rank;
    m_Gameplay.score_started = true;
    MUST(Score_Begin(session->character, m_Gameplay.rank));
    Performance_Begin(m_Gameplay.rank);
    m_Gameplay.performance_started = true;
    if (session->demo != 0) {
        FAIL_IF(session->demo > ARRAY_SIZE(assets->demos), "Invalid MAIN demo");
        Session_InitDemo();
    }
    FAIL_IF(
        session->stage > STAGE_EXTRA
            || (session->demo != 0 && session->stage == STAGE_EXTRA),
        "TH04 gameplay stage not connected: %u", session->stage + 1);
    const bool turbo = session->demo != 0 || session->stage == STAGE_EXTRA
        || session->options.turbo;
    Hud_Begin(&assets->hud);
    ShotPool_Begin(session->character, session->shot, &assets->small_patterns);
    BulletPool_Begin(
        m_Gameplay.rank, turbo, &assets->small_patterns,
        &assets->large_patterns, &assets->heroes[session->character]);
    m_Gameplay.player_assets.hero = &assets->heroes[session->character];
    m_Gameplay.player_assets.death = &assets->death;
    m_Gameplay.player_assets.small_patterns = &assets->small_patterns;
    Player_Begin(&m_Gameplay.player_assets);
    Bomb_Begin(&assets->bombs[session->character], session->character);
    ItemPool_Begin(&assets->small_patterns);
    EnemyPool_Begin(m_Gameplay.rank);
    Midboss_Begin();
    Boss_Begin();
    SparkPool_Begin();
    PointNumberPool_Begin();
    LaserPool_Begin();
    EffectPool_Init();
    Transition_Begin();
    Background_SetMaskColor(0);
    Background_ResetStageEffects();
    m_Gameplay.actors_started = true;
    if (session->demo != 0) {
        ShotPool_SetPower(128);
    }
    return OK;
}

static void M_Invalidate(void)
{
    Transition_InvalidateTitles();
    Player_Invalidate();
    ShotPool_Invalidate();
    EnemyPool_Invalidate();
    BulletPool_Invalidate();
    ItemPool_Invalidate();
    SparkPool_Invalidate();
    PointNumberPool_Invalidate();
    Midboss_Invalidate();
    Background_InvalidateStage();
    Background_DrawInvalidated();
}

static RESULT M_DrawBackground(const BOSS_BACKGROUND background)
{
    BOSS_TILES tiles;
    MUST(Boss_DrawBackground(
        background, m_Gameplay.patterns, &tiles, &m_Gameplay.palette_changed));
    if (tiles == BOSS_TILES_INVALIDATE) {
        M_Invalidate();
    } else if (tiles == BOSS_TILES_ALL) {
        Background_DrawAll();
    }
    return OK;
}

static RESULT M_Background(void)
{
    if (g_Bomb->active) {
        if (g_Bomb->background != BOMB_BACKGROUND_NONE) {
            MUST(M_DrawBackground(m_Gameplay.bomb_background));
        }
    } else if (m_Gameplay.background == GAMEPLAY_BG_BOSS) {
        MUST(M_DrawBackground(m_Gameplay.normal_boss_background));
    } else if (m_Gameplay.background == GAMEPLAY_BG_TIMED_TILES) {
        Background_DrawAll();
        if (--m_Gameplay.full_background_time == 0) {
            m_Gameplay.background = GAMEPLAY_BG_TILES;
        }
    } else {
        M_Invalidate();
    }
    return OK;
}

static RESULT M_StartStage(void)
{
    const GAMEPLAY_ASSETS *const assets = m_Gameplay.assets;
    const SESSION *const session = g_Session;
    const STAGE stage = m_Gameplay.stage;
    const GAMEPLAY_STAGE_ASSETS *const current = &assets->stages[stage];
    if (m_Gameplay.pattern_count == 0) {
        MUST(M_AppendPatterns(&assets->heroes[session->character]));
        MUST(M_AppendPatterns(&assets->death));
        MUST(M_AppendPatterns(&assets->large_patterns));
        MUST(M_AppendPatterns(&assets->small_patterns));
    }
    MUST(M_AppendPatterns(&current->patterns));
    Midboss_StartStage(stage);
    Boss_Reset();
    if (stage <= STAGE_FOUR || current->boss.intro.bytes != nullptr) {
        MUST(M_AppendPatterns(&current->boss.intro));
    }
    Boss_StartStage(&current->boss, m_Gameplay.rank, session->character);
    const TILE_IMAGES *const tiles =
        stage == STAGE_ONE && session->character == CHARACTER_MARISA
        ? &assets->marisa_stage_one_tiles
        : &current->tiles;
    Palette_Import(tiles->palette);
    Palette_Show();
    MUST(Background_Begin(
        stage, &current->script, &current->map, tiles,
        stage == STAGE_FIVE ? &current->stars : nullptr));
    MUST(Stage_Begin(&current->script));
    Video_AccessPage(0);
    return OK;
}

static void M_Statistics(RUN_STATISTICS *const out)
{
    memset(out, 0, sizeof(*out));
    memcpy(out->score, g_Score->digits, sizeof(out->score));
    out->stage_frames = m_Gameplay.std_frames;
    out->items_spawned = g_ItemPool->spawned;
    out->items_collected = g_ItemPool->collected;
    out->point_items_collected = g_ItemPool->point_items;
    out->max_point_items_collected = g_ItemPool->max_point_items;
    out->enemies_gone = g_EnemyPool->gone;
    out->enemies_killed = g_EnemyPool->killed;
    out->slow_frames = m_Gameplay.slow_frames;
    out->frames = m_Gameplay.total_frames;
}

static RESULT M_Boss(void)
{
    const BOSS_INPUT input = {
        .player = g_Player->position,
        .bombing = g_Bomb->active,
        .frame = m_Gameplay.frame,
        .rank = m_Gameplay.rank,
    };
    bool hit = g_Player->hit;
    BOSS_UPDATE update;
    const RESULT result = Boss_Update(
        &input, &m_Gameplay.homing, &hit, &m_Gameplay.slowdown, &update);
    if (hit) {
        Player_MarkHit();
    }
    m_Gameplay.palette_changed |= update.palette_changed;
    MUST(result);
    if (update.start_title) {
        m_Gameplay.background = GAMEPLAY_BG_BOSS;
        Transition_StartBossTitle(update.bgm_title);
    }
    const TRANSITION_STEP step = update.departure;
    if (step.set_tone) {
        Palette_SetToneQuiet(step.tone);
        m_Gameplay.palette_changed = true;
    }
    if (step.add_graze) {
        Session_AddGraze(g_BulletPool->graze);
    }
    switch (step.event) {
    case TRANSITION_CONTINUE:
        break;
    case TRANSITION_DIALOGUE:
        if (m_Gameplay.stage == STAGE_EXTRA) {
            M_ClearStagePatterns();
        }
        m_Gameplay.event = m_Gameplay.stage == STAGE_FIVE
                && (g_Score->digits[0] != 0 || g_Session->options.rank == 0)
            ? GAMEPLAY_DIALOGUE_BAD_ENDING
            : GAMEPLAY_DIALOGUE_AFTER_BOSS;
        Scene_Notify(
            m_Gameplay.event == GAMEPLAY_DIALOGUE_BAD_ENDING
                ? SCENE_EVENT_OPEN_DIALOGUE_BAD
                : SCENE_EVENT_OPEN_DIALOGUE);
        return OK;
    case TRANSITION_BONUS:
        StageBonus_AwardClear(
            &m_Gameplay.assets->bonus, m_Gameplay.stage, update.defeated);
        break;
    case TRANSITION_ALL_CLEAR:
        StageBonus_AwardAllClear(&m_Gameplay.assets->bonus, update.defeated);
        break;
    case TRANSITION_FADE:
        Audio_FadeSong(10);
        break;
    case TRANSITION_NEXT_STAGE:
        Session_AdvanceStage();
        m_Gameplay.quit = true;
        m_Gameplay.next_stage = true;
        Wait_Delay(&m_Gameplay.wait, 1);
        m_Gameplay.phase = GAMEPLAY_BOSS_WAIT;
        return OK;
    case TRANSITION_END_GAME:
        Session_PrepareEnding(END_SEQUENCE_GOOD);
        m_Gameplay.event = GAMEPLAY_ENDING;
        Scene_Notify(SCENE_EVENT_OPEN_MAIN_END_FADE);
        return OK;
    case TRANSITION_END_EXTRA:
        Session_PrepareExtra();
        m_Gameplay.event = GAMEPLAY_ENDING;
        Scene_Notify(SCENE_EVENT_OPEN_MAIN_END_FADE);
        return OK;
    }
    m_Gameplay.phase = GAMEPLAY_ITEMS;
    return OK;
}

static RESULT M_Draw(void)
{
    MUST(Background_DrawStage(
        m_Gameplay.frame, Boss_GetPhase(), m_Gameplay.scroll_active));
    const BOMB_FRAME_RESULT bomb =
        Bomb_UpdateAndDraw(m_Gameplay.frame, g_Background->scroll_line);
    if (bomb.scroll != BOMB_SCROLL_KEEP) {
        m_Gameplay.scroll_active = bomb.scroll == BOMB_SCROLL_RESUME;
    }
    m_Gameplay.palette_changed |= bomb.palette_changed;
    if (g_Bomb->background == BOMB_BACKGROUND_CURRENT) {
        m_Gameplay.bomb_background = g_Boss->bombing_background;
    }
    MUST(Boss_DrawForeground(
        m_Gameplay.patterns, m_Gameplay.frame, &m_Gameplay.palette_changed));
    MUST(Midboss_Draw(
        m_Gameplay.patterns, m_Gameplay.frame, m_Gameplay.scroll_active));
    MUST(EnemyPool_Draw(m_Gameplay.patterns, m_Gameplay.scroll_active));
    ShotPool_Draw(m_Gameplay.frame, m_Gameplay.scroll_active);
    Player_Draw(m_Gameplay.frame, m_Gameplay.scroll_active);
    BulletPool_DrawGathers(m_Gameplay.scroll_active);
    SparkPool_Draw(m_Gameplay.scroll_active);
    ItemPool_Draw(m_Gameplay.scroll_active);
    PointNumberPool_Draw(m_Gameplay.scroll_active);
    BulletPool_Draw(m_Gameplay.scroll_active);
    EffectPool_DrawCircles();
    Transition_UpdateOverlay(g_Session->demo != 0, m_Gameplay.scroll_active);
    Transition_UpdatePopup();
    EffectPool_ApplyShake(m_Gameplay.frame);
    return OK;
}

static RESULT M_Update(const INPUT_SAMPLE *const sample)
{
    while (m_Gameplay.event == GAMEPLAY_RUNNING) {
        switch (m_Gameplay.phase) {
        case GAMEPLAY_STAGE_START:
            FAIL_IF(
                g_Session->stage > STAGE_EXTRA,
                "TH04 gameplay stage not connected: %u", g_Session->stage + 1);
            m_Gameplay.stage = g_Session->stage;
            Session_SetResourceStage(m_Gameplay.stage);
            if (m_Gameplay.stage_started) {
                Wait_ResetCount2();
            }
            m_Gameplay.stage_started = true;
            M_ClearPages();
            Video_ShowPage(0);
            Palette_Import(m_Gameplay.assets->eye_palette);
            Palette_Show();
            Palette_SetTone(0);
            M_ClearPages();
            Transition_ClearText();
            M_ResetStage();
            M_Hud();
            Palette_SetTone(0);
            Draw_OpaqueSprite(
                &m_Gameplay.assets->eyes[m_Gameplay.eye], 0, 32, 112);
            Fade_Begin(&m_Gameplay.fade, PALETTE_FADE_FROM_BLACK, 1);
            m_Gameplay.phase = GAMEPLAY_EYE_FADE;
            break;
        case GAMEPLAY_EYE_FADE:
            if (!Fade_Update(&m_Gameplay.fade)) {
                return OK;
            }
            Midboss_Reset();
            m_Gameplay.phase = GAMEPLAY_STAGE_LOAD;
            break;
        case GAMEPLAY_STAGE_LOAD:
            MUST(M_StartStage());
            m_Gameplay.phase = GAMEPLAY_EYE_HOLD;
            break;
        case GAMEPLAY_EYE_HOLD:
            if (Wait_Count2() < 128) {
                return OK;
            }
            Fade_Begin(&m_Gameplay.fade, PALETTE_FADE_TO_BLACK, 1);
            m_Gameplay.phase = GAMEPLAY_STAGE_FADE;
            break;
        case GAMEPLAY_STAGE_FADE:
            if (!Fade_Update(&m_Gameplay.fade)) {
                return OK;
            }
            Palette_SetTone(100);
            Transition_CoverText();
            Background_DrawAll();
            m_Gameplay.front_page = 0;
            m_Gameplay.back_page = 1;
            Video_AccessPage(1);
            Video_ShowPage(0);
            Background_DrawAll();
            if (g_Session->demo == 0) {
                MUST(Audio_LoadSong(
                    m_Songs[m_Gameplay.stage][g_Session->character]));
                Audio_StartSong();
            }
            m_Gameplay.background = GAMEPLAY_BG_TILES;
            Transition_StartStage(
                &m_Gameplay.assets->transition, m_Gameplay.stage,
                g_Session->character);
            Wait_Delay(&m_Gameplay.wait, 1);
            m_Gameplay.phase = GAMEPLAY_LOOP_DELAY;
            break;
        case GAMEPLAY_LOOP_DELAY:
            if (!Wait_Ready(&m_Gameplay.wait)) {
                return OK;
            }
            Input_KeepSample(sample);
            m_Gameplay.phase = GAMEPLAY_FRAME_START;
            break;
        case GAMEPLAY_FRAME_START:
            Input_Accumulate(sample);
            if (g_Session->demo != 0) {
                if (g_Input->actions == 0) {
                    const DEMO_DATA *const demo =
                        &m_Gameplay.assets->demos[g_Session->demo - 1];
                    Input_Keep(&(INPUT_FRAME) {
                        .actions = demo->actions[m_Gameplay.frame],
                        .focus = demo->focus[m_Gameplay.frame] != 0,
                    });
                    if (m_Gameplay.frame < 3996) {
                        m_Gameplay.phase = GAMEPLAY_STD;
                        break;
                    }
                }
                Fade_Begin(&m_Gameplay.fade, PALETTE_FADE_TO_BLACK, 10);
                m_Gameplay.phase = GAMEPLAY_DEMO_FADE;
                break;
            }
            m_Gameplay.phase = GAMEPLAY_STD;
            if ((g_Input->actions & GAME_KEY_CANCEL) != 0) {
                m_Gameplay.event = GAMEPLAY_PAUSE;
                Scene_Notify(SCENE_EVENT_PAUSE);
            }
            break;
        case GAMEPLAY_STD:
            if (m_Gameplay.std_active) {
                if (g_Background->speed == 0 && m_Gameplay.back_page == 1) {
                    m_Gameplay.event = GAMEPLAY_DIALOGUE_BEFORE_BOSS;
                    Scene_Notify(SCENE_EVENT_OPEN_DIALOGUE);
                    if (m_Gameplay.event != GAMEPLAY_RUNNING) {
                        return OK;
                    }
                    break;
                }
                m_Gameplay.std_frames++;
            }
            Midboss_Activate(m_Gameplay.frame);
            Stage_Update(m_Gameplay.frame, g_Midboss->active);
            m_Gameplay.phase = GAMEPLAY_BACKGROUND;
            break;
        case GAMEPLAY_BACKGROUND:
            MUST(M_Background());
            PointNumberPool_Update();
            EffectPool_UpdateCircles();
            SparkPool_Update();
            m_Gameplay.phase = GAMEPLAY_PLAYER;
            break;
        case GAMEPLAY_PLAYER: {
            Background_GetShotTail(&m_Gameplay.tail);
            const bool was_bombing = g_Bomb->active;
            const PLAYER_UPDATE update =
                Player_Update(*g_Input, m_Gameplay.homing, &m_Gameplay.tail);
            Background_SetShotTail(&m_Gameplay.tail);
            m_Gameplay.palette_changed |= update.palette_changed;
            if (!was_bombing && g_Bomb->active) {
                m_Gameplay.bomb_background = g_Boss->bombing_background;
            }
            m_Gameplay.phase = GAMEPLAY_SHOTS;
            if (update.result == PLAYER_GAME_OVER) {
                m_Gameplay.event = GAMEPLAY_GAME_OVER;
                Scene_Notify(SCENE_EVENT_OPEN_GAME_OVER);
            }
            break;
        }
        case GAMEPLAY_SHOTS: {
            ShotPool_Update(g_Player->options);
            bool hit = g_Player->hit;
            BulletPool_Update(
                g_Player->position, g_Player->invincibility, m_Gameplay.frame,
                m_Gameplay.scroll_active, &hit, &m_Gameplay.slowdown);
            if (hit) {
                Player_MarkHit();
            }
            RESULT result = EnemyPool_Update(
                g_Player->position, g_Bomb->active, m_Gameplay.frame,
                &m_Gameplay.homing, &hit);
            if (hit) {
                Player_MarkHit();
            }
            MUST(result);
            result = Midboss_Update(
                g_Player->position, g_Bomb->active, m_Gameplay.scroll_active,
                m_Gameplay.frame, &m_Gameplay.homing, &hit);
            if (hit) {
                Player_MarkHit();
            }
            MUST(result);
            m_Gameplay.phase = GAMEPLAY_BOSS;
            break;
        }
        case GAMEPLAY_BOSS:
            MUST(M_Boss());
            break;
        case GAMEPLAY_BOSS_WAIT:
            if (!Wait_Ready(&m_Gameplay.wait)) {
                return OK;
            }
            Boss_ResumeDeparture();
            m_Gameplay.phase = GAMEPLAY_BOSS;
            break;
        case GAMEPLAY_ITEMS: {
            ItemPool_Update(g_Player->position, g_Player->miss_time);
            bool hit = g_Player->hit;
            const RESULT result =
                BulletPool_UpdateGathers(g_Player->position, &hit);
            if (hit) {
                Player_MarkHit();
            }
            MUST(result);
            m_Gameplay.phase = GAMEPLAY_DRAW;
            break;
        }
        case GAMEPLAY_DRAW:
            MUST(M_Draw());
            Input_KeepSample(sample);
            m_Gameplay.slow_frames += Wait_Frames() >= m_Gameplay.slowdown;
            m_Gameplay.total_frames++;
            m_Gameplay.phase = GAMEPLAY_FRAME_WAIT;
            break;
        case GAMEPLAY_FRAME_WAIT:
            if (Wait_Frames() < m_Gameplay.slowdown) {
                return OK;
            }
            Wait_ResetFrame();
            m_Gameplay.slowdown = 1;
            m_Gameplay.phase = GAMEPLAY_FRAME_END;
            break;
        case GAMEPLAY_FRAME_END:
            if (m_Gameplay.palette_changed) {
                Palette_Show();
                m_Gameplay.palette_changed = false;
            }
            Background_Update(m_Gameplay.scroll_active);
            Video_AccessPage(m_Gameplay.front_page);
            Video_ShowPage(m_Gameplay.back_page);
            m_Gameplay.front_page = m_Gameplay.back_page;
            m_Gameplay.back_page ^= 1;
            Audio_UpdateEffects();
            m_Gameplay.frame++;
            const uint8_t lives = g_Session->lives;
            if (m_Gameplay.frame % (lives >= 10 ? 1000 : 6000 - lives * 500)
                == 0) {
                Performance_Raise(1);
            }
            if (Score_UpdateAndDraw() == SCORE_EXTEND_REACHED && lives <= 99) {
                Session_SetResources((uint8_t)(lives + 1), g_Session->bombs);
                BulletPool_SetClearTime(MAX(g_BulletPool->clear_time, 20));
                Hud_DrawLives(g_Session->lives);
                Transition_ShowPopup(TRANSITION_POPUP_EXTEND);
                Audio_PlayEffect(AUDIO_EFFECT_EXTEND);
            }
            if (m_Gameplay.next_stage) {
                Stage_End();
                Background_End();
                M_ClearStagePatterns();
                m_Gameplay.phase = GAMEPLAY_STAGE_START;
            } else if (m_Gameplay.quit) {
                m_Gameplay.event = GAMEPLAY_RETURN_OPENING;
                m_Gameplay.phase = GAMEPLAY_FINISHED;
                Scene_Notify(SCENE_EVENT_RETURN_OPENING);
            } else {
                m_Gameplay.phase = GAMEPLAY_FRAME_START;
            }
            break;
        case GAMEPLAY_DEMO_FADE:
            if (!Fade_Update(&m_Gameplay.fade)) {
                return OK;
            }
            m_Gameplay.event = GAMEPLAY_RETURN_OPENING;
            m_Gameplay.phase = GAMEPLAY_FINISHED;
            Scene_Notify(SCENE_EVENT_RETURN_OPENING);
            break;
        case GAMEPLAY_FINISHED:
            return OK;
        }
    }
    return OK;
}

RESULT Gameplay_Begin(const GAMEPLAY_ASSETS *const assets)
{
    ASSERT(!m_Gameplay.begun);
    memset(&m_Gameplay, 0, sizeof(m_Gameplay));
    m_Gameplay.assets = assets;
    m_Gameplay.phase = GAMEPLAY_STAGE_START;
    m_Gameplay.begun = true;
    const RESULT result = M_Begin(assets);
    m_Gameplay.failed = !IS_OK(result);
    return result;
}

RESULT Gameplay_Update(const INPUT_SAMPLE *const sample)
{
    ASSERT(m_Gameplay.begun && !m_Gameplay.failed);
    const RESULT result = M_Update(sample);
    m_Gameplay.failed = !IS_OK(result);
    return result;
}

void Gameplay_GetStatistics(RUN_STATISTICS *const out)
{
    ASSERT(m_Gameplay.begun && !m_Gameplay.failed);
    M_Statistics(out);
}

void Gameplay_ResumePause(const bool quit)
{
    ASSERT(m_Gameplay.begun && !m_Gameplay.failed);
    ASSERT(m_Gameplay.event == GAMEPLAY_PAUSE);
    m_Gameplay.quit |= quit;
    m_Gameplay.event = GAMEPLAY_RUNNING;
}

void Gameplay_ResumeGameOver(void)
{
    ASSERT(m_Gameplay.begun && !m_Gameplay.failed);
    ASSERT(m_Gameplay.event == GAMEPLAY_GAME_OVER);
    m_Gameplay.event = GAMEPLAY_RUNNING;
}

void Gameplay_ResumeDialogue(void)
{
    ASSERT(m_Gameplay.begun && !m_Gameplay.failed);
    ASSERT(
        m_Gameplay.event == GAMEPLAY_DIALOGUE_BEFORE_BOSS
        || m_Gameplay.event == GAMEPLAY_DIALOGUE_AFTER_BOSS
        || m_Gameplay.event == GAMEPLAY_DIALOGUE_BAD_ENDING);
    if (m_Gameplay.event == GAMEPLAY_DIALOGUE_BAD_ENDING) {
        Session_PrepareEnding(END_SEQUENCE_BAD);
        m_Gameplay.event = GAMEPLAY_ENDING;
        Scene_Notify(SCENE_EVENT_OPEN_MAIN_END_FADE);
        return;
    }
    m_Gameplay.background = GAMEPLAY_BG_TIMED_TILES;
    m_Gameplay.full_background_time = 2;
    if (m_Gameplay.event == GAMEPLAY_DIALOGUE_BEFORE_BOSS) {
        m_Gameplay.std_active = false;
        m_Gameplay.normal_boss_background = Boss_Activate();
        m_Gameplay.background = GAMEPLAY_BG_BOSS;
        uint8_t bgm_title = (uint8_t)(2 + m_Gameplay.stage * 2);
        if (m_Gameplay.stage == STAGE_FOUR
            && g_Session->character == CHARACTER_MARISA) {
            bgm_title = 16;
        }
        Transition_StartBossTitle(bgm_title);
    } else {
        Boss_ResumeDeparture();
    }
    m_Gameplay.event = GAMEPLAY_RUNNING;
}

void Gameplay_ClearStagePatterns(void)
{
    ASSERT(m_Gameplay.begun && !m_Gameplay.failed);
    ASSERT(m_Gameplay.event != GAMEPLAY_RUNNING);
    M_ClearStagePatterns();
}

RESULT Gameplay_AppendPatterns(const PATTERN_BANK *const bank)
{
    ASSERT(m_Gameplay.begun && !m_Gameplay.failed);
    ASSERT(m_Gameplay.event != GAMEPLAY_RUNNING);
    const RESULT result = M_AppendPatterns(bank);
    m_Gameplay.failed = !IS_OK(result);
    return result;
}

const PATTERN_IMAGE *Gameplay_GetPatterns(void)
{
    ASSERT(m_Gameplay.begun && !m_Gameplay.failed);
    return m_Gameplay.patterns;
}

void Gameplay_End(void)
{
    if (!m_Gameplay.begun) {
        return;
    }
    if (m_Gameplay.actors_started) {
        Stage_End();
        Background_End();
        Transition_End();
        EffectPool_Shutdown();
        LaserPool_End();
        PointNumberPool_End();
        SparkPool_End();
        Boss_End();
        Midboss_End();
        EnemyPool_End();
        ItemPool_End();
        Bomb_End();
        Player_End();
        BulletPool_End();
        ShotPool_End();
        Hud_End();
    }
    if (m_Gameplay.score_started) {
        Score_End();
    }
    if (m_Gameplay.performance_started) {
        Performance_End();
    }
    if (m_Gameplay.saves_started) {
        HighScores_EndProcess();
    }
    if (m_Gameplay.audio_started) {
        Audio_EndProcess();
    }
    if (m_Gameplay.irq_started) {
        Wait_EndProgram();
    }
    if (m_Gameplay.font_started) {
        Text_SetFont(nullptr, nullptr);
    }
    memset(&m_Gameplay, 0, sizeof(m_Gameplay));
}

void Gameplay_GetView(GAMEPLAY_VIEW *const out)
{
    memset(out, 0, sizeof(*out));
    if (!m_Gameplay.begun) {
        return;
    }
    out->active = true;
    out->actors_active = m_Gameplay.actors_started;
    out->frame = m_Gameplay.frame;
    out->std_frames = m_Gameplay.std_frames;
    out->total_frames = m_Gameplay.total_frames;
    out->slow_frames = m_Gameplay.slow_frames;
    out->rank = m_Gameplay.rank;
    out->slowdown = m_Gameplay.slowdown;
    out->scroll_active = m_Gameplay.scroll_active;
    if (m_Gameplay.score_started) {
        out->score = *g_Score;
    }
    if (m_Gameplay.actors_started) {
        out->player = *g_Player;
        out->shot_power = *g_ShotPower;
        out->boss_phase = Boss_GetPhase();
        out->midboss_active = g_Midboss->active;
        out->bomb_active = g_Bomb->active;
    }
}
