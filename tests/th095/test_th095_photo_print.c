#include "tests/gfx_recorder.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th095/th095_anm_builder.h"
#include "tests/th095/th095_data.h"
#include "tests/th095/th095_player_data.h"
#include "th095/anm.h"
#include "th095/ascii.h"
#include "th095/buttons.h"
#include "th095/game_time.h"
#include "th095/photo/print.h"
#include "th095/player.h"
#include "th095/progress.h"
#include "th095/render.h"
#include "th095/replay.h"
#include "th095/saves.h"
#include "th095/session.h"

#include "core/base/memory.h"
#include "core/gfx.h"
#include "core/host/null.h"
#include "core/io/writer.h"
#include "stg/chain.h"
#include "stg/replay_files.h"

#include <math.h>

static const TH095_DATA_FILE m_Version = { "th095_0102a.ver", "0102a" };
static const BUTTONS_SAMPLE m_Still = {};

#define M_FRONT_SCRIPTS 13
#define M_MAX_QUADS 32

// A quad of photo.anm's sprites: its sprite, from its cell of 8 by 8 in
// the texture of 64, its middle and its color.
typedef struct {
    int32_t sprite;
    float x;
    float y;
    GFX_COLOR color;
} M_QUAD;

static char *m_Directory;

// Writes front.anm: each script shows sprite 0 and holds.
static void M_WriteFront(void)
{
    ANM_BUILDER builder;
    AnmBuilder_Init(&builder);
    ANM_BUILDER_ANM *const anm = AnmBuilder_Add(&builder, 64, 64, "@");
    AnmBuilder_AddSprite(anm, 0, 0.0f, 0.0f, 8.0f, 8.0f);
    const uint32_t args[1] = { 0 };
    for (int32_t i = 0; i < M_FRONT_SCRIPTS; i++) {
        const int32_t script = AnmBuilder_BeginScript(anm, i);
        AnmBuilder_Instr(anm, script, 3, 0, 0, args, 1);
        AnmBuilder_Instr(anm, script, 63, 0, 0, args, 0);
        AnmBuilder_End(anm, script);
    }
    AnmBuilder_WriteFile(&builder, m_Directory, "front.anm");
}

// Registers Aya, the print and the album; Aya enters over 61 calcs.
static void M_Setup(const char *const case_name)
{
    m_Directory = TestDir_Prepare(case_name);
    Th095Data_WriteArchive(m_Directory, &m_Version, 1);
    Th095PlayerData_Write(m_Directory, TH095_PLAYER_SHT_SIZE);
    M_WriteFront();
    GfxRecorder_Start();
    CHECK(Result_Log(Th095Data_Mount(m_Directory), LOG_LEVEL_ERROR));
    GameTime_Resume();
    Chain_Init();
    Anm_Init(&g_HeapAllocator);
    Render_Reset();
    Progress_Reset();
    Session_Reset();
    Session_StartScene();
    const int32_t front = PHOTO_PRINT_FRONT_SLOT;
    CHECK(Result_Log(Anm_Load(front, "front.anm"), LOG_LEVEL_ERROR));
    CHECK(Result_Log(PlayerCamera_Load(), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Player_Load(), LOG_LEVEL_ERROR));
    CHECK(Result_Log(PhotoPrint_Register(), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Player_Register(nullptr), LOG_LEVEL_ERROR));
}

static void M_Teardown(void)
{
    PhotoPrint_Remove();
    Player_Remove();
    Chain_Shutdown();
    Anm_Shutdown();
    Th095Data_Unmount();
    GfxRecorder_Stop();
    GameTime_Resume();
    Mem_Free(m_Directory);
}

static void M_Run(const int32_t calcs)
{
    for (int32_t i = 0; i < calcs; i++) {
        Buttons_Latch(&m_Still);
        Buttons_Update();
        Buttons_TakeLive();
        Chain_RunCalc();
    }
}

static PHOTO_SCORE M_Photo(const int32_t score, const uint32_t flags)
{
    return (PHOTO_SCORE) {
        .score = score,
        .distance_rate = 1.7f,
        .flags = flags,
    };
}

