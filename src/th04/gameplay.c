#include "th04/gameplay.h"

#include "th04/assets/loaders/pictures.h"
#include "th04/audio.h"
#include "th04/bullets.h"
#include "th04/display/draw.h"
#include "th04/display/palette.h"
#include "th04/display/text.h"
#include "th04/display/video.h"
#include "th04/effects.h"
#include "th04/enemies.h"
#include "th04/items.h"
#include "th04/lasers.h"
#include "th04/midboss.h"
#include "th04/performance.h"
#include "th04/player.h"
#include "th04/point_numbers.h"
#include "th04/random.h"
#include "th04/saves.h"
#include "th04/scene.h"
#include "th04/score.h"
#include "th04/shots.h"
#include "th04/sparks.h"
#include "th04/stage.h"

#include "core/base/assert.h"
#include "core/base/utils.h"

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
    SESSION *session;
    WAIT_CLOCK *clock;
    INPUT_FRAME *input;
    PLAYER_ASSETS player_assets;
    PATTERN_IMAGE patterns[256];
    SHOT_TAIL_VALUES tail;
    MATH16_VECTOR homing;
    PALETTE_FADE fade;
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

static const char *const m_HeroPaths[] = {
    "main/MIKO.BFT",
    "main/MARI.BFT",
};

static const char *const m_EyePaths[] = {
    "main/EYE0.CDG", "main/EYE1.CDG", "main/EYE2.CDG",
    "main/EYE3.CDG", "main/EYE4.CDG",
};

static const char *const m_DemoPaths[] = {
    "main/DEMO1.REC",
    "main/DEMO2.REC",
    "main/DEMO3.REC",
    "main/DEMO4.REC",
};

static const char *const m_StagePatternPaths[] = {
    "main/ST00.BFT", "main/ST01.BFT", "main/ST02.BFT", "main/ST03.BFT",
    "main/ST04.BFT", "main/ST05.BFT", "main/ST06.BFT",
};

static const char *const m_TilePaths[] = {
    "main/ST00.MPN", "main/ST01.MPN", "main/ST02.MPN", "main/ST03.MPN",
    "main/ST04.MPN", "main/ST05.MPN", "main/ST06.MPN",
};

static const char *const m_MapPaths[] = {
    "main/ST00.MAP", "main/ST01.MAP", "main/ST02.MAP", "main/ST03.MAP",
    "main/ST04.MAP", "main/ST05.MAP", "main/ST06.MAP",
};

static const char *const m_ScriptPaths[] = {
    "main/ST00.STD", "main/ST01.STD", "main/ST02.STD", "main/ST03.STD",
    "main/ST04.STD", "main/ST05.STD", "main/ST06.STD",
};

static const char *const m_Songs[7][2] = {
    { "ST00", "ST10" }, { "ST01", "ST01" }, { "ST02", "ST02" },
    { "ST03", "ST03" }, { "ST04", "ST04" }, { "ST05", "ST05" },
    { "ST06", "ST06" },
};

static const TEXT_GLYPH m_Space = { .selector = ' ', .advance = 8 };

static RESULT M_LoadPatterns(
    VFS *const files, const char *const path, const ALLOCATOR *const allocator,
    const uint16_t first, const uint16_t count, PATTERN_BANK *const out)
{
    READER reader;
    MUST(Vfs_Open(files, path, VFS_STREAM, &reader));
    const RESULT result =
        Sprites_LoadPatterns(&reader, allocator, first, count, out);
    Reader_Close(&reader);
    return result;
}

static RESULT M_LoadTiles(
    VFS *const files, const char *const path, const ALLOCATOR *const allocator,
    TILE_IMAGES *const out)
{
    READER reader;
    MUST(Vfs_Open(files, path, VFS_STREAM, &reader));
    const RESULT result = Sprites_LoadTiles(&reader, allocator, out);
    Reader_Close(&reader);
    return result;
}

