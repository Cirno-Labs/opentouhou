#include "tests/test.h"
#include "tests/test_allocator.h"
#include "tests/th02/fakes/fake.h"
#include "tests/th02/fakes/performance.h"
#include "tests/th02/fakes/random.h"
#include "tests/th02/fakes/score.h"
#include "tests/th02/th02_session.h"
#include "tests/th02/th02_sound.h"
#include "tests/th02/th02_sprites.h"
#include "tests/th02/th02_video.h"
#include "tests/th02/th02_vsync.h"
#include "th02/assets/loaders/sprites.h"
#include "th02/audio.h"
#include "th02/background.h"
#include "th02/display/draw.h"
#include "th02/display/palette.h"
#include "th02/display/text.h"
#include "th02/display/video.h"
#include "th02/game_manager.h"
#include "th02/player.h"
#include "th02/playfield.h"
#include "th02/session.h"
#include "th02/shots.h"
#include "th02/stage.h"
#include "th02/wait.h"

#include "core/base/arena.h"
#include "core/base/memory.h"
#include "core/io/reader.h"

#include <stdlib.h>
#include <string.h>

typedef struct {
    ARENA arena;

    PALETTE_STATE before_palette;
    GAMEPLAY_ASSETS assets;
    STAGE_ASSETS stage;
    BOMB_ASSETS bomb;
    MAP_SECTION sections[MAP_SECTION_COUNT];
    uint8_t order[3];
    uint8_t pixels[512];
    uint8_t eye[256 * 80];
    bool fix_bomb_transition_overread;
} FIXTURE;

static uint16_t M_FontRow(
    const void *const context, const uint16_t code, const bool wide,
    const uint8_t y)
{
    return 0;
}

static void M_Start(FIXTURE *const fixture)
{
    const FONTS_TRAM_LOADER font = { .row = M_FontRow };
    GameManager_Init(&font);
    GameManager_Begin(
        &fixture->assets, nullptr, 123456,
        fixture->fix_bomb_transition_overread);
    GameManager_BeginStage(
        &fixture->stage, &fixture->assets.patterns, &fixture->bomb);
}

static void M_FixtureInit(FIXTURE *const fixture)
{
    Fake_Reset();
    Draw_ChargerInit();
    Text_InitRam();
    TestVSync_Set(0, 0, 0);
    memset(fixture, 0, sizeof(*fixture));
    Arena_Init(&fixture->arena, "Gameplay test", 2 * 1024 * 1024);
    const ALLOCATOR *const allocator = Arena_Allocator(&fixture->arena);
    Video_Init(allocator);
    Draw_ClipReset();
    Palette_Init();
    TestSession_Set((SESSION) {
        .start_lives = 2,
        .start_bombs = 3,
        .frame = 713,
    });
    Patterns_Init(&fixture->assets.patterns, allocator);
    uint8_t body[32 * 48];
    uint8_t tiny[256];
    memset(body, 5, sizeof(body));
    memset(tiny, 9, sizeof(tiny));
    for (uint16_t slot = 0; slot < 48; slot++) {
        CHECK(Result_Ignore(
            Patterns_Put(&fixture->assets.patterns, slot, 32, 48, body, 0)));
    }
    for (uint16_t slot = 48; slot < 128; slot++) {
        CHECK(Result_Ignore(
            Patterns_Put(&fixture->assets.patterns, slot, 16, 16, tiny, 0)));
        CHECK(Result_Ignore(
            Patterns_ConvertTiny(&fixture->assets.patterns, slot)));
    }
    uint8_t boss[64 * 96];
    memset(boss, 6, sizeof(boss));
    for (uint16_t slot = 128; slot < 164; slot++) {
        CHECK(Result_Ignore(Patterns_Put(
            &fixture->assets.patterns, slot, 64, slot < 148 ? 64 : 96, boss,
            0)));
    }
    memset(fixture->eye, 3, sizeof(fixture->eye));
    fixture->assets.backdrop.image = (PI_IMAGE) {
        .width = 256,
        .height = 80,
        .pixels = fixture->eye,
    };
    memset(fixture->pixels, 7, 256);
    memset(fixture->pixels + 256, 12, 256);
    memset(fixture->sections, 1, sizeof(fixture->sections));
    fixture->stage.background.map.sections = fixture->sections;
    fixture->stage.background.tiles =
        (MPN) { .count = 2, .pixels = fixture->pixels };
    fixture->stage.data.map = fixture->order;
    fixture->stage.data.map_count = 3;
    M_Start(fixture);
}

