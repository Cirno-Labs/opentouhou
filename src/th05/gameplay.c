#include "th05/gameplay.h"

#include "th05/audio.h"
#include "th05/background.h"
#include "th05/bomb.h"
#include "th05/boss.h"
#include "th05/bullet_pool.h"
#include "th05/curve_bullets.h"
#include "th05/display/draw.h"
#include "th05/display/fade.h"
#include "th05/display/text.h"
#include "th05/display/video.h"
#include "th05/effect_pool.h"
#include "th05/enemy_pool.h"
#include "th05/high_scores.h"
#include "th05/hud.h"
#include "th05/item_pool.h"
#include "th05/laser_pool.h"
#include "th05/midboss.h"
#include "th05/performance.h"
#include "th05/player.h"
#include "th05/point_number_pool.h"
#include "th05/scene.h"
#include "th05/score.h"
#include "th05/shot_pool.h"
#include "th05/spark_pool.h"
#include "th05/stage.h"
#include "th05/stage_bonus.h"
#include "th05/transition.h"
#include "th05/wait.h"

#include "core/base/assert.h"
#include "core/base/utils.h"
#include "pc98/zun/palette.h"
#include "pc98/zun/random.h"

#include <string.h>

// Runs MAIN: stage setup behind the eye catch, then the frame loop, one
// stage after another. The boss trigger and the boss's departure hand over
// to the dialogue scene, which demos skip; the departures after Stage 6
// and the Extra Stage fade out into MAINE's ending.

typedef enum {
    GAMEPLAY_RUNNING,
    GAMEPLAY_OUT_OF_LIVES,
    GAMEPLAY_ABORT_GAME,
    GAMEPLAY_PAUSE,
    GAMEPLAY_DEMO_END,
    GAMEPLAY_DIALOGUE_BEFORE_BOSS,
    GAMEPLAY_DIALOGUE_AFTER_BOSS,
    GAMEPLAY_DIALOGUE_SURVIVOR,
    GAMEPLAY_RUN_OVER,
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
    GAMEPLAY_UPDATE,
    GAMEPLAY_ACTORS,
    GAMEPLAY_BOSS,
    GAMEPLAY_BOSS_WAIT,
    GAMEPLAY_ITEMS,
    GAMEPLAY_DRAW,
    GAMEPLAY_FRAME_WAIT,
    GAMEPLAY_FRAME_END,
    GAMEPLAY_DEMO_FADE,
    GAMEPLAY_ENDING_FADE,
    GAMEPLAY_FINISHED,
} GAMEPLAY_PHASE;

static struct {
    const GAMEPLAY_ASSETS *assets;
    // The recording a demo plays from.
    const DEMO_DATA *demo;
    PLAYER_ASSETS player_assets;
    BFNT_PATTERN_IMAGE patterns[256];
    MATH16_VECTOR homing;
    FADE fade;
    WAIT wait;
    GAMEPLAY_PHASE phase;
    GAMEPLAY_EVENT event;
    BOSS_BACKGROUND boss_background;
    BOSS_BACKGROUND bomb_background;
    STAGE stage;
    GAMEPLAY counters;
    uint16_t pattern_count;
    uint8_t front_page;
    uint8_t back_page;
    bool palette_changed;
    bool std_active;
    bool boss_active;
    bool quit;
    bool next_stage;
    bool failed;
    bool irq_started;
    bool audio_started;
    bool saves_started;
    bool score_started;
    bool performance_started;
    bool font_started;
} m_Gameplay;

const GAMEPLAY *const g_Gameplay = &m_Gameplay.counters;

static const MUSIC_ID m_Songs[STAGE_EXTRA + 1] = {
    MUSIC_ST00, MUSIC_ST01, MUSIC_ST02, MUSIC_ST03,
    MUSIC_ST04, MUSIC_ST05, MUSIC_ST06,
};

// A stage demo ends four frames before its recording does.
#define M_DEMO_END_FRAME 4996

static const TEXT_GLYPH m_Space = { .selector = ' ', .advance = 8 };

// The keys that a demo's recording replaces; any other key ends it.
static const uint16_t m_MovementKeys = GAME_KEY_UP | GAME_KEY_DOWN
    | GAME_KEY_LEFT | GAME_KEY_RIGHT | GAME_KEY_UP_LEFT | GAME_KEY_UP_RIGHT
    | GAME_KEY_DOWN_LEFT | GAME_KEY_DOWN_RIGHT;

