#include "tests/test.h"
#include "th11/d3dx.h"

#include <float.h>
#include <math.h>

TEST(matrix_outer_rows_keep_their_paired_sum)
{
    const MAT4 left = { .m = {
                            { 1, 1, 1, 1 },
                            { 1, 1, 1, 1 },
                            { 1, 1, 1, 1 },
                            { 1, 1, 1, 1 },
                        }, };
    const MAT4 right = { .m = {
                             { 0x1p24f, 0, 0, 0 },
                             { 1, 0, 0, 0 },
                             { 1, 0, 0, 0 },
                             { -0x1p24f, 0, 0, 0 },
                         }, };
    const MAT4 result = D3dx_MatrixMultiply(&left, &right);
    CHECK(result.m[0][0] == 1.0f);
    CHECK(result.m[1][0] == 0.0f);
    CHECK(result.m[2][0] == 0.0f);
    CHECK(result.m[3][0] == 1.0f);
}

TEST(vector_transform_keeps_homogeneous_w_without_dividing)
{
    MAT4 matrix = Mat4_Identity();
    matrix.m[3][3] = 2.0f;
    const VEC4 value = D3dx_Vec3Transform((VEC3) { 4, 5, 6 }, &matrix);
    CHECK(value.x == 4.0f);
    CHECK(value.y == 5.0f);
    CHECK(value.z == 6.0f);
    CHECK(value.w == 2.0f);
}

TEST(project_halves_before_multiplying_the_viewport_width)
{
    GFX_VIEW view = {
        .view = Mat4_Identity(),
        .projection = Mat4_Identity(),
        .viewport = { 0, 0, 3, 3, 0, 1 },
    };
    const MAT4 world = Mat4_Identity();
    const VEC3 result =
        D3dx_Vec3Project((VEC3) { FLT_MAX * 0.5f, 0, 0 }, &view, &world);
    CHECK(isfinite(result.x));
    CHECK(result.x > FLT_MAX * 0.5f);
    CHECK(result.y == 1.5f);
}

TEST(normalization_clears_unordered_or_tiny_lengths)
{
    const VEC3 unordered = D3dx_Vec3Normalize((VEC3) { NAN, 0, 0 });
    CHECK(unordered.x == 0.0f && unordered.y == 0.0f && unordered.z == 0.0f);
    const VEC3 tiny = D3dx_Vec3Normalize((VEC3) { 0x1p-24f, 0, 0 });
    CHECK(tiny.x == 0.0f && tiny.y == 0.0f && tiny.z == 0.0f);
    const VEC3 normalized = D3dx_Vec3Normalize((VEC3) { 3, 4, 0 });
    CHECK(normalized.x > 0.5999f && normalized.x < 0.6001f);
    CHECK(normalized.y > 0.7999f && normalized.y < 0.8001f);
}