// Updates the VM lists and returns the first VM of file running script,
// or nullptr.
static const ANM_VM *M_FindScript(const int32_t file, const int32_t script)
{
    Anm_Update();
    for (int32_t layer = 0; layer < ANM_LAYER_COUNT; layer++) {
        const ANM_VM *vm = Anm_GetLayer(layer);
        for (; vm != nullptr; vm = vm->next_in_layer) {
            if (vm->file == file && vm->script_index == script) {
                return vm;
            }
        }
    }
    return nullptr;
}

// Draws a frame and fills quads with the quads of photo.anm's sprites, in
// the order they draw; returns how many.
static int32_t M_DrawPhotoSprites(M_QUAD quads[M_MAX_QUADS])
{
    const int32_t texture = ANM_SLOT_TEXTURE(PHOTO_PRINT_ANM_SLOT, 0);
    const GFX_TEXTURE *const sprites = Anm_GetTexture(texture);
    Gfx_BeginTick((GFX_COLOR) {});
    Chain_RunDraw();
    Gfx_EndTick();
    int32_t count = 0;
    for (int32_t i = 0; i < GfxRecorder_QuadCount(); i++) {
        const GFX_RECORDED_QUAD *const quad = GfxRecorder_Quad(i);
        if (quad->texture != sprites || count >= M_MAX_QUADS) {
            continue;
        }
        const GFX_VERTEX *const v = quad->vertices;
        const int32_t column = (int32_t)(v[0].uv.x * 8.0f + 0.25f);
        const int32_t row = (int32_t)(v[0].uv.y * 8.0f + 0.25f);
        quads[count++] = (M_QUAD) {
            .sprite = row * 8 + column,
            .x = (v[0].position.x + v[1].position.x) / 2.0f,
            .y = (v[0].position.y + v[2].position.y) / 2.0f,
            .color = v[0].color,
        };
    }
    return count;
}

// Returns whether quad shows sprite with its middle within half a pixel
// of x and y.
static bool M_Shows(
    const M_QUAD *const quad, const int32_t sprite, const float x,
    const float y)
{
    return quad->sprite == sprite && fabsf(quad->x - x) <= 0.5f
        && fabsf(quad->y - y) <= 0.5f;
}

TEST(the_album_shows_a_star_per_photo_of_the_limit)
{
    M_Setup("album");
    PhotoPrint_SetAlbumSize(7);
    M_Run(1);
    bool seen[10] = {};
    int32_t stars = 0;
    Anm_Update();
    for (int32_t layer = 0; layer < ANM_LAYER_COUNT; layer++) {
        const ANM_VM *vm = Anm_GetLayer(layer);
        for (; vm != nullptr; vm = vm->next_in_layer) {
            if (vm->file != PHOTO_PRINT_FRONT_SLOT || vm->script_index != 12) {
                continue;
            }
            const bool right = vm->pos_offset.x == 576.0f;
            CHECK(right || vm->pos_offset.x == 64.0f);
            const int32_t row = (int32_t)((400.0f - vm->pos_offset.y) / 80.0f);
            CHECK(vm->pos_offset.y == 400.0f - (float)row * 80.0f);
            seen[(right ? 5 : 0) + row] = true;
            stars++;
        }
    }
    CHECK_EQ_INT(stars, 7);
    for (int32_t i = 0; i < 7; i++) {
        CHECK(seen[i]);
    }
    M_Teardown();
}

TEST(a_scoring_photo_pops_its_score_up_over_its_place_in_the_album)
{
    M_Setup("popup");
    M_Run(61);
    const PHOTO_SCORE photo = M_Photo(4560, PHOTO_SCORE_TARGET);
    PhotoPrint_Show(6, (VEC3) { 0.0f, 200.0f, 0.0f }, 80, 60, &photo);
    M_QUAD quads[M_MAX_QUADS];
    // The breakdown's row of four sprites, then 004560: the two leading
    // zeros left out, in yellow, as the scene has no best shot yet.
    CHECK_EQ_INT(M_DrawPhotoSprites(quads), 4 + 4);
    const float y = 440.0f - 80.0f;
    CHECK(M_Shows(&quads[4], 0x0f + 4, 576.0f + 2 * 9.0f, y));
    CHECK(M_Shows(&quads[5], 0x0f + 5, 576.0f + 3 * 9.0f, y));
    CHECK(M_Shows(&quads[6], 0x0f + 6, 576.0f + 4 * 9.0f, y));
    CHECK(M_Shows(&quads[7], 0x0f + 0, 576.0f + 5 * 9.0f, y));
    CHECK_EQ_INT(quads[7].color.red, 0xff);
    CHECK_EQ_INT(quads[7].color.green, 0xff);
    CHECK_EQ_INT(quads[7].color.blue, 0x00);
    M_Teardown();
}

