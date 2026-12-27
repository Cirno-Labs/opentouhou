#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th095/th095_anm_builder.h"
#include "tests/th095/th095_data.h"
#include "th095/anm.h"
#include "th095/game_time.h"

#include "core/base/color.h"
#include "core/base/memory.h"
#include "stg/random.h"

#include <string.h>

#define M_SLOT 2

static const TH095_DATA_FILE m_Version = { "th095_0102a.ver", "0102a" };

static ANM_BUILDER m_Builder;
static ANM_BUILDER_ANM *m_Anm;
static char *m_Directory;

static void M_Begin(void)
{
    AnmBuilder_Init(&m_Builder);
    m_Anm = AnmBuilder_Add(&m_Builder, 256, 128, "@");
    AnmBuilder_AddSprite(m_Anm, 0, 16.0f, 32.0f, 48.0f, 64.0f);
}

static int32_t M_Instr(
    const int32_t script, const int16_t opcode, const int16_t time,
    const uint16_t mask, const uint32_t a, const uint32_t b, const uint32_t c,
    const uint32_t d, const uint32_t e)
{
    const uint32_t args[5] = { a, b, c, d, e };
    return AnmBuilder_Instr(m_Anm, script, opcode, time, mask, args, 5);
}

static uint32_t M_F(const float f)
{
    uint32_t u = 0;
    memcpy(&u, &f, sizeof(u));
    return u;
}

static void M_Load(const char *const case_name)
{
    m_Directory = TestDir_Prepare(case_name);
    Th095Data_WriteArchive(m_Directory, &m_Version, 1);
    AnmBuilder_WriteFile(&m_Builder, m_Directory, "test.anm");
    CHECK(Result_Log(Th095Data_Mount(m_Directory), LOG_LEVEL_ERROR));
    GameTime_Resume();
    Random_Seed(4);
    Anm_Init(&g_HeapAllocator);
    Anm_EffectRandomSeed(7);
    CHECK(Result_Log(Anm_Load(M_SLOT, "test.anm"), LOG_LEVEL_ERROR));
}

static void M_End(void)
{
    Anm_Shutdown();
    Th095Data_Unmount();
    Mem_Free(m_Directory);
}

TEST(a_script_runs_its_first_frame_at_once_and_hides_at_its_end)
{
    M_Begin();
    const int32_t s = AnmBuilder_BeginScript(m_Anm, 0);
    M_Instr(s, 3, 0, 0, 0, 0, 0, 0, 0);
    M_Instr(s, 48, 0, 0, M_F(10.0f), M_F(20.0f), 0, 0, 0);
    M_Instr(s, 1, 3, 0, 0, 0, 0, 0, 0);
    AnmBuilder_End(m_Anm, s);
    M_Load("first_frame");
    ANM_VM vm = {};
    Anm_StartScript(&vm, M_SLOT, 0);
    CHECK(vm.visible);
    CHECK(vm.pos.x == 10.0f);
    CHECK_EQ_INT(vm.sprite, 0);
    CHECK(!Anm_Step(&vm));
    CHECK(!Anm_Step(&vm));
    CHECK(Anm_Step(&vm));
    CHECK(!vm.visible);
    M_End();
}

TEST(a_script_that_reaches_the_image_without_its_end_ends_there)
{
    static const uint8_t pixels[2 * 2 * 4] = {};
    M_Begin();
    AnmBuilder_SetImage(m_Anm, 1, 2, 2, pixels, sizeof(pixels));
    const int32_t s = AnmBuilder_BeginScript(m_Anm, 0);
    M_Instr(s, 3, 0, 0, 0, 0, 0, 0, 0);
    M_Instr(s, 1, 2, 0, 0, 0, 0, 0, 0);
    M_Load("no_end");
    const ANM_SCRIPT *const script = &Anm_GetFile(M_SLOT)->scripts[0];
    CHECK_EQ_INT(script->count, 3);
    CHECK_EQ_INT(script->instrs[2].opcode, -1);
    M_End();
}

TEST(an_image_wider_than_its_entry_widens_the_texture_and_sprites)
{
    static uint8_t pixels[512 * 2 * 2];
    M_Begin();
    AnmBuilder_SetImage(m_Anm, 3, 512, 2, pixels, sizeof(pixels));
    M_Load("wide_image");
    const ANM_SPRITE *const sprite = &Anm_GetFile(M_SLOT)->sprites[0];
    CHECK(sprite->texture_width == 512.0f);
    CHECK(sprite->x0 == 32.0f);
    CHECK(sprite->x1 == 128.0f);
    CHECK(sprite->width == 48.0f);
    M_End();
}

