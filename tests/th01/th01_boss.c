#include "tests/th01/th01_boss.h"

#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th01/th01_world.h"
#include "th01/assets/loaders/font_assets.h"
#include "th01/display/text.h"
#include "th01/display/video.h"
#include "th01/input.h"
#include "th01/stage_timer.h"
#include "th01/wait.h"

#include "core/base/memory.h"
#include "core/base/utils.h"
#include "core/vfs.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    uint8_t *bytes;
    size_t size;
    size_t bit_count;
} M_FILE;

static M_FILE M_Open(const size_t capacity)
{
    return (M_FILE) { .bytes = Mem_AllocZ(capacity) };
}

static void M_Byte(M_FILE *const file, const uint8_t value)
{
    file->bytes[file->size++] = value;
}

static void M_Bytes(
    M_FILE *const file, const void *const data, const size_t size)
{
    memcpy(file->bytes + file->size, data, size);
    file->size += size;
}

static void M_Fill(M_FILE *const file, const uint8_t value, const size_t size)
{
    memset(file->bytes + file->size, value, size);
    file->size += size;
}

static void M_Word(M_FILE *const file, const uint16_t value)
{
    M_Byte(file, value);
    M_Byte(file, value >> 8);
}

static void M_Dword(M_FILE *const file, const uint32_t value)
{
    M_Word(file, value);
    M_Word(file, value >> 16);
}

static void M_Bits(M_FILE *const file, const char *text)
{
    while (*text != '\0') {
        if (file->bit_count % 8 == 0) {
            M_Byte(file, 0);
        }
        if (*text++ == '1') {
            file->bytes[file->size - 1] |= 0x80 >> (file->bit_count % 8);
        }
        file->bit_count++;
    }
}

static void M_Close(
    M_FILE *const file, const char *const directory, const char *const name)
{
    char *const path = TestDir_Join(directory, name);
    TestDir_Write(path, file->bytes, file->size);
    Mem_Free(path);
    Mem_Free(file->bytes);
}

static void M_WritePi(const char *const directory, const char *const name)
{
    M_FILE file = M_Open(256);
    M_Bytes(&file, "Pi\x1a", 4);
    M_Byte(&file, 0);
    M_Bytes(&file, "\x01\x02\x04PC98\x00\x00", 9);
    M_Bytes(&file, "\x02\x80\x01\x90", 4);
    M_Fill(&file, 0, 48);
    // Two literal pixels, then one copy of the pair before them that runs
    // to the end of the 640 by 400 image.
    M_Bits(&file, "011111001");
    M_Bits(&file, "00");
    const uint32_t pairs = VIDEO_WIDTH * VIDEO_HEIGHT / 2;
    int32_t exponent = 0;
    for (uint32_t rest = pairs; rest > 1; rest >>= 1) {
        M_Bits(&file, "1");
        exponent++;
    }
    M_Bits(&file, "0");
    for (int32_t bit = exponent - 1; bit >= 0; bit--) {
        M_Bits(&file, (pairs & (1u << bit)) != 0 ? "1" : "0");
    }
    M_Close(&file, directory, name);
}

static void M_WritePtn(
    const char *const directory, const char *const name, const int32_t count)
{
    M_FILE file = M_Open(54 + (size_t)count * 513);
    M_Bytes(&file, "HPTN", 4);
    M_Byte(&file, 1);
    M_Byte(&file, count);
    M_Fill(&file, 0, 48);
    for (int32_t image = 0; image < count; image++) {
        M_Byte(&file, 0);
        M_Fill(&file, 0xff, 512);
    }
    M_Close(&file, directory, name);
}

static void M_WriteGrc(
    const char *const directory, const char *const name, const int32_t count)
{
    M_FILE file = M_Open(64 + (size_t)count * 4 * 32);
    M_Bytes(&file, "GRCG", 4);
    M_Word(&file, 4);
    M_Word(&file, 32);
    M_Byte(&file, count);
    M_Fill(&file, 0, 55 + (size_t)count * 4 * 32);
    M_Close(&file, directory, name);
}