static RESULT M_AppendPatterns(
    const BFNT_PATTERN_BANK *const bank, const uint16_t first)
{
    FAIL_IF(
        bank->bytes == nullptr || bank->count == 0 || bank->width == 0
            || bank->width % 8 != 0 || bank->height == 0
            || first != m_Gameplay.pattern_count
            || bank->count > 256 - m_Gameplay.pattern_count,
        "Invalid MAIN pattern bank or capacity");
    if (bank->has_palette) {
        Palette_Import(bank->palette);
    }
    for (uint16_t i = 0; i < bank->count; i++) {
        m_Gameplay.patterns[m_Gameplay.pattern_count++] =
            (BFNT_PATTERN_IMAGE) { bank, i };
    }
    return OK;
}

static void M_Hud(void)
{
    const SESSION *const session = g_Session;
    HUD_VALUES values = {
        .character = session->character,
        .rank = m_Gameplay.counters.rank,
        .lives = session->lives,
        .bombs = session->bombs,
        .stage_point_items = g_ItemPool->stage_points,
        .extend_point_items = g_ItemPool->extend_points,
        .dream = g_ItemPool->dream,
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
        for (uint32_t i = 0; i < VIDEO_VISIBLE_SIZE; i++) {
            Video_WritePixel(i, 0, 1);
        }
    }
}

// The original's per-stage reset of the counters, pools and HUD.
static void M_ResetStage(void)
{
    ShotPool_ResetPool();
    LaserPool_ResetStage();
    EnemyPool_ResetPool();
    SparkPool_ResetStage();
    BulletPool_ResetStage();
    ItemPool_ResetPool();
    PointNumberPool_ResetStage();
    EffectPool_ResetStage();
    m_Gameplay.counters.frame = 0;
    m_Gameplay.counters.slowdown = 1;
    m_Gameplay.quit = false;
    m_Gameplay.palette_changed = false;
    Player_SetBombDisabled(false);
    Player_ResetStage();
    ItemPool_ResetStageCounters();
    ShotPool_ResetFiring();
    m_Gameplay.std_active = true;
    m_Gameplay.boss_active = false;
    m_Gameplay.counters.scroll_active = true;
    ShotPool_RefreshLevel();
    Random_Fill(RANDOM_FILL_BACKWARD);
    Random_Rewind();
    ItemPool_StartStage();
    Bomb_ResetStage((uint8_t)m_Gameplay.stage);
    SparkPool_SeedAngles();
    Hud_DrawScores(g_Score->digits, g_Score->high_score);
    PointNumberPool_ResetCursors();
    M_Hud();
    Boss_SetBombingBackground(BOSS_BACKGROUND_TILES_ALL);
}

static RESULT M_Begin(const GAMEPLAY_ASSETS *const assets)
{
    const SESSION *const session = g_Session;
    FAIL_IF(
        (session->stage != STAGE_ONE && session->stage != STAGE_EXTRA)
            || session->character < CHARACTER_REIMU
            || session->character >= CHARACTER_COUNT
            || session->options.rank < 0 || session->options.rank > 3,
        "Invalid fresh MAIN session");
    const uint8_t demo = session->demo;
    FAIL_IF(demo > SESSION_DEMO_COUNT, "Invalid MAIN demo");
    m_Gameplay.irq_started = true;
    Video_ScrollUp(0);
    Video_ShowPage(0);
    Wait_ResetCount2();
    Text_Clear(TEXT_WHITE);
    Text_SetFont(assets->font);
    Text_SetGaiji(assets->gaiji);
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
    // Stage demos play Lunatic, the Extra demo the Extra Stage.
    const bool extra_demo = demo == SESSION_DEMO_COUNT;
    const bool extra = session->stage == STAGE_EXTRA || extra_demo;
    uint8_t rank = (uint8_t)session->options.rank;
    if (extra) {
        rank = 4;
    } else if (demo != 0) {
        rank = 3;
    }
    m_Gameplay.counters.rank = rank;
    const bool turbo = extra || demo != 0 || session->options.turbo;
    m_Gameplay.score_started = true;
    MUST(Score_Begin(
        session->character, m_Gameplay.counters.rank, session->score));
    Performance_Begin(m_Gameplay.counters.rank);
    m_Gameplay.performance_started = true;
    if (demo != 0) {
        Session_InitDemo();
        m_Gameplay.demo = &assets->demos[demo - 1];
    }
    const BFNT_PATTERN_BANK *const small =
        &assets->small_patterns[session->character];
    Hud_Begin(&assets->hud);
    ShotPool_Begin(session->character, m_Gameplay.counters.rank, extra, small);
    BulletPool_Begin(
        m_Gameplay.counters.rank, turbo, &assets->large_patterns,
        GAMEPLAY_LARGE_FIRST);
    m_Gameplay.player_assets.hero = &assets->heroes[session->character];
    m_Gameplay.player_assets.death = &assets->death;
    m_Gameplay.player_assets.small_patterns = small;
    Player_Begin(&m_Gameplay.player_assets);
    Bomb_Begin(&assets->bombs[session->character], session->character);
    ItemPool_Begin(m_Gameplay.counters.rank, small);
    EnemyPool_Begin(m_Gameplay.counters.rank);
    Midboss_Begin();
    Boss_Begin();
    StageBonus_Begin();
    SparkPool_Begin();
    PointNumberPool_Begin();
    LaserPool_Begin();
    CurveBullets_Begin(&assets->curve_bullets);
    EffectPool_Init();
    Transition_Begin();
    Background_SetMaskColor(0);
    Background_ResetStageEffects();
    m_Gameplay.counters.actors_started = true;
    if (demo != 0 && !extra_demo) {
        ShotPool_SetPower(128);
    }
    return OK;
}