static RESULT M_LoadStage(
    VFS *const files, const STAGE stage, const ALLOCATOR *const allocator,
    GAMEPLAY_STAGE_ASSETS *const out)
{
    MUST(M_LoadPatterns(
        files, m_StagePatternPaths[stage], allocator, 0, 0, &out->patterns));
    MUST(Boss_Load(files, stage, allocator, &out->boss));
    MUST(M_LoadTiles(files, m_TilePaths[stage], allocator, &out->tiles));
    READER reader;
    MUST(Vfs_Open(files, m_MapPaths[stage], VFS_STREAM, &reader));
    RESULT result = Scripts_LoadMap(&reader, allocator, &out->map);
    Reader_Close(&reader);
    MUST(result);
    MUST(Vfs_Open(files, m_ScriptPaths[stage], VFS_STREAM, &reader));
    result = Scripts_LoadStage(&reader, allocator, &out->script);
    Reader_Close(&reader);
    MUST(result);
    MUST(Scripts_ValidateStage(&out->script, &out->map));
    if (stage == STAGE_FIVE) {
        MUST(Vfs_Open(files, "main/ST04.CDG", VFS_STREAM, &reader));
        result = Sprites_LoadCdg(&reader, allocator, &out->stars);
        Reader_Close(&reader);
        MUST(result);
        FAIL_IF(
            out->stars.width != 96 || out->stars.height != 80
                || out->stars.count != 1 || out->stars.layout != CDG_COLORS,
            "Invalid Stage 5 star bank");
    }
    return OK;
}

