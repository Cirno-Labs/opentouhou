#include "tests/gfx_recorder.h"
#include "tests/host_fake.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/test_fonts.h"
#include "tests/th11/th11_anm_builder.h"
#include "tests/th11/th11_data.h"
#include "th11/anm.h"
#include "th11/chain.h"
#include "th11/data.h"
#include "th11/game_time.h"
#include "th11/hint.h"
#include "th11/random.h"
#include "th11/session.h"
#include "th11/settings.h"

#include "core/base/cp932.h"
#include "core/base/memory.h"
#include "core/base/string.h"
#include "core/host/null.h"
#include "core/io/reader.h"
#include "core/text/font_registry.h"
#include "core/vfs.h"

#include <limits.h>
#include <string.h>

static ANM_BUILDER m_Builder;
static char *m_Original;
static char *m_User;
static VEC3 m_PlayerPos;

static const TH11_DATA_FILE m_Version = { "th11_0100a.ver", "0100a" };
static const char *const m_HintPaths[] = {
    "hint/hint_auto.txt",
    "hint/hint_user.txt",
};

static const char m_Tips[] =
    "Version: 0.0\nStage: 2\nTips\nPos: 10, 20\n"
    "Text: \"Graze \"here\"\" # comment\nCount: 3\nBase: boss_card_12\n"
    "Align: right\nScale: 9\nColor: 255, 128, 1\nAlpha: 16\nEnd\n"
    "Tips\nText: \"Plain\"\nEnd\nStageEnd\n"
    "Stage: 8\nTips\nText: \"Lost\"\nEnd\n";

static void M_UserFile(const char *path, const char *text);

static void M_Read(const char *const text, const bool record)
{
    Hint_Remove();
    M_UserFile(m_HintPaths[record ? 0 : 1], text);
    Hint_Load();
    CHECK(Result_Ignore(Hint_Register(&m_PlayerPos)));
}

static const HINT_TIP *M_Tips(const int32_t stage, int32_t *const count)
{
    *count = g_Hint->stages[stage].count;
    return g_Hint->stages[stage].tips;
}

static const HINT_TIP *M_Records(const int32_t stage, int32_t *const count)
{
    *count = g_Hint->records[stage].count;
    return g_Hint->records[stage].tips;
}

static void M_SetTimeline(
    const int32_t stage, const int32_t base, const int32_t stage_frames,
    const int32_t base_frames)
{
    SESSION session = *g_Session;
    session.run.stage = stage;
    session.timeline.base = base;
    session.timeline.stage_frames = stage_frames;
    session.timeline.base_frames = base_frames;
    Session_Restore(&session);
}

static void M_MovePlayer(const VEC3 pos)
{
    m_PlayerPos = pos;
}

static void M_Advance(void)
{
    Hint_SetEnabled(true);
    CHECK_EQ_INT(Chain_RunCalc(), CHAIN_RUN_CONTINUE);
}

static void M_ReadUtf8(const char *const text, const bool record)
{
    char *bytes = nullptr;
    CHECK(Result_Ignore(Cp932_Encode(text, strlen(text), &bytes)));
    M_Read(bytes, record);
    Mem_Free(bytes);
}

static void M_Setup(const char *const name)
{
    char *const original_name = Str_Format("%s-original", name);
    char *const user_name = Str_Format("%s-user", name);
    m_Original = TestDir_Prepare(original_name);
    m_User = TestDir_Prepare(user_name);
    Mem_Free(original_name);
    Mem_Free(user_name);
    Th11Data_WriteArchive(m_Original, &m_Version, 1);
    AnmBuilder_Init(&m_Builder);
    ANM_BUILDER_ANM *const anm = AnmBuilder_Add(&m_Builder, 256, 64, "@");
    AnmBuilder_AddSprite(anm, 0, 0, 0, 128, 32);
    for (int32_t i = 0; i < 24; i++) {
        const int32_t script = AnmBuilder_BeginScript(anm, i);
        const uint32_t sprite[] = { 0 };
        AnmBuilder_Instr(anm, script, 3, 0, 0, sprite, 1);
        const uint32_t random[] = { 10002, 100 };
        AnmBuilder_Instr(anm, script, 40, 0, 0, random, 2);
        AnmBuilder_Instr(anm, script, 1, 1000, 0, nullptr, 0);
        AnmBuilder_End(anm, script);
    }
    AnmBuilder_WriteFile(&m_Builder, m_Original, "text.anm");
    CHECK(Result_Ignore(NullHost_OpenFiles(m_Original, m_User)));
    CHECK(Result_Ignore(Data_Mount()));
    TestFonts_UseBuiltin();
    GfxRecorder_Start();
    CHECK(Result_Ignore(Anm_InitText("IPAGothic")));
    GameTime_Resume();
    Chain_Init();
    Anm_Init(&g_HeapAllocator);
    CHECK(Result_Ignore(Anm_Load(0, "text.anm")));
    Session_Reset();
    memset(&m_PlayerPos, 0, sizeof(m_PlayerPos));
    Settings_Reset();
    SETTINGS settings = *g_Settings;
    settings.hints = SETTINGS_HINTS_ON;
    Settings_Set(&settings);
}

