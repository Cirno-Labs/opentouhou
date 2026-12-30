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
#include "th11/game.h"
#include "th11/loading.h"
#include "th11/menu.h"
#include "th11/progress.h"
#include "th11/random.h"
#include "th11/saves.h"
#include "th11/scenes/scores.h"
#include "th11/scenes/title.h"
#include "th11/settings.h"
#include "th11/sound.h"

#include "core/base/memory.h"
#include "core/io/file.h"
#include "core/text/font_registry.h"

#include <stdio.h>
#include <string.h>
#include <time.h>

static char *m_Directory;

static const int32_t m_OpeningScripts[] = {
    150, 152, 159, 166, 167, 168, 169, 163, 164, 165, 170,
};

static void M_WriteAnm(
    const char *const path, const int32_t count, const int32_t first_text)
{
    ANM_BUILDER *const builder = Mem_Alloc(sizeof(*builder));
    AnmBuilder_Init(builder);
    ANM_BUILDER_ANM *anm = nullptr;
    int32_t sprite = 0;
    for (int32_t i = 0; i < count; i++) {
        if (i % ANM_BUILDER_MAX_SCRIPTS == 0) {
            anm = AnmBuilder_Add(builder, 640, 512, "@");
        }
        const int32_t script = AnmBuilder_BeginScript(anm, i);
        if (first_text == 25 && i >= 25 && i < 35) {
            AnmBuilder_AddSprite(
                anm, sprite, 0, (float)((i - first_text) * 20), 640, 20);
            const uint32_t arg = (uint32_t)sprite++;
            AnmBuilder_Instr(anm, script, 3, 0, 0, &arg, 1);
        }
        if (first_text == 150 && i >= 150) {
            const uint32_t random[] = { 10000, 1000 };
            AnmBuilder_Instr(anm, script, 40, 0, 1, random, 2);
        }
        AnmBuilder_Instr(anm, script, 63, 0, 0, nullptr, 0);
        for (uint32_t event = 2; event <= 3; event++) {
            AnmBuilder_Instr(anm, script, 64, 0, 0, &event, 1);
            AnmBuilder_Instr(anm, script, 63, 0, 0, nullptr, 0);
        }
        const uint32_t close = 1;
        AnmBuilder_Instr(anm, script, 64, 0, 0, &close, 1);
        AnmBuilder_Instr(anm, script, 1, 0, 0, nullptr, 0);
        AnmBuilder_End(anm, script);
    }
    AnmBuilder_WriteFile(builder, m_Directory, path);
    Mem_Free(builder);
}

static bool M_Tick(const uint32_t word)
{
    Sound_Reset();
    const BUTTONS_SAMPLE sample = Buttons_DecodeWord(word);
    Gfx_BeginTick((GFX_COLOR) {});
    Scores_UpdateDates();
    const bool running = Game_Tick(&sample);
    Gfx_EndTick();
    return running;
}

