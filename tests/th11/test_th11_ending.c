#include "tests/gfx_recorder.h"
#include "tests/host_fake.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/test_fonts.h"
#include "tests/th11/th11_anm_builder.h"
#include "tests/th11/th11_data.h"
#include "tests/th11/th11_loading.h"
#include "th11/anm.h"
#include "th11/ascii.h"
#include "th11/buttons.h"
#include "th11/chain.h"
#include "th11/game_time.h"
#include "th11/menu.h"
#include "th11/progress.h"
#include "th11/random.h"
#include "th11/render.h"
#include "th11/scene.h"
#include "th11/scenes/ending.h"
#include "th11/scenes/title.h"
#include "th11/screen_effect.h"
#include "th11/session.h"
#include "th11/settings.h"
#include "th11/sound.h"

#include "core/base/cp932.h"
#include "core/base/hook.h"
#include "core/base/memory.h"
#include "core/host.h"
#include "core/io/file.h"
#include "core/text/font_registry.h"
#include "core/vfs.h"

#include <stdlib.h>
#include <string.h>

#define M_ENDING_COUNT 12
#define M_HEADER 12
#define M_TEXT_FIRST 0x44
#define M_LINE_COUNT 5

typedef struct {
    uint8_t bytes[8192];
    size_t size;
} M_MSG;

static M_MSG m_Msg;
static char *m_Directory;
static SCENE_FLOW m_Flow;
static bool m_Active;
static bool m_RunTitle;
static bool m_FontsInitialized;
static int32_t m_Terminals;
static SCENE m_Target;
static SCENE_EVENT m_Event;
static int32_t m_Passes;
static int32_t m_Hidden;
static int32_t m_Shown;

static void M_U32(uint8_t *const data, const uint32_t value)
{
    for (size_t i = 0; i < 4; i++) {
        data[i] = (uint8_t)(value >> (i * 8));
    }
}

static void M_NewScript(void)
{
    memset(&m_Msg, 0, sizeof(m_Msg));
    M_U32(m_Msg.bytes, 1);
    M_U32(m_Msg.bytes + 4, M_HEADER);
    m_Msg.size = M_HEADER;
}

static void M_Instr(
    const uint16_t time, const uint8_t opcode, const void *const payload,
    const uint8_t size)
{
    CHECK(m_Msg.size + 4 + size <= sizeof(m_Msg.bytes));
    uint8_t *const out = m_Msg.bytes + m_Msg.size;
    out[0] = (uint8_t)time;
    out[1] = (uint8_t)(time >> 8);
    out[2] = opcode;
    out[3] = size;
    if (size != 0) {
        memcpy(out + 4, payload, size);
    }
    m_Msg.size += 4 + size;
}

static void M_Op(const uint16_t time, const uint8_t opcode)
{
    M_Instr(time, opcode, nullptr, 0);
}

static void M_Value(
    const uint16_t time, const uint8_t opcode, const int32_t value)
{
    uint8_t bytes[4];
    M_U32(bytes, (uint32_t)value);
    M_Instr(time, opcode, bytes, sizeof(bytes));
}

static void M_Text(
    const uint16_t time, const uint8_t opcode, const int32_t slot,
    const char *const text)
{
    char *bytes = nullptr;
    CHECK(Result_Ignore(Cp932_Encode(text, strlen(text), &bytes)));
    const size_t size = strlen(bytes) + 1;
    const size_t prefix = opcode == ENDING_OP_LOAD_ANM ? 4 : 0;
    uint8_t payload[255];
    CHECK(size + prefix <= sizeof(payload));
    M_U32(payload, (uint32_t)slot);
    uint8_t key = 0x77;
    uint8_t step = 7;
    for (size_t i = 0; i < size; i++) {
        payload[prefix + i] = (uint8_t)bytes[i];
        if (opcode == ENDING_OP_TEXT) {
            payload[i] ^= key;
        }
        key = (uint8_t)(key + step);
        step = (uint8_t)(step + 0x10);
    }
    Mem_Free(bytes);
    M_Instr(time, opcode, payload, (uint8_t)(size + prefix));
}

static void M_Sprite(
    const uint16_t time, const uint8_t opcode, const int32_t id,
    const int32_t slot, const int32_t script)
{
    uint8_t args[12];
    M_U32(args, (uint32_t)id);
    M_U32(args + 4, (uint32_t)slot);
    M_U32(args + 8, (uint32_t)script);
    M_Instr(time, opcode, args, sizeof(args));
}

static void M_Write(const char *const path)
{
    Th11Data_WriteFile(m_Directory, path, m_Msg.bytes, m_Msg.size);
}

static void M_WriteAnm(const char *const path, const bool text)
{
    ANM_BUILDER *const builder = Mem_Alloc(sizeof(*builder));
    AnmBuilder_Init(builder);
    ANM_BUILDER_ANM *const anm = AnmBuilder_Add(builder, 512, 128, "@");
    for (int32_t i = 0; i < M_LINE_COUNT; i++) {
        AnmBuilder_AddSprite(anm, i, 0, (float)(i * 20), 512, 20);
    }
    const int32_t count = text ? M_TEXT_FIRST + M_LINE_COUNT : 4;
    for (int32_t i = 0; i < count; i++) {
        const int32_t script = AnmBuilder_BeginScript(anm, i);
        const uint32_t sprite =
            text && i >= M_TEXT_FIRST ? (uint32_t)(i - M_TEXT_FIRST) : 0;
        AnmBuilder_Instr(anm, script, 3, 0, 0, &sprite, 1);
        const uint32_t position[] = { 0x43a00000, 0x43480000, 0 };
        AnmBuilder_Instr(anm, script, 48, 0, 0, position, 3);
        AnmBuilder_Instr(anm, script, 63, 0, 0, nullptr, 0);
        for (uint32_t event = 2; event <= 3; event++) {
            AnmBuilder_Instr(anm, script, 64, 0, 0, &event, 1);
            AnmBuilder_Instr(anm, script, 63, 0, 0, nullptr, 0);
        }
        const uint32_t end = 1;
        AnmBuilder_Instr(anm, script, 64, 0, 0, &end, 1);
        AnmBuilder_Instr(anm, script, 1, 0, 0, nullptr, 0);
        AnmBuilder_End(anm, script);
    }
    AnmBuilder_WriteFile(builder, m_Directory, path);
    Mem_Free(builder);
}

static RESULT M_BeginScene(const SCENE scene, const SCENE from)
{
    if (scene == SCENE_ENDING) {
        m_Active = true;
        return SceneStrategy_Begin(&g_SceneEnding, from);
    }
    if (m_RunTitle && scene == SCENE_TITLE) {
        m_Active = true;
        return SceneStrategy_Begin(&g_SceneTitle, from);
    }
    m_Terminals++;
    m_Target = scene;
    m_Event = g_SceneStack->event;
    return OK;
}

static void M_EndScene(const SCENE next)
{
    if (m_Active) {
        SceneStrategy_End(next);
        m_Active = false;
    }
}

static void M_CalcEnd(void *const arg, void *const data)
{
    m_Passes++;
}

static void M_ShutdownFonts(void)
{
    Anm_ShutdownText();
    FontRegistry_Reset(false);
}