TEST(the_breakdown_lists_the_bonuses_and_the_rates_away_from_aya)
{
    M_Setup("breakdown");
    M_Run(61);
    const uint32_t flags =
        PHOTO_SCORE_RED | PHOTO_SCORE_TARGET | PHOTO_SCORE_TWO_SHOT;
    const PHOTO_SCORE photo = M_Photo(1000, flags);
    PhotoPrint_Show(PHOTO_PRINT_UNNUMBERED, (VEC3) {}, 80, 60, &photo);
    M_QUAD quads[M_MAX_QUADS];
    CHECK_EQ_INT(M_DrawPhotoSprites(quads), 12);
    // Aya stands low in the middle: the breakdown starts on the left, with
    // Red Shot 300, then Boss Shot 1.7 and Two Shot 1.5.
    CHECK(M_Shows(&quads[0], 0x25, 160.0f, 96.0f));
    CHECK(M_Shows(&quads[1], 0x0f + 3, 160.0f + 90.0f + 9.0f, 96.0f));
    CHECK(M_Shows(&quads[3], 0x0f + 0, 160.0f + 90.0f + 27.0f, 96.0f));
    CHECK(M_Shows(&quads[4], 0x1f, 160.0f, 108.0f));
    CHECK(M_Shows(&quads[5], 0x0f + 1, 160.0f + 99.0f, 108.0f));
    CHECK(M_Shows(&quads[6], 0x1a, 160.0f + 108.0f, 108.0f));
    CHECK(M_Shows(&quads[7], 0x0f + 7, 160.0f + 117.0f, 108.0f));
    CHECK(M_Shows(&quads[8], 0x21, 160.0f, 120.0f));
    CHECK(M_Shows(&quads[11], 0x0f + 5, 160.0f + 117.0f, 120.0f));
    M_Teardown();
}

TEST(the_print_shows_on_the_first_frame_and_files_on_the_last)
{
    M_Setup("print");
    PhotoPrint_SetAlbumSize(3);
    M_Run(61);
    const PHOTO_SCORE photo = M_Photo(500, PHOTO_SCORE_TARGET);
    PhotoPrint_Show(1, (VEC3) { 0.0f, 200.0f, 0.0f }, 80, 60, &photo);
    M_Run(1);
    CHECK(M_FindScript(PHOTO_PRINT_ANM_SLOT, 2) == nullptr);
    CHECK(PhotoPrint_IsCaptureFrame());
    CHECK(g_AsciiText->hides_late_strings);
    M_Run(1);
    CHECK(!g_AsciiText->hides_late_strings);
    const ANM_VM *const print = M_FindScript(PHOTO_PRINT_ANM_SLOT, 2);
    CHECK(print != nullptr);
    CHECK(print->sprite_width == 80.0f);
    CHECK(print->sprite_height == 60.0f);
    CHECK(print->pos_offset.x == 320.0f);
    CHECK_EQ_INT(g_PhotoPrint->shutter, PHOTO_PRINT_SHUTTER_SHOWING);
    CHECK(M_FindScript(PHOTO_PRINT_FRONT_SLOT, 10) == nullptr);
    M_Run(34);
    CHECK_EQ_INT(g_PhotoPrint->shutter, PHOTO_PRINT_SHUTTER_CLOSED);
    // The filed star and its glint show over the print.
    const ANM_VM *const star = M_FindScript(PHOTO_PRINT_FRONT_SLOT, 10);
    CHECK(star != nullptr);
    const ANM_VM *const glint = M_FindScript(PHOTO_PRINT_FRONT_SLOT, 11);
    CHECK(glint != nullptr);
    CHECK(glint->pos_offset.y == star->pos_offset.y - 6.0f);
    CHECK_EQ_INT(g_Session->score, 500);
    M_Teardown();
}

