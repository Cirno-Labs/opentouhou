#include "tests/gfx_recorder.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th08/fakes/fake.h"
#include "tests/th08/th08_anm_builder.h"
#include "tests/th08/th08_data.h"
#include "th08/anm.h"
#include "th08/data.h"
#include "th08/effect_pool.h"
#include "th08/game_time.h"
#include "th08/player.h"
#include "th08/playfield.h"
#include "th08/session.h"
#include "th08/settings.h"
#include "th08/stage.h"

#include "core/base/color.h"
#include "core/base/memory.h"
#include "core/host/null.h"
#include "core/math/common.h"
#include "core/math/x87.h"
#include "stg/chain.h"

#include <float.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define I(x) { .i = (x) }
#define INSTR(op_, time_, ...)                                                 \
    {                                                                          \
        .opcode = (op_),                                                       \
        .time = (time_),                                                       \
        .args = { __VA_ARGS__ },                                               \
    }
#define M_STD_SIZE 4096
#define M_STAGE_SPRITE 0x400
#define M_COLOR_SCALE_SCRIPT 0x721
#define M_ALPHA_OP 8
#define M_STOP_OP 20
#define M_LABEL_OP 21
#define M_END_OP -1

typedef struct {
    uint8_t bytes[M_STD_SIZE];
    size_t size;
} M_STD;

static const TH08_DATA_FILE m_Version = { "th08_0100d.ver", "0100d" };
static char *m_Directory;

// Waits; takes alpha 0x11 at interrupt 1 and 0x22 at interrupt 2.
static ANM_INSTR m_ColorScaleInstrs[] = {
    INSTR(M_STOP_OP, 0),           INSTR(M_LABEL_OP, 0, I(1)),
    INSTR(M_ALPHA_OP, 0, I(0x11)), INSTR(M_STOP_OP, 0),
    INSTR(M_LABEL_OP, 0, I(2)),    INSTR(M_ALPHA_OP, 0, I(0x22)),
    INSTR(M_STOP_OP, 0),           INSTR(M_END_OP, 0),
};

static ANM_SCRIPT m_ColorScale = { m_ColorScaleInstrs, 8, 0 };

static void M_Put(M_STD *const std, const size_t at, const void *data, size_t n)
{
    memcpy(&std->bytes[at], data, n);
    if (at + n > std->size) {
        std->size = at + n;
    }
}

static void M_PutI16(M_STD *const std, const size_t at, const int16_t v)
{
    M_Put(std, at, &v, 2);
}

static void M_PutI32(M_STD *const std, const size_t at, const int32_t v)
{
    M_Put(std, at, &v, 4);
}

static void M_PutF32(M_STD *const std, const size_t at, const float v)
{
    M_Put(std, at, &v, 4);
}

static float M_Bits(const int32_t value)
{
    float f;
    memcpy(&f, &value, 4);
    return f;
}

typedef struct {
    int32_t stage;
    bool practice;
    bool line;
    float depth;
} M_OPTIONS;

// Builds a data file with one object running background script 0, placed
// once at x 5, and the instructions given. The object is depth deep and has
// a sprite quad 32 wide, then, with line, a line quad from (0, 0, 0) to
// (0, 40, 0), 20 wide.
static void M_BuildStd(
    M_STD *const std, const STAGE_INSTR *const script, const int32_t count,
    const M_OPTIONS *const options)
{
    const bool line = options->line;
    *std = (M_STD) {};
    const size_t object = 0x494;
    const size_t quads = object + 0x1c;
    const size_t end = quads + 28 + (line ? 36 : 0);
    const size_t instances = end + 4;
    const size_t instrs = instances + 2 * 16;
    M_PutI16(std, 0, 1);
    M_PutI16(std, 2, line ? 2 : 1);
    M_PutI32(std, 4, (int32_t)instances);
    M_PutI32(std, 8, (int32_t)instrs);
    M_Put(std, 0x10, "\x89\x69\x96\xe9", 4); // 永夜 in CP932
    M_Put(std, 0x290, "th08_01.wav", 11);
    M_PutI32(std, 0x490, (int32_t)object);
    std->bytes[object + 2] = 1; // layer
    M_PutF32(std, object + 24, options->depth);
    M_PutI16(std, quads, STAGE_QUAD_SPRITE);
    M_PutI16(std, quads + 2, 28);
    M_PutF32(std, quads + 8, 4.0f);
    M_PutF32(std, quads + 20, 32.0f);
    if (line) {
        const size_t at = quads + 28;
        M_PutI16(std, at, STAGE_QUAD_LINE);
        M_PutI16(std, at + 2, 36);
        M_PutF32(std, at + 24, 40.0f);
        M_PutF32(std, at + 32, 20.0f);
    }
    M_PutI16(std, end, -1);
    M_PutI16(std, end + 2, 4);
    M_PutI16(std, instances, 0);
    M_PutF32(std, instances + 4, 5.0f);
    M_PutI16(std, instances + 16, -1);
    for (int32_t i = 0; i < count; i++) {
        const size_t at = instrs + 20 * (size_t)i;
        M_PutI32(std, at, script[i].frame);
        M_PutI16(std, at + 4, script[i].opcode);
        M_PutF32(std, at + 8, script[i].args.x);
        M_PutF32(std, at + 12, script[i].args.y);
        M_PutF32(std, at + 16, script[i].args.z);
    }
}

