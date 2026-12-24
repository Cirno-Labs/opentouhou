#include "tests/gfx_recorder.h"
#include "tests/msg_builder.h"
#include "tests/test.h"
#include "tests/test_engine_file.h"
#include "tests/test_strings.h"
#include "tests/th07/fakes/fake.h"
#include "tests/th07/th07_anm_builder.h"
#include "tests/th07/th07_data.h"
#include "tests/th07/th07_gui_setup.h"
#include "th07/anm.h"
#include "th07/ascii.h"
#include "th07/enemy.h"
#include "th07/engine_config.h"
#include "th07/game_time.h"
#include "th07/gui.h"
#include "th07/playfield.h"
#include "th07/progress.h"
#include "th07/scene.h"
#include "th07/session.h"
#include "th07/sound.h"
#include "th07/strings.h"

#include "core/base/memory.h"
#include "core/gfx.h"
#include "core/image.h"
#include "core/io/writer.h"
#include "stg/timer.h"

#include <string.h>

#define M_FRONT_SLOT 0x15
#define M_SNAPSHOT_TEXTURE_SLOT 4
#define M_FRONT_SCRIPT 0x600
#define M_LOADING_SCRIPT 0x61e
#define M_SNAPSHOT_SCRIPT 0x725
#define M_TILE_SCRIPT 0x726 // and 0x727, in a checkerboard
#define M_TITLE_SCRIPT 0x800
#define M_NAMEPLATE_SCRIPT 0x702
#define M_BOMB_NAME_SCRIPT 0x704
#define M_SPELL_NAME_SCRIPT 0x705
#define M_PLAYER_PORTRAIT 0x4a0
#define M_BOMB_PORTRAIT_SCRIPT 0x4a1
#define M_BOSS_PORTRAIT_SCRIPT 0x4a2
#define M_SPELL_PORTRAIT_SCRIPT 0x4a3
#define M_BOMB_GLOW_SCRIPT 0x4a4
#define M_SPELL_GLOW_SCRIPT 0x4a5
#define M_BOMB_FRAME_SCRIPT 0x4a6
#define M_SPELL_FRAME_SCRIPT 0x4a7
#define M_GLOW_SPRITE 0x4ac
#define M_BOSS_PORTRAIT_SPRITE 0x4ad
#define M_SCORE_DIGIT_SPRITE 0x84
#define M_STAGE_CLEAR_MSG 1
#define M_PORTRAITS_MSG 2
#define M_SKIP 0x100
#define M_BONUS_POPUP_FRAMES 250
#define M_NOTICE_POPUP_FRAMES 180
#define M_SPELL_BONUS_POPUP_FRAMES 280

#define M_SPRITE_OP 3
#define M_DELETE_OP 1
#define M_POS_OP 6
#define M_STOP_OP 20
#define M_LABEL_OP 21
#define M_TEXT_SLOT 0
#define M_BAR_APPEAR_FRAMES 100
#define M_BAR_LEAVE_FRAMES 100

// Adds the boss bar's script: it waits at a stop, runs for
// M_BAR_APPEAR_FRAMES at interrupt 1 and for M_BAR_LEAVE_FRAMES at
// interrupt 2.
static void M_AddBarScript(ANM_BUILDER_ANM *const anm, const int32_t id)
{
    const int32_t s = AnmBuilder_BeginScript(anm, id);
    const uint32_t first = 0;
    const uint32_t second = 1;
    const uint32_t appear = 1;
    const uint32_t leave = 2;
    const int16_t shown = M_BAR_APPEAR_FRAMES;
    const int16_t gone = M_BAR_APPEAR_FRAMES + M_BAR_LEAVE_FRAMES;
    AnmBuilder_Instr(anm, s, M_SPRITE_OP, 0, 0, &first, 1);
    AnmBuilder_Instr(anm, s, M_STOP_OP, 0, 0, nullptr, 0);
    AnmBuilder_Instr(anm, s, M_LABEL_OP, 0, 0, &appear, 1);
    AnmBuilder_Instr(anm, s, M_SPRITE_OP, 0, 0, &second, 1);
    AnmBuilder_Instr(anm, s, M_STOP_OP, shown, 0, nullptr, 0);
    AnmBuilder_Instr(anm, s, M_LABEL_OP, shown, 0, &leave, 1);
    AnmBuilder_Instr(anm, s, M_SPRITE_OP, shown, 0, &first, 1);
    AnmBuilder_Instr(anm, s, M_STOP_OP, gone, 0, nullptr, 0);
    AnmBuilder_End(anm, s);
}

// Adds a script that shows sprite 0 and ends after frames.
static void M_AddEndingScript(
    ANM_BUILDER_ANM *const anm, const int32_t id, const int16_t frames)
{
    const int32_t s = AnmBuilder_BeginScript(anm, id);
    const uint32_t first = 0;
    AnmBuilder_Instr(anm, s, M_SPRITE_OP, 0, 0, &first, 1);
    AnmBuilder_Instr(anm, s, M_DELETE_OP, frames, 0, nullptr, 0);
    AnmBuilder_End(anm, s);
}

// Adds GuiSetup_AddScript's script placed at x, y, such as the spell score
// bar's, whose digits then draw inside the viewport.
static void M_AddPlacedScript(
    ANM_BUILDER_ANM *const anm, const int32_t id, const float x, const float y)
{
    const int32_t s = AnmBuilder_BeginScript(anm, id);
    const uint32_t first = 0;
    const uint32_t second = 1;
    const uint32_t label = GUI_SETUP_LABEL;
    uint32_t pos[3] = {};
    memcpy(&pos[0], &x, 4);
    memcpy(&pos[1], &y, 4);
    AnmBuilder_Instr(anm, s, M_SPRITE_OP, 0, 0, &first, 1);
    AnmBuilder_Instr(anm, s, M_POS_OP, 0, 0, pos, 3);
    AnmBuilder_Instr(anm, s, M_STOP_OP, 0, 0, nullptr, 0);
    AnmBuilder_Instr(anm, s, M_LABEL_OP, 0, 0, &label, 1);
    AnmBuilder_Instr(anm, s, M_SPRITE_OP, 0, 0, &second, 1);
    AnmBuilder_Instr(anm, s, M_STOP_OP, 0, 0, nullptr, 0);
    AnmBuilder_End(anm, s);
}

