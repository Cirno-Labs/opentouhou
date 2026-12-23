#include "tests/gfx_recorder.h"
#include "tests/test.h"
#include "th09/anm.h"

#include "core/base/color.h"
#include "core/base/memory.h"
#include "core/math/x87.h"
#include "stg/sse.h"

// Sets vm up on a 64 x 16 sprite of a 256 x 64 texture.
static void M_Setup(ANM_VM *const vm)
{
    GfxRecorder_Start();
    Anm_Init(&g_HeapAllocator);
    CHECK(Result_Log(
        Anm_CreateTexture(0, 256, 64, ANM_TEXTURE_RGBA8), LOG_LEVEL_ERROR));
    const ANM_SPRITE sprite = {
        .slot = 0,
        .x1 = 64.0f,
        .y1 = 16.0f,
        .texture_width = 256.0f,
        .texture_height = 64.0f,
        .u0 = 0.125f,
        .u1 = 0.375f,
        .v1 = 0.25f,
        .width = 64.0f,
        .height = 16.0f,
        .scale_x = 1.0f,
        .scale_y = 1.0f,
    };
    Anm_SetSpriteEntry(3, &sprite);
    Anm_ClearVm(vm);
    Anm_ResetVm(vm);
    Anm_SetSprite(vm, 3);
    Anm_ResetColorModulation();
    Anm_SetLastCamera(-1);
    Gfx_BeginTick((GFX_COLOR) {});
}

static void M_Teardown(void)
{
    GfxRecorder_Stop();
    Anm_Shutdown();
}

TEST(unrotated_sprites_round_after_the_shake)
{
    ANM_VM vm;
    M_Setup(&vm);
    vm.pos = (VEC3) { 100.25f, 50.75f, 0.5f };
    vm.uv_scroll_x = 0.125f;
    ANM_DRAW draw = Anm_GetScreenDraw();
    Anm_DrawUnrotated(&vm, &draw);
    draw.shake = (VEC2) { 1.5f, 0.0f };
    Anm_DrawUnrotated(&vm, &draw);
    Anm_DrawNoRound(&vm, &draw);
    Gfx_EndTick();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 3);
    const GFX_RECORDED_QUAD *const quad = GfxRecorder_Quad(0);
    CHECK(quad->vertices[0].position.x == 67.5f);
    CHECK(quad->vertices[0].position.y == 42.5f);
    CHECK(quad->vertices[2].position.x == 131.5f);
    CHECK(quad->vertices[2].position.y == 58.5f);
    CHECK(quad->vertices[0].uv.x == 0.25f);
    CHECK(quad->vertices[2].uv.x == 0.5f);
    CHECK(GfxRecorder_Quad(1)->vertices[0].position.x == 69.5f);
    CHECK(GfxRecorder_Quad(2)->vertices[0].position.x == 69.75f);
    M_Teardown();
}

TEST(sprites_outside_the_viewport_are_skipped)
{
    ANM_VM vm;
    M_Setup(&vm);
    const ANM_DRAW draw = Anm_GetScreenDraw();
    vm.pos = (VEC3) { -40.0f, 50.0f, 0.0f };
    Anm_DrawNoRound(&vm, &draw);
    vm.pos.x = -31.0f;
    Anm_DrawNoRound(&vm, &draw);
    vm.color &= 0x00ffffffu;
    Anm_DrawNoRound(&vm, &draw);
    Gfx_EndTick();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 1);
    M_Teardown();
}

TEST(screen_sprites_blend_without_rejecting_overlapping_depths)
{
    ANM_VM vm;
    M_Setup(&vm);
    const ANM_DRAW draw = Anm_GetScreenDraw();
    vm.pos = (VEC3) { 100.0f, 100.0f, 0.0f };
    Anm_DrawNoRound(&vm, &draw);
    vm.pos.z = 0.5f;
    vm.blend_mode = ANM_BLEND_ADD;
    Anm_DrawNoRound(&vm, &draw);
    Gfx_EndTick();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 2);
    CHECK_EQ_INT(GfxRecorder_Quad(0)->state.blend, GFX_BLEND_ALPHA);
    CHECK_EQ_INT(GfxRecorder_Quad(1)->state.blend, GFX_BLEND_ADD);
    for (int32_t i = 0; i < 2; i++) {
        CHECK_EQ_INT(GfxRecorder_Quad(i)->state.depth_test, GFX_DEPTH_ALWAYS);
        CHECK(GfxRecorder_Quad(i)->state.depth_write);
        CHECK_EQ_INT(GfxRecorder_Quad(i)->state.filter, GFX_FILTER_LINEAR);
    }
    M_Teardown();
}