// Writes the ANM at name: scripts 0 to 0xc each show a 16 x 16 sprite
// and stop on their third frame.
static void M_WriteAnm(const char *const name)
{
    ANM_BUILDER builder;
    AnmBuilder_Init(&builder);
    ANM_BUILDER_ANM *const anm = AnmBuilder_Add(&builder, 64, 64, "@");
    AnmBuilder_AddSprite(anm, 0, 0.0f, 0.0f, 16.0f, 16.0f);
    for (int32_t i = 0; i <= 0xc; i++) {
        const int32_t script = AnmBuilder_BeginScript(anm, i);
        AnmBuilder_Instr(anm, script, 3, 0, 0, (uint32_t[]) { 0 }, 1);
        AnmBuilder_Instr(anm, script, 2, 2, 0, nullptr, 0);
        AnmBuilder_End(anm, script);
    }
    AnmBuilder_WriteFile(&builder, m_Directory, name);
}

static RESULT M_SetupWith(
    const char *const name, const STAGE_INSTR *const script,
    const int32_t count, const M_OPTIONS options)
{
    m_Directory = TestDir_Prepare(name);
    Th08Data_WriteArchive(m_Directory, &m_Version, 1);
    Th08Data_WriteMusic(m_Directory, nullptr, 0);
    const char *const anms[] = {
        "stg1bg.anm", "stg5bg.anm", "stg6bg.anm", "stg7bg.anm",
        "eff01.anm",  "eff05.anm",  "eff06.anm",  "eff07.anm",
    };
    for (int32_t i = 0; i < 8; i++) {
        M_WriteAnm(anms[i]);
    }
    M_STD std;
    M_BuildStd(&std, script, count, &options);
    const char *const stds[] = {
        "stage1.std", "stage1_s.std", "stage5.std", "stage6.std", "stage7.std",
    };
    for (int32_t i = 0; i < 5; i++) {
        Th08Data_WriteFile(m_Directory, stds[i], std.bytes, std.size);
    }
    CHECK(Result_Log(Th08Data_Mount(m_Directory), LOG_LEVEL_ERROR));
    Anm_Init(&g_HeapAllocator);
    Anm_SetScriptEntry(M_COLOR_SCALE_SCRIPT, &m_ColorScale);
    Anm_ResetColorModulation();
    Chain_Init();
    Session_Reset();
    memset(&fake_PlayerState, 0, sizeof(fake_PlayerState));
    memset(&fake_Gui, 0, sizeof(fake_Gui));
    SETTINGS settings = *g_Settings;
    settings.effects_quality = 2;
    Settings_Set(&settings);
    GameTime_Resume();
    Session_SetStage(options.stage);
    if (options.practice) {
        Session_SetSpellCardPractice(true);
    }
    Playfield_Reset();
    Playfield_Update();
    MUST(EffectPool_Register());
    return Stage_Register();
}

static RESULT M_Setup(
    const char *const name, const STAGE_INSTR *const script,
    const int32_t count)
{
    return M_SetupWith(name, script, count, (M_OPTIONS) { .stage = STAGE_1 });
}

static void M_Teardown(void)
{
    Chain_Shutdown();
    Anm_Shutdown();
    Th08Data_Unmount();
    Mem_Free(m_Directory);
}

static void M_Run(const int32_t updates)
{
    for (int32_t i = 0; i < updates; i++) {
        Chain_RunCalc();
    }
}

static void M_Draw(void)
{
    Gfx_BeginTick((GFX_COLOR) {});
    Chain_RunDraw();
    Gfx_EndTick();
}

static const STAGE_INSTR m_Keyframes[] = {
    { 0, STAGE_OP_KEYFRAME, { 0.0f, 0.0f, 0.0f } },
    { 10, STAGE_OP_KEYFRAME, { 10.0f, 20.0f, 30.0f } },
    { -1, STAGE_OP_KEYFRAME, { 10.0f, 20.0f, 30.0f } },
};

// Looks along +z at the object from 200 in front of it.
static const STAGE_INSTR m_Camera[] = {
    { 0, STAGE_OP_KEYFRAME, { 0.0f, 0.0f, 0.0f } },
    { 0, STAGE_OP_EYE, { 0.0f, 0.0f, -200.0f } },
    { 0, STAGE_OP_AT, { 0.0f, 0.0f, 1.0f } },
    { -1, STAGE_OP_KEYFRAME, { 0.0f, 0.0f, 0.0f } },
};

TEST(registering_loads_the_data_file)
{
    CHECK(Result_Log(M_Setup("load", m_Keyframes, 3), LOG_LEVEL_ERROR));
    CHECK_EQ_STR(g_Stage->data.name, "永夜");
    CHECK_EQ_STR(g_Stage->data.song_paths[0], "th08_01.wav");
    CHECK_EQ_INT(g_Stage->data.objects[0].quad_count, 1);
    CHECK(g_Stage->data.sprites[0].script == Anm_GetScript(M_STAGE_SPRITE));
    CHECK(g_Stage->color_scale.vm.script == &m_ColorScale);
    CHECK(g_Stage->draw_distance == 1322500.0f);
    CHECK(g_Stage->camera.current.offset.x == 0.0f);
    M_Teardown();
}