static void M_InitFonts(void)
{
    if (!m_FontsInitialized) {
        TestFonts_UseBuiltin();
        CHECK(Result_Ignore(Anm_InitText("IPAGothic")));
        CHECK_EQ_INT(atexit(M_ShutdownFonts), 0);
        m_FontsInitialized = true;
    }
}

static void M_InitOwners(void)
{
    GfxRecorder_Start();
    FakeHost_Reset();
    M_InitFonts();
    Chain_Init();
    Anm_Init(&g_HeapAllocator);
    Settings_Reset();
    Session_Reset();
    Progress_Reset();
    Sound_Reset();
    GameTime_Resume();
    Anm_ResetText();
    Random_Seed(123);
    Random_SeedEffects(456);
    Render_Reset();
    ScreenEffect_Freeze(false);
    ScreenEffect_SetGameState(false, false, false);
    CHECK(Result_Ignore(Render_Register()));
    CHECK(Result_Ignore(Ascii_Register()));
    CHECK(Result_Ignore(Anm_Load(0, "text.anm")));
    const BUTTONS_SAMPLE input = {};
    Buttons_Latch(&input);
    Buttons_Update();
    Buttons_Update();
    CHECK(Result_Ignore(SceneStrategy_InitAll(nullptr, 0)));
    m_Active = false;
    m_RunTitle = false;
    m_Terminals = 0;
    m_Passes = 0;
    m_Target = SCENE_NONE;
    m_Event = (SCENE_EVENT)-1;
    m_Flow = g_SceneFlow;
    m_Flow.first = SCENE_ENDING;
    m_Flow.begin_scene = M_BeginScene;
    m_Flow.end_scene = M_EndScene;
    Scene_Init(&m_Flow, &g_HeapAllocator);
    CHECK(Result_Ignore(
        Hook_Subscribe(CHAIN_EVENT_CALC_END, M_CalcEnd, nullptr)));
}

static void M_Setup(void)
{
    m_Directory = TestDir_Prepare("ending");
    Th11Loading_WriteFiles(m_Directory);
    M_WriteAnm("text.anm", true);
    M_WriteAnm("ending_a.anm", false);
    M_WriteAnm("ending_b.anm", false);
    const TH11_DATA_FILE version = { "th11_0100a.ver", "0100a" };
    Th11Data_WriteArchive(m_Directory, &version, 1);
    CHECK(Result_Ignore(Th11Data_Mount(m_Directory)));
    CHECK(Result_Ignore(
        Vfs_MountDir(Host_GetFiles(), "", m_Directory, 100, true)));
    M_InitOwners();
    M_NewScript();
}

static void M_Teardown(void)
{
    if (m_Active) {
        M_EndScene(SCENE_NONE);
    }
    Hook_Unsubscribe(CHAIN_EVENT_CALC_END, M_CalcEnd, nullptr);
    Chain_Shutdown();
    Render_Shutdown();
    Anm_Shutdown();
    Th11Data_Unmount();
    GfxRecorder_Stop();
    Mem_Free(m_Directory);
    m_Directory = nullptr;
}

static void M_Start(void)
{
    M_Write("e06.msg");
    CHECK_EQ_INT(Scene_Apply(), SCENE_APPLY_SWITCHED);
    CHECK(Scene_IsOpen(SCENE_ENDING));
    CHECK_EQ_INT(g_SceneEnding.calc_priority, 28);
    CHECK(g_SceneEnding.draw == nullptr);
    CHECK(g_AsciiText->hides_frame_rate);
}

static void M_Tick(const uint32_t word, const bool draw)
{
    const BUTTONS_SAMPLE input = Buttons_DecodeWord(word);
    Buttons_Latch(&input);
    Buttons_Update();
    Sound_Reset();
    Gfx_BeginTick((GFX_COLOR) {});
    CHECK_EQ_INT(Chain_RunCalc(), CHAIN_RUN_CONTINUE);
    if (draw) {
        Chain_RunDraw();
    }
    Gfx_EndTick();
}

static void M_Frames(const int32_t count, const uint32_t word)
{
    for (int32_t i = 0; i < count; i++) {
        M_Tick(word, false);
    }
}

static ANM_VM *M_Find(const int32_t slot, const int32_t script)
{
    for (ANM_VM *vm = Anm_GetLayer(22); vm != nullptr; vm = vm->next_in_layer) {
        if (vm->script_file == slot && vm->script_index == script) {
            return vm;
        }
    }
    return nullptr;
}

static void M_ExpectText(
    const int32_t line, const char *const text, const uint32_t color)
{
    ANM_VM *const vm = M_Find(0, M_TEXT_FIRST + line);
    CHECK(vm != nullptr && vm->sprite_data != nullptr);
    if (vm == nullptr || vm->sprite_data == nullptr) {
        return;
    }
    CHECK(vm->plain_text);
    CHECK_EQ_INT(vm->font_width, 16);
    CHECK_EQ_INT(vm->font_height, 16);
    const IMAGE *const image =
        GfxRecorder_TextureImage(Anm_GetTexture(vm->sprite_data->texture));
    CHECK(image != nullptr);
    const size_t size = (size_t)image->width * image->height * 4;
    uint8_t *const pixels = Mem_Alloc(size);
    memcpy(pixels, image->pixels, size);
    CHECK(Result_Ignore(Anm_RenderText(
        vm, ANM_TEXT_LEFT, 0, color, 0, ANM_TEXT_GOTHIC, 0, text)));
    CHECK(memcmp(pixels, image->pixels, size) == 0);
    Mem_Free(pixels);
}

static void M_ExpectTerminal(const SCENE target, const SCENE_EVENT event)
{
    CHECK(Scene_IsSwitching());
    CHECK_EQ_INT(Scene_Apply(), SCENE_APPLY_SWITCHED);
    CHECK_EQ_INT(m_Terminals, 1);
    CHECK_EQ_INT(m_Target, target);
    CHECK_EQ_INT(m_Event, event);
    CHECK(!g_AsciiText->hides_frame_rate);
    g_SceneEnding.update();
    CHECK(!Scene_IsSwitching());
    CHECK_EQ_INT(m_Terminals, 1);
}

TEST(scene_begin_decodes_utf8_text_and_paths_and_preserves_noop_payloads)
{
    M_Setup();
    M_WriteAnm("試験.anm", false);
    M_Op(0, ENDING_OP_NOP_1);
    M_Op(0, ENDING_OP_NOP_2);
    const uint8_t unknown[] = { 0xff, 0xaa, 0x55 };
    M_Instr(0, 255, unknown, sizeof(unknown));
    M_Value(0, ENDING_OP_TEXT_COLOR, 0x123456);
    M_Text(0, ENDING_OP_TEXT, 0, "試験@一行");
    M_Text(0, ENDING_OP_LOAD_ANM, 3, "試験.anm");
    M_Sprite(0, ENDING_OP_SPRITE, 15, 3, 2);
    M_Text(0, ENDING_OP_MUSIC, 0, "bgm/試験.wav");
    M_Op(1, ENDING_OP_END);
    M_Start();
    M_Tick(0, true);
    M_ExpectText(0, "試験@一行", 0x123456);
    CHECK(Anm_GetFile(31) != nullptr);
    M_Tick(0, true);
    CHECK_EQ_INT(g_SoundEvents->command_count, 1);
    CHECK_EQ_STR(g_SoundEvents->commands[0].path, "bgm/試験.wav");
    M_Tick(0, true);
    CHECK(M_Find(31, 2) != nullptr);
    M_ExpectTerminal(SCENE_TITLE, SCENE_EVENT_ENTER_NAME);
    M_Teardown();
}