// Writes the interface over the data of GuiSetup_WriteData: front.anm
// with every interface sprite, the boss bar and the banner names;
// loading.anm with the tiles, which end after 2 and 4 frames; the
// portraits and glows of the banners, with the dialogue portraits placed at
// 200, 200; and text.anm with the banner bars and the digits from 0x84, each
// 8 wide.
static void M_WriteInterface(void)
{
    static ANM_BUILDER builder;
    AnmBuilder_Init(&builder);
    ANM_BUILDER_ANM *anm = GuiSetup_AddAnm(&builder);
    for (int32_t i = 0; i < GUI_SPRITE_COUNT; i++) {
        if (i == GUI_HUD_BOSS_BAR) {
            M_AddBarScript(anm, i);
        } else {
            GuiSetup_AddScript(anm, i);
        }
    }
    for (int32_t i = 0x100; i <= 0x105; i++) {
        GuiSetup_AddScript(anm, i);
    }
    GuiSetup_WriteBuilder(&builder, "data/front.anm");

    AnmBuilder_Init(&builder);
    anm = GuiSetup_AddAnm(&builder);
    GuiSetup_AddScript(anm, 0);
    GuiSetup_AddScript(anm, M_SNAPSHOT_SCRIPT - M_LOADING_SCRIPT);
    M_AddEndingScript(anm, M_TILE_SCRIPT - M_LOADING_SCRIPT, 2);
    M_AddEndingScript(anm, M_TILE_SCRIPT + 1 - M_LOADING_SCRIPT, 4);
    GuiSetup_WriteBuilder(&builder, "data/loading.anm");

    AnmBuilder_Init(&builder);
    anm = GuiSetup_AddAnm(&builder);
    AnmBuilder_AddSprite(
        anm, M_GLOW_SPRITE - M_PLAYER_PORTRAIT, 64.0f, 0.0f, 32.0f, 32.0f);
    for (int32_t i = 0; i <= M_SPELL_FRAME_SCRIPT - M_PLAYER_PORTRAIT; i++) {
        if (i == 0 || i == M_BOSS_PORTRAIT_SCRIPT - M_PLAYER_PORTRAIT) {
            M_AddPlacedScript(anm, i, 200.0f, 200.0f);
        } else {
            GuiSetup_AddScript(anm, i);
        }
    }
    GuiSetup_WriteBuilder(&builder, "data/face_rm00.anm");

    AnmBuilder_Init(&builder);
    anm = AnmBuilder_Add(&builder, 256, 64, "@");
    for (int32_t i = 0; i < 4; i++) {
        AnmBuilder_AddSprite(anm, i, 0.0f, 32.0f, 64.0f, 16.0f);
        if (i == 2) {
            M_AddPlacedScript(anm, i, 200.0f, 100.0f);
        } else {
            GuiSetup_AddScript(anm, i);
        }
    }
    for (int32_t i = 0; i < 10; i++) {
        AnmBuilder_AddSprite(
            anm, M_SCORE_DIGIT_SPRITE + i, (float)i * 8.0f, 0.0f, 8.0f, 16.0f);
    }
    GuiSetup_WriteBuilder(&builder, "data/text.anm");
}

// Writes the data of stage and the next one, with three dialogue scripts:
// 0 halts, M_STAGE_CLEAR_MSG clears the stage and ends, and
// M_PORTRAITS_MSG shows both portraits on sprite 2, 200 wide, and halts.
// Then starts the game state without the interface.
static void M_Open(const char *const case_name, const int32_t stage)
{
    MSG_BUILDER msg;
    MsgBuilder_Init(&msg);
    MsgBuilder_Op(&msg, MsgBuilder_BeginScript(&msg), 0, MSG_OP_HALT);
    const int32_t clear = MsgBuilder_BeginScript(&msg);
    MsgBuilder_Op(&msg, clear, 0, MSG_OP_STAGE_CLEAR);
    MsgBuilder_Op(&msg, clear, 0, MSG_OP_END);
    const int32_t portraits = MsgBuilder_BeginScript(&msg);
    for (int32_t who = 0; who < 2; who++) {
        MsgBuilder_OpWho(&msg, portraits, 0, MSG_OP_PORTRAIT_SCRIPT, who, 0);
        MsgBuilder_OpWho(&msg, portraits, 0, MSG_OP_PORTRAIT_SPRITE, who, 2);
    }
    MsgBuilder_Op(&msg, portraits, 0, MSG_OP_HALT);
    GuiSetup_WriteData(case_name, stage, &msg);
    GuiSetup_WriteStage(stage + 1, &msg);
    M_WriteInterface();
    GuiSetup_Start(stage);
    CHECK(
        Result_Log(Anm_Load(M_TEXT_SLOT, "data/text.anm", 0), LOG_LEVEL_ERROR));
    Playfield_Update();
    Ascii_Reset();
}

static void M_SetUp(const char *const case_name, const int32_t stage)
{
    M_Open(case_name, stage);
    CHECK(Result_Log(Gui_Register(GuiSetup_Calc), LOG_LEVEL_ERROR));
}

// Runs the stage clear dialogue, which clears the stage, and a frame after.
static void M_RunStageClear(void)
{
    GuiSetup_StartMsg(M_STAGE_CLEAR_MSG);
    GuiSetup_Run(1);
    CHECK(GuiSetup_Result().stage_cleared);
    GuiSetup_Run(1);
}

static void M_TearDown(void)
{
    EngineConfig_Free();
    Ascii_Reset();
    GuiSetup_TearDown();
}

static void M_WriteNameplate(
    const char *const directory, const char *const name)
{
    IMAGE image = Image_Create(384, 640, &g_HeapAllocator);
    WRITER writer;
    Writer_OpenBuffer(&writer, &g_HeapAllocator, nullptr);
    Image_EncodePng(&image, &writer);
    size_t size;
    uint8_t *const bytes = Writer_TakeBuffer(&writer, &size);
    Result_Ignore(Writer_Close(&writer));
    Th07Data_WriteFile(directory, name, bytes, size);
    Allocator_Free(&g_HeapAllocator, bytes, size);
    Image_Free(&image);
}

