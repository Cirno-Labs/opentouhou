#include "tests/test.h"

#include "core/math/common.h"
#include "core/math/mat4.h"

#include <math.h>
#include <stdint.h>
#include <string.h>

static uint32_t M_Bits(const float x)
{
    uint32_t bits = 0;
    memcpy(&bits, &x, sizeof(bits));
    return bits;
}

static bool M_Near(const float a, const float b)
{
    return fabsf(a - b) < 0.0005f;
}

TEST(identity_leaves_a_point_unchanged)
{
    const MAT4 identity = Mat4_Identity();
    const VEC3 v = { 1.0f, -2.0f, 3.0f };
    const VEC3 r = Mat4_TransformCoord(v, &identity);
    CHECK(r.x == v.x && r.y == v.y && r.z == v.z);
}

TEST(multiply_composes_left_to_right)
{
    // a translates by (1,0,0), b translates by (0,2,0); v*(a*b) should
    // apply a's translation then b's.
    MAT4 a = Mat4_Identity();
    a.m[3][0] = 1.0f;
    MAT4 b = Mat4_Identity();
    b.m[3][1] = 2.0f;
    const MAT4 ab = Mat4_Multiply(&a, &b);
    const VEC3 v = { 0.0f, 0.0f, 0.0f };
    const VEC3 r = Mat4_TransformCoord(v, &ab);
    CHECK(r.x == 1.0f && r.y == 2.0f && r.z == 0.0f);
}

TEST(multiply_sums_products_in_pairs)
{
    // D3DX8's x87 multiply adds the first and third products, then the
    // second and fourth: 1 + -1 first keeps the tiny second product.
    MAT4 a = { 0 };
    a.m[0][0] = 1.0f;
    a.m[0][1] = 0x1p-24f;
    a.m[0][2] = -1.0f;
    MAT4 b = { 0 };
    b.m[0][0] = 1.0f;
    b.m[1][0] = 1.0f;
    b.m[2][0] = 1.0f;
    const MAT4 ab = Mat4_Multiply(&a, &b);
    CHECK(ab.m[0][0] == 0x1p-24f);
}

TEST(transform_coord_multiplies_by_the_inverse_w)
{
    MAT4 m = Mat4_Identity();
    m.m[3][3] = 3.0f;
    const VEC3 r = Mat4_TransformCoord((VEC3) { 5.0f, 0.0f, 0.0f }, &m);
    // 5 * (1 / 3), where 5 / 3 would give 0x1.aaaaaap+0.
    CHECK(r.x == 0x1.aaaaacp+0f);
}

TEST(transform_coord_keeps_a_w_near_one)
{
    MAT4 m = Mat4_Identity();
    m.m[3][3] = 1.0f + 0x1p-20f;
    const VEC3 r = Mat4_TransformCoord((VEC3) { 5.0f, 0.0f, 0.0f }, &m);
    CHECK(r.x == 5.0f);
}

TEST(lookat_places_the_camera_at_the_origin)
{
    const VEC3 eye = { 0.0f, 0.0f, -5.0f };
    const VEC3 at = { 0.0f, 0.0f, 0.0f };
    const VEC3 up = { 0.0f, 1.0f, 0.0f };
    const MAT4 view = Mat4_LookAtLH(eye, at, up);
    // The eye transforms to the origin of view space.
    const VEC3 r = Mat4_TransformCoord(eye, &view);
    CHECK(M_Near(r.x, 0.0f));
    CHECK(M_Near(r.y, 0.0f));
    CHECK(M_Near(r.z, 0.0f));
    // A point straight ahead of the camera lands on the +z axis.
    const VEC3 ahead = { 0.0f, 0.0f, 0.0f };
    const VEC3 ra = Mat4_TransformCoord(ahead, &view);
    CHECK(M_Near(ra.x, 0.0f));
    CHECK(M_Near(ra.y, 0.0f));
    CHECK(ra.z > 0.0f);
}

TEST(a_quaternion_turns_x_into_y_about_z)
{
    // A quarter turn about z: sin(pi/4) on the axis, cos(pi/4) as w.
    const VEC4 q = { 0.0f, 0.0f, 0.70710677f, 0.70710677f };
    const MAT4 m = Mat4_RotationQuaternion(q);
    const VEC3 r = Mat4_TransformCoord((VEC3) { 1.0f, 0.0f, 0.0f }, &m);
    CHECK(M_Near(r.x, 0.0f));
    CHECK(M_Near(r.y, 1.0f));
    CHECK(M_Near(r.z, 0.0f));
}

TEST(the_identity_quaternion_gives_the_identity)
{
    const MAT4 m = Mat4_RotationQuaternion((VEC4) { 0.0f, 0.0f, 0.0f, 1.0f });
    const MAT4 identity = Mat4_Identity();
    for (int i = 0; i < 4; i++) {
        for (int j = 0; j < 4; j++) {
            CHECK(m.m[i][j] == identity.m[i][j]);
        }
    }
}

TEST(a_quaternion_subtracts_each_diagonal_square_in_turn)
{
    // D3DX8 takes 1 - 2yy - 2zz as two roundings, where 1 - 2(yy + zz)
    // would end two ulps higher for m00 and one lower for m11.
    const VEC4 q = { 0.1f, 0.6f, 0.2f, 0.7681146f };
    const MAT4 m = Mat4_RotationQuaternion(q);
    CHECK_EQ_INT(M_Bits(m.m[0][0]), 0x3e4cccca);
    CHECK_EQ_INT(M_Bits(m.m[1][1]), 0x3f666667);
    CHECK_EQ_INT(M_Bits(m.m[2][2]), 0x3e851eb8);
}

TEST(perspective_matches_the_documented_formula)
{
    const float fov_y = MATH_PI_RATIO(1, 3);
    const float aspect = 1.3333333f;
    const float near_z = 1.0f;
    const float far_z = 100.0f;
    const MAT4 m = Mat4_PerspectiveFovLH(fov_y, aspect, near_z, far_z);
    const float y_scale = cosf(fov_y / 2.0f) / sinf(fov_y / 2.0f);
    const float x_scale = y_scale / aspect;
    CHECK(M_Near(m.m[0][0], x_scale));
    CHECK(M_Near(m.m[1][1], y_scale));
    CHECK(M_Near(m.m[2][2], far_z / (far_z - near_z)));
    CHECK(M_Near(m.m[3][2], -near_z * far_z / (far_z - near_z)));
    CHECK(m.m[3][2] == -(m.m[2][2] * near_z));
    CHECK(m.m[2][3] == 1.0f);
    CHECK(m.m[0][1] == 0.0f && m.m[1][0] == 0.0f);
}

TEST(project_maps_the_origin_to_the_viewport_center)
{
    const VIEWPORT viewport = { 0.0f, 0.0f, 640.0f, 480.0f, 0.0f, 1.0f };
    const MAT4 world = Mat4_Identity();
    const VEC3 eye = { 0.0f, 0.0f, -5.0f };
    const VEC3 at = { 0.0f, 0.0f, 0.0f };
    const VEC3 up = { 0.0f, 1.0f, 0.0f };
    const MAT4 view = Mat4_LookAtLH(eye, at, up);
    const MAT4 projection = Mat4_PerspectiveFovLH(
        MATH_PI_RATIO(1, 3), 640.0f / 480.0f, 1.0f, 100.0f);
    const VEC3 v = { 0.0f, 0.0f, 0.0f };
    const VEC3 r = Mat4_Project(v, &viewport, &projection, &view, &world);
    CHECK(M_Near(r.x, 320.0f));
    CHECK(M_Near(r.y, 240.0f));
}