static RESULT M_StartStage(void)
{
    const GAMEPLAY_ASSETS *const assets = m_Gameplay.assets;
    const CHARACTER character = g_Session->character;
    const GAMEPLAY_STAGE_ASSETS *const current =
        &assets->stages[m_Gameplay.stage];
    if (m_Gameplay.pattern_count == 0) {
        MUST(M_AppendPatterns(&assets->heroes[character], GAMEPLAY_HERO_FIRST));
        MUST(M_AppendPatterns(&assets->death, GAMEPLAY_DEATH_FIRST));
        MUST(M_AppendPatterns(&assets->large_patterns, GAMEPLAY_LARGE_FIRST));
        MUST(M_AppendPatterns(
            &assets->small_patterns[character], GAMEPLAY_SMALL_FIRST));
        MUST(M_AppendPatterns(
            assets->bombs[character].patterns, GAMEPLAY_BOMB_FIRST));
    }
    MUST(M_AppendPatterns(&current->patterns, GAMEPLAY_STAGE_FIRST));
    // The stage's boss setup registers its BMT, the boss's sprites, next.
    // Stage 6 has none.
    if (current->boss.intro.count != 0) {
        MUST(M_AppendPatterns(&current->boss.intro, m_Gameplay.pattern_count));
    }
    Midboss_StartStage(m_Gameplay.stage);
    Boss_Reset();
    Boss_StartStage(&current->boss, m_Gameplay.counters.rank);
    // Stage 6 loads no tiles: Stage 5's stay, and Shinki's backdrop covers
    // them from the first frame, bombing or not.
    const TILE_IMAGES *tiles = &current->tiles;
    if (m_Gameplay.stage == STAGE_SIX) {
        tiles = &assets->stages[STAGE_FIVE].tiles;
        m_Gameplay.boss_background = BOSS_BACKGROUND_SHINKI;
        Boss_SetBombingBackground(BOSS_BACKGROUND_SHINKI);
    } else {
        Palette_Import(tiles->palette);
        Palette_Show();
    }
    MUST(Background_Begin(
        m_Gameplay.stage, &current->script, &current->map, tiles));
    MUST(Stage_Begin(&current->script));
    Video_AccessPage(0);
    return OK;
}

static void M_Statistics(RUN_STATISTICS *const out)
{
    memset(out, 0, sizeof(*out));
    memcpy(out->score, g_Score->digits, sizeof(out->score));
    out->stage_frames = m_Gameplay.counters.std_frames;
    out->items_spawned = g_ItemPool->spawned;
    out->items_collected = g_ItemPool->collected;
    out->point_items_collected = g_ItemPool->point_items;
    out->max_point_items_collected = g_ItemPool->max_point_items;
    out->enemies_gone = g_EnemyPool->gone;
    out->enemies_killed = g_EnemyPool->killed;
    out->slow_frames = m_Gameplay.counters.slow_frames;
    out->frames = m_Gameplay.counters.total_frames;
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
    BOSS_TILES tiles = BOSS_TILES_NONE;
    MUST(Boss_DrawBackground(
        background, m_Gameplay.patterns, m_Gameplay.counters.frame, &tiles,
        &m_Gameplay.palette_changed));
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
    } else if (m_Gameplay.boss_active || m_Gameplay.stage == STAGE_SIX) {
        MUST(M_DrawBackground(m_Gameplay.boss_background));
    } else {
        M_Invalidate();
    }
    return OK;
}