TEST(the_final_stages_draw_farther)
{
    const M_OPTIONS options = { .stage = STAGE_6A };
    CHECK(Result_Log(
        M_SetupWith("far", m_Keyframes, 3, options), LOG_LEVEL_ERROR));
    CHECK(g_Stage->draw_distance == 3240000.0f);
    M_Teardown();
}

TEST(a_spell_card_practice_loads_its_own_data_file)
{
    const M_OPTIONS options = { .stage = STAGE_1, .practice = true };
    CHECK(Result_Log(
        M_SetupWith("practice", m_Keyframes, 3, options), LOG_LEVEL_ERROR));
    CHECK_EQ_INT(g_Stage->data.script_count, 3);
    M_Teardown();
}

TEST(a_keyframe_takes_the_next_instruction_as_the_next_key)
{
    const STAGE_INSTR script[] = {
        { 0, STAGE_OP_KEYFRAME, { 0.0f, 0.0f, 0.0f } },
        { 4, STAGE_OP_FOG, { 1.0f, 2.0f, 3.0f } },
        { 10, STAGE_OP_KEYFRAME, { 10.0f, 20.0f, 30.0f } },
        { -1, STAGE_OP_KEYFRAME, { 0.0f, 0.0f, 0.0f } },
    };
    CHECK(Result_Log(M_Setup("keyframe", script, 4), LOG_LEVEL_ERROR));
    M_Run(1);
    CHECK_EQ_INT(g_Stage->camera.next_key_frame, 4);
    CHECK(g_Stage->camera.next_key_pos.y == 2.0f);
    M_Teardown();
}

TEST(the_deathbomb_freeze_holds_the_stage)
{
    CHECK(Result_Log(M_Setup("freeze", m_Keyframes, 3), LOG_LEVEL_ERROR));
    M_Run(2);
    Session_SetDeathbombFreeze(true);
    M_Run(5);
    CHECK_EQ_INT(g_Stage->frames, 2);
    CHECK_EQ_INT(g_Stage->script.time.current, 2);
    Session_SetDeathbombFreeze(false);
    M_Run(1);
    CHECK_EQ_INT(g_Stage->frames, 3);
    M_Teardown();
}

TEST(a_label_restarts_the_script_after_it)
{
    const STAGE_INSTR script[] = {
        { 0, STAGE_OP_KEYFRAME, { 0.0f, 0.0f, 0.0f } },
        { 0, STAGE_OP_WAIT, { 0.0f, 0.0f, 0.0f } },
        { 50, STAGE_OP_LABEL, { M_Bits(7), 0.0f, 0.0f } },
        { 50, STAGE_OP_CLEAR_COLOR, { M_Bits(0x204060), 0.0f, 0.0f } },
        { -1, STAGE_OP_KEYFRAME, { 0.0f, 0.0f, 0.0f } },
    };
    CHECK(Result_Log(M_Setup("label", script, 5), LOG_LEVEL_ERROR));
    M_Run(5);
    CHECK_EQ_INT(g_Stage->script.time.current, 0);
    Stage_JumpToLabel(7);
    M_Run(1);
    CHECK_EQ_INT(g_Stage->script.label, 0);
    CHECK_EQ_INT(g_Stage->script.index, 4);
    CHECK_EQ_INT(g_Stage->clear_color, 0x204060);
    M_Teardown();
}

TEST(a_jump_moves_the_boss_petals_with_the_next_eye)
{
    const STAGE_INSTR script[] = {
        { 0, STAGE_OP_KEYFRAME, { 0.0f, 0.0f, 0.0f } },
        { 0, STAGE_OP_EYE, { 10.0f, 0.0f, 0.0f } },
        { 3, STAGE_OP_JUMP, { M_Bits(3), M_Bits(2), 0.0f } },
        { 2, STAGE_OP_EYE, { 25.0f, 4.0f, 0.0f } },
        { 2, STAGE_OP_EYE, { 30.0f, 0.0f, 0.0f } },
        { -1, STAGE_OP_KEYFRAME, { 0.0f, 0.0f, 0.0f } },
    };
    CHECK(Result_Log(M_Setup("jump", script, 6), LOG_LEVEL_ERROR));
    EFFECT *const petal =
        EffectPool_Spawn(EFFECT_BOSS_PETAL, (VEC3) {}, 1, COLOR_WHITE);
    petal->active = false;
    petal->true_pos = (VEC3) {};
    M_Run(3);
    CHECK(petal->true_pos.x == 0.0f);
    M_Run(1);
    CHECK(petal->true_pos.x == 15.0f);
    CHECK(petal->true_pos.y == 4.0f);
    CHECK(g_Stage->camera.current.eye.x == 30.0f);
    M_Teardown();
}

