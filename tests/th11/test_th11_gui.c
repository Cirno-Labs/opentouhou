#include "tests/gfx_recorder.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/test_fonts.h"
#include "tests/th11/th11_anm_builder.h"
#include "tests/th11/th11_data.h"
#include "th11/anm.h"
#include "th11/ascii.h"
#include "th11/buttons.h"
#include "th11/chain.h"
#include "th11/enemy/ecl/file.h"
#include "th11/game_time.h"
#include "th11/gui.h"
#include "th11/player/movement.h"
#include "th11/progress.h"
#include "th11/render.h"
#include "th11/session.h"
#include "th11/sound.h"

#include "core/base/cp932.h"
#include "core/base/hook.h"
#include "core/base/memory.h"
#include "core/image.h"

#include <string.h>

#define M_ENEMY_SLOT 8
#define M_SCRIPT_COUNT 114
#define M_MSG_HEADER 28

typedef struct {
    ANM_ID id;
    GFX_TEXTURE *texture;
    IMAGE before;
    int32_t left;
    int32_t top;
} M_TEXT_SNAPSHOT;

static ANM_BUILDER m_Builder;
static uint8_t m_Msg[8192];
static size_t m_MsgSize;
static char *m_Directory;
static VEC3 m_PlayerPos;
static int32_t m_EventCount;
static int32_t m_Events[16];
static int32_t m_EventStages[16];
static int32_t m_EventClears[16];
static void M_Unsubscribe(void);

static void M_ObserveStart(void *arg, void *data);

static const int32_t m_EarlyNames[8] = { 0, 0x69, -1, -1, -1, -1, 0x6e, 0x70 };
static const int32_t m_LateNames[8] = {
    0, 0x6a, 0x6b, 0x6c, 0x6d, 0x6e, 0x6f, 0x71,
};

static const int32_t m_Titles[8] = { 9, 9, 9, 10, 14, 18, 19, 9 };
static const TH11_DATA_FILE m_Version = { "th11_0100a.ver", "0100a" };
static const int32_t m_EventIndices[] = { 0, 1, 2, 3, 4, 5 };
static const char *const m_EventNames[] = {
    GUI_EVENT_MSG_START,  GUI_EVENT_STAGE_CLEAR_PLAYER,
    GUI_EVENT_NEXT_STAGE, GUI_EVENT_CLEAR_MENU,
    GUI_EVENT_CONTINUE,   GUI_EVENT_CLEAR_FINISHED,
};

static void M_U32(const size_t at, const uint32_t value)
{
    for (size_t i = 0; i < 4; i++) {
        m_Msg[at + i] = (uint8_t)(value >> (i * 8));
    }
}

static void M_MsgBegin(void)
{
    memset(m_Msg, 0, sizeof(m_Msg));
    M_U32(0, 3);
    for (int32_t i = 0; i < 3; i++) {
        M_U32(4 + (size_t)i * 8, M_MSG_HEADER);
        M_U32(8 + (size_t)i * 8, (uint32_t)i);
    }
    m_MsgSize = M_MSG_HEADER;
}

static void M_Instr(
    const uint16_t time, const uint8_t opcode, const uint8_t *const payload,
    const uint8_t size)
{
    m_Msg[m_MsgSize++] = (uint8_t)time;
    m_Msg[m_MsgSize++] = (uint8_t)(time >> 8);
    m_Msg[m_MsgSize++] = opcode;
    m_Msg[m_MsgSize++] = size;
    if (size != 0) {
        memcpy(m_Msg + m_MsgSize, payload, size);
    }
    m_MsgSize += size;
}

static void M_Op(const uint16_t time, const uint8_t opcode)
{
    M_Instr(time, opcode, nullptr, 0);
}

static void M_Value(
    const uint16_t time, const uint8_t opcode, const int32_t value)
{
    uint8_t bytes[4];
    for (size_t i = 0; i < 4; i++) {
        bytes[i] = (uint8_t)((uint32_t)value >> (i * 8));
    }
    M_Instr(time, opcode, bytes, opcode == GUI_MSG_OP_SKIPPABLE ? 1 : 4);
}

static void M_Text(
    const uint16_t time, const uint8_t opcode, const char *const text)
{
    char *bytes = nullptr;
    CHECK(Result_Ignore(Cp932_Encode(text, strlen(text), &bytes)));
    const size_t size = strlen(bytes) + 1;
    uint8_t payload[255];
    uint8_t key = 0x77;
    uint8_t step = 7;
    for (size_t i = 0; i < size; i++) {
        payload[i] = (uint8_t)bytes[i] ^ key;
        key = (uint8_t)(key + step);
        step = (uint8_t)(step + 0x10);
    }
    Mem_Free(bytes);
    M_Instr(time, opcode, payload, (uint8_t)size);
}

static void M_BuildAnm(const bool portraits, const bool text)
{
    AnmBuilder_Init(&m_Builder);
    ANM_BUILDER_ANM *const anm = AnmBuilder_Add(&m_Builder, 512, 128, "@");
    for (int32_t i = 0; i < 320; i++) {
        AnmBuilder_AddSprite(anm, i, 0, 0, text ? 128 : 16, text ? 32 : 8);
    }
    for (int32_t i = 0; i < M_SCRIPT_COUNT; i++) {
        const int32_t script = AnmBuilder_BeginScript(anm, i);
        const uint32_t sprite[] = { 0 };
        AnmBuilder_Instr(anm, script, 3, 0, 0, sprite, 1);
        const uint32_t pos[] = { 0x43600000, 0x43480000, 0 };
        AnmBuilder_Instr(anm, script, 48, 0, 0, pos, 3);
        if (portraits
            && ((i >= 0x33 && i <= 0x36) || (i >= 0x47 && i <= 0x4a))) {
            const int32_t character = i >= 0x47 ? 1 : 0;
            const int32_t group = i - (character != 0 ? 0x47 : 0x33);
            for (int32_t child = 0; child < 3; child++) {
                const uint32_t child_script =
                    (uint32_t)(0x27 + character * 0x14 + group + child * 4);
                AnmBuilder_Instr(anm, script, 88, 0, 0, &child_script, 1);
            }
        }
        AnmBuilder_Instr(anm, script, 1, 30000, 0, nullptr, 0);
        AnmBuilder_End(anm, script);
    }
}

static void M_WriteRoutes(void)
{
    M_BuildAnm(false, false);
    AnmBuilder_WriteFile(&m_Builder, m_Directory, "front.anm");
    AnmBuilder_WriteFile(&m_Builder, m_Directory, "ascii.anm");
    for (int32_t stage = STAGE_1; stage <= STAGE_EXTRA; stage++) {
        const SESSION_STAGE_ROUTE *const route = Session_GetStageRoute(stage);
        AnmBuilder_WriteFile(&m_Builder, m_Directory, route->logo_anm_path);
        for (int32_t character = 0; character < CHARACTER_COUNT; character++) {
            for (int32_t partner = 0; partner < PARTNER_COUNT; partner++) {
                Th11Data_WriteFile(
                    m_Directory, route->msg_paths[character][partner], m_Msg,
                    m_MsgSize);
            }
        }
    }
    M_BuildAnm(true, false);
    AnmBuilder_WriteFile(&m_Builder, m_Directory, "player.anm");
    AnmBuilder_WriteFile(&m_Builder, m_Directory, "enemy.anm");
    M_BuildAnm(false, true);
    AnmBuilder_WriteFile(&m_Builder, m_Directory, "text.anm");
}

