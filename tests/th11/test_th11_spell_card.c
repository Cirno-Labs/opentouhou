#include "tests/gfx_recorder.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/test_fonts.h"
#include "tests/th11/fakes/fake.h"
#include "tests/th11/th11_anm_builder.h"
#include "tests/th11/th11_data.h"
#include "tests/th11/th11_ecl_builder.h"
#include "th11/anm.h"
#include "th11/ascii.h"
#include "th11/buttons.h"
#include "th11/chain.h"
#include "th11/enemy/ecl/file.h"
#include "th11/game.h"
#include "th11/game_time.h"
#include "th11/gui.h"
#include "th11/playfield.h"
#include "th11/progress.h"
#include "th11/render.h"
#include "th11/replay.h"
#include "th11/session.h"
#include "th11/sound.h"
#include "th11/spell_card.h"
#include "th11/spell_time.h"
#include "th11/stage.h"

#include "core/base/color.h"
#include "core/base/cp932.h"
#include "core/base/memory.h"
#include "core/base/utils.h"
#include "core/image.h"

#include <math.h>
#include <string.h>

#define M_SCRIPT_COUNT 150
#define M_RECORD_OFFSET 0x3c
#define M_ECL_BYTES 4096

typedef struct {
    int32_t stage;
    int32_t card;
    int32_t base;
    int32_t background;
    int32_t caption;
    int32_t effect;
} M_STAGE_CASE;

typedef struct {
    GFX_TEXTURE *texture;
    uint8_t *pixels;
    size_t size;
} M_SNAPSHOT;

static const TH11_DATA_FILE m_Version = { "th11_0100a.ver", "0100a" };

static const uint8_t m_Msg[] = {
    1, 0, 0, 0, 12, 0, 0, 0, 0, 0, 0, 0, 255, 255, GUI_MSG_OP_END, 0,
};

static const TH11_ECL_INSTR m_EclEnd[] = {
    { .opcode = ECL_OP_DELETE },
};

static const TH11_ECL_SUB m_EclSubs[] = {
    { "main", m_EclEnd, 1 },
};

static const char *const m_AnmNames[] = { "enemy.anm", "backdrop.anm" };

static const M_STAGE_CASE m_StageCases[] = {
    { STAGE_1, 0, 0, 7, 8, 0xb },
    { STAGE_1, 2, 0, 7, 8, 0xa },
    { STAGE_2, 3, 0, 7, 8, 0xa },
    { STAGE_3, 4, 0, 8, 9, 0xb },
    { STAGE_4, 5, 0, 0xc, 0xd, 0xf },
    { STAGE_5, 0x79, 0, 0x10, 0x11, -1 },
    { STAGE_5, 0x7a, 0, 0x10, 0x11, 0x13 },
    { STAGE_6, 6, 23, 0x15, 0x16, 0x17 },
    { STAGE_6, 6, 24, 0x12, 0x11, 0x14 },
    { STAGE_EXTRA, 7, 23, 0xb, 0xc, 0xd },
    { STAGE_EXTRA, 7, 24, 7, 8, 0xa },
};

static ANM_BUILDER m_Builder;
static uint8_t m_Ecl[M_ECL_BYTES];
static uint8_t m_Recording[REPLAY_STAGE_RECORD_SIZE];
static uint8_t m_Replayed[REPLAY_STAGE_RECORD_SIZE];
static VEC3 *const m_PlayerPos = &fake_PlayerState.movement.pos;
static VEC3 m_BossPos;
static char *m_Directory;
static int32_t m_ScheduleCount;
static int32_t m_Schedule[4];
static CHAIN_ELEM m_Before;
static CHAIN_ELEM m_After;
static int32_t m_DrawObservedFrames;

static void M_WriteI16(
    uint8_t *const bytes, const size_t at, const int16_t value)
{
    bytes[at] = (uint8_t)value;
    bytes[at + 1] = (uint8_t)((uint16_t)value >> 8);
}

static void M_WriteI32(
    uint8_t *const bytes, const size_t at, const int32_t value)
{
    for (size_t i = 0; i < 4; i++) {
        bytes[at + i] = (uint8_t)((uint32_t)value >> (i * 8));
    }
}

static int32_t M_ReadCode(const uint8_t *const bytes, const int32_t index)
{
    uint32_t value = 0;
    for (size_t i = 0; i < 4; i++) {
        value |= (uint32_t)bytes[M_RECORD_OFFSET + (size_t)index * 4 + i]
            << (i * 8);
    }
    return (int32_t)value;
}

static uint32_t M_FloatBits(const float value)
{
    uint32_t bits;
    memcpy(&bits, &value, sizeof(bits));
    return bits;
}

static void M_BuildAnm(const bool text, const bool ring)
{
    AnmBuilder_Init(&m_Builder);
    ANM_BUILDER_ANM *const anm = AnmBuilder_Add(&m_Builder, 512, 64, "@");
    for (int32_t i = 0; i < ANM_BUILDER_MAX_SPRITES; i++) {
        AnmBuilder_AddSprite(
            anm, i, 0, 0, text && i == 0 ? 256.0f : 8.0f,
            text && i == 0 ? 32.0f : 8.0f);
    }
    for (int32_t i = 0; i < M_SCRIPT_COUNT; i++) {
        const int32_t script = AnmBuilder_BeginScript(anm, i);
        const uint32_t sprite = 0;
        AnmBuilder_Instr(anm, script, 3, 0, 0, &sprite, 1);
        if (!ring) {
            // Flat sprites use screen coordinates inside the playfield
            // viewport.
            const uint32_t pos[] = { M_FloatBits(224), M_FloatBits(100), 0 };
            AnmBuilder_Instr(anm, script, 48, 0, 0, pos, 3);
        }
        if (ring && i == 0x8b) {
            const uint32_t first = 0x89;
            const uint32_t second = 0x8a;
            AnmBuilder_Instr(anm, script, 88, 0, 0, &first, 1);
            AnmBuilder_Instr(anm, script, 88, 0, 0, &second, 1);
        }
        AnmBuilder_Instr(anm, script, 1, 30000, 0, nullptr, 0);
        AnmBuilder_End(anm, script);
    }
}

static void M_WriteStage(const char *const name)
{
    uint8_t bytes[0x410] = {};
    M_WriteI16(bytes, 0, 1);
    M_WriteI16(bytes, 2, 1);
    M_WriteI32(bytes, 4, 0x300);
    M_WriteI32(bytes, 8, 0x400);
    memcpy(bytes + 0x10, "stage.anm", 10);
    M_WriteI32(bytes, 0x90, 0x200);
    M_WriteI16(bytes, 0x202, 3);
    const float extent = 100.0f;
    memcpy(bytes + 0x210, &extent, sizeof(extent));
    memcpy(bytes + 0x214, &extent, sizeof(extent));
    memcpy(bytes + 0x218, &extent, sizeof(extent));
    M_WriteI16(bytes, 0x21e, 0x1c);
    M_WriteI16(bytes, 0x238, -1);
    M_WriteI16(bytes, 0x310, -1);
    M_WriteI16(bytes, 0x404, STAGE_OP_STOP);
    M_WriteI16(bytes, 0x406, 8);
    Th11Data_WriteFile(m_Directory, name, bytes, 0x408);
}