static void M_WriteGrz(const char *const directory, const char *const name)
{
    M_FILE rle = M_Open(512);
    for (size_t cells = VIDEO_WIDTH * VIDEO_HEIGHT / 8; cells != 0;
         cells -= 256) {
        M_Bytes(&rle, "\x01\xff\x02", 3);
    }
    M_FILE file = M_Open(96 + 16 * (64 + rle.size));
    M_Bytes(&file, "HGRZ", 4);
    M_Byte(&file, 16);
    M_Fill(&file, 0, 91);
    for (int32_t i = 0; i < 16; i++) {
        memcpy(file.bytes + 8 + i * 4, &(uint32_t) { file.size }, 4);
        M_Bytes(&file, "HGRX\x01\x00\x00\x00", 8);
        M_Word(&file, rle.size);
        M_Word(&file, 0);
        M_Dword(&file, 0);
        M_Fill(&file, 0, 48);
        M_Bytes(&file, rle.bytes, rle.size);
    }
    memcpy(file.bytes + 72, &(uint32_t) { file.size }, 4);
    Mem_Free(rle.bytes);
    M_Close(&file, directory, name);
}

static void M_WriteStageGroup(const char *const directory, const uint8_t id)
{
    M_FILE file = M_Open(22 + 5 * 250);
    M_Fill(&file, 0xff, 22);
    for (int32_t stage = 0; stage < 5; stage++) {
        M_Byte(&file, 8);
        M_Fill(&file, 0, 249);
    }
    char name[] = "STAGE0.DAT";
    name[5] = (char)('0' + id);
    M_Close(&file, directory, name);
}

void Th01TestBoss_WriteBos(
    const char *const directory, const char *const name, const int32_t width,
    const int32_t height, const int32_t count)
{
    const size_t plane_size = (size_t)(width / 8) * (size_t)height;
    M_FILE file = M_Open(64 + (size_t)count * plane_size * 5);
    M_Bytes(&file, "BOSS", 4);
    M_Byte(&file, width / 8);
    M_Byte(&file, 0);
    M_Byte(&file, height);
    M_Byte(&file, 0);
    M_Byte(&file, count);
    M_Fill(&file, 0, 55);
    for (int32_t image = 0; image < count; image++) {
        M_Fill(&file, 0xff, plane_size);
        M_Fill(&file, 0, plane_size * 4);
    }
    M_Close(&file, directory, name);
}

void Th01TestBoss_WriteFiles(const char *const directory)
{
    static const struct {
        const char *name;
        int32_t width;
        int32_t height;
        int32_t count;
    } banks[] = {
        { "BOSS1.BOS", 96, 96, 8 },     { "BOSS1_2.BOS", 96, 96, 3 },
        { "BOSS1_3.BOS", 96, 96, 5 },   { "BOSS2.BOS", 64, 48, 7 },
        { "BOSS3_1.BOS", 128, 160, 1 }, { "BOSS3_2.BOS", 128, 64, 5 },
        { "TAMASII.BOS", 32, 32, 3 },   { "TAMASII2.BOS", 16, 16, 3 },
        { "BOSS5.BOS", 128, 96, 6 },    { "BOSS5_2.BOS", 128, 96, 3 },
        { "BOSS5_3.BOS", 48, 32, 3 },   { "BOSS6_1.BOS", 48, 48, 4 },
        { "BOSS6_2.BOS", 96, 96, 2 },   { "BOSS6_3.BOS", 96, 96, 4 },
        { "BOSS8_1.BOS", 80, 80, 3 },   { "BOSS8_E1.BOS", 80, 32, 6 },
        { "BOSS8_E2.BOS", 80, 32, 3 },
    };
    for (size_t i = 0; i < ARRAY_SIZE(banks); i++) {
        Th01TestBoss_WriteBos(
            directory, banks[i].name, banks[i].width, banks[i].height,
            banks[i].count);
    }
    static const char *const images[] = {
        "BOSS1.GRP",    "BOSS2.GRP",    "BOSS3.GRP",    "BOSS4.GRP",
        "BOSS5.GRP",    "BOSS6_L.GRP",  "BOSS6_H.GRP",  "BOSS6_A1.GRP",
        "BOSS6_A2.GRP", "BOSS6_A3.GRP", "BOSS6_A4.GRP", "BOSS6_A5.GRP",
        "BOSS6_A6.GRP", "BOSS7_D1.GRP", "BOSS8_A1.GRP", "BOSS8_D1.GRP",
        "BOSS8_D2.GRP", "BOSS8_D3.GRP", "BOSS8_D4.GRP",
    };
    for (size_t i = 0; i < ARRAY_SIZE(images); i++) {
        M_WritePi(directory, images[i]);
    }
    M_WritePtn(directory, "BOSS3_M.PTN", 5);
    M_WritePtn(directory, "TAMAYEN.PTN", 1);
    M_WriteGrc(directory, "BOSS5_GR.GRC", 6);
    M_WriteGrc(directory, "BOSS6GR1.GRC", 6);
    M_WriteGrc(directory, "BOSS6GR2.GRC", 8);
    M_WriteGrc(directory, "BOSS6GR3.GRC", 2);
    M_WriteGrc(directory, "BOSS6GR4.GRC", 3);
    M_WriteGrz(directory, "BOSS8.GRZ");
    for (uint8_t id = 3; id < 7; id++) {
        M_WriteStageGroup(directory, id);
    }
}