static RESULT M_Load(
    VFS *const files, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, GAMEPLAY_ASSETS *const out)
{
    READER reader;
    MUST(Vfs_Open(files, "main/GAMEFT.BFT", VFS_STREAM, &reader));
    BFNT gaiji;
    RESULT result = Bfnt_Load(&reader, &g_HeapAllocator, &gaiji);
    Reader_Close(&reader);
    MUST(result);
    result = Fonts_LoadGaiji(&gaiji, out->gaiji);
    Mem_Free((void *)gaiji.pixels);
    MUST(result);
    MUST(Pictures_LoadPalette(files, "main/EYE.RGB", out->eye_palette));
    for (size_t i = 0; i < ARRAY_SIZE(out->eyes); i++) {
        MUST(Vfs_Open(files, m_EyePaths[i], VFS_STREAM, &reader));
        result = Sprites_LoadCdg(&reader, allocator, &out->eyes[i]);
        Reader_Close(&reader);
        MUST(result);
        FAIL_IF(
            out->eyes[i].width != 384 || out->eyes[i].height != 176
                || out->eyes[i].count != 1 || out->eyes[i].layout != CDG_COLORS,
            "Invalid MAIN eye geometry or layout");
    }
    for (size_t i = 0; i < ARRAY_SIZE(out->heroes); i++) {
        MUST(M_LoadPatterns(
            files, m_HeroPaths[i], allocator, 0, 0, &out->heroes[i]));
        FAIL_IF(
            out->heroes[i].width != 32 || out->heroes[i].height != 48
                || out->heroes[i].count != 3,
            "Invalid MAIN hero bank");
    }
    MUST(M_LoadPatterns(files, "main/MIKOD.BFT", allocator, 0, 0, &out->death));
    MUST(M_LoadPatterns(
        files, "main/MIKO32.BFT", allocator, 16, 8, &out->large_patterns));
    MUST(M_LoadPatterns(
        files, "main/MIKO16.BFT", allocator, 0, 92, &out->small_patterns));
    FAIL_IF(
        out->death.width != 48 || out->death.height != 48
            || out->death.count != 1 || out->large_patterns.width != 32
            || out->large_patterns.height != 32
            || out->large_patterns.count != 24
            || out->small_patterns.width != 16
            || out->small_patterns.height != 16
            || out->small_patterns.count != 100,
        "Invalid MAIN shared pattern banks");
    for (CHARACTER character = CHARACTER_REIMU; character < CHARACTER_COUNT;
         character++) {
        MUST(Bomb_Load(
            files, character, &out->small_patterns, allocator,
            &out->bombs[character]));
    }
    MUST(Hud_Load(font, allocator, &out->hud));
    MUST(Transition_Load(files, font, allocator, &out->transition));
    MUST(StageBonus_Load(font, allocator, &out->bonus));
    for (STAGE stage = STAGE_ONE; stage <= STAGE_EXTRA; stage++) {
        MUST(M_LoadStage(files, stage, allocator, &out->stages[stage]));
    }
    MUST(M_LoadTiles(
        files, "main/ST10.MPN", allocator, &out->marisa_stage_one_tiles));
    MUST(Scripts_ValidateStage(&out->stages[0].script, &out->stages[0].map));
    FAIL_IF(
        out->marisa_stage_one_tiles.count
            < out->stages[0].map.required_tile_count,
        "Marisa stage map references missing tiles");
    for (size_t i = 0; i < ARRAY_SIZE(out->demos); i++) {
        MUST(Vfs_Open(files, m_DemoPaths[i], VFS_STREAM, &reader));
        result = Scripts_LoadDemo(&reader, allocator, &out->demos[i]);
        Reader_Close(&reader);
        MUST(result);
    }
    return OK;
}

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
    const SESSION *const session = m_Gameplay.session;
    HUD_VALUES values = {
        .character = session->character,
        .rank = m_Gameplay.rank,
        .lives = session->lives,
        .bombs = session->bombs,
        .point_items = g_Items->stage_points,
        .dream = g_Items->dream_score,
        .graze = g_Bullets->graze,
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
    Enemies_ResetPool();
    Bullets_ResetStage();
    Items_ResetPool();
    Sparks_ResetStage();
    PointNumbers_ResetStage();
    Effects_ResetStage();
    Boss_ResetPool();
    m_Gameplay.frame = 0;
    m_Gameplay.slowdown = 1;
    m_Gameplay.quit = false;
    m_Gameplay.next_stage = false;
    m_Gameplay.palette_changed = false;
    Player_SetBombDisabled(false);
    Player_ResetStage();
    Items_ResetStageCounters();
    m_Gameplay.std_active = true;
    m_Gameplay.scroll_active = true;
    Shots_ResetPool();
    Shots_ResetFiring();
    Shots_RefreshLevel();
    Random_Fill();
    Items_StartStage();
    Bomb_ResetStage();
    Sparks_SeedAngles();
    Hud_DrawScores(g_Score->digits, g_Score->high_score);
    Lasers_ResetStage();
    PointNumbers_ResetCursors();
    M_Hud();
    Boss_SetBombingBackground(BOSS_BACKGROUND_TILES_ALL);
}