static void M_PrepareFiles(void)
{
    m_Directory = TestDir_Prepare("spell-card");
    Th11Data_WriteArchive(m_Directory, &m_Version, 1);
    M_BuildAnm(false, false);
    AnmBuilder_WriteFile(&m_Builder, m_Directory, "ascii.anm");
    AnmBuilder_WriteFile(&m_Builder, m_Directory, "front.anm");
    AnmBuilder_WriteFile(&m_Builder, m_Directory, "enemy.anm");
    AnmBuilder_WriteFile(&m_Builder, m_Directory, "backdrop.anm");
    AnmBuilder_WriteFile(&m_Builder, m_Directory, "stage.anm");
    for (int32_t stage = STAGE_1; stage <= STAGE_EXTRA; stage++) {
        const SESSION_STAGE_ROUTE *const route = Session_GetStageRoute(stage);
        AnmBuilder_WriteFile(&m_Builder, m_Directory, route->logo_anm_path);
        M_WriteStage(route->background_path);
        const size_t size = Th11Ecl_BuildListing(
            m_Ecl, sizeof(m_Ecl), m_AnmNames, 2, nullptr, 0, m_EclSubs, 1);
        Th11Data_WriteFile(m_Directory, route->ecl_path, m_Ecl, size);
        for (int32_t character = 0; character < CHARACTER_COUNT; character++) {
            for (int32_t partner = 0; partner < PARTNER_COUNT; partner++) {
                Th11Data_WriteFile(
                    m_Directory, route->msg_paths[character][partner], m_Msg,
                    sizeof(m_Msg));
            }
        }
    }
    M_BuildAnm(true, false);
    AnmBuilder_WriteFile(&m_Builder, m_Directory, "text.anm");
    M_BuildAnm(false, true);
    AnmBuilder_WriteFile(&m_Builder, m_Directory, "bullet.anm");
}

static void M_Init(void)
{
    Chain_Init();
    Anm_Init(&g_HeapAllocator);
    Render_Reset();
    Render_Select(RENDER_STAGE_PLAY_AREA);
    GameTime_Resume();
    Session_Reset();
    CHECK(Result_Log(Session_SetPowerLimits(80, 20), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Session_StartGame(0, 0), LOG_LEVEL_ERROR));
    Progress_Reset();
    Sound_Reset();
    Buttons_ClearPlay();
    memset(&fake_BombState, 0, sizeof(fake_BombState));
    memset(&fake_PlayerState, 0, sizeof(fake_PlayerState));
    memset(&fake_Replay, 0, sizeof(fake_Replay));
    memset(&m_BossPos, 0, sizeof(m_BossPos));
    m_BossPos.y = 100;
    m_PlayerPos->y = 400;
    memset(m_Recording, 0xcd, sizeof(m_Recording));
    fake_Replay.recording_stage = m_Recording;
    memset(m_Replayed, 0x6a, sizeof(m_Replayed));
    m_ScheduleCount = 0;
    m_DrawObservedFrames = -1;
}

static void M_Begin(void)
{
    M_PrepareFiles();
    GfxRecorder_Start();
    CHECK(Result_Log(Th11Data_Mount(m_Directory), LOG_LEVEL_ERROR));
    TestFonts_UseBuiltin();
    CHECK(Result_Log(Anm_InitText("IPAGothic"), LOG_LEVEL_ERROR));
    M_Init();
    CHECK(Result_Log(Anm_Load(0, "text.anm"), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Ascii_Register(), LOG_LEVEL_ERROR));
    Ascii_HideFrameRate(true);
    CHECK(Result_Log(
        Anm_Load(ECL_ANM_SLOT_BULLET, "bullet.anm"), LOG_LEVEL_ERROR));
    CHECK(Result_Log(EnemyEcl_Load(STAGE_1), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Stage_Load(STAGE_1), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Gui_Register(m_PlayerPos), LOG_LEVEL_ERROR));
    Gui_StartStage(true, false, 1);
    Gui_SetEnabled(false);
    CHECK(Result_Log(SpellCard_Register(m_PlayerPos), LOG_LEVEL_ERROR));
    SpellCard_SetEnabled(true);
    Sound_Reset();
}

static void M_End(void)
{
    SpellCard_Remove();
    Gui_Remove(false);
    Stage_Remove();
    EnemyEcl_Free();
    Ascii_Remove();
    Chain_Shutdown();
    Render_Shutdown();
    Anm_Shutdown();
    Anm_ShutdownText();
    Th11Data_Unmount();
    GfxRecorder_Stop();
    Mem_Free(m_Directory);
    m_Directory = nullptr;
}

static void M_Run(const int32_t frames)
{
    for (int32_t i = 0; i < frames; i++) {
        CHECK_EQ_INT(Chain_RunCalc(), CHAIN_RUN_CONTINUE);
    }
}

static void M_Draw(void)
{
    Gfx_BeginTick((GFX_COLOR) {});
    Chain_RunDraw();
    Gfx_EndTick();
}

static void M_Start(const int32_t frames)
{
    SpellCard_Start(0, 0, "Test card", frames, &m_BossPos);
}

static ANM_VM *M_GetRingChild(const int32_t script)
{
    for (ANM_VM *vm = Anm_Find(g_SpellCard->ring); vm != nullptr;
         vm = vm->next_child) {
        if (vm->script_index == script) {
            return vm;
        }
    }
    TEST_FAIL("ring child %d is missing", script);
    return nullptr;
}

static void M_SetPlayback(void)
{
    SpellCard_Remove();
    Session_SetReplay(true);
    fake_Replay.recording_stage = nullptr;
    fake_Replay.replayed_stage = m_Replayed;
    CHECK(Result_Log(SpellCard_Register(m_PlayerPos), LOG_LEVEL_ERROR));
    SpellCard_SetEnabled(true);
}

static int32_t M_GetHistoryAttempts(const int32_t shot)
{
    return g_Progress->records[shot].spell_cards[0].attempts;
}