TEST(translated_nameplates_follow_the_stage_and_prismriver_portrait)
{
    for (int32_t stage = STAGE_4; stage <= STAGE_PHANTASM; stage++) {
        MSG_BUILDER msg;
        MsgBuilder_Init(&msg);
        for (int32_t sister = 0; sister < 3; sister++) {
            const int32_t script = MsgBuilder_BeginScript(&msg);
            MsgBuilder_OpWho(
                &msg, script, 0, MSG_OP_PORTRAIT_SPRITE, 1, sister * 3);
            MsgBuilder_OpText(&msg, script, 0, MSG_OP_NAMEPLATE, 1, 0, "title");
            MsgBuilder_OpText(&msg, script, 0, MSG_OP_NAMEPLATE, 1, 1, "name");
            MsgBuilder_Op(&msg, script, 0, MSG_OP_HALT);
        }
        const char *const directory =
            GuiSetup_WriteData("nameplate_rows", stage, &msg);
        M_WriteInterface();
        ANM_BUILDER builder;
        AnmBuilder_Init(&builder);
        ANM_BUILDER_ANM *const anm = GuiSetup_AddAnm(&builder);
        AnmBuilder_AddSprite(anm, 6, 0.0f, 0.0f, 16.0f, 16.0f);
        char face[32];
        snprintf(face, sizeof(face), "data/face_%02d_00.anm", stage);
        GuiSetup_WriteBuilder(&builder, face);
        M_WriteNameplate(directory, "ti_bosstitle.png");
        M_WriteNameplate(directory, "ti_bossname.png");
        GuiSetup_Start(stage);
        CHECK(IS_OK(Gui_Register(GuiSetup_Calc)));
        for (int32_t sister = 0; sister < 3; sister++) {
            GuiSetup_StartMsg(sister);
            GuiSetup_Run(1);
            const int32_t row = stage == STAGE_4 ? 3 + sister : stage + 1;
            for (int32_t line = 0; line < MSG_LINE_COUNT; line++) {
                const ANM_SPRITE *const sprite =
                    Anm_GetSpriteEntry(M_NAMEPLATE_SCRIPT + line);
                CHECK(sprite->y0 == (float)(row * 64));
            }
        }
        M_TearDown();
    }
}

// Draws the interface into a new tick and a new text queue.
static void M_Draw(void)
{
    Gfx_BeginTick((GFX_COLOR) {});
    Ascii_Reset();
    CHECK(IS_OK(Gui_RegisterDraw()));
    Chain_RunDraw();
    Gui_RemoveDraw();
    Gfx_EndTick();
}

// Returns the first untextured quad drawn from x0, y0, or -1.
static int32_t M_FindFill(const float x0, const float y0)
{
    for (int32_t i = 0; i < GfxRecorder_QuadCount(); i++) {
        const GFX_RECORDED_QUAD *const quad = GfxRecorder_Quad(i);
        if (quad->texture == nullptr && quad->vertices[0].position.x == x0
            && quad->vertices[0].position.y == y0) {
            return i;
        }
    }
    return -1;
}

// Returns the queued text that is text, or nullptr.
static const ASCII_STRING *M_FindString(const char *const text)
{
    for (int32_t i = 0; i < g_AsciiText->string_count; i++) {
        if (strcmp(g_AsciiText->strings[i].text, text) == 0) {
            return &g_AsciiText->strings[i];
        }
    }
    return nullptr;
}

static int32_t M_StringIndex(const char *const text)
{
    const ASCII_STRING *const string = M_FindString(text);
    return string == nullptr ? -1 : (int32_t)(string - g_AsciiText->strings);
}

// Runs frames until the boss bar shows; returns how many it took.
// Shows the boss bar for a boss at health, up to the frame the bar shows.
static int32_t M_ShowBossBar(const float health)
{
    Gui_ShowBoss();
    Gui_ShowBossHealth(health);
    int32_t frames = 0;
    while (g_GuiDraw->boss_bar != GUI_BOSS_BAR_SHOWN && frames < 1000) {
        GuiSetup_Run(1);
        frames++;
    }
    return frames;
}

TEST(the_boss_bar_fades_in_while_it_appears)
{
    M_SetUp("bar_appears", 1);
    Gui_ShowBoss();
    GuiSetup_Run(1);
    CHECK(g_GuiDraw->boss_bar == GUI_BOSS_BAR_APPEARING);
    CHECK_EQ_INT(g_GuiDraw->boss_bar_alpha, 0);
    for (uint32_t alpha = 4; alpha <= 0xfc; alpha += 4) {
        GuiSetup_Run(1);
        CHECK_EQ_INT(g_GuiDraw->boss_bar_alpha, alpha);
    }
    GuiSetup_Run(1);
    CHECK_EQ_INT(g_GuiDraw->boss_bar_alpha, 0xff);
    GuiSetup_Run(1);
    CHECK_EQ_INT(g_GuiDraw->boss_bar_alpha, 0xff);
    // It shows once its script stops.
    CHECK(g_GuiDraw->boss_bar == GUI_BOSS_BAR_APPEARING);
    CHECK_EQ_INT(M_ShowBossBar(0.0f), M_BAR_APPEAR_FRAMES + 2 - 66);
    M_TearDown();
}

// Draws a tick and returns the right edge of the boss health bar, whose
// quad index goes to index.
static float M_DrawBossHealth(int32_t *const index)
{
    M_Draw();
    *index = M_FindFill(64.0f, 19.0f);
    CHECK(*index >= 0);
    return GfxRecorder_Quad(*index)->vertices[1].position.x;
}

TEST(the_boss_health_bar_blends_as_it_fills)
{
    M_SetUp("bar_blend", 1);
    M_ShowBossBar(0.5f);
    GuiSetup_Run(5);
    int32_t index = -1;
    const float old = M_DrawBossHealth(&index);
    GuiSetup_Run(1);
    const float now = M_DrawBossHealth(&index);
    CHECK(now > old);
    const float half = GfxRecorder_Blend(0.5f, index)[1].position.x;
    const float expected = old + (now - old) * 0.5f;
    CHECK(half - expected < 0.001f && expected - half < 0.001f);
    M_TearDown();
}