static void M_FinishReveal(FIXTURE *const f, const INPUT_SAMPLE *const input)
{
    const int32_t session_frame = g_Session->frame;
    for (unsigned i = 0; i < 42; i++) {
        Wait_VSync();
        CHECK_EQ_INT(GameManager_Update(input).result, GAME_MANAGER_RUNNING);
        CHECK_EQ_INT(g_Stage->world.frame, 0);
        CHECK_EQ_INT(g_Session->frame, session_frame);
    }
}

TEST(pause_request_holds_the_frame_until_resumed)
{
    FIXTURE f;
    M_FixtureInit(&f);
    TestVSync_SetFrame(100);
    INPUT_SAMPLE input = {};
    CHECK_EQ_INT(GameManager_Update(&input).result, GAME_MANAGER_RUNNING);
    M_FinishReveal(&f, &input);
    Wait_VSync();
    input.cancel = true;
    GAME_MANAGER_EVENTS events = GameManager_Update(&input);
    CHECK_EQ_INT(events.result, GAME_MANAGER_RUNNING);
    CHECK(events.paused);
    CHECK_EQ_INT(events.keys, GAME_KEY_CANCEL);
    const uint32_t frame = g_Stage->world.frame;
    input.cancel = false;
    Wait_VSync();
    events = GameManager_Update(&input);
    CHECK(events.paused);
    CHECK_EQ_INT(g_Stage->world.keys, GAME_KEY_CANCEL);
    CHECK_EQ_INT(g_Stage->world.frame, frame);
    GameManager_Resume(false, 0);
    for (unsigned i = 0; i < 4 && g_Stage->world.frame == frame; i++) {
        CHECK(!GameManager_Update(&input).paused);
        Wait_VSync();
    }
    CHECK_EQ_INT(g_Stage->world.frame, frame + 1);
    Arena_Free(&f.arena);
}

TEST(stage_entry_keeps_cached_images_alive_through_wait_and_page_swaps)
{
    FIXTURE fixture;
    M_FixtureInit(&fixture);
    const uint8_t pattern_byte = fixture.assets.patterns.entries[0].data[0];
    CHECK_EQ_INT(g_Video->pages[0][144 * VIDEO_WIDTH + 96], 3);
    CHECK_EQ_INT(fake_Score.lives, 2);
    CHECK_EQ_INT(fake_Score.bombs, 3);
    CHECK_EQ_INT(fake_Score.highest, 12345);
    CHECK_EQ_INT(fake_Score.highest_continues, 6);
    CHECK_EQ_INT(g_Session->frame, 713);
    INPUT_SAMPLE input = { .right = true, .shot = true };
    for (size_t frame = 0; frame < 100; frame++) {
        Wait_VSync();
        CHECK_EQ_INT(GameManager_Update(&input).result, GAME_MANAGER_RUNNING);
        CHECK_EQ_INT(g_Stage->world.frame, 0);
    }
    M_FinishReveal(&fixture, &input);
    CHECK_EQ_INT(g_Stage->world.frame, 0);
    CHECK_EQ_INT(g_Player->current.x, 213);
    CHECK_EQ_INT(g_Video->pages[1][32], 12);
    CHECK_EQ_INT(g_Video->pages[0][416], 11);
    CHECK_EQ_INT(g_Shots->slots[0].state, ENTITY_ACTIVE);
    for (size_t frame = 0; frame < 32; frame++) {
        Wait_VSync();
        CHECK_EQ_INT(GameManager_Update(&input).result, GAME_MANAGER_RUNNING);
    }
    CHECK_EQ_INT(g_Stage->world.frame, 32);
    CHECK_EQ_INT(g_Session->frame, 745);
    CHECK_EQ_INT(g_Player->current.x, 357);
    CHECK_EQ_INT(fixture.assets.patterns.entries[0].data[0], pattern_byte);
    CHECK_EQ_INT(fixture.pixels[256], 12);
    Stage_Quit();
    Wait_VSync();
    CHECK_EQ_INT(GameManager_Update(&input).result, GAME_MANAGER_GAME_OVER);
    const uint32_t frame = g_Stage->world.frame;
    CHECK_EQ_INT(GameManager_Update(&input).result, GAME_MANAGER_GAME_OVER);
    CHECK_EQ_INT(g_Stage->world.frame, frame);
    Arena_Free(&fixture.arena);
}