TEST(colors_modulate_and_color2_replaces_color)
{
    ANM_VM vm;
    M_Setup(&vm);
    const ANM_DRAW draw = Anm_GetScreenDraw();
    vm.pos = (VEC3) { 100.0f, 100.0f, 0.0f };
    vm.color = COLOR_ARGB(0x80, 0x40, 0x20, 0x10);
    Anm_SetColorModulation(COLOR_ARGB(0x80, 0xff, 0x40, 0x80));
    Anm_DrawNoRound(&vm, &draw);
    Anm_ResetColorModulation();
    vm.color2 = COLOR_ARGB(0x11, 0x22, 0x33, 0x44);
    vm.use_color2 = true;
    Anm_DrawNoRound(&vm, &draw);
    Gfx_EndTick();
    const GFX_COLOR modulated = GfxRecorder_Quad(0)->vertices[0].color;
    CHECK_EQ_INT(modulated.alpha, 0x80);
    CHECK_EQ_INT(modulated.red, 0x7f);
    CHECK_EQ_INT(modulated.green, 0x10);
    CHECK_EQ_INT(modulated.blue, 0x10);
    const GFX_COLOR second = GfxRecorder_Quad(1)->vertices[0].color;
    CHECK_EQ_INT(second.alpha, 0x11);
    CHECK_EQ_INT(second.blue, 0x44);
    M_Teardown();
}

TEST(rotated_sprites_turn_the_other_way_from_th06)
{
    ANM_VM vm;
    M_Setup(&vm);
    const ANM_DRAW draw = Anm_GetScreenDraw();
    vm.pos = (VEC3) { 100.0f, 100.0f, 0.0f };
    vm.rotation.z = 0.5f;
    Anm_Draw(&vm, &draw);
    float s;
    float c;
    X87_SinCos(0.5f, &s, &c);
    Gfx_EndTick();
    const GFX_VERTEX *const top_right = &GfxRecorder_Quad(0)->vertices[1];
    CHECK(top_right->position.x == 32.0f * c - -8.0f * s + 100.0f);
    CHECK(top_right->position.y == 32.0f * s + -8.0f * c + 100.0f);
    M_Teardown();
}

TEST(projected_sprites_scale_by_the_right_vector_and_reject_depth)
{
    ANM_VM vm;
    M_Setup(&vm);
    GFX_VIEW camera = {
        .view = Mat4_Identity(),
        .projection = Mat4_Identity(),
        .viewport = { 0, 0, 512, 480, 0, 1 },
    };
    GFX_VIEW stage = camera;
    stage.projection.m[0][0] = 2.0f;
    Anm_SetCameras(SIDE_P1, &camera, &stage, (VEC3) { 0.03125f, 0.0f, 0.0f });
    Anm_SetCamera(SIDE_P1, ANM_CAMERA_FIXED);
    const ANM_DRAW draw = Anm_GetScreenDraw();
    vm.pos = (VEC3) { 0.5f, 0.5f, 0.25f };
    Anm_DrawProjected(&vm, &draw);
    vm.pos.z = 1.5f;
    Anm_DrawProjected(&vm, &draw);
    vm.pos.z = -0.25f;
    Anm_DrawProjected(&vm, &draw);
    Gfx_EndTick();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 1);
    const GFX_VERTEX *const top_left = &GfxRecorder_Quad(0)->vertices[0];
    CHECK(top_left->position.x == 128.0f);
    CHECK(top_left->position.y == 56.0f);
    // D3DX8's SSE division leaves the depth a step below 0.25 on Intel.
    MAT4 world = Mat4_Identity();
    world.m[3][2] = 0.25f;
    const VEC3 center = Sse_Vec3Project(
        (VEC3) {}, &camera.viewport, &camera.projection, &camera.view, &world);
    CHECK(top_left->position.z == center.z);
    M_Teardown();
}