VFS *Th01TestBoss_Mount(const char *const directory)
{
    VFS *const vfs = Vfs_Create(&g_HeapAllocator);
    CHECK(IS_OK(Vfs_MountDir(vfs, "", getenv("TEST_SPRITE_DIR"), 0, false)));
    CHECK(IS_OK(Vfs_MountDir(vfs, "", directory, 1, false)));
    return vfs;
}

const void *Th01TestBoss_Load(
    const BOSS_OPPONENT *const opponent, VFS *const vfs,
    const ALLOCATOR *const allocator)
{
    void *const assets = Allocator_AllocZ(allocator, opponent->assets_size);
    CHECK(Result_Log(
        opponent->load_assets(vfs, allocator, assets), LOG_LEVEL_ERROR));
    return assets;
}

void Th01TestBoss_CheckLoad(const BOSS boss, const char *const missing)
{
    const BOSS_OPPONENT *const opponent = Boss_GetOpponent(boss);
    char *const directory = TestDir_Prepare("load");
    Th01TestBoss_WriteFiles(directory);
    ARENA arena;
    Arena_Create(&arena, "boss", 16 * 1024 * 1024);
    const ALLOCATOR *const a = Arena_Allocator(&arena);
    VFS *vfs = Th01TestBoss_Mount(directory);
    CHECK(Th01TestBoss_Load(opponent, vfs, a) != nullptr);
    Vfs_Destroy(vfs);
    char *const path = TestDir_Join(directory, missing);
    CHECK_EQ_INT(remove(path), 0);
    vfs = Th01TestBoss_Mount(directory);
    void *const out = Allocator_AllocZ(a, opponent->assets_size);
    CHECK(!IS_OK(opponent->load_assets(vfs, a, out)));
    Vfs_Destroy(vfs);
    Mem_Free(path);
    Mem_Free(directory);
    Arena_Free(&arena);
}

void Th01TestBoss_Begin(
    TH01_TEST_BOSS *const fight, const BOSS boss, const int32_t difficulty)
{
    *fight = (TH01_TEST_BOSS) {};
    Arena_Create(&fight->arena, "boss", 16 * 1024 * 1024);
    const ALLOCATOR *const a = Arena_Allocator(&fight->arena);
    fight->directory = TestDir_Prepare("boss");
    Th01TestBoss_WriteFiles(fight->directory);
    fight->vfs = Th01TestBoss_Mount(fight->directory);
    fight->opponent = Boss_GetOpponent(boss);
    fight->assets = Th01TestBoss_Load(fight->opponent, fight->vfs, a);
    Th01Test_ResetWorld();
    Input_Clear();
    Video_Init(a);
    Text_InitRam();
    Hud_Init(a);
    Hud_InitHp(a);
    DRAW_TEXT_GLYPH glyphs[96] = {};
    for (uint32_t i = 0; i < 90; i++) {
        glyphs[i] = (DRAW_TEXT_GLYPH) { .code_point = 0xff01 + i, .width = 16 };
    }
    const uint32_t others[] = {
        0x3000, 0x9b54, 0x754c, 0x3078, 0x5730, 0x7344,
    };
    for (int32_t i = 0; i < 6; i++) {
        glyphs[90 + i] =
            (DRAW_TEXT_GLYPH) { .code_point = others[i], .width = 16 };
    }
    CHECK(Result_Ignore(FontAssets_LoadGlyphs(glyphs, 96, a, &fight->font)));
    fight->stage = (PTN) { .count = 4, .pixels = Allocator_Alloc(a, 4096) };
    memset(fight->stage.pixels, PTN_TRANSPARENT, 4096);
    fight->miko = (PTN) { .count = 1, .pixels = Allocator_Alloc(a, 1024) };
    memset(fight->miko.pixels, PTN_TRANSPARENT, 1024);
    fight->mask.coverage = Allocator_AllocZ(a, GRF_WIDTH * GRF_HEIGHT);
    Hud_Load(&fight->mask, &fight->stage, &fight->font);
    StageTimer_Init();
    SESSION *const session = TestSession_Edit();
    session->lives = 3;
    session->route = 1;
    session->settings.difficulty = difficulty;
    Stage_Enter(boss);
    Player_MoveTo(300);
    Player_BecomeInvincible();
    Orb_Teleport(0, ORB_BOUNDS_MIN_Y);
    Orb_KeepPosition();
    Wait_BeginApplication();
    fight->opponent->init();
}

