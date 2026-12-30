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
#include "th11/scenes/music_room.h"
#include "th11/scenes/title.h"
#include "th11/settings.h"
#include "th11/sound.h"

#include "core/base/cp932.h"
#include "core/base/memory.h"
#include "core/base/string.h"
#include "core/io/file.h"
#include "core/text/font_registry.h"

#include <string.h>

static char *m_Directory;
static int32_t m_CommentSignals;
static int32_t m_CloseSignals;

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
        if (i >= first_text && (first_text != 41 || i < 49)) {
            AnmBuilder_AddSprite(
                anm, sprite, 0, (float)((i - first_text) * 20), 640, 20);
            const uint32_t arg = (uint32_t)sprite++;
            AnmBuilder_Instr(anm, script, 3, 0, 0, &arg, 1);
        }
        if (first_text == 169 && (i == 169 || i == 170)) {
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

static void M_Metadata(const int32_t tracks, const char *const title)
{
    char *text = Str_Dup("# synthetic metadata\r\n\n");
    for (int32_t i = 0; i < tracks; i++) {
        char *const next = Str_Format(
            "%s@bgm/synthetic_%02d.wav\r\n\n%s\nA\nB\nC\nD\nE\nF\nG\nH\r\n",
            text, i, title);
        Mem_Free(text);
        text = next;
    }
    Th11Data_WriteFile(m_Directory, "musiccmt.txt", text, strlen(text));
    Mem_Free(text);
}

static void M_Setup(void)
{
    m_Directory = TestDir_Prepare("music_room");
    Th11Loading_WriteFiles(m_Directory);
    M_WriteAnm("title.anm", 191, 169);
    M_WriteAnm("text.anm", 83, 41);
    const TH11_DATA_FILE version = { "th11_0100a.ver", "0100a" };
    Th11Data_WriteArchive(m_Directory, &version, 1);
    M_Metadata(18, "Synthetic title");
    GfxRecorder_Start();
    CHECK(Result_Ignore(Th11Data_Mount(m_Directory)));
    FakeHost_Reset();
    TestFonts_UseBuiltin();
    CHECK(Result_Ignore(Anm_InitText("IPAGothic")));
    Saves_Load();
    Settings_Reset();
    Title_Reset();
    CHECK(Result_Log(MusicRoom_Load(), LOG_LEVEL_ERROR));
    CHECK(Result_Ignore(Game_Init()));
    CHECK(Result_Ignore(Loading_Register()));
    M_Frames(264);
    CHECK_EQ_INT(g_Menu->phase, 2);
}

static void M_Teardown(void)
{
    Game_Shutdown();
    MusicRoom_Free();
    Saves_Free();
    Anm_ShutdownText();
    FontRegistry_Reset(false);
    Th11Data_Unmount();
    GfxRecorder_Stop();
    Mem_Free(m_Directory);
}

static void M_Open(void)
{
    const uint32_t generated = g_EffectRandom->generated;
    Menu_Select(MENU_CURSOR_PRIMARY, 5);
    CHECK(M_Tick(BUTTONS_MASK_ok));
    M_Frames(22);
    CHECK(Scene_IsOpen(SCENE_MUSIC_ROOM));
    CHECK_EQ_INT(g_Menu->phase, 0);
    CHECK_EQ_INT(g_Menu->timer.current, 1);
    CHECK_EQ_INT(g_EffectRandom->generated, generated + 4);
    CHECK(M_Find(MENU_ANM_SLOT, 169) != nullptr);
    CHECK(M_Find(MENU_ANM_SLOT, 170) != nullptr);
    CHECK(M_Find(MENU_ANM_SLOT, 171) == nullptr);
}

static void M_Browse(void)
{
    M_Open();
    M_Frames(20);
    CHECK_EQ_INT(g_Menu->phase, 2);
}

static void M_Press(const uint32_t word)
{
    CHECK(M_Tick(0));
    CHECK(M_Tick(word));
}

static void M_ExpectText(
    ANM_VM *const vm, const char *const text, const uint32_t color)
{
    CHECK(vm != nullptr && vm->sprite_data != nullptr);
    const IMAGE *const image =
        GfxRecorder_TextureImage(Anm_GetTexture(vm->sprite_data->texture));
    const size_t size = (size_t)image->width * image->height * 4;
    uint8_t *const pixels = Mem_Alloc(size);
    memcpy(pixels, image->pixels, size);
    CHECK(Result_Ignore(Anm_RenderText(
        vm, ANM_TEXT_LEFT, 0, color, 0, ANM_TEXT_GOTHIC, 0, text)));
    CHECK(memcmp(pixels, image->pixels, size) == 0);
    Mem_Free(pixels);
}

TEST(actual_title_opens_room_and_cancel_returns_with_two_pops)
{
    M_Setup();
    Menu_Select(MENU_CURSOR_PRIMARY, 3);
    Menu_Push(MENU_CURSOR_PRIMARY);
    M_Browse();
    CHECK_EQ_INT(g_Menu->cursors[MENU_CURSOR_PRIMARY].count, 18);
    CHECK_EQ_INT(g_Menu->cursors[MENU_CURSOR_PRIMARY].depth, 2);
    CHECK(Menu_IsShown(93) && Menu_IsShown(101));
    CHECK(M_Find(ASCII_SLOT, 18) != nullptr);
    CHECK(M_Find(MENU_ANM_SLOT, 169) != nullptr);
    CHECK(!M_Find(MENU_ANM_SLOT, 169)->shown);
    CHECK(!M_Find(MENU_ANM_SLOT, 170)->shown);
    CHECK(M_Find(MENU_ANM_SLOT, 171)->shown);
    CHECK(!M_Find(MENU_ANM_SLOT, 181)->shown);
    M_Press(BUTTONS_MASK_cancel);
    CHECK_EQ_INT(g_Menu->phase, 3);
    CHECK_EQ_INT(g_Menu->cursors[MENU_CURSOR_PRIMARY].depth, 1);
    M_Frames(11);
    CHECK(!Scene_IsOpen(SCENE_MUSIC_ROOM));
    CHECK_EQ_INT(g_Menu->screen, MENU_SCREEN_MAIN);
    CHECK_EQ_INT(g_Menu->cursors[MENU_CURSOR_PRIMARY].selection, 3);
    CHECK_EQ_INT(g_Menu->cursors[MENU_CURSOR_PRIMARY].depth, 0);
    CHECK(M_Find(MENU_ANM_SLOT, 169) != nullptr);
    CHECK_EQ_INT(g_SoundEvents->commands[0].kind, SOUND_MUSIC_PREPARE);
    CHECK_EQ_INT(g_SoundEvents->commands[1].kind, SOUND_MUSIC_PLAY);
    M_Teardown();
}

TEST(scroll_wrap_tween_snap_and_independent_directions)
{
    M_Setup();
    M_Browse();
    for (int32_t i = 0; i < 10; i++) {
        M_Press(BUTTONS_MASK_down);
    }
    CHECK_EQ_INT(g_Menu->cursors[MENU_CURSOR_PRIMARY].selection, 10);
    CHECK(!M_Find(MENU_ANM_SLOT, 171)->shown);
    CHECK(M_Find(MENU_ANM_SLOT, 181)->shown);
    CHECK(M_Find(MENU_ANM_SLOT, 181)->pos_interp.goal[0] == 60.0f);
    M_Frames(5);
    CHECK(M_Find(MENU_ANM_SLOT, 181)->pos.y == 276.0f);
    for (int32_t i = 0; i < 7; i++) {
        M_Press(BUTTONS_MASK_down);
    }
    M_Frames(5);
    M_Press(BUTTONS_MASK_down);
    CHECK_EQ_INT(g_Menu->cursors[MENU_CURSOR_PRIMARY].selection, 0);
    CHECK(M_Find(MENU_ANM_SLOT, 171)->pos.y == 96.0f);
    M_Press(BUTTONS_MASK_up);
    CHECK_EQ_INT(g_Menu->cursors[MENU_CURSOR_PRIMARY].selection, 17);
    CHECK(M_Find(MENU_ANM_SLOT, 188)->pos.y == 276.0f);
    M_Press(BUTTONS_MASK_up | BUTTONS_MASK_down);
    CHECK_EQ_INT(g_Menu->cursors[MENU_CURSOR_PRIMARY].selection, 17);
    CHECK_EQ_INT(g_SoundEvents->queue[0], -1);
    M_Teardown();
}

static void M_CheckPlayback(const int32_t preload)
{
    M_Setup();
    SETTINGS settings = *g_Settings;
    settings.preload_music = preload != 0;
    Settings_Set(&settings);
    M_Browse();
    M_Press(BUTTONS_MASK_down);
    M_Press(BUTTONS_MASK_ok | BUTTONS_MASK_cancel);
    CHECK_EQ_INT(g_Menu->phase, 2);
    CHECK_EQ_INT(g_SoundEvents->command_count, 1);
    CHECK_EQ_INT(g_SoundEvents->commands[0].kind, SOUND_MUSIC_STOP);
    M_Press(BUTTONS_MASK_ok);
    CHECK_EQ_INT(g_SoundEvents->command_count, preload != 0 ? 3 : 2);
    CHECK_EQ_INT(g_SoundEvents->commands[0].kind, SOUND_MUSIC_PREPARE);
    CHECK(strcmp(g_SoundEvents->commands[0].path, "bgm/synthetic_01.wav") == 0);
    if (preload != 0) {
        CHECK_EQ_INT(g_SoundEvents->commands[1].kind, SOUND_MUSIC_STOP);
    }
    CHECK_EQ_INT(g_SoundEvents->commands[preload + 1].kind, SOUND_MUSIC_PLAY);
    CHECK(g_Progress->settings.bgm_heard[0]);
    CHECK(!g_Progress->settings.bgm_heard[1]);
    M_Teardown();
}

TEST(confirmation_precedes_cancel_without_music_preload)
{
    M_CheckPlayback(0);
}

TEST(confirmation_precedes_cancel_with_music_preload)
{
    M_CheckPlayback(1);
}

TEST(comments_stagger_and_warning_survives_early_cursor_movement)
{
    M_Setup();
    M_Browse();
    M_Frames(20);
    M_ExpectText(M_Find(0, 41), "A", 0xffffff);
    M_Press(BUTTONS_MASK_down);
    M_Press(BUTTONS_MASK_ok);
    M_Frames(3);
    M_ExpectText(
        M_Find(0, 42),
        "　　＊＊選択した曲はまだゲーム中で再生されていません＊＊", 0x8080ff);
    M_Press(BUTTONS_MASK_down);
    M_Press(BUTTONS_MASK_ok);
    CHECK_EQ_INT(g_SoundEvents->commands[0].kind, SOUND_MUSIC_PREPARE);
    M_Teardown();
}

TEST(completed_comments_restore_playback_warning)
{
    M_Setup();
    M_Browse();
    M_Press(BUTTONS_MASK_down);
    M_Press(BUTTONS_MASK_down);
    M_Press(BUTTONS_MASK_ok);
    M_Press(BUTTONS_MASK_ok);
    CHECK_EQ_INT(g_SoundEvents->commands[0].kind, SOUND_MUSIC_PREPARE);
    M_Frames(20);
    M_Press(BUTTONS_MASK_ok);
    CHECK_EQ_INT(g_SoundEvents->commands[0].kind, SOUND_MUSIC_STOP);
    M_Teardown();
}

TEST(completed_warning_is_reset_by_cursor_movement)
{
    M_Setup();
    M_Browse();
    M_Press(BUTTONS_MASK_down);
    M_Press(BUTTONS_MASK_down);
    M_Press(BUTTONS_MASK_ok);
    M_Frames(20);
    M_Press(BUTTONS_MASK_down);
    M_Press(BUTTONS_MASK_ok);
    CHECK_EQ_INT(g_SoundEvents->commands[0].kind, SOUND_MUSIC_STOP);
    M_Teardown();
}

TEST(metadata_cache_decodes_cp932_skips_newline_runs_and_caps_rows)
{
    M_Setup();
    char *cp932 = nullptr;
    CHECK(Result_Ignore(Cp932_Encode("試験", strlen("試験"), &cp932)));
    M_Metadata(23, cp932);
    Mem_Free(cp932);
    CHECK(Result_Ignore(MusicRoom_Load()));
    Progress_MarkBgmHeard(0);
    char *const path = TestDir_Join(m_Directory, "musiccmt.txt");
    CHECK(Result_Ignore(File_Remove(path)));
    Mem_Free(path);
    M_Browse();
    CHECK_EQ_INT(g_Menu->cursors[MENU_CURSOR_PRIMARY].count, 20);
    M_ExpectText(M_Find(MENU_ANM_SLOT, 171), "試験", 0xffffff);
    M_Teardown();
}

TEST(missing_overlong_and_invalid_metadata_close_safely)
{
    for (int32_t missing = 0; missing < 3; missing++) {
        M_Setup();
        if (missing == 1) {
            char *const path = TestDir_Join(m_Directory, "musiccmt.txt");
            CHECK(Result_Ignore(File_Remove(path)));
            Mem_Free(path);
        } else if (missing == 2) {
            const char invalid[] = "@bgm/synthetic.wav\n\x81\n";
            Th11Data_WriteFile(
                m_Directory, "musiccmt.txt", invalid, sizeof(invalid) - 1);
        } else {
            char title[80];
            memset(title, 'A', sizeof(title) - 1);
            title[sizeof(title) - 1] = 0;
            M_Metadata(1, title);
        }
        CHECK(!Result_Ignore(MusicRoom_Load()));
        M_Open();
        M_Frames(16);
        CHECK(!Scene_IsOpen(SCENE_MUSIC_ROOM));
        CHECK_EQ_INT(g_Menu->screen, MENU_SCREEN_MAIN);
        M_Teardown();
    }
}

TEST(final_unterminated_comment_is_empty_and_new_title_resets_runtime)
{
    M_Setup();
    const char text[] =
        "@bgm/synthetic.wav\nSynthetic\nA\nB\nC\nD\nE\nF\nG\nunterminated";
    Th11Data_WriteFile(m_Directory, "musiccmt.txt", text, sizeof(text) - 1);
    CHECK(Result_Ignore(MusicRoom_Load()));
    M_Browse();
    M_Frames(20);
    M_ExpectText(M_Find(0, 48), "", 0xffffff);
    M_Press(BUTTONS_MASK_cancel);
    M_Frames(12);
    ANM_VM *const prelude = M_Find(MENU_ANM_SLOT, 169);
    CHECK(prelude != nullptr);
    const ANM_ID old = prelude->id;
    M_Frames(14);
    M_Browse();
    CHECK(Anm_Find(old) != nullptr);
    int32_t preludes = 0;
    for (ANM_VM *vm = Anm_GetLayer(22); vm != nullptr; vm = vm->next_in_layer) {
        if (vm->script_file == MENU_ANM_SLOT && vm->script_index == 169) {
            preludes++;
        }
    }
    CHECK_EQ_INT(preludes, 2);
    Game_Shutdown();
    CHECK(Result_Ignore(Game_Init()));
    CHECK(Result_Ignore(Loading_Register()));
    M_Frames(200);
    M_Browse();
    CHECK_EQ_INT(g_Menu->cursors[MENU_CURSOR_PRIMARY].count, 1);
    M_Teardown();
}

static void M_CheckDrawn(const int32_t file, const int32_t script)
{
    ANM_VM *vm = nullptr;
    for (int32_t layer = 0; layer <= ANM_LAYER_SECONDARY_FRONT && vm == nullptr;
         layer++) {
        for (ANM_VM *candidate = Anm_GetLayer(layer); candidate != nullptr;
             candidate = candidate->next_in_layer) {
            if (candidate->script_file == file
                && candidate->script_index == script) {
                vm = candidate;
                break;
            }
        }
    }
    CHECK(vm != nullptr);
    if (vm == nullptr) {
        return;
    }
    CHECK(vm->presentation_generation != 0);
    CHECK(vm->shown && vm->visible);
    CHECK((vm->color >> 24) != 0);
    CHECK((vm->color & 0x00ffffff) != 0);
    CHECK(vm->sprite_data != nullptr);
    if (vm->sprite_data == nullptr) {
        return;
    }
    GFX_TEXTURE *const texture = Anm_GetTexture(vm->sprite_data->texture);
    CHECK(texture != nullptr);
    bool submitted = false;
    for (int32_t i = 0; i < GfxRecorder_QuadCount(); i++) {
        const GFX_RECORDED_QUAD *const quad = GfxRecorder_Quad(i);
        const GFX_COLOR color = quad->vertices[0].color;
        if ((GfxRecorder_QuadId(i) >> 32) == vm->presentation_generation
            && quad->texture == texture
            && color.alpha == (uint8_t)(vm->color >> 24)
            && color.red == (uint8_t)(vm->color >> 16)
            && color.green == (uint8_t)(vm->color >> 8)
            && color.blue == (uint8_t)vm->color) {
            submitted = true;
        }
    }
    CHECK(submitted);
}

TEST(original_metadata_and_animations_render_through_the_actual_room)
{
    READER archive;
    CHECK(Result_Ignore(Th11Data_OpenRetailArchive(&archive)));
    Reader_Close(&archive);
    CHECK(Result_Ignore(Th11Data_MountRetail()));
    GfxRecorder_Start();
    FakeHost_Reset();
    TestFonts_UseBuiltin();
    CHECK(Result_Ignore(Anm_InitText("IPAGothic")));
    Saves_Load();
    Settings_Reset();
    Title_Reset();
    CHECK(Result_Ignore(MusicRoom_Load()));
    CHECK(Result_Ignore(Game_Init()));
    CHECK(Result_Ignore(Loading_Register()));
    M_Frames(264);
    Menu_Select(MENU_CURSOR_PRIMARY, 5);
    CHECK(M_Tick(BUTTONS_MASK_ok));
    M_Frames(42);
    CHECK(Scene_IsOpen(SCENE_MUSIC_ROOM));
    M_CheckDrawn(MENU_ANM_SLOT, 93);
    M_CheckDrawn(MENU_ANM_SLOT, 101);
    M_CheckDrawn(MENU_ANM_SLOT, 171);
    M_CheckDrawn(MENU_ANM_SLOT, 172);
    M_CheckDrawn(0, 41);
    Game_Shutdown();
    MusicRoom_Free();
    Saves_Free();
    Anm_ShutdownText();
    FontRegistry_Reset(false);
    GfxRecorder_Stop();
    Th11Data_Unmount();
}

static void M_RecordSignal(ANM_VM *const vm)
{
    if (vm->pending_interrupt == 3) {
        m_CommentSignals++;
    } else if (vm->pending_interrupt == 1) {
        m_CloseSignals++;
    }
}

TEST(missing_handles_are_safe_and_comment_interrupts_reach_children)
{
    M_Setup();
    M_Browse();
    ANM_VM *const comment = M_Find(0, 41);
    const ANM_ID child_id = Anm_SpawnChild(comment, ANM_SPAWN_PRIMARY_BACK, 42);
    ANM_VM *const child = Anm_Find(child_id);
    child->on_tick = M_RecordSignal;
    m_CommentSignals = 0;
    m_CloseSignals = 0;
    ANM_ID missing_row = M_Find(MENU_ANM_SLOT, 172)->id;
    ANM_ID missing_comment = M_Find(0, 48)->id;
    Anm_Remove(&missing_row);
    Anm_Remove(&missing_comment);
    M_Frames(1);
    M_Press(BUTTONS_MASK_down);
    M_Press(BUTTONS_MASK_ok);
    CHECK_EQ_INT(m_CommentSignals, 1);
    M_Press(BUTTONS_MASK_cancel);
    CHECK_EQ_INT(m_CloseSignals, 1);
    M_Frames(11);
    CHECK(Anm_Find(child_id) == nullptr);
    CHECK(!Scene_IsOpen(SCENE_MUSIC_ROOM));
    M_Teardown();
}
