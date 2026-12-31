#include "tests/test.h"

#include "core/base/memory.h"
#include "core/gfx/backend.h"
#include "core/math/common.h"
#include "core/math/mat4.h"

#include <math.h>
#include <string.h>

#define MAX_EVENTS 32
#define MAX_VERTICES 64
#define MAX_BATCHES 16
#define MAX_VIEWS 8
#define WIDTH 64
#define HEIGHT 48

typedef enum {
    EVENT_CREATE,
    EVENT_UPLOAD,
    EVENT_FREE,
    EVENT_BEGIN_SCREEN,
    EVENT_BEGIN_WINDOW,
    EVENT_DRAW,
    EVENT_CLEAR,
    EVENT_END,
    EVENT_BLIT,
    EVENT_READ,
    EVENT_SET_16BIT,
} EVENT;

typedef struct {
    EVENT events[MAX_EVENTS];
    int32_t batch_counts[MAX_EVENTS];
    int32_t count;
    GFX_VERTEX vertices[MAX_VERTICES];
    int32_t vertex_count;
    GFX_BATCH batches[MAX_BATCHES];
    int32_t batch_count;
    GFX_PASS_VIEW views[MAX_VIEWS];
    GFX_PASS_OUTPUT output;
    uintptr_t next_handle;
    uint32_t clear_flags;
    GFX_COLOR clear_color;
    GFX_PASS_VIEW clear_view;
    // Makes a screen read return WIDTH x HEIGHT pixels whose red and green
    // are their x and y.
    bool readable;
    bool screen_16bit;
    // Makes the backend take objects, and holds those of the last draw.
    bool takes_objects;
    bool has_objects;
    uint32_t numbers[MAX_VERTICES];
    GFX_PASS_OBJECT records[MAX_VERTICES / 4 + 1];
    int32_t record_count;
} RECORDING;

static RECORDING m_Recording;

static void M_Record(const EVENT event, const int32_t batches)
{
    if (m_Recording.count < MAX_EVENTS) {
        m_Recording.batch_counts[m_Recording.count] = batches;
        m_Recording.events[m_Recording.count++] = event;
    }
}

static RESULT M_Init(
    SDL_Window *const window, const int32_t width, const int32_t height)
{
    return OK;
}

static void M_Shutdown(void)
{
}

static RESULT M_CreateTexture(
    const int32_t width, const int32_t height, const uint8_t *const pixels,
    void **const out)
{
    M_Record(EVENT_CREATE, 0);
    *out = (void *)++m_Recording.next_handle;
    return OK;
}

static void M_UploadTexture(
    void *const handle, const GFX_RECT rect, const IMAGE *const image)
{
    M_Record(EVENT_UPLOAD, 0);
}

static void M_FreeTexture(void *const handle)
{
    M_Record(EVENT_FREE, 0);
}

static void M_BeginPass(
    const GFX_PASS pass, const GFX_COLOR clear,
    const GFX_PASS_OUTPUT *const output, const GFX_KEEP keep)
{
    M_Record(
        pass == GFX_PASS_SCREEN ? EVENT_BEGIN_SCREEN : EVENT_BEGIN_WINDOW, 0);
    m_Recording.output = *output;
}

static void M_Draw(
    const GFX_PASS_VIEW *const views, const GFX_BATCH *const batches,
    const int32_t batch_count, const GFX_VERTEX *const vertices,
    const GFX_PASS_OBJECTS *const objects)
{
    M_Record(EVENT_DRAW, batch_count);
    const GFX_BATCH *const last = &batches[batch_count - 1];
    m_Recording.vertex_count = last->first + last->count;
    memcpy(
        m_Recording.vertices, vertices,
        sizeof(GFX_VERTEX) * (size_t)m_Recording.vertex_count);
    m_Recording.batch_count = batch_count;
    memcpy(
        m_Recording.batches, batches, sizeof(GFX_BATCH) * (size_t)batch_count);
    int32_t view_count = 0;
    for (int32_t i = 0; i < batch_count; i++) {
        view_count =
            batches[i].view + 1 > view_count ? batches[i].view + 1 : view_count;
    }
    memcpy(
        m_Recording.views, views, sizeof(GFX_PASS_VIEW) * (size_t)view_count);
    m_Recording.has_objects = objects != nullptr;
    if (objects != nullptr) {
        memcpy(
            m_Recording.numbers, objects->numbers,
            sizeof(uint32_t) * (size_t)m_Recording.vertex_count);
        m_Recording.record_count = objects->count;
        memcpy(
            m_Recording.records, objects->records,
            sizeof(GFX_PASS_OBJECT) * (size_t)objects->count);
    }
}

static void M_Clear(
    const uint32_t flags, const GFX_COLOR color,
    const GFX_PASS_VIEW *const view)
{
    M_Record(EVENT_CLEAR, 0);
    m_Recording.clear_flags = flags;
    m_Recording.clear_color = color;
    m_Recording.clear_view = *view;
}

static void M_EndPass(void)
{
    M_Record(EVENT_END, 0);
}

static void M_BlitScreen(const GFX_PASS_OUTPUT *const output)
{
    M_Record(EVENT_BLIT, 0);
    m_Recording.output = *output;
}

static RESULT M_SetScreen16Bit(const bool on)
{
    M_Record(EVENT_SET_16BIT, 0);
    m_Recording.screen_16bit = on;
    return OK;
}

static RESULT M_ReadPixels(
    const GFX_PASS pass, const ALLOCATOR *const allocator, IMAGE *const out)
{
    M_Record(EVENT_READ, 0);
    FAIL_IF(!m_Recording.readable || pass != GFX_PASS_SCREEN, "not recorded");
    *out = Image_Create(WIDTH, HEIGHT, allocator);
    for (int32_t y = 0; y < HEIGHT; y++) {
        for (int32_t x = 0; x < WIDTH; x++) {
            uint8_t *const pixel = &out->pixels[(y * WIDTH + x) * 4];
            pixel[0] = (uint8_t)x;
            pixel[1] = (uint8_t)y;
            pixel[3] = 255;
        }
    }
    return OK;
}

static bool M_TakesObjects(void)
{
    return m_Recording.takes_objects;
}

static const GFX_BACKEND m_RecordingBackend = {
    .init = M_Init,
    .shutdown = M_Shutdown,
    .create_texture = M_CreateTexture,
    .upload_texture = M_UploadTexture,
    .free_texture = M_FreeTexture,
    .begin_pass = M_BeginPass,
    .draw = M_Draw,
    .clear = M_Clear,
    .end_pass = M_EndPass,
    .blit_screen = M_BlitScreen,
    .read_pixels = M_ReadPixels,
    .set_screen_16bit = M_SetScreen16Bit,
    .takes_objects = M_TakesObjects,
};

static const GFX_STATE m_Alpha = { .blend = GFX_BLEND_ALPHA };
static const GFX_STATE m_Add = { .blend = GFX_BLEND_ADD };
static const GFX_OUTPUT m_Output = { .width = WIDTH, .height = HEIGHT };