static void M_Frames(const int32_t frames)
{
    for (int32_t i = 0; i < frames; i++) {
        CHECK(M_Tick(0));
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

static void M_Setup(void)
{
    m_Directory = TestDir_Prepare("scores");
    Th11Loading_WriteFiles(m_Directory);
    M_WriteAnm("title.anm", 191, 150);
    M_WriteAnm("text.anm", 83, 25);
    const TH11_DATA_FILE version = { "th11_0100a.ver", "0100a" };
    Th11Data_WriteArchive(m_Directory, &version, 1);
    GfxRecorder_Start();
    CHECK(Result_Ignore(Th11Data_Mount(m_Directory)));
    FakeHost_Reset();
    TestFonts_UseBuiltin();
    CHECK(Result_Ignore(Anm_InitText("IPAGothic")));
    Saves_Load();
    Settings_Reset();
    Title_Reset();
    Scores_Reset();
    CHECK(Result_Ignore(Game_Init()));
    CHECK(Result_Ignore(Loading_Register()));
    M_Frames(264);
    CHECK_EQ_INT(g_Menu->phase, 2);
}

static void M_Teardown(void)
{
    Game_Shutdown();
    Saves_Free();
    Anm_ShutdownText();
    FontRegistry_Reset(false);
    Th11Data_Unmount();
    GfxRecorder_Stop();
    Mem_Free(m_Directory);
}

static void M_Press(const uint32_t word)
{
    CHECK(M_Tick(0));
    CHECK(M_Tick(word));
}

static void M_Open(void)
{
    Menu_Select(MENU_CURSOR_PRIMARY, 4);
    M_Press(BUTTONS_MASK_ok);
    M_Frames(32);
    CHECK(Scene_IsOpen(SCENE_SCORES));
    CHECK_EQ_INT(g_Menu->screen, MENU_SCREEN_SCORES);
    CHECK_EQ_INT(g_Menu->phase, 2);
}

static void M_ExpectText(
    ANM_VM *const vm, const char *const text, const uint32_t color)
{
    CHECK(vm != nullptr && vm->sprite_data != nullptr);
    if (vm == nullptr || vm->sprite_data == nullptr) {
        return;
    }
    const IMAGE *const image =
        GfxRecorder_TextureImage(Anm_GetTexture(vm->sprite_data->texture));
    const size_t size = (size_t)image->width * image->height * 4;
    uint8_t *const pixels = Mem_Alloc(size);
    memcpy(pixels, image->pixels, size);
    CHECK(Result_Ignore(Anm_RenderText(
        vm, ANM_TEXT_CENTER, 0, color, 0, ANM_TEXT_GOTHIC, 0, text)));
    CHECK(memcmp(pixels, image->pixels, size) == 0);
    Mem_Free(pixels);
    bool submitted = false;
    for (int32_t i = 0; i < GfxRecorder_QuadCount(); i++) {
        if ((GfxRecorder_QuadId(i) >> 32) == vm->presentation_generation) {
            submitted = true;
        }
    }
    CHECK(submitted);
}

TEST(opening_preserves_animation_creation_and_random_order)
{
    M_Setup();
    RANDOM_STATE expected = *g_EffectRandom;
    M_Open();
    ANM_VM *vm = M_Find(MENU_ANM_SLOT, m_OpeningScripts[0]);
    for (size_t i = 0; i < ARRAY_SIZE(m_OpeningScripts); i++) {
        CHECK(vm != nullptr);
        if (vm == nullptr) {
            break;
        }
        CHECK_EQ_INT(vm->script_file, MENU_ANM_SLOT);
        CHECK_EQ_INT(vm->script_index, m_OpeningScripts[i]);
        const ANM_VM *const script_vm =
            M_Find(MENU_ANM_SLOT, m_OpeningScripts[i]);
        CHECK(script_vm != nullptr);
        const uint32_t random = RandomState_U32(&expected) % 1000;
        if (script_vm != nullptr) {
            CHECK_EQ_INT(script_vm->int_vars[0], random);
        }
        vm = vm->next;
    }
    CHECK_EQ_INT(g_EffectRandom->seed, expected.seed);
    CHECK_EQ_INT(g_EffectRandom->generated, expected.generated);
    M_Teardown();
}

TEST(actual_route_filters_pages_and_single_pop_return)
{
    M_Setup();
    M_Open();
    CHECK(Menu_IsShown(92) && Menu_IsShown(100));
    CHECK_EQ_INT(g_Menu->cursors[MENU_CURSOR_PRIMARY].depth, 1);
    CHECK_EQ_INT(g_Menu->cursors[MENU_CURSOR_SECONDARY].selection, 1);
    for (int32_t shot = 1; shot <= 6; shot++) {
        M_Press(BUTTONS_MASK_right);
        CHECK_EQ_INT(g_Menu->cursors[MENU_CURSOR_PRIMARY].selection, shot % 6);
        CHECK(Menu_IsShown(152 + shot % 6));
        CHECK(Menu_IsShown(150 + (shot % 6) / 3));
    }
    M_Press(
        BUTTONS_MASK_left | BUTTONS_MASK_right | BUTTONS_MASK_up
        | BUTTONS_MASK_down);
    CHECK_EQ_INT(g_Menu->cursors[MENU_CURSOR_PRIMARY].selection, 0);
    CHECK_EQ_INT(g_Menu->cursors[MENU_CURSOR_SECONDARY].selection, 1);
    CHECK_EQ_INT(g_SoundEvents->queue[0], -1);
    for (int32_t d = 0; d < 5; d++) {
        M_Press(BUTTONS_MASK_down);
        const int32_t difficulty = (d + 2) % 5;
        CHECK_EQ_INT(
            g_Menu->cursors[MENU_CURSOR_SECONDARY].selection, difficulty);
        CHECK_EQ_INT(
            g_Menu->cursors[MENU_CURSOR_TERTIARY].count,
            (Saves_CountSpellCards(difficulty) + 9) / 10 + 1);
    }
    M_Press(BUTTONS_MASK_ok | BUTTONS_MASK_cancel);
    CHECK_EQ_INT(g_Menu->phase, 3);
    CHECK_EQ_INT(g_SoundEvents->queue[0], 10);
    CHECK_EQ_INT(g_SoundEvents->queue[1], 11);
    CHECK_EQ_INT(g_Menu->cursors[MENU_CURSOR_PRIMARY].depth, 1);
    M_Frames(7);
    CHECK(!Scene_IsOpen(SCENE_SCORES));
    CHECK_EQ_INT(g_Menu->cursors[MENU_CURSOR_PRIMARY].depth, 0);
    CHECK_EQ_INT(g_Menu->cursors[MENU_CURSOR_PRIMARY].selection, 4);
    M_Teardown();
}

static void M_CheckPages(const int32_t difficulty, const bool later_pages)
{
    M_Setup();
    M_Open();
    while (g_Menu->cursors[MENU_CURSOR_SECONDARY].selection != difficulty) {
        M_Press(BUTTONS_MASK_down);
    }
    const int32_t pages = g_Menu->cursors[MENU_CURSOR_TERTIARY].count;
    const int32_t middle =
        difficulty == SCORE_DIFFICULTY_EXTRA ? pages : pages / 2;
    if (later_pages) {
        M_Press(BUTTONS_MASK_ok);
        CHECK_EQ_INT(g_Menu->cursors[MENU_CURSOR_TERTIARY].selection, 1);
        Menu_Select(MENU_CURSOR_TERTIARY, middle);
    }
    const int32_t first = later_pages ? middle + 1 : 1;
    const int32_t last = later_pages ? pages : middle;
    for (int32_t page = first; page <= last; page++) {
        M_Press(BUTTONS_MASK_ok);
        CHECK_EQ_INT(
            g_Menu->cursors[MENU_CURSOR_TERTIARY].selection, page % pages);
    }
    M_Teardown();
}

TEST(easy_pages_advance_to_middle)
{
    M_CheckPages(0, false);
}

TEST(easy_later_pages_advance_and_wrap)
{
    M_CheckPages(0, true);
}

TEST(normal_pages_advance_to_middle)
{
    M_CheckPages(1, false);
}

TEST(normal_later_pages_advance_and_wrap)
{
    M_CheckPages(1, true);
}

TEST(hard_pages_advance_to_middle)
{
    M_CheckPages(2, false);
}

TEST(hard_later_pages_advance_and_wrap)
{
    M_CheckPages(2, true);
}

TEST(lunatic_pages_advance_to_middle)
{
    M_CheckPages(3, false);
}

TEST(lunatic_later_pages_advance_and_wrap)
{
    M_CheckPages(3, true);
}

TEST(extra_pages_wrap)
{
    M_CheckPages(4, false);
}

TEST(histories_use_total_names_and_selected_counts)
{
    M_Setup();
    M_Open();
    int32_t card = 0;
    while (Saves_GetSpellCardDifficulty(card) != 1) {
        card++;
    }
    Progress_CountSpellAttempt(0, 0, card, "Synthetic");
    Progress_CountSpellCapture(0, 0, card);
    M_Press(BUTTONS_MASK_ok);
    char text[256];
    snprintf(
        text, sizeof(text), "No.%3d %-42s %4d/%4d", card + 1, "Synthetic", 1,
        1);
    M_ExpectText(M_Find(0, 25), text, 0xffff80);
    M_Press(BUTTONS_MASK_right);
    snprintf(
        text, sizeof(text), "No.%3d %-42s %4d/%4d", card + 1, "Synthetic", 0,
        0);
    M_ExpectText(M_Find(0, 25), text, 0xefefef);
    int32_t next = card + 1;
    while (Saves_GetSpellCardDifficulty(next) != 1) {
        next++;
    }
    snprintf(
        text, sizeof(text),
        "No.%3d ？？？？？？？？？？？？？？？？？？？？？ %4d/%4d", next + 1,
        0, 0);
    M_ExpectText(M_Find(0, 26), text, 0x808080);
    M_Teardown();
}

TEST(last_partial_page_clears_unused_rows_and_filter_returns_to_page_one)
{
    M_Setup();
    M_Open();
    M_Press(BUTTONS_MASK_down);
    CHECK_EQ_INT(g_Menu->cursors[MENU_CURSOR_SECONDARY].selection, 2);
    M_Press(BUTTONS_MASK_ok);
    Menu_Select(
        MENU_CURSOR_TERTIARY, g_Menu->cursors[MENU_CURSOR_TERTIARY].count - 2);
    M_Press(BUTTONS_MASK_ok);
    const int32_t remainder = Saves_CountSpellCards(2) % 10;
    CHECK(remainder > 0);
    if (remainder != 0) {
        for (int32_t row = remainder; row < 10; row++) {
            M_ExpectText(M_Find(0, 25 + row), " ", 0xffffff);
        }
    }
    M_Press(BUTTONS_MASK_down);
    CHECK_EQ_INT(g_Menu->cursors[MENU_CURSOR_TERTIARY].selection, 1);
    M_Teardown();
}

static void M_Key(const uint16_t code)
{
    g_FakeHost.key_pending = true;
    g_FakeHost.key_press = (INPUT_BINDING) {
        .device = INPUT_DEVICE_KEYBOARD,
        .count = 1,
        .codes = { code },
    };
    CHECK(M_Tick(0));
}

static void M_UnlockFilter(void)
{
    Menu_Select(MENU_CURSOR_PRIMARY, 3);
    Menu_Select(MENU_CURSOR_SECONDARY, 4);
}

static void M_TypeSequence(const int32_t first)
{
    const uint16_t keys[] = { 22, 4, 28, 12, 15, 18, 25, 8, 5, 8, 8, 21 };
    for (int32_t i = first; i < 12; i++) {
        M_Key(keys[i]);
    }
}

TEST(unlock_is_deferred_and_ignores_space_but_rejects_wrong_keys_and_timeout)
{
    M_Setup();
    M_Open();
    M_UnlockFilter();
    M_Key(22);
    M_Key(6);
    M_TypeSequence(1);
    CHECK(M_Tick(0));
    CHECK(!Progress_GetRecord(0, 0)->practice[0][5].open);
    M_Key(22);
    M_Frames(301);
    M_TypeSequence(1);
    CHECK(M_Tick(0));
    CHECK(!Progress_GetRecord(0, 0)->practice[0][5].open);
    M_Key(22);
    M_Key(44);
    M_TypeSequence(1);
    CHECK(!Progress_GetRecord(0, 0)->practice[0][5].open);
    CHECK(M_Tick(0));
    CHECK(Progress_GetRecord(0, 0)->practice[0][5].open);
    CHECK(Progress_GetRecord(1, 2)->practice[3][5].open);
    CHECK_EQ_INT(g_SoundEvents->queue[0], 44);
    M_Teardown();
}

TEST(unlock_survives_visits_and_soft_reset_but_cold_reset_clears_it)
{
    M_Setup();
    M_Open();
    M_UnlockFilter();
    g_FakeHost.key_pending = true;
    g_FakeHost.key_press = (INPUT_BINDING) {
        .device = INPUT_DEVICE_KEYBOARD,
        .count = 1,
        .codes = { 22 },
    };
    CHECK(M_Tick(BUTTONS_MASK_cancel));
    M_Frames(100);
    M_Open();
    M_UnlockFilter();
    M_TypeSequence(1);
    CHECK(M_Tick(0));
    CHECK(Progress_GetRecord(1, 2)->practice[3][5].open);
    Game_Shutdown();
    CHECK(Result_Ignore(Game_Init()));
    CHECK(Result_Ignore(Loading_Register()));
    M_Frames(264);
    M_Open();
    M_UnlockFilter();
    M_Key(22);
    Game_Shutdown();
    CHECK(Result_Ignore(Game_Init()));
    CHECK(Result_Ignore(Loading_Register()));
    M_Frames(264);
    M_Open();
    M_UnlockFilter();
    M_TypeSequence(1);
    CHECK(M_Tick(0));
    CHECK_EQ_INT(g_SoundEvents->queue[0], 44);
    M_Key(22);
    Scores_Reset();
    M_TypeSequence(1);
    CHECK(M_Tick(0));
    CHECK_EQ_INT(g_SoundEvents->queue[0], -1);
    M_Teardown();
}

TEST(rankings_preserve_dates_names_digits_statistics_and_shades)
{
    M_Setup();
    M_Open();
    HIGH_SCORE_LIST lists[SCORE_DIFFICULTY_COUNT][SCORE_SHOT_SLOT_COUNT] = {};
    HIGH_SCORE *const entry = &lists[1][0].entries[0];
    entry->score = 123456;
    entry->continues = 3;
    memcpy(entry->name, "123456789", sizeof(entry->name));
    entry->date = INT64_C(0x123456789);
    entry->stage = 9;
    entry->slowdown = 1.5f;
    const LAST_NAME name = {};
    Progress_SaveHighScoreLists(lists, &name);
    Progress_CountPlay(0, 0);
    Progress_CountPlayFrame(0, 0);
    Progress_CountClear(0, 0, 1);
    CHECK(M_Tick(0));
    const time_t timestamp = (time_t)entry->date;
    const struct tm *const calendar = localtime(&timestamp);
    CHECK(calendar != nullptr);
    char expected[256];
    snprintf(
        expected, sizeof(expected),
        "%2d  %s  %9ld%d  %.4d/%.2d/%.2d %.2d:%.2d  %s  %2.1f%%", 1,
        "123456789", 123456L, 3, calendar->tm_year + 1900, calendar->tm_mon + 1,
        calendar->tm_mday, calendar->tm_hour, calendar->tm_min, "ExClear", 1.5);
    CHECK_EQ_INT(g_AsciiText->string_count, 14);
    CHECK_EQ_STR(g_AsciiText->strings[0].text, expected);
    CHECK_EQ_INT(g_AsciiText->strings[0].color, 0xffffffff);
    CHECK_EQ_INT(g_AsciiText->strings[9].color, 0xff6f6fff);
    CHECK_EQ_STR(
        g_AsciiText->strings[1].text,
        " 2            00  ----/--/-- --:--  Stage -  ---%");
    CHECK_EQ_STR(g_AsciiText->strings[10].text, "        1");
    CHECK_EQ_STR(g_AsciiText->strings[11].text, "  0:00:00");
    CHECK_EQ_STR(g_AsciiText->strings[12].text, "        1");
    CHECK_EQ_INT(g_AsciiText->strings[0].pos.x, 48);
    CHECK_EQ_INT(g_AsciiText->strings[9].pos.y, 322);
    CHECK(g_AsciiText->strings[0].shadow);
    CHECK(!g_AsciiText->shadow);
    CHECK_EQ_INT(g_AsciiText->color, 0xffffffff);
    entry->stage = 255;
    Progress_SaveHighScoreLists(lists, &name);
    CHECK(M_Tick(0));
    CHECK(strstr(g_AsciiText->strings[0].text, "test   ") != nullptr);
    entry->date = INT64_MAX;
    Progress_SaveHighScoreLists(lists, &name);
    CHECK(M_Tick(0));
    CHECK(strstr(g_AsciiText->strings[0].text, "----/--/--") != nullptr);
    entry->date = INT64_C(67768036191676799);
    Progress_SaveHighScoreLists(lists, &name);
    CHECK(M_Tick(0));
    CHECK(strstr(g_AsciiText->strings[0].text, "----/--/--") != nullptr);
    M_Press(BUTTONS_MASK_ok);
    CHECK_EQ_INT(g_AsciiText->string_count, 4);
    M_Teardown();
}

TEST(unlock_watched_boundaries_and_button_reset)
{
    M_Setup();
    M_Open();
    M_UnlockFilter();
    M_Key(22);
    M_Key(50);
    M_TypeSequence(1);
    CHECK(M_Tick(0));
    CHECK_EQ_INT(g_SoundEvents->queue[0], 44);
    M_Key(22);
    M_Key(85);
    M_TypeSequence(1);
    CHECK(M_Tick(0));
    CHECK_EQ_INT(g_SoundEvents->queue[0], -1);
    M_Key(22);
    M_Press(BUTTONS_MASK_ok);
    M_TypeSequence(1);
    CHECK(M_Tick(0));
    CHECK_EQ_INT(g_SoundEvents->queue[0], -1);
    M_Teardown();
}

TEST(missing_text_rows_and_malformed_saved_names_are_bounded)
{
    M_Setup();
    M_Open();
    int32_t card = 0;
    while (Saves_GetSpellCardDifficulty(card) != 1) {
        card++;
    }
    char name[SPELL_CARD_NAME_BYTES + 1];
    memset(name, 'A', sizeof(name) - 1);
    name[sizeof(name) - 1] = 0;
    Progress_CountSpellAttempt(0, 0, card, name);
    M_Press(BUTTONS_MASK_ok);
    CHECK(M_Find(0, 25) != nullptr);
    name[0] = (char)0x81;
    name[1] = 0;
    Progress_CountSpellAttempt(0, 0, card, name);
    M_Press(BUTTONS_MASK_right);
    M_ExpectText(M_Find(0, 25), " ", 0x808080);
    Anm_Interrupt(M_Find(0, 25)->id, 1);
    M_Frames(1);
    M_Press(BUTTONS_MASK_right);
    CHECK_EQ_INT(g_Menu->phase, 2);
    CHECK(M_Find(0, 25) == nullptr);
    M_Teardown();
}