static void M_MarkHit(const bool hit)
{
    if (hit) {
        Player_MarkHit();
    }
}

static SHOT_BOMB M_Bomb(void)
{
    return (SHOT_BOMB) { .frame = g_Bomb->frame, .player = g_Player->position };
}

// The midboss's and the boss's view of the frame; page is the page that the
// frame draws to.
static BOSS_INPUT M_BossInput(const SHOT_BOMB *const bomb)
{
    return (BOSS_INPUT) {
        .player = g_Player->position,
        .bomb = g_Bomb->active ? bomb : nullptr,
        .frame = m_Gameplay.counters.frame,
        .rank = m_Gameplay.counters.rank,
        .page = m_Gameplay.back_page,
    };
}

// Updates the player. Losing the last life suspends the frame here for
// Game Over, which a continue resumes with the shots.
static void M_UpdatePlayer(void)
{
    const bool was_bombing = g_Bomb->active;
    const PLAYER_UPDATE update =
        Player_Update(*g_Input, m_Gameplay.counters.frame, Boss_GetPhase());
    m_Gameplay.palette_changed |= update.palette_changed;
    if (!was_bombing && g_Bomb->active) {
        m_Gameplay.bomb_background = g_Boss->bombing_background;
    }
    if (update.result == PLAYER_GAME_OVER) {
        m_Gameplay.event = GAMEPLAY_OUT_OF_LIVES;
        Scene_Notify(SCENE_EVENT_OUT_OF_LIVES);
    }
}

// Updates the actors after the player in the original's order, from the
// shots through the enemies.
static RESULT M_UpdateActors(void)
{
    GAMEPLAY *const counters = &m_Gameplay.counters;
    const MATH16_VECTOR player = g_Player->position;
    ShotPool_Update(m_Gameplay.homing);
    M_MarkHit(LaserPool_Update(player, g_BulletPool->clear_time != 0));
    bool hit = g_Player->hit;
    BulletPool_Update(
        player, g_Player->invincibility, counters->frame,
        counters->scroll_active, &hit, &counters->slowdown);
    ItemPool_AddPointDrops();
    M_MarkHit(hit);
    const SHOT_BOMB bomb = M_Bomb();
    const SHOT_BOMB *const bombing = g_Bomb->active ? &bomb : nullptr;
    hit = g_Player->hit;
    RESULT result = EnemyPool_Update(
        player, bombing, counters->frame, &m_Gameplay.homing, &hit);
    M_MarkHit(hit);
    MUST(result);
    const BOSS_INPUT input = M_BossInput(&bomb);
    hit = g_Player->hit;
    result = Midboss_Update(&input, &m_Gameplay.homing, &hit);
    M_MarkHit(hit);
    return result;
}

// Applies a departure frame's operations; reports whether the frame goes
// on to the items.
static RESULT M_Depart(const BOSS_UPDATE *const update, bool *const done)
{
    const TRANSITION_STEP step = update->departure;
    const uint8_t rank = m_Gameplay.counters.rank;
    *done = true;
    if (step.set_tone) {
        Palette_SetToneQuiet(step.tone);
        m_Gameplay.palette_changed = true;
    }
    if (step.add_graze) {
        Session_AddGraze(g_BulletPool->graze);
    }
    if (step.record_stage_score) {
        Session_RecordStageScore(g_Score->digits);
    }
    switch (step.event) {
    case TRANSITION_CONTINUE:
        break;
    case TRANSITION_DIALOGUE:
        *done = false;
        if (g_Session->demo != 0) {
            Fade_Begin(&m_Gameplay.fade, PALETTE_FADE_TO_BLACK, 8);
            m_Gameplay.phase = GAMEPLAY_DEMO_FADE;
            break;
        }
        m_Gameplay.event = GAMEPLAY_DIALOGUE_AFTER_BOSS;
        Scene_Notify(SCENE_EVENT_DIALOGUE);
        break;
    case TRANSITION_BONUS:
        StageBonus_AwardClear(
            &m_Gameplay.assets->bonus, rank, update->defeated);
        break;
    case TRANSITION_ALL_CLEAR:
        StageBonus_AwardAllClear(
            &m_Gameplay.assets->bonus, rank, update->defeated);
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
        *done = false;
        break;
    case TRANSITION_END_GAME:
    case TRANSITION_END_EXTRA:
        Session_PrepareEnding(
            step.event == TRANSITION_END_EXTRA, g_Score->digits[0] != 0);
        Audio_FadeSong(4);
        Fade_Begin(&m_Gameplay.fade, PALETTE_FADE_TO_BLACK, 16);
        m_Gameplay.phase = GAMEPLAY_ENDING_FADE;
        *done = false;
        break;
    }
    return OK;
}