static void M_StartBackend(const bool takes_objects)
{
    memset(&m_Recording, 0, sizeof(m_Recording));
    m_Recording.takes_objects = takes_objects;
    CHECK(Result_Log(
        Gfx_InitBackend(&m_RecordingBackend, nullptr, WIDTH, HEIGHT),
        LOG_LEVEL_ERROR));
}

static void M_Start(void)
{
    M_StartBackend(false);
}

static void M_Stop(void)
{
    Gfx_Shutdown();
}

static void M_ClearEvents(void)
{
    m_Recording.count = 0;
}

static void M_CheckEvents(const EVENT *const expected, const int32_t count)
{
    CHECK_EQ_INT(m_Recording.count, count);
    for (int32_t i = 0; i < count && i < m_Recording.count; i++) {
        if (m_Recording.events[i] != expected[i]) {
            TEST_FAIL(
                "event %d: expected %d, got %d", i, expected[i],
                m_Recording.events[i]);
        }
    }
}

static void M_Quad(
    GFX_VERTEX vertices[4], const float x, const float y, const float size)
{
    const VEC2 corners[4] = { { 0, 0 }, { 1, 0 }, { 1, 1 }, { 0, 1 } };
    for (int32_t i = 0; i < 4; i++) {
        vertices[i] = (GFX_VERTEX) {
            .position = {
                x + corners[i].x * size,
                y + corners[i].y * size,
                0.5f,
            },
            .color = { 255, 255, 255, 255 },
            .uv = corners[i],
        };
    }
}

static void M_Draw4(
    const GFX_STATE *const state, GFX_TEXTURE *const texture, const float x,
    const uint64_t id)
{
    GFX_VERTEX vertices[4];
    M_Quad(vertices, x, 0.0f, 4.0f);
    Gfx_DrawQuad(state, texture, vertices, id);
}

static void M_Present(const float t)
{
    M_ClearEvents();
    CHECK(Result_Log(Gfx_Present(true, t, &m_Output), LOG_LEVEL_ERROR));
}

static void M_CheckNear(const float actual, const float expected)
{
    if (fabsf(actual - expected) > 0.0001f) {
        TEST_FAIL("expected %.6f, got %.6f", expected, actual);
    }
}

TEST(headless_textures_keep_their_size_and_draws_do_nothing)
{
    memset(&m_Recording, 0, sizeof(m_Recording));
    GFX_TEXTURE *texture = nullptr;
    CHECK(Result_Log(GfxTexture_CreateEmpty(16, 8, &texture), LOG_LEVEL_ERROR));
    CHECK_EQ_INT(GfxTexture_GetWidth(texture), 16);
    CHECK_EQ_INT(GfxTexture_GetHeight(texture), 8);
    Gfx_BeginTick((GFX_COLOR) {});
    M_Draw4(&m_Alpha, texture, 0.0f, 1);
    Gfx_EndTick();
    CHECK(Result_Log(Gfx_Present(true, 0.5f, &m_Output), LOG_LEVEL_ERROR));
    IMAGE image;
    CHECK(!Result_Ignore(Gfx_ReadScreen(&g_HeapAllocator, &image)));
    GfxTexture_Destroy(texture);
    CHECK_EQ_INT(m_Recording.count, 0);
}

TEST(the_renderer_is_started_between_start_and_stop)
{
    CHECK(!Gfx_IsStarted());
    M_Start();
    CHECK(Gfx_IsStarted());
    M_Stop();
    CHECK(!Gfx_IsStarted());
}

TEST(a_target_switch_outside_a_tick_does_nothing)
{
    M_Start();
    CHECK(Result_Log(Gfx_SetTarget(nullptr), LOG_LEVEL_ERROR));
    M_Stop();
}

TEST(an_invalid_target_outside_a_tick_is_not_checked)
{
    M_Start();
    // Not a target, and smaller than the logical screen.
    GFX_TEXTURE *texture = nullptr;
    CHECK(Result_Log(GfxTexture_CreateEmpty(4, 4, &texture), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Gfx_SetTarget(texture), LOG_LEVEL_ERROR));
    GfxTexture_Destroy(texture);
    M_Stop();
}

TEST(state_texture_and_view_changes_split_batches)
{
    M_Start();
    GFX_TEXTURE *a = nullptr;
    GFX_TEXTURE *b = nullptr;
    CHECK(Result_Log(GfxTexture_CreateEmpty(4, 4, &a), LOG_LEVEL_ERROR));
    CHECK(Result_Log(GfxTexture_CreateEmpty(4, 4, &b), LOG_LEVEL_ERROR));
    Gfx_BeginTick((GFX_COLOR) {});
    M_Draw4(&m_Alpha, a, 0.0f, 0);
    M_Draw4(&m_Alpha, a, 4.0f, 0);
    M_Draw4(&m_Add, a, 8.0f, 0);
    M_Draw4(&m_Add, b, 12.0f, 0);
    GFX_VIEW view = GfxView_GetScreen();
    view.viewport.width = 32.0f;
    Gfx_SetView(&view);
    M_Draw4(&m_Add, b, 16.0f, 0);
    Gfx_SetView(&view);
    M_Draw4(&m_Add, b, 20.0f, 0);
    Gfx_EndTick();
    CHECK_EQ_INT(m_Recording.batch_count, 4);
    CHECK_EQ_INT(m_Recording.batches[0].count, 8);
    CHECK_EQ_INT(m_Recording.batches[1].count, 4);
    CHECK(m_Recording.batches[2].texture == b);
    CHECK_EQ_INT(m_Recording.batches[2].view, 0);
    CHECK_EQ_INT(m_Recording.batches[3].view, 1);
    CHECK_EQ_INT(m_Recording.batches[3].first, 16);
    CHECK_EQ_INT(m_Recording.batches[3].count, 8);
    GfxTexture_Destroy(a);
    GfxTexture_Destroy(b);
    M_Stop();
}

TEST(a_clear_draws_in_order_with_the_quads_around_it)
{
    M_Start();
    Gfx_BeginTick((GFX_COLOR) {});
    M_Draw4(&m_Alpha, nullptr, 0.0f, 1);
    M_ClearEvents();
    Gfx_Clear(GFX_CLEAR_COLOR, (GFX_COLOR) { 1, 2, 3, 4 });
    M_Draw4(&m_Alpha, nullptr, 4.0f, 2);
    Gfx_EndTick();
    const EVENT expected[] = { EVENT_DRAW, EVENT_CLEAR, EVENT_DRAW, EVENT_END };
    M_CheckEvents(expected, 4);
    M_Stop();
}

TEST(clear_flags_and_color_reach_the_backend)
{
    M_Start();
    Gfx_BeginTick((GFX_COLOR) {});
    Gfx_Clear(GFX_CLEAR_DEPTH, (GFX_COLOR) { 10, 20, 30, 40 });
    Gfx_EndTick();
    CHECK_EQ_INT(m_Recording.clear_flags, GFX_CLEAR_DEPTH);
    CHECK_EQ_INT(m_Recording.clear_color.red, 10);
    CHECK_EQ_INT(m_Recording.clear_color.green, 20);
    CHECK_EQ_INT(m_Recording.clear_color.blue, 30);
    CHECK_EQ_INT(m_Recording.clear_color.alpha, 40);
    M_Stop();
}

