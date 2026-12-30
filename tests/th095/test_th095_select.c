#include "tests/gfx_recorder.h"
#include "tests/test.h"
#include "tests/th095/th095_menu_setup.h"
#include "th095/anm.h"
#include "th095/menu.h"
#include "th095/progress.h"
#include "th095/saves.h"
#include "th095/scenes/select.h"
#include "th095/session.h"
#include "th095/sound.h"

#include "core/base/hook.h"
#include "stg/chain.h"

#include <stdio.h>
#include <string.h>

// Counts the levels that a new file shows: the open one and two locked.
#define M_NEW_FILE_LEVELS 3
// title.anm's scripts of the record panel: the last two digits of the best
// shot's score, and the last two of the attempts.
#define M_SCRIPT_SCORE_TENS 90
#define M_SCRIPT_SCORE_ONES 91
#define M_SCRIPT_ATTEMPTS_THOUSANDS 96
#define M_SCRIPT_ATTEMPTS_TENS 98
#define M_SCRIPT_ATTEMPTS_ONES 99
#define M_SCRIPT_BEST_SHOT 18
// title.anm's first digit sprites of the score and of the attempts.
#define M_SPRITE_ORANGE_ZERO 39
#define M_SPRITE_GREEN_ZERO 75
// title.anm's texture that holds the best shot.
#define M_BEST_SHOT_TEXTURE ANM_SLOT_TEXTURE(MENU_ANM_SLOT, 1)
#define M_SHOT_WIDTH 4
#define M_SHOT_HEIGHT 2
#define M_SHOT_SCENE 1
// Bounds the calcs that the loader takes for a portrait, a card and a best
// shot, with the best shot's reveal.
#define M_LOAD_CALCS 8
// The calcs from the pick until the select gives way to the scene, and the
// interrupt that dismisses the menu's sprites then.
#define M_LAUNCH_CALCS 40
#define M_DISMISS_INTERRUPT 1
// Runs between the select's calc and the ANM update's, which takes the
// sprites' interrupts.
#define M_PROBE_PRIORITY 5

static const BUTTONS_SAMPLE m_Aim = { .aim = true };
static const BUTTONS_SAMPLE m_Left = { .left = true };
static const BUTTONS_SAMPLE m_Right = { .right = true };
static const BUTTONS_SAMPLE m_Down = { .down = true };
static const BUTTONS_SAMPLE m_Photo = { .photo = true };
static int32_t m_Starts;
static SELECT_PICK m_Picked;
static SOUND_FADE_CHANGE m_StartFade;
static float m_StartFadeSeconds;

static void M_OnStartStage(void *, void *const data)
{
    m_Starts++;
    m_Picked = *(const SELECT_PICK *)data;
    m_StartFade = g_SoundEvents->fade;
    m_StartFadeSeconds = g_SoundEvents->fade_seconds;
}

// Chooses the title's entry under the cursor, Game Start on a new title.
static void M_ChooseSelect(void)
{
    MenuSetup_Choose(g_Menu->cursor.selection);
    CHECK_EQ_INT(g_Menu->screen, MENU_SCREEN_SELECT);
}

static void M_OpenSelect(const char *const case_name)
{
    MenuSetup_Start(case_name);
    M_ChooseSelect();
}

// Returns the number of the sprite that script shows.
static int32_t M_SpriteOf(const int32_t script)
{
    const ANM_VM *const vm = Menu_Find(script);
    CHECK(vm != nullptr && vm->sprite_data != nullptr);
    return (int32_t)(vm->sprite_data - Anm_GetFile(MENU_ANM_SLOT)->sprites);
}

static bool M_IsShown(const int32_t script)
{
    const ANM_VM *const vm = Menu_Find(script);
    CHECK(vm != nullptr);
    return vm->shown;
}