static void M_Begin(void)
{
    m_Directory = TestDir_Prepare("gui");
    Th11Data_WriteArchive(m_Directory, &m_Version, 1);
    M_MsgBegin();
    M_Op(65535, GUI_MSG_OP_END);
    M_WriteRoutes();
    GfxRecorder_Start();
    CHECK(Result_Ignore(Th11Data_Mount(m_Directory)));
    TestFonts_UseBuiltin();
    CHECK(Result_Ignore(Anm_InitText("IPAGothic")));
    Chain_Init();
    Anm_Init(&g_HeapAllocator);
    Render_Reset();
    Render_Select(RENDER_STAGE_PLAY_AREA);
    GameTime_Resume();
    Session_Reset();
    CHECK(Result_Ignore(Session_SetPowerLimits(80, 20)));
    CHECK(Result_Ignore(Session_StartGame(0, 0)));
    Progress_Reset();
    Sound_Reset();
    Buttons_ClearPlay();
    memset(&m_PlayerPos, 0, sizeof(m_PlayerPos));
    m_PlayerPos.y = 400;
    CHECK(Result_Ignore(Anm_Load(0, "text.anm")));
    CHECK(Result_Ignore(Ascii_Register()));
    CHECK(Result_Ignore(Anm_Load(PLAYER_ANM_SLOT, "player.anm")));
    CHECK(Result_Ignore(Anm_Load(M_ENEMY_SLOT, "enemy.anm")));
    CHECK(Result_Log(Gui_Register(&m_PlayerPos), LOG_LEVEL_ERROR));
    Gui_StartStage(false, false, 0);
    Gui_SetEnemyAnmSlot(M_ENEMY_SLOT);
    Gui_SetEnabled(true);
    m_EventCount = 0;
}

static void M_End(void)
{
    M_Unsubscribe();
    Gui_Remove(false);
    Ascii_Remove();
    Chain_Shutdown();
    Render_Shutdown();
    Anm_Shutdown();
    Anm_ShutdownText();
    Th11Data_Unmount();
    GfxRecorder_Stop();
    Mem_Free(m_Directory);
}

static void M_LoadScript(void)
{
    Gui_ClearStageResources(false);
    const SESSION_STAGE_ROUTE *const route = Session_GetRoute();
    Th11Data_WriteFile(
        m_Directory,
        route->msg_paths[g_Session->run.character][g_Session->run.partner],
        m_Msg, m_MsgSize);
    CHECK(Result_Log(Gui_LoadStage(), LOG_LEVEL_ERROR));
}

static void M_Tick(const int32_t count)
{
    for (int32_t i = 0; i < count; i++) {
        Gui_Update();
    }
}

static ANM_VM *M_Vm(const ANM_ID id)
{
    ANM_VM *const vm = Anm_Find(id);
    CHECK(vm != nullptr);
    return vm;
}

static void M_Draw(void)
{
    Gfx_BeginTick((GFX_COLOR) {});
    Chain_RunDraw();
    Gfx_EndTick();
}

static void M_Event(void *const arg, void *const data)
{
    CHECK(data == nullptr);
    CHECK(m_EventCount < 16);
    m_Events[m_EventCount] = *(const int32_t *)arg;
    m_EventStages[m_EventCount] = g_Session->run.stage;
    m_EventClears[m_EventCount] =
        Progress_GetRecord(g_Session->run.character, g_Session->run.partner)
            ->clears[g_Session->run.difficulty];
    m_EventCount++;
}

static void M_Subscribe(void)
{
    for (size_t i = 0; i < sizeof(m_EventNames) / sizeof(m_EventNames[0]);
         i++) {
        CHECK(Result_Ignore(Hook_Subscribe(
            m_EventNames[i], M_Event, (void *)&m_EventIndices[i])));
    }
}

static void M_Unsubscribe(void)
{
    for (size_t i = 0; i < sizeof(m_EventNames) / sizeof(m_EventNames[0]);
         i++) {
        Hook_Unsubscribe(m_EventNames[i], M_Event, (void *)&m_EventIndices[i]);
    }
}

TEST(registration_and_stage_start_match_embedded_scripts_and_pause_callbacks)
{
    M_Begin();
    CHECK_EQ_INT(g_Gui->timer.current, 0);
    CHECK_EQ_INT(g_Gui->timer.previous, -1);
    CHECK_EQ_INT(g_Gui->boss.seconds, -1);
    CHECK_EQ_INT(g_Gui->boss.previous_seconds, -1);
    CHECK_EQ_INT(g_Gui->enemy_anm_slot, M_ENEMY_SLOT);
    for (int32_t i = 0; i < GUI_LIVES_MAX; i++) {
        CHECK_EQ_INT(g_Gui->lives[i].script_index, i + 10);
    }
    for (int32_t i = 0; i < 4; i++) {
        CHECK_EQ_INT(g_Gui->gauges[i].script_index, i + 0x20);
    }
    CHECK_EQ_INT(g_Gui->timer_digits[0].script_index, 3);
    CHECK_EQ_INT(g_Gui->timer_digits[1].script_index, 4);
    CHECK_EQ_INT(g_Gui->marker.script_index, 0);
    CHECK_EQ_INT(M_Vm(g_Gui->frame)->script_index, 0);
    Gui_StartStage(true, true, 1);
    CHECK_EQ_INT(M_Vm(g_Gui->start_caption)->pending_interrupt, 3);
    CHECK_EQ_INT(M_Vm(g_Gui->difficulty_caption)->script_index, 0x3f);
    CHECK_EQ_INT(Chain_RunCalc(), CHAIN_RUN_CONTINUE);
    CHECK_EQ_INT(g_Gui->timer.current, 0);
    Gui_SetEnabled(true);
    CHECK_EQ_INT(Chain_RunCalc(), CHAIN_RUN_CONTINUE);
    CHECK_EQ_INT(g_Gui->timer.current, 1);
    M_End();
}

TEST(a_later_stage_of_a_run_shows_no_difficulty_at_the_top)
{
    M_Begin();
    CHECK_EQ_INT(g_Gui->start_caption, 0);
    CHECK_EQ_INT(M_Vm(g_Gui->difficulty_caption)->script_index, 0x3f);
    M_End();
}

TEST(life_fragments_and_reward_banners_use_source_events)
{
    M_Begin();
    Gui_RefreshLives();
    CHECK(
        g_Gui->lives[0].shown && g_Gui->lives[1].shown
        && g_Gui->lives[2].shown);
    CHECK_EQ_INT(g_Gui->lives[0].pending_interrupt, 2);
    CHECK_EQ_INT(g_Gui->lives[2].pending_interrupt, 7);
    CHECK(!g_Gui->lives[3].shown);
    Session_AddLifeFragment();
    Gui_RefreshLives();
    CHECK_EQ_INT(g_Gui->lives[2].pending_interrupt, 8);
    Gui_ShowFullPowerBanner();
    CHECK_EQ_INT(M_Vm(g_Gui->status)->script_index, 0x26);
    Gui_ShowHighScoreBanner();
    CHECK_EQ_INT(M_Vm(g_Gui->status)->script_index, 0x27);
    Gui_ShowExtendBanner();
    CHECK_EQ_INT(M_Vm(g_Gui->status)->script_index, 0x28);
    Gui_ShowStageClearCaption();
    CHECK_EQ_INT(M_Vm(g_Gui->caption)->script_index, 0x29);
    M_End();
}

TEST(score_velocity_high_score_and_stock_no_extend_threshold)
{
    M_Begin();
    Session_AddScore(3200);
    Gui_UpdateScore();
    CHECK_EQ_INT(g_Gui->displayed_score, 100);
    CHECK_EQ_INT(g_Gui->score_velocity, 100);
    CHECK_EQ_INT(g_Session->score.high, 100);
    Gui_UpdateScore();
    CHECK_EQ_INT(g_Gui->displayed_score, 200);
    CHECK_EQ_INT(g_Gui->score_velocity, 100);
    Session_AddScore(999999999);
    for (int32_t i = 0; i < 1800; i++) {
        Gui_UpdateScore();
    }
    CHECK_EQ_INT(g_Gui->displayed_score, 999999999);
    CHECK_EQ_INT(g_Session->player.extends, 0);
    CHECK_EQ_INT(g_Session->player.lives, 2);
    M_End();
}