static CHAIN_STATUS M_ObserveCalc(void *const arg)
{
    m_Schedule[m_ScheduleCount++] = g_SpellCard->timer.current;
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_ObserveDraw(void *const arg)
{
    Gfx_Flush();
    m_Schedule[m_ScheduleCount++] = GfxRecorder_QuadCount();
    return CHAIN_CONTINUE;
}

// Checks active and capture, and that every other state is clear.
static void M_CheckState(const bool active, const bool capture)
{
    CHECK_EQ_INT(g_SpellCard->active, active);
    CHECK_EQ_INT(g_SpellCard->capture, capture);
    CHECK(!g_SpellCard->dimmed);
    CHECK(!g_SpellCard->bonus_frozen);
    CHECK(!g_SpellCard->ring_stopped);
    CHECK(!g_SpellCard->bomb_pending);
    CHECK(!g_SpellCard->clock_set);
}

TEST(registration_starts_with_a_clear_state_and_disabled_callbacks)
{
    M_Begin();
    CHECK(g_SpellCard->registered);
    M_CheckState(false, false);
    CHECK_EQ_INT(g_SpellCard->timer.current, 0);
    CHECK_EQ_INT(g_SpellCard->timer.previous, -1);
    CHECK(g_Gui->spell.present);
    SpellCard_Remove();
    CHECK(Result_Log(SpellCard_Register(m_PlayerPos), LOG_LEVEL_ERROR));
    M_Start(900);
    M_Run(1);
    M_Draw();
    CHECK_EQ_INT(g_SpellCard->active_frames, 1);
    CHECK_EQ_INT(g_SpellCard->timer.current, 0);
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 0);
    M_End();
}

TEST(start_binds_real_children_and_records_the_attempt_before_capture)
{
    M_Begin();
    M_Start(900);
    M_CheckState(true, true);
    CHECK_EQ_INT(g_SpellCard->active_frames, 1);
    CHECK_EQ_INT(g_SpellCard->timer.previous, -1);
    CHECK_EQ_STR(g_SpellCard->name, "Test card");
    CHECK_EQ_INT(g_SpellCard->bonus, 2000000);
    CHECK_EQ_INT(g_SpellCard->start_bonus, 2000000);
    CHECK_EQ_INT(M_GetHistoryAttempts(0), 1);
    CHECK_EQ_INT(M_GetHistoryAttempts(SCORE_ALL_SHOTS), 1);
    CHECK_EQ_INT(M_GetRingChild(0x89)->int_vars[2], 900);
    CHECK_EQ_INT(M_GetRingChild(0x8a)->int_vars[2], 900);
    CHECK_EQ_INT(g_SpellCard->background.font_width, 0);
    CHECK_EQ_INT(g_SpellCard->caption.font_height, 0);
    CHECK_EQ_INT(g_SoundEvents->queue[0], SOUND_EFFECT_CARD);
    M_End();
}

TEST(active_frames_count_updates_while_the_timer_follows_game_speed)
{
    M_Begin();
    M_Start(900);
    GameTime_SlowDown(0);
    M_Run(4);
    CHECK_EQ_INT(g_SpellCard->active_frames, 5);
    CHECK_EQ_INT(g_SpellCard->timer.current, 0);
    GameTime_SlowDown(0.5f);
    M_Run(2);
    CHECK_EQ_INT(g_SpellCard->timer.current, 1);
    CHECK_EQ_INT(g_SpellCard->active_frames, 7);
    M_End();
}

TEST(stage_objects_hide_after_the_first_second_and_return_at_the_end)
{
    M_Begin();
    M_Start(900);
    CHECK(!g_Stage->objects_hidden);
    M_Run(60);
    CHECK(!g_Stage->objects_hidden);
    M_Run(1);
    CHECK(g_Stage->objects_hidden);
    SpellCard_End();
    CHECK(!g_Stage->objects_hidden);
    M_End();
}

TEST(the_bonus_falls_from_the_fifth_second_and_rounds_to_tens)
{
    M_Begin();
    M_Start(900);
    M_Run(300);
    CHECK_EQ_INT(g_SpellCard->bonus, 2000000);
    M_Run(1);
    CHECK_EQ_INT(g_SpellCard->bonus, 1997000);
    M_Run(1);
    CHECK_EQ_INT(g_SpellCard->bonus, 1994000);
    M_End();
}

TEST(frozen_bonus_survives_decay_and_timeout_but_a_new_card_clears_the_flag)
{
    M_Begin();
    M_Start(900);
    SpellCard_FreezeBonus(true);
    M_Run(302);
    SpellCard_TimeOut();
    CHECK_EQ_INT(g_SpellCard->bonus, 2000000);
    CHECK(g_SpellCard->capture);
    SpellCard_End();
    M_Start(900);
    CHECK(!g_SpellCard->bonus_frozen);
    M_End();
}

TEST(the_banner_dims_below_y_96_and_undims_past_y_128_from_frame_120)
{
    M_Begin();
    M_Start(900);
    const ANM_ID child = Anm_SpawnChild(
        Anm_Find(g_SpellCard->banners[0]), ANM_SPAWN_PRIMARY_BACK, 3);
    m_PlayerPos->y = 95;
    M_Run(119);
    CHECK(!g_SpellCard->dimmed);
    M_Run(1);
    CHECK(g_SpellCard->dimmed);
    for (int32_t i = 0; i < SPELL_CARD_BANNER_COUNT; i++) {
        CHECK_EQ_INT(Anm_Find(g_SpellCard->banners[i])->pending_interrupt, 3);
    }
    CHECK_EQ_INT(Anm_Find(child)->pending_interrupt, 3);
    m_PlayerPos->y = 128;
    M_Run(1);
    CHECK(g_SpellCard->dimmed);
    m_PlayerPos->y = 129;
    M_Run(1);
    CHECK(!g_SpellCard->dimmed);
    CHECK_EQ_INT(Anm_Find(child)->pending_interrupt, 2);
    m_PlayerPos->y = 96;
    M_Run(1);
    CHECK(!g_SpellCard->dimmed);
    M_End();
}

TEST(a_new_card_retains_dimmed_state_and_the_last_completed_time)
{
    M_Begin();
    M_Start(900);
    CHECK(Result_Log(SpellCard_SettleTime(0), LOG_LEVEL_ERROR));
    m_PlayerPos->y = 0;
    M_Run(120);
    SpellCard_End();
    CHECK(Result_Log(SpellCard_SettleTime(1), LOG_LEVEL_ERROR));
    const int32_t code = g_SpellCard->record_code;
    M_Start(900);
    CHECK(g_SpellCard->dimmed);
    CHECK_EQ_INT(g_SpellCard->completed_frames, 121);
    CHECK_EQ_INT(g_SpellCard->record_code, code);
    CHECK(!g_SpellCard->clock_set);
    M_End();
}

TEST(the_ring_moves_a_twentieth_of_the_way_to_the_boss)
{
    M_Begin();
    M_Start(900);
    m_BossPos.x = 100;
    m_BossPos.y = 200;
    m_BossPos.z = 20;
    M_Run(1);
    CHECK_EQ_INT(M_FloatBits(g_SpellCard->ring_pos.x), M_FloatBits(5));
    CHECK_EQ_INT(M_FloatBits(g_SpellCard->ring_pos.y), M_FloatBits(105));
    CHECK_EQ_INT(M_FloatBits(g_SpellCard->ring_pos.z), M_FloatBits(1));
    for (ANM_VM *vm = Anm_Find(g_SpellCard->ring); vm != nullptr;
         vm = vm->next_child) {
        CHECK_EQ_INT(vm->pos_offset.x, 229);
        CHECK_EQ_INT(vm->pos_offset.y, 121);
        CHECK_EQ_INT(vm->pos_offset.z, 1);
    }
    M_End();
}