TEST(the_camera_offset_moves_the_eye_but_not_where_it_looks)
{
    const STAGE_INSTR script[] = {
        { 0, STAGE_OP_KEYFRAME, { 0.0f, 0.0f, 0.0f } },
        { 0, STAGE_OP_EYE, { 0.0f, 0.0f, -200.0f } },
        { 0, STAGE_OP_AT, { 0.0f, 0.0f, 1.0f } },
        { 0, STAGE_OP_CAMERA_OFFSET, { 0.0f, 50.0f, 0.0f } },
        { -1, STAGE_OP_KEYFRAME, { 0.0f, 0.0f, 0.0f } },
    };
    CHECK(Result_Log(M_Setup("offset", script, 5), LOG_LEVEL_ERROR));
    g_Stage->data.sprites[0].stage_camera = true;
    M_Run(1);
    CHECK(g_Stage->camera.current.offset.y == 50.0f);
    CHECK(g_Stage->camera.current.eye.y == 0.0f);
    GfxRecorder_Start();
    M_Draw();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 1);
    const GFX_RECORDED_QUAD *const quad = GfxRecorder_Quad(0);
    // The view looks down from the raised eye: y feeds into view z.
    CHECK(quad->view.view.m[1][2] != 0.0f);
    GfxRecorder_Stop();
    M_Teardown();
}

TEST(a_sway_shakes_the_eye_across_over_480_frames)
{
    const STAGE_INSTR script[] = {
        { 0, STAGE_OP_KEYFRAME, { 0.0f, 0.0f, 0.0f } },
        { 0, STAGE_OP_SHAKE, { M_Bits(STAGE_SHAKE_SWAY), 0.0f, 0.0f } },
        { -1, STAGE_OP_KEYFRAME, { 0.0f, 0.0f, 0.0f } },
    };
    CHECK(Result_Log(M_Setup("sway", script, 3), LOG_LEVEL_ERROR));
    M_Run(121);
    const float angle = 120.0f * MATH_PI * 2.0f / 480.0f - MATH_PI;
    float cos = 0.0f;
    float sin = 0.0f;
    X87_SinCosScale(angle, 40.0f, &cos, &sin);
    CHECK(g_Stage->camera.current.offset.x == sin);
    CHECK_EQ_INT(g_Stage->camera.shake.time.current, 121);
    M_Run(359);
    CHECK_EQ_INT(g_Stage->camera.shake.time.current, 0);
    M_Teardown();
}

TEST(a_roll_turns_up_around_over_4800_frames)
{
    const STAGE_INSTR script[] = {
        { 0, STAGE_OP_KEYFRAME, { 0.0f, 0.0f, 0.0f } },
        { 0, STAGE_OP_SHAKE, { M_Bits(STAGE_SHAKE_ROLL), 0.0f, 0.0f } },
        { -1, STAGE_OP_KEYFRAME, { 0.0f, 0.0f, 0.0f } },
    };
    CHECK(Result_Log(M_Setup("roll", script, 3), LOG_LEVEL_ERROR));
    M_Run(1);
    CHECK(g_Stage->camera.current.up.x == X87_Sin(-MATH_PI));
    CHECK(g_Stage->camera.current.up.z == X87_Cos(-MATH_PI));
    M_Teardown();
}

TEST(layer_two_sets_the_clear_color_while_it_runs)
{
    const STAGE_INSTR script[] = {
        { 0, STAGE_OP_KEYFRAME, { 0.0f, 0.0f, 0.0f } },
        { 0, STAGE_OP_LAYER0, { M_Bits(0), 0.0f, 0.0f } },
        { 0, STAGE_OP_LAYER2, { M_Bits(0), 0.0f, 0.0f } },
        { 1, STAGE_OP_LAYER2, { M_Bits(-1), 0.0f, 0.0f } },
        { 1, STAGE_OP_CLEAR_COLOR, { M_Bits(0x123456), 0.0f, 0.0f } },
        { -1, STAGE_OP_KEYFRAME, { 0.0f, 0.0f, 0.0f } },
    };
    CHECK(Result_Log(M_Setup("layer2", script, 6), LOG_LEVEL_ERROR));
    M_Run(1);
    CHECK_EQ_INT(g_Stage->layers[2].sprite, M_STAGE_SPRITE);
    CHECK(g_Stage->clear_color == g_Stage->layers[2].color);
    M_Run(1);
    CHECK_EQ_INT(g_Stage->layers[2].sprite, -1);
    CHECK_EQ_INT(g_Stage->layers[0].sprite, M_STAGE_SPRITE);
    CHECK_EQ_INT(g_Stage->clear_color, 0x123456);
    M_Teardown();
}

TEST(a_negative_layer_one_script_hides_layer_zero)
{
    const STAGE_INSTR script[] = {
        { 0, STAGE_OP_KEYFRAME, { 0.0f, 0.0f, 0.0f } },
        { 0, STAGE_OP_LAYER0, { M_Bits(0), 0.0f, 0.0f } },
        { 0, STAGE_OP_LAYER1, { M_Bits(0), 0.0f, 0.0f } },
        { 1, STAGE_OP_LAYER1, { M_Bits(-1), 0.0f, 0.0f } },
        { -1, STAGE_OP_KEYFRAME, { 0.0f, 0.0f, 0.0f } },
    };
    CHECK(Result_Log(M_Setup("layers", script, 5), LOG_LEVEL_ERROR));
    M_Run(2);
    CHECK_EQ_INT(g_Stage->layers[0].sprite, -1);
    CHECK_EQ_INT(g_Stage->layers[1].sprite, M_STAGE_SPRITE);
    M_Teardown();
}

