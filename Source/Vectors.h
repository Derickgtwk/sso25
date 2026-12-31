#pragma once
// Four floats at a time: SSE2 (every 64-bit PC has it), NEON, or what the compiler makes of it. Like AtRest.h, a tool that the
// organ and the Leslie both use; there is no sound in it. Each operation gives the same bits as the plain one, so a row
// of filters worked out four by four sounds the same bit for bit.

#include <cmath>
#include <cstdint>
#include <cstring>

#if defined (__SSE2__) || defined (_M_X64) || (defined (_M_IX86_FP) && _M_IX86_FP >= 2)
 #include <emmintrin.h>
 #define LOWREY_SSE2 1
#elif defined (__aarch64__) || defined (_M_ARM64)
 #include <arm_neon.h>
 #define LOWREY_NEON 1
#endif

namespace lowrey
{
struct Four
{
   #if LOWREY_SSE2
    using V = __m128;
    V v;
    static Four load (const float* p) noexcept  { return { _mm_loadu_ps (p) }; }
    static Four all (float x) noexcept          { return { _mm_set1_ps (x) }; }
    void store (float* p) const noexcept        { _mm_storeu_ps (p, v); }
    friend Four operator+ (Four a, Four b) noexcept { return { _mm_add_ps (a.v, b.v) }; }
    friend Four operator- (Four a, Four b) noexcept { return { _mm_sub_ps (a.v, b.v) }; }
    friend Four operator* (Four a, Four b) noexcept { return { _mm_mul_ps (a.v, b.v) }; }
    Four magnitude() const noexcept             { return { _mm_andnot_ps (_mm_set1_ps (-0.0f), v) }; }
    // masks: every bit of a place set where it is true
    friend Four operator< (Four a, Four b) noexcept { return { _mm_cmplt_ps (a.v, b.v) }; }
    friend Four operator& (Four a, Four b) noexcept { return { _mm_and_ps (a.v, b.v) }; }
    bool everywhere() const noexcept            { return _mm_movemask_ps (v) == 15; }
    Four zeroWhere (Four mask) const noexcept   { return { _mm_andnot_ps (mask.v, v) }; }
   #elif LOWREY_NEON
    using V = float32x4_t;
    V v;
    static Four load (const float* p) noexcept  { return { vld1q_f32 (p) }; }
    static Four all (float x) noexcept          { return { vdupq_n_f32 (x) }; }
    void store (float* p) const noexcept        { vst1q_f32 (p, v); }
    friend Four operator+ (Four a, Four b) noexcept { return { vaddq_f32 (a.v, b.v) }; }
    friend Four operator- (Four a, Four b) noexcept { return { vsubq_f32 (a.v, b.v) }; }
    friend Four operator* (Four a, Four b) noexcept { return { vmulq_f32 (a.v, b.v) }; }
    Four magnitude() const noexcept             { return { vabsq_f32 (v) }; }
    friend Four operator< (Four a, Four b) noexcept { return { vreinterpretq_f32_u32 (vcltq_f32 (a.v, b.v)) }; }
    friend Four operator& (Four a, Four b) noexcept { return { vreinterpretq_f32_u32 (vandq_u32 (vreinterpretq_u32_f32 (a.v), vreinterpretq_u32_f32 (b.v))) }; }
    bool everywhere() const noexcept            { return vminvq_u32 (vreinterpretq_u32_f32 (v)) != 0; }
    Four zeroWhere (Four mask) const noexcept   { return { vreinterpretq_f32_u32 (vbicq_u32 (vreinterpretq_u32_f32 (v), vreinterpretq_u32_f32 (mask.v))) }; }
   #else
    float v[4];   // (the web build, older processors)
    static Four load (const float* p) noexcept  { return { { p[0], p[1], p[2], p[3] } }; }
    static Four all (float x) noexcept          { return { { x, x, x, x } }; }
    void store (float* p) const noexcept        { std::memcpy (p, v, sizeof (v)); }
    template <typename F> static Four each (F&& f) noexcept { return { { f (0), f (1), f (2), f (3) } }; }
    static float mask (bool on) noexcept        { const uint32_t bits = on ? 0xffffffffu : 0u; float f; std::memcpy (&f, &bits, 4); return f; }
    static bool isSet (float f) noexcept        { uint32_t bits; std::memcpy (&bits, &f, 4); return bits != 0; }
    friend Four operator+ (Four a, Four b) noexcept { return each ([&] (int i) { return a.v[i] + b.v[i]; }); }
    friend Four operator- (Four a, Four b) noexcept { return each ([&] (int i) { return a.v[i] - b.v[i]; }); }
    friend Four operator* (Four a, Four b) noexcept { return each ([&] (int i) { return a.v[i] * b.v[i]; }); }
    Four magnitude() const noexcept             { return each ([&] (int i) { return std::fabs (v[i]); }); }
    friend Four operator< (Four a, Four b) noexcept { return each ([&] (int i) { return mask (a.v[i] < b.v[i]); }); }
    friend Four operator& (Four a, Four b) noexcept { return each ([&] (int i) { return mask (isSet (a.v[i]) && isSet (b.v[i])); }); }
    bool everywhere() const noexcept            { return isSet (v[0]) && isSet (v[1]) && isSet (v[2]) && isSet (v[3]); }
    Four zeroWhere (Four m) const noexcept      { return each ([&] (int i) { return isSet (m.v[i]) ? 0.0f : v[i]; }); }
   #endif
};

// The sum of h[i] x[i]. (Compilers may not reorder a float sum by themselves: a plain loop runs one product after the other.)
inline float dot (const float* h, const float* x, int length) noexcept
{
    Four a = Four::all (0.0f), b = a;
    int i = 0;
    for (; i + 8 <= length; i += 8)
    {
        a = a + Four::load (h + i) * Four::load (x + i);
        b = b + Four::load (h + i + 4) * Four::load (x + i + 4);
    }
    float s[8];
    a.store (s); b.store (s + 4);
    for (; i < length; ++i) s[0] += h[i] * x[i];
    return (s[0] + s[1]) + (s[2] + s[3]) + (s[4] + s[5]) + (s[6] + s[7]);
}
} // namespace lowrey