// Runs the boss's frame and applies what it asks of the player and the
// stage.
static RESULT M_Boss(void)
{
    const SHOT_BOMB bomb = M_Bomb();
    const BOSS_INPUT input = M_BossInput(&bomb);
    bool hit = g_Player->hit;
    BOSS_UPDATE update = {};
    const RESULT result = Boss_Update(
        &input, &m_Gameplay.homing, &hit, &m_Gameplay.counters.slowdown,
        &update);
    M_MarkHit(hit);
    m_Gameplay.palette_changed |= update.palette_changed;
    MUST(result);
    if (update.invincibility != 0) {
        Player_SetInvincibility(update.invincibility);
    }
    if (update.disable_bombs) {
        Player_SetBombDisabled(true);
    }
    bool done = false;
    MUST(M_Depart(&update, &done));
    if (update.survivor != BOSS_SURVIVOR_NONE) {
        // The boss runs again after the dialogue to finish the frame.
        m_Gameplay.event = GAMEPLAY_DIALOGUE_SURVIVOR;
        Scene_Notify(SCENE_EVENT_DIALOGUE);
    } else if (done) {
        m_Gameplay.phase = GAMEPLAY_ITEMS;
    }
    return OK;
}

static void M_UpdateItems(void)
{
    const MATH16_VECTOR player = g_Player->position;
    ItemPool_Update(player, g_Player->miss_time);
    bool hit = g_Player->hit;
    BulletPool_UpdateGathers(player, &hit);
    M_MarkHit(hit);
}

static RESULT M_Draw(void)
{
    GAMEPLAY *const counters = &m_Gameplay.counters;
    const uint8_t boss_phase = Boss_GetPhase();
    MUST(Background_DrawStage(
        counters->frame, boss_phase, Boss_GetPhaseFrame(), m_Gameplay.patterns,
        &counters->scroll_active, &m_Gameplay.palette_changed));
    if (g_Bomb->active) {
        const BOMB_FRAME_RESULT bomb = Bomb_UpdateAndDraw(
            counters->frame, g_Background->scroll_line, g_Player->position,
            boss_phase);
        if (bomb.scroll != BOMB_SCROLL_KEEP) {
            counters->scroll_active = bomb.scroll == BOMB_SCROLL_RESUME;
        }
        m_Gameplay.palette_changed |= bomb.palette_changed;
        if (g_Bomb->background == BOMB_BACKGROUND_CURRENT) {
            m_Gameplay.bomb_background = g_Boss->bombing_background;
        }
    }
    MUST(Boss_DrawForeground(
        m_Gameplay.patterns, counters->frame, &m_Gameplay.palette_changed));
    MUST(Midboss_Draw(
        m_Gameplay.patterns, counters->frame, counters->scroll_active));
    MUST(EnemyPool_Draw(m_Gameplay.patterns, counters->scroll_active));
    ShotPool_Draw(counters->scroll_active);
    const int16_t color = Player_Draw(counters->frame, counters->scroll_active);
    MUST(Boss_DrawCustomBullets(m_Gameplay.patterns, color));
    LaserPool_Draw();
    BulletPool_DrawGathers(counters->scroll_active);
    SparkPool_Draw(counters->scroll_active);
    ItemPool_Draw(counters->scroll_active);
    PointNumberPool_Draw(counters->scroll_active);
    BulletPool_Draw(m_Gameplay.patterns, counters->scroll_active);
    EffectPool_DrawCircles();
    const uint8_t demo = g_Session->demo;
    const bool stage_demo = demo != 0 && demo != SESSION_DEMO_COUNT;
    Transition_UpdateOverlay(stage_demo, counters->scroll_active);
    Transition_UpdatePopup();
    EffectPool_ApplyShake(counters->frame);
    return OK;
}