static void M_Teardown(void)
{
    Hint_Remove();
    Chain_Shutdown();
    Hint_Free();
    Anm_Shutdown();
    Anm_ShutdownText();
    FontRegistry_Reset(false);
    GfxRecorder_Stop();
    NullHost_CloseFiles();
    Mem_Free(m_Original);
    Mem_Free(m_User);
}

static ANM_VM *M_First(void)
{
    Anm_UpdatePrimary();
    ANM_VM *const vm = Anm_GetLayer(22);
    CHECK(vm != nullptr);
    return vm;
}

static void M_Mode(const SETTINGS_HINTS hints)
{
    SETTINGS settings = *g_Settings;
    settings.hints = hints;
    Settings_Set(&settings);
}

static void M_UserFile(const char *const path, const char *const text)
{
    CHECK(Result_Ignore(
        Vfs_Write(Host_GetUserFiles(), path, text, strlen(text))));
}

static char *M_ReadUser(void)
{
    READER reader;
    CHECK(Result_Ignore(Vfs_Open(
        Host_GetUserFiles(), "hint/hint_auto.txt", VFS_IN_MEMORY, &reader)));
    const size_t size = Reader_Remaining(&reader);
    char *const text = Mem_Alloc(size + 1);
    Reader_ReadBytes(&reader, text, size);
    text[size] = '\0';
    Reader_Close(&reader);
    return text;
}

TEST(fields_defaults_and_banks_follow_the_file)
{
    M_Setup("fields");
    M_Read(m_Tips, false);
    int32_t count;
    const HINT_TIP *tips = M_Tips(2, &count);
    CHECK_EQ_INT(count, 2);
    CHECK(tips[0].pos.x == 10 && tips[0].pos.y == 20);
    CHECK_EQ_STR(tips[0].text, "Graze \"here\"");
    CHECK_EQ_INT(tips[0].delay, 3);
    CHECK_EQ_INT(tips[0].base, 53);
    CHECK_EQ_INT(tips[0].align, HINT_ALIGN_RIGHT);
    CHECK(tips[0].scale == 4 && tips[0].width == 360);
    CHECK_EQ_INT(tips[0].color, 0x10ff8001);
    CHECK_EQ_INT(tips[1].time, 300);
    CHECK_EQ_INT(tips[1].remain, -1);
    CHECK(tips[1].scale == 1 && tips[1].width == 37.5f);
    CHECK_EQ_INT(tips[1].color, 0xffffffffu);
    M_Records(2, &count);
    CHECK_EQ_INT(count, 0);
    M_Read(m_Tips, true);
    M_Tips(2, &count);
    CHECK_EQ_INT(count, 4);
    M_Records(2, &count);
    CHECK_EQ_INT(count, 2);
    M_SetTimeline(-1, 0, 0, 0);
    Hint_AddCaution((VEC3) {});
    CHECK_EQ_INT(g_Hint->records[0].count, 0);
    M_Teardown();
}

TEST(version_stage_limits_and_block_limit_are_bounded)
{
    M_Setup("limits");
    M_Read(m_Tips, true);
    M_Read("Version: 1.0\n", true);
    int32_t count;
    M_Records(2, &count);
    CHECK_EQ_INT(count, 0);
    M_Read("Stage: 0\nTips\nText: \"x\"\nEnd\n", false);
    M_Tips(0, &count);
    CHECK_EQ_INT(count, 0);
    char text[12000] = "Stage: 7\n";
    for (int32_t i = 0; i < 260; i++) {
        strcat(text, "Tips\nText: \"x\"\nEnd\n");
    }
    M_Read(text, true);
    M_Tips(7, &count);
    CHECK_EQ_INT(count, HINT_STAGE_TIP_MAX);
    M_Records(7, &count);
    CHECK_EQ_INT(count, HINT_STAGE_TIP_MAX);
    M_Teardown();
}