TEST(reentry_rebinds_extra_and_selected_shot_without_reloading)
{
    FIXTURE fixture;
    M_FixtureInit(&fixture);
    for (uint8_t shot = 0; shot < 3; shot++) {
        SESSION session = *g_Session;
        session.stage = fixture.stage.stage = 5;
        session.rank = 4;
        session.shot_type = fixture.bomb.shot_type = shot;
        TestSession_Set(session);
        M_Start(&fixture);
        CHECK_EQ_INT(g_Background->page_scroll.interval, 2);
        CHECK_EQ_INT(g_Stage->world.midboss_row, 200);
        CHECK_EQ_INT(g_Player->option_sprite, 72 + shot);
        CHECK_EQ_INT(g_WaitVSync->count1, 0);
    }
    Arena_Free(&fixture.arena);
}

TEST(stage_waits_for_both_music_and_frame_gates_before_playing_its_song)
{
    for (unsigned late_music = 0; late_music < 2; late_music++) {
        FIXTURE fixture;
        M_FixtureInit(&fixture);
        Fake_Return(Audio_IsSongFaded, 0);
        M_Start(&fixture);
        const INPUT_SAMPLE input = {};
        for (unsigned i = 0; i < 99 + (late_music != 0 ? 37 : 0); i++) {
            Wait_VSync();
            CHECK_EQ_INT(
                GameManager_Update(&input).result, GAME_MANAGER_RUNNING);
            CHECK_EQ_INT(g_Stage->world.frame, 0);
            CHECK_EQ_INT(Fake_CallCount("Audio_SwitchSong"), 0);
        }
        Fake_Return(Audio_IsSongFaded, 1);
        if (late_music == 0) {
            CHECK_EQ_INT(
                GameManager_Update(&input).result, GAME_MANAGER_RUNNING);
            Wait_VSync();
        }
        CHECK_EQ_INT(GameManager_Update(&input).result, GAME_MANAGER_RUNNING);
        M_FinishReveal(&fixture, &input);
        CHECK_EQ_INT(Fake_CallCount("Audio_SwitchSong"), 1);
        Wait_VSync();
        CHECK_EQ_INT(GameManager_Update(&input).result, GAME_MANAGER_RUNNING);
        CHECK_EQ_INT(Fake_CallCount("Audio_SwitchSong"), 1);
        Arena_Free(&fixture.arena);
    }
}

TEST(stage_entry_draws_both_source_strips)
{
    FIXTURE f;
    M_FixtureInit(&f);
    for (unsigned page = 0; page < 2; page++) {
        for (unsigned y = 0; y < 16; y++) {
            for (unsigned x = 0; x < 16; x++) {
                TestVideo_Set(
                    (uint8_t)page, (384 + y) * VIDEO_WIDTH + 624 + x,
                    (uint8_t)(6 + page), 1);
            }
        }
    }
    TestVSync_SetFrame(100);
    const INPUT_SAMPLE input = {};
    CHECK_EQ_INT(GameManager_Update(&input).result, GAME_MANAGER_RUNNING);
    for (unsigned page = 0; page < 2; page++) {
        for (unsigned image = 0; image < TILE_SOURCE_COUNT; image++) {
            CHECK_EQ_INT(
                g_Background->sources[image],
                72 + image / 25 * 2 + image % 25 * 1280);
        }
        CHECK_EQ_INT(g_Video->pages[page][576], 7);
        CHECK_EQ_INT(g_Video->pages[page][16 * VIDEO_WIDTH + 576], 12);
        CHECK_EQ_INT(g_Video->pages[page][384 * VIDEO_WIDTH + 624], 6 + page);
    }
    CHECK_EQ_INT(g_Video->drawing_page, 0);
    CHECK_EQ_INT(g_Video->visible_page, 1);
    CHECK_EQ_INT(g_DrawGrcg->mode, 0);
    CHECK_EQ_INT(g_Stage->world.frame, 0);
    Arena_Free(&f.arena);
}