static void M_StartStageSetup(void)
{
    m_Gameplay.stage = g_Session->stage;
    Wait_ResetCount2();
    M_ClearPages();
    Video_AccessPage(0);
    Video_ShowPage(0);
    Palette_Import(m_Gameplay.assets->eye_palette);
    Palette_Show();
    Palette_SetTone(0);
    M_ClearPages();
    Transition_ClearText();
    M_ResetStage();
    M_Hud();
    Palette_SetTone(0);
    // Centered as a 288x176 image, whatever size the file gives.
    Draw_OpaqueSprite(&m_Gameplay.assets->eye, 0, 80, 112);
    Fade_Begin(&m_Gameplay.fade, PALETTE_FADE_FROM_BLACK, 1);
}

static void M_ShowStage(void)
{
    Palette_SetTone(100);
    Transition_CoverText();
    Background_DrawAll();
    m_Gameplay.front_page = 0;
    m_Gameplay.back_page = 1;
    Video_AccessPage(1);
    Video_ShowPage(0);
    Background_DrawAll();
    // Stage demos keep OP's song.
    const uint8_t demo = g_Session->demo;
    if (demo == 0 || demo == SESSION_DEMO_COUNT) {
        Audio_LoadSong(m_Songs[m_Gameplay.stage]);
        Audio_StartSong();
    }
    const GAMEPLAY_STAGE_ASSETS *const current =
        &m_Gameplay.assets->stages[m_Gameplay.stage];
    Transition_StartStage(
        &m_Gameplay.assets->transition, &current->titles, m_Gameplay.stage);
    m_Gameplay.counters.slowdown = 1;
    Wait_Delay(&m_Gameplay.wait, 1);
}

// Hands the stage over to its boss once the pre-boss dialogue is done.
static void M_ActivateBoss(void)
{
    m_Gameplay.std_active = false;
    m_Gameplay.boss_background = Boss_Activate();
    m_Gameplay.boss_active = true;
    Transition_StartBossTitle();
}

// Demos skip the pre-boss dialogue. Only the Extra demo is long enough to
// get there: it loads what _DM06.TX2 would have and goes on with the
// second half of its recording from frame 0.
static RESULT M_SkipDialogueBeforeBoss(void)
{
    MUST(Gameplay_ClearStagePatterns());
    MUST(Gameplay_AppendBossPatterns(0));
    MUST(Gameplay_AppendBossPatterns(1));
    Audio_LoadSong(MUSIC_ST06B);
    Audio_StartSong();
    m_Gameplay.demo = &m_Gameplay.assets->extra_demo_end;
    m_Gameplay.counters.frame = 0;
    M_ActivateBoss();
    return OK;
}

// Replaces the frame's input with the demo's while only movement keys are
// held. Any other key, or a stage demo's end, fades out back to OP; the
// Extra demo plays to the end of its recording.
static void M_PlayDemo(void)
{
    const uint8_t demo = g_Session->demo;
    const DEMO_DATA *const data = m_Gameplay.demo;
    const uint16_t frame = m_Gameplay.counters.frame;
    const uint16_t other = (uint16_t)(g_Input->actions & ~m_MovementKeys);
    if (other == 0 && frame < data->frame_count) {
        Input_Keep(&(INPUT_FRAME) {
            .actions = data->actions[frame],
            .focus = data->focus[frame] != 0,
        });
        if (demo == SESSION_DEMO_COUNT || frame < M_DEMO_END_FRAME) {
            m_Gameplay.phase = GAMEPLAY_STD;
            return;
        }
    }
    Fade_Begin(&m_Gameplay.fade, PALETTE_FADE_TO_BLACK, 8);
    m_Gameplay.phase = GAMEPLAY_DEMO_FADE;
}

// Flips the pages and advances the frame after the frame's wait.
static void M_EndFrame(void)
{
    GAMEPLAY *const counters = &m_Gameplay.counters;
    if (m_Gameplay.palette_changed) {
        Palette_Show();
        m_Gameplay.palette_changed = false;
    }
    Background_Update(&counters->scroll_active);
    Video_AccessPage(m_Gameplay.front_page);
    Video_ShowPage(m_Gameplay.back_page);
    m_Gameplay.front_page = m_Gameplay.back_page;
    m_Gameplay.back_page ^= 1;
    Audio_UpdateEffects();
    counters->frame++;
    if ((counters->frame & 4095) == 0) {
        Performance_Raise(1);
    }
    Score_UpdateAndDraw();
}