TEST(capture_loss_waits_until_sixty_and_ignores_an_inactive_owner)
{
    M_Begin();
    SpellCard_LoseCapture();
    M_CheckState(false, false);
    M_Start(900);
    M_Run(59);
    SpellCard_LoseCapture();
    CHECK(g_SpellCard->capture);
    M_Run(1);
    SpellCard_LoseCapture();
    CHECK(!g_SpellCard->capture);
    CHECK_EQ_INT(g_SpellCard->bonus, 0);
    M_End();
}

TEST(early_bombs_only_mark_pending_and_stopping_them_clears_it)
{
    M_Begin();
    fake_BombState.running = true;
    M_Start(900);
    CHECK(g_SpellCard->bomb_pending);
    M_Run(61);
    CHECK(g_SpellCard->capture);
    CHECK_EQ_INT(g_SpellCard->bonus, 2000000);
    fake_BombState.running = false;
    M_Run(1);
    CHECK(!g_SpellCard->bomb_pending);
    M_End();
}

TEST(nitori_does_not_mark_an_early_bomb_pending)
{
    M_Begin();
    Session_SetCharacter(CHARACTER_MARISA);
    Session_SetPartner(2);
    fake_BombState.running = true;
    M_Start(900);
    SpellCard_LoseCapture();
    CHECK(!g_SpellCard->bomb_pending);
    M_Run(60);
    SpellCard_LoseCapture();
    CHECK(!g_SpellCard->capture);
    M_End();
}

TEST(timeout_loses_capture_when_the_bonus_is_not_frozen)
{
    M_Begin();
    M_Start(900);
    M_Run(60);
    SpellCard_TimeOut();
    CHECK_EQ_INT(g_SpellCard->bonus, 0);
    CHECK(!g_SpellCard->capture);
    M_End();
}

TEST(end_keeps_follower_ids_signals_children_and_counts_capture_once)
{
    M_Begin();
    M_Start(900);
    ANM_ID ids[SPELL_CARD_BANNER_COUNT];
    memcpy(ids, g_SpellCard->banners, sizeof(ids));
    const ANM_ID child =
        Anm_SpawnChild(Anm_Find(ids[0]), ANM_SPAWN_PRIMARY_BACK, 3);
    const ANM_ID ring = g_SpellCard->ring;
    SpellCard_End();
    CHECK_EQ_INT(g_SpellCard->ring, 0);
    CHECK(Anm_Find(ring)->removing);
    for (int32_t i = 0; i < SPELL_CARD_BANNER_COUNT; i++) {
        CHECK_EQ_INT(g_SpellCard->banners[i], ids[i]);
        CHECK_EQ_INT(Anm_Find(ids[i])->pending_interrupt, 1);
    }
    CHECK_EQ_INT(Anm_Find(child)->pending_interrupt, 1);
    CHECK_EQ_INT(g_Session->score.value, 200000);
    CHECK_EQ_INT(g_Progress->records[0].spell_cards[0].captures, 1);
    CHECK_EQ_INT(
        g_Progress->records[SCORE_ALL_SHOTS].spell_cards[0].captures, 1);
    CHECK_EQ_INT(g_SoundEvents->queue[1], SOUND_EFFECT_CARD_GET_LOUD);
    SpellCard_End();
    CHECK_EQ_INT(g_Session->score.value, 200000);
    M_End();
}

TEST(failed_end_has_no_score_capture_or_capture_sound)
{
    M_Begin();
    M_Start(900);
    M_Run(60);
    SpellCard_LoseCapture();
    Sound_Reset();
    SpellCard_End();
    CHECK_EQ_INT(g_Session->score.value, 0);
    CHECK_EQ_INT(g_Progress->records[0].spell_cards[0].captures, 0);
    CHECK_EQ_INT(g_SoundEvents->queue[0], -1);
    CHECK(g_Gui->spell_time_shown);
    M_End();
}

TEST(playback_still_awards_score_but_does_not_change_history)
{
    M_Begin();
    M_SetPlayback();
    M_Start(900);
    SpellCard_End();
    CHECK_EQ_INT(M_GetHistoryAttempts(0), 0);
    CHECK_EQ_INT(g_Progress->records[0].spell_cards[0].captures, 0);
    CHECK_EQ_INT(g_Session->score.value, 200000);
    M_End();
}

TEST(history_counts_saturate_through_the_real_progress_owner)
{
    M_Begin();
    for (int32_t i = 0; i < 100000; i++) {
        Progress_CountSpellAttempt(0, 0, 0, "Test card");
        Progress_CountSpellCapture(0, 0, 0);
    }
    M_Start(900);
    SpellCard_End();
    CHECK_EQ_INT(M_GetHistoryAttempts(0), 99999);
    CHECK_EQ_INT(g_Progress->records[0].spell_cards[0].captures, 99999);
    M_End();
}

TEST(stop_ring_marks_it_and_the_next_start_clears_the_mark)
{
    M_Begin();
    M_Start(900);
    const ANM_ID ring = g_SpellCard->ring;
    SpellCard_StopRing();
    CHECK(g_SpellCard->ring_stopped);
    CHECK_EQ_INT(g_SpellCard->ring, 0);
    CHECK(Anm_Find(ring)->removing);
    SpellCard_End();
    M_Start(900);
    CHECK(!g_SpellCard->ring_stopped);
    CHECK(g_SpellCard->ring != 0);
    M_End();
}

TEST(every_stage_selects_the_correct_backdrop_and_threshold_branch)
{
    M_Begin();
    for (size_t i = 0; i < sizeof(m_StageCases) / sizeof(*m_StageCases); i++) {
        const M_STAGE_CASE *const part = &m_StageCases[i];
        Session_SetStage(part->stage);
        Session_SetHintBase(part->base);
        CHECK(Result_Log(EnemyEcl_Load(part->stage), LOG_LEVEL_ERROR));
        SpellCard_Start(part->card, part->card, "Stage card", 900, &m_BossPos);
        CHECK_EQ_INT(g_SpellCard->background.script_index, part->background);
        CHECK_EQ_INT(g_SpellCard->caption.script_index, part->caption);
        CHECK_EQ_INT(
            g_SpellCard->background.script_file, EnemyEcl_GetAnmSlot(2));
        int32_t effects = 0;
        Anm_UpdatePrimary();
        for (ANM_VM *vm = Anm_GetLayer(22); vm != nullptr;
             vm = vm->next_in_layer) {
            if (vm->script_file == EnemyEcl_GetAnmSlot(2)) {
                CHECK_EQ_INT(vm->script_index, part->effect);
                effects++;
            }
        }
        CHECK_EQ_INT(effects, part->effect >= 0 ? 1 : 0);
        SpellCard_End();
    }
    M_End();
}