TEST(a_clear_scissors_to_the_current_view)
{
    M_Start();
    Gfx_BeginTick((GFX_COLOR) {});
    GFX_VIEW view = GfxView_GetScreen();
    view.viewport = (VIEWPORT) { 4.0f, 8.0f, 16.0f, 12.0f, 0.0f, 1.0f };
    Gfx_SetView(&view);
    Gfx_Clear(GFX_CLEAR_COLOR | GFX_CLEAR_DEPTH, (GFX_COLOR) {});
    Gfx_EndTick();
    CHECK(m_Recording.clear_view.scissor_x == 4.0f);
    CHECK(m_Recording.clear_view.scissor_y == 8.0f);
    CHECK(m_Recording.clear_view.scissor_width == 16.0f);
    CHECK(m_Recording.clear_view.scissor_height == 12.0f);
    M_Stop();
}

TEST(a_clear_between_quads_blends_into_the_present)
{
    M_Start();
    Gfx_BeginTick((GFX_COLOR) {});
    M_Draw4(&m_Alpha, nullptr, 0.0f, 1);
    Gfx_Clear(GFX_CLEAR_COLOR, (GFX_COLOR) {});
    M_Draw4(&m_Alpha, nullptr, 4.0f, 2);
    Gfx_EndTick();
    Gfx_BeginTick((GFX_COLOR) {});
    M_Draw4(&m_Alpha, nullptr, 0.0f, 1);
    Gfx_Clear(GFX_CLEAR_COLOR, (GFX_COLOR) {});
    M_Draw4(&m_Alpha, nullptr, 4.0f, 2);
    Gfx_EndTick();
    M_Present(0.5f);
    const EVENT expected[] = {
        EVENT_BEGIN_WINDOW, EVENT_DRAW, EVENT_CLEAR, EVENT_DRAW, EVENT_END,
    };
    M_CheckEvents(expected, 5);
    M_Stop();
}

TEST(uploads_follow_the_batches_drawn_before_them)
{
    M_Start();
    GFX_TEXTURE *texture = nullptr;
    CHECK(Result_Log(GfxTexture_CreateEmpty(4, 4, &texture), LOG_LEVEL_ERROR));
    IMAGE image = Image_Create(4, 4, &g_HeapAllocator);
    M_ClearEvents();
    Gfx_BeginTick((GFX_COLOR) {});
    M_Draw4(&m_Alpha, texture, 0.0f, 0);
    GfxTexture_Upload(texture, (GFX_RECT) { 0, 0, 4, 4 }, &image);
    M_Draw4(&m_Alpha, texture, 4.0f, 0);
    M_Draw4(&m_Alpha, texture, 8.0f, 0);
    M_Draw4(&m_Alpha, texture, 12.0f, 0);
    Gfx_EndTick();
    const EVENT expected[] = {
        EVENT_BEGIN_SCREEN, EVENT_DRAW, EVENT_UPLOAD, EVENT_DRAW, EVENT_END,
    };
    M_CheckEvents(expected, ARRAY_SIZE(expected));
    CHECK_EQ_INT(m_Recording.batch_counts[3], 1);
    CHECK_EQ_INT(m_Recording.batches[0].first, 4);
    Image_Free(&image);
    GfxTexture_Destroy(texture);
    M_Stop();
}

TEST(a_freed_texture_stays_until_the_next_tick)
{
    M_Start();
    GFX_TEXTURE *texture = nullptr;
    CHECK(Result_Log(GfxTexture_CreateEmpty(4, 4, &texture), LOG_LEVEL_ERROR));
    Gfx_BeginTick((GFX_COLOR) {});
    M_Draw4(&m_Alpha, texture, 0.0f, 0);
    GfxTexture_Destroy(texture);
    Gfx_EndTick();
    M_Present(1.0f);
    const EVENT present[] = { EVENT_BEGIN_WINDOW, EVENT_DRAW, EVENT_END };
    M_CheckEvents(present, ARRAY_SIZE(present));
    M_ClearEvents();
    Gfx_BeginTick((GFX_COLOR) {});
    const EVENT begin[] = { EVENT_FREE, EVENT_BEGIN_SCREEN };
    M_CheckEvents(begin, ARRAY_SIZE(begin));
    Gfx_EndTick();
    M_Stop();
}

TEST(present_without_interpolation_blits_the_screen)
{
    M_Start();
    Gfx_BeginTick((GFX_COLOR) {});
    M_Draw4(&m_Alpha, nullptr, 0.0f, 1);
    Gfx_EndTick();
    M_ClearEvents();
    CHECK(Result_Log(Gfx_Present(false, 0.5f, &m_Output), LOG_LEVEL_ERROR));
    const EVENT expected[] = { EVENT_BLIT };
    M_CheckEvents(expected, ARRAY_SIZE(expected));
    M_Stop();
}

TEST(matched_quads_blend_their_positions_and_colors)
{
    M_Start();
    Gfx_BeginTick((GFX_COLOR) {});
    M_Draw4(&m_Alpha, nullptr, 0.0f, 7);
    Gfx_EndTick();
    Gfx_BeginTick((GFX_COLOR) {});
    GFX_VERTEX vertices[4];
    M_Quad(vertices, 8.0f, 4.0f, 4.0f);
    vertices[0].color = (GFX_COLOR) { 1, 2, 3, 4 };
    Gfx_DrawQuad(&m_Alpha, nullptr, vertices, 7);
    Gfx_EndTick();
    M_Present(0.25f);
    M_CheckNear(m_Recording.vertices[0].position.x, 2.0f);
    M_CheckNear(m_Recording.vertices[0].position.y, 1.0f);
    M_CheckNear(m_Recording.vertices[2].position.x, 6.0f);
    M_CheckNear(m_Recording.vertices[2].position.y, 5.0f);
    CHECK_EQ_INT(m_Recording.vertices[0].color.red, 192);
    CHECK_EQ_INT(m_Recording.vertices[0].color.alpha, 192);
    CHECK_EQ_INT(m_Recording.vertices[1].color.alpha, 255);
    M_Present(1.0f);
    M_CheckNear(m_Recording.vertices[0].position.x, 8.0f);
    CHECK_EQ_INT(m_Recording.vertices[0].color.red, 1);
    CHECK_EQ_INT(m_Recording.vertices[0].color.alpha, 4);
    M_Stop();
}

TEST(an_unpaired_quad_keeps_its_color)
{
    M_Start();
    Gfx_BeginTick((GFX_COLOR) {});
    M_Draw4(&m_Alpha, nullptr, 0.0f, 7);
    Gfx_EndTick();
    Gfx_BeginTick((GFX_COLOR) {});
    GFX_VERTEX vertices[4];
    M_Quad(vertices, 0.0f, 0.0f, 4.0f);
    vertices[0].color = (GFX_COLOR) { 1, 2, 3, 4 };
    Gfx_DrawQuad(&m_Alpha, nullptr, vertices, 8);
    Gfx_EndTick();
    M_Present(0.25f);
    CHECK_EQ_INT(m_Recording.vertices[0].color.red, 1);
    CHECK_EQ_INT(m_Recording.vertices[0].color.alpha, 4);
    M_Stop();
}