// Returns the fourth pixel of the best shot's texture as it was uploaded.
static const uint8_t *M_ShotPixel(void)
{
    const IMAGE *const image =
        GfxRecorder_TextureImage(Anm_GetTexture(M_BEST_SHOT_TEXTURE));
    CHECK(image != nullptr);
    return image->pixels + 3 * 4;
}

static uint8_t M_ShotRed(void)
{
    return M_ShotPixel()[0];
}

// Puts a score file in memory whose first level holds a best shot of 4 by
// 2 BGR pixels in scene M_SHOT_SCENE, with score 1234 and 42 attempts, then
// loads it as start-up does.
static void M_LoadFixture(void)
{
    uint8_t pixels[M_SHOT_WIDTH * M_SHOT_HEIGHT * 3];
    for (size_t i = 0; i < sizeof(pixels); i++) {
        pixels[i] = (uint8_t)(0x11 * (i % 16));
    }
    BEST_SHOT shot = {
        .format = BEST_SHOT_FORMAT_COMMENT_PIXELS,
        .bytes_per_pixel = 3,
        .level = 1,
        .scene = M_SHOT_SCENE + 1,
        .width = M_SHOT_WIDTH,
        .height = M_SHOT_HEIGHT,
        .score = 1234,
        .pixels = pixels,
    };
    memcpy(shot.comment, "comment", sizeof("comment"));
    Saves_PutBestShot(&shot);
    SCORE_FILE file;
    Saves_ResetScoreFile(&file);
    SCORE_RECORD *const record = &file.records[M_SHOT_SCENE];
    record->saved = true;
    record->high_score = 1234;
    record->best_shot.score = 1234;
    record->best_shot_time = 1;
    record->best_shot_checksum = Saves_ChecksumBestShot(&shot);
    record->attempts = 42;
    Saves_PutScoreRecords(file.records, &file.settings);
    Progress_Load();
}

TEST(a_new_file_shows_three_levels_and_cancel_goes_back)
{
    MenuSetup_Start("new_file");
    const int32_t entry = g_Menu->cursor.selection;
    M_ChooseSelect();
    CHECK_EQ_INT(g_Menu->cursor.count, M_NEW_FILE_LEVELS);
    CHECK_EQ_INT(g_Menu->cursor.selection, 0);
    MenuSetup_PressTo(m_Aim, MENU_SCREEN_MAIN);
    CHECK_EQ_INT(g_Menu->cursor.selection, entry);
    MenuSetup_Stop();
}

TEST(left_and_right_turn_the_levels_around)
{
    M_OpenSelect("levels");
    MenuSetup_PressTo(m_Right, MENU_SCREEN_SELECT);
    CHECK_EQ_INT(g_Menu->cursor.selection, 1);
    MenuSetup_PressTo(m_Left, MENU_SCREEN_SELECT);
    CHECK_EQ_INT(g_Menu->cursor.selection, 0);
    MenuSetup_PressTo(m_Left, MENU_SCREEN_SELECT);
    CHECK_EQ_INT(g_Menu->cursor.selection, M_NEW_FILE_LEVELS - 1);
    MenuSetup_Stop();
}

TEST(down_walks_the_scenes_of_an_open_level_around)
{
    M_OpenSelect("scenes");
    const int32_t count = Saves_CountScenes(0);
    for (int32_t i = 1; i <= count; i++) {
        MenuSetup_Press(m_Down);
        CHECK_EQ_INT(g_Progress->settings.last_scene, i % count);
    }
    CHECK_EQ_INT(g_Progress->settings.last_level, 0);
    MenuSetup_Stop();
}

TEST(a_pick_starts_the_stage_in_the_next_calc)
{
    m_Starts = 0;
    CHECK(Result_Log(
        Hook_Subscribe(SELECT_EVENT_START_STAGE, M_OnStartStage, nullptr),
        LOG_LEVEL_ERROR));
    M_OpenSelect("pick");
    MenuSetup_Tick(m_Photo);
    CHECK_EQ_INT(g_Menu->screen, MENU_SCREEN_LAUNCH_STAGE);
    CHECK_EQ_INT(m_Starts, 0);
    MenuSetup_Tick(g_MenuNoInput);
    CHECK_EQ_INT(m_Starts, 1);
    CHECK_EQ_INT(m_Picked.level, 0);
    CHECK_EQ_INT(m_Picked.scene, 0);
    MenuSetup_Tick(g_MenuNoInput);
    CHECK_EQ_INT(m_Starts, 1);
    Hook_Clear();
    MenuSetup_Stop();
}

