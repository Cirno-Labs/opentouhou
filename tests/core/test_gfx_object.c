#include "tests/test.h"

#include "core/gfx/backend.h"
#include "core/math/common.h"
#include "core/math/mat4.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// Pins GfxObject_Project to DXVK's float order, by a second implementation
// in DXVK's own form: a Matrix4 holds the rows of a D3DMATRIX as its
// vectors, and m1 * m2 sums vectors of m1 scaled by elements of m2.
// OTH_DRAWS may name a draws.txt that --dump-draws wrote; each of its
// draws with a world is then checked too.

typedef struct {
    float v[4];
} M_VECTOR4;

typedef struct {
    M_VECTOR4 data[4];
} M_MATRIX4;

static M_VECTOR4 M_Scale(const M_VECTOR4 a, const float s)
{
    return (M_VECTOR4) { { a.v[0] * s, a.v[1] * s, a.v[2] * s, a.v[3] * s } };
}

static M_VECTOR4 M_Add(const M_VECTOR4 a, const M_VECTOR4 b)
{
    return (M_VECTOR4) {
        { a.v[0] + b.v[0], a.v[1] + b.v[1], a.v[2] + b.v[2], a.v[3] + b.v[3] },
    };
}

// DXVK's operator*(m1, m2): result[i] = m1[0] * m2[i][0] + m1[1] * m2[i][1]
// + m1[2] * m2[i][2] + m1[3] * m2[i][3], added left to right.
static M_MATRIX4 M_Multiply(
    const M_MATRIX4 *const m1, const M_MATRIX4 *const m2)
{
    M_MATRIX4 result;
    for (int32_t i = 0; i < 4; i++) {
        const float *const b = m2->data[i].v;
        M_VECTOR4 sum = M_Scale(m1->data[0], b[0]);
        sum = M_Add(sum, M_Scale(m1->data[1], b[1]));
        sum = M_Add(sum, M_Scale(m1->data[2], b[2]));
        sum = M_Add(sum, M_Scale(m1->data[3], b[3]));
        result.data[i] = sum;
    }
    return result;
}

static M_MATRIX4 M_Load(const MAT4 *const matrix)
{
    M_MATRIX4 loaded;
    memcpy(&loaded, matrix, sizeof(loaded));
    return loaded;
}

static void M_CheckBits(
    const char *const name, const float actual, const float expected)
{
    if (memcmp(&actual, &expected, sizeof(float)) != 0) {
        TEST_FAIL("%s: expected %a, got %a", name, expected, actual);
    }
}

// Checks GfxObject_Project against DXVK's WorldView = view * world and
// WorldViewProj = projection * WorldView.
static void M_CheckProduct(
    const MAT4 *const world, const MAT4 *const view,
    const MAT4 *const projection)
{
    const GFX_VIEW gfx_view = { .view = *view, .projection = *projection };
    const GFX_PASS_OBJECT object = GfxObject_Project(world, &gfx_view);
    const M_MATRIX4 dxvk_world = M_Load(world);
    const M_MATRIX4 dxvk_view = M_Load(view);
    const M_MATRIX4 dxvk_projection = M_Load(projection);
    const M_MATRIX4 world_view = M_Multiply(&dxvk_view, &dxvk_world);
    const M_MATRIX4 world_view_projection =
        M_Multiply(&dxvk_projection, &world_view);
    for (int32_t row = 0; row < 4; row++) {
        for (int32_t col = 0; col < 4; col++) {
            M_CheckBits(
                "world_view_projection",
                object.world_view_projection.m[row][col],
                world_view_projection.data[row].v[col]);
        }
    }
    M_CheckBits("z0", object.world_view_z.x, world_view.data[0].v[2]);
    M_CheckBits("z1", object.world_view_z.y, world_view.data[1].v[2]);
    M_CheckBits("z2", object.world_view_z.z, world_view.data[2].v[2]);
    M_CheckBits("z3", object.world_view_z.w, world_view.data[3].v[2]);
}

