#include "tests/test.h"

#include "core/base/utils.h"
#include "stg/sse.h"

#include <stdint.h>
#include <string.h>

#if defined(__SSE__) && (defined(__GNUC__) || defined(__clang__))
    #define M_HAS_SSE 1
    #include <cpuid.h>
    #include <xmmintrin.h>
#else
    #define M_HAS_SSE 0
#endif

static uint32_t M_Bits(const float x)
{
    uint32_t bits = 0;
    memcpy(&bits, &x, sizeof(bits));
    return bits;
}

static float M_Float(const uint32_t bits)
{
    float x = 0.0f;
    memcpy(&x, &bits, sizeof(x));
    return x;
}

static uint32_t M_RsqrtBits(const uint32_t bits)
{
    return M_Bits(Sse_Rsqrt(M_Float(bits)));
}

#if M_HAS_SSE
// The low mantissa bits that the comparison with rsqrtss tries below each
// prefix, which the table ignores.
static const uint32_t m_Lows[] = { 0x0000, 0x1555, 0x1fff };

// Returns whether the CPU is Intel's: other vendors round rsqrtss
// differently.
static bool M_IsIntel(void)
{
    unsigned int eax = 0;
    unsigned int ebx = 0;
    unsigned int ecx = 0;
    unsigned int edx = 0;
    if (__get_cpuid(0, &eax, &ebx, &ecx, &edx) == 0) {
        return false;
    }
    // "GenuineIntel", split across ebx, edx and ecx.
    return ebx == 0x756e6547 && edx == 0x49656e69 && ecx == 0x6c65746e;
}

static uint32_t M_RealRsqrtBits(const uint32_t bits)
{
    return M_Bits(_mm_cvtss_f32(_mm_rsqrt_ss(_mm_set_ss(M_Float(bits)))));
}
#endif

// Skips the case unless rcpss is Intel's, whose bits the expected values
// below come from.
static void M_NeedIntelRcp(void)
{
#if M_HAS_SSE
    if (!M_IsIntel()) {
        TEST_SKIP("needs an Intel CPU");
    }
#else
    TEST_SKIP("needs SSE");
#endif
}

static MAT4 M_Translation(const float x, const float y, const float z)
{
    MAT4 m = {};
    m.m[0][0] = 1.0f;
    m.m[1][1] = 1.0f;
    m.m[2][2] = 1.0f;
    m.m[3][0] = x;
    m.m[3][1] = y;
    m.m[3][2] = z;
    m.m[3][3] = 1.0f;
    return m;
}

TEST(rsqrt_scales_the_table_by_half_the_exponent)
{
    CHECK_EQ_INT(M_RsqrtBits(M_Bits(1.0f)), 0x3f7ff000);
    CHECK_EQ_INT(M_RsqrtBits(M_Bits(0.5f)), 0x3fb4f800);
    CHECK_EQ_INT(M_RsqrtBits(M_Bits(4.0f)), 0x3efff000);
    CHECK_EQ_INT(M_RsqrtBits(0x7f000000), 0x1fb4f800);
    CHECK_EQ_INT(M_RsqrtBits(0x00800000), 0x5efff000);
}

TEST(rsqrt_handles_zero_infinity_and_nan)
{
    CHECK_EQ_INT(M_RsqrtBits(0x00000000), 0x7f800000);
    CHECK_EQ_INT(M_RsqrtBits(0x80000000), 0xff800000);
    CHECK_EQ_INT(M_RsqrtBits(0x00000001), 0x7f800000);
    CHECK_EQ_INT(M_RsqrtBits(0x7f800000), 0x00000000);
    CHECK_EQ_INT(M_RsqrtBits(0x7fc00001), 0x7fc00001);
    CHECK_EQ_INT(M_RsqrtBits(0x7f800001), 0x7fc00001);
    CHECK_EQ_INT(M_RsqrtBits(0xbf800000), 0xffc00000);
}