TEST(the_launch_fades_the_music_over_two_seconds)
{
    m_StartFade = SOUND_FADE_KEEP;
    CHECK(Result_Log(
        Hook_Subscribe(SELECT_EVENT_START_STAGE, M_OnStartStage, nullptr),
        LOG_LEVEL_ERROR));
    M_OpenSelect("fade");
    MenuSetup_Tick(m_Photo);
    MenuSetup_Tick(g_MenuNoInput);
    CHECK_EQ_INT(m_StartFade, SOUND_FADE_OUT);
    CHECK(m_StartFadeSeconds == 2.0f);
    Hook_Clear();
    MenuSetup_Stop();
}

static int32_t m_MusicCalc;
static char m_MusicPath[64];

static void M_OnMusic(void *, void *const data)
{
    m_MusicCalc = g_Menu->timer.current;
    snprintf(m_MusicPath, sizeof(m_MusicPath), "%s", *(const char **)data);
}

TEST(the_launch_plays_the_scene_music_as_it_gives_way)
{
    M_OpenSelect("music");
    m_MusicCalc = 0;
    CHECK(Result_Log(
        Hook_Subscribe(SOUND_EVENT_MUSIC, M_OnMusic, nullptr),
        LOG_LEVEL_ERROR));
    MenuSetup_Tick(m_Photo);
    for (int32_t i = 1; i < M_LAUNCH_CALCS; i++) {
        MenuSetup_Tick(g_MenuNoInput);
    }
    CHECK_EQ_INT(m_MusicCalc, 0);
    MenuSetup_Tick(g_MenuNoInput);
    CHECK_EQ_INT(m_MusicCalc, M_LAUNCH_CALCS);
    CHECK_EQ_STR(m_MusicPath, Session_GetMusicPath());
    Hook_Clear();
    MenuSetup_Stop();
}

static int32_t m_DismissCalcs;

// Counts in *holding those of the menu's sprites, the version sprite with
// them, that hold the dismiss interrupt, and returns how many there are.
static int32_t M_CountSprites(int32_t *const holding)
{
    const ANM_VM *vms[MENU_SCRIPT_COUNT + 1];
    for (int32_t i = 0; i < MENU_SCRIPT_COUNT; i++) {
        vms[i] = Menu_Find(i);
    }
    vms[MENU_SCRIPT_COUNT] = Anm_Find(g_Menu->version);
    int32_t count = 0;
    *holding = 0;
    for (int32_t i = 0; i <= MENU_SCRIPT_COUNT; i++) {
        if (vms[i] != nullptr) {
            count++;
            *holding += vms[i]->pending_interrupt == M_DISMISS_INTERRUPT;
        }
    }
    return count;
}

// Counts the calcs after which every sprite of the menu holds the dismiss
// interrupt.
static CHAIN_STATUS M_CountDismissed(void *const arg)
{
    int32_t holding;
    const int32_t count = M_CountSprites(&holding);
    m_DismissCalcs += count > 1 && holding == count;
    return CHAIN_CONTINUE;
}

TEST(the_launch_dismisses_the_menu_as_the_scene_starts)
{
    m_DismissCalcs = 0;
    M_OpenSelect("dismiss");
    CHAIN_ELEM probe;
    Chain_InitElem(&probe, M_CountDismissed, nullptr);
    CHECK(Result_Log(Chain_AddCalc(&probe, M_PROBE_PRIORITY), LOG_LEVEL_ERROR));
    MenuSetup_Tick(m_Photo);
    for (int32_t i = 1; i < M_LAUNCH_CALCS; i++) {
        MenuSetup_Tick(g_MenuNoInput);
    }
    CHECK_EQ_INT(m_DismissCalcs, 0);
    MenuSetup_Tick(g_MenuNoInput);
    CHECK_EQ_INT(m_DismissCalcs, 1);
    Chain_Remove(&probe);
    MenuSetup_Stop();
}