TEST(a_spell_card_runs_its_sprites_and_fades_in_over_sixty_frames)
{
    CHECK(Result_Log(M_Setup("spell_card", m_Keyframes, 3), LOG_LEVEL_ERROR));
    Stage_UseSpellBackgrounds(M_STAGE_SPRITE - EFFECT_STAGE_FIRST_SCRIPT, 1);
    Stage_StartSpellCard();
    for (int i = 0; i < 60; i++) {
        M_Draw();
        M_Run(1);
        CHECK_EQ_INT(g_Stage->spell_card.state, 1);
    }
    CHECK(g_Stage->spell_background.sprites[0].pc < 0);
    M_Run(1);
    CHECK_EQ_INT(g_Stage->spell_card.state, 2);
    M_Teardown();
}

static int32_t m_SpellDraws;

static void M_CountSpellDraw(const ANM_DRAW *const draw)
{
    m_SpellDraws++;
}

TEST(a_spell_background_draw_runs_until_the_next_spell_card)
{
    CHECK(Result_Log(M_Setup("spell_draw", m_Keyframes, 3), LOG_LEVEL_ERROR));
    Stage_UseSpellBackgrounds(M_STAGE_SPRITE - EFFECT_STAGE_FIRST_SCRIPT, 1);
    Stage_StartSpellCard();
    m_SpellDraws = 0;
    Stage_SetSpellBackgroundDraw(M_CountSpellDraw);
    M_Draw();
    M_Draw();
    CHECK_EQ_INT(m_SpellDraws, 2);
    Stage_StartSpellCard();
    M_Draw();
    CHECK_EQ_INT(m_SpellDraws, 2);
    M_Teardown();
}

TEST(the_color_scale_follows_who_is_in_front)
{
    CHECK(Result_Log(M_Setup("color_scale", m_Keyframes, 3), LOG_LEVEL_ERROR));
    ANM_VM *const sprite = &g_Stage->data.sprites[0];
    sprite->auto_rotate = 1;
    M_Run(1);
    CHECK_EQ_INT(g_Stage->color_scale.vm.color >> 24, 0x22);
    CHECK(sprite->use_color2);
    CHECK_EQ_INT(sprite->color2, COLOR_ARGB(0x21, 0xfe, 0xfe, 0xfe));
    fake_PlayerState.youkai = true;
    M_Run(1);
    CHECK(g_Stage->color_scale.youkai);
    CHECK_EQ_INT(g_Stage->color_scale.vm.color >> 24, 0x11);
    fake_PlayerState.youkai = false;
    M_Run(1);
    CHECK_EQ_INT(g_Stage->color_scale.vm.color >> 24, 0x22);
    M_Teardown();
}

TEST(stage_6b_runs_its_ring_by_the_labels)
{
    const M_OPTIONS options = { .stage = STAGE_6B };
    CHECK(Result_Log(
        M_SetupWith("ring", m_Keyframes, 3, options), LOG_LEVEL_ERROR));
    M_Run(1);
    EFFECT *const ring = g_Stage->ring;
    CHECK(ring != nullptr);
    CHECK_EQ_INT(ring->type, EFFECT_RING_AT_SPRITE);
    CHECK(ring->vm.script == Anm_GetScript(M_STAGE_SPRITE + 0xb));
    ring->vm.color = COLOR_ARGB(0x12, 0x34, 0x56, 0x78);
    ring->vm.move_to.x = 7.0f;
    Stage_JumpToLabel(2);
    M_Run(1);
    CHECK(ring->vm.script == Anm_GetScript(M_STAGE_SPRITE + 0xc));
    CHECK(ring->vm.color == COLOR_ARGB(0x12, 0x34, 0x56, 0x78));
    CHECK(ring->vm.move_to.x == 7.0f);
    M_Teardown();
}

TEST(projected_sprites_that_sparkle_spawn_sparkles_where_drawn)
{
    const M_OPTIONS options = { .stage = STAGE_1, .practice = true };
    CHECK(Result_Log(
        M_SetupWith("sparkles", m_Camera, 4, options), LOG_LEVEL_ERROR));
    ANM_VM *const vm = &g_Stage->data.sprites[0];
    vm->auto_rotate = 0x12;
    // The first update finds none, as nothing was drawn before it.
    EFFECT *const before = EffectPool_Spawn(EFFECT_SPARK, (VEC3) {}, 1, 0);
    M_Run(1);
    EFFECT *const first = EffectPool_Spawn(EFFECT_SPARK, (VEC3) {}, 1, 0);
    CHECK_EQ_INT(first - before, 13);
    CHECK_EQ_INT(g_Stage->sparkles.count, 0);
    M_Draw();
    CHECK_EQ_INT(g_Stage->sparkles.count, 1);
    const VEC3 pos = g_Stage->sparkles.pos[0];
    CHECK(pos.z == 0.0f);
    CHECK(pos.x > 32.0f && pos.x < 416.0f);
    M_Run(2);
    EFFECT *const second = EffectPool_Spawn(EFFECT_SPARK, (VEC3) {}, 1, 0);
    CHECK_EQ_INT(second - first, 1);
    M_Run(1);
    EFFECT *const third = EffectPool_Spawn(EFFECT_SPARK, (VEC3) {}, 1, 0);
    CHECK_EQ_INT(third - second, 13);
    EFFECT *const sparkle = third - 12;
    CHECK_EQ_INT(sparkle->type, EFFECT_STAGE_SPARKLE);
    CHECK(sparkle->pos.x == pos.x && sparkle->pos.y == pos.y);
    CHECK_EQ_INT(sparkle->draw_list, 4);
    CHECK(sparkle->vm.color == COLOR_ARGB(0x20, 0xff, 0xff, 0xff));
    M_Teardown();
}