TEST(a_drawn_quad_reads_back_with_its_view)
{
    M_Start();
    Gfx_BeginTick((GFX_COLOR) {});
    M_Draw4(&m_Alpha, nullptr, 0.0f, 7);
    GFX_VIEW view = GfxView_GetScreen();
    view.id = 3;
    Gfx_SetView(&view);
    M_Draw4(&m_Alpha, nullptr, 8.0f, 9);
    Gfx_EndTick();
    CHECK_EQ_INT(Gfx_GetQuadCount(), 2);
    const GFX_QUAD_DRAW first = Gfx_GetQuadDraw(0);
    const GFX_QUAD_DRAW second = Gfx_GetQuadDraw(1);
    CHECK_EQ_INT(first.view.id, 0);
    CHECK_EQ_INT(second.view.id, 3);
    M_CheckNear(second.vertices[0].position.x, 8.0f);
    M_CheckNear(second.vertices[2].position.x, 12.0f);
    M_Stop();
}

// Returns a world that turns a quarter turn about z and scales by 1.5,
// then moves by x and y.
static MAT4 M_World(const float x, const float y)
{
    MAT4 world = Mat4_Identity();
    world.m[0][0] = 0.0f;
    world.m[0][1] = 1.5f;
    world.m[1][0] = -1.5f;
    world.m[1][1] = 0.0f;
    world.m[3][0] = x;
    world.m[3][1] = y;
    return world;
}

static void M_CheckSameFloat(const float actual, const float expected)
{
    if (memcmp(&actual, &expected, sizeof(float)) != 0) {
        TEST_FAIL("expected %a, got %a", expected, actual);
    }
}

static GFX_VIEW M_CameraView(void)
{
    GFX_VIEW view = GfxView_GetScreen();
    view.id = 2;
    view.view = Mat4_LookAtLH(
        (VEC3) { 1.0f, 2.0f, -30.0f }, (VEC3) { 0.0f, 0.0f, 0.0f },
        (VEC3) { 0.0f, 1.0f, 0.0f });
    view.projection = Mat4_PerspectiveFovLH(0.5f, 4.0f / 3.0f, 1.0f, 100.0f);
    return view;
}

TEST(a_quad_with_a_world_comes_with_it_applied_to_a_plain_backend)
{
    M_Start();
    Gfx_BeginTick((GFX_COLOR) {});
    const GFX_VIEW view = M_CameraView();
    Gfx_SetView(&view);
    GFX_VERTEX vertices[4];
    M_Quad(vertices, -2.0f, -2.0f, 4.0f);
    const MAT4 world = M_World(3.0f, 5.0f);
    const GFX_OBJECT object = { .world = &world, .id = 7 };
    Gfx_DrawObject(&m_Alpha, nullptr, vertices, &object);
    Gfx_EndTick();
    CHECK(!m_Recording.has_objects);
    for (int32_t i = 0; i < 4; i++) {
        const VEC3 expected = Mat4_TransformCoord(vertices[i].position, &world);
        M_CheckSameFloat(m_Recording.vertices[i].position.x, expected.x);
        M_CheckSameFloat(m_Recording.vertices[i].position.y, expected.y);
        M_CheckSameFloat(m_Recording.vertices[i].position.z, expected.z);
    }
    const GFX_QUAD_DRAW drawn = Gfx_GetQuadDraw(0);
    CHECK(drawn.has_world);
    M_CheckSameFloat(drawn.world.m[3][1], 5.0f);
    M_CheckSameFloat(drawn.vertices[2].position.x, 2.0f);
    M_Stop();
}

TEST(a_backend_that_takes_objects_gets_local_vertices_and_records)
{
    M_StartBackend(true);
    Gfx_BeginTick((GFX_COLOR) {});
    const GFX_VIEW view = M_CameraView();
    Gfx_SetView(&view);
    M_Draw4(&m_Alpha, nullptr, 0.0f, 3);
    GFX_VERTEX vertices[4];
    M_Quad(vertices, -2.0f, -2.0f, 4.0f);
    const MAT4 world = M_World(3.0f, 5.0f);
    const GFX_OBJECT object = { .world = &world, .id = 7 };
    Gfx_DrawObject(&m_Alpha, nullptr, vertices, &object);
    Gfx_EndTick();
    CHECK(m_Recording.has_objects);
    CHECK_EQ_INT(m_Recording.record_count, 2);
    for (int32_t i = 0; i < 4; i++) {
        CHECK_EQ_INT(m_Recording.numbers[i], 0);
        CHECK_EQ_INT(m_Recording.numbers[4 + i], 1);
        M_CheckSameFloat(
            m_Recording.vertices[4 + i].position.x, vertices[i].position.x);
    }
    const GFX_PASS_OBJECT expected = GfxObject_Project(&world, &view);
    CHECK(memcmp(&m_Recording.records[1], &expected, sizeof(expected)) == 0);
    M_Present(1.0f);
    CHECK(!m_Recording.has_objects);
    const VEC3 corner = Mat4_TransformCoord(vertices[2].position, &world);
    M_CheckSameFloat(m_Recording.vertices[6].position.x, corner.x);
    M_CheckSameFloat(m_Recording.vertices[6].position.y, corner.y);
    M_Stop();
}

TEST(a_world_that_only_moves_blends_its_translation)
{
    M_StartBackend(true);
    GFX_VERTEX vertices[4];
    M_Quad(vertices, -2.0f, -2.0f, 4.0f);
    for (int32_t tick = 0; tick < 2; tick++) {
        Gfx_BeginTick((GFX_COLOR) {});
        const MAT4 world = M_World(tick * 8.0f, 0.0f);
        const GFX_OBJECT object = { .world = &world, .id = 7 };
        Gfx_DrawObject(&m_Alpha, nullptr, vertices, &object);
        Gfx_EndTick();
    }
    M_Present(0.25f);
    const MAT4 world = M_World(2.0f, 0.0f);
    for (int32_t i = 0; i < 4; i++) {
        const VEC3 expected = Mat4_TransformCoord(vertices[i].position, &world);
        M_CheckNear(m_Recording.vertices[i].position.x, expected.x);
        M_CheckNear(m_Recording.vertices[i].position.y, expected.y);
    }
    M_Stop();
}

// Draws the corners of a unit square through first in one tick and
// second in the next, both with one id, and counts the pairing from zero.
static void M_DrawWorlds(const MAT4 *const first, const MAT4 *const second)
{
    GFX_VERTEX vertices[4];
    M_Quad(vertices, 0.0f, 0.0f, 1.0f);
    Gfx_ResetPairStats();
    const MAT4 *const worlds[2] = { first, second };
    for (int32_t tick = 0; tick < 2; tick++) {
        Gfx_BeginTick((GFX_COLOR) {});
        const GFX_OBJECT object = { .world = worlds[tick], .id = 7 };
        Gfx_DrawObject(&m_Alpha, nullptr, vertices, &object);
        Gfx_EndTick();
    }
}