TEST(gauge_dims_from_y_400_and_crops_and_steps_with_its_value)
{
    M_Begin();
    m_PlayerPos.x = -65;
    m_PlayerPos.y = 417;
    Gui_Update();
    CHECK((g_Gui->flags & GUI_FLAG_GAUGE_DIMMED) != 0);
    m_PlayerPos.y = 400;
    Gui_Update();
    CHECK((g_Gui->flags & GUI_FLAG_GAUGE_DIMMED) != 0);
    m_PlayerPos.y = 399;
    Gui_Update();
    CHECK((g_Gui->flags & GUI_FLAG_GAUGE_DIMMED) == 0);
    M_Tick(18);
    Session_AddGauge(10000);
    Gui_Update();
    CHECK_EQ_INT(g_Gui->gauges[1].pending_interrupt, 8);
    CHECK(g_Gui->gauges[1].sprite_width == 49.0f);
    CHECK(g_Gui->gauges[2].sprite_width == 0.0f);
    CHECK(
        g_Gui->gauges[1].uv[1].x
        == (float)(40.0 / 512.0 + g_Gui->gauges[1].uv[0].x + 0.017578125));
    Session_AddGauge(1000);
    Gui_Update();
    CHECK_EQ_INT(g_Gui->gauges[1].pending_interrupt, 9);
    Session_AddGauge(1000);
    Gui_Update();
    CHECK_EQ_INT(g_Gui->gauges[1].pending_interrupt, 10);
    M_End();
}

TEST(boss_gauge_countdown_titles_stars_and_visibility_are_independent)
{
    M_Begin();
    Gui_ShowBoss();
    Gui_ShowBossHealth(50, 100);
    Gui_ShowBossLives(2);
    Gui_ShowBossSeconds(120, 42);
    Gui_Update();
    CHECK(g_Gui->boss.gauge == 0.025f);
    CHECK_EQ_INT(g_Gui->boss.seconds, 99);
    CHECK_EQ_INT(g_Gui->boss.hundredths, 99);
    CHECK_EQ_INT(M_Vm(g_Gui->boss.name)->script_index, 0x69);
    CHECK_EQ_INT(M_Vm(g_Gui->boss.stars[0])->script_index, 0x2e);
    CHECK_EQ_INT(M_Vm(g_Gui->boss.stars[1])->script_index, 0x2f);
    Gui_ShowBossSeconds(9, 33);
    Sound_Reset();
    Gui_Update();
    CHECK_EQ_INT(g_Gui->timer_digits[0].sprite, 0xf3);
    CHECK_EQ_INT(g_Gui->timer_digits[1].sprite, 0xfc);
    CHECK_EQ_INT(g_Gui->timer_digits[0].pending_interrupt, 8);
    CHECK_EQ_INT(g_SoundEvents->queue[0], SOUND_EFFECT_TIMEOUT);
    Gui_ShowBossSeconds(4, 56);
    Sound_Reset();
    Gui_Update();
    CHECK_EQ_INT(g_Gui->timer_digits[0].pending_interrupt, 9);
    CHECK_EQ_INT(g_SoundEvents->queue[0], SOUND_EFFECT_TIMEOUT_2);
    Gui_SetBossBlocked(true);
    Gui_ShowBossSeconds(3, 0);
    Gui_Update();
    CHECK_EQ_INT(g_Gui->boss.previous_seconds, 4);
    CHECK(g_Gui->boss.gauge == 0);
    CHECK_EQ_INT(g_Gui->boss.name, 0);
    M_End();
}

TEST(boss_marker_phase_thresholds_keep_source_strict_edges)
{
    M_Begin();
    Gui_ShowBoss();
    Gui_ShowBossHealth(100, 100);
    Gui_ShowBossMarker(0, 700, false);
    Gui_Update();
    CHECK_EQ_INT(g_Gui->flags & 6u, 0);
    CHECK_EQ_INT(g_Gui->marker.color >> 24, 64);
    Gui_ShowBossMarker(0, 699, false);
    Gui_Update();
    CHECK_EQ_INT(g_Gui->flags & 6u, 2);
    Gui_ShowBossMarker(0, 399, false);
    Gui_Update();
    CHECK_EQ_INT(g_Gui->flags & 6u, 4);
    Gui_ShowBossMarker(0, 199, false);
    Gui_Update();
    CHECK_EQ_INT(g_Gui->flags & 6u, 6);
    Gui_ShowBossMarker(193, 201, false);
    Gui_Update();
    CHECK_EQ_INT(g_Gui->flags & 6u, 0);
    CHECK_EQ_INT(g_Gui->marker.color >> 24, 0);
    Gui_ShowBossMarker(64, 1999, true);
    Gui_Update();
    CHECK_EQ_INT(g_Gui->flags & 6u, 2);
    CHECK_EQ_INT(g_Gui->marker.color >> 24, 255);
    Gui_ShowBossMarker(64, 999, true);
    Gui_Update();
    CHECK_EQ_INT(g_Gui->flags & 6u, 4);
    Gui_ShowBossMarker(64, 399, true);
    Gui_Update();
    CHECK_EQ_INT(g_Gui->flags & 6u, 6);
    Gui_ShowBossMarker(64, 401, true);
    Gui_Update();
    CHECK_EQ_INT(g_Gui->flags & 6u, 0);
    M_End();
}

TEST(spell_bonus_digits_hide_leading_zeros_and_preserve_zero_rules)
{
    M_Begin();
    Gui_ShowSpellCardBonus(120);
    CHECK_EQ_INT(M_Vm(g_Gui->caption)->script_index, 0x24);
    CHECK(g_Gui->spell_time_shown);
    for (int32_t i = 0; i < 5; i++) {
        CHECK(!M_Vm(g_Gui->bonus_digits[i])->shown);
    }
    CHECK_EQ_INT(M_Vm(g_Gui->bonus_digits[5])->sprite, 0xf4);
    CHECK_EQ_INT(M_Vm(g_Gui->bonus_digits[6])->sprite, 0xf5);
    CHECK_EQ_INT(M_Vm(g_Gui->bonus_digits[7])->sprite, 0xf3);
    Gui_ShowSpellCardBonus(0);
    for (int32_t i = 0; i < 8; i++) {
        CHECK(!M_Vm(g_Gui->bonus_digits[i])->shown);
    }
    Gui_ShowSpellFailedPopup();
    CHECK_EQ_INT(M_Vm(g_Gui->caption)->script_index, 0x25);
    M_End();
}

TEST(draw_queues_values_time_and_solid_boss_sections)
{
    M_Begin();
    Gui_ShowBoss();
    Gui_ShowBossHealth(100, 100);
    Gui_ShowBossSeconds(8, 77);
    Gui_ShowBossSection(0, 0.01f, (int32_t)0xff00ff00);
    Gui_ShowSpellCardBonus(100);
    Gui_SetSpellTime(true, 125, 0);
    Gui_Update();
    M_Draw();
    CHECK(GfxRecorder_QuadCount() >= 7);
    CHECK(g_AsciiText->string_count >= 13);
    bool current_time = false;
    bool invalid_best = false;
    bool fraction = false;
    bool point_value = false;
    for (int32_t i = 0; i < g_AsciiText->string_count; i++) {
        const ASCII_STRING *const string = &g_AsciiText->strings[i];
        if (strcmp(string->text, "  2.") == 0) {
            current_time = true;
        }
        if (strcmp(string->text, "999.") == 0) {
            invalid_best = true;
        }
        if (strcmp(string->text, "77") == 0 && string->pos.x == 402) {
            fraction |= string->overlay && !string->shadow;
        }
        // The point item value sits on the bottom line of the HUD.
        if (string->pos.x == 48 && string->pos.y == 455) {
            point_value |= string->overlay && !string->shadow;
        }
    }
    CHECK(current_time && invalid_best && fraction && point_value);
    Gui_SetSpellTime(false, 0, 0);
    M_Draw();
    CHECK(!g_Gui->spell_time_shown);
    CHECK_EQ_INT(g_Gui->spell_time_caption, 0);
    M_End();
}