TEST(the_updates_of_one_frame_spawn_sparkles_where_its_draw_found_them)
{
    const M_OPTIONS options = { .stage = STAGE_1, .practice = true };
    CHECK(Result_Log(
        M_SetupWith("sparkles", m_Camera, 4, options), LOG_LEVEL_ERROR));
    ANM_VM *const vm = &g_Stage->data.sprites[0];
    vm->auto_rotate = 0x12;
    M_Run(1);
    M_Draw();
    const VEC3 pos = g_Stage->sparkles.pos[0];
    // The sprite moves on, but the updates between two draws keep the
    // sparkles of the draw before them.
    vm->pos_offset.x = 10.0f;
    M_Run(5);
    CHECK_EQ_INT(g_Stage->sparkles.count, 1);
    CHECK(g_Stage->sparkles.pos[0].x == pos.x);
    CHECK(g_Stage->sparkles.pos[0].y == pos.y);
    M_Draw();
    CHECK(
        g_Stage->sparkles.pos[0].x != pos.x
        || g_Stage->sparkles.pos[0].y != pos.y);
    // A draw with no update since the last one finds none.
    M_Draw();
    CHECK_EQ_INT(g_Stage->sparkles.count, 0);
    CHECK(g_Stage->sparkles.pos[0].x == 0.0f);
    M_Teardown();
}

TEST(the_loading_view_hides_the_layers_and_their_sparkles)
{
    const M_OPTIONS options = { .stage = STAGE_1, .practice = true };
    CHECK(Result_Log(
        M_SetupWith("loading", m_Camera, 4, options), LOG_LEVEL_ERROR));
    g_Stage->data.sprites[0].auto_rotate = 0x12;
    fake_Gui.loading_shown = true;
    M_Run(3);
    GfxRecorder_Start();
    M_Draw();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 0);
    CHECK_EQ_INT(g_Stage->sparkles.count, 0);
    GfxRecorder_Stop();
    fake_Gui.loading_shown = false;
    GfxRecorder_Start();
    M_Draw();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 1);
    GfxRecorder_Stop();
    M_Teardown();
}

TEST(stage_layers_draw_through_the_stage_camera_in_fog)
{
    CHECK(Result_Log(M_Setup("draw", m_Camera, 4), LOG_LEVEL_ERROR));
    g_Stage->data.sprites[0].stage_camera = true;
    Stage_SetTint(COLOR_ARGB(0xff, 0x40, 0x40, 0x40));
    M_Run(1);
    GfxRecorder_Start();
    M_Draw();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 1);
    const GFX_RECORDED_QUAD *const quad = GfxRecorder_Quad(0);
    // The SSE normalization leaves the axes a few ulps off unit length.
    const float depth = quad->view.view.m[3][2];
    CHECK(fabsf(depth - 200.0f) <= 4.0f * FLT_EPSILON * 200.0f);
    CHECK_EQ_INT(quad->state.depth_test, GFX_DEPTH_LESS_EQUAL);
    CHECK(quad->view.fog.enabled);
    CHECK(quad->view.fog.begin == 200.0f);
    CHECK_EQ_INT(quad->vertices[0].color.red, 0x7f);
    CHECK(g_Stage->data.sprites[0].pos.x == 9.0f);
    GfxRecorder_Stop();
    M_Teardown();
}

TEST(stage_layers_draw_through_the_fixed_camera_with_sse_axes)
{
    CHECK(Result_Log(M_Setup("draw", m_Camera, 4), LOG_LEVEL_ERROR));
    g_Stage->data.sprites[0].stage_camera = false;
    M_Run(1);
    GfxRecorder_Start();
    M_Draw();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 1);
    const GFX_RECORDED_QUAD *const quad = GfxRecorder_Quad(0);
    // D3DX8's SSE LookAt normalizes the unit x axis to 1 - 2^-24.
    CHECK(quad->view.view.m[0][0] == 0x1.fffffep-1f);
    CHECK(quad->view.view.m[1][1] == -0x1.fffffep-1f);
    CHECK(quad->view.view.m[2][2] == -1.0f);
    GfxRecorder_Stop();
    M_Teardown();
}

TEST(a_line_quad_draws_a_strip_between_its_ends)
{
    const M_OPTIONS options = { .stage = STAGE_1, .line = true };
    CHECK(
        Result_Log(M_SetupWith("line", m_Camera, 4, options), LOG_LEVEL_ERROR));
    CHECK_EQ_INT(g_Stage->data.objects[0].quad_count, 2);
    const STAGE_QUAD *const line = &g_Stage->data.objects[0].quads[1];
    CHECK_EQ_INT(line->type, STAGE_QUAD_LINE);
    CHECK(line->end.y == 40.0f);
    CHECK(line->width == 20.0f);
    M_Run(1);
    GfxRecorder_Start();
    M_Draw();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 2);
    const GFX_RECORDED_QUAD *const quad = GfxRecorder_Quad(1);
    CHECK(!quad->view.fog.enabled);
    const float left = quad->vertices[0].position.x;
    const float right = quad->vertices[1].position.x;
    CHECK(left != right);
    GfxRecorder_Stop();
    M_Teardown();
}