// Checks that the presented quad is the unit square through world.
static void M_CheckWorld(const MAT4 *const world)
{
    GFX_VERTEX vertices[4];
    M_Quad(vertices, 0.0f, 0.0f, 1.0f);
    for (int32_t i = 0; i < 4; i++) {
        const VEC3 expected = Mat4_TransformCoord(vertices[i].position, world);
        M_CheckNear(m_Recording.vertices[i].position.x, expected.x);
        M_CheckNear(m_Recording.vertices[i].position.y, expected.y);
        M_CheckNear(m_Recording.vertices[i].position.z, expected.z);
    }
}

// Returns a world that scales by scale, turns by angle about x, then moves
// by y.
static MAT4 M_TurnX(const float scale, const float angle, const float y)
{
    MAT4 world = Mat4_Identity();
    world.m[0][0] = scale;
    world.m[1][1] = scale * cosf(angle);
    world.m[1][2] = scale * sinf(angle);
    world.m[2][1] = -scale * sinf(angle);
    world.m[2][2] = scale * cosf(angle);
    world.m[3][1] = y;
    return world;
}

// Returns a world that scales by x and y and moves by left.
static MAT4 M_Scale(const float x, const float y, const float left)
{
    MAT4 world = Mat4_Identity();
    world.m[0][0] = x;
    world.m[1][1] = y;
    world.m[3][0] = left;
    return world;
}

TEST(a_quarter_turn_about_x_keeps_its_scale_halfway)
{
    M_Start();
    const MAT4 first = M_TurnX(2.0f, 0.0f, 0.0f);
    const MAT4 second = M_TurnX(2.0f, MATH_HALF_PI, 6.0f);
    M_DrawWorlds(&first, &second);
    M_Present(0.5f);
    const MAT4 halfway = M_TurnX(2.0f, MATH_QUARTER_PI, 3.0f);
    M_CheckWorld(&halfway);
    const GFX_PAIR_STATS stats = Gfx_GetPairStats();
    CHECK_EQ_INT(stats.paired_worlds, 1);
    CHECK_EQ_INT(
        stats.zero_scale_worlds + stats.sheared_worlds + stats.flipped_worlds,
        0);
    M_Stop();
}

TEST(a_half_turn_about_z_turns_one_way_through_the_interval)
{
    M_Start();
    const MAT4 first = Mat4_Identity();
    const MAT4 second = M_Scale(-1.0f, -1.0f, 0.0f);
    M_DrawWorlds(&first, &second);
    // Corner 1 of the square starts at (1, 0).
    M_Present(0.25f);
    const float early = atan2f(
        m_Recording.vertices[1].position.y, m_Recording.vertices[1].position.x);
    M_Present(0.75f);
    const float late = atan2f(
        m_Recording.vertices[1].position.y, m_Recording.vertices[1].position.x);
    M_CheckNear(fabsf(early), MATH_QUARTER_PI);
    M_CheckNear(fabsf(late), 3.0f * MATH_QUARTER_PI);
    CHECK((early > 0.0f) == (late > 0.0f));
    M_Stop();
}

TEST(a_world_mirrored_in_x_on_both_ticks_does_not_spin)
{
    M_Start();
    const MAT4 first = M_Scale(-1.0f, 1.0f, 0.0f);
    const MAT4 second = M_Scale(-1.0f, 1.0f, 8.0f);
    M_DrawWorlds(&first, &second);
    M_Present(0.5f);
    const MAT4 halfway = M_Scale(-1.0f, 1.0f, 4.0f);
    M_CheckWorld(&halfway);
    CHECK_EQ_INT(Gfx_GetPairStats().flipped_worlds, 0);
    M_Stop();
}

TEST(a_flip_through_zero_scale_blends_element_by_element)
{
    M_Start();
    const MAT4 first = M_Scale(1.0f, 1.0f, 0.0f);
    const MAT4 second = M_Scale(-1.0f, 1.0f, 0.0f);
    M_DrawWorlds(&first, &second);
    M_Present(0.25f);
    const MAT4 between = M_Scale(0.5f, 1.0f, 0.0f);
    M_CheckWorld(&between);
    CHECK_EQ_INT(Gfx_GetPairStats().flipped_worlds, 1);
    M_Stop();
}

TEST(a_zero_scale_blends_element_by_element)
{
    M_Start();
    const MAT4 first = M_Scale(0.0f, 0.0f, 0.0f);
    const MAT4 second = M_TurnX(2.0f, MATH_HALF_PI, 4.0f);
    M_DrawWorlds(&first, &second);
    M_Present(0.5f);
    // Element by element, the halves of z's 1 and of the turn's.
    MAT4 halfway = M_TurnX(1.0f, MATH_HALF_PI, 2.0f);
    halfway.m[2][2] = 0.5f + 0.5f * second.m[2][2];
    M_CheckWorld(&halfway);
    CHECK_EQ_INT(Gfx_GetPairStats().zero_scale_worlds, 1);
    M_Stop();
}

TEST(a_sheared_world_blends_element_by_element)
{
    M_Start();
    const MAT4 first = M_Scale(1.0f, 1.0f, 0.0f);
    MAT4 second = M_Scale(1.0f, 1.0f, 0.0f);
    second.m[1][0] = 1.0f;
    M_DrawWorlds(&first, &second);
    M_Present(0.5f);
    MAT4 halfway = M_Scale(1.0f, 1.0f, 0.0f);
    halfway.m[1][0] = 0.5f;
    M_CheckWorld(&halfway);
    CHECK_EQ_INT(Gfx_GetPairStats().sheared_worlds, 1);
    M_Stop();
}

// Draws a tick of one quad showing the frame of a quarter of the texture
// that starts at u, moved by scroll, which it passes when has_scroll.
static void M_DrawScrolled(
    const float u, const float scroll, const bool has_scroll)
{
    const GFX_STATE state = { .blend = GFX_BLEND_ALPHA, .repeat = true };
    GFX_VERTEX vertices[4];
    M_Quad(vertices, 0.0f, 0.0f, 4.0f);
    for (int32_t i = 0; i < 4; i++) {
        vertices[i].uv.x = u + vertices[i].uv.x * 0.25f + scroll;
    }
    const VEC2 uv_scroll = { scroll, 0.0f };
    const GFX_OBJECT object = {
        .uv_scroll = has_scroll ? &uv_scroll : nullptr,
        .id = 7,
    };
    Gfx_BeginTick((GFX_COLOR) {});
    Gfx_DrawObject(&state, nullptr, vertices, &object);
    Gfx_EndTick();
}

TEST(a_frame_change_without_a_scroll_snaps)
{
    M_Start();
    M_DrawScrolled(0.0f, 0.0f, true);
    M_DrawScrolled(0.25f, 0.0f, true);
    M_Present(0.5f);
    M_CheckNear(m_Recording.vertices[0].uv.x, 0.25f);
    M_CheckNear(m_Recording.vertices[1].uv.x, 0.5f);
    M_DrawScrolled(0.5f, 0.0f, false);
    M_Present(0.5f);
    M_CheckNear(m_Recording.vertices[0].uv.x, 0.5f);
    M_Stop();
}