TEST(a_locked_level_picks_nothing)
{
    M_OpenSelect("locked");
    MenuSetup_PressTo(m_Right, MENU_SCREEN_SELECT);
    CHECK_EQ_INT(g_Menu->cursor.selection, 1);
    MenuSetup_Press(m_Photo);
    CHECK_EQ_INT(g_Menu->screen, MENU_SCREEN_SELECT);
    CHECK_EQ_INT(g_Menu->cursor.selection, 1);
    MenuSetup_Stop();
}

TEST(the_record_panel_shows_the_scene_under_the_cursor)
{
    MenuSetup_Start("record");
    M_LoadFixture();
    M_ChooseSelect();
    CHECK_EQ_INT(M_SpriteOf(M_SCRIPT_ATTEMPTS_ONES), M_SPRITE_GREEN_ZERO);
    CHECK(!M_IsShown(M_SCRIPT_ATTEMPTS_TENS));
    MenuSetup_Press(m_Down);
    CHECK_EQ_INT(M_SpriteOf(M_SCRIPT_SCORE_TENS), M_SPRITE_ORANGE_ZERO + 3);
    CHECK_EQ_INT(M_SpriteOf(M_SCRIPT_SCORE_ONES), M_SPRITE_ORANGE_ZERO + 4);
    CHECK_EQ_INT(M_SpriteOf(M_SCRIPT_ATTEMPTS_TENS), M_SPRITE_GREEN_ZERO + 4);
    CHECK_EQ_INT(M_SpriteOf(M_SCRIPT_ATTEMPTS_ONES), M_SPRITE_GREEN_ZERO + 2);
    CHECK(M_IsShown(M_SCRIPT_ATTEMPTS_TENS));
    CHECK(!M_IsShown(M_SCRIPT_ATTEMPTS_THOUSANDS));
    MenuSetup_Stop();
}

TEST(the_loader_puts_a_best_shot_soon_after_the_ask)
{
    MenuSetup_Start("best_shot");
    M_LoadFixture();
    M_ChooseSelect();
    CHECK_EQ_INT(M_ShotRed(), 0x00);
    MenuSetup_Tick(m_Down);
    CHECK_EQ_INT(M_ShotRed(), 0x00);
    int32_t calcs = 0;
    while (M_ShotRed() == 0x00 && calcs < M_LOAD_CALCS) {
        MenuSetup_Tick(g_MenuNoInput);
        calcs++;
    }
    // The fourth pixel's BGR bytes are 0x99 0xaa 0xbb.
    const uint8_t *const pixel = M_ShotPixel();
    CHECK_EQ_INT(pixel[0], 0xbb);
    CHECK_EQ_INT(pixel[1], 0xaa);
    CHECK_EQ_INT(pixel[2], 0x99);
    CHECK_EQ_INT(pixel[3], 0xff);
    while (!M_IsShown(M_SCRIPT_BEST_SHOT) && calcs < M_LOAD_CALCS) {
        MenuSetup_Tick(g_MenuNoInput);
        calcs++;
    }
    CHECK(M_IsShown(M_SCRIPT_BEST_SHOT));
    const ANM_VM *const vm = Menu_Find(M_SCRIPT_BEST_SHOT);
    CHECK_EQ_INT((int32_t)vm->sprite_width, M_SHOT_WIDTH);
    CHECK_EQ_INT((int32_t)vm->sprite_height, M_SHOT_HEIGHT);
    CHECK(vm->sprite_data->u1 == M_SHOT_WIDTH / 256.0f);
    MenuSetup_Stop();
}