TEST(world_frames_swap_the_pages_and_leave_no_dirty_tiles)
{
    FIXTURE f;
    M_FixtureInit(&f);
    const INPUT_SAMPLE input = {};
    TestVSync_SetFrame(100);
    CHECK_EQ_INT(GameManager_Update(&input).result, GAME_MANAGER_RUNNING);
    for (unsigned i = 0; i < 41; i++) {
        Wait_VSync();
        CHECK_EQ_INT(GameManager_Update(&input).result, GAME_MANAGER_RUNNING);
    }
    const uint8_t back = g_PlayfieldPages->back;
    const uint8_t front = g_PlayfieldPages->front;
    Wait_VSync();
    CHECK_EQ_INT(GameManager_Update(&input).result, GAME_MANAGER_RUNNING);
    CHECK_EQ_INT(g_Video->visible_page, front);
    CHECK_EQ_INT(g_Video->drawing_page, back);
    CHECK_EQ_INT(g_Stage->world.frame, 0);
    Wait_VSync();
    CHECK_EQ_INT(GameManager_Update(&input).result, GAME_MANAGER_RUNNING);
    CHECK_EQ_INT(g_Video->visible_page, back);
    CHECK_EQ_INT(g_Video->drawing_page, front);
    CHECK_EQ_INT(g_PlayfieldPages->front, back);
    CHECK_EQ_INT(g_PlayfieldPages->back, front);
    CHECK_EQ_INT(g_Stage->world.frame, 1);
    for (unsigned x = 0; x < TILE_COLUMNS; x++) {
        CHECK_EQ_INT(g_Background->cache.columns[x], 0);
        for (unsigned y = 0; y < TILE_ROWS; y++) {
            CHECK_EQ_INT(g_Background->cache.dirty[x][y], 0);
        }
    }
    Arena_Free(&f.arena);
}

typedef struct {
    const char *path;
    uint8_t *bytes;
    size_t size;
} FILE_ENTRY;

typedef struct {
    VFS_SOURCE base;
    FILE_ENTRY files[5];
    TEST_ALLOCATOR *readers;
    int32_t fail_index;
} SOURCE;

typedef struct {
    uint8_t bytes[64];
    size_t size;
    size_t bits;
} PI_BUILDER;

static bool M_Contains(const VFS_SOURCE *const source, const char *const path)
{
    const SOURCE *const data = (const SOURCE *)source;
    for (size_t i = 0; i < ARRAY_SIZE(data->files); i++) {
        if (strcmp(data->files[i].path, path) == 0) {
            return true;
        }
    }
    return false;
}

static RESULT M_Open(
    VFS_SOURCE *const source, const char *const path, const VFS_MODE mode,
    READER *const out)
{
    SOURCE *const data = (SOURCE *)source;
    for (size_t i = 0; i < ARRAY_SIZE(data->files); i++) {
        if (strcmp(data->files[i].path, path) != 0) {
            continue;
        }
        FAIL_IF((int32_t)i == data->fail_index, "Synthetic resource failure");
        uint8_t *const bytes =
            Allocator_Alloc(&data->readers->allocator, data->files[i].size);
        memcpy(bytes, data->files[i].bytes, data->files[i].size);
        Reader_OpenOwnedBuffer(
            out, bytes, data->files[i].size, &data->readers->allocator,
            nullptr);
        return OK;
    }
    return FAIL("Unknown synthetic resource");
}

static void M_Close(VFS_SOURCE *const source)
{
    SOURCE *const data = (SOURCE *)source;
    for (size_t i = 0; i < ARRAY_SIZE(data->files); i++) {
        Mem_Free(data->files[i].bytes);
    }
    Mem_Free(data);
}