TEST(draw_3d_sets_up_the_camera_of_its_flag)
{
    ANM_VM vm;
    M_Setup(&vm);
    GFX_VIEW camera = {
        .view = Mat4_Identity(),
        .projection = Mat4_Identity(),
        .viewport = { 0, 0, 512, 480, 0, 1 },
    };
    GFX_VIEW stage = camera;
    stage.projection.m[0][0] = 2.0f;
    camera.id = ANM_VIEW_CAMERA + SIDE_P1;
    stage.id = ANM_VIEW_STAGE + SIDE_P1;
    Anm_SetCameras(SIDE_P1, &camera, &stage, (VEC3) { 0.03125f, 0.0f, 0.0f });
    Anm_SetCamera(SIDE_P1, ANM_CAMERA_FIXED);
    const ANM_DRAW draw = Anm_GetScreenDraw();
    vm.pos = (VEC3) { 0.5f, 0.5f, 0.25f };
    vm.scale_x = 2.0f;
    vm.scale_changed = true;
    vm.stage_camera = true;
    Anm_Draw3D(&vm, &draw);
    CHECK(!vm.scale_changed && !vm.rotation_changed);
    CHECK(vm.draw_matrix.m[0][0] == 0.5f);
    // The stage camera stays current for the projected sprite after it.
    Anm_DrawProjected(&vm, &draw);
    // The flag matches the last 3D sprite's, so the fixed camera stays.
    Anm_SetCamera(SIDE_P1, ANM_CAMERA_FIXED);
    Anm_Draw3D(&vm, &draw);
    Anm_SetLastCamera(-1);
    Anm_Draw3D(&vm, &draw);
    Gfx_EndTick();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 4);
    const GFX_RECORDED_QUAD *const quad = GfxRecorder_Quad(0);
    const float fixed = GfxRecorder_Quad(2)->view.projection.m[0][0];
    CHECK(quad->view.projection.m[0][0] == 2.0f * fixed);
    CHECK(quad->vertices[0].position.x == -128.0f * 0.5f + 0.5f);
    // The world goes with the quad, apart from the camera's view.
    CHECK(quad->has_world && quad->world.m[0][0] == 0.5f);
    CHECK(!GfxRecorder_Quad(1)->has_world);
    // Only the quads with a world take the color as a texture factor.
    CHECK(quad->state.factor_color);
    CHECK(!GfxRecorder_Quad(1)->state.factor_color);
    CHECK(quad->vertices[0].uv.x == 0.125f);
    CHECK(quad->vertices[1].uv.x == 0.25f + 0.125f);
    CHECK(GfxRecorder_Quad(1)->vertices[0].position.x == 512.0f - 1024.0f);
    CHECK(GfxRecorder_Quad(3)->view.projection.m[0][0] == 2.0f * fixed);
    M_Teardown();
}

TEST(strips_draw_a_quad_per_vertex_pair)
{
    ANM_VM vm;
    M_Setup(&vm);
    ANM_DRAW draw = Anm_GetScreenDraw();
    draw.interpolate = true;
    draw.part = 5;
    vm.blend_mode = ANM_BLEND_ADD;
    ANM_STRIP_VERTEX vertices[6];
    for (int32_t i = 0; i < 6; i++) {
        vertices[i] = (ANM_STRIP_VERTEX) {
            { 10.0f * (float)(i / 2), 20.0f * (float)(i % 2), 0.5f },
            0x40000000u | (uint32_t)i,
            { (float)i, 0.0f },
        };
    }
    Anm_DrawStrip(&vm, vertices, 6, &draw);
    Gfx_EndTick();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 2);
    const GFX_RECORDED_QUAD *const second = GfxRecorder_Quad(1);
    CHECK(second->state.blend == GFX_BLEND_ADD);
    CHECK(second->view.pretransformed);
    CHECK(second->vertices[0].position.x == 10.0f);
    CHECK(second->vertices[0].position.y == 0.0f);
    CHECK(second->vertices[1].uv.x == 3.0f);
    CHECK(second->vertices[2].uv.x == 5.0f);
    CHECK(second->vertices[3].uv.x == 4.0f);
    CHECK_EQ_INT(second->vertices[2].color.blue, 5);
    CHECK_EQ_INT(second->vertices[2].color.alpha, 0x40);
    M_Teardown();
}