TEST(a_scroll_across_the_wrap_moves_forward)
{
    M_Start();
    M_DrawScrolled(0.0f, 0.98f, true);
    M_DrawScrolled(0.0f, 0.02f, true);
    M_Present(0.25f);
    M_CheckNear(m_Recording.vertices[0].uv.x, -0.01f);
    M_Present(0.75f);
    M_CheckNear(m_Recording.vertices[0].uv.x, 0.01f);
    M_Stop();
}

TEST(a_frame_change_during_a_scroll_snaps_and_keeps_scrolling)
{
    M_Start();
    M_DrawScrolled(0.0f, 0.1f, true);
    M_DrawScrolled(0.25f, 0.2f, true);
    M_Present(0.5f);
    M_CheckNear(m_Recording.vertices[0].uv.x, 0.4f);
    M_CheckNear(m_Recording.vertices[1].uv.x, 0.65f);
    M_Stop();
}

TEST(unmatched_and_zero_ids_keep_their_positions)
{
    M_Start();
    Gfx_BeginTick((GFX_COLOR) {});
    M_Draw4(&m_Alpha, nullptr, 0.0f, 0);
    M_Draw4(&m_Alpha, nullptr, 0.0f, 1);
    Gfx_EndTick();
    Gfx_BeginTick((GFX_COLOR) {});
    M_Draw4(&m_Alpha, nullptr, 8.0f, 0);
    M_Draw4(&m_Alpha, nullptr, 8.0f, 2);
    Gfx_EndTick();
    M_Present(0.0f);
    M_CheckNear(m_Recording.vertices[0].position.x, 8.0f);
    M_CheckNear(m_Recording.vertices[4].position.x, 8.0f);
    M_Stop();
}

static void M_DrawSprite(const GFX_MOTION *const motion, const uint64_t id)
{
    GFX_VERTEX vertices[4];
    const VEC2 corners[4] = { { -1, -1 }, { 1, -1 }, { 1, 1 }, { -1, 1 } };
    const float sine = sinf(motion->rotation);
    const float cosine = cosf(motion->rotation);
    for (int32_t i = 0; i < 4; i++) {
        const float x = corners[i].x * motion->scale.x;
        const float y = corners[i].y * motion->scale.y;
        vertices[i] = (GFX_VERTEX) {
            .position = {
                motion->center.x + x * cosine + y * sine,
                motion->center.y - x * sine + y * cosine,
                0.5f,
            },
        };
    }
    Gfx_DrawSprite(&m_Alpha, nullptr, vertices, motion, id);
}

TEST(sprites_blend_center_scale_and_the_shorter_rotation)
{
    M_Start();
    const GFX_MOTION from = { { 10, 10 }, { 2, 2 }, 3.0f };
    const GFX_MOTION to = { { 20, 30 }, { 4, 4 }, -3.0f };
    Gfx_BeginTick((GFX_COLOR) {});
    M_DrawSprite(&from, 5);
    Gfx_EndTick();
    Gfx_BeginTick((GFX_COLOR) {});
    M_DrawSprite(&to, 5);
    Gfx_EndTick();
    M_Present(1.0f);
    GFX_VERTEX exact[4];
    memcpy(exact, m_Recording.vertices, sizeof(exact));
    M_Present(1.0f);
    for (int32_t i = 0; i < 4; i++) {
        CHECK(exact[i].position.x == m_Recording.vertices[i].position.x);
        CHECK(exact[i].position.y == m_Recording.vertices[i].position.y);
    }
    M_Present(0.5f);
    GFX_VERTEX blended[4];
    memcpy(blended, m_Recording.vertices, sizeof(blended));
    const float turn = 2.0f * MATH_PI - 6.0f;
    const GFX_MOTION half = { { 15, 20 }, { 3, 3 }, 3.0f + turn / 2.0f };
    Gfx_BeginTick((GFX_COLOR) {});
    M_DrawSprite(&half, 9);
    Gfx_EndTick();
    M_Present(1.0f);
    for (int32_t i = 0; i < 4; i++) {
        M_CheckNear(blended[i].position.x, m_Recording.vertices[i].position.x);
        M_CheckNear(blended[i].position.y, m_Recording.vertices[i].position.y);
    }
    M_Stop();
}

TEST(sprites_without_a_previous_motion_blend_their_vertices)
{
    M_Start();
    Gfx_BeginTick((GFX_COLOR) {});
    M_Draw4(&m_Alpha, nullptr, 0.0f, 3);
    Gfx_EndTick();
    const GFX_MOTION motion = { { 10, 2 }, { 2, 2 }, 0.0f };
    Gfx_BeginTick((GFX_COLOR) {});
    M_DrawSprite(&motion, 3);
    Gfx_EndTick();
    M_Present(0.5f);
    M_CheckNear(m_Recording.vertices[0].position.x, 4.0f);
    M_CheckNear(m_Recording.vertices[0].position.y, 0.0f);
    M_Stop();
}

TEST(views_with_matching_ids_blend_and_others_stay)
{
    M_Start();
    GFX_VIEW a = GfxView_GetScreen();
    a.id = 1;
    a.viewport.x = 0.0f;
    a.view.m[3][0] = 0.0f;
    a.fog.begin = 10.0f;
    GFX_VIEW other = GfxView_GetScreen();
    other.id = 2;
    other.viewport.x = 4.0f;
    Gfx_BeginTick((GFX_COLOR) {});
    Gfx_SetView(&a);
    M_Draw4(&m_Alpha, nullptr, 0.0f, 0);
    Gfx_EndTick();
    a.viewport.x = 8.0f;
    a.view.m[3][0] = 4.0f;
    a.fog.begin = 20.0f;
    Gfx_BeginTick((GFX_COLOR) {});
    Gfx_SetView(&a);
    M_Draw4(&m_Alpha, nullptr, 0.0f, 0);
    Gfx_SetView(&other);
    M_Draw4(&m_Alpha, nullptr, 0.0f, 0);
    Gfx_EndTick();
    M_Present(0.5f);
    const GFX_PASS_VIEW *const blended = &m_Recording.views[1];
    M_CheckNear(blended->scissor_x, 4.0f);
    M_CheckNear(blended->view.m[3][0], 2.0f);
    M_CheckNear(blended->fog.begin, 15.0f);
    M_CheckNear(m_Recording.views[2].scissor_x, 4.0f);
    M_Stop();
}

TEST(a_view_remaps_its_projection_to_the_viewport)
{
    M_Start();
    Gfx_BeginTick((GFX_COLOR) {});
    M_Draw4(&m_Alpha, nullptr, 0.0f, 0);
    Gfx_EndTick();
    const MAT4 *const projection = &m_Recording.views[0].projection;
    for (int32_t row = 0; row < 4; row++) {
        for (int32_t col = 0; col < 4; col++) {
            M_CheckNear(projection->m[row][col], row == col ? 1.0f : 0.0f);
        }
    }
    M_Stop();
}

