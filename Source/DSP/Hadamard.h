#pragma once

#include <JuceHeader.h>
#include <array>
#if JUCE_INTEL && JUCE_64BIT
 #include <xmmintrin.h>
#endif

namespace worship::reverbMix
{
#if JUCE_INTEL && JUCE_64BIT
// Same three butterfly stages as the scalar transform, four pairs
// at a time. Keep the order of every sum in the feedback loop.
inline void scatterEight(__m128& a, __m128& b) noexcept
{
    const auto even = _mm_shuffle_ps(a, b, _MM_SHUFFLE(2, 0, 2, 0));
    const auto odd = _mm_shuffle_ps(a, b, _MM_SHUFFLE(3, 1, 3, 1));
    const auto sum = _mm_add_ps(even, odd);
    const auto diff = _mm_sub_ps(even, odd);
    const auto first = _mm_unpacklo_ps(sum, diff);
    const auto second = _mm_unpackhi_ps(sum, diff);
    const auto lo = _mm_movelh_ps(first, second);
    const auto hi = _mm_movehl_ps(second, first);
    const auto plus = _mm_add_ps(lo, hi);
    const auto minus = _mm_sub_ps(lo, hi);
    const auto left = _mm_movelh_ps(plus, minus);
    const auto right = _mm_movehl_ps(minus, plus);
    a = _mm_add_ps(left, right);
    b = _mm_sub_ps(left, right);
}
#endif

template<size_t N>
inline void hadamard(std::array<float, N>& v) noexcept
{
    static_assert(N == 8 || N == 16);
#if JUCE_INTEL && JUCE_64BIT
    const auto scale = _mm_set1_ps(N == 8 ? 0.353553391f : 0.25f);
    auto a = _mm_loadu_ps(v.data());
    auto b = _mm_loadu_ps(v.data() + 4);
    scatterEight(a, b);
    if constexpr (N == 16)
    {
        auto c = _mm_loadu_ps(v.data() + 8);
        auto d = _mm_loadu_ps(v.data() + 12);
        scatterEight(c, d);
        _mm_storeu_ps(v.data() + 8, _mm_mul_ps(_mm_sub_ps(a, c), scale));
        _mm_storeu_ps(v.data() + 12, _mm_mul_ps(_mm_sub_ps(b, d), scale));
        a = _mm_add_ps(a, c);
        b = _mm_add_ps(b, d);
    }
    _mm_storeu_ps(v.data(), _mm_mul_ps(a, scale));
    _mm_storeu_ps(v.data() + 4, _mm_mul_ps(b, scale));
#else
    for (size_t step = 1; step < N; step *= 2)
        for (size_t i = 0; i < N; i += 2 * step)
            for (size_t j = i; j < i + step; ++j)
            {
                const float a = v[j], b = v[j + step];
                v[j] = a + b;
                v[j + step] = a - b;
            }
    for (auto& x : v)
        x *= N == 8 ? 0.353553391f : 0.25f;
#endif
}
} // namespace worship::reverbMix