// Draws a strip of two quads at x, its texture scrolled by scroll.
static void M_DrawScrolledStrip(
    ANM_VM *const vm, const ANM_DRAW *const draw, const float x,
    const float scroll)
{
    vm->uv_scroll_x = scroll;
    ANM_STRIP_VERTEX vertices[6];
    for (int32_t i = 0; i < 6; i++) {
        const float column = (float)(i / 2);
        const float row = (float)(i % 2);
        vertices[i] = (ANM_STRIP_VERTEX) {
            { x + 10.0f * column, 20.0f * row, 0.5f },
            0xff000000u,
            { 0.25f * column + scroll, row },
        };
    }
    Anm_DrawStrip(vm, vertices, 6, draw);
}

TEST(strips_blend_their_place_and_scroll_between_ticks)
{
    ANM_VM vm;
    M_Setup(&vm);
    ANM_DRAW draw = Anm_GetScreenDraw();
    draw.interpolate = true;
    draw.part = 1;
    M_DrawScrolledStrip(&vm, &draw, 0.0f, 0.0f);
    Gfx_EndTick();
    Gfx_BeginTick((GFX_COLOR) {});
    M_DrawScrolledStrip(&vm, &draw, 8.0f, 0.125f);
    Gfx_EndTick();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 2);
    CHECK(GfxRecorder_QuadId(1) == GfxRecorder_QuadId(0) + 1);
    const GFX_VERTEX *const halfway = GfxRecorder_Blend(0.5f, 1);
    CHECK(halfway[0].position.x == 14.0f);
    CHECK(halfway[0].uv.x == 0.3125f);
    M_Teardown();
}

// Draws a fan of two quads at x.
static void M_DrawFanAt(
    const ANM_VM *const vm, const ANM_DRAW *const draw, const float x)
{
    ANM_STRIP_VERTEX vertices[5];
    for (int32_t i = 0; i < 5; i++) {
        vertices[i] = (ANM_STRIP_VERTEX) {
            { x + (float)i, 2.0f * (float)i, 0.0f },
            0xff000000u,
            { 0.0f, 0.0f },
        };
    }
    Anm_DrawFan(vm, vertices, 5, draw);
}

TEST(fans_blend_between_ticks)
{
    ANM_VM vm;
    M_Setup(&vm);
    ANM_DRAW draw = Anm_GetScreenDraw();
    draw.interpolate = true;
    draw.part = 1;
    M_DrawFanAt(&vm, &draw, 0.0f);
    Gfx_EndTick();
    Gfx_BeginTick((GFX_COLOR) {});
    M_DrawFanAt(&vm, &draw, 8.0f);
    Gfx_EndTick();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 2);
    CHECK(GfxRecorder_QuadId(0) != 0);
    CHECK(GfxRecorder_QuadId(1) == GfxRecorder_QuadId(0) + 1);
    // Quad 1 starts at the fan's fourth vertex.
    CHECK(GfxRecorder_Blend(0.5f, 1)[0].position.x == 7.0f);
    M_Teardown();
}