// Checks each entry against 1 / sqrt(x) at the midpoint x of its range, in
// integers: v / 4096 rounds the root to 12 bits below its leading one.
TEST(rsqrt_table_rounds_the_root_of_each_midpoint)
{
    int64_t mismatches = 0;
    for (uint32_t i = 0; i < 2048; i++) {
        const uint32_t odd = i >> 10;
        const uint32_t prefix = i & 0x3ff;
        const uint32_t bits = ((126 + odd) << 23) | (prefix << 13);
        const int64_t v = (M_RsqrtBits(bits) >> 11) & 0xfff;
        // x = (2049 + 2 * prefix) / denominator, and the root is
        // (4096 + v) / (4096 << odd).
        const int64_t numerator = 2049 + 2 * (int64_t)prefix;
        const int64_t denominator = 4096 >> odd;
        const int64_t scale = 8192 << odd;
        const int64_t low = 8192 + 2 * v - 1;
        const int64_t high = 8192 + 2 * v + 1;
        const int64_t one = scale * scale * denominator;
        if (!(low * low * numerator < one && one < high * high * numerator)) {
            mismatches++;
        }
    }
    CHECK_EQ_INT(mismatches, 0);
}

TEST(rsqrt_matches_intel_rsqrtss)
{
#if M_HAS_SSE
    if (!M_IsIntel()) {
        TEST_SKIP("needs an Intel CPU");
    }
    int64_t mismatches = 0;
    // Every sign, exponent and top 10 bits of the mantissa.
    for (uint32_t high = 0; high < 0x80000; high++) {
        for (size_t j = 0; j < ARRAY_SIZE(m_Lows); j++) {
            const uint32_t bits = (high << 13) | m_Lows[j];
            if (M_RsqrtBits(bits) != M_RealRsqrtBits(bits)) {
                mismatches++;
            }
        }
    }
    CHECK_EQ_INT(mismatches, 0);
#else
    TEST_SKIP("needs SSE");
#endif
}

TEST(normalize_refines_the_rsqrt_once)
{
    const VEC3 x = Sse_Vec3Normalize((VEC3) { 1.0f, 0.0f, 0.0f });
    CHECK_EQ_INT(M_Bits(x.x), 0x3f7fffff);
    CHECK_EQ_INT(M_Bits(x.y), 0);
    CHECK_EQ_INT(M_Bits(x.z), 0);
    const VEC3 v = Sse_Vec3Normalize((VEC3) { 3.0f, 4.0f, 0.0f });
    CHECK_EQ_INT(M_Bits(v.x), 0x3f19999a);
    CHECK_EQ_INT(M_Bits(v.y), 0x3f4ccccd);
    const VEC3 z = Sse_Vec3Normalize((VEC3) { 0.0f, 0.0f, -2.0f });
    CHECK_EQ_INT(M_Bits(z.z), 0xbf7fffff);
}

TEST(normalize_returns_zero_below_the_minimum_length)
{
    const VEC3 zero = Sse_Vec3Normalize((VEC3) {});
    CHECK_EQ_INT(M_Bits(zero.x) | M_Bits(zero.y) | M_Bits(zero.z), 0);
    const VEC3 tiny = Sse_Vec3Normalize((VEC3) { 0x1p-24f, 0.0f, 0.0f });
    CHECK_EQ_INT(M_Bits(tiny.x), 0);
    const VEC3 least = Sse_Vec3Normalize((VEC3) { 0x1p-23f, 0.0f, 0.0f });
    CHECK(least.x > 0.99f);
}

TEST(rcp_matches_intel_rcpss)
{
    M_NeedIntelRcp();
    CHECK_EQ_INT(M_Bits(Sse_Rcp(1.0f)), 0x3f7ff000);
    CHECK_EQ_INT(M_Bits(Sse_Rcp(2.0f)), 0x3efff000);
}