TEST(draw_queues_bonus_and_uncapped_history_then_restores_ascii_style)
{
    M_Begin();
    for (int32_t i = 0; i < 100; i++) {
        Progress_CountSpellAttempt(0, 0, 0, "Test card");
        Progress_CountSpellCapture(0, 0, 0);
    }
    M_Start(900);
    Anm_Find(g_SpellCard->banners[2])->color =
        COLOR_ARGB(0x7f, 0xab, 0xcd, 0xef);
    Ascii_SetColor(COLOR_ARGB(0xff, 0x12, 0x34, 0x56));
    M_Draw();
    CHECK_EQ_INT(g_AsciiText->string_count, 2);
    CHECK_EQ_STR(g_AsciiText->strings[0].text, "02000000");
    CHECK_EQ_STR(g_AsciiText->strings[1].text, "100/101");
    CHECK_EQ_INT(g_AsciiText->strings[0].color, 0x7f123456);
    CHECK_EQ_INT(g_AsciiText->strings[0].font, ASCII_FONT_NUMBER);
    CHECK(g_AsciiText->strings[0].overlay);
    CHECK(!g_AsciiText->strings[0].shadow);
    CHECK_EQ_INT(g_AsciiText->color, 0xff123456);
    CHECK_EQ_INT(g_AsciiText->font, ASCII_FONT_NORMAL);
    CHECK(!g_AsciiText->overlay);
    M_End();
}

TEST(failed_draw_uses_the_dollar_glyph_and_a_missing_banner_clears_its_id)
{
    M_Begin();
    M_Start(900);
    M_Run(60);
    SpellCard_LoseCapture();
    M_Draw();
    CHECK_EQ_STR(g_AsciiText->strings[0].text, "$");
    ANM_ID banner = g_SpellCard->banners[2];
    Anm_Remove(&banner);
    Anm_UpdatePrimary();
    M_Run(1);
    M_Draw();
    CHECK_EQ_INT(g_SpellCard->banners[2], 0);
    M_End();
}

TEST(callbacks_run_at_their_chain_priorities)
{
    M_Begin();
    M_Start(900);
    Chain_InitElem(&m_Before, M_ObserveCalc, nullptr);
    Chain_InitElem(&m_After, M_ObserveCalc, nullptr);
    CHECK(Result_Log(Chain_AddCalc(&m_Before, 21), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Chain_AddCalc(&m_After, 23), LOG_LEVEL_ERROR));
    M_Run(1);
    CHECK_EQ_INT(m_Schedule[0], 0);
    CHECK_EQ_INT(m_Schedule[1], 1);
    Chain_Remove(&m_Before);
    Chain_Remove(&m_After);
    m_ScheduleCount = 0;
    Chain_InitElem(&m_Before, M_ObserveDraw, nullptr);
    Chain_InitElem(&m_After, M_ObserveDraw, nullptr);
    CHECK(Result_Log(Chain_AddDraw(&m_Before, 8), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Chain_AddDraw(&m_After, 10), LOG_LEVEL_ERROR));
    M_Draw();
    CHECK_EQ_INT(m_Schedule[0], 0);
    CHECK_EQ_INT(m_Schedule[1], 2);
    Chain_Remove(&m_Before);
    Chain_Remove(&m_After);
    M_End();
}

TEST(paused_updates_keep_the_spell_and_unscaled_clock_settlement_independent)
{
    M_Begin();
    M_Start(900);
    CHECK(Result_Log(SpellCard_SettleTime(1), LOG_LEVEL_ERROR));
    Chain_SetPaused(true);
    M_Run(3);
    CHECK_EQ_INT(g_SpellCard->active_frames, 1);
    M_Draw();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 2);
    SpellCard_End();
    CHECK(Result_Log(SpellCard_SettleTime(2), LOG_LEVEL_ERROR));
    CHECK_EQ_INT(g_SpellCard->completed_frames, 1);
    CHECK(SpellTime_IsValid(g_SpellCard->record_code));
    Chain_SetPaused(false);
    M_End();
}

TEST(
    removal_never_awards_capture_and_global_cleanup_retains_the_interrupted_ring)
{
    M_Begin();
    M_Start(900);
    const ANM_ID ring = g_SpellCard->ring;
    const ANM_ID banner = g_SpellCard->banners[0];
    SpellCard_Remove();
    CHECK(!g_SpellCard->registered);
    CHECK(!g_Gui->spell.present);
    CHECK_EQ_INT(g_Session->score.value, 0);
    CHECK(Anm_Find(banner)->removing);
    CHECK(!Anm_Find(ring)->removing);
    SpellCard_Remove();
    M_End();
}

TEST(chain_shutdown_removes_registration_without_freeing_the_stage_records)
{
    M_Begin();
    M_Start(900);
    Chain_Shutdown();
    CHECK(!g_SpellCard->registered);
    CHECK_EQ_INT(m_Recording[0], 0xcd);
    CHECK(Anm_GetFile(ECL_ANM_SLOT_BULLET) != nullptr);
    M_End();
}

TEST(settlement_fails_without_the_stage_record_of_its_mode)
{
    M_Begin();
    fake_Replay.recording_stage = nullptr;
    fake_Replay.replayed_stage = m_Replayed;
    M_Start(900);
    CHECK(Result_Log(SpellCard_SettleTime(5), LOG_LEVEL_ERROR));
    M_Run(4);
    SpellCard_End();
    CHECK(!Result_Ignore(SpellCard_SettleTime(5.037)));
    M_SetPlayback();
    fake_Replay.recording_stage = m_Recording;
    fake_Replay.replayed_stage = nullptr;
    M_Start(900);
    CHECK(Result_Log(SpellCard_SettleTime(5), LOG_LEVEL_ERROR));
    M_Run(4);
    SpellCard_End();
    CHECK(!Result_Ignore(SpellCard_SettleTime(5.037)));
    M_End();
}