TEST(dialogue_creation_sets_text_properties_and_starts_synchronously)
{
    M_Begin();
    M_Subscribe();
    CHECK(Result_Ignore(
        Hook_Subscribe(GUI_EVENT_MSG_START, M_ObserveStart, nullptr)));
    CHECK(Result_Ignore(Gui_StartMsg(2)));
    Hook_Unsubscribe(GUI_EVENT_MSG_START, M_ObserveStart, nullptr);
    CHECK(Gui_IsMsgRunning());
    CHECK_EQ_INT(g_Gui->msg.index, 2);
    CHECK_EQ_INT(g_Gui->msg.timer.current, 0);
    CHECK_EQ_INT(g_Gui->msg.elapsed.current, 0);
    CHECK_EQ_INT(g_Session->timeline.base, 3);
    CHECK_EQ_INT(m_EventCount, 1);
    CHECK_EQ_INT(m_Events[0], 0);
    for (int32_t i = 0; i < 2; i++) {
        CHECK_EQ_INT(M_Vm(g_Gui->msg.lines[i])->font_width, 16);
        CHECK_EQ_INT(M_Vm(g_Gui->msg.lines[i])->font_height, 16);
        CHECK_EQ_INT(M_Vm(g_Gui->msg.annotations[i])->font_width, 16);
        CHECK_EQ_INT(M_Vm(g_Gui->msg.annotations[i])->font_height, 16);
    }
    CHECK_EQ_INT(g_Gui->msg.colors[0], 0xf8f08f);
    CHECK_EQ_INT(g_Gui->msg.colors[1], 0x8088ff);
    CHECK_EQ_INT(g_Gui->msg.colors[2], 0xd8d8d8);
    CHECK(!Result_Ignore(Gui_StartMsg(-1)));
    CHECK_EQ_INT(g_Gui->msg.index, 2);
    M_End();
}

TEST(dialogue_wait_preserves_pc_time_and_uses_recorded_skip_low_bit)
{
    M_Begin();
    M_MsgBegin();
    M_Value(0, GUI_MSG_OP_SKIPPABLE, 2);
    M_Value(0, GUI_MSG_OP_WAIT, 5);
    M_Op(0, GUI_MSG_OP_RELEASE_TIMELINE);
    M_Op(10, GUI_MSG_OP_END);
    M_LoadScript();
    CHECK(Result_Ignore(Gui_StartMsg(0)));
    M_Tick(1);
    CHECK_EQ_INT(g_Gui->msg.pc, 1);
    CHECK_EQ_INT(g_Gui->msg.timer.current, 0);
    CHECK_EQ_INT(g_Gui->msg.wait.current, 4);
    CHECK_EQ_INT(g_Gui->msg.elapsed.current, 1);
    Buttons_Play(BUTTONS_MASK_skip, 0, 0);
    Gui_Update();
    CHECK_EQ_INT(g_Gui->msg.pc, 1);
    CHECK_EQ_INT(g_Gui->msg.timer.current, 0);
    CHECK_EQ_INT(g_Gui->msg.wait.current, 3);
    Buttons_Play(0, BUTTONS_MASK_shoot, 0);
    Gui_Update();
    CHECK_EQ_INT(g_Gui->msg.pc, 3);
    CHECK_EQ_INT(Gui_GetMsgDelay(), 1);
    CHECK_EQ_INT(g_SoundEvents->queue[0], 0);
    Buttons_ClearPlay();
    Gui_Update();
    CHECK_EQ_INT(Gui_GetMsgDelay(), 0);
    M_End();
}

TEST(skippable_wait_skips_silently_and_ends_on_the_next_skip_jump)
{
    M_Begin();
    M_MsgBegin();
    M_Value(0, GUI_MSG_OP_SKIPPABLE, -1);
    M_Value(0, GUI_MSG_OP_WAIT, 20);
    M_Op(0, GUI_MSG_OP_RELEASE_TIMELINE);
    M_Op(100, GUI_MSG_OP_END);
    M_LoadScript();
    CHECK(Result_Ignore(Gui_StartMsg(0)));
    M_Tick(1);
    CHECK_EQ_INT(g_Gui->msg.pc, 1);
    Sound_Reset();
    Buttons_Play(BUTTONS_MASK_skip, 0, 0);
    Gui_Update();
    CHECK_EQ_INT(g_Gui->msg.pc, 3);
    CHECK_EQ_INT(g_Gui->msg.wait.current, 0);
    CHECK_EQ_INT(g_SoundEvents->queue[0], -1);
    CHECK_EQ_INT(Gui_GetMsgDelay(), 1);
    Gui_Update();
    CHECK(!Gui_IsMsgRunning());
    CHECK_EQ_INT(g_Session->timeline.base, 0);
    M_End();
}

TEST(
    wait_subtraction_uses_fractional_speed_without_advancing_the_instruction_clock)
{
    M_Begin();
    M_MsgBegin();
    M_Value(0, GUI_MSG_OP_WAIT, 3);
    M_Op(100, GUI_MSG_OP_END);
    M_LoadScript();
    CHECK(Result_Ignore(Gui_StartMsg(0)));
    M_Tick(1);
    CHECK_EQ_INT(g_Gui->msg.wait.current, 2);
    GameTime_SlowDown(0.5f);
    Gui_Update();
    CHECK(g_Gui->msg.wait.elapsed == 1.5f);
    CHECK_EQ_INT(g_Gui->msg.timer.current, 0);
    M_Tick(2);
    CHECK_EQ_INT(g_Gui->msg.pc, 1);
    CHECK_EQ_INT(g_Gui->msg.wait.current, 0);
    CHECK(g_Gui->msg.timer.elapsed == 0.5f);
    CHECK_EQ_INT(g_SoundEvents->queue[0], 0);
    Gui_Update();
    CHECK(g_Gui->msg.timer.elapsed == 1.0f);
    M_End();
}