TEST(a_shown_boss_bar_hides_on_the_frame_it_starts_to_leave)
{
    M_SetUp("bar_hides", 1);
    M_ShowBossBar(0.5f);
    GuiSetup_Run(5);
    CHECK(g_GuiDraw->boss_health_shown > 0.0f);
    Gui_HideBoss();
    GuiSetup_Run(1);
    CHECK(g_GuiDraw->boss_bar == GUI_BOSS_BAR_HIDDEN);
    CHECK_EQ_INT(g_GuiDraw->boss_bar_alpha, 0);
    CHECK(g_GuiDraw->boss_health_shown == 0.0f);
    // The leave interrupt still runs the bar's script.
    CHECK(!g_GuiDraw->sprites[GUI_HUD_BOSS_BAR].stopped);
    M_TearDown();
}

TEST(a_boss_bar_leaving_from_full_alpha_wraps_below_zero)
{
    M_SetUp("bar_wraps", 1);
    Gui_ShowBoss();
    GuiSetup_Run(70);
    CHECK_EQ_INT(g_GuiDraw->boss_bar_alpha, 0xff);
    CHECK(g_GuiDraw->boss_bar == GUI_BOSS_BAR_APPEARING);
    Gui_HideBoss();
    GuiSetup_Run(1);
    CHECK(g_GuiDraw->boss_bar == GUI_BOSS_BAR_LEAVING);
    CHECK_EQ_INT(g_GuiDraw->boss_bar_alpha, 0xfb);
    GuiSetup_Run(62);
    CHECK_EQ_INT(g_GuiDraw->boss_bar_alpha, 3);
    GuiSetup_Run(1);
    CHECK(g_GuiDraw->boss_bar_alpha == 0xffffffffu);
    GuiSetup_Run(1);
    CHECK(g_GuiDraw->boss_bar_alpha == 0xfffffffbu);
    // The leaving bar draws at the low byte of the wrapped alpha.
    M_Draw();
    const int32_t bar = M_FindFill(64.0f, 19.0f);
    CHECK(bar >= 0);
    CHECK_EQ_INT(GfxRecorder_Quad(bar)->vertices[0].color.alpha, 0xfb);
    // It hides once the script of its leaving stops.
    int32_t frames = 0;
    while (g_GuiDraw->boss_bar == GUI_BOSS_BAR_LEAVING && frames < 1000) {
        GuiSetup_Run(1);
        frames++;
    }
    CHECK(g_GuiDraw->boss_bar == GUI_BOSS_BAR_HIDDEN);
    CHECK_EQ_INT(g_GuiDraw->boss_bar_alpha, 0);
    M_TearDown();
}

TEST(the_shown_health_follows_the_boss)
{
    M_SetUp("bar_health", 1);
    M_ShowBossBar(0.035f);
    float expected = 0.01f;
    CHECK(g_GuiDraw->boss_health_shown == expected);
    GuiSetup_Run(1);
    expected += 0.01f;
    CHECK(g_GuiDraw->boss_health_shown == expected);
    GuiSetup_Run(2);
    CHECK(g_GuiDraw->boss_health_shown == 0.035f);
    Gui_ShowBossHealth(0.0f);
    GuiSetup_Run(1);
    expected = 0.035f - 0.02f;
    CHECK(g_GuiDraw->boss_health_shown == expected);
    GuiSetup_Run(1);
    CHECK(g_GuiDraw->boss_health_shown == 0.0f);
    // It does not move while the bar appears.
    M_TearDown();
    M_SetUp("bar_health_appearing", 1);
    Gui_ShowBoss();
    Gui_ShowBossHealth(0.5f);
    GuiSetup_Run(10);
    CHECK(g_GuiDraw->boss_health_shown == 0.0f);
    M_TearDown();
}

static void M_SetSection(
    const int32_t index, const float start, const float end,
    const int32_t color)
{
    Gui_ShowBossSection(index, end, start, color);
}

TEST(the_boss_bar_draws_its_sections_up_to_the_shown_health)
{
    M_SetUp("bar_sections", 1);
    M_ShowBossBar(0.0f);
    GuiSetup_Run(70);
    Gui_ShowBossHealth(0.75f);
    GuiSetup_Run(120);
    CHECK(g_GuiDraw->boss_health_shown == 0.75f);
    M_SetSection(0, 0.0f, 0.125f, 0x00ffffff);
    M_SetSection(1, 0.5f, 0.25f, 0x00ff8040);
    M_SetSection(2, 0.875f, 0.625f, 0x0040ff80);
    M_SetSection(3, 0.9375f, 0.8125f, 0x00ffffff);
    M_Draw();
    const int32_t bar = M_FindFill(64.0f, 19.0f);
    CHECK(bar >= 0);
    CHECK(GfxRecorder_Quad(bar)->vertices[1].position.x == 304.0f);
    // A section at start 0 is unused.
    CHECK_EQ_INT(M_FindFill(0.125f * 320.0f + 64.0f, 19.0f), -1);
    const int32_t first = M_FindFill(144.0f, 19.0f);
    CHECK(first > bar);
    const GFX_VERTEX *const v = GfxRecorder_Quad(first)->vertices;
    CHECK(v[1].position.x == 224.0f);
    CHECK(v[2].position.y == 23.0f);
    CHECK_EQ_INT(v[0].color.red, 0xff);
    CHECK_EQ_INT(v[0].color.green, 0x80);
    CHECK_EQ_INT(v[0].color.blue, 0x40);
    CHECK_EQ_INT(v[0].color.alpha, 0xff);
    CHECK_EQ_INT(v[3].color.red, 0x3f);
    CHECK_EQ_INT(v[3].color.green, 0x20);
    CHECK_EQ_INT(v[3].color.blue, 0x10);
    // One past the shown health stops there.
    const int32_t second = M_FindFill(0.625f * 320.0f + 64.0f, 19.0f);
    CHECK(second > first);
    CHECK(GfxRecorder_Quad(second)->vertices[1].position.x == 304.0f);
    // One that ends past it is not drawn.
    CHECK_EQ_INT(M_FindFill(0.8125f * 320.0f + 64.0f, 19.0f), -1);
    // A dialogue hides the bar.
    Gui_StartMsg(0);
    M_Draw();
    CHECK_EQ_INT(M_FindFill(64.0f, 19.0f), -1);
    M_TearDown();
}

