#include "tests/test.h"

#include "core/math/vec.h"

#include <math.h>

static bool M_Near(const float a, const float b)
{
    return fabsf(a - b) < 0.0005f;
}

TEST(add_sub_and_scale)
{
    const VEC3 a = { 1.0f, 2.0f, 3.0f };
    const VEC3 b = { 4.0f, 5.0f, 6.0f };
    const VEC3 sum = Vec3_Add(a, b);
    CHECK(sum.x == 5.0f && sum.y == 7.0f && sum.z == 9.0f);
    const VEC3 diff = Vec3_Sub(b, a);
    CHECK(diff.x == 3.0f && diff.y == 3.0f && diff.z == 3.0f);
    const VEC3 scaled = Vec3_Scale(a, 2.0f);
    CHECK(scaled.x == 2.0f && scaled.y == 4.0f && scaled.z == 6.0f);
}

TEST(dot_and_length)
{
    const VEC3 a = { 1.0f, 2.0f, 3.0f };
    const VEC3 b = { 4.0f, 5.0f, 6.0f };
    CHECK(Vec3_Dot(a, b) == 32.0f);
    const VEC3 v = { 3.0f, 4.0f, 0.0f };
    CHECK(Vec3_Length(v) == 5.0f);
}

TEST(normalize_gives_unit_length)
{
    const VEC3 v = { 3.0f, 4.0f, 0.0f };
    const VEC3 n = Vec3_Normalize(v);
    CHECK(M_Near(n.x, 0.6f));
    CHECK(M_Near(n.y, 0.8f));
    CHECK(M_Near(Vec3_Length(n), 1.0f));
}

TEST(cross_follows_the_right_hand_rule)
{
    const VEC3 c =
        Vec3_Cross((VEC3) { 1.0f, 0.0f, 0.0f }, (VEC3) { 0.0f, 1.0f, 0.0f });
    CHECK(c.x == 0.0f && c.y == 0.0f && c.z == 1.0f);
    const VEC3 d =
        Vec3_Cross((VEC3) { 1.0f, 2.0f, 3.0f }, (VEC3) { 4.0f, 5.0f, 6.0f });
    CHECK(d.x == -3.0f && d.y == 6.0f && d.z == -3.0f);
}