TEST(dialogue_focus_text_ruby_narrator_offset_and_hide_operations)
{
    M_Begin();
    M_MsgBegin();
    M_Op(0, GUI_MSG_OP_SHOW_PLAYER);
    M_Op(0, GUI_MSG_OP_SHOW_BOSS);
    M_Op(0, GUI_MSG_OP_SHOW_TEXT_BOX);
    M_Op(0, GUI_MSG_OP_FOCUS_PLAYER);
    M_Value(0, GUI_MSG_OP_TEXT_OFFSET, 42);
    M_Text(0, GUI_MSG_OP_FIRST_LINE, "First");
    M_Text(0, GUI_MSG_OP_SECOND_LINE, "Second");
    M_Op(1, GUI_MSG_OP_FOCUS_BOSS);
    M_Op(2, GUI_MSG_OP_FOCUS_NARRATOR);
    M_Op(2, GUI_MSG_OP_NARRATOR_FONT);
    M_Text(2, GUI_MSG_OP_TEXT, "One");
    M_Text(2, GUI_MSG_OP_TEXT, "|3,6,ruby");
    M_Text(2, GUI_MSG_OP_TEXT, "Two");
    M_Op(2, GUI_MSG_OP_CLEAR_TEXT);
    M_Op(2, GUI_MSG_OP_DIM_PLAYER);
    M_Op(2, GUI_MSG_OP_DIM_BOSS);
    M_Value(2, GUI_MSG_OP_TEXT_OFFSET, -17);
    M_Op(3, GUI_MSG_OP_HIDE_PLAYER);
    M_Op(3, GUI_MSG_OP_HIDE_BOSS);
    M_Op(3, GUI_MSG_OP_HIDE_TEXT_BOX);
    M_Op(100, GUI_MSG_OP_END);
    M_LoadScript();
    CHECK(Result_Ignore(Gui_StartMsg(0)));
    M_Tick(1);
    CHECK_EQ_INT(g_Gui->msg.speaker, GUI_MSG_SIDE_PLAYER);
    CHECK_EQ_INT(M_Vm(g_Gui->msg.player)->script_index, 0x33);
    CHECK_EQ_INT(M_Vm(g_Gui->msg.opponent)->script_index, 0x34);
    CHECK_EQ_INT(M_Vm(g_Gui->msg.panel)->script_index, 0x2d);
    CHECK(M_Vm(g_Gui->msg.lines[0])->pos_offset.x == 8);
    CHECK(M_Vm(g_Gui->msg.lines[0])->origin.y == 42);
    Gui_Update();
    CHECK_EQ_INT(g_Gui->msg.speaker, GUI_MSG_SIDE_BOSS);
    CHECK(M_Vm(g_Gui->msg.lines[0])->origin.y == 0);
    Gui_Update();
    CHECK_EQ_INT(g_Gui->msg.speaker, GUI_MSG_SIDE_NARRATOR);
    CHECK_EQ_INT(g_Gui->msg.flags & 2u, 2);
    CHECK_EQ_INT(g_Gui->msg.line, 0);
    CHECK(!g_Gui->msg.initialized);
    CHECK_EQ_INT(M_Vm(g_Gui->msg.lines[0])->pending_interrupt, 3);
    CHECK_EQ_INT(M_Vm(g_Gui->msg.player)->pending_interrupt, 7);
    CHECK_EQ_INT(M_Vm(g_Gui->msg.opponent)->pending_interrupt, 7);
    CHECK(M_Vm(g_Gui->msg.annotations[1])->origin.y == -17);
    Gui_Update();
    CHECK_EQ_INT(g_Gui->msg.player, 0);
    CHECK_EQ_INT(g_Gui->msg.opponent, 0);
    CHECK_EQ_INT(M_Vm(g_Gui->msg.panel)->pending_interrupt, 1);
    M_End();
}

static ANM_VM *M_FindChild(const ANM_ID id, const int32_t script)
{
    for (ANM_VM *vm = Anm_Find(id); vm != nullptr; vm = vm->next_child) {
        if (vm->script_index == script) {
            return vm;
        }
    }
    TEST_FAIL("missing child %d", script);
    return nullptr;
}

static void M_CheckPortrait(
    const int32_t stage, const int32_t character, const int32_t index,
    const int32_t expression, const int32_t child, const int32_t sprite0,
    const int32_t sprite1, const int32_t sprite2)
{
    Session_SetStage(stage);
    Session_SetCharacter(character);
    M_MsgBegin();
    M_Op(0, GUI_MSG_OP_SHOW_PLAYER);
    M_Op(0, GUI_MSG_OP_SHOW_BOSS);
    M_Value(0, GUI_MSG_OP_PLAYER_FACE, expression);
    M_Value(0, GUI_MSG_OP_BOSS_FACE, expression);
    M_Op(0, GUI_MSG_OP_BOSS_TITLE);
    M_Op(100, GUI_MSG_OP_END);
    M_LoadScript();
    CHECK(Result_Ignore(Gui_StartMsg(index)));
    M_Tick(1);
    const int32_t player_child = 0x27 + character * 0x14;
    for (int32_t i = 0; i < 3; i++) {
        CHECK_EQ_INT(
            M_FindChild(g_Gui->msg.player, player_child + i * 4)->sprite,
            expression + (character == 0 ? 0x40 : 0x4d) + i * 8);
    }
    const int32_t base = child + character * 0x14;
    CHECK_EQ_INT(
        M_FindChild(g_Gui->msg.opponent, base)->sprite, expression + sprite0);
    CHECK_EQ_INT(
        M_FindChild(g_Gui->msg.opponent, base + 4)->sprite,
        expression + sprite1);
    CHECK_EQ_INT(
        M_FindChild(g_Gui->msg.opponent, base + 8)->sprite,
        expression + sprite2);
    CHECK_EQ_INT(M_FindChild(g_Gui->msg.opponent, base)->file, M_ENEMY_SLOT);
    CHECK_EQ_INT(M_Vm(g_Gui->msg.boss_title)->script_index, m_Titles[stage]);
    Gui_ClearStageResources(false);
}

TEST(stage_one_to_four_portraits_bind_their_expression_rows)
{
    M_Begin();
    for (int32_t character = 0; character < CHARACTER_COUNT; character++) {
        M_CheckPortrait(STAGE_1, character, 0, 1, 0x28, 0x10, 0x18, 0x21);
        M_CheckPortrait(STAGE_2, character, 0, 1, 0x28, 8, 0x10, 0x19);
        M_CheckPortrait(STAGE_3, character, 0, 1, 0x28, 8, 0x11, 0x1a);
        M_CheckPortrait(STAGE_4, character, 0, 1, 0x28, 0x12, 0x1b, 0x24);
    }
    M_End();
}

TEST(stage_five_and_six_portraits_select_boss_and_midboss_children)
{
    M_Begin();
    for (int32_t character = 0; character < CHARACTER_COUNT; character++) {
        M_CheckPortrait(STAGE_5, character, 0, 1, 0x29, 0x10, 0x19, 0x22);
        M_CheckPortrait(STAGE_6, character, 0, 1, 0x2a, 0x1d, 0x26, 0x2f);
        M_CheckPortrait(STAGE_6, character, 2, 1, 0x29, 0x3c, 0x44, 0x4c);
    }
    M_End();
}

TEST(extra_portraits_cover_midboss_and_both_expression_ranges)
{
    M_Begin();
    for (int32_t character = 0; character < CHARACTER_COUNT; character++) {
        M_CheckPortrait(STAGE_EXTRA, character, 0, 11, 0x28, 0xd, 0x19, 0x25);
        M_CheckPortrait(STAGE_EXTRA, character, 0, 12, 0x28, 0x29, 0x31, 0x39);
        M_CheckPortrait(STAGE_EXTRA, character, 2, 1, 0x28, 0x35, 0x3d, 0x45);
    }
    M_End();
}

TEST(boss_music_and_fades_publish_music_commands_and_progress)
{
    M_Begin();
    M_MsgBegin();
    M_Op(0, GUI_MSG_OP_BOSS_MUSIC);
    M_Op(0, GUI_MSG_OP_FADE_OUT_MUSIC);
    M_Op(100, GUI_MSG_OP_END);
    M_LoadScript();
    CHECK(Result_Ignore(Gui_StartMsg(0)));
    M_Tick(1);
    CHECK_EQ_INT(g_SoundEvents->command_count, 2);
    CHECK_EQ_INT(g_SoundEvents->commands[0].kind, SOUND_MUSIC_PLAY);
    CHECK_EQ_INT(g_SoundEvents->commands[0].slot, 1);
    CHECK_EQ_INT(g_SoundEvents->commands[1].kind, SOUND_MUSIC_FADE_OUT);
    CHECK(g_SoundEvents->commands[1].fade_seconds == 2.0f);
    CHECK(g_Progress->settings.bgm_heard[Session_GetRoute()->bgm[1]]);
    Session_SetStage(STAGE_6);
    M_LoadScript();
    Sound_Reset();
    CHECK(Result_Ignore(Gui_StartMsg(0)));
    M_Tick(1);
    CHECK(g_SoundEvents->commands[1].fade_seconds == 8.0f);
    M_End();
}

static void M_ClearScript(void)
{
    M_MsgBegin();
    M_Op(0, GUI_MSG_OP_STAGE_CLEAR);
    M_Op(1000, GUI_MSG_OP_END);
    M_LoadScript();
    M_Subscribe();
    CHECK(Result_Ignore(Gui_StartMsg(0)));
    M_Tick(1);
}