TEST(settlement_is_idle_until_a_started_clock_ends_then_writes_once)
{
    M_Begin();
    CHECK(Result_Log(SpellCard_SettleTime(5), LOG_LEVEL_ERROR));
    CHECK_EQ_INT(g_SpellCard->record_index, 0);
    CHECK_EQ_INT(m_Recording[M_RECORD_OFFSET], 0xcd);
    M_Start(900);
    CHECK(Result_Log(SpellCard_SettleTime(5), LOG_LEVEL_ERROR));
    CHECK(Result_Log(SpellCard_SettleTime(6), LOG_LEVEL_ERROR));
    CHECK(g_SpellCard->clock_started == 5);
    CHECK_EQ_INT(g_SpellCard->record_index, 0);
    CHECK_EQ_INT(m_Recording[M_RECORD_OFFSET], 0xcd);
    M_Run(4);
    SpellCard_End();
    CHECK_EQ_INT(g_Gui->spell.frames, 0);
    CHECK(Result_Log(SpellCard_SettleTime(5.037), LOG_LEVEL_ERROR));
    CHECK_EQ_INT(g_SpellCard->record_code, SpellTime_Encode(0, 3));
    CHECK_EQ_INT(M_ReadCode(m_Recording, 0), SpellTime_Encode(0, 3));
    CHECK_EQ_INT(g_SpellCard->completed_frames, 5);
    CHECK_EQ_INT(g_Gui->spell.frames, 5);
    CHECK_EQ_INT(g_Gui->spell.encoded_best, g_SpellCard->record_code);
    CHECK(!g_SpellCard->clock_set);
    CHECK_EQ_INT(g_SpellCard->record_index, 1);
    CHECK(Result_Log(SpellCard_SettleTime(100), LOG_LEVEL_ERROR));
    CHECK_EQ_INT(g_SpellCard->record_index, 1);
    CHECK_EQ_INT(m_Recording[M_RECORD_OFFSET + 4], 0xcd);
    CHECK_EQ_INT(m_Recording[M_RECORD_OFFSET - 1], 0xcd);
    M_End();
}

TEST(ending_before_the_first_sample_does_not_create_a_completion_record)
{
    M_Begin();
    M_Start(900);
    SpellCard_End();
    CHECK(Result_Log(SpellCard_SettleTime(100), LOG_LEVEL_ERROR));
    CHECK_EQ_INT(g_SpellCard->completed_frames, 0);
    CHECK_EQ_INT(g_SpellCard->record_index, 0);
    CHECK_EQ_INT(m_Recording[M_RECORD_OFFSET], 0xcd);
    M_End();
}

TEST(settlement_rounds_exact_half_steps_and_their_immediate_neighbors)
{
    M_Begin();
    const double half = 0.00835;
    const double ends[] = { nextafter(half, 0), half, nextafter(half, 1) };
    const int32_t hundredths[] = { 0, 1, 1 };
    for (size_t i = 0; i < 3; i++) {
        M_Start(900);
        CHECK(Result_Log(SpellCard_SettleTime(0), LOG_LEVEL_ERROR));
        SpellCard_End();
        CHECK(Result_Log(SpellCard_SettleTime(ends[i]), LOG_LEVEL_ERROR));
        CHECK_EQ_INT(
            g_SpellCard->record_code, SpellTime_Encode(0, hundredths[i]));
        CHECK_EQ_INT(
            M_ReadCode(m_Recording, (int32_t)i), g_SpellCard->record_code);
    }
    M_End();
}

TEST(settlement_caps_whole_seconds_without_repairing_invalid_codes)
{
    M_Begin();
    M_Start(900);
    CHECK(Result_Log(SpellCard_SettleTime(0), LOG_LEVEL_ERROR));
    SpellCard_End();
    CHECK(Result_Log(SpellCard_SettleTime(1002.001), LOG_LEVEL_ERROR));
    CHECK_EQ_INT(g_SpellCard->record_code, SpellTime_Encode(999, 0));
    CHECK(!SpellTime_IsValid(g_SpellCard->record_code));
    M_Start(900);
    CHECK(Result_Log(SpellCard_SettleTime(0), LOG_LEVEL_ERROR));
    SpellCard_End();
    CHECK(Result_Log(SpellCard_SettleTime(100.018), LOG_LEVEL_ERROR));
    CHECK_EQ_INT(g_SpellCard->record_code, SpellTime_Encode(100, 1));
    CHECK(!SpellTime_IsValid(g_SpellCard->record_code));
    M_End();
}

TEST(settlement_preserves_negative_elapsed_seconds_and_signed_hundredths)
{
    M_Begin();
    M_Start(900);
    CHECK(Result_Log(SpellCard_SettleTime(1), LOG_LEVEL_ERROR));
    SpellCard_End();
    CHECK(Result_Log(SpellCard_SettleTime(0.963), LOG_LEVEL_ERROR));
    CHECK_EQ_INT(g_SpellCard->record_code, SpellTime_Encode(-1, 96));
    M_End();
}

TEST(nonfinite_clock_samples_fail_without_consuming_the_pending_completion)
{
    M_Begin();
    M_Start(900);
    CHECK(!Result_Ignore(SpellCard_SettleTime(NAN)));
    CHECK(!g_SpellCard->clock_set);
    CHECK(Result_Log(SpellCard_SettleTime(0), LOG_LEVEL_ERROR));
    SpellCard_End();
    CHECK(!Result_Ignore(SpellCard_SettleTime(INFINITY)));
    CHECK_EQ_INT(g_SpellCard->record_index, 0);
    CHECK(g_SpellCard->clock_set);
    CHECK(Result_Log(SpellCard_SettleTime(0.037), LOG_LEVEL_ERROR));
    CHECK_EQ_INT(g_SpellCard->record_index, 1);
    M_End();
}

TEST(a_stage_record_holds_every_time_slot_and_a_further_time_fails)
{
    M_Begin();
    for (int32_t i = 0; i < SPELL_CARD_TIME_COUNT; i++) {
        M_Start(900);
        CHECK(Result_Log(SpellCard_SettleTime(0), LOG_LEVEL_ERROR));
        SpellCard_End();
        CHECK(Result_Log(SpellCard_SettleTime(0.037), LOG_LEVEL_ERROR));
        CHECK_EQ_INT(g_SpellCard->record_index, i + 1);
        CHECK_EQ_INT(M_ReadCode(m_Recording, i), SpellTime_Encode(0, 3));
    }
    uint8_t before[sizeof(m_Recording)];
    memcpy(before, m_Recording, sizeof(before));
    M_Start(900);
    CHECK(Result_Log(SpellCard_SettleTime(0), LOG_LEVEL_ERROR));
    SpellCard_End();
    CHECK(!Result_Ignore(SpellCard_SettleTime(1)));
    CHECK_EQ_INT(g_SpellCard->record_index, SPELL_CARD_TIME_COUNT);
    CHECK(memcmp(m_Recording, before, sizeof(before)) == 0);
    for (size_t i = 0; i < M_RECORD_OFFSET; i++) {
        CHECK_EQ_INT(m_Recording[i], 0xcd);
    }
    M_End();
}