TEST(an_image_smaller_than_its_entry_sizes_the_texture)
{
    static uint8_t pixels[128 * 64 * 2];
    M_Begin();
    AnmBuilder_SetImage(m_Anm, 3, 128, 64, pixels, sizeof(pixels));
    M_Load("small_image");
    const ANM_SPRITE *const sprite = &Anm_GetFile(M_SLOT)->sprites[0];
    CHECK(sprite->texture_width == 128.0f);
    CHECK(sprite->texture_height == 64.0f);
    CHECK(sprite->x0 == 8.0f);
    CHECK(sprite->x1 == 32.0f);
    CHECK(sprite->u0 == 0.0625f);
    CHECK(sprite->u1 == 0.25f);
    CHECK(sprite->width == 48.0f);
    M_End();
}

TEST(wait_holds_the_script_for_its_frames)
{
    M_Begin();
    const int32_t s = AnmBuilder_BeginScript(m_Anm, 0);
    M_Instr(s, 75, 0, 0, 2, 0, 0, 0, 0);
    M_Instr(s, 51, 0, 0, 77, 0, 0, 0, 0);
    AnmBuilder_End(m_Anm, s);
    M_Load("wait");
    ANM_VM vm = {};
    Anm_StartScript(&vm, M_SLOT, 0);
    CHECK_EQ_INT(vm.color >> 24, 0xff);
    Anm_Step(&vm);
    CHECK_EQ_INT(vm.color >> 24, 0xff);
    Anm_Step(&vm);
    CHECK_EQ_INT(vm.color >> 24, 77);
    M_End();
}

TEST(an_interrupt_jumps_to_its_label_and_return_goes_back)
{
    M_Begin();
    const int32_t s = AnmBuilder_BeginScript(m_Anm, 0);
    M_Instr(s, 63, 0, 0, 0, 0, 0, 0, 0);
    M_Instr(s, 64, 0, 0, 5, 0, 0, 0, 0);
    M_Instr(s, 51, 0, 0, 33, 0, 0, 0, 0);
    M_Instr(s, 81, 0, 0, 0, 0, 0, 0, 0);
    AnmBuilder_End(m_Anm, s);
    M_Load("interrupt");
    ANM_VM vm = {};
    Anm_StartScript(&vm, M_SLOT, 0);
    CHECK(vm.stopped);
    vm.pending_interrupt = 5;
    Anm_Step(&vm);
    CHECK_EQ_INT(vm.color >> 24, 33);
    CHECK(vm.stopped);
    CHECK_EQ_INT(vm.pc, 0);
    M_End();
}

TEST(an_ease_reaches_its_goal_at_its_end)
{
    M_Begin();
    const int32_t s = AnmBuilder_BeginScript(m_Anm, 0);
    M_Instr(s, 56, 0, 0, 4, 0, M_F(40.0f), M_F(8.0f), 0);
    M_Instr(s, 63, 0, 0, 0, 0, 0, 0, 0);
    AnmBuilder_End(m_Anm, s);
    M_Load("ease");
    ANM_VM vm = {};
    Anm_StartScript(&vm, M_SLOT, 0);
    CHECK(vm.pos.x == 10.0f);
    Anm_Step(&vm);
    Anm_Step(&vm);
    Anm_Step(&vm);
    CHECK(vm.pos.x == 40.0f);
    CHECK(vm.pos.y == 8.0f);
    CHECK_EQ_INT(vm.interp_end[ANM_INTERP_POS].current, 0);
    M_End();
}

TEST(opcode_87_moves_random_draws_to_the_anm_generator)
{
    M_Begin();
    const int32_t s = AnmBuilder_BeginScript(m_Anm, 0);
    M_Instr(s, 41, 0, 0, M_F(10004.0f), M_F(1.0f), 0, 0, 0);
    M_Instr(s, 87, 0, 0, 1, 0, 0, 0, 0);
    M_Instr(s, 41, 0, 0, M_F(10005.0f), M_F(1.0f), 0, 0, 0);
    M_Instr(s, 63, 0, 0, 0, 0, 0, 0, 0);
    AnmBuilder_End(m_Anm, s);
    M_Load("random");
    ANM_VM vm = {};
    Anm_StartScript(&vm, M_SLOT, 0);
    CHECK_EQ_INT(g_Random->generated, 2);
    CHECK_EQ_INT(g_EffectRandom->generated, 2);
    M_End();
}

TEST(a_spawn_takes_its_offset_after_its_first_frame)
{
    M_Begin();
    const int32_t s = AnmBuilder_BeginScript(m_Anm, 0);
    M_Instr(s, 83, 0, 0, 0, 0, 0, 0, 0);
    M_Instr(s, 63, 0, 0, 0, 0, 0, 0, 0);
    AnmBuilder_End(m_Anm, s);
    M_Load("spawn_at");
    const ANM_ID id = Anm_SpawnAt(M_SLOT, 0, (VEC3) { 5.0f, 6.0f, 0.0f });
    const ANM_VM *const vm = Anm_Find(id);
    CHECK(vm->pos.x == 0.0f);
    CHECK(vm->pos_offset.x == 5.0f);
    M_End();
}