TEST(the_boss_timer_counts_down_with_a_sound_below_10)
{
    M_SetUp("bar_timer", 1);
    M_ShowBossBar(0.0f);
    Gui_ShowBossSeconds(123);
    M_Draw();
    CHECK(M_FindString("99") != nullptr);
    CHECK_EQ_INT(g_SoundEvents->queue[0], -1);
    Gui_ShowBossSeconds(9);
    M_Draw();
    CHECK(M_FindString("09") != nullptr);
    CHECK_EQ_INT(g_SoundEvents->queue[0], SOUND_EFFECT_TIMEOUT);
    Sound_Reset();
    M_Draw();
    CHECK_EQ_INT(g_SoundEvents->queue[0], -1);
    M_TearDown();
}

TEST(the_bomb_name_shows_its_portrait_and_bar)
{
    M_SetUp("bomb_name", 1);
    Gui_ShowBombName(M_PLAYER_PORTRAIT + 2, "Fantasy Seal");
    CHECK(
        g_Gui->banners.bomb_portrait.script
        == Anm_GetScript(M_BOMB_PORTRAIT_SCRIPT));
    CHECK_EQ_INT(g_Gui->banners.bomb_portrait.sprite, M_PLAYER_PORTRAIT + 2);
    CHECK(g_Gui->banners.bomb_glow.script == Anm_GetScript(M_BOMB_GLOW_SCRIPT));
    CHECK_EQ_INT(g_Gui->banners.bomb_glow.sprite, M_GLOW_SPRITE);
    CHECK(
        g_Gui->banners.bomb_frame.script == Anm_GetScript(M_BOMB_FRAME_SCRIPT));
    CHECK_EQ_INT(g_Gui->banners.bomb_frame.sprite, M_GLOW_SPRITE);
    CHECK(g_Gui->banners.bomb_name.script == Anm_GetScript(M_BOMB_NAME_SCRIPT));
    CHECK_EQ_INT(g_GuiDraw->bomb_bar.pending_interrupt, 1);
    CHECK_EQ_INT(g_SoundEvents->queue[0], SOUND_EFFECT_CARD);
    Gui_EndBombName();
    CHECK_EQ_INT(g_Gui->banners.bomb_name.pending_interrupt, 1);
    CHECK_EQ_INT(g_GuiDraw->bomb_bar.pending_interrupt, 2);
    M_TearDown();
}

TEST(the_spell_card_name_places_its_portrait_by_width)
{
    static const struct {
        int32_t sprite;
        float offset;
    } cases[] = { { 0, 0.0f }, { 2, -112.0f }, { 3, -288.0f } };
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        M_SetUp("spell_name", 1);
        Gui_ShowSpellCardName(cases[i].sprite, "Moon Sign");
        const ANM_VM *const portrait = &g_Gui->banners.spell_portrait;
        CHECK(portrait->script == Anm_GetScript(M_SPELL_PORTRAIT_SCRIPT));
        CHECK_EQ_INT(
            portrait->sprite, M_BOSS_PORTRAIT_SPRITE + cases[i].sprite);
        CHECK(portrait->pos_offset.x == cases[i].offset);
        CHECK_EQ_INT(g_Gui->banners.spell_glow.sprite, M_GLOW_SPRITE);
        CHECK_EQ_INT(g_Gui->banners.spell_frame.sprite, M_GLOW_SPRITE);
        CHECK(
            g_Gui->banners.spell_name.script
            == Anm_GetScript(M_SPELL_NAME_SCRIPT));
        CHECK_EQ_INT(g_GuiDraw->spell_bar.pending_interrupt, 1);
        CHECK_EQ_INT(g_GuiDraw->spell_score_bar.pending_interrupt, 1);
        CHECK_EQ_INT(g_SoundEvents->queue[0], SOUND_EFFECT_CARD);
        M_TearDown();
    }
    // Without a sprite, the portrait stays as it was.
    M_SetUp("spell_name_no_portrait", 1);
    Gui_ShowSpellCardName(-1, "Moon Sign");
    CHECK(g_Gui->banners.spell_portrait.script == nullptr);
    CHECK(
        g_Gui->banners.spell_glow.script == Anm_GetScript(M_SPELL_GLOW_SCRIPT));
    Gui_EndSpellCardName();
    CHECK_EQ_INT(g_Gui->banners.spell_name.pending_interrupt, 1);
    CHECK_EQ_INT(g_GuiDraw->spell_bar.pending_interrupt, 2);
    CHECK_EQ_INT(g_GuiDraw->spell_score_bar.pending_interrupt, 2);
    M_TearDown();
}

static void M_AddAttempts(const int32_t count)
{
    for (int32_t i = 0; i < count; i++) {
        Progress_AddSpellCardAttempt(
            g_EnemyPool->spell_card.index, "Moon Sign");
    }
}

TEST(the_spell_score_draws_its_digits_by_sprite_data)
{
    M_SetUp("spell_score", 1);
    Gui_ShowSpellCardName(-1, "Moon Sign");
    GuiSetup_Run(1);
    CHECK(g_Gui->banners.spell_name.shown);
    M_AddAttempts(5);
    for (int32_t i = 0; i < 12; i++) {
        Progress_AddSpellCardCapture(g_EnemyPool->spell_card.index, 0);
    }
    CHECK(g_GuiDraw->spell_score_bar.pos.x == 200.0f);
    const ANM_VM *const digit = &g_GuiDraw->spell_score_digit;
    const int32_t sprite = digit->sprite;
    // Counts from the second draw: the first leaves the viewport full.
    M_Draw();
    M_Draw();
    const int32_t without = GfxRecorder_QuadCount();
    // The digits swap only the sprite data, from 0x84.
    CHECK(digit->sprite_data == Anm_GetSpriteEntry(M_SCORE_DIGIT_SPRITE + 5));
    CHECK_EQ_INT(digit->sprite, sprite);
    // 1234567, then 12 and 5: six digits more than a 0.
    fake_Enemies.spell_card.capturable = true;
    fake_Enemies.spell_card.bonus = 1234000;
    fake_Enemies.spell_card.graze_bonus = 567;
    M_Draw();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), without + 6);
    CHECK_EQ_INT(digit->sprite, sprite);
    // A count of 99 or more shows 99.
    M_AddAttempts(145);
    M_Draw();
    CHECK(digit->sprite_data == Anm_GetSpriteEntry(M_SCORE_DIGIT_SPRITE + 9));
    CHECK_EQ_INT(GfxRecorder_QuadCount(), without + 7);
    M_TearDown();
}