static RESULT M_Update(const INPUT_SAMPLE *const sample)
{
    GAMEPLAY *const counters = &m_Gameplay.counters;
    while (m_Gameplay.event == GAMEPLAY_RUNNING) {
        switch (m_Gameplay.phase) {
        case GAMEPLAY_STAGE_START:
            M_StartStageSetup();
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
            M_ShowStage();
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
                M_PlayDemo();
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
                    if (g_Session->demo != 0) {
                        MUST(M_SkipDialogueBeforeBoss());
                        break;
                    }
                    m_Gameplay.event = GAMEPLAY_DIALOGUE_BEFORE_BOSS;
                    Scene_Notify(SCENE_EVENT_DIALOGUE);
                    return OK;
                }
                counters->std_frames++;
            }
            if (Stage_IsActive()) {
                Midboss_Activate(counters->frame);
            }
            Stage_Update(counters->frame, g_Midboss->active);
            m_Gameplay.phase = GAMEPLAY_UPDATE;
            break;
        case GAMEPLAY_UPDATE:
            MUST(M_Background());
            PointNumberPool_Update();
            EffectPool_UpdateCircles();
            SparkPool_Update();
            m_Gameplay.phase = GAMEPLAY_ACTORS;
            M_UpdatePlayer();
            break;
        case GAMEPLAY_ACTORS:
            MUST(M_UpdateActors());
            m_Gameplay.phase = GAMEPLAY_BOSS;
            break;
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
        case GAMEPLAY_ITEMS:
            M_UpdateItems();
            m_Gameplay.phase = GAMEPLAY_DRAW;
            break;
        case GAMEPLAY_DRAW:
            MUST(M_Draw());
            Input_KeepSample(sample);
            counters->slow_frames +=
                g_BulletPool->slowed || Wait_Frames() >= counters->slowdown;
            counters->total_frames++;
            m_Gameplay.phase = GAMEPLAY_FRAME_WAIT;
            break;
        case GAMEPLAY_FRAME_WAIT:
            if (Wait_Frames() < counters->slowdown) {
                return OK;
            }
            Wait_ResetFrame();
            counters->slowdown = 1;
            m_Gameplay.phase = GAMEPLAY_FRAME_END;
            break;
        case GAMEPLAY_FRAME_END:
            M_EndFrame();
            if (m_Gameplay.next_stage) {
                Stage_End();
                Background_End();
                m_Gameplay.pattern_count = GAMEPLAY_STAGE_FIRST;
                m_Gameplay.next_stage = false;
                m_Gameplay.phase = GAMEPLAY_STAGE_START;
            } else if (m_Gameplay.quit) {
                m_Gameplay.event = GAMEPLAY_ABORT_GAME;
                m_Gameplay.phase = GAMEPLAY_FINISHED;
                Scene_Notify(SCENE_EVENT_ABORT_GAME);
            } else {
                m_Gameplay.phase = GAMEPLAY_FRAME_START;
            }
            break;
        case GAMEPLAY_DEMO_FADE:
            if (!Fade_Update(&m_Gameplay.fade)) {
                return OK;
            }
            m_Gameplay.event = GAMEPLAY_DEMO_END;
            m_Gameplay.phase = GAMEPLAY_FINISHED;
            Scene_Notify(SCENE_EVENT_DONE);
            break;
        case GAMEPLAY_ENDING_FADE:
            if (!Fade_Update(&m_Gameplay.fade)) {
                return OK;
            }
            m_Gameplay.event = GAMEPLAY_RUN_OVER;
            m_Gameplay.phase = GAMEPLAY_FINISHED;
            Scene_Notify(SCENE_EVENT_RUN_OVER);
            break;
        case GAMEPLAY_FINISHED:
            return OK;
        }
    }
    return OK;
}

RESULT Gameplay_Begin(const GAMEPLAY_ASSETS *const assets)
{
    ASSERT(!m_Gameplay.counters.begun);
    memset(&m_Gameplay, 0, sizeof(m_Gameplay));
    m_Gameplay.assets = assets;
    m_Gameplay.phase = GAMEPLAY_STAGE_START;
    m_Gameplay.counters.begun = true;
    const RESULT result = M_Begin(assets);
    m_Gameplay.failed = !IS_OK(result);
    return result;
}