TEST(cp932_prefix_width_and_partial_color_keep_source_rules)
{
    M_Setup("cp932-read");
    char *const text = Str_Format(
        "Stage: 1\nTips\nText: \"%s%s\"\nScale: -2\n"
        "Color: 256, 2\nAlpha: -1\nEnd\n",
        "あいうえおかきくけこさしすせそたちつてとなにぬねのはひふへほまみ",
        "Ztail");
    M_ReadUtf8(text, false);
    Mem_Free(text);
    int32_t count;
    const HINT_TIP *const tip = M_Tips(1, &count);
    CHECK_EQ_INT(count, 1);
    CHECK_EQ_STR(
        tip->text,
        "あいうえおかきくけこさしすせそたちつてとなにぬねのはひふへほまみZ");
    CHECK(tip->width == -975);
    CHECK_EQ_INT(tip->color, 0xff00ffffu);
    M_Teardown();
}

TEST(unterminated_comments_and_missing_colons_keep_their_distinct_paths)
{
    M_Setup("lines");
    M_Read("Stage: 1\nTips\nCount: 7\nTime\nText: \"%d\"\nEnd", false);
    int32_t count;
    const HINT_TIP *tips = M_Tips(1, &count);
    CHECK_EQ_INT(count, 1);
    CHECK_EQ_INT(tips[0].time, 7);
    CHECK_EQ_STR(tips[0].text, "%d");
    M_Read("Stage: 1\nTips\nText: \"last\" # \"tail\"", false);
    tips = M_Tips(1, &count);
    CHECK_EQ_STR(tips[0].text, "last\" # \"tail");
    char long_line[6000];
    memset(long_line, ' ', sizeof(long_line));
    memcpy(long_line, "Text: \"", 7);
    long_line[sizeof(long_line) - 1] = '\0';
    M_Read(long_line, false);
    M_Teardown();
}

TEST(base_selection_counts_down_without_using_host_frames)
{
    M_Setup("bases");
    M_Read(
        "Stage: 2\nTips\nText: \"x\"\nCount: 2\nBase: boss_card_12\nEnd\n",
        false);
    M_SetTimeline(2, 0, 500, 300);
    M_Advance();
    int32_t count;
    const HINT_TIP *tips = M_Tips(2, &count);
    CHECK_EQ_INT(tips[0].delay, 2);
    M_SetTimeline(2, 53, 500, 300);
    M_Advance();
    tips = M_Tips(2, &count);
    CHECK_EQ_INT(tips[0].delay, 1);
    M_Advance();
    M_Tips(2, &count);
    CHECK_EQ_INT(count, 0);
    ANM_VM *const vm = M_First();
    CHECK_EQ_INT(vm->script_index, 4);
    CHECK_EQ_INT(vm->layer, 22);
    M_Teardown();
}

TEST(text_spawn_uses_screen_offset_game_rng_and_source_tween)
{
    M_Setup("spawn");
    Random_Seed(17);
    const uint32_t generated = g_Random->generated;
    const uint32_t effects = g_EffectRandom->generated;
    M_Read(
        "Stage: 1\nTips\nPos: -20, 40\nText: \"%%\"\nTime: 90\nAlpha: "
        "128\nEnd\n",
        false);
    M_SetTimeline(1, 0, 0, 0);
    M_Advance();
    ANM_VM *const vm = M_First();
    CHECK(vm->pos_offset.x == 204 && vm->pos_offset.y == 64);
    CHECK_EQ_INT(g_Random->generated, generated + 2);
    CHECK_EQ_INT(g_EffectRandom->generated, effects);
    CHECK_EQ_INT(vm->font_height, 15);
    CHECK_EQ_INT(vm->font_width, 15);
    CHECK_EQ_INT(vm->scale_interp.end_time, 8);
    CHECK_EQ_INT(vm->scale_interp.mode, 4);
    CHECK(vm->scale_interp.start[0] == 1.5f);
    CHECK(vm->scale_interp.start[1] == 0);
    CHECK(vm->scale_interp.goal[0] == 1);
    CHECK_EQ_INT(vm->int_vars[0], 90);
    CHECK_EQ_INT(vm->int_vars[1], 128);
    M_Teardown();
}