TEST(playback_replaces_elapsed_codes_and_never_writes_either_stage_buffer)
{
    M_Begin();
    M_WriteI32(m_Replayed, M_RECORD_OFFSET, SpellTime_Encode(12, 34));
    M_WriteI32(m_Replayed, M_RECORD_OFFSET + 4, 0);
    M_WriteI32(m_Replayed, M_RECORD_OFFSET + 8, SpellTime_Encode(99, 99));
    uint8_t before[sizeof(m_Replayed)];
    memcpy(before, m_Replayed, sizeof(before));
    M_SetPlayback();
    const int32_t expected[] = {
        SpellTime_Encode(12, 34),
        SPELL_TIME_INVALID_CODE,
        SpellTime_Encode(99, 99),
    };
    for (int32_t i = 0; i < 3; i++) {
        M_Start(900);
        CHECK(Result_Log(SpellCard_SettleTime(0), LOG_LEVEL_ERROR));
        SpellCard_End();
        CHECK(Result_Log(SpellCard_SettleTime(0.037), LOG_LEVEL_ERROR));
        CHECK_EQ_INT(g_SpellCard->record_code, expected[i]);
        CHECK_EQ_INT(g_Gui->spell.encoded_best, expected[i]);
        CHECK_EQ_INT(g_SpellCard->record_index, i + 1);
    }
    CHECK(memcmp(m_Replayed, before, sizeof(before)) == 0);
    for (size_t i = 0; i < sizeof(m_Recording); i++) {
        CHECK_EQ_INT(m_Recording[i], 0xcd);
    }
    M_End();
}

static CHAIN_STATUS M_ObserveTime(void *const arg)
{
    m_DrawObservedFrames = g_Gui->spell.frames;
    return CHAIN_CONTINUE;
}

TEST(game_tick_forwards_the_sampled_microseconds_after_the_first_reward_draw)
{
    M_Begin();
    M_Start(900);
    Gfx_BeginTick((GFX_COLOR) {});
    CHECK(Game_Tick(&(BUTTONS_SAMPLE) { .frame_microseconds = 3000000 }));
    Gfx_EndTick();
    CHECK(g_SpellCard->clock_started == 3.0);
    CHECK_EQ_INT(g_SpellCard->active_frames, 2);
    SpellCard_End();
    Chain_InitElem(&m_After, M_ObserveTime, nullptr);
    CHECK(Result_Log(Chain_AddDraw(&m_After, 67), LOG_LEVEL_ERROR));
    Gfx_BeginTick((GFX_COLOR) {});
    CHECK(Game_Tick(&(BUTTONS_SAMPLE) { .frame_microseconds = 3037000 }));
    Gfx_EndTick();
    CHECK_EQ_INT(m_DrawObservedFrames, 0);
    CHECK_EQ_INT(g_Gui->spell.frames, 2);
    CHECK_EQ_INT(M_ReadCode(m_Recording, 0), SpellTime_Encode(0, 3));
    Gfx_BeginTick((GFX_COLOR) {});
    CHECK(Game_Tick(&(BUTTONS_SAMPLE) { .frame_microseconds = 4000000 }));
    Gfx_EndTick();
    CHECK_EQ_INT(m_DrawObservedFrames, 2);
    CHECK_EQ_INT(g_SpellCard->record_index, 1);
    Chain_Remove(&m_After);
    M_End();
}

TEST(missing_common_scripts_fail_registration_without_leaving_callbacks)
{
    M_Begin();
    SpellCard_Remove();
    Anm_Free(ECL_ANM_SLOT_BULLET);
    CHECK(!Result_Ignore(SpellCard_Register(m_PlayerPos)));
    CHECK(!g_SpellCard->registered);
    CHECK(!g_Gui->spell.present);
    M_End();
}

TEST(decay_keeps_signed_rounding_when_it_passes_through_zero)
{
    M_Begin();
    M_Start(301);
    M_Run(301);
    CHECK_EQ_INT(g_SpellCard->bonus, 200000);
    M_Run(1);
    CHECK_EQ_INT(g_SpellCard->bonus, -1600000);
    M_End();
}

static M_SNAPSHOT *M_SnapshotText(int32_t *const count)
{
    const ANM_FILE *const file = Anm_GetFile(0);
    CHECK(file != nullptr);
    *count = file->texture_count;
    M_SNAPSHOT *const snapshots =
        Mem_AllocArrZ((size_t)*count, sizeof(*snapshots));
    for (int32_t i = 0; i < *count; i++) {
        M_SNAPSHOT *const snapshot = &snapshots[i];
        snapshot->texture = Anm_GetTexture(ANM_SLOT_TEXTURE(0, i));
        const IMAGE *const image = GfxRecorder_TextureImage(snapshot->texture);
        if (image != nullptr) {
            snapshot->size = (size_t)image->width * (size_t)image->height * 4;
            snapshot->pixels = Mem_Alloc(snapshot->size);
            memcpy(snapshot->pixels, image->pixels, snapshot->size);
        }
    }
    return snapshots;
}

static void M_CheckNameInk(M_SNAPSHOT *const snapshots, const int32_t count)
{
    ANM_VM *const vm = Anm_Find(g_SpellCard->banners[1]);
    CHECK(vm != nullptr);
    CHECK(vm->sprite_data != nullptr);
    GFX_TEXTURE *const texture = Anm_GetTexture(vm->sprite_data->texture);
    const IMAGE *const image = GfxRecorder_TextureImage(texture);
    CHECK(image != nullptr);
    bool changed_ink = false;
    for (int32_t i = 0; i < count; i++) {
        M_SNAPSHOT *const snapshot = &snapshots[i];
        if (snapshot->texture == texture && snapshot->pixels != nullptr) {
            CHECK_EQ_INT(
                snapshot->size,
                (size_t)image->width * (size_t)image->height * 4);
            for (size_t p = 0; p < snapshot->size; p += 4) {
                if (memcmp(snapshot->pixels + p, image->pixels + p, 4) != 0
                    && image->pixels[p + 3] != 0) {
                    changed_ink = true;
                }
            }
        }
        Mem_Free(snapshot->pixels);
    }
    Mem_Free(snapshots);
    CHECK(changed_ink);
    bool drew = false;
    for (int32_t frame = 0; frame < 60 && !drew; frame++) {
        Anm_UpdatePrimary();
        Gfx_BeginTick((GFX_COLOR) {});
        Anm_DrawSprite(vm, Render_GetDraw());
        Gfx_EndTick();
        for (int32_t i = 0; i < GfxRecorder_QuadCount(); i++) {
            drew |= GfxRecorder_Quad(i)->texture == texture;
        }
    }
    CHECK(drew);
}

TEST(japanese_cp932_name_is_preserved_in_history_and_draws_changed_texture_ink)
{
    M_Begin();
    const char name[] = "地底の光";
    char *cp932 = nullptr;
    CHECK(
        Result_Log(Cp932_Encode(name, strlen(name), &cp932), LOG_LEVEL_ERROR));
    int32_t count;
    M_SNAPSHOT *const snapshots = M_SnapshotText(&count);
    SpellCard_Start(0, 0, cp932, 900, &m_BossPos);
    CHECK_EQ_STR(g_SpellCard->name, cp932);
    CHECK_EQ_STR(
        (const char *)g_Progress->records[0].spell_cards[0].name, cp932);
    CHECK_EQ_STR(
        (const char *)g_Progress->records[SCORE_ALL_SHOTS].spell_cards[0].name,
        cp932);
    M_CheckNameInk(snapshots, count);
    Mem_Free(cp932);
    M_End();
}