// Returns a float of any sign and of exponents from 2^-12 to 2^12, or a
// zero of either sign, from the generator state.
static float M_Random(uint32_t *const state)
{
    *state = *state * 1664525u + 1013904223u;
    const uint32_t bits = *state;
    if ((bits & 7u) == 0) {
        return (bits & 8u) != 0 ? -0.0f : 0.0f;
    }
    const uint32_t exponent = 127u - 12u + ((bits >> 4) % 25u);
    const uint32_t value =
        (bits & 0x80000000u) | (exponent << 23) | ((bits >> 9) & 0x7fffffu);
    float result = 0.0f;
    memcpy(&result, &value, sizeof(result));
    return result;
}

static MAT4 M_RandomMatrix(uint32_t *const state)
{
    MAT4 matrix;
    for (int32_t row = 0; row < 4; row++) {
        for (int32_t col = 0; col < 4; col++) {
            matrix.m[row][col] = M_Random(state);
        }
    }
    return matrix;
}

TEST(a_sprite_world_in_a_stage_camera_matches_dxvk)
{
    const VEC3 eye = { 224.0f, -1234.5678f, 810.3f };
    const VEC3 at = { 224.0f, 1100.0f / 3.0f, 0.0f };
    const VEC3 up = { 0.0f, 1.0f, 0.0f };
    const MAT4 view = Mat4_LookAtLH(eye, at, up);
    const MAT4 projection = Mat4_PerspectiveFovLH(
        MATH_PI * 30.0f / 180.0f, 384.0f / 448.0f, 100.0f, 10000.0f);
    MAT4 world = Mat4_Identity();
    const float angle = MATH_QUARTER_PI / 3.0f;
    world.m[0][0] = 1.37f * cosf(angle);
    world.m[0][1] = 1.37f * sinf(angle);
    world.m[1][0] = 0.91f * sinf(angle);
    world.m[1][1] = -0.91f * cosf(angle);
    world.m[3][0] = 192.25f;
    world.m[3][1] = 3104.6f / 7.0f;
    world.m[3][2] = -0.0f;
    M_CheckProduct(&world, &view, &projection);
}

TEST(random_matrices_match_dxvk_bit_for_bit)
{
    uint32_t state = 12345u;
    for (int32_t i = 0; i < 2000; i++) {
        const MAT4 world = M_RandomMatrix(&state);
        const MAT4 view = M_RandomMatrix(&state);
        const MAT4 projection = M_RandomMatrix(&state);
        M_CheckProduct(&world, &view, &projection);
    }
}

// Reads the 16 floats after name on line into out, row by row.
static bool M_ReadMatrix(
    const char *const line, const char *const name, MAT4 *const out,
    bool *const present)
{
    const size_t length = strlen(name);
    if (strncmp(line, name, length) != 0 || line[length] != ' ') {
        return false;
    }
    const char *cursor = line + length;
    *present = strncmp(cursor, " none", 5) != 0;
    for (int32_t i = 0; i < 16 && *present; i++) {
        char *end = nullptr;
        const uint32_t bits = (uint32_t)strtoul(cursor, &end, 16);
        memcpy(&out->m[i / 4][i % 4], &bits, sizeof(float));
        cursor = end;
    }
    return true;
}

TEST(dumped_draws_match_dxvk)
{
    const char *const path = getenv("OTH_DRAWS");
    if (path == nullptr || path[0] == '\0') {
        return;
    }
    FILE *const file = fopen(path, "r");
    if (file == nullptr) {
        TEST_FAIL("cannot read %s", path);
        return;
    }
    char line[1024];
    MAT4 world = {};
    MAT4 view = {};
    bool has_world = false;
    bool present = false;
    int32_t checked = 0;
    MAT4 projection = {};
    while (fgets(line, sizeof(line), file) != nullptr) {
        if (M_ReadMatrix(line, "world", &world, &present)) {
            has_world = present;
            continue;
        }
        M_ReadMatrix(line, "view", &view, &present);
        const bool last =
            M_ReadMatrix(line, "projection", &projection, &present);
        if (last && has_world) {
            M_CheckProduct(&world, &view, &projection);
            checked++;
        }
    }
    fclose(file);
    printf("checked %d draws of %s\n", (int)checked, path);
}