TEST(large_text_sizes_and_alignments_use_their_own_scripts)
{
    M_Setup("large");
    M_Read(
        "Stage: 1\nTips\nText: \"abc\"\nScale: 1.5\nAlign: left\nEnd\n"
        "Tips\nText: \"def\"\nScale: 3\nAlign: right\nEnd\n",
        false);
    M_SetTimeline(1, 0, 0, 0);
    M_Advance();
    ANM_VM *const left = M_First();
    ANM_VM *const right = left->next_in_layer;
    CHECK(left != nullptr);
    CHECK_EQ_INT(left->script_index, 14);
    CHECK_EQ_INT(left->font_height, 22);
    CHECK_EQ_INT(left->anchor_x, ANM_ANCHOR_START);
    CHECK(left->scale_interp.goal[0] == 0.75f);
    CHECK_EQ_INT(right->script_index, 15);
    CHECK_EQ_INT(right->font_height, 30);
    CHECK_EQ_INT(right->anchor_x, ANM_ANCHOR_END);
    CHECK(right->scale_interp.goal[0] == 1.5f);
    M_Teardown();
}

TEST(overlap_fades_only_inside_axis_strips_and_without_alpha_tween)
{
    M_Setup("fade");
    M_Read("Stage: 1\nTips\nText: \"abcdefgh\"\nAlpha: 255\nEnd\n", false);
    M_SetTimeline(1, 0, 0, 0);
    M_Advance();
    ANM_VM *const vm = M_First();
    vm->scale_y = 1;
    vm->sprite_height = 32;
    vm->alpha_interp.end_time = 0;
    M_MovePlayer((VEC3) { 0, 8, 1234 });
    M_Advance();
    CHECK_EQ_INT(vm->color >> 24, 63);
    M_MovePlayer((VEC3) { 46, 8, 0 });
    M_Advance();
    CHECK_EQ_INT(vm->color >> 24, 159);
    M_MovePlayer((VEC3) { 0, 40, 0 });
    M_Advance();
    CHECK_EQ_INT(vm->color >> 24, 159);
    M_MovePlayer((VEC3) { 46, 40, 0 });
    M_Advance();
    CHECK_EQ_INT(vm->color >> 24, 255);
    vm->alpha_interp.end_time = 8;
    M_MovePlayer((VEC3) { 0, 8, 0 });
    M_Advance();
    CHECK_EQ_INT(vm->color >> 24, 255);
    vm->alpha_interp.end_time = 0;
    vm->pending_interrupt = 3;
    M_Advance();
    CHECK_EQ_INT(vm->color >> 24, 63);
    M_Teardown();
}

TEST(replacement_and_remove_retire_children)
{
    M_Setup("ring");
    char text[2000] = "Stage: 1\n";
    for (int32_t i = 0; i <= HINT_TEXT_COUNT; i++) {
        char *const tip =
            Str_Format("Tips\nText: \"next\"\nCount: %d\nEnd\n", i + 1);
        strcat(text, tip);
        Mem_Free(tip);
    }
    M_Read(text, false);
    M_SetTimeline(1, 0, 0, 0);
    M_Advance();
    ANM_VM *const first = M_First();
    ANM_VM *const child =
        Anm_Find(Anm_SpawnChild(first, ANM_SPAWN_PRIMARY_BACK, 0));
    for (int32_t i = 0; i < HINT_TEXT_COUNT; i++) {
        M_Advance();
    }
    CHECK(first->removing && child->removing);
    Hint_Remove();
    Anm_UpdatePrimary();
    CHECK(Anm_GetLayer(22) == nullptr);
    M_Teardown();
}