// Moves the spell score bar to x, draws a tick and returns the index of
// the quad of the bonus's last digit.
static int32_t M_DrawLastDigit(const float x)
{
    ANM_VM *const bar = (ANM_VM *)&g_GuiDraw->spell_score_bar;
    bar->pos.x = x;
    M_Draw();
    const ANM_VM *const digit = &g_GuiDraw->spell_score_digit;
    const uint64_t first = (uint64_t)digit->presentation_generation << 32;
    int32_t index = -1;
    for (int32_t i = 0; i < GfxRecorder_QuadCount(); i++) {
        const uint64_t id = GfxRecorder_QuadId(i);
        if (id >> 32 == first >> 32) {
            // The bonus has 8 places, then 2 each for the counts.
            CHECK(id - first < 12);
            if (id - first == 7) {
                index = i;
            }
        }
    }
    CHECK(index >= 0);
    return index;
}

TEST(the_spell_score_digits_blend_between_ticks)
{
    M_SetUp("spell_score_blend", 1);
    Gui_ShowSpellCardName(-1, "Moon Sign");
    GuiSetup_Run(1);
    fake_Enemies.spell_card.capturable = true;
    fake_Enemies.spell_card.bonus = 1234000;
    int32_t index = M_DrawLastDigit(200.0f);
    const float old = GfxRecorder_Quad(index)->vertices[0].position.x;
    index = M_DrawLastDigit(220.0f);
    const float now = GfxRecorder_Quad(index)->vertices[0].position.x;
    CHECK(now == old + 20.0f);
    CHECK(GfxRecorder_Blend(0.5f, index)[0].position.x == old + 10.0f);
    M_TearDown();
}

TEST(a_notice_shows_for_180_frames)
{
    M_SetUp("notice_frames", 1);
    Gui_ShowFullPowerPopup();
    CHECK(g_Gui->popups.notice.shown);
    CHECK(g_Gui->popups.notice_kind == GUI_NOTICE_FULL_POWER);
    CHECK(g_Gui->popups.notice.pos.y == 168.0f);
    GuiSetup_Run(M_NOTICE_POPUP_FRAMES);
    CHECK(g_Gui->popups.notice.shown);
    CHECK(g_Gui->popups.notice.pos.x == 104.0f);
    GuiSetup_Run(1);
    CHECK(!g_Gui->popups.notice.shown);
    M_TearDown();
}

TEST(a_later_notice_replaces_an_earlier_one)
{
    M_SetUp("notice_replaced", 1);
    Gui_ShowFullPowerPopup();
    GuiSetup_Run(50);
    Gui_ShowBorderBonusPopup(1234);
    CHECK(g_Gui->popups.notice_kind == GUI_NOTICE_BORDER_BONUS);
    CHECK_EQ_INT(g_Gui->popups.notice.value, 1234);
    CHECK_EQ_INT(g_Gui->popups.notice.timer.current, 0);
    CHECK(g_Gui->popups.notice.pos.x == 416.0f);
    GuiSetup_Run(M_NOTICE_POPUP_FRAMES);
    CHECK(g_Gui->popups.notice.shown);
    GuiSetup_Run(1);
    CHECK(!g_Gui->popups.notice.shown);
    M_TearDown();
}

TEST(a_notice_slides_in_at_the_game_speed)
{
    M_SetUp("notice_slide", 1);
    GameTime_SlowDown(0.5f);
    Gui_ShowBorderStartPopup();
    GuiSetup_Run(1);
    CHECK(g_Gui->popups.notice.pos.x == 416.0f);
    GuiSetup_Run(1);
    CHECK(g_Gui->popups.notice.pos.x == 0.5f * -312.0f / 30.0f + 416.0f);
    GuiSetup_Run(1);
    CHECK(g_Gui->popups.notice.pos.x == 1.0f * -312.0f / 30.0f + 416.0f);
    GuiSetup_Run(58);
    CHECK(g_Gui->popups.notice.pos.x == 104.0f);
    // At half speed it shows for twice the frames.
    GuiSetup_Run(2 * M_NOTICE_POPUP_FRAMES - 61);
    CHECK(g_Gui->popups.notice.shown);
    GuiSetup_Run(1);
    CHECK(!g_Gui->popups.notice.shown);
    M_TearDown();
}

TEST(each_notice_draws_its_text)
{
    M_SetUp("notice_text", 1);
    Gui_ShowFullPowerPopup();
    M_Draw();
    const ASCII_STRING *text = M_FindString("Full Power Mode!");
    CHECK(text != nullptr);
    CHECK(text->pos.x == 416.0f);
    CHECK(text->in_arena);
    CHECK(text->scale_y == 1.0f);
    Gui_ShowCherryFullPopup(50000);
    M_Draw();
    CHECK(M_FindString("CherryPoint Max!") != nullptr);
    CHECK(M_FindString("Full Power Mode!") == nullptr);
    Gui_ShowBorderStartPopup();
    M_Draw();
    text = M_FindString("Supernatural Border!!");
    CHECK(text != nullptr);
    CHECK(text->scale_y == 0.9f);
    CHECK(g_AsciiText->glyph_width == 14);
    Gui_ShowBorderBonusPopup(1234);
    M_Draw();
    CHECK(M_FindString("Border Bonus    1234") != nullptr);
    M_TearDown();
}