static RESULT M_Begin(
    const GAMEPLAY_ASSETS *const assets, SESSION *const session,
    WAIT_CLOCK *const clock, INPUT_FRAME *const input)
{
    FAIL_IF(
        session->program != PROGRAM_MAIN
            || (session->stage != STAGE_ONE && session->stage != STAGE_EXTRA)
            || session->character < CHARACTER_REIMU
            || session->character >= CHARACTER_COUNT || session->shot < SHOT_A
            || session->shot >= SHOT_COUNT || session->options.rank < 0
            || session->options.rank > 3,
        "Invalid fresh MAIN session");
    Wait_Begin(clock, 0);
    m_Gameplay.irq_started = true;
    Video_ScrollUp(0);
    Video_ShowPage(0);
    Wait_ResetCount2(clock);
    m_Gameplay.eye = session->stage == STAGE_EXTRA ? 4 : session->options.rank;
    Text_Clear(TEXT_WHITE);
    Text_SetFont(assets->font, assets->gaiji);
    m_Gameplay.font_started = true;
    Palette_Init();
    MUST(Audio_BeginProcess(PROGRAM_MAIN, &session->options));
    m_Gameplay.audio_started = true;
    Saves_BeginProcess(PROGRAM_MAIN);
    m_Gameplay.saves_started = true;
    Session_InitGameplay(session);
    Session_SetResources(session, session->credit_lives, session->credit_bombs);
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
        Session_InitDemo(session);
    }
    FAIL_IF(
        session->stage > STAGE_EXTRA
            || (session->demo != 0 && session->stage == STAGE_EXTRA),
        "TH04 gameplay stage not connected: %u", session->stage + 1);
    const bool turbo = session->demo != 0 || session->stage == STAGE_EXTRA
        || session->options.turbo;
    Hud_Begin(&assets->hud);
    Shots_Begin(session->character, session->shot, &assets->small_patterns);
    Bullets_Begin(
        m_Gameplay.rank, turbo, &assets->small_patterns,
        &assets->large_patterns, &assets->heroes[session->character]);
    m_Gameplay.player_assets.hero = &assets->heroes[session->character];
    m_Gameplay.player_assets.death = &assets->death;
    m_Gameplay.player_assets.small_patterns = &assets->small_patterns;
    Player_Begin(session, &m_Gameplay.player_assets);
    Bomb_Begin(&assets->bombs[session->character], session->character);
    Items_Begin(session, &assets->small_patterns);
    Enemies_Begin(m_Gameplay.rank);
    Midboss_Begin();
    Boss_Begin();
    Sparks_Begin();
    PointNumbers_Begin();
    Lasers_Begin();
    Effects_Init();
    Transition_Begin();
    Background_SetMaskColor(0);
    Background_ResetStageEffects();
    m_Gameplay.actors_started = true;
    if (session->demo != 0) {
        Shots_SetPower(128);
    }
    return OK;
}

static void M_Invalidate(void)
{
    Transition_InvalidateTitles();
    Player_Invalidate();
    Shots_Invalidate();
    Enemies_Invalidate();
    Bullets_Invalidate();
    Items_Invalidate();
    Sparks_Invalidate();
    PointNumbers_Invalidate();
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
    const SESSION *const session = m_Gameplay.session;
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
    out->items_spawned = g_Items->spawned;
    out->items_collected = g_Items->collected;
    out->point_items_collected = g_Items->point_items;
    out->max_point_items_collected = g_Items->max_point_items;
    out->enemies_gone = g_Enemies->gone;
    out->enemies_killed = g_Enemies->killed;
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
        Session_AddGraze(m_Gameplay.session, g_Bullets->graze);
    }
    switch (step.event) {
    case TRANSITION_CONTINUE:
        break;
    case TRANSITION_DIALOGUE:
        if (m_Gameplay.stage == STAGE_EXTRA) {
            M_ClearStagePatterns();
        }
        m_Gameplay.event = m_Gameplay.stage == STAGE_FIVE
                && (g_Score->digits[0] != 0
                    || m_Gameplay.session->options.rank == 0)
            ? GAMEPLAY_DIALOGUE_BAD_ENDING
            : GAMEPLAY_DIALOGUE_AFTER_BOSS;
        Scene_Notify(
            m_Gameplay.event == GAMEPLAY_DIALOGUE_BAD_ENDING
                ? SCENE_EVENT_OPEN_DIALOGUE_BAD
                : SCENE_EVENT_OPEN_DIALOGUE);
        return OK;
    case TRANSITION_BONUS:
        StageBonus_AwardClear(
            &m_Gameplay.assets->bonus, m_Gameplay.session, m_Gameplay.stage,
            update.defeated);
        break;
    case TRANSITION_ALL_CLEAR:
        StageBonus_AwardAllClear(
            &m_Gameplay.assets->bonus, m_Gameplay.session, update.defeated);
        break;
    case TRANSITION_FADE:
        Audio_FadeSong(10);
        break;
    case TRANSITION_NEXT_STAGE:
        Session_AdvanceStage(m_Gameplay.session);
        m_Gameplay.quit = true;
        m_Gameplay.next_stage = true;
        Wait_Delay(&m_Gameplay.wait, m_Gameplay.clock, 1);
        m_Gameplay.phase = GAMEPLAY_BOSS_WAIT;
        return OK;
    case TRANSITION_END_GAME:
        Session_PrepareEnding(m_Gameplay.session, END_SEQUENCE_GOOD);
        m_Gameplay.event = GAMEPLAY_ENDING;
        Scene_Notify(SCENE_EVENT_OPEN_MAIN_END_FADE);
        return OK;
    case TRANSITION_END_EXTRA:
        Session_PrepareExtra(m_Gameplay.session);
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
    MUST(Enemies_Draw(m_Gameplay.patterns, m_Gameplay.scroll_active));
    Shots_Draw(m_Gameplay.frame, m_Gameplay.scroll_active);
    Player_Draw(m_Gameplay.frame, m_Gameplay.scroll_active);
    Bullets_DrawGathers(m_Gameplay.scroll_active);
    Sparks_Draw(m_Gameplay.scroll_active);
    Items_Draw(m_Gameplay.scroll_active);
    PointNumbers_Draw(m_Gameplay.scroll_active);
    Bullets_Draw(m_Gameplay.scroll_active);
    Effects_DrawCircles();
    Transition_UpdateOverlay(
        m_Gameplay.session->demo != 0, m_Gameplay.scroll_active);
    Transition_UpdatePopup();
    Effects_ApplyShake(m_Gameplay.frame);
    return OK;
}