TEST(the_stage_clear_holds_the_next_stage_for_120_frames)
{
    M_Begin();
    CHECK(!Gui_IsStageClearHeld());
    M_ClearScript();
    CHECK(Gui_IsStageClearHeld());
    M_Tick(119);
    CHECK(Gui_IsStageClearHeld());
    M_Tick(1);
    CHECK(!Gui_IsStageClearHeld());
    M_End();
}

TEST(a_loading_calc_steps_the_hud_but_keeps_its_timer_at_zero)
{
    M_Begin();
    M_ClearScript();
    M_Tick(5);
    const int32_t gauge_time = g_Gui->gauges[0].time.current;
    const int32_t transition = g_Gui->transition.current;
    Gui_UpdateLoading();
    CHECK_EQ_INT(g_Gui->gauges[0].time.current, gauge_time + 1);
    CHECK_EQ_INT(g_Gui->transition.current, transition + 1);
    CHECK_EQ_INT(g_Gui->timer.current, 0);
    M_End();
}

TEST(normal_stage_clear_adds_bonus_and_notifies_before_advancing)
{
    M_Begin();
    M_ClearScript();
    CHECK_EQ_INT(g_Session->score.value, 300000);
    CHECK_EQ_INT(g_Gui->clear_bonus, 3000000);
    CHECK_EQ_INT(M_Vm(g_Gui->clear_caption)->script_index, 0x48);
    CHECK_EQ_INT(g_Session->run.stage, STAGE_2);
    CHECK_EQ_INT(m_EventCount, 3);
    CHECK_EQ_INT(m_Events[1], 1);
    CHECK_EQ_INT(m_Events[2], 2);
    CHECK_EQ_INT(m_EventStages[2], STAGE_1);
    CHECK(g_Progress->records[0].practice[DIFFICULTY_NORMAL][0].cleared);
    CHECK_EQ_INT(g_Gui->transition.current, 0);
    const ANM_ID clear_caption = g_Gui->clear_caption;
    Gui_EndStageClear();
    CHECK_EQ_INT(g_Gui->clear_caption, clear_caption);
    CHECK_EQ_INT(M_Vm(clear_caption)->pending_interrupt, 1);
    CHECK(!M_Vm(clear_caption)->removing);
    CHECK_EQ_INT(g_Gui->flags & GUI_FLAG_STAGE_CLEAR, 0);
    M_End();
}

TEST(practice_and_a_practice_replay_take_the_menu_gates)
{
    M_Begin();
    Session_SetPractice(true);
    M_ClearScript();
    CHECK_EQ_INT(m_Events[2], 3);
    CHECK_EQ_INT(g_Session->run.stage, STAGE_1);
    CHECK(g_Progress->records[0].practice[DIFFICULTY_NORMAL][0].cleared);
    M_Unsubscribe();
    Gui_ClearStageResources(false);
    Session_SetPractice(false);
    Session_SetReplay(true);
    Gui_SetReplayPractice(true);
    m_EventCount = 0;
    M_ClearScript();
    CHECK_EQ_INT(m_Events[2], 4);
    CHECK_EQ_INT(g_Session->run.stage, STAGE_1);
    M_End();
}

TEST(stage_six_clear_scores_then_fades_at_180_and_ends_after_379)
{
    M_Begin();
    Session_SetStage(STAGE_6);
    Session_SetPower(40);
    M_ClearScript();
    CHECK_EQ_INT(g_Session->score.value, 11400000);
    CHECK_EQ_INT(g_Gui->clear_bonus, 64000000);
    CHECK_EQ_INT(g_Progress->records[0].clears[DIFFICULTY_NORMAL], 1);
    CHECK((g_Gui->flags & GUI_FLAG_ENDING) != 0);
    M_Tick(179);
    M_Draw();
    const int32_t before_fade = GfxRecorder_QuadCount();
    Gui_Update();
    M_Draw();
    CHECK(GfxRecorder_QuadCount() > before_fade);
    M_Tick(199);
    CHECK_EQ_INT(g_Gui->clear_frames, 379);
    CHECK_EQ_INT(m_EventCount, 2);
    Gui_Update();
    CHECK_EQ_INT(m_EventCount, 3);
    CHECK_EQ_INT(m_Events[2], 5);
    Gui_Update();
    CHECK_EQ_INT(m_EventCount, 4);
    M_End();
}

TEST(extra_clear_notifies_menu_before_counting_the_clear)
{
    M_Begin();
    Session_SetStage(STAGE_EXTRA);
    Session_SetDifficulty(DIFFICULTY_EXTRA);
    CHECK(Result_Ignore(Session_StartGame(0, 0)));
    Session_SetPower(40);
    M_ClearScript();
    CHECK_EQ_INT(g_Session->score.value, 30500000);
    CHECK_EQ_INT(m_Events[2], 3);
    CHECK_EQ_INT(m_EventClears[2], 0);
    CHECK_EQ_INT(g_Progress->records[0].clears[DIFFICULTY_EXTRA], 1);
    CHECK_EQ_INT(g_Gui->flags & GUI_FLAG_ENDING, 0);
    M_End();
}

static void M_ChangeSpeed(void *const arg, void *const data)
{
    GameTime_SlowDown(0.25f);
}

TEST(synchronous_clear_handlers_change_the_speed_seen_by_later_clocks)
{
    M_Begin();
    Session_SetPractice(true);
    CHECK(Result_Ignore(
        Hook_Subscribe(GUI_EVENT_CLEAR_MENU, M_ChangeSpeed, nullptr)));
    M_ClearScript();
    CHECK(g_Gui->msg.timer.elapsed == 0.25f);
    CHECK(g_Gui->msg.elapsed.elapsed == 0.25f);
    CHECK(g_Gui->timer.elapsed == 0.25f);
    CHECK(g_Gui->transition.elapsed == 0.0f);
    Hook_Unsubscribe(GUI_EVENT_CLEAR_MENU, M_ChangeSpeed, nullptr);
    M_End();
}

TEST(stage_clear_loads_the_next_stage_logo_and_dialogue)
{
    M_Begin();
    CHECK(Anm_GetFile(GUI_LOGO_SLOT)->sprites[0].x1 == 16.0f);
    Gui_EndStage();
    CHECK(Anm_GetFile(GUI_LOGO_SLOT) == nullptr);
    CHECK(g_Gui->msg.file.scripts == nullptr);
    Session_SetStage(STAGE_2);
    const SESSION_STAGE_ROUTE *const route = Session_GetRoute();
    M_BuildAnm(false, true);
    AnmBuilder_WriteFile(&m_Builder, m_Directory, route->logo_anm_path);
    M_MsgBegin();
    M_Op(7, GUI_MSG_OP_END);
    Th11Data_WriteFile(
        m_Directory,
        route->msg_paths[g_Session->run.character][g_Session->run.partner],
        m_Msg, m_MsgSize);
    CHECK(Result_Log(Gui_LoadStage(), LOG_LEVEL_ERROR));
    CHECK(Anm_GetFile(GUI_LOGO_SLOT)->sprites[0].x1 == 128.0f);
    CHECK_EQ_INT(g_Gui->msg.file.scripts[0].instrs[0].time, 7);
    M_End();
}

TEST(spell_bonus_plays_on_into_the_next_stage_without_the_time_box)
{
    M_Begin();
    Gui_SetSpellTime(true, 1067, 0);
    Gui_ShowSpellCardBonus(670620);
    Gui_EndStage();
    Gui_SetSpellTime(false, 0, 0);
    Gui_SetSpellTime(true, 0, 0);
    CHECK_EQ_INT(M_Vm(g_Gui->caption)->script_index, 0x24);
    CHECK_EQ_INT(M_Vm(g_Gui->bonus_digits[7])->sprite, 0xf3);
    CHECK(!g_Gui->spell_time_shown);
    CHECK_EQ_INT(g_Gui->spell_time_caption, 0);
    M_End();
}