TEST(the_bonus_popups_show_for_their_frames)
{
    M_SetUp("bonus_popups", 1);
    Gui_ShowBonusPopup(500000);
    Gui_ShowSpellCardBonus(12345);
    CHECK(g_Gui->popups.bonus.pos.y == 48.0f);
    M_Draw();
    CHECK(M_FindString("BONUS   500000") != nullptr);
    CHECK(M_FindString("Spell Card Bonus!") != nullptr);
    const ASCII_STRING *const bonus = M_FindString("+12345");
    CHECK(bonus != nullptr);
    CHECK(bonus->scale_x == 2.0f);
    CHECK(bonus->pos.x == (384.0f - 6.0f * 32.0f) / 2.0f + 32.0f);
    CHECK(bonus->pos.y == 96.0f);
    const float spell_bonus_x = bonus->pos.x;
    GuiSetup_Run(M_BONUS_POPUP_FRAMES);
    CHECK(g_Gui->popups.bonus.shown);
    CHECK(g_Gui->popups.bonus.pos.x == 104.0f);
    GuiSetup_Run(1);
    CHECK(!g_Gui->popups.bonus.shown);
    // The spell card bonus does not slide.
    M_Draw();
    const ASCII_STRING *const still = M_FindString("+12345");
    CHECK(still != nullptr);
    CHECK(still->pos.x == spell_bonus_x);
    CHECK(still->pos.y == 96.0f);
    GuiSetup_Run(M_SPELL_BONUS_POPUP_FRAMES - M_BONUS_POPUP_FRAMES - 1);
    CHECK(g_Gui->popups.spell_bonus.shown);
    GuiSetup_Run(1);
    CHECK(!g_Gui->popups.spell_bonus.shown);
    M_TearDown();
}

// Registers stage 1, then stage 2 in the scene that keeps the interface.
static void M_GoToNextStage(const char *const case_name)
{
    M_SetUp(case_name, 1);
    Session_SetStageCleared(true);
    Gui_Remove();
    Session_SetStage(2);
    CHECK(Result_Log(Gui_Register(GuiSetup_Calc), LOG_LEVEL_ERROR));
}

TEST(the_next_stage_lays_the_tiles_out)
{
    M_GoToNextStage("tiles_laid_out");
    CHECK_EQ_INT(g_GuiDraw->tiles_running, GUI_TILE_COUNT);
    for (int32_t y = 0; y < GUI_TILE_ROWS; y++) {
        for (int32_t x = 0; x < GUI_TILE_COLUMNS; x++) {
            const ANM_VM *const tile =
                &g_GuiDraw->tiles[y * GUI_TILE_COLUMNS + x];
            CHECK(tile->script == Anm_GetScript(M_TILE_SCRIPT + ((x + y) & 1)));
            CHECK_EQ_INT(tile->int_vars[4], y + x * 2);
            CHECK(tile->pos.x == (float)x * 32.0f - 0.5f + 16.0f);
            CHECK(tile->pos.y == (float)y * 32.0f - 0.5f + 16.0f);
            CHECK(tile->uv_scroll_x == (float)x * 32.0f / 512.0f);
            CHECK(tile->uv_scroll_y == (float)y * 32.0f / 512.0f);
        }
    }
    CHECK(g_Gui->loading.snapshot.script == Anm_GetScript(M_SNAPSHOT_SCRIPT));
    CHECK_EQ_INT(g_Gui->loading.snapshot.pending_interrupt, 1);
    CHECK_EQ_INT(g_Gui->loading.icon.sprite, -1);
    // The snapshot's copy is pending.
    CHECK(!Anm_RequestScreenCopy(
        M_SNAPSHOT_TEXTURE_SLOT, (GFX_RECT) {}, (GFX_RECT) {}));
    M_TearDown();
}

TEST(the_tiles_run_until_their_scripts_end)
{
    M_GoToNextStage("tiles_running");
    GuiSetup_Run(1);
    CHECK_EQ_INT(g_GuiDraw->tiles_running, GUI_TILE_COUNT);
    GuiSetup_Run(1);
    CHECK_EQ_INT(g_GuiDraw->tiles_running, GUI_TILE_COUNT / 2);
    GuiSetup_Run(2);
    CHECK_EQ_INT(g_GuiDraw->tiles_running, 0);
    GuiSetup_Run(1);
    CHECK_EQ_INT(g_GuiDraw->tiles_running, 0);
    M_TearDown();
}

TEST(a_gameplay_register_resets_the_interface)
{
    M_SetUp("register_resets", 1);
    Gui_ShowFullPowerPopup();
    CHECK(g_Gui->popups.notice.shown);
    Gui_Remove();
    CHECK(Result_Log(Gui_Register(GuiSetup_Calc), LOG_LEVEL_ERROR));
    CHECK(!g_Gui->popups.notice.shown);
    for (int32_t i = 0; i < GUI_SPRITE_COUNT; i++) {
        CHECK(
            g_GuiDraw->sprites[i].script == Anm_GetScript(M_FRONT_SCRIPT + i));
    }
    CHECK_EQ_INT(g_GuiDraw->tiles_running, 0);
    M_TearDown();
}

TEST(the_next_stage_keeps_the_interface)
{
    M_SetUp("keep_scenes", 1);
    M_RunStageClear();
    // The draw places the frame sprites of the interface.
    M_Draw();
    VEC3 placed[GUI_SPRITE_COUNT];
    bool moved = false;
    for (int32_t j = 0; j < GUI_SPRITE_COUNT; j++) {
        placed[j] = g_GuiDraw->sprites[j].pos;
        moved = moved || placed[j].x != 0.0f || placed[j].y != 0.0f;
    }
    CHECK(moved);
    Gui_StartMsg(0);
    Session_SetStageCleared(true);
    Gui_Remove();
    CHECK(Anm_GetScript(M_FRONT_SCRIPT) != nullptr);
    CHECK(Anm_GetScript(M_LOADING_SCRIPT) != nullptr);
    CHECK(Anm_GetScript(M_PLAYER_PORTRAIT) != nullptr);
    CHECK(Anm_GetScript(M_TITLE_SCRIPT) == nullptr);
    CHECK_EQ_INT(g_Gui->msg.script, 0);
    Session_SetStage(2);
    CHECK(Result_Log(Gui_Register(GuiSetup_Calc), LOG_LEVEL_ERROR));
    for (int32_t j = 0; j < GUI_SPRITE_COUNT; j++) {
        CHECK(g_GuiDraw->sprites[j].pos.x == placed[j].x);
        CHECK(g_GuiDraw->sprites[j].pos.y == placed[j].y);
    }
    CHECK(Anm_GetScript(M_TITLE_SCRIPT) != nullptr);
    CHECK_EQ_INT(g_Gui->msg.script, GUI_MSG_NONE);
    M_TearDown();
}