static BOSS_CONTEXT M_Context(
    TH01_TEST_BOSS *const fight, const INPUT_SAMPLE *const raw)
{
    Wait_HostTick();
    return (BOSS_CONTEXT) {
        .miko = &fight->miko,
        .stage = &fight->stage,
        .raw = raw,
        .host_tick = Wait_HostTicks(),
    };
}

static bool M_Call(
    TH01_TEST_BOSS *const fight,
    bool (*const call)(const void *, const BOSS_CONTEXT *))
{
    const INPUT_SAMPLE raw = {};
    const BOSS_CONTEXT ctx = M_Context(fight, &raw);
    return call(fight->assets, &ctx);
}

static bool M_Update(TH01_TEST_BOSS *const fight)
{
    const INPUT_SAMPLE raw = {};
    const BOSS_CONTEXT ctx = M_Context(fight, &raw);
    switch (fight->opponent->update(fight->assets, &ctx)) {
    case BOSS_WAIT:
        return false;
    case BOSS_RUNNING:
        break;
    case BOSS_DEFEATED:
        Stage_Clear();
        Player_Hit();
        break;
    case BOSS_GAME_CLEARED:
        Stage_FinishGame();
        break;
    }
    return true;
}

int32_t Th01TestBoss_Enter(TH01_TEST_BOSS *const fight)
{
    const BOSS_OPPONENT *const s = fight->opponent;
    const BOSS_CONTEXT ctx = {
        .miko = &fight->miko,
        .stage = &fight->stage,
    };
    s->setup(fight->assets, &ctx);
    int32_t frames = 0;
    if (s->resume_setup != nullptr) {
        while (!M_Call(fight, s->resume_setup)) {
            CHECK(++frames < 10000);
            Wait_VSync();
        }
    } else if (s->begin_entrance != nullptr) {
        s->begin_entrance(fight->assets);
    }
    if (s->resume_entrance != nullptr) {
        while (!M_Call(fight, s->resume_entrance)) {
            CHECK(++frames < 10000);
            Wait_VSync();
        }
    }
    if (s->finish_entrance != nullptr) {
        s->finish_entrance();
    }
    if (!s->update_on_life_begin && s->begin_life != nullptr) {
        s->begin_life();
    }
    while (s->update_on_life_begin && !M_Update(fight)) {
        CHECK(++frames < 10000);
        Wait_VSync();
    }
    return frames;
}

bool Th01TestBoss_Step(TH01_TEST_BOSS *const fight, const bool sweep)
{
    enum { COLUMNS = 20, ROWS = 10 };
    int16_t left = 0;
    int16_t top = ORB_BOUNDS_MIN_Y;
    if (sweep) {
        const int32_t spot = fight->spot++ % (COLUMNS * ROWS);
        left = (int16_t)(spot % COLUMNS * 32);
        top = (int16_t)(ORB_BOUNDS_MIN_Y + spot / COLUMNS * 32);
    }
    Orb_Teleport(left, top);
    Orb_KeepPosition();
    Wait_VSync();
    return M_Update(fight);
}

int32_t Th01TestBoss_FightUntil(
    TH01_TEST_BOSS *const fight, const int32_t frames, bool (*const done)(void))
{
    int32_t frame = 0;
    while (frame < frames && !done()) {
        Th01TestBoss_Step(fight, true);
        frame++;
    }
    return frame;
}

void Th01TestBoss_End(TH01_TEST_BOSS *const fight)
{
    Vfs_Destroy(fight->vfs);
    Mem_Free(fight->directory);
    Arena_Free(&fight->arena);
}