TEST(the_output_letterboxes_and_scales_by_whole_multiples)
{
    const GFX_OUTPUT wide = { .width = 200, .height = 96 };
    GFX_PASS_OUTPUT fit = GfxOutput_Fit(&wide, WIDTH, HEIGHT);
    CHECK_EQ_INT(fit.rect.x, 36);
    CHECK_EQ_INT(fit.rect.y, 0);
    CHECK_EQ_INT(fit.rect.width, 128);
    CHECK_EQ_INT(fit.rect.height, 96);
    M_CheckNear(fit.scale_x, 2.0f);
    M_CheckNear(fit.offset_x, 36.0f);
    const GFX_OUTPUT odd = {
        .width = 160,
        .height = 120,
        .integer_scale = true,
    };
    fit = GfxOutput_Fit(&odd, WIDTH, HEIGHT);
    CHECK_EQ_INT(fit.rect.width, 128);
    CHECK_EQ_INT(fit.rect.x, 16);
    CHECK_EQ_INT(fit.rect.y, 12);
}

TEST(a_repeated_view_id_pairs_by_viewport)
{
    M_Start();
    GFX_VIEW first = GfxView_GetScreen();
    first.id = 3;
    first.viewport.x = 0.0f;
    GFX_VIEW second = first;
    second.viewport.x = 10.0f;
    Gfx_BeginTick((GFX_COLOR) {});
    Gfx_SetView(&first);
    M_Draw4(&m_Alpha, nullptr, 0.0f, 0);
    Gfx_SetView(&second);
    M_Draw4(&m_Alpha, nullptr, 0.0f, 0);
    Gfx_EndTick();
    first.view.m[3][0] = 2.0f;
    second.view.m[3][0] = 20.0f;
    Gfx_BeginTick((GFX_COLOR) {});
    Gfx_SetView(&second);
    M_Draw4(&m_Alpha, nullptr, 0.0f, 0);
    Gfx_SetView(&first);
    M_Draw4(&m_Alpha, nullptr, 0.0f, 0);
    Gfx_EndTick();
    M_Present(0.5f);
    M_CheckNear(m_Recording.views[1].view.m[3][0], 10.0f);
    M_CheckNear(m_Recording.views[2].view.m[3][0], 1.0f);
    M_Stop();
}

// Draws a quad through a view of id 7 at camera x, moved by half a pixel
// when shifted.
static void M_DrawThrough(const float x, const bool shifted)
{
    GFX_VIEW view = GfxView_GetScreen();
    view.id = 7;
    view.view.m[3][0] = x;
    if (shifted) {
        view = GfxView_OffsetPixels(&view, 0.5f, 0.5f);
    }
    Gfx_SetView(&view);
    M_Draw4(&m_Alpha, nullptr, 0.0f, 0);
}

TEST(a_view_pairs_when_a_draw_between_two_views_comes_and_goes)
{
    M_Start();
    Gfx_ResetPairStats();
    Gfx_BeginTick((GFX_COLOR) {});
    M_DrawThrough(0.0f, true);
    M_DrawThrough(0.0f, false);
    Gfx_EndTick();
    Gfx_BeginTick((GFX_COLOR) {});
    M_DrawThrough(4.0f, true);
    M_DrawThrough(4.0f, false);
    M_DrawThrough(4.0f, true);
    Gfx_EndTick();
    M_Present(0.5f);
    M_CheckNear(m_Recording.views[1].view.m[3][0], 2.0f);
    M_CheckNear(m_Recording.views[2].view.m[3][0], 2.0f);
    M_CheckNear(m_Recording.views[3].view.m[3][0], 2.0f);
    CHECK(m_Recording.views[1].offset_x == 0.5f);
    CHECK(m_Recording.views[2].offset_x == 0.0f);
    Gfx_BeginTick((GFX_COLOR) {});
    M_DrawThrough(8.0f, true);
    M_DrawThrough(8.0f, false);
    Gfx_EndTick();
    M_Present(0.5f);
    M_CheckNear(m_Recording.views[1].view.m[3][0], 6.0f);
    M_CheckNear(m_Recording.views[2].view.m[3][0], 6.0f);
    CHECK_EQ_INT(Gfx_GetPairStats().unpaired_views, 0);
    M_Stop();
}

TEST(views_that_share_a_key_and_differ_do_not_blend_and_count)
{
    M_Start();
    Gfx_ResetPairStats();
    Gfx_BeginTick((GFX_COLOR) {});
    M_DrawThrough(0.0f, false);
    Gfx_EndTick();
    Gfx_BeginTick((GFX_COLOR) {});
    M_DrawThrough(4.0f, false);
    M_DrawThrough(8.0f, false);
    M_DrawThrough(4.0f, false);
    Gfx_EndTick();
    M_Present(0.5f);
    M_CheckNear(m_Recording.views[1].view.m[3][0], 4.0f);
    M_CheckNear(m_Recording.views[2].view.m[3][0], 8.0f);
    M_CheckNear(m_Recording.views[3].view.m[3][0], 4.0f);
    CHECK_EQ_INT(Gfx_GetPairStats().unpaired_views, 3);
    M_Stop();
}

TEST(cut_views_do_not_blend_and_quads_still_do)
{
    M_Start();
    GFX_VIEW view = GfxView_GetScreen();
    view.id = 2;
    Gfx_BeginTick((GFX_COLOR) {});
    Gfx_SetView(&view);
    M_Draw4(&m_Alpha, nullptr, 0.0f, 9);
    Gfx_EndTick();
    view.view.m[3][0] = 4.0f;
    Gfx_BeginTick((GFX_COLOR) {});
    Gfx_CutViews();
    Gfx_SetView(&view);
    M_Draw4(&m_Alpha, nullptr, 4.0f, 9);
    Gfx_EndTick();
    M_Present(0.5f);
    M_CheckNear(m_Recording.views[1].view.m[3][0], 4.0f);
    M_CheckNear(m_Recording.vertices[0].position.x, 2.0f);
    view.view.m[3][0] = 8.0f;
    Gfx_BeginTick((GFX_COLOR) {});
    Gfx_SetView(&view);
    M_Draw4(&m_Alpha, nullptr, 4.0f, 9);
    Gfx_EndTick();
    M_Present(0.5f);
    M_CheckNear(m_Recording.views[1].view.m[3][0], 6.0f);
    M_Stop();
}

TEST(the_largest_camera_step_is_kept_until_a_reset)
{
    M_Start();
    Gfx_ResetPairStats();
    const float eyes[] = { 0.0f, 3.0f, 1.0f };
    for (size_t i = 0; i < ARRAY_SIZE(eyes); i++) {
        Gfx_BeginTick((GFX_COLOR) {});
        M_DrawThrough(-eyes[i], false);
        Gfx_EndTick();
    }
    M_CheckNear(Gfx_GetPairStats().largest_camera_step, 3.0f);
    Gfx_ResetPairStats();
    CHECK(Gfx_GetPairStats().largest_camera_step == 0.0f);
    M_Stop();
}