TEST(other_scenes_release_the_interface)
{
    static const SCENE scenes[] = {
        SCENE_SCORE_ENTRY,
        SCENE_TITLE,
        SCENE_GAMEPLAY,
    };
    for (size_t i = 0; i < sizeof(scenes) / sizeof(scenes[0]); i++) {
        M_SetUp("release_scenes", 1);
        Gui_StartMsg(0);
        Session_SetStageCleared(false);
        Gui_Remove();
        CHECK(Anm_GetScript(M_FRONT_SCRIPT) == nullptr);
        CHECK(Anm_GetScript(M_LOADING_SCRIPT) == nullptr);
        CHECK(Anm_GetScript(M_PLAYER_PORTRAIT) == nullptr);
        CHECK(Anm_GetScript(M_TITLE_SCRIPT) == nullptr);
        CHECK_EQ_INT(g_Gui->msg.script, GUI_MSG_NONE);
        M_TearDown();
    }
}

TEST(the_draw_ignores_the_shake)
{
    M_SetUp("draw_shake", 1);
    M_Draw();
    const GFX_VERTEX first = GfxRecorder_Quad(0)->vertices[0];
    Anm_SetShake(5.0f, 3.0f);
    M_Draw();
    CHECK(GfxRecorder_Quad(0)->vertices[0].position.x == first.position.x);
    CHECK(GfxRecorder_Quad(0)->vertices[0].position.y == first.position.y);
    M_TearDown();
}

TEST(the_draw_runs_from_the_score_to_the_popups)
{
    M_SetUp("draw_order", 1);
    Gui_ShowBonusPopup(500000);
    // Holding skip for a frame opens the box at once.
    Gui_StartMsg(0);
    GuiSetup_Press(M_SKIP);
    GuiSetup_Run(1);
    GuiSetup_Press(0);
    CHECK(g_Gui->msg.timer.current == GUI_BOX_OPEN_FRAMES);
    SESSION session = *g_Session;
    session.score.shown = 123456;
    Session_Restore(&session);
    M_Draw();
    const int32_t score = M_StringIndex("00123456");
    const int32_t bonus = M_StringIndex("BONUS   500000");
    CHECK(score >= 0);
    CHECK(bonus > score);
    // The dialogue box comes before the frame of the interface, whose
    // first sprite is centered on the top left.
    const int32_t box = M_FindFill(32.0f + 16.0f, 384.0f);
    CHECK(box >= 0);
    const GFX_TEXTURE *const front = Anm_GetTexture(M_FRONT_SLOT);
    int32_t frame = -1;
    for (int32_t i = 0; i < GfxRecorder_QuadCount() && frame < 0; i++) {
        const GFX_RECORDED_QUAD *const quad = GfxRecorder_Quad(i);
        if (quad->texture == front && quad->vertices[0].position.x == -8.5f
            && quad->vertices[0].position.y == -8.5f) {
            frame = i;
        }
    }
    CHECK(frame > box);
    CHECK(GfxRecorder_Quad(box)->vertices[2].position.y == 384.0f + 48.0f);
    const GFX_RECORDED_QUAD *const gradient = GfxRecorder_Quad(box);
    const VEC3 projected = Mat4_TransformCoord(
        gradient->vertices[0].position, &gradient->view.projection);
    CHECK(projected.x > 48.49f && projected.x < 48.51f);
    CHECK(projected.y > 384.49f && projected.y < 384.51f);
    M_TearDown();
}

TEST(only_the_boss_portrait_moves_by_its_offset)
{
    M_SetUp("draw_portraits", 1);
    GuiSetup_StartMsg(M_PORTRAITS_MSG);
    GuiSetup_Run(1);
    // Both portraits are as wide and at the same place, with the same offset.
    const ANM_VM *const portraits = g_Gui->msg.portraits;
    for (int32_t i = 0; i < 2; i++) {
        CHECK(portraits[i].pos.x == portraits[0].pos.x);
        CHECK(portraits[i].pos_offset.x == -80.0f);
    }
    M_Draw();
    // The first two textured quads of the play area are the portraits.
    float left[2];
    int32_t found = 0;
    for (int32_t i = 0; i < GfxRecorder_QuadCount() && found < 2; i++) {
        const GFX_RECORDED_QUAD *const quad = GfxRecorder_Quad(i);
        if (quad->texture != nullptr) {
            left[found++] = quad->vertices[0].position.x;
        }
    }
    CHECK_EQ_INT(found, 2);
    CHECK(left[1] - left[0] == -80.0f);
    M_TearDown();
}

TEST(center_notices_centers_translated_notices_at_their_adjusted_position)
{
    TestEngineFile_Load(
        EngineConfig_Load, "{gui_layout: {center_notices: true}}");
    TestStrings_Load("[strings]\nNOTICE_BORDER_BONUS = Bonus %7d\n");
    M_SetUp("translated_notice", 1);
    Gui_ShowBorderBonusPopup(2947100);
    // The notice slides in for 30 frames.
    GuiSetup_Run(31);
    M_Draw();
    const ASCII_STRING *const notice = M_FindString("Bonus 2947100");
    CHECK(notice != nullptr);
    CHECK(notice->pos.x > 140.59f && notice->pos.x < 140.61f);
    CHECK(g_Gui->popups.notice.pos.x == 104.0f);
    Gui_ShowFullPowerPopup();
    M_Draw();
    const ASCII_STRING *const full = M_FindString("Full Power Mode!");
    CHECK(full != nullptr);
    CHECK(full->pos.x == 424.5f);
    M_TearDown();
    TestStrings_Load(nullptr);
    EngineConfig_Free();
}

TEST(center_notices_aligns_the_translated_spell_bonus_label)
{
    TestEngineFile_Load(
        EngineConfig_Load, "{gui_layout: {center_notices: true}}");
    TestStrings_Load("[strings]\nSPELL_BONUS_NOTICE = Captured!\n");
    M_SetUp("translated_spell_bonus", 1);
    Gui_ShowSpellCardBonus(12345);
    M_Draw();
    const ASCII_STRING *const label = M_FindString("Captured!");
    CHECK(label != nullptr);
    CHECK(label->pos.x == 161.5f);
    CHECK(label->pos.y == 80.0f);
    const ASCII_STRING *const bonus = M_FindString("+12345");
    CHECK(bonus != nullptr);
    CHECK(bonus->pos.x == 128.0f);
    M_TearDown();
    TestStrings_Load(nullptr);
    EngineConfig_Free();
}