TEST(stepping_the_album_runs_its_prints)
{
    M_Setup("step_album");
    PhotoPrint_SetAlbumSize(3);
    M_Run(61);
    const PHOTO_SCORE photo = M_Photo(500, PHOTO_SCORE_TARGET);
    PhotoPrint_Show(1, (VEC3) { 0.0f, 200.0f, 0.0f }, 80, 60, &photo);
    M_Run(36);
    const ANM_VM *const print = M_FindScript(PHOTO_PRINT_ANM_SLOT, 2);
    CHECK(print != nullptr);
    // The pulse waits for the print's next frame, which the step runs.
    PhotoPrint_Pulse(1, true);
    CHECK(print->pending_interrupt != 0);
    PhotoPrint_StepAlbum();
    CHECK_EQ_INT(print->pending_interrupt, 0);
    M_Teardown();
}

TEST(a_blank_photo_prints_64_by_48_outside_the_album)
{
    M_Setup("blank");
    M_Run(61);
    const PHOTO_SCORE photo = {};
    const int32_t slot = PHOTO_PRINT_UNNUMBERED;
    PhotoPrint_Show(slot, (VEC3) { 0.0f, 200.0f, 0.0f }, 0, 0, &photo);
    M_Run(2);
    const ANM_VM *const print = M_FindScript(PHOTO_PRINT_ANM_SLOT, 2 * slot);
    CHECK(print != nullptr);
    CHECK(print->sprite_width == 64.0f);
    CHECK(print->sprite_height == 48.0f);
    M_Teardown();
}

// Reads the best shot of the session's scene from the user folder.
static BEST_SHOT M_ReadBestShot(void)
{
    BEST_SHOT shot;
    const int32_t level = g_Session->level;
    const int32_t scene = g_Session->scene;
    CHECK(Result_Log(Saves_GetBestShot(level, scene, &shot), LOG_LEVEL_ERROR));
    return shot;
}

TEST(a_saved_best_shot_reads_back_as_its_record_checks_it)
{
    M_Setup("best_shot");
    CHECK(Result_Ignore(NullHost_OpenFiles(nullptr, m_Directory)));
    Saves_Load();
    PhotoPrint_SetAlbumSize(3);
    M_Run(61);
    const PHOTO_SCORE photo = M_Photo(500, PHOTO_SCORE_TARGET);
    // The test's photo.anm has one texture of 64 by 64 pixels.
    PhotoPrint_Show(0, (VEC3) { 0.0f, 200.0f, 0.0f }, 40, 30, &photo);
    M_Run(36);
    PhotoPrint_SaveBestShot(0);
    CHECK(Result_Log(Saves_Write(), LOG_LEVEL_ERROR));
    Saves_Load();
    BEST_SHOT shot = M_ReadBestShot();
    CHECK_EQ_INT(shot.format, BEST_SHOT_FORMAT_COMMENT_PIXELS);
    CHECK_EQ_INT(shot.level, g_Session->level + 1);
    CHECK_EQ_INT(shot.scene, g_Session->scene + 1);
    CHECK_EQ_INT(shot.width, 40);
    CHECK_EQ_INT(shot.height, 30);
    CHECK_EQ_INT(shot.score, 500);
    // The print's border is white.
    for (int32_t i = 0; i < shot.bytes_per_pixel; i++) {
        CHECK_EQ_INT(shot.pixels[i], 0xff);
    }
    const SCORE_RECORD *const record =
        Progress_GetRecord(g_Session->level, g_Session->scene);
    CHECK(record->saved);
    CHECK_EQ_INT(record->best_shot.score, 500);
    CHECK(record->best_shot.distance_rate == 1.7f);
    // The photo takes the null host's date.
    CHECK_EQ_INT(record->best_shot_time, 0);
    CHECK_EQ_INT(Saves_ChecksumBestShot(&shot), record->best_shot_checksum);
    Saves_FreeBestShot(&shot);
    Saves_Free();
    NullHost_CloseFiles();
    M_Teardown();
}