static void M_ExpectInvalid(const size_t size)
{
    Th11Data_WriteFile(m_Directory, "e06.msg", m_Msg.bytes, size);
    CHECK(!Result_Ignore(SceneStrategy_Begin(&g_SceneEnding, SCENE_GAMEPLAY)));
    CHECK(!g_AsciiText->hides_frame_rate);
    SceneStrategy_End(SCENE_NONE);
    Anm_UpdatePrimary();
    for (int32_t line = 0; line < M_LINE_COUNT; line++) {
        CHECK(M_Find(0, M_TEXT_FIRST + line) == nullptr);
    }
    for (int32_t slot = 28; slot < 32; slot++) {
        CHECK(Anm_GetFile(slot) == nullptr);
    }
}

TEST(scene_begin_rejects_truncated_headers_tables_and_offsets)
{
    M_Setup();
    M_Op(0, ENDING_OP_END);
    for (size_t size = 0; size < m_Msg.size; size++) {
        M_ExpectInvalid(size);
    }
    const uint32_t invalid_counts[] = { 0, 2, UINT32_MAX };
    for (size_t i = 0; i < ARRAY_SIZE(invalid_counts); i++) {
        M_U32(m_Msg.bytes, invalid_counts[i]);
        M_ExpectInvalid(m_Msg.size);
    }
    M_U32(m_Msg.bytes, 1);
    const uint32_t invalid_offsets[] = { 0, 4, 8, 11, 16, UINT32_MAX };
    for (size_t i = 0; i < ARRAY_SIZE(invalid_offsets); i++) {
        M_U32(m_Msg.bytes + 4, invalid_offsets[i]);
        M_ExpectInvalid(m_Msg.size);
    }
    M_NewScript();
    M_U32(m_Msg.bytes, 2);
    M_U32(m_Msg.bytes + 4, 20);
    M_U32(m_Msg.bytes + 12, 19);
    m_Msg.size = 20;
    M_Op(0, ENDING_OP_END);
    M_ExpectInvalid(m_Msg.size);
    M_U32(m_Msg.bytes + 12, 20);
    M_Write("e06.msg");
    CHECK_EQ_INT(Scene_Apply(), SCENE_APPLY_SWITCHED);
    M_Tick(0, true);
    M_ExpectTerminal(SCENE_TITLE, SCENE_EVENT_ENTER_NAME);
    M_Teardown();
}

TEST(scene_begin_rejects_short_payloads_and_unterminated_or_invalid_cp932)
{
    M_Setup();
    const uint8_t opcodes[] = { 3, 5, 6, 7, 8, 9, 10, 12, 13, 14, 15, 16, 17 };
    const uint8_t sizes[] = { 1, 4, 4, 5, 12, 4, 1, 1, 4, 4, 12, 12, 12 };
    uint8_t bytes[12] = {};
    for (size_t i = 0; i < ARRAY_SIZE(opcodes); i++) {
        for (uint8_t size = 0; size < sizes[i]; size++) {
            M_NewScript();
            M_Instr(0, opcodes[i], bytes, size);
            M_Op(0, ENDING_OP_END);
            M_ExpectInvalid(m_Msg.size);
        }
    }
    const uint8_t texts[] = {
        ENDING_OP_TEXT,
        ENDING_OP_LOAD_ANM,
        ENDING_OP_MUSIC,
        ENDING_OP_NEXT_SCRIPT,
    };
    for (size_t i = 0; i < ARRAY_SIZE(texts); i++) {
        M_NewScript();
        const uint8_t bad[] = { 0, 0, 0, 0, 'x' };
        M_Instr(
            0, texts[i], bad + (texts[i] == ENDING_OP_LOAD_ANM ? 0 : 4),
            texts[i] == ENDING_OP_LOAD_ANM ? 5 : 1);
        M_Op(0, ENDING_OP_END);
        M_ExpectInvalid(m_Msg.size);
        M_NewScript();
        const uint8_t plain[] = { 0x81, 0 };
        const uint8_t encrypted[] = { 0x81 ^ 0x77, 0x7e };
        uint8_t payload[6] = {};
        const size_t offset = texts[i] == ENDING_OP_LOAD_ANM ? 4 : 0;
        memcpy(
            payload + offset, texts[i] == ENDING_OP_TEXT ? encrypted : plain,
            2);
        M_Instr(0, texts[i], payload, (uint8_t)(offset + 2));
        M_Op(0, ENDING_OP_END);
        M_ExpectInvalid(m_Msg.size);
    }
    M_NewScript();
    M_Op(0, ENDING_OP_END);
    m_Msg.bytes[M_HEADER + 3] = 255;
    M_ExpectInvalid(m_Msg.size);
    M_Teardown();
}

TEST(scene_begin_checks_all_sprite_and_file_indices)
{
    M_Setup();
    for (uint8_t opcode = ENDING_OP_SPRITE; opcode <= ENDING_OP_SPRITE_LUNATIC;
         opcode++) {
        if (opcode != ENDING_OP_SPRITE && opcode < ENDING_OP_SPRITE_NORMAL) {
            continue;
        }
        const int32_t ids[] = { -1, 16 };
        const int32_t slots[] = { -1, 4 };
        for (size_t i = 0; i < ARRAY_SIZE(ids); i++) {
            M_NewScript();
            M_Sprite(0, opcode, ids[i], 0, 0);
            M_Op(0, ENDING_OP_END);
            M_ExpectInvalid(m_Msg.size);
            M_NewScript();
            M_Sprite(0, opcode, 0, slots[i], 0);
            M_Op(0, ENDING_OP_END);
            M_ExpectInvalid(m_Msg.size);
        }
    }
    for (int32_t slot = -1; slot <= 4; slot += 5) {
        M_NewScript();
        M_Text(0, ENDING_OP_LOAD_ANM, slot, "test.anm");
        M_Op(0, ENDING_OP_END);
        M_ExpectInvalid(m_Msg.size);
    }
    M_Teardown();
}

static void M_CheckRoute(const int32_t number, const int32_t difficulty)
{
    M_Setup();
    for (int32_t route = 0; route < M_ENDING_COUNT; route++) {
        char path[64];
        snprintf(path, sizeof(path), "bgm/route_%02d.wav", route);
        M_NewScript();
        M_Text(0, ENDING_OP_MUSIC, 0, path);
        M_Op(0, ENDING_OP_END);
        char filename[16];
        snprintf(filename, sizeof(filename), "e%02d.msg", route);
        M_Write(filename);
    }
    SESSION state = *g_Session;
    state.run.character = number % 6 / PARTNER_COUNT;
    state.run.partner = number % PARTNER_COUNT;
    state.run.difficulty = difficulty;
    state.player.continues = number >= 6 ? 0 : 1;
    Session_Restore(&state);
    CHECK_EQ_INT(Scene_Apply(), SCENE_APPLY_SWITCHED);
    M_Tick(0, false);
    char expected[64];
    snprintf(expected, sizeof(expected), "bgm/route_%02d.wav", number);
    CHECK_EQ_INT(g_SoundEvents->command_count, 1);
    CHECK_EQ_STR(g_SoundEvents->commands[0].path, expected);
    const uint8_t flag = difficulty >= DIFFICULTY_NORMAL ? 0x11 : 1;
    const int32_t character = state.run.character;
    const int32_t partner = state.run.partner;
    CHECK_EQ_INT(
        g_Progress->settings.bad_endings[character][partner],
        number < 6 ? flag : 0);
    CHECK_EQ_INT(
        g_Progress->settings.cleared[character][partner],
        number >= 6 ? flag : 0);
    CHECK_EQ_INT(g_Progress->settings.any_cleared, number >= 6 ? 1 : 0);
    M_ExpectTerminal(SCENE_TITLE, SCENE_EVENT_ENTER_NAME);
    M_Teardown();
}