static const VFS_SOURCE_FUNCS m_Funcs = {
    .contains = M_Contains,
    .open = M_Open,
    .close = M_Close,
};

static void M_U16(uint8_t *const bytes, const uint16_t value)
{
    bytes[0] = (uint8_t)value;
    bytes[1] = (uint8_t)(value >> 8);
}

static FILE_ENTRY M_File(
    const char *const path, const uint16_t width, const uint16_t height,
    const uint16_t count, const bool mono)
{
    const size_t header = mono ? 32 : 80;
    const size_t size =
        header + (size_t)width * height * count / (mono ? 8 : 2);
    uint8_t *const bytes = Mem_AllocZ(size);
    memcpy(bytes, "BFNT\x1a", 5);
    bytes[5] = mono ? 0 : 0x83;
    M_U16(bytes + 8, width);
    M_U16(bytes + 10, height);
    M_U16(bytes + 14, count - 1);
    if (mono) {
        bytes[32] = 0x80;
    } else {
        for (size_t i = 0; i < 16; i++) {
            bytes[32 + i * 3] = 0x10;
            bytes[33 + i * 3] = 0x20;
            bytes[34 + i * 3] = 0x30;
        }
        memset(bytes + header, 0x11, size - header);
        bytes[header] = 0x01;
    }
    return (FILE_ENTRY) { path, bytes, size };
}

static void M_Bits(PI_BUILDER *const image, const char *const bits)
{
    for (const char *p = bits; *p != '\0'; p++) {
        if (image->bits % 8 == 0) {
            image->bytes[image->size++] = 0;
        }
        if (*p == '1') {
            image->bytes[image->size - 1] |= 0x80 >> (image->bits % 8);
        }
        image->bits++;
    }
}

static FILE_ENTRY M_Backdrop(const bool wrong_size)
{
    const uint16_t width = wrong_size ? 2 : 256;
    const uint16_t height = wrong_size ? 1 : 80;
    PI_BUILDER image = {
        .bytes = { 'P', 'i', 0x1a, 0, 0x80, 1, 2, 4, 'P', 'C', '9', '8', 0, 0 },
        .size = 18,
    };
    image.bytes[14] = (uint8_t)(width >> 8);
    image.bytes[15] = (uint8_t)width;
    image.bytes[16] = (uint8_t)(height >> 8);
    image.bytes[17] = (uint8_t)height;
    M_Bits(&image, "01111100100");
    const uint32_t pairs = (uint32_t)width * height / 2;
    int32_t exponent = 0;
    for (uint32_t rest = pairs; rest > 1; rest >>= 1) {
        M_Bits(&image, "1");
        exponent++;
    }
    M_Bits(&image, "0");
    for (int32_t bit = exponent - 1; bit >= 0; bit--) {
        M_Bits(&image, (pairs & (1u << bit)) != 0 ? "1" : "0");
    }
    uint8_t *const bytes = Mem_Alloc(image.size);
    memcpy(bytes, image.bytes, image.size);
    return (FILE_ENTRY) { "eye.pi", bytes, image.size };
}

static SOURCE *M_Source(TEST_ALLOCATOR *const readers)
{
    SOURCE *const source = Mem_AllocZ(sizeof(*source));
    source->base.funcs = &m_Funcs;
    source->base.name = "synthetic gameplay";
    source->readers = readers;
    source->fail_index = -1;
    source->files[0] = M_File("miko.bft", 32, 48, 10, false);
    source->files[1] = M_File("miko32.bft", 32, 32, 38, false);
    source->files[2] = M_File("miko16.bft", 16, 16, 80, false);
    source->files[3] = M_File("mikoft.bft", 16, 16, 256, true);
    source->files[4] = M_Backdrop(false);
    return source;
}

static void M_Empty(const GAMEPLAY_ASSETS *const assets)
{
    const uint8_t *const bytes = (const uint8_t *)assets;
    for (size_t i = 0; i < sizeof(*assets); i++) {
        CHECK_EQ_INT(bytes[i], 0);
    }
}