TEST(colored_fans_strips_and_lines_take_a_part_per_quad)
{
    ANM_VM vm;
    M_Setup(&vm);
    ANM_DRAW draw = Anm_GetScreenDraw();
    draw.interpolate = true;
    ANM_FAN_VERTEX vertices[5];
    for (int32_t i = 0; i < 5; i++) {
        vertices[i] = (ANM_FAN_VERTEX) {
            { (float)i, 3.0f * (float)(i % 2), 0.0f },
            0x80ffffffu,
        };
    }
    Anm_DrawColoredFan(&vm, vertices, 5, &draw);
    draw.part = 4;
    Anm_DrawColoredStrip(&vm, vertices, 4, &draw);
    draw.part = 8;
    Anm_DrawColoredLineStrip(&vm, vertices, 3, &draw);
    Anm_DrawColoredLineStrip(nullptr, vertices, 2, &draw);
    Gfx_EndTick();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 6);
    const uint64_t first = GfxRecorder_QuadId(0);
    CHECK(first != 0);
    const uint64_t parts[5] = { 0, 1, 4, 8, 9 };
    for (int32_t i = 0; i < 5; i++) {
        CHECK(GfxRecorder_QuadId(i) == first + parts[i]);
    }
    CHECK(GfxRecorder_QuadId(5) == 0);
    M_Teardown();
}

TEST(strips_of_hidden_or_transparent_sprites_are_skipped)
{
    ANM_VM vm;
    M_Setup(&vm);
    const ANM_DRAW draw = Anm_GetScreenDraw();
    const ANM_STRIP_VERTEX vertices[4] = {};
    vm.visible = false;
    Anm_DrawStrip(&vm, vertices, 4, &draw);
    vm.visible = true;
    vm.color &= 0x00ffffffu;
    Anm_DrawStrip(&vm, vertices, 4, &draw);
    Gfx_EndTick();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 0);
    M_Teardown();
}

TEST(blend_modes_2_and_3_keep_the_last_blend)
{
    ANM_VM vm;
    M_Setup(&vm);
    const ANM_DRAW draw = Anm_GetScreenDraw();
    vm.pos = (VEC3) { 100.0f, 100.0f, 0.0f };
    const uint8_t modes[] = { ANM_BLEND_ALPHA, 2, ANM_BLEND_ADD, 3, 2 };
    const GFX_BLEND blends[] = {
        GFX_BLEND_ALPHA, GFX_BLEND_ALPHA, GFX_BLEND_ADD,
        GFX_BLEND_ADD,   GFX_BLEND_ADD,
    };
    for (int32_t i = 0; i < 5; i++) {
        vm.blend_mode = modes[i];
        Anm_DrawNoRound(&vm, &draw);
    }
    Gfx_EndTick();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 5);
    for (int32_t i = 0; i < 5; i++) {
        CHECK_EQ_INT(GfxRecorder_Quad(i)->state.blend, blends[i]);
    }
    M_Teardown();
}

TEST(draw_sprite_draws_as_the_draw_mode_says)
{
    ANM_VM vm;
    M_Setup(&vm);
    const ANM_DRAW draw = Anm_GetScreenDraw();
    vm.pos = (VEC3) { 100.25f, 100.25f, 0.0f };
    vm.draw_mode = ANM_DRAW_MODE_UNROTATED;
    Anm_DrawSprite(&vm, &draw);
    vm.draw_mode = ANM_DRAW_MODE_ROTATED_NO_ROUND;
    Anm_DrawSprite(&vm, &draw);
    vm.draw_mode = 6;
    Anm_DrawSprite(&vm, &draw);
    Gfx_EndTick();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 2);
    CHECK(GfxRecorder_Quad(0)->vertices[0].position.x == 67.5f);
    CHECK(GfxRecorder_Quad(1)->vertices[0].position.x == 68.25f);
    M_Teardown();
}

TEST(sprites_take_the_size_of_the_vm)
{
    ANM_VM vm;
    M_Setup(&vm);
    const ANM_DRAW draw = Anm_GetScreenDraw();
    vm.pos = (VEC3) { 100.0f, 100.0f, 0.0f };
    vm.sprite_width = 32.0f;
    Anm_DrawNoRound(&vm, &draw);
    Gfx_EndTick();
    CHECK(GfxRecorder_Quad(0)->vertices[0].position.x == 84.0f);
    M_Teardown();
}