TEST(a_sixty_three_byte_name_fits_and_invalid_cp932_still_starts_the_card)
{
    M_Begin();
    char name[SPELL_CARD_NAME_SIZE];
    memset(name, 'x', sizeof(name) - 1);
    name[sizeof(name) - 1] = 0;
    SpellCard_Start(0, 0, name, 900, &m_BossPos);
    CHECK_EQ_STR(g_SpellCard->name, name);
    char *cp932 = nullptr;
    const char japanese[] = "地";
    CHECK(Result_Log(
        Cp932_Encode(japanese, strlen(japanese), &cp932), LOG_LEVEL_ERROR));
    cp932[1] = 0;
    SpellCard_Start(1, 1, cp932, 900, &m_BossPos);
    CHECK_EQ_STR(g_SpellCard->name, cp932);
    CHECK_EQ_INT(g_SpellCard->card, 1);
    Mem_Free(cp932);
    M_End();
}

static bool M_RetailName(
    char *const name, int32_t *const card, int32_t *const frames)
{
    for (int32_t sub = 0; sub < EnemyEcl_GetSubCount(); sub++) {
        const ECL_SUB *const routine = EnemyEcl_GetSub(sub);
        for (int32_t i = 0; i < routine->count; i++) {
            const ECL_INSTR *const instr =
                EnemyEcl_GetInstr(routine->first + i);
            if ((instr->opcode != 0x156 && instr->opcode != 0x15c
                 && instr->opcode != 0x165 && instr->opcode != 0x166
                 && instr->opcode != 0x167)
                || instr->word_count < 4 || (instr->param_mask & 3) != 0) {
                continue;
            }
            const int32_t length = instr->args[3].i;
            if (length <= 0 || length > SPELL_CARD_NAME_SIZE
                || length > instr->word_count * 4 - 16) {
                continue;
            }
            int32_t id = instr->args[0].i;
            if (instr->opcode != 0x156 && instr->opcode != 0x15c) {
                id += g_Session->run.difficulty;
                if (instr->opcode == 0x166) {
                    id--;
                } else if (instr->opcode == 0x167) {
                    id -= 2;
                }
            }
            if (id < 0 || id >= SPELL_CARD_COUNT) {
                continue;
            }
            uint8_t key = 0x77;
            uint8_t step = 7;
            for (int32_t j = 0; j < length; j++) {
                name[j] = (char)(instr->payload[16 + j] ^ key);
                key = (uint8_t)(key + step);
                step = (uint8_t)(step + 0x10);
            }
            if (memchr(name, 0, (size_t)length) == nullptr) {
                continue;
            }
            *card = id;
            *frames = instr->args[1].i;
            return true;
        }
    }
    return false;
}

static void M_Retail(const int32_t stage, const int32_t base)
{
    READER probe;
    CHECK(Result_Log(Th11Data_OpenRetailArchive(&probe), LOG_LEVEL_ERROR));
    Reader_Close(&probe);
    GfxRecorder_Start();
    CHECK(Result_Log(Th11Data_MountRetail(), LOG_LEVEL_ERROR));
    TestFonts_UseBuiltin();
    CHECK(Result_Log(Anm_InitText("IPAGothic"), LOG_LEVEL_ERROR));
    M_Init();
    Session_SetStage(stage);
    Session_SetDifficulty(
        stage == STAGE_EXTRA ? DIFFICULTY_EXTRA : DIFFICULTY_NORMAL);
    Session_SetHintBase(base);
    CHECK(Result_Log(Anm_Load(0, "text.anm"), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Ascii_Register(), LOG_LEVEL_ERROR));
    CHECK(Result_Log(
        Anm_Load(ECL_ANM_SLOT_BULLET, "bullet.anm"), LOG_LEVEL_ERROR));
    CHECK(Result_Log(EnemyEcl_Load(stage), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Gui_Register(m_PlayerPos), LOG_LEVEL_ERROR));
    Gui_StartStage(false, false, 0);
    Gui_SetEnabled(false);
    CHECK(Result_Log(SpellCard_Register(m_PlayerPos), LOG_LEVEL_ERROR));
    SpellCard_SetEnabled(true);
    char name[SPELL_CARD_NAME_SIZE] = {};
    int32_t card = -1;
    int32_t frames = 0;
    CHECK(M_RetailName(name, &card, &frames));
    int32_t count;
    M_SNAPSHOT *const snapshots = M_SnapshotText(&count);
    SpellCard_Start(card, card, name, frames, &m_BossPos);
    const M_STAGE_CASE *expected = nullptr;
    for (size_t i = 0; i < sizeof(m_StageCases) / sizeof(*m_StageCases); i++) {
        const M_STAGE_CASE *const part = &m_StageCases[i];
        if (part->stage == stage
            && (stage != STAGE_1 || (part->card >= 2) == (card >= 2))
            && (stage != STAGE_5 || (part->card >= 0x7a) == (card >= 0x7a))
            && (stage < STAGE_6 || (part->base >= 24) == (base >= 24))) {
            expected = part;
            break;
        }
    }
    CHECK(expected != nullptr);
    CHECK_EQ_INT(g_SpellCard->background.script_index, expected->background);
    CHECK_EQ_INT(g_SpellCard->caption.script_index, expected->caption);
    CHECK_EQ_INT(g_SpellCard->background.script_file, EnemyEcl_GetAnmSlot(2));
    CHECK_EQ_INT(M_GetRingChild(0x89)->int_vars[2], frames);
    CHECK_EQ_INT(M_GetRingChild(0x8a)->int_vars[2], frames);
    CHECK_EQ_STR(g_SpellCard->name, name);
    M_CheckNameInk(snapshots, count);
    M_Run(1);
    M_Draw();
    CHECK_EQ_INT(g_SpellCard->active_frames, 2);
    SpellCard_End();
    M_End();
}

TEST(game_data_spells_use_their_ecl_names_and_backdrops)
{
    // The hint base picks the early or the last spell of stages 6 and Extra.
    static const struct {
        int32_t stage;
        int32_t base;
    } cases[] = {
        { STAGE_1, 0 },  { STAGE_2, 0 },      { STAGE_3, 0 },
        { STAGE_4, 0 },  { STAGE_5, 0 },      { STAGE_6, 23 },
        { STAGE_6, 24 }, { STAGE_EXTRA, 23 }, { STAGE_EXTRA, 24 },
    };
    for (size_t i = 0; i < ARRAY_SIZE(cases); i++) {
        M_Retail(cases[i].stage, cases[i].base);
    }
}