TEST(a_screen_rect_reads_after_the_quads_drawn_so_far)
{
    M_Start();
    m_Recording.readable = true;
    Gfx_BeginTick((GFX_COLOR) {});
    M_Draw4(&m_Alpha, nullptr, 0.0f, 0);
    IMAGE image;
    CHECK(Result_Log(
        Gfx_ReadScreenRect((GFX_RECT) { 5, 7, 3, 2 }, &g_HeapAllocator, &image),
        LOG_LEVEL_ERROR));
    M_Draw4(&m_Alpha, nullptr, 8.0f, 0);
    Gfx_EndTick();
    M_CheckEvents(
        (EVENT[]) {
            EVENT_BEGIN_SCREEN,
            EVENT_DRAW,
            EVENT_READ,
            EVENT_DRAW,
            EVENT_END,
        },
        5);
    CHECK_EQ_INT(image.width, 3);
    CHECK_EQ_INT(image.height, 2);
    for (int32_t y = 0; y < 2; y++) {
        for (int32_t x = 0; x < 3; x++) {
            const uint8_t *const pixel = &image.pixels[(y * 3 + x) * 4];
            CHECK_EQ_INT(pixel[0], 5 + x);
            CHECK_EQ_INT(pixel[1], 7 + y);
        }
    }
    Image_Free(&image);
    M_Stop();
}

TEST(a_screen_rect_outside_the_screen_fails)
{
    M_Start();
    m_Recording.readable = true;
    const GFX_RECT outside[] = {
        { -1, 0, 4, 4 },         { 0, -1, 4, 4 }, { WIDTH - 3, 0, 4, 4 },
        { 0, HEIGHT - 3, 4, 4 }, { 0, 0, 0, 4 },  { 0, 0, 4, 0 },
    };
    for (size_t i = 0; i < sizeof(outside) / sizeof(outside[0]); i++) {
        IMAGE image;
        CHECK(!Result_Log(
            Gfx_ReadScreenRect(outside[i], &g_HeapAllocator, &image),
            LOG_LEVEL_INFO));
        CHECK(image.pixels == nullptr);
    }
    CHECK_EQ_INT(m_Recording.count, 0);
    IMAGE whole;
    CHECK(Result_Log(
        Gfx_ReadScreenRect(
            (GFX_RECT) { 0, 0, WIDTH, HEIGHT }, &g_HeapAllocator, &whole),
        LOG_LEVEL_ERROR));
    CHECK_EQ_INT(whole.width, WIDTH);
    Image_Free(&whole);
    M_Stop();
}

TEST(a_screen_rect_fails_while_the_renderer_is_stopped)
{
    IMAGE image;
    CHECK(!Result_Log(
        Gfx_ReadScreenRect((GFX_RECT) { 0, 0, 1, 1 }, &g_HeapAllocator, &image),
        LOG_LEVEL_INFO));
    CHECK(image.pixels == nullptr);
}

TEST(a_failed_screen_read_fails_the_screen_rect)
{
    M_Start();
    IMAGE image;
    CHECK(!Result_Log(
        Gfx_ReadScreenRect((GFX_RECT) { 0, 0, 1, 1 }, &g_HeapAllocator, &image),
        LOG_LEVEL_INFO));
    CHECK(image.pixels == nullptr);
    M_Stop();
}

TEST(a_pixel_offset_keeps_the_projection_and_viewport)
{
    const GFX_VIEW view = {
        .id = 17,
        .view = Mat4_Identity(),
        .projection = Mat4_PerspectiveFovLH(0.5f, 0.75f, 30.0f, 1800.0f),
        .viewport = { 32, 16, 384, 448, 0, 1 },
    };
    const GFX_VIEW once = GfxView_OffsetPixels(&view, 0.5f, 0.25f);
    const GFX_VIEW twice = GfxView_OffsetPixels(&once, 0.5f, 0.25f);
    CHECK(twice.offset_x == 1.0f);
    CHECK(twice.offset_y == 0.5f);
    CHECK_EQ_INT(twice.id, view.id);
    CHECK(
        memcmp(&twice.projection, &view.projection, sizeof(view.projection))
        == 0);
    CHECK(memcmp(&twice.viewport, &view.viewport, sizeof(view.viewport)) == 0);
}

TEST(indexed_textures_support_the_null_backend)
{
    CHECK(Result_Log(
        Gfx_InitBackend(&g_GfxBackendNull, nullptr, WIDTH, HEIGHT),
        LOG_LEVEL_ERROR));
    GFX_TEXTURE *texture = nullptr;
    CHECK(
        Result_Log(GfxTexture_CreateIndexed(3, 2, &texture), LOG_LEVEL_ERROR));
    CHECK_EQ_INT(GfxTexture_GetWidth(texture), 3);
    CHECK_EQ_INT(GfxTexture_GetHeight(texture), 2);
    const uint8_t indices[] = { 0, 1, 0, 1, 0, 1 };
    const GFX_COLOR palette[] = { { 0, 0, 0, 255 }, { 255, 255, 255, 255 } };
    GfxTexture_UploadIndices(texture, (GFX_RECT) { 0, 0, 3, 2 }, indices);
    GfxTexture_UploadPalette(texture, 0, 2, palette);
    Gfx_BeginTick((GFX_COLOR) {});
    M_Draw4(&m_Alpha, texture, 0.0f, 0);
    Gfx_EndTick();
    CHECK(Result_Log(Gfx_Present(false, 0.0f, &m_Output), LOG_LEVEL_ERROR));
    GfxTexture_Destroy(texture);
    Gfx_Shutdown();
}

TEST(the_screen_depth_changes_between_ticks_and_clears_the_screen)
{
    CHECK(Result_Log(Gfx_SetScreen16Bit(true), LOG_LEVEL_ERROR));
    M_Start();
    Gfx_BeginTick((GFX_COLOR) {});
    Gfx_EndTick();
    CHECK_EQ_INT(m_Recording.events[0], EVENT_SET_16BIT);
    CHECK(m_Recording.screen_16bit);

    M_ClearEvents();
    CHECK(Result_Log(Gfx_SetScreen16Bit(true), LOG_LEVEL_ERROR));
    CHECK_EQ_INT(m_Recording.count, 0);

    Gfx_BeginTick((GFX_COLOR) {});
    CHECK(Result_Log(Gfx_SetScreen16Bit(false), LOG_LEVEL_ERROR));
    Gfx_EndTick();
    CHECK(m_Recording.screen_16bit);
    M_ClearEvents();
    Gfx_BeginTick((GFX_COLOR) {});
    Gfx_EndTick();
    CHECK(!m_Recording.screen_16bit);
    M_CheckEvents(
        (EVENT[]) { EVENT_SET_16BIT, EVENT_BEGIN_SCREEN, EVENT_END }, 3);

    CHECK(Result_Log(Gfx_SetScreen16Bit(true), LOG_LEVEL_ERROR));
    M_ClearEvents();
    CHECK(Result_Log(Gfx_Present(false, 0.0f, &m_Output), LOG_LEVEL_ERROR));
    M_CheckEvents((EVENT[]) { EVENT_BEGIN_WINDOW, EVENT_END }, 2);
    CHECK(Result_Log(Gfx_SetScreen16Bit(false), LOG_LEVEL_ERROR));
    M_Stop();
}