#define M_REPLAY_PATH "replay/th95_01.rpy"

// Records an empty replay and starts playing it.
static void M_StartPlayback(void)
{
    Replay_Select(nullptr);
    CHECK(Result_Log(Replay_Register(), LOG_LEVEL_ERROR));
    WRITER writer;
    Writer_OpenBuffer(&writer, &g_HeapAllocator, nullptr);
    const REPLAY_SAVE_INFO info = { .name = "AYA", .date = 1 };
    CHECK(Result_Log(Replay_Save(&writer, &info), LOG_LEVEL_ERROR));
    Replay_Discard();
    const size_t size = Writer_Tell(&writer);
    size_t capacity = 0;
    uint8_t *const data = Writer_TakeBuffer(&writer, &capacity);
    CHECK(Result_Ignore(Writer_Close(&writer)));
    ReplayFiles_Add(M_REPLAY_PATH, Mem_Dup(data, size), size);
    Allocator_Free(&g_HeapAllocator, data, capacity);
    Replay_Select(M_REPLAY_PATH);
    CHECK(Result_Log(Replay_Register(), LOG_LEVEL_ERROR));
    CHECK(Replay_IsPlaying());
}

TEST(a_photo_in_a_replay_leaves_the_record_alone)
{
    M_Setup("replay_record");
    CHECK(Result_Ignore(NullHost_OpenFiles(nullptr, m_Directory)));
    Saves_Load();
    PhotoPrint_SetAlbumSize(3);
    M_StartPlayback();
    M_Run(61);
    const SCORE_RECORD *const record =
        Progress_GetRecord(g_Session->level, g_Session->scene);
    const VEC3 center = { 0.0f, 200.0f, 0.0f };
    PHOTO_SCORE photo = M_Photo(500, PHOTO_SCORE_TARGET);
    PhotoPrint_Show(0, center, 40, 30, &photo);
    M_Run(36);
    CHECK_EQ_INT(record->best_shot.score, 0);
    CHECK_EQ_INT(record->attempts, 0);
    Replay_Discard();
    Replay_Select(nullptr);
    ReplayFiles_Clear();
    Saves_Free();
    NullHost_CloseFiles();
    M_Teardown();
}

TEST(a_photo_above_the_best_shot_replaces_it_unless_it_is_locked)
{
    M_Setup("replace");
    CHECK(Result_Ignore(NullHost_OpenFiles(nullptr, m_Directory)));
    Saves_Load();
    PhotoPrint_SetAlbumSize(3);
    M_Run(61);
    const SCORE_RECORD *const record =
        Progress_GetRecord(g_Session->level, g_Session->scene);
    const VEC3 center = { 0.0f, 200.0f, 0.0f };
    PHOTO_SCORE photo = M_Photo(500, PHOTO_SCORE_TARGET);
    PhotoPrint_Show(0, center, 40, 30, &photo);
    M_Run(2);
    CHECK_EQ_INT(record->best_shot.score, 0);
    // The best shot is replaced on the flash frame.
    M_Run(1);
    CHECK_EQ_INT(record->best_shot.score, 500);
    BEST_SHOT shot = M_ReadBestShot();
    CHECK_EQ_INT(shot.score, 500);
    Saves_FreeBestShot(&shot);
    M_Run(33);
    photo = M_Photo(400, PHOTO_SCORE_TARGET);
    PhotoPrint_Show(1, center, 40, 30, &photo);
    M_Run(36);
    CHECK_EQ_INT(record->best_shot.score, 500);
    Progress_ToggleBestShotLock(g_Session->level, g_Session->scene);
    photo = M_Photo(900, PHOTO_SCORE_TARGET);
    PhotoPrint_Show(2, center, 40, 30, &photo);
    M_Run(36);
    CHECK_EQ_INT(record->best_shot.score, 500);
    Saves_Free();
    NullHost_CloseFiles();
    M_Teardown();
}
