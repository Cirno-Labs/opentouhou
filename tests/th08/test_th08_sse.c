#include "tests/test.h"
#include "th08/sse.h"

#include "core/base/utils.h"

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