TEST(a_colored_fan_draws_untextured_triangle_pairs)
{
    ANM_VM vm;
    M_Setup(&vm);
    const ANM_DRAW draw = Anm_GetScreenDraw();
    vm.blend_mode = ANM_BLEND_ADD;
    ANM_FAN_VERTEX vertices[5];
    for (int32_t i = 0; i < 5; i++) {
        vertices[i] = (ANM_FAN_VERTEX) {
            { (float)i, 2.0f * (float)i, 0.0f },
            0x80000000u | (uint32_t)i,
        };
    }
    Anm_DrawColoredFan(&vm, vertices, 5, &draw);
    Gfx_EndTick();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 2);
    const GFX_RECORDED_QUAD *const last = GfxRecorder_Quad(1);
    CHECK(last->texture == nullptr);
    CHECK_EQ_INT(last->state.blend, GFX_BLEND_ADD);
    CHECK(last->vertices[0].position.x == 3.0f);
    CHECK(last->vertices[1].position.x == 0.0f);
    CHECK(last->vertices[3].position.x == 4.0f);
    CHECK_EQ_INT(last->vertices[2].color.blue, 4);
    M_Teardown();
}

TEST(a_line_strip_draws_a_pixel_wide_quad_per_line)
{
    ANM_VM vm;
    M_Setup(&vm);
    const ANM_DRAW draw = Anm_GetScreenDraw();
    const ANM_FAN_VERTEX vertices[3] = {
        { { 10.0f, 10.0f, 0.0f }, 0x80ffffffu },
        { { 20.0f, 10.0f, 0.0f }, 0x80ffffffu },
        { { 20.0f, 10.0f, 0.0f }, 0x80ffffffu },
    };
    Anm_DrawColoredLineStrip(nullptr, vertices, 3, &draw);
    Gfx_EndTick();
    // The second line has no length and draws nothing.
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 1);
    const GFX_RECORDED_QUAD *const line = GfxRecorder_Quad(0);
    CHECK(line->texture == nullptr);
    CHECK_EQ_INT(line->state.blend, GFX_BLEND_ALPHA);
    CHECK(line->vertices[0].position.x == 10.0f);
    CHECK(line->vertices[0].position.y == 10.5f);
    CHECK(line->vertices[2].position.x == 20.0f);
    CHECK(line->vertices[2].position.y == 9.5f);
    M_Teardown();
}

TEST(each_side_projects_through_its_own_camera)
{
    ANM_VM vm;
    M_Setup(&vm);
    GFX_VIEW p1 = {
        .view = Mat4_Identity(),
        .projection = Mat4_Identity(),
        .viewport = { 16, 16, 288, 448, 0, 1 },
    };
    GFX_VIEW p2 = p1;
    p2.viewport.x = 336;
    Anm_SetCameras(SIDE_P1, &p1, &p1, (VEC3) { 0.03125f, 0.0f, 0.0f });
    Anm_SetCameras(SIDE_P2, &p2, &p2, (VEC3) { 0.0625f, 0.0f, 0.0f });
    ANM_DRAW draw = Anm_GetScreenDraw();
    vm.pos = (VEC3) { 0.0f, 0.0f, 0.25f };
    Anm_SetCamera(SIDE_P1, ANM_CAMERA_FIXED);
    Anm_DrawProjected(&vm, &draw);
    Anm_SetCamera(SIDE_P2, ANM_CAMERA_FIXED);
    Anm_DrawProjected(&vm, &draw);
    Gfx_EndTick();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 2);
    const GFX_VERTEX *const left = GfxRecorder_Quad(0)->vertices;
    const GFX_VERTEX *const right = GfxRecorder_Quad(1)->vertices;
    const float p1_center = (left[0].position.x + left[1].position.x) / 2.0f;
    const float p2_center = (right[0].position.x + right[1].position.x) / 2.0f;
    CHECK(p2_center - p1_center == 320.0f);
    const float p1_width = left[1].position.x - left[0].position.x;
    const float p2_width = right[1].position.x - right[0].position.x;
    CHECK(p2_width == 2.0f * p1_width);
    M_Teardown();
}