static RESULT M_Update(const INPUT_SAMPLE *const sample)
{
    while (m_Gameplay.event == GAMEPLAY_RUNNING) {
        switch (m_Gameplay.phase) {
        case GAMEPLAY_STAGE_START:
            FAIL_IF(
                m_Gameplay.session->stage > STAGE_EXTRA,
                "TH04 gameplay stage not connected: %u",
                m_Gameplay.session->stage + 1);
            m_Gameplay.stage = m_Gameplay.session->stage;
            Session_SetResourceStage(m_Gameplay.session, m_Gameplay.stage);
            if (m_Gameplay.stage_started) {
                Wait_ResetCount2(m_Gameplay.clock);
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
            Palette_BeginFade(
                &m_Gameplay.fade, m_Gameplay.clock, PALETTE_BLACK_IN, 1);
            m_Gameplay.phase = GAMEPLAY_EYE_FADE;
            break;
        case GAMEPLAY_EYE_FADE:
            if (!Palette_UpdateFade(&m_Gameplay.fade, m_Gameplay.clock)) {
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
            if (m_Gameplay.clock->count2 < 128) {
                return OK;
            }
            Palette_BeginFade(
                &m_Gameplay.fade, m_Gameplay.clock, PALETTE_BLACK_OUT, 1);
            m_Gameplay.phase = GAMEPLAY_STAGE_FADE;
            break;
        case GAMEPLAY_STAGE_FADE:
            if (!Palette_UpdateFade(&m_Gameplay.fade, m_Gameplay.clock)) {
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
            if (m_Gameplay.session->demo == 0) {
                MUST(Audio_LoadSong(
                    m_Songs[m_Gameplay.stage][m_Gameplay.session->character]));
                Audio_StartSong();
            }
            m_Gameplay.background = GAMEPLAY_BG_TILES;
            Transition_StartStage(
                &m_Gameplay.assets->transition, m_Gameplay.stage,
                m_Gameplay.session->character);
            Wait_Delay(&m_Gameplay.wait, m_Gameplay.clock, 1);
            m_Gameplay.phase = GAMEPLAY_LOOP_DELAY;
            break;
        case GAMEPLAY_LOOP_DELAY:
            if (!Wait_IsReady(&m_Gameplay.wait, m_Gameplay.clock)) {
                return OK;
            }
            Input_Reset(m_Gameplay.input, sample);
            m_Gameplay.phase = GAMEPLAY_FRAME_START;
            break;
        case GAMEPLAY_FRAME_START:
            Input_Accumulate(m_Gameplay.input, sample);
            if (m_Gameplay.session->demo != 0) {
                if (m_Gameplay.input->actions == 0) {
                    const DEMO_DATA *const demo =
                        &m_Gameplay.assets->demos[m_Gameplay.session->demo - 1];
                    m_Gameplay.input->actions = demo->actions[m_Gameplay.frame];
                    m_Gameplay.input->focus =
                        demo->focus[m_Gameplay.frame] != 0;
                    if (m_Gameplay.frame < 3996) {
                        m_Gameplay.phase = GAMEPLAY_STD;
                        break;
                    }
                }
                Palette_BeginFade(
                    &m_Gameplay.fade, m_Gameplay.clock, PALETTE_BLACK_OUT, 10);
                m_Gameplay.phase = GAMEPLAY_DEMO_FADE;
                break;
            }
            m_Gameplay.phase = GAMEPLAY_STD;
            if ((m_Gameplay.input->actions & GAME_KEY_CANCEL) != 0) {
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
            PointNumbers_Update();
            Effects_UpdateCircles();
            Sparks_Update();
            m_Gameplay.phase = GAMEPLAY_PLAYER;
            break;
        case GAMEPLAY_PLAYER: {
            Background_GetShotTail(&m_Gameplay.tail);
            const bool was_bombing = g_Bomb->active;
            const PLAYER_UPDATE update = Player_Update(
                *m_Gameplay.input, m_Gameplay.homing, &m_Gameplay.tail);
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
            Shots_Update(g_Player->options);
            bool hit = g_Player->hit;
            Bullets_Update(
                g_Player->position, g_Player->invincibility, m_Gameplay.frame,
                m_Gameplay.scroll_active, &hit, &m_Gameplay.slowdown);
            if (hit) {
                Player_MarkHit();
            }
            RESULT result = Enemies_Update(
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
            if (!Wait_IsReady(&m_Gameplay.wait, m_Gameplay.clock)) {
                return OK;
            }
            Boss_ResumeDeparture();
            m_Gameplay.phase = GAMEPLAY_BOSS;
            break;
        case GAMEPLAY_ITEMS: {
            Items_Update(g_Player->position, g_Player->miss_time);
            bool hit = g_Player->hit;
            const RESULT result =
                Bullets_UpdateGathers(g_Player->position, &hit);
            if (hit) {
                Player_MarkHit();
            }
            MUST(result);
            m_Gameplay.phase = GAMEPLAY_DRAW;
            break;
        }
        case GAMEPLAY_DRAW:
            MUST(M_Draw());
            Input_Reset(m_Gameplay.input, sample);
            m_Gameplay.slow_frames +=
                m_Gameplay.clock->count1 >= m_Gameplay.slowdown;
            m_Gameplay.total_frames++;
            m_Gameplay.phase = GAMEPLAY_FRAME_WAIT;
            break;
        case GAMEPLAY_FRAME_WAIT:
            if (m_Gameplay.clock->count1 < m_Gameplay.slowdown) {
                return OK;
            }
            Wait_ResetCount(m_Gameplay.clock);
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
            const uint8_t lives = m_Gameplay.session->lives;
            if (m_Gameplay.frame % (lives >= 10 ? 1000 : 6000 - lives * 500)
                == 0) {
                Performance_Raise(1);
            }
            if (Score_UpdateAndDraw() == SCORE_EXTEND_REACHED && lives <= 99) {
                Session_SetResources(
                    m_Gameplay.session, (uint8_t)(lives + 1),
                    m_Gameplay.session->bombs);
                Bullets_SetClearTime(MAX(g_Bullets->clear_time, 20));
                Hud_DrawLives(m_Gameplay.session->lives);
                Transition_ShowPopup(TRANSITION_POPUP_EXTEND);
                Audio_PlayEffect(7);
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
            if (!Palette_UpdateFade(&m_Gameplay.fade, m_Gameplay.clock)) {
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

RESULT Gameplay_Load(
    VFS *const files, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, GAMEPLAY_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    const RESULT result = M_Load(files, font, allocator, out);
    if (!IS_OK(result)) {
        Gameplay_Free(out, allocator);
        return result;
    }
    out->font = font;
    return OK;
}

void Gameplay_Free(
    GAMEPLAY_ASSETS *const assets, const ALLOCATOR *const allocator)
{
    ASSERT(m_Gameplay.assets != assets);
    for (size_t i = 0; i < ARRAY_SIZE(assets->eyes); i++) {
        Sprites_Free(&assets->eyes[i], allocator);
    }
    for (size_t i = 0; i < ARRAY_SIZE(assets->heroes); i++) {
        Sprites_FreePatterns(&assets->heroes[i], allocator);
        Bomb_Free(&assets->bombs[i], allocator);
    }
    Sprites_FreePatterns(&assets->death, allocator);
    Sprites_FreePatterns(&assets->large_patterns, allocator);
    Sprites_FreePatterns(&assets->small_patterns, allocator);
    Hud_Free(&assets->hud, allocator);
    Transition_Free(&assets->transition, allocator);
    StageBonus_Free(&assets->bonus, allocator);
    for (size_t i = 0; i < ARRAY_SIZE(assets->stages); i++) {
        GAMEPLAY_STAGE_ASSETS *const stage = &assets->stages[i];
        Scripts_FreeStage(&stage->script, allocator);
        Scripts_FreeMap(&stage->map, allocator);
        Sprites_FreeTiles(&stage->tiles, allocator);
        Sprites_FreePatterns(&stage->patterns, allocator);
        Boss_Free(&stage->boss, allocator);
        Sprites_Free(&stage->stars, allocator);
    }
    Sprites_FreeTiles(&assets->marisa_stage_one_tiles, allocator);
    for (size_t i = 0; i < ARRAY_SIZE(assets->demos); i++) {
        Scripts_FreeDemo(&assets->demos[i], allocator);
    }
    memset(assets, 0, sizeof(*assets));
}

RESULT Gameplay_Begin(
    const GAMEPLAY_ASSETS *const assets, SESSION *const session,
    WAIT_CLOCK *const clock, INPUT_FRAME *const input)
{
    ASSERT(!m_Gameplay.begun);
    memset(&m_Gameplay, 0, sizeof(m_Gameplay));
    m_Gameplay.assets = assets;
    m_Gameplay.session = session;
    m_Gameplay.clock = clock;
    m_Gameplay.input = input;
    m_Gameplay.phase = GAMEPLAY_STAGE_START;
    m_Gameplay.begun = true;
    const RESULT result = M_Begin(assets, session, clock, input);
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
        Session_PrepareEnding(m_Gameplay.session, END_SEQUENCE_BAD);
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
            && m_Gameplay.session->character == CHARACTER_MARISA) {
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
        Effects_Shutdown();
        Lasers_End();
        PointNumbers_End();
        Sparks_End();
        Boss_End();
        Midboss_End();
        Enemies_End();
        Items_End();
        Bomb_End();
        Player_End();
        Bullets_End();
        Shots_End();
        Hud_End();
    }
    if (m_Gameplay.score_started) {
        Score_End();
    }
    if (m_Gameplay.performance_started) {
        Performance_End();
    }
    if (m_Gameplay.saves_started) {
        Saves_EndProcess();
    }
    if (m_Gameplay.audio_started) {
        Audio_EndProcess();
    }
    if (m_Gameplay.irq_started) {
        Wait_End(m_Gameplay.clock);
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