TEST(update_lists_vms_by_layer_and_removes_ended_ones)
{
    M_Begin();
    const int32_t a = AnmBuilder_BeginScript(m_Anm, 0);
    M_Instr(a, 68, 0, 0, 3, 0, 0, 0, 0);
    M_Instr(a, 63, 0, 0, 0, 0, 0, 0, 0);
    AnmBuilder_End(m_Anm, a);
    const int32_t b = AnmBuilder_BeginScript(m_Anm, 1);
    M_Instr(b, 1, 1, 0, 0, 0, 0, 0, 0);
    AnmBuilder_End(m_Anm, b);
    M_Load("layers");
    const ANM_ID first = Anm_Spawn(M_SLOT, 0);
    ANM_ID second = Anm_Spawn(M_SLOT, 0);
    const ANM_ID ending = Anm_Spawn(M_SLOT, 1);
    Anm_Update();
    CHECK(Anm_GetLayer(3) == Anm_Find(first));
    CHECK(Anm_GetLayer(3)->next_in_layer == Anm_Find(second));
    CHECK(Anm_Find(ending) == nullptr);
    Anm_Remove(&second);
    CHECK_EQ_INT(second, 0);
    Anm_Update();
    CHECK(Anm_GetLayer(3)->next_in_layer == nullptr);
    M_End();
}

TEST(a_photo_hold_steps_and_removes_only_the_vms_that_ignore_it)
{
    M_Begin();
    const int32_t a = AnmBuilder_BeginScript(m_Anm, 0);
    M_Instr(a, 68, 0, 0, 3, 0, 0, 0, 0);
    M_Instr(a, 1, 1, 0, 0, 0, 0, 0, 0);
    AnmBuilder_End(m_Anm, a);
    const int32_t b = AnmBuilder_BeginScript(m_Anm, 1);
    M_Instr(b, 85, 0, 0, 1, 0, 0, 0, 0);
    M_Instr(b, 1, 1, 0, 0, 0, 0, 0, 0);
    AnmBuilder_End(m_Anm, b);
    M_Load("photo_hold");
    const ANM_ID held = Anm_Spawn(M_SLOT, 0);
    ANM_ID removed = Anm_Spawn(M_SLOT, 0);
    const ANM_ID ignoring = Anm_Spawn(M_SLOT, 1);
    Anm_Remove(&removed);
    Anm_SetPhotoHold(true);
    CHECK(Anm_IsPhotoHeld());
    Anm_Update();
    CHECK(Anm_GetLayer(3) == Anm_Find(held));
    CHECK(Anm_GetLayer(3)->next_in_layer != nullptr);
    CHECK(Anm_Find(ignoring) == nullptr);
    Anm_SetPhotoHold(false);
    CHECK(!Anm_IsPhotoHeld());
    Anm_Update();
    CHECK(Anm_GetLayer(3) == nullptr);
    CHECK(Anm_Find(held) == nullptr);
    M_End();
}

TEST(a_photo_transition_holds_the_vms_as_a_photo_hold_does)
{
    M_Begin();
    const int32_t a = AnmBuilder_BeginScript(m_Anm, 0);
    M_Instr(a, 68, 0, 0, 3, 0, 0, 0, 0);
    M_Instr(a, 1, 1, 0, 0, 0, 0, 0, 0);
    AnmBuilder_End(m_Anm, a);
    const int32_t b = AnmBuilder_BeginScript(m_Anm, 1);
    M_Instr(b, 85, 0, 0, 1, 0, 0, 0, 0);
    M_Instr(b, 1, 1, 0, 0, 0, 0, 0, 0);
    AnmBuilder_End(m_Anm, b);
    M_Load("photo_transition");
    const ANM_ID held = Anm_Spawn(M_SLOT, 0);
    ANM_ID removed = Anm_Spawn(M_SLOT, 0);
    const ANM_ID ignoring = Anm_Spawn(M_SLOT, 1);
    Anm_Remove(&removed);
    Anm_SetPhotoTransition(true);
    CHECK(Anm_IsPhotoTransition());
    Anm_Update();
    CHECK(Anm_GetLayer(3) == Anm_Find(held));
    CHECK(Anm_GetLayer(3)->next_in_layer != nullptr);
    CHECK(Anm_Find(ignoring) == nullptr);
    Anm_SetPhotoTransition(false);
    CHECK(!Anm_IsPhotoTransition());
    Anm_Update();
    CHECK(Anm_GetLayer(3) == nullptr);
    CHECK(Anm_Find(held) == nullptr);
    M_End();
}