TEST(a_line_quad_end_past_the_fog_keeps_the_colors_of_the_stack)
{
    // The start lies 200 from the eye, the end 204: both within the fog
    // of frame 0, only the start within the fog of frame 1.
    const STAGE_INSTR script[] = {
        { 0, STAGE_OP_KEYFRAME, { 0.0f, 0.0f, 0.0f } },
        { 0, STAGE_OP_EYE, { 0.0f, 0.0f, -200.0f } },
        { 0, STAGE_OP_AT, { 0.0f, 0.0f, 1.0f } },
        { 0, STAGE_OP_FOG, { M_Bits(0xff808080), 100.0f, 300.0f } },
        { 1, STAGE_OP_FOG, { M_Bits(0xff808080), 100.0f, 202.0f } },
        { -1, STAGE_OP_KEYFRAME, { 0.0f, 0.0f, 0.0f } },
    };
    const M_OPTIONS options = { .stage = STAGE_1, .line = true };
    CHECK(Result_Log(
        M_SetupWith("line_fog", script, 6, options), LOG_LEVEL_ERROR));
    M_Run(1);
    GfxRecorder_Start();
    M_Draw();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 2);
    CHECK(GfxRecorder_Quad(1)->vertices[2].color.red != 0);
    GfxRecorder_Stop();
    M_Run(1);
    CHECK(g_Stage->fog.current.far == 202.0f);
    GfxRecorder_Start();
    M_Draw();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 2);
    // The end's vertices keep the colors that the original's stack holds
    // at the first draw, cleared: 0x000001 at the strip's third vertex,
    // 0 at its fourth. The quad holds them in corners 3 and 2.
    const GFX_RECORDED_QUAD *const quad = GfxRecorder_Quad(1);
    CHECK(quad->vertices[0].color.alpha != 0);
    const GFX_COLOR third = quad->vertices[3].color;
    const GFX_COLOR fourth = quad->vertices[2].color;
    CHECK_EQ_INT(third.red, 0);
    CHECK_EQ_INT(third.green, 0);
    CHECK_EQ_INT(third.blue, 1);
    CHECK_EQ_INT(third.alpha, 0);
    CHECK_EQ_INT(fourth.red, 0);
    CHECK_EQ_INT(fourth.green, 0);
    CHECK_EQ_INT(fourth.blue, 0);
    CHECK_EQ_INT(fourth.alpha, 0);
    GfxRecorder_Stop();
    M_Teardown();
}

TEST(objects_beyond_the_draw_distance_are_not_drawn)
{
    // The object's middle lies 1400 ahead of the eye, within the 1460 that
    // its depth allows but beyond the draw distance of all but stage 6.
    const STAGE_INSTR script[] = {
        { 0, STAGE_OP_KEYFRAME, { 0.0f, 0.0f, 0.0f } },
        { 0, STAGE_OP_EYE, { 0.0f, 0.0f, -900.0f } },
        { 0, STAGE_OP_AT, { 0.0f, 0.0f, 1.0f } },
        { -1, STAGE_OP_KEYFRAME, { 0.0f, 0.0f, 0.0f } },
    };
    const int32_t stages[] = { STAGE_5, STAGE_6A };
    for (int32_t i = 0; i < 2; i++) {
        const M_OPTIONS options = { .stage = stages[i], .depth = 1000.0f };
        CHECK(Result_Log(
            M_SetupWith("far_object", script, 4, options), LOG_LEVEL_ERROR));
        M_Run(1);
        GfxRecorder_Start();
        M_Draw();
        CHECK_EQ_INT(GfxRecorder_QuadCount(), i);
        GfxRecorder_Stop();
        M_Teardown();
    }
}

TEST(a_translucent_clear_color_blends_over_the_play_area)
{
    const STAGE_INSTR script[] = {
        { 0, STAGE_OP_KEYFRAME, { 0.0f, 0.0f, 0.0f } },
        { 0, STAGE_OP_CLEAR_COLOR, { M_Bits(0x80204060), 0.0f, 0.0f } },
        { -1, STAGE_OP_KEYFRAME, { 0.0f, 0.0f, 0.0f } },
    };
    CHECK(Result_Log(M_Setup("clear", script, 3), LOG_LEVEL_ERROR));
    M_Run(1);
    GfxRecorder_Start();
    M_Draw();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 1);
    CHECK_EQ_INT(GfxRecorder_Quad(0)->vertices[0].color.alpha, 0x80);
    GfxRecorder_Stop();
    M_Teardown();
}

TEST(a_script_that_runs_past_its_end_fails_the_load)
{
    const STAGE_INSTR script[] = {
        { -1, STAGE_OP_KEYFRAME, { 0.0f, 0.0f, 0.0f } },
        { 0, STAGE_OP_FOG, { 0.0f, 0.0f, 0.0f } },
    };
    CHECK(!Result_Ignore(M_Setup("past_end", script, 2)));
    CHECK(g_Stage->data.script == nullptr);
    M_Teardown();
}