TEST(cautions_use_supplied_timelines_and_age_only_saved_positive_remain)
{
    M_Setup("cautions");
    M_Read(
        "Stage: 2\nTips\nRemain: 1\nEnd\nTips\nEnd\n"
        "Stage: 3\nTips\nRemain: 4\nEnd\n",
        true);
    M_SetTimeline(2, 0, 100, 800);
    Hint_AddCaution((VEC3) { -10, 20, 0 });
    int32_t count;
    const HINT_TIP *tips = M_Records(2, &count);
    CHECK_EQ_INT(count, 3);
    CHECK_EQ_INT(tips[0].remain, 0);
    CHECK_EQ_INT(tips[1].remain, -1);
    CHECK_EQ_STR(tips[2].text, "Caution!");
    CHECK_EQ_INT(tips[2].delay, 40);
    CHECK_EQ_INT(tips[2].time, 90);
    CHECK_EQ_INT(tips[2].color, 0xffff8080u);
    CHECK(tips[2].width == 0 && tips[2].scale == 1);
    M_SetTimeline(2, 7, 1000, 70);
    Hint_AddCaution((VEC3) {});
    tips = M_Records(2, &count);
    CHECK_EQ_INT(tips[2].remain, 29);
    CHECK_EQ_INT(tips[3].delay, 10);
    M_SetTimeline(2, 1, 0, INT32_MIN);
    Hint_AddCaution((VEC3) {});
    tips = M_Records(2, &count);
    CHECK_EQ_INT(tips[4].delay, INT32_MAX - 59);
    M_Tips(2, &count);
    CHECK_EQ_INT(count, 2);
    tips = M_Records(3, &count);
    CHECK_EQ_INT(tips[0].remain, 4);
    M_Teardown();
}

TEST(cached_files_modes_enable_and_paused_chain_are_separate)
{
    M_Setup("modes");
    M_UserFile(
        "hint/hint_auto.txt",
        "Stage: 1\nTips\nText: \"auto\"\nCount: 3\nEnd\n");
    M_UserFile(
        "hint/hint_user.txt",
        "Stage: 1\nTips\nText: \"user\"\nCount: 3\nEnd\n");
    Hint_Load();
    M_Mode(SETTINGS_HINTS_OFF);
    CHECK(Result_Ignore(Hint_Register(&m_PlayerPos)));
    int32_t count;
    M_Tips(1, &count);
    CHECK_EQ_INT(count, 0);
    Hint_Remove();
    M_Mode(SETTINGS_HINTS_ON);
    CHECK(Result_Ignore(Hint_Register(&m_PlayerPos)));
    M_SetTimeline(1, 0, 0, 0);
    M_Tips(1, &count);
    CHECK_EQ_INT(count, 2);
    M_Records(1, &count);
    CHECK_EQ_INT(count, 1);
    CHECK_EQ_INT(Chain_RunCalc(), CHAIN_RUN_CONTINUE);
    const HINT_TIP *tips = M_Tips(1, &count);
    CHECK_EQ_INT(tips[0].delay, 3);
    Hint_SetEnabled(true);
    Chain_SetPaused(true);
    Chain_RunCalc();
    tips = M_Tips(1, &count);
    CHECK_EQ_INT(tips[0].delay, 3);
    Chain_SetPaused(false);
    Chain_RunCalc();
    tips = M_Tips(1, &count);
    CHECK_EQ_INT(tips[0].delay, 2);
    Hint_SetEnabled(false);
    Chain_RunCalc();
    tips = M_Tips(1, &count);
    CHECK_EQ_INT(tips[0].delay, 2);
    M_Teardown();
}

TEST(record_snapshot_survives_chain_shutdown_and_writes_only_user_files)
{
    M_Setup("record");
    M_UserFile(
        "hint/hint_auto.txt", "Stage: 1\nTips\nText: \"persist\"\nEnd\n");
    Hint_Load();
    M_Mode(SETTINGS_HINTS_RECORD);
    CHECK(Result_Ignore(Hint_Register(&m_PlayerPos)));
    M_SetTimeline(1, 0, 100, 0);
    Hint_AddCaution((VEC3) { -12, 20, 0 });
    Chain_Shutdown();
    char *before = M_ReadUser();
    CHECK(strstr(before, "persist") != nullptr);
    CHECK(strstr(before, "Caution!") == nullptr);
    Mem_Free(before);
    CHECK(!Vfs_Exists(Host_GetFiles(), "hint/hint_auto.txt"));
    CHECK(Result_Ignore(Hint_Write()));
    char *const saved = M_ReadUser();
    CHECK(strstr(saved, "Tips\r\nTips\r\n") != nullptr);
    CHECK(strstr(saved, "\tCount\t: 40\r\n\tBase\t: start\r\n") != nullptr);
    CHECK(strstr(saved, "Caution!") != nullptr);
    CHECK(strstr(saved, "Version = 0.0\r\n") != nullptr);
    CHECK(strstr(saved, "Time-stamp:") != nullptr);
    CHECK(!Vfs_Exists(Host_GetFiles(), "hint/hint_auto.txt"));
    Mem_Free(saved);
    CHECK(Result_Ignore(Hint_Write()));
    Chain_Init();
    CHECK(Result_Ignore(Hint_Register(&m_PlayerPos)));
    int32_t count;
    const HINT_TIP *const tips = M_Tips(1, &count);
    CHECK_EQ_INT(count, 2);
    CHECK_EQ_STR(tips[1].text, "Caution!");
    M_Teardown();
}