TEST(sin_cos_runs_the_sse2_polynomials)
{
    // The angle, sine and cosine as bits, as the original computes them.
    // At pi/4, -2.5 and 10 one of them is an ulp off the rounded value.
    static const uint32_t cases[][3] = {
        { 0xbf490fdbu, 0xbf3504f3u, 0x3f3504f2u },
        { 0x3f490fdbu, 0x3f3504f3u, 0x3f3504f2u },
        { 0x3fc90fdbu, 0x3f800000u, 0xb33bbd2eu },
        { 0x3f800000u, 0x3f576aa4u, 0x3f0a5140u },
        { 0xc0200000u, 0xbf193579u, 0xbf4d17bfu },
        { 0x40490fdbu, 0xb3bbbd2eu, 0xbf800000u },
        { 0x3dcccccdu, 0x3dcc7577u, 0x3f7eb898u },
        { 0x41200000u, 0xbf0b44f7u, 0xbf56cd64u },
        { 0xc0c90fdbu, 0xb43bbd2eu, 0x3f800000u },
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        float sine = 0.0f;
        float cosine = 0.0f;
        Sse_SinCos(M_Float(cases[i][0]), &sine, &cosine);
        CHECK_EQ_INT(M_Bits(sine), cases[i][1]);
        CHECK_EQ_INT(M_Bits(cosine), cases[i][2]);
    }
}

TEST(matrix_multiply_starts_each_sum_at_the_first_product)
{
    MAT4 a = {};
    MAT4 b = {};
    for (int32_t i = 0; i < 4; i++) {
        a.m[0][i] = 1.0f;
        b.m[i][0] = -0.0f;
    }
    b.m[0][1] = 1.0f;
    b.m[1][1] = 0x3p-24f;
    b.m[2][1] = 0x3p-24f;
    const MAT4 m = Sse_MatrixMultiply(&a, &b);
    CHECK_EQ_INT(M_Bits(m.m[0][0]), 0x80000000);
    // 1 + 1.5 ulp rounds to 1 + 2 ulp, and 1.5 ulp more to 1 + 4 ulp.
    CHECK_EQ_INT(M_Bits(m.m[0][1]), 0x3f800004);
}

// x sums (1 + 0) + (1.5 ulp + 1.5 ulp) exactly to 1 + 3 ulp, where adding
// the terms in turn would round twice to 1 + 4 ulp; the Newton step on
// rcpss(1) then scales by 1 - 2^-24.
TEST(transform_coord_adds_the_sums_in_pairs)
{
    M_NeedIntelRcp();
    MAT4 m = {};
    m.m[0][0] = 1.0f;
    m.m[2][0] = 0x3p-24f;
    m.m[3][0] = 0x3p-24f;
    m.m[1][1] = 2.0f;
    m.m[3][3] = 1.0f;
    const VEC3 v = Sse_Vec3TransformCoord((VEC3) { 1.0f, 1.0f, 1.0f }, &m);
    CHECK_EQ_INT(M_Bits(v.x), 0x3f800002);
    CHECK_EQ_INT(M_Bits(v.y), 0x3fffffff);
    CHECK_EQ_INT(M_Bits(v.z), 0);
}

TEST(project_maps_the_refined_point_onto_the_viewport)
{
    M_NeedIntelRcp();
    const VIEWPORT viewport = { 32.0f, 16.0f, 384.0f, 448.0f, 0.0f, 1.0f };
    const MAT4 identity = M_Translation(0.0f, 0.0f, 0.0f);
    const MAT4 world = M_Translation(0.25f, -0.5f, 0.5f);
    const VEC3 p =
        Sse_Vec3Project((VEC3) {}, &viewport, &identity, &identity, &world);
    CHECK_EQ_INT(M_Bits(p.x), M_Bits(272.0f));
    CHECK_EQ_INT(M_Bits(p.y), M_Bits(352.0f));
    CHECK_EQ_INT(M_Bits(p.z), 0x3effffff);
}