#define M_ROUTE_TEST(number_, difficulty_)                                     \
    TEST(route_##number_)                                                      \
    {                                                                          \
        M_CheckRoute(number_, difficulty_);                                    \
    }
M_ROUTE_TEST(0, DIFFICULTY_NORMAL)
M_ROUTE_TEST(1, DIFFICULTY_HARD)
M_ROUTE_TEST(2, DIFFICULTY_LUNATIC)
M_ROUTE_TEST(3, DIFFICULTY_EASY)
M_ROUTE_TEST(4, DIFFICULTY_NORMAL)
M_ROUTE_TEST(5, DIFFICULTY_HARD)
M_ROUTE_TEST(6, DIFFICULTY_EASY)
M_ROUTE_TEST(7, DIFFICULTY_NORMAL)
M_ROUTE_TEST(8, DIFFICULTY_HARD)
M_ROUTE_TEST(9, DIFFICULTY_LUNATIC)
M_ROUTE_TEST(10, DIFFICULTY_EASY)
M_ROUTE_TEST(11, DIFFICULTY_NORMAL)
#undef M_ROUTE_TEST

TEST(prior_seen_is_sampled_before_assigning_this_runs_difficulty)
{
    M_Setup();
    CHECK(!Progress_MarkEnding(0, 0, DIFFICULTY_HARD, true));
    Session_SetDifficulty(DIFFICULTY_EASY);
    M_Text(100, ENDING_OP_MUSIC, 0, "bgm/skipped.wav");
    M_Op(100, ENDING_OP_END);
    M_Start();
    CHECK_EQ_INT(g_Progress->settings.cleared[0][0], 1);
    M_Tick(BUTTONS_MASK_skip, false);
    CHECK_EQ_STR(g_SoundEvents->commands[0].path, "bgm/skipped.wav");
    M_ExpectTerminal(SCENE_TITLE, SCENE_EVENT_ENTER_NAME);
    M_Teardown();
}

TEST(first_view_cannot_skip_future_instructions)
{
    M_Setup();
    M_Text(2, ENDING_OP_MUSIC, 0, "bgm/later.wav");
    M_Op(2, ENDING_OP_END);
    M_Start();
    M_Frames(2, BUTTONS_MASK_skip);
    CHECK(!Scene_IsSwitching());
    CHECK_EQ_INT(g_SoundEvents->command_count, 0);
    M_Tick(BUTTONS_MASK_skip, false);
    CHECK_EQ_INT(g_SoundEvents->command_count, 1);
    M_ExpectTerminal(SCENE_TITLE, SCENE_EVENT_ENTER_NAME);
    M_Teardown();
}

TEST(wait_returns_hold_script_clock_and_fractional_countdowns)
{
    M_Setup();
    GameTime_SlowDown(0.5f);
    M_Value(0, ENDING_OP_WAIT, 3);
    M_Text(1, ENDING_OP_MUSIC, 0, "bgm/after_wait.wav");
    M_Op(1, ENDING_OP_END);
    M_Start();
    M_Frames(4, 0);
    CHECK(!Scene_IsSwitching());
    CHECK_EQ_INT(g_SoundEvents->command_count, 0);
    M_Tick(0, false);
    CHECK_EQ_INT(g_SoundEvents->queue[0], SOUND_EFFECT_PLAYER_SHOT);
    CHECK(!Scene_IsSwitching());
    M_Tick(0, false);
    CHECK_EQ_INT(g_SoundEvents->command_count, 0);
    M_Tick(0, false);
    CHECK_EQ_INT(g_SoundEvents->command_count, 1);
    M_ExpectTerminal(SCENE_TITLE, SCENE_EVENT_ENTER_NAME);
    M_Teardown();
}

static void M_CheckWaitSkip(const bool seen)
{
    M_Setup();
    if (seen) {
        Progress_MarkEnding(0, 0, DIFFICULTY_NORMAL, true);
    }
    M_Value(0, ENDING_OP_WAIT, 8);
    M_Op(0, ENDING_OP_END);
    M_Start();
    M_Tick(BUTTONS_MASK_skip, false);
    CHECK(!Scene_IsSwitching());
    M_Tick(BUTTONS_MASK_skip, false);
    CHECK_EQ_INT(Scene_IsSwitching(), seen ? 1 : 0);
    CHECK_EQ_INT(g_SoundEvents->queue[0], -1);
    if (!seen) {
        M_Frames(5, BUTTONS_MASK_skip);
        CHECK(!Scene_IsSwitching());
        M_Tick(BUTTONS_MASK_skip, false);
        CHECK_EQ_INT(g_SoundEvents->queue[0], SOUND_EFFECT_PLAYER_SHOT);
    }
    M_ExpectTerminal(SCENE_TITLE, SCENE_EVENT_ENTER_NAME);
    M_Teardown();
}

TEST(previously_seen_wait_skips_only_at_six_frame_intervals)
{
    M_CheckWaitSkip(true);
}

TEST(first_view_wait_runs_its_whole_duration)
{
    M_CheckWaitSkip(false);
}

TEST(wait_uses_fresh_confirmation_and_ignores_hold_repeat_and_cancel)
{
    M_Setup();
    const BUTTONS_SAMPLE held = Buttons_DecodeWord(BUTTONS_MASK_shoot);
    Buttons_Latch(&held);
    Buttons_Update();
    M_Value(0, ENDING_OP_WAIT, 100);
    M_Op(0, ENDING_OP_END);
    M_Start();
    M_Frames(30, BUTTONS_MASK_shoot);
    CHECK(!Scene_IsSwitching());
    M_Tick(BUTTONS_MASK_bomb, false);
    CHECK(!Scene_IsSwitching());
    M_Tick(BUTTONS_MASK_confirm, false);
    CHECK_EQ_INT(g_SoundEvents->queue[0], SOUND_EFFECT_PLAYER_SHOT);
    M_ExpectTerminal(SCENE_TITLE, SCENE_EVENT_ENTER_NAME);
    M_Teardown();
}

TEST(negative_wait_is_endless_but_negative_page_wait_finishes)
{
    M_Setup();
    Progress_MarkEnding(0, 0, DIFFICULTY_NORMAL, true);
    M_Value(0, ENDING_OP_WAIT, -1);
    M_Value(0, ENDING_OP_WAIT_PAGE, -1);
    M_Op(0, ENDING_OP_END);
    M_Start();
    M_Frames(12, BUTTONS_MASK_skip);
    CHECK(!Scene_IsSwitching());
    M_Tick(BUTTONS_MASK_shoot, false);
    CHECK_EQ_INT(g_SoundEvents->queue[0], SOUND_EFFECT_PLAYER_SHOT);
    M_ExpectTerminal(SCENE_TITLE, SCENE_EVENT_ENTER_NAME);
    M_Teardown();
}

static void M_RecordInterrupt(ANM_VM *const vm)
{
    if (vm->pending_interrupt == 2) {
        m_Shown++;
    } else if (vm->pending_interrupt == 3) {
        m_Hidden++;
    }
}

TEST(text_wraps_five_lines_clears_the_page_and_propagates_interrupts)
{
    M_Setup();
    M_Op(0, ENDING_OP_NOP_1);
    M_Op(0, ENDING_OP_NOP_2);
    M_Op(0, 254);
    M_Value(0, ENDING_OP_TEXT_COLOR, 0x1122dd);
    M_Text(0, ENDING_OP_TEXT, 0, "一行目");
    M_Text(1, ENDING_OP_TEXT, 0, "二行目");
    M_Text(1, ENDING_OP_TEXT, 0, "三行目");
    M_Text(1, ENDING_OP_TEXT, 0, "四行目");
    M_Text(1, ENDING_OP_TEXT, 0, "五行目");
    M_Text(2, ENDING_OP_TEXT, 0, "次のページ");
    M_Op(3, ENDING_OP_CLEAR_TEXT);
    M_Value(4, ENDING_OP_WAIT_PAGE, 1);
    M_Text(4, ENDING_OP_TEXT, 0, "ページ待ちの後");
    M_Op(5, ENDING_OP_END);
    M_Start();
    M_Tick(0, true);
    M_ExpectText(0, "一行目", 0x1122dd);
    CHECK(GfxRecorder_QuadCount() > 0);
    ANM_VM *const parent = M_Find(0, M_TEXT_FIRST + 1);
    const ANM_ID child =
        Anm_SpawnChild(parent, ANM_SPAWN_PRIMARY_BACK, M_TEXT_FIRST + 1);
    Anm_Find(child)->on_tick = M_RecordInterrupt;
    m_Shown = 0;
    m_Hidden = 0;
    M_Tick(0, true);
    M_ExpectText(4, "五行目", 0x1122dd);
    M_Tick(0, true);
    M_ExpectText(0, "次のページ", 0x1122dd);
    for (int32_t line = 1; line < M_LINE_COUNT; line++) {
        M_ExpectText(line, " ", 0xffffff);
    }
    CHECK_EQ_INT(m_Shown, 1);
    M_Tick(0, false);
    CHECK_EQ_INT(m_Hidden, 1);
    M_Tick(0, false);
    M_ExpectText(0, "ページ待ちの後", 0x1122dd);
    M_Tick(0, false);
    M_ExpectTerminal(SCENE_TITLE, SCENE_EVENT_ENTER_NAME);
    M_Tick(0, false);
    CHECK(Anm_Find(child) == nullptr);
    M_Teardown();
}

TEST(load_yields_without_advancing_script_time_and_replaces_owned_slot)
{
    M_Setup();
    M_Text(0, ENDING_OP_LOAD_ANM, 3, "ending_a.anm");
    M_Sprite(0, ENDING_OP_SPRITE, 15, 3, 0);
    M_Text(1, ENDING_OP_LOAD_ANM, 3, "ending_b.anm");
    M_Sprite(1, ENDING_OP_SPRITE, 15, 3, 1);
    M_Op(2, ENDING_OP_END);
    M_Start();
    M_Tick(0, false);
    CHECK(Anm_GetFile(31) != nullptr);
    ANM_VM *const loading = M_Find(ASCII_SLOT, 16);
    CHECK(loading != nullptr);
    if (loading != nullptr) {
        CHECK(loading->pos_offset.x == 480.0f);
        CHECK(loading->pos_offset.y == 392.0f);
        CHECK_EQ_INT(loading->pending_interrupt, 1);
    }
    CHECK(M_Find(31, 0) == nullptr);
    M_Tick(0, false);
    CHECK(M_Find(31, 0) == nullptr);
    M_Tick(0, false);
    CHECK(Anm_GetFile(31) != nullptr);
    CHECK(M_Find(31, 1) == nullptr);
    M_Tick(0, true);
    CHECK(M_Find(31, 0) == nullptr);
    M_Tick(0, true);
    CHECK(M_Find(31, 1) != nullptr);
    M_ExpectTerminal(SCENE_TITLE, SCENE_EVENT_ENTER_NAME);
    CHECK(Anm_GetFile(31) == nullptr);
    M_Tick(0, false);
    CHECK(M_Find(31, 1) == nullptr);
    M_Teardown();
}

static void M_CheckConditionalSprites(const int32_t difficulty)
{
    M_Setup();
    Session_SetDifficulty(difficulty);
    M_Text(0, ENDING_OP_LOAD_ANM, 0, "ending_a.anm");
    for (uint8_t opcode = ENDING_OP_SPRITE_NORMAL;
         opcode <= ENDING_OP_SPRITE_LUNATIC; opcode++) {
        M_Sprite(
            0, opcode, opcode - ENDING_OP_SPRITE_NORMAL, 0,
            opcode - ENDING_OP_SPRITE_NORMAL);
    }
    M_Sprite(0, ENDING_OP_SPRITE, 15, 0, 3);
    M_Op(2, ENDING_OP_END);
    M_Start();
    M_Frames(3, 0);
    for (int32_t script = 0; script < 3; script++) {
        CHECK_EQ_INT(
            M_Find(28, script) != nullptr,
            difficulty == DIFFICULTY_NORMAL + script ? 1 : 0);
    }
    CHECK(M_Find(28, 3) != nullptr);
    M_Frames(1, 0);
    M_ExpectTerminal(SCENE_TITLE, SCENE_EVENT_ENTER_NAME);
    M_Teardown();
}

TEST(easy_has_only_unconditional_sprites)
{
    M_CheckConditionalSprites(DIFFICULTY_EASY);
}

TEST(normal_sprites)
{
    M_CheckConditionalSprites(DIFFICULTY_NORMAL);
}

TEST(hard_sprites)
{
    M_CheckConditionalSprites(DIFFICULTY_HARD);
}

TEST(lunatic_sprites)
{
    M_CheckConditionalSprites(DIFFICULTY_LUNATIC);
}

TEST(music_marks_exact_path_and_fade_disables_only_timed_skip)
{
    M_Setup();
    Progress_MarkEnding(0, 0, DIFFICULTY_NORMAL, true);
    M_Text(0, ENDING_OP_MUSIC, 0, "bgm/th11_18.wav");
    M_Op(0, ENDING_OP_FADE_OUT_MUSIC);
    M_Text(2, ENDING_OP_MUSIC, 0, "bgm/TH11_18.wav");
    M_Value(2, ENDING_OP_WAIT, 7);
    M_Op(2, ENDING_OP_END);
    M_Start();
    M_Tick(BUTTONS_MASK_skip, false);
    CHECK_EQ_INT(g_SoundEvents->command_count, 2);
    CHECK_EQ_INT(g_SoundEvents->commands[0].kind, SOUND_MUSIC_PLAY);
    CHECK_EQ_STR(g_SoundEvents->commands[0].path, "bgm/th11_18.wav");
    CHECK_EQ_INT(g_SoundEvents->commands[1].kind, SOUND_MUSIC_FADE_OUT);
    CHECK(g_SoundEvents->commands[1].fade_seconds == 3.0f);
    CHECK(g_Progress->settings.bgm_heard[15]);
    CHECK(!g_Progress->settings.bgm_heard[16]);
    M_Tick(BUTTONS_MASK_skip, false);
    CHECK_EQ_INT(g_SoundEvents->command_count, 0);
    M_Tick(BUTTONS_MASK_skip, false);
    CHECK(g_Progress->settings.bgm_heard[16]);
    CHECK_EQ_STR(g_SoundEvents->commands[0].path, "bgm/TH11_18.wav");
    M_ExpectTerminal(SCENE_TITLE, SCENE_EVENT_ENTER_NAME);
    M_Teardown();
}

TEST(
    replacement_releases_line_trees_and_forgets_sprite_ids_without_removing_instances)
{
    M_Setup();
    M_Sprite(0, ENDING_OP_SPRITE, 0, 0, 1);
    M_Text(0, ENDING_OP_MUSIC, 0, "bgm/staff.wav");
    M_Op(2, ENDING_OP_END);
    M_Write("staff.msg");
    M_NewScript();
    M_Text(0, ENDING_OP_LOAD_ANM, 0, "ending_a.anm");
    M_Sprite(0, ENDING_OP_SPRITE, 0, 0, 0);
    M_Text(0, ENDING_OP_NEXT_SCRIPT, 0, "staff.msg");
    M_Op(0, ENDING_OP_END);
    M_Start();
    M_Tick(0, false);
    ANM_VM *const line = M_Find(0, M_TEXT_FIRST);
    const ANM_ID child =
        Anm_SpawnChild(line, ANM_SPAWN_PRIMARY_BACK, M_TEXT_FIRST + 1);
    M_Tick(0, false);
    CHECK_EQ_INT(g_SoundEvents->command_count, 1);
    CHECK_EQ_STR(g_SoundEvents->commands[0].path, "bgm/staff.wav");
    CHECK(g_Progress->settings.bgm_heard[16]);
    M_Tick(0, true);
    CHECK(Anm_Find(child) == nullptr);
    CHECK(M_Find(0, M_TEXT_FIRST) == nullptr);
    CHECK(M_Find(28, 0) != nullptr);
    CHECK(M_Find(28, 1) != nullptr);
    M_Tick(0, false);
    M_ExpectTerminal(SCENE_TITLE, SCENE_EVENT_ENTER_NAME);
    CHECK(Anm_GetFile(28) == nullptr);
    M_Tick(0, false);
    CHECK(M_Find(28, 0) == nullptr && M_Find(28, 1) == nullptr);
    M_Teardown();
}

TEST(replacement_resets_fractional_script_and_wait_clocks_to_zero)
{
    M_Setup();
    M_Text(0, ENDING_OP_MUSIC, 0, "bgm/staff_start.wav");
    M_Value(0, ENDING_OP_WAIT_PAGE, 1);
    M_Text(1, ENDING_OP_MUSIC, 0, "bgm/staff_next.wav");
    M_Op(1, ENDING_OP_END);
    M_Write("staff.msg");
    M_NewScript();
    M_Value(0, ENDING_OP_WAIT, 1);
    M_Text(1, ENDING_OP_NEXT_SCRIPT, 0, "staff.msg");
    M_Op(1, ENDING_OP_END);
    GameTime_SlowDown(0.5f);
    M_Start();
    M_Frames(2, 0);
    CHECK_EQ_INT(g_SoundEvents->command_count, 0);
    M_Tick(0, false);
    CHECK_EQ_INT(g_SoundEvents->command_count, 1);
    CHECK_EQ_STR(g_SoundEvents->commands[0].path, "bgm/staff_start.wav");
    CHECK(!Scene_IsSwitching());
    M_Tick(0, false);
    CHECK_EQ_INT(g_SoundEvents->command_count, 0);
    M_Tick(0, false);
    CHECK_EQ_STR(g_SoundEvents->commands[0].path, "bgm/staff_next.wav");
    M_ExpectTerminal(SCENE_TITLE, SCENE_EVENT_ENTER_NAME);
    M_Teardown();
}

static void M_CheckStaffAcceleration(const bool prior_clear)
{
    M_Setup();
    if (prior_clear) {
        Progress_MarkEnding(1, 2, DIFFICULTY_EASY, true);
    }
    M_Text(0, ENDING_OP_MUSIC, 0, "bgm/staff.wav");
    M_Op(20, ENDING_OP_END);
    M_Write("staff.msg");
    M_NewScript();
    M_Text(0, ENDING_OP_NEXT_SCRIPT, 0, "staff.msg");
    M_Op(0, ENDING_OP_END);
    M_Start();
    CHECK(Progress_HasSeenGoodEnding());
    M_Tick(BUTTONS_MASK_skip, false);
    CHECK_EQ_INT(m_Passes, prior_clear ? 12 : 1);
    CHECK(!Scene_IsSwitching());
    if (prior_clear) {
        M_Tick(BUTTONS_MASK_skip, false);
    } else {
        M_Frames(19, BUTTONS_MASK_skip);
        CHECK(!Scene_IsSwitching());
        M_Tick(BUTTONS_MASK_skip, false);
    }
    M_ExpectTerminal(SCENE_TITLE, SCENE_EVENT_ENTER_NAME);
    M_Teardown();
}

TEST(prior_clear_restarts_the_whole_chain_twelve_times_for_staff)
{
    M_CheckStaffAcceleration(true);
}

TEST(first_clear_does_not_enable_its_own_staff_acceleration)
{
    M_CheckStaffAcceleration(false);
}

TEST(staff_loading_yield_stops_acceleration_for_that_invocation)
{
    M_Setup();
    Progress_MarkEnding(1, 2, DIFFICULTY_NORMAL, true);
    M_Text(0, ENDING_OP_LOAD_ANM, 1, "ending_a.anm");
    M_Sprite(0, ENDING_OP_SPRITE, 0, 1, 0);
    M_Op(20, ENDING_OP_END);
    M_Write("staff.msg");
    M_NewScript();
    M_Text(0, ENDING_OP_NEXT_SCRIPT, 0, "staff.msg");
    M_Op(0, ENDING_OP_END);
    M_Start();
    M_Tick(BUTTONS_MASK_skip, false);
    CHECK_EQ_INT(m_Passes, 1);
    CHECK(Anm_GetFile(29) != nullptr);
    CHECK(M_Find(29, 0) == nullptr);
    M_Tick(BUTTONS_MASK_skip, true);
    CHECK_EQ_INT(m_Passes, 12);
    CHECK(M_Find(29, 0) != nullptr);
    CHECK(!Scene_IsSwitching());
    M_Tick(BUTTONS_MASK_skip, false);
    M_ExpectTerminal(SCENE_TITLE, SCENE_EVENT_ENTER_NAME);
    M_Teardown();
}

TEST(normal_end_opens_title_before_requesting_name_entry)
{
    M_Setup();
    Title_Reset();
    m_RunTitle = true;
    M_Op(0, ENDING_OP_END);
    M_Start();
    M_Tick(0, true);
    CHECK(Scene_IsSwitching());
    CHECK(Scene_IsOpen(SCENE_ENDING));
    CHECK(!Scene_IsOpen(SCENE_TITLE));
    CHECK_EQ_INT(m_Terminals, 0);
    CHECK(Anm_GetFile(MENU_ANM_SLOT) == nullptr);
    CHECK(Anm_GetFile(MENU_V_ANM_SLOT) == nullptr);

    CHECK_EQ_INT(Scene_Apply(), SCENE_APPLY_SWITCHED);
    CHECK(!Scene_IsSwitching());
    CHECK(!Scene_IsOpen(SCENE_ENDING));
    CHECK(Scene_IsOpen(SCENE_TITLE));
    CHECK(!Scene_IsOpen(SCENE_SCORE_ENTRY));
    CHECK_EQ_INT(g_SceneStack->depth, 1);
    CHECK_EQ_INT(g_SceneStack->event, SCENE_EVENT_ENTER_NAME);
    CHECK_EQ_INT(m_Terminals, 0);
    CHECK(Anm_GetFile(MENU_ANM_SLOT) != nullptr);
    CHECK(Anm_GetFile(MENU_V_ANM_SLOT) != nullptr);
    CHECK_EQ_INT(g_Menu->screen, MENU_SCREEN_ENTER);
    CHECK_EQ_INT(g_Menu->cursors[MENU_CURSOR_PRIMARY].depth, 0);
    CHECK(!g_AsciiText->hides_frame_rate);

    // The title's menu starts in the frame after the one it opens in.
    Menu_BeginCalc();
    M_Tick(0, true);
    CHECK_EQ_INT(g_Menu->screen, MENU_SCREEN_ENTER);
    CHECK(!Scene_IsOpen(SCENE_SCORE_ENTRY));

    Menu_BeginCalc();
    M_Tick(0, true);
    CHECK(!Scene_IsSwitching());
    CHECK(Scene_IsOpen(SCENE_TITLE));
    CHECK(Scene_IsOpen(SCENE_SCORE_ENTRY));
    CHECK_EQ_INT(g_SceneStack->depth, 2);
    CHECK_EQ_INT(m_Terminals, 1);
    CHECK_EQ_INT(m_Target, SCENE_SCORE_ENTRY);
    CHECK_EQ_INT(m_Event, SCENE_EVENT_ENTER_NAME);
    CHECK(Anm_GetFile(MENU_ANM_SLOT) != nullptr);
    CHECK(Anm_GetFile(MENU_V_ANM_SLOT) != nullptr);
    CHECK_EQ_INT(g_Menu->screen, MENU_SCREEN_NAME_ENTRY);
    const MENU_CURSOR *const cursor = &g_Menu->cursors[MENU_CURSOR_PRIMARY];
    CHECK_EQ_INT(cursor->count, 10);
    CHECK_EQ_INT(cursor->selection, 0);
    CHECK_EQ_INT(cursor->depth, 1);
    CHECK_EQ_INT(cursor->way_back_count[0], 10);
    CHECK_EQ_INT(cursor->way_back_selection[0], 0);
    CHECK_EQ_INT(cursor->disabled_count, 0);

    Menu_BeginCalc();
    M_Tick(0, true);
    CHECK_EQ_INT(m_Terminals, 1);
    M_EndScene(SCENE_NONE);
    CHECK(Anm_GetFile(MENU_ANM_SLOT) == nullptr);
    CHECK(Anm_GetFile(MENU_V_ANM_SLOT) == nullptr);
    M_Teardown();
}

TEST(replay_terminal_notifies_done_once_and_routes_to_title)
{
    M_Setup();
    Session_SetReplay(true);
    M_Op(0, ENDING_OP_END);
    M_Start();
    M_Frames(3, 0);
    M_ExpectTerminal(SCENE_TITLE, SCENE_EVENT_DONE);
    M_Teardown();
}

static const GFX_RECORDED_QUAD *M_FindFade(void)
{
    for (int32_t i = 0; i < GfxRecorder_QuadCount(); i++) {
        const GFX_RECORDED_QUAD *const quad = GfxRecorder_Quad(i);
        if (quad->vertices[0].position.x == 0.0f
            && quad->vertices[0].position.y == 0.0f
            && quad->vertices[2].position.x == 640.0f
            && quad->vertices[2].position.y == 480.0f
            && quad->texture == nullptr) {
            return quad;
        }
    }
    return nullptr;
}

TEST(fades_cover_the_whole_screen_in_black_and_page_wait_unfreezes)
{
    M_Setup();
    ScreenEffect_Freeze(true);
    M_Value(0, ENDING_OP_WAIT_PAGE, -1);
    M_Value(0, ENDING_OP_FADE_IN, 4);
    M_Value(5, ENDING_OP_FADE_OUT, 4);
    M_Op(10, ENDING_OP_END);
    M_Start();
    M_Tick(0, true);
    const GFX_RECORDED_QUAD *quad = M_FindFade();
    CHECK(quad != nullptr);
    if (quad != nullptr) {
        CHECK_EQ_INT(quad->vertices[0].color.alpha, 0);
        CHECK_EQ_INT(quad->vertices[0].color.red, 0);
        CHECK_EQ_INT(quad->vertices[0].color.green, 0);
        CHECK_EQ_INT(quad->vertices[0].color.blue, 0);
    }
    M_Tick(0, true);
    M_Tick(0, true);
    quad = M_FindFade();
    CHECK(quad != nullptr);
    if (quad != nullptr) {
        CHECK_EQ_INT(quad->vertices[0].color.alpha, 191);
    }
    M_Frames(3, 0);
    M_Tick(0, true);
    quad = M_FindFade();
    CHECK(quad != nullptr);
    if (quad != nullptr) {
        CHECK_EQ_INT(quad->vertices[0].color.alpha, 0);
    }
    M_Tick(0, true);
    quad = M_FindFade();
    CHECK(quad != nullptr);
    if (quad != nullptr) {
        CHECK_EQ_INT(quad->vertices[0].color.alpha, 63);
    }
    M_Frames(3, 0);
    M_ExpectTerminal(SCENE_TITLE, SCENE_EVENT_ENTER_NAME);
    M_Teardown();
}

TEST(failed_begin_and_missing_text_file_release_every_resource)
{
    M_Setup();
    CHECK_EQ_INT(Scene_Apply(), SCENE_APPLY_QUIT);
    CHECK(!g_AsciiText->hides_frame_rate);
    M_Teardown();
    M_Setup();
    M_Op(0, ENDING_OP_END);
    M_Write("e06.msg");
    Anm_Free(0);
    CHECK_EQ_INT(Scene_Apply(), SCENE_APPLY_QUIT);
    CHECK(!g_AsciiText->hides_frame_rate);
    M_Teardown();
}

TEST(missing_animation_finishes_without_stale_slot_instances)
{
    M_Setup();
    M_Text(0, ENDING_OP_LOAD_ANM, 2, "ending_a.anm");
    M_Sprite(0, ENDING_OP_SPRITE, 0, 2, 0);
    M_Text(1, ENDING_OP_LOAD_ANM, 2, "missing.anm");
    M_Op(1, ENDING_OP_END);
    M_Start();
    M_Frames(3, 0);
    CHECK(Anm_GetFile(30) == nullptr);
    M_ExpectTerminal(SCENE_TITLE, SCENE_EVENT_ENTER_NAME);
    M_Tick(0, false);
    CHECK(M_Find(30, 0) == nullptr);
    M_Teardown();
}

TEST(missing_replacement_finishes_and_releases_text_and_files)
{
    M_Setup();
    M_Text(0, ENDING_OP_NEXT_SCRIPT, 0, "missing.msg");
    M_Op(0, ENDING_OP_END);
    M_Start();
    M_Tick(0, false);
    M_ExpectTerminal(SCENE_TITLE, SCENE_EVENT_ENTER_NAME);
    M_Tick(0, false);
    CHECK(M_Find(0, M_TEXT_FIRST) == nullptr);
    M_Teardown();
}

TEST(teardown_frees_all_four_slots_and_can_begin_again)
{
    M_Setup();
    for (int32_t slot = 0; slot < 4; slot++) {
        M_Text(0, ENDING_OP_LOAD_ANM, slot, "ending_a.anm");
        M_Sprite(0, ENDING_OP_SPRITE, slot, slot, 0);
    }
    M_Op(3, ENDING_OP_END);
    M_Start();
    M_Frames(4, 0);
    M_EndScene(SCENE_NONE);
    for (int32_t slot = 28; slot < 32; slot++) {
        CHECK(Anm_GetFile(slot) == nullptr);
    }
    M_Tick(0, false);
    CHECK(M_Find(0, M_TEXT_FIRST) == nullptr);
    CHECK(M_Find(28, 0) == nullptr);
    Scene_Init(&m_Flow, &g_HeapAllocator);
    CHECK_EQ_INT(Scene_Apply(), SCENE_APPLY_SWITCHED);
    M_Frames(8, 0);
    M_ExpectTerminal(SCENE_TITLE, SCENE_EVENT_ENTER_NAME);
    M_Teardown();
}

static bool M_HasEndingDrawn(void)
{
    for (int32_t layer = 0; layer <= ANM_LAYER_SECONDARY_FRONT; layer++) {
        for (ANM_VM *vm = Anm_GetLayer(layer); vm != nullptr;
             vm = vm->next_in_layer) {
            const bool picture = vm->script_file >= 28 && vm->script_file < 32;
            const bool text = vm->script_file == 0
                && vm->script_index >= M_TEXT_FIRST
                && vm->script_index < M_TEXT_FIRST + M_LINE_COUNT;
            if ((!picture && !text) || !vm->shown || !vm->visible
                || vm->removing || vm->sprite_data == nullptr
                || (vm->color >> 24) == 0) {
                continue;
            }
            for (int32_t i = 0; i < GfxRecorder_QuadCount(); i++) {
                const GFX_RECORDED_QUAD *const quad = GfxRecorder_Quad(i);
                if ((GfxRecorder_QuadId(i) >> 32) == vm->presentation_generation
                    && quad->texture == Anm_GetTexture(vm->sprite_data->texture)
                    && quad->vertices[0].color.alpha != 0) {
                    return true;
                }
            }
        }
    }
    return false;
}

static void M_RunRetail(const int32_t route, const bool staff_only)
{
    READER archive;
    CHECK(Result_Ignore(Th11Data_OpenRetailArchive(&archive)));
    Reader_Close(&archive);
    CHECK(Result_Ignore(Th11Data_MountRetail()));
    m_Directory = nullptr;
    if (staff_only) {
        m_Directory = TestDir_Prepare("staff");
        M_NewScript();
        M_Text(0, ENDING_OP_NEXT_SCRIPT, 0, "staff.msg");
        M_Op(0, ENDING_OP_END);
        M_Write("e06.msg");
        CHECK(Result_Ignore(
            Vfs_MountDir(Host_GetFiles(), "", m_Directory, 100, false)));
    }
    M_InitOwners();
    const int32_t character = route % 6 / PARTNER_COUNT;
    const int32_t partner = route % PARTNER_COUNT;
    SESSION state = *g_Session;
    state.run.character = character;
    state.run.partner = partner;
    state.run.difficulty = DIFFICULTY_NORMAL + route % 3;
    state.run.in_replay = route % 2 != 0;
    state.player.continues = route < 6 ? 1 : 0;
    Session_Restore(&state);
    Progress_MarkEnding(character, partner, state.run.difficulty, route >= 6);
    CHECK_EQ_INT(Scene_Apply(), SCENE_APPLY_SWITCHED);
    bool drawn = false;
    int32_t ticks = 0;
    while (!Scene_IsSwitching() && ticks < 4096) {
        const uint32_t confirm =
            ticks % 2 == 0 ? BUTTONS_MASK_confirm : BUTTONS_MASK_shoot;
        M_Tick(BUTTONS_MASK_skip | confirm, true);
        drawn = drawn || M_HasEndingDrawn();
        ticks++;
    }
    CHECK(ticks < 4096);
    CHECK(drawn);
    CHECK(g_Progress->settings.bgm_heard[staff_only ? 16 : 15]);
    if (route >= 6) {
        CHECK(g_Progress->settings.bgm_heard[16]);
        CHECK(m_Passes > ticks);
    }
    M_ExpectTerminal(
        SCENE_TITLE,
        state.run.in_replay ? SCENE_EVENT_DONE : SCENE_EVENT_ENTER_NAME);
    for (int32_t slot = 28; slot < 32; slot++) {
        CHECK(Anm_GetFile(slot) == nullptr);
    }
    M_Teardown();
}

#define M_RETAIL_ROUTE_TEST(number_)                                           \
    TEST(retail_route_##number_##_renders_and_finishes)                        \
    {                                                                          \
        M_RunRetail(number_, false);                                           \
    }
M_RETAIL_ROUTE_TEST(0)
M_RETAIL_ROUTE_TEST(1)
M_RETAIL_ROUTE_TEST(2)
M_RETAIL_ROUTE_TEST(3)
M_RETAIL_ROUTE_TEST(4)
M_RETAIL_ROUTE_TEST(5)
M_RETAIL_ROUTE_TEST(6)
M_RETAIL_ROUTE_TEST(7)
M_RETAIL_ROUTE_TEST(8)
M_RETAIL_ROUTE_TEST(9)
M_RETAIL_ROUTE_TEST(10)
M_RETAIL_ROUTE_TEST(11)
#undef M_RETAIL_ROUTE_TEST

TEST(retail_staff_renders_and_finishes_from_an_authored_next_script)
{
    M_RunRetail(6, true);
}

TEST(sprite_replacement_removes_its_owned_tree_and_missing_lines_are_safe)
{
    M_Setup();
    M_Text(0, ENDING_OP_LOAD_ANM, 0, "ending_a.anm");
    M_Sprite(0, ENDING_OP_SPRITE, 0, 0, 0);
    M_Sprite(2, ENDING_OP_SPRITE, 0, 0, 1);
    M_Text(2, ENDING_OP_TEXT, 0, "missing line");
    M_Op(4, ENDING_OP_END);
    M_Start();
    M_Frames(3, 0);
    ANM_VM *const old = M_Find(28, 0);
    CHECK(old != nullptr);
    const ANM_ID child = Anm_SpawnChild(old, ANM_SPAWN_PRIMARY_BACK, 2);
    ANM_ID missing = M_Find(0, M_TEXT_FIRST)->id;
    Anm_Remove(&missing);
    M_Tick(0, false);
    M_Tick(0, false);
    CHECK(Anm_Find(child) == nullptr);
    CHECK(M_Find(28, 0) == nullptr);
    CHECK(M_Find(28, 1) != nullptr);
    M_Tick(0, false);
    M_ExpectTerminal(SCENE_TITLE, SCENE_EVENT_ENTER_NAME);
    M_Teardown();
}