TEST(serialization_skips_expired_records_and_caps_written_records_at_255)
{
    M_Setup("write-limit");
    M_Mode(SETTINGS_HINTS_RECORD);
    CHECK(Result_Ignore(Hint_Register(&m_PlayerPos)));
    char text[12000] = "Stage: 1\nTips\nText: \"expired\"\nRemain: 1\nEnd\n";
    for (int32_t i = 0; i < 254; i++) {
        strcat(text, "Tips\nText: \"keep\"\nEnd\n");
    }
    M_Read(text, true);
    M_SetTimeline(1, 0, 100, 0);
    Hint_AddCaution((VEC3) {});
    M_SetTimeline(1, 0, 200, 0);
    Hint_AddCaution((VEC3) {});
    Hint_Remove();
    CHECK(Result_Ignore(Hint_Write()));
    char *const saved = M_ReadUser();
    CHECK(strstr(saved, "expired") == nullptr);
    CHECK(strstr(saved, "\tCount\t: 40\r\n") != nullptr);
    CHECK(strstr(saved, "\tCount\t: 140\r\n") == nullptr);
    int32_t count = 0;
    const char *cursor = saved;
    while ((cursor = strstr(cursor, "\tText\t:")) != nullptr) {
        count++;
        cursor++;
    }
    CHECK_EQ_INT(count, 255);
    Mem_Free(saved);
    M_Teardown();
}

TEST(japanese_text_and_source_header_are_written_as_cp932)
{
    M_Setup("cp932-write");
    M_Mode(SETTINGS_HINTS_RECORD);
    CHECK(Result_Ignore(Hint_Register(&m_PlayerPos)));
    M_ReadUtf8("Stage: 1\nTips\nText: \"警告 あ\"\nEnd\n", true);
    Hint_Remove();
    CHECK(Result_Ignore(Hint_Write()));
    char *const bytes = M_ReadUser();
    char *text = nullptr;
    CHECK(Result_Ignore(Cp932_Decode(bytes, strlen(bytes), &text)));
    CHECK(strstr(text, "# 東方風神録　攻略ヒントファイル \r\n") != nullptr);
    CHECK(strstr(text, "\tText\t: \"警告 あ\"\r\n") != nullptr);
    CHECK(strstr(bytes, "警告") == nullptr);
    M_UserFile("hint/hint_auto.txt", "");
    M_Read(bytes, false);
    int32_t count;
    const HINT_TIP *const tip = M_Tips(1, &count);
    CHECK_EQ_INT(count, 1);
    CHECK_EQ_STR(tip->text, "警告 あ");
    Mem_Free(text);
    Mem_Free(bytes);
    M_Teardown();
}

TEST(retail_hint_files_load_when_present)
{
    CHECK(Result_Ignore(Th11Data_MountRetail()));
    int32_t files = 0;
    for (int32_t i = 0; i < 2; i++) {
        if (Vfs_Exists(Host_GetFiles(), m_HintPaths[i])) {
            files++;
        }
    }
    Chain_Init();
    M_Mode(SETTINGS_HINTS_ON);
    Hint_Load();
    CHECK(Result_Ignore(Hint_Register(&m_PlayerPos)));
    Hint_Remove();
    Chain_Shutdown();
    Hint_Free();
    Th11Data_Unmount();
    if (files == 0) {
        TEST_SKIP("retail source contains no optional hint files");
    }
}