TEST(cache_outlives_namespace_and_program)
{
    TEST_ALLOCATOR readers;
    TestAllocator_Init(&readers);
    ARENA arena;
    Arena_Init(&arena, "gameplay assets", 16 * 1024 * 1024);
    SOURCE *const source = M_Source(&readers);
    VFS *const files = Vfs_Create(&g_HeapAllocator);
    Vfs_MountSource(files, "", &source->base, 0);
    CHECK(IS_OK(Vfs_MountDir(files, "", getenv("TEST_SPRITE_DIR"), -1, false)));
    GAMEPLAY_ASSETS *const assets = Mem_AllocZ(sizeof(*assets));
    CHECK(Result_Log(
        Sprites_LoadGameplay(files, Arena_Allocator(&arena), assets),
        LOG_LEVEL_ERROR));
    CHECK_EQ_INT(readers.live_blocks, 0);
    CHECK_EQ_INT(readers.size_errors, 0);
    Vfs_Destroy(files);
    CHECK_EQ_INT(assets->patterns.next, 128);
    CHECK_EQ_INT(assets->backdrop.image.width, 256);
    CHECK_EQ_INT(assets->backdrop.image.height, 80);
    for (size_t i = 0; i < 256 * 80; i++) {
        CHECK_EQ_INT(assets->backdrop.image.pixels[i], i % 2 == 0 ? 1 : 14);
    }
    CHECK_EQ_INT(assets->patterns.entries[0].size, 0x0430);
    CHECK_EQ_INT(assets->patterns.entries[10].size, 0x0420);
    CHECK_EQ_INT(assets->patterns.entries[48].size, 0x0210);
    CHECK_EQ_INT(assets->patterns.entries[0].data[0], 0x7f);
    for (uint16_t slot = 48; slot < 128; slot++) {
        CHECK_EQ_INT(assets->patterns.entries[slot].data[0], 0x80);
        CHECK_EQ_INT(assets->patterns.entries[slot].data[1], 1);
        CHECK_EQ_INT(assets->patterns.entries[slot].data[34], 0);
        CHECK_EQ_INT(assets->patterns.entries[slot].data[35], 0);
    }
    CHECK_EQ_INT(assets->gaiji.rows[0][0], 0x8000);
    CHECK_EQ_INT(assets->numbers.rows[12][7], 0);
    CHECK_EQ_INT(assets->sparks.rows[7][7][7], 0x7800);
    CHECK_EQ_INT(assets->bullets.rows[7][7], 0x7800);
    CHECK(assets->has_sprite_palette);
    CHECK_EQ_INT(assets->sprite_palette[3].red, 0x20);
    CHECK_EQ_INT(assets->sprite_palette[3].green, 0x30);
    CHECK_EQ_INT(assets->sprite_palette[3].blue, 0x10);
    Mem_Free(assets);
    Arena_Free(&arena);
}

TEST(every_open_and_decode_failure_closes_readers_and_frees_partial_cache)
{
    TEST_ALLOCATOR readers;
    TEST_ALLOCATOR patterns;
    TestAllocator_Init(&readers);
    TestAllocator_Init(&patterns);
    GAMEPLAY_ASSETS *const assets = Mem_AllocZ(sizeof(*assets));
    for (int32_t failure = 0; failure < 11; failure++) {
        SOURCE *const source = M_Source(&readers);
        VFS *const files = Vfs_Create(&g_HeapAllocator);
        Vfs_MountSource(files, "", &source->base, 0);
        CHECK(IS_OK(
            Vfs_MountDir(files, "", getenv("TEST_SPRITE_DIR"), -1, false)));
        if (failure < 4) {
            source->fail_index = failure;
        } else if (failure == 4) {
            source->files[2].size = 31;
        } else if (failure == 5) {
            M_U16(source->files[1].bytes + 8, 24);
        } else if (failure == 6) {
            source->files[2].bytes[80] = 0x12;
            source->files[2].bytes[81] = 0x34;
            source->files[2].bytes[82] = 0x50;
        } else if (failure == 7) {
            M_U16(source->files[3].bytes + 12, 1);
            M_U16(source->files[3].bytes + 14, 256);
        } else if (failure == 8) {
            source->fail_index = 4;
        } else if (failure == 9) {
            source->files[4].size = 2;
        } else {
            Mem_Free(source->files[4].bytes);
            source->files[4] = M_Backdrop(true);
        }
        CHECK(!Result_Ignore(
            Sprites_LoadGameplay(files, &patterns.allocator, assets)));
        M_Empty(assets);
        CHECK_EQ_INT(patterns.live_blocks, 0);
        CHECK_EQ_INT(patterns.live_bytes, 0);
        CHECK_EQ_INT(readers.live_blocks, 0);
        Vfs_Destroy(files);
    }
    CHECK_EQ_INT(readers.size_errors, 0);
    CHECK_EQ_INT(patterns.size_errors, 0);
    Mem_Free(assets);
}