TEST(active_reload_fails_without_dangling_the_script_and_bad_reload_stays_empty)
{
    M_Begin();
    CHECK(Result_Ignore(Gui_StartMsg(0)));
    const GUI_MSG_SCRIPT *const script = g_Gui->msg.script;
    CHECK(!Result_Ignore(Gui_LoadStage()));
    CHECK(g_Gui->msg.script == script);
    Gui_EndStage();
    const uint8_t bad[] = { 0xff, 0xff, 0xff, 0xff };
    const char *const path = Session_GetRoute()->msg_paths[0][0];
    Th11Data_WriteFile(m_Directory, path, bad, sizeof(bad));
    CHECK(!Result_Ignore(Gui_LoadStage()));
    CHECK(!Gui_IsMsgRunning());
    CHECK(g_Gui->msg.file.scripts == nullptr);
    M_End();
}

TEST(removal_and_chain_shutdown_release_callbacks_and_keep_common_files)
{
    M_Begin();
    CHECK(Result_Ignore(Gui_StartMsg(0)));
    const ANM_ID text = g_Gui->msg.lines[0];
    const ANM_FILE *const front = Anm_GetFile(GUI_SLOT);
    Gui_Remove(false);
    CHECK(!g_Gui->registered);
    CHECK(Anm_GetFile(GUI_LOGO_SLOT) == nullptr);
    CHECK(Anm_GetFile(GUI_SLOT) == front);
    CHECK(Anm_GetFile(ASCII_SLOT) != nullptr);
    CHECK(M_Vm(text)->removing);
    Gui_Remove(false);
    CHECK(Result_Ignore(Gui_Register(&m_PlayerPos)));
    Chain_Shutdown();
    CHECK(!g_Gui->registered);
    CHECK_EQ_INT(Chain_RunCalc(), CHAIN_RUN_QUIT);
    M_End();
}

static bool M_HasJapanese(const char *const text)
{
    const size_t size = strlen(text);
    for (size_t i = 0; i + 2 < size; i++) {
        const uint8_t first = (uint8_t)text[i];
        if (first < 0xe3 || first > 0xe9) {
            continue;
        }
        const uint32_t code = (uint32_t)(first & 15u) << 12
            | (uint32_t)((uint8_t)text[i + 1] & 63u) << 6
            | ((uint8_t)text[i + 2] & 63u);
        if ((code >= 0x3040 && code <= 0x30ff)
            || (code >= 0x3400 && code <= 0x9fff)) {
            return true;
        }
    }
    return false;
}

static int32_t M_FirstJapaneseText(const GUI_MSG_SCRIPT *const script)
{
    bool narrator_font = false;
    for (int32_t i = 0; i < script->count; i++) {
        const GUI_MSG_INSTR *const instr = &script->instrs[i];
        switch (instr->opcode) {
        case GUI_MSG_OP_FOCUS_PLAYER:
        case GUI_MSG_OP_FOCUS_BOSS:
            narrator_font = false;
            break;
        case GUI_MSG_OP_FOCUS_NARRATOR:
        case GUI_MSG_OP_NARRATOR_FONT:
            narrator_font = true;
            break;
        default:
            break;
        }
        if (!narrator_font && instr->text != nullptr && instr->text[0] != '|'
            && M_HasJapanese(instr->text)) {
            return i;
        }
    }
    return -1;
}

static M_TEXT_SNAPSHOT M_Snapshot(const ANM_ID id)
{
    const ANM_VM *const vm = M_Vm(id);
    CHECK(vm->sprite_data != nullptr);
    const ANM_SPRITE *const sprite = vm->sprite_data;
    M_TEXT_SNAPSHOT snapshot = {
        .id = id,
        .texture = Anm_GetTexture(sprite->texture),
        .left = (int32_t)sprite->x0,
        .top = (int32_t)sprite->y0,
    };
    const IMAGE *const image = GfxRecorder_TextureImage(snapshot.texture);
    CHECK(image != nullptr);
    CHECK(Result_Log(
        Image_Crop(
            image, snapshot.left, snapshot.top,
            (int32_t)sprite->x1 - snapshot.left,
            (int32_t)sprite->y1 - snapshot.top, &g_HeapAllocator,
            &snapshot.before),
        LOG_LEVEL_ERROR));
    return snapshot;
}

static bool M_HasChangedInk(const M_TEXT_SNAPSHOT *const snapshot)
{
    const IMAGE *const image = GfxRecorder_TextureImage(snapshot->texture);
    CHECK(image != nullptr);
    int32_t changed_ink = 0;
    for (int32_t y = 0; y < snapshot->before.height; y++) {
        for (int32_t x = 0; x < snapshot->before.width; x++) {
            const uint8_t *const before = snapshot->before.pixels
                + ((size_t)y * snapshot->before.width + x) * 4;
            const uint8_t *const after = image->pixels
                + ((size_t)(snapshot->top + y) * image->width + snapshot->left
                   + x)
                    * 4;
            if (memcmp(before, after, 4) != 0 && after[3] != 0) {
                changed_ink++;
            }
        }
    }
    return changed_ink > 0;
}

static void M_ReachJapaneseInk(void)
{
    const GUI_MSG_SCRIPT *const script = g_Gui->msg.script;
    CHECK(script != nullptr);
    const int32_t target = M_FirstJapaneseText(script);
    CHECK(target >= 0);
    if (target < 0) {
        return;
    }
    const int64_t limit =
        (int64_t)script->instrs[target].time + script->count + 2;
    CHECK(limit <= 600);
    if (limit > 600) {
        return;
    }
    M_TEXT_SNAPSHOT snapshots[2] = {
        M_Snapshot(g_Gui->msg.lines[0]),
        M_Snapshot(g_Gui->msg.lines[1]),
    };
    bool reached = false;
    for (int32_t frame = 0; frame < limit && Gui_IsMsgRunning(); frame++) {
        const int32_t pc = g_Gui->msg.pc;
        if (pc < target && script->instrs[pc].opcode == GUI_MSG_OP_WAIT) {
            Buttons_Play(0, BUTTONS_MASK_shoot, 0);
        } else {
            Buttons_ClearPlay();
        }
        Gui_Update();
        if (g_Gui->msg.pc > target) {
            reached = true;
            break;
        }
        Anm_UpdatePrimary();
    }
    CHECK(reached);
    CHECK(Gui_IsMsgRunning());
    ANM_ID ink_id = 0;
    GFX_TEXTURE *ink_texture = nullptr;
    for (int32_t i = 0; i < 2; i++) {
        if (reached && M_HasChangedInk(&snapshots[i])) {
            ink_id = snapshots[i].id;
            ink_texture = snapshots[i].texture;
        }
        Image_Free(&snapshots[i].before);
    }
    CHECK(ink_id != 0);
    if (ink_id != 0) {
        bool drew = false;
        // Let the interrupt-2 fade advance without changing its state.
        for (int32_t frame = 0; frame < 16 && !drew; frame++) {
            Anm_UpdatePrimary();
            ANM_VM *const vm = M_Vm(ink_id);
            Gfx_BeginTick((GFX_COLOR) {});
            Anm_DrawSprite(vm, Render_GetDraw());
            Gfx_EndTick();
            for (int32_t i = 0; i < GfxRecorder_QuadCount(); i++) {
                if (GfxRecorder_Quad(i)->texture == ink_texture) {
                    drew = true;
                }
            }
            if (!drew && (frame == 0 || frame == 15)) {
                const int32_t texture =
                    vm->sprite_data != nullptr ? vm->sprite_data->texture : -1;
                printf(
                    "  text fade update %d: shown=%d visible=%d alpha=%u "
                    "mode=%u "
                    "pos=(%g,%g,%g) offset=(%g,%g,%g) sprite=%d texture=%d "
                    "interp=%d/%d start=%d goal=%d\n",
                    frame + 1, vm->shown, vm->visible, vm->color >> 24,
                    vm->draw_mode, (double)vm->pos.x, (double)vm->pos.y,
                    (double)vm->pos.z, (double)vm->pos_offset.x,
                    (double)vm->pos_offset.y, (double)vm->pos_offset.z,
                    vm->sprite, texture, vm->alpha_interp.timer.current,
                    vm->alpha_interp.end_time, vm->alpha_interp.start[0],
                    vm->alpha_interp.goal[0]);
            }
        }
        CHECK(drew);
    }
    Buttons_ClearPlay();
}