TEST(a_jump_out_of_the_script_fails_the_load)
{
    const STAGE_INSTR script[] = {
        { 0, STAGE_OP_JUMP, { M_Bits(2), M_Bits(0), 0.0f } },
        { -1, STAGE_OP_KEYFRAME, { 0.0f, 0.0f, 0.0f } },
    };
    CHECK(!Result_Ignore(M_Setup("bad_jump", script, 2)));
    M_Teardown();
}

// Returns the folder of the retail data that $TH08_DATA names, or skips
// the test when it is unset.
static const char *M_GetRetailDir(void)
{
    const char *const dir = getenv("TH08_DATA");
    if (dir == nullptr || dir[0] == '\0') {
        TEST_SKIP("TH08_DATA names no folder of th08 1.00d");
    }
    return dir;
}

// The slots that the retail test loads, and the first sprite of each.
static const int32_t m_Slots[] = { 1, 6, 4, 9, 0 };
static const int32_t m_Bases[] = {
    0, EFFECT_FIRST_SCRIPT, 0x400, EFFECT_STAGE_FIRST_SCRIPT, 0x700,
};

// Counts the sprites that slot holds and returns the last one's number.
static int32_t M_LastSprite(const int32_t slot, int32_t *const count)
{
    int32_t last = -1;
    *count = 0;
    for (int32_t i = 0; i < ANM_SPRITE_COUNT; i++) {
        if (Anm_GetSpriteEntry(i)->slot == slot) {
            last = i;
            (*count)++;
        }
    }
    return last;
}

// Loads every stage's data file and ANM and runs the stage for 600
// updates, in play and in spell card practice. Each ANM's sprites must end
// before the next ANM's first sprite.
TEST(every_retail_stage_loads_and_runs)
{
    const char *const dir = M_GetRetailDir();
    CHECK(Result_Log(NullHost_OpenFiles(dir, nullptr), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Data_Mount(), LOG_LEVEL_ERROR));
    GfxRecorder_Start();
    for (int32_t practice = 0; practice < 2; practice++) {
        for (int32_t stage = 0; stage < STAGE_COUNT; stage++) {
            Anm_Init(&g_HeapAllocator);
            CHECK(Result_Log(Anm_Load(1, "ascii.anm", 0), LOG_LEVEL_ERROR));
            CHECK(Result_Log(Anm_Load(0, "text.anm", 0x700), LOG_LEVEL_ERROR));
            const RESULT etama = Anm_Load(6, "etama.anm", EFFECT_FIRST_SCRIPT);
            CHECK(Result_Log(etama, LOG_LEVEL_ERROR));
            Chain_Init();
            Session_Reset();
            Session_SetStage(stage);
            if (practice != 0) {
                Session_SetSpellCardPractice(0);
            }
            Playfield_Reset();
            Playfield_Update();
            GameTime_Resume();
            CHECK(Result_Log(EffectPool_Register(), LOG_LEVEL_ERROR));
            CHECK(Result_Log(Stage_Register(), LOG_LEVEL_ERROR));
            printf(
                "stage %d%s: %d objects, %d instructions\n", stage,
                practice != 0 ? " practice" : "", g_Stage->data.object_count,
                g_Stage->data.script_count);
            for (int32_t i = 0; i < 5; i++) {
                int32_t count = 0;
                const int32_t last = M_LastSprite(m_Slots[i], &count);
                printf(
                    "  slot %d: %d sprites, 0x%x to 0x%x\n", m_Slots[i], count,
                    m_Bases[i], last);
                if (i < 4) {
                    CHECK(last < m_Bases[i + 1]);
                }
            }
            for (int32_t frame = 0; frame < 600; frame++) {
                Chain_RunCalc();
                if (frame % 60 == 0) {
                    M_Draw();
                }
            }
            Chain_Shutdown();
            Anm_Shutdown();
        }
    }
    GfxRecorder_Stop();
    NullHost_CloseFiles();
}

// Draws, in a tick of its own, quad 1 through view 1 with its camera at x,
// after starting the stage again when restart is set.
static void M_DrawCamera(const float x, const bool restart)
{
    Gfx_BeginTick((GFX_COLOR) {});
    if (restart) {
        Stage_Remove();
        CHECK(Result_Log(Stage_Register(), LOG_LEVEL_ERROR));
    }
    GFX_VIEW view = GfxView_GetScreen();
    view.id = 1;
    view.view.m[3][0] = x;
    Gfx_SetView(&view);
    const GFX_STATE state = {};
    const GFX_VERTEX vertices[4] = {};
    Gfx_DrawQuad(&state, nullptr, vertices, 1);
    Gfx_EndTick();
}

TEST(a_stage_start_keeps_the_views_from_blending_for_a_tick)
{
    CHECK(Result_Log(M_Setup("restart", m_Keyframes, 3), LOG_LEVEL_ERROR));
    GfxRecorder_Start();
    M_DrawCamera(0.0f, false);
    M_DrawCamera(4.0f, true);
    CHECK(GfxRecorder_BlendView(0.5f, 0)->view.m[3][0] == 4.0f);
    M_DrawCamera(8.0f, false);
    CHECK(GfxRecorder_BlendView(0.5f, 0)->view.m[3][0] == 6.0f);
    GfxRecorder_Stop();
    M_Teardown();
}