TEST(backdrop_draw_uses_owned_pixels_and_keeps_live_video_state)
{
    TEST_ALLOCATOR readers;
    TEST_ALLOCATOR owned;
    TestAllocator_Init(&readers);
    TestAllocator_Init(&owned);
    SOURCE *const source = M_Source(&readers);
    VFS *const files = Vfs_Create(&g_HeapAllocator);
    Vfs_MountSource(files, "", &source->base, 0);
    CHECK(IS_OK(Vfs_MountDir(files, "", getenv("TEST_SPRITE_DIR"), -1, false)));
    STAGE_BACKDROP backdrop;
    CHECK(Result_Ignore(
        Pictures_LoadBackdrop(files, &owned.allocator, &backdrop)));
    Vfs_Destroy(files);
    CHECK_EQ_INT(readers.live_blocks, 0);
    backdrop.image.has_position = true;
    backdrop.image.x = 8;
    backdrop.image.y = 16;
    backdrop.image.transparent = 14;
    TestVideo_Init();
    TestVideo_Fill(0, 3);
    TestVideo_Fill(1, 3);
    Video_AccessPage(1);
    Video_ShowPage(0);
    Video_SetSplit(200, 1234, 5678);
    // Video_PutImage8 only clips rows by g_DrawClip->top/bottom; no preset's
    // bounds fall inside this backdrop's own 144..223 row range, so the
    // old arbitrary 160..175 band it tested is unreachable with a real
    // clip state. Draw_ClipReset() draws the backdrop whole instead; the
    // general row-clipping behaviour of Video_PutImage8 itself is still
    // pinned in test_th02_video.c with a local CLIP.
    Draw_ClipReset();

    Draw_ChargerInit();
    const GRCG charger_before = *g_DrawGrcg;

    Palette_Init();
    Palette_SetToneQuiet(50);
    Background_DrawBackdrop(&backdrop);
    CHECK_EQ_INT(g_Palette->tone, 50);
    CHECK_EQ_INT(g_Video->drawing_page, 1);
    CHECK_EQ_INT(g_Video->visible_page, 0);
    CHECK_EQ_INT(g_Video->first_lines, 200);
    CHECK_EQ_INT(g_Video->first_address, 1234);
    CHECK_EQ_INT(g_Video->second_address, 5678);
    CHECK(memcmp(g_DrawGrcg, &charger_before, sizeof(*g_DrawGrcg)) == 0);
    for (size_t i = 0; i < VIDEO_PAGE_SIZE; i++) {
        CHECK_EQ_INT(g_Video->pages[0][i], 3);
        const size_t x = i % VIDEO_WIDTH;
        const size_t y = i / VIDEO_WIDTH;
        const bool drawn = x >= 96 && x < 352 && y >= 144 && y <= 223;
        CHECK_EQ_INT(g_Video->pages[1][i], drawn ? (x % 2 == 0 ? 1 : 14) : 3);
    }
    CHECK_EQ_INT(owned.live_blocks, 1);
    Pictures_FreeBackdrop(&backdrop);
    Pictures_FreeBackdrop(&backdrop);
    CHECK_EQ_INT(owned.live_blocks, 0);
    CHECK_EQ_INT(owned.size_errors, 0);
    TestVideo_Free();
}