static void M_Retail(const int32_t stage, const int32_t character)
{
    READER probe;
    CHECK(Result_Log(Th11Data_OpenRetailArchive(&probe), LOG_LEVEL_ERROR));
    Reader_Close(&probe);
    GfxRecorder_Start();
    CHECK(Result_Log(Th11Data_MountRetail(), LOG_LEVEL_ERROR));
    TestFonts_UseBuiltin();
    CHECK(Result_Log(Anm_InitText("IPAGothic"), LOG_LEVEL_ERROR));
    Chain_Init();
    Anm_Init(&g_HeapAllocator);
    Render_Reset();
    Render_Select(RENDER_STAGE_PLAY_AREA);
    GameTime_Resume();
    Session_Reset();
    Session_SetStage(stage);
    Session_SetCharacter(character);
    CHECK(Result_Ignore(Session_SetPowerLimits(80, 20)));
    CHECK(Result_Ignore(Session_StartGame(0, 0)));
    Progress_Reset();
    Sound_Reset();
    Buttons_ClearPlay();
    memset(&m_PlayerPos, 0, sizeof(m_PlayerPos));
    m_PlayerPos.y = 400;
    CHECK(Result_Log(Anm_Load(0, "text.anm"), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Ascii_Register(), LOG_LEVEL_ERROR));
    CHECK(Result_Log(
        Anm_Load(PLAYER_ANM_SLOT, character == 0 ? "pl00.anm" : "pl01.anm"),
        LOG_LEVEL_ERROR));
    CHECK(Result_Log(EnemyEcl_Load(stage), LOG_LEVEL_ERROR));
    CHECK(EnemyEcl_GetAnmSlot(2) >= 0);
    CHECK(Result_Log(Gui_Register(&m_PlayerPos), LOG_LEVEL_ERROR));
    Gui_StartStage(false, false, 0);
    Gui_SetEnemyAnmSlot(EnemyEcl_GetAnmSlot(2));
    Gui_SetEnabled(true);
    Gui_ShowBoss();
    Gui_ShowBossHealth(1000, 1000);
    Gui_ShowBossLives(2);
    Gui_ShowBossSeconds(45, 99);
    Gui_ShowBossMarker(60, 3000, false);
    int32_t shots = 0;
    for (int32_t frame = 0; frame < 60; frame++) {
        Gui_Update();
        Anm_UpdatePrimary();
        if (frame == 10 || frame == 30 || frame == 59) {
            M_Draw();
            CHECK(GfxRecorder_QuadCount() > 0);
            shots++;
        }
    }
    CHECK_EQ_INT(shots, 3);
    CHECK(g_Gui->msg.file.count > 0);
    CHECK(Result_Log(Gui_StartMsg(0), LOG_LEVEL_ERROR));
    if (stage == STAGE_1 && character == CHARACTER_REIMU) {
        M_ReachJapaneseInk();
    }
    for (int32_t frame = 0; frame < 5; frame++) {
        Gui_Update();
        Anm_UpdatePrimary();
        M_Draw();
        CHECK(GfxRecorder_QuadCount() > 0);
    }
    Gui_Remove(false);
    EnemyEcl_Free();
    Ascii_Remove();
    Chain_Shutdown();
    Render_Shutdown();
    Anm_Shutdown();
    Anm_ShutdownText();
    Th11Data_Unmount();
    GfxRecorder_Stop();
}

TEST(retail_reimu_stage_one_hud_and_dialogue_draw_loaded_resources)
{
    M_Retail(STAGE_1, CHARACTER_REIMU);
}

TEST(retail_marisa_stage_six_hud_and_dialogue_draw_loaded_resources)
{
    M_Retail(STAGE_6, CHARACTER_MARISA);
}

static void M_ObserveStart(void *const arg, void *const data)
{
    CHECK(!Gui_IsMsgRunning());
    CHECK_EQ_INT(g_Gui->msg.index, 0);
    CHECK_EQ_INT(g_Session->timeline.base, 0);
    CHECK(g_Gui->msg.lines[0] != 0 && g_Gui->msg.annotations[1] != 0);
}

TEST(unknown_dialogue_opcodes_advance_to_the_next_instruction)
{
    M_Begin();
    M_MsgBegin();
    const uint8_t bytes[] = { 1, 2, 3 };
    M_Instr(0, 200, bytes, sizeof(bytes));
    M_Op(0, GUI_MSG_OP_RELEASE_TIMELINE);
    M_Op(1, GUI_MSG_OP_END);
    M_LoadScript();
    CHECK(Result_Ignore(Gui_StartMsg(0)));
    Gui_Update();
    CHECK_EQ_INT(g_Gui->msg.pc, 2);
    CHECK_EQ_INT(Gui_GetMsgDelay(), 1);
    Gui_Update();
    CHECK(!Gui_IsMsgRunning());
    CHECK_EQ_INT(g_Session->timeline.base, 0);
    M_End();
}

TEST(boss_names_select_every_stage_and_progress_branch)
{
    M_Begin();
    for (int32_t stage = STAGE_1; stage <= STAGE_EXTRA; stage++) {
        Gui_HideBoss();
        Gui_Update();
        Session_SetStage(stage);
        Gui_SetProgress(23);
        Gui_ShowBossHealth(100, 100);
        Gui_ShowBoss();
        Gui_Update();
        if (m_EarlyNames[stage] < 0) {
            CHECK_EQ_INT(g_Gui->boss.name, 0);
        } else {
            CHECK_EQ_INT(
                M_Vm(g_Gui->boss.name)->script_index, m_EarlyNames[stage]);
        }
        Gui_HideBoss();
        Gui_Update();
        Gui_SetProgress(24);
        Gui_ShowBoss();
        Gui_Update();
        CHECK_EQ_INT(M_Vm(g_Gui->boss.name)->script_index, m_LateNames[stage]);
    }
    M_End();
}

TEST(valid_encoded_spell_best_time_uses_its_checksum_and_fraction)
{
    M_Begin();
    Gui_ShowSpellCardBonus(1);
    Gui_SetSpellTime(true, 125, 6807867);
    M_Draw();
    bool seconds = false;
    bool hundredths = false;
    for (int32_t i = 0; i < g_AsciiText->string_count; i++) {
        const ASCII_STRING *const string = &g_AsciiText->strings[i];
        if (string->pos.x == 222 && string->pos.y == 208) {
            CHECK(strcmp(string->text, " 12.") == 0);
            seconds = true;
        }
        if (string->pos.x == 266 && string->pos.y == 214) {
            CHECK(strcmp(string->text, "34s") == 0);
            CHECK(string->scale_x == 0.6f);
            hundredths = true;
        }
    }
    CHECK(seconds && hundredths);
    M_End();
}

TEST(registration_failure_leaves_no_live_gui_callback_or_stage_resources)
{
    M_Begin();
    CHECK(!Result_Ignore(Gui_Register(nullptr)));
    CHECK(!g_Gui->registered);
    CHECK(Anm_GetFile(GUI_LOGO_SLOT) == nullptr);
    CHECK_EQ_INT(Chain_RunCalc(), CHAIN_RUN_CONTINUE);
    Session_SetStage(99);
    CHECK(!Result_Ignore(Gui_Register(&m_PlayerPos)));
    CHECK(!g_Gui->registered);
    CHECK(Anm_GetFile(GUI_LOGO_SLOT) == nullptr);
    Session_SetStage(STAGE_1);
    CHECK(Result_Ignore(Gui_Register(&m_PlayerPos)));
    M_End();
}