TEST(mirrored_sprites_swap_their_left_and_right_texture_edges)
{
    ANM_VM vm;
    M_Setup(&vm);
    const ANM_DRAW draw = Anm_GetScreenDraw();
    vm.pos = (VEC3) { 100.0f, 100.0f, 0.0f };
    vm.uv_scroll_x = 0.5f;
    Anm_DrawUnrotated(&vm, &draw);
    Anm_DrawUnrotatedMirrored(&vm, &draw);
    Gfx_EndTick();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 2);
    const GFX_RECORDED_QUAD *const plain = GfxRecorder_Quad(0);
    const GFX_RECORDED_QUAD *const mirrored = GfxRecorder_Quad(1);
    CHECK(plain->vertices[0].uv.x == 0.625f);
    CHECK(plain->vertices[1].uv.x == 0.875f);
    CHECK(mirrored->vertices[0].uv.x == 0.875f);
    CHECK(mirrored->vertices[1].uv.x == 0.625f);
    CHECK(mirrored->vertices[0].position.x == plain->vertices[0].position.x);
    M_Teardown();
}

TEST(a_textured_fan_draws_hidden_sprites_without_depth_writes)
{
    ANM_VM vm;
    M_Setup(&vm);
    const ANM_DRAW draw = Anm_GetScreenDraw();
    vm.visible = false;
    ANM_STRIP_VERTEX vertices[5];
    for (int32_t i = 0; i < 5; i++) {
        vertices[i] = (ANM_STRIP_VERTEX) {
            { (float)i, 2.0f * (float)i, 0.0f },
            0x80000000u | (uint32_t)i,
            { (float)i, 1.0f },
        };
    }
    Anm_DrawFan(&vm, vertices, 5, &draw);
    Gfx_EndTick();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 2);
    const GFX_RECORDED_QUAD *const last = GfxRecorder_Quad(1);
    CHECK(last->texture == Anm_GetTexture(0));
    CHECK(!last->state.depth_write);
    CHECK(last->vertices[0].uv.x == 3.0f);
    CHECK(last->vertices[1].uv.x == 0.0f);
    CHECK(last->vertices[3].uv.x == 4.0f);
    CHECK_EQ_INT(last->vertices[2].color.blue, 4);
    M_Teardown();
}

TEST(a_colored_strip_draws_untextured_quads_per_vertex_pair)
{
    ANM_VM vm;
    M_Setup(&vm);
    const ANM_DRAW draw = Anm_GetScreenDraw();
    ANM_FAN_VERTEX vertices[6];
    for (int32_t i = 0; i < 6; i++) {
        vertices[i] = (ANM_FAN_VERTEX) {
            { 10.0f * (float)(i / 2), 20.0f * (float)(i % 2), 0.0f },
            0x80000000u | (uint32_t)i,
        };
    }
    Anm_DrawColoredStrip(&vm, vertices, 6, &draw);
    Gfx_EndTick();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 2);
    const GFX_RECORDED_QUAD *const second = GfxRecorder_Quad(1);
    CHECK(second->texture == nullptr);
    CHECK(!second->state.depth_write);
    CHECK(second->vertices[0].position.x == 10.0f);
    CHECK_EQ_INT(second->vertices[1].color.blue, 3);
    CHECK_EQ_INT(second->vertices[2].color.blue, 5);
    CHECK_EQ_INT(second->vertices[3].color.blue, 4);
    M_Teardown();
}

TEST(draw_rect_discards_alpha_below_the_reference)
{
    GfxRecorder_Start();
    Gfx_BeginTick((GFX_COLOR) {});
    Anm_DrawRect((GFX_RECT) { 32, 16, 384, 448 }, 0x03ffffffu);
    Gfx_EndTick();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 1);
    const GFX_RECORDED_QUAD *const quad = GfxRecorder_Quad(0);
    CHECK(quad->state.blend == GFX_BLEND_ALPHA);
    CHECK_EQ_INT(quad->state.alpha_ref, 4);
    CHECK_EQ_INT(quad->vertices[0].color.alpha, 3);
    GfxRecorder_Stop();
}