RESULT Gameplay_Update(const INPUT_SAMPLE *const sample)
{
    ASSERT(m_Gameplay.counters.begun && !m_Gameplay.failed);
    const RESULT result = M_Update(sample);
    m_Gameplay.failed = !IS_OK(result);
    return result;
}

void Gameplay_GetStatistics(RUN_STATISTICS *const out)
{
    ASSERT(m_Gameplay.counters.begun && !m_Gameplay.failed);
    M_Statistics(out);
}

void Gameplay_ResumePause(const bool quit)
{
    ASSERT(m_Gameplay.counters.begun && !m_Gameplay.failed);
    ASSERT(m_Gameplay.event == GAMEPLAY_PAUSE);
    m_Gameplay.quit |= quit;
    m_Gameplay.event = GAMEPLAY_RUNNING;
}

void Gameplay_ResumeGameOver(void)
{
    ASSERT(m_Gameplay.counters.begun && !m_Gameplay.failed);
    ASSERT(m_Gameplay.event == GAMEPLAY_OUT_OF_LIVES);
    m_Gameplay.event = GAMEPLAY_RUNNING;
}

void Gameplay_ResumeDialogue(void)
{
    ASSERT(m_Gameplay.counters.begun && !m_Gameplay.failed);
    switch (m_Gameplay.event) {
    case GAMEPLAY_DIALOGUE_BEFORE_BOSS:
        M_ActivateBoss();
        break;
    case GAMEPLAY_DIALOGUE_AFTER_BOSS:
        Boss_ResumeDeparture();
        break;
    case GAMEPLAY_DIALOGUE_SURVIVOR:
        Transition_StartSurvivorTitle(g_Boss->survivor == BOSS_SURVIVOR_YUKI);
        break;
    default:
        ASSERT(false);
    }
    m_Gameplay.event = GAMEPLAY_RUNNING;
}

RESULT Gameplay_ClearStagePatterns(void)
{
    ASSERT(m_Gameplay.counters.begun && !m_Gameplay.failed);
    const GAMEPLAY_ASSETS *const assets = m_Gameplay.assets;
    const bool extra = m_Gameplay.stage == STAGE_EXTRA;
    const uint16_t first = extra ? GAMEPLAY_SHARED_FIRST : GAMEPLAY_STAGE_FIRST;
    const size_t count = ARRAY_SIZE(m_Gameplay.patterns) - first;
    memset(
        &m_Gameplay.patterns[first], 0, count * sizeof(m_Gameplay.patterns[0]));
    m_Gameplay.pattern_count = first;
    if (extra) {
        const BOMB_ASSETS *const bomb = &assets->bombs[g_Session->character];
        MUST(M_AppendPatterns(&assets->extra_patterns, first));
        MUST(M_AppendPatterns(bomb->patterns, GAMEPLAY_BOMB_FIRST));
    }
    return OK;
}

RESULT Gameplay_AppendBossPatterns(const uint8_t bank)
{
    ASSERT(m_Gameplay.counters.begun && !m_Gameplay.failed);
    const BOSS_ASSETS *const boss =
        &m_Gameplay.assets->stages[m_Gameplay.stage].boss;
    FAIL_IF(bank >= boss->sprite_banks, "Stage has no boss bank %u", bank);
    return M_AppendPatterns(&boss->sprites[bank], m_Gameplay.pattern_count);
}

BOSS_SURVIVOR Gameplay_GetSurvivor(void)
{
    ASSERT(m_Gameplay.counters.begun);
    return g_Boss->survivor;
}

const BFNT_PATTERN_IMAGE *Gameplay_GetPatterns(void)
{
    ASSERT(m_Gameplay.counters.begun && !m_Gameplay.failed);
    return m_Gameplay.patterns;
}

void Gameplay_End(void)
{
    if (!m_Gameplay.counters.begun) {
        return;
    }
    if (m_Gameplay.counters.actors_started) {
        Stage_End();
        Background_End();
        Transition_End();
        EffectPool_Shutdown();
        CurveBullets_End();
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
        Text_SetFont(nullptr);
        Text_SetGaiji(nullptr);
    }
    memset(&m_Gameplay, 0, sizeof(m_Gameplay));
}
