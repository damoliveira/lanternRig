// The A2 implementation is private to this translation unit in NAM v0.6.2.
// Keep the upstream parser, weights, history, prewarm, output head and Lite
// model. Only the full-width layer gets a dedicated Windows x64 kernel.
#include "NAM/wavenet/a2_fast.cpp"

#if defined(_M_X64) && defined(__AVX2__) && defined(EIGEN_VECTORIZE_FMA) && NAM_A2_RING_MODE == 1
#include <immintrin.h>

namespace nam::wavenet::a2_fast
{
namespace
{
// Match Eigen 3.4's 8-row GEMM: separate even/odd sums for groups of four
// frames, one accumulator for leftover frames. The inputs and weights are
// already column-major, so no packing or workspace is needed.
#pragma float_control(precise, on, push)
inline void addProduct8(float* dst, const float* weights, const float* src, int frames) noexcept
{
    int f = 0;
    for (; f + 4 <= frames; f += 4, src += 32, dst += 32)
    {
        __m256 e0 = _mm256_setzero_ps(), e1 = e0, e2 = e0, e3 = e0;
        __m256 o0 = e0, o1 = e0, o2 = e0, o3 = e0;
        for (int c = 0; c < 8; c += 2)
        {
            const auto e = _mm256_loadu_ps(weights + c * 8);
            const auto o = _mm256_loadu_ps(weights + c * 8 + 8);
            e0 = _mm256_fmadd_ps(e, _mm256_broadcast_ss(src + c), e0);
            o0 = _mm256_fmadd_ps(o, _mm256_broadcast_ss(src + c + 1), o0);
            e1 = _mm256_fmadd_ps(e, _mm256_broadcast_ss(src + c + 8), e1);
            o1 = _mm256_fmadd_ps(o, _mm256_broadcast_ss(src + c + 9), o1);
            e2 = _mm256_fmadd_ps(e, _mm256_broadcast_ss(src + c + 16), e2);
            o2 = _mm256_fmadd_ps(o, _mm256_broadcast_ss(src + c + 17), o2);
            e3 = _mm256_fmadd_ps(e, _mm256_broadcast_ss(src + c + 24), e3);
            o3 = _mm256_fmadd_ps(o, _mm256_broadcast_ss(src + c + 25), o3);
        }
        _mm256_storeu_ps(dst, _mm256_add_ps(_mm256_loadu_ps(dst), _mm256_add_ps(e0, o0)));
        _mm256_storeu_ps(dst + 8, _mm256_add_ps(_mm256_loadu_ps(dst + 8), _mm256_add_ps(e1, o1)));
        _mm256_storeu_ps(dst + 16, _mm256_add_ps(_mm256_loadu_ps(dst + 16), _mm256_add_ps(e2, o2)));
        _mm256_storeu_ps(dst + 24, _mm256_add_ps(_mm256_loadu_ps(dst + 24), _mm256_add_ps(e3, o3)));
    }
    for (; f < frames; ++f, src += 8, dst += 8)
    {
        auto sum = _mm256_setzero_ps();
        for (int c = 0; c < 8; ++c)
            sum = _mm256_fmadd_ps(_mm256_loadu_ps(weights + c * 8), _mm256_broadcast_ss(src + c), sum);
        _mm256_storeu_ps(dst, _mm256_add_ps(_mm256_loadu_ps(dst), sum));
    }
}
#pragma float_control(pop)

template <>
void A2FastModel<8>::_layer_forward(int index, const float* cond, int frames)
{
    auto& layer = _layers[index];
    _ring_write(layer, frames);
    // Eigen switches to a coefficient-wise reduction for tiny products.
    if (frames < 4)
    {
        if (layer.kernel_size == 6) _layer_forward_k<6>(layer, cond, frames);
        else _layer_forward_k<15>(layer, cond, frames);
        return;
    }

    auto* z = _z.data();
    std::fill_n(z, 8 * frames, 0.0f);
    for (int k = 0; k < layer.kernel_size; ++k)
    {
        const int back = (layer.kernel_size - 1 - k) * layer.dilation;
        const int pos = (layer.write_pos - frames - back) & layer.pow2_mask;
        addProduct8(z, layer.conv_w.data() + k * 64, layer.history.data() + pos * 8, frames);
    }

    const auto bias = _mm256_loadu_ps(layer.conv_b.data());
    const auto mix = _mm256_loadu_ps(layer.mixin_w.data());
    const auto slope = _mm256_set1_ps(kLeakySlope);
    for (int i = 0; i < frames; ++i)
    {
        const auto x = _mm256_add_ps(_mm256_loadu_ps(z + 8 * i), bias);
        const auto y = _mm256_fmadd_ps(mix, _mm256_broadcast_ss(cond + i), x);
        const auto negative = _mm256_cmp_ps(y, _mm256_setzero_ps(), _CMP_LT_OQ);
        const auto activated = _mm256_blendv_ps(y, _mm256_mul_ps(y, slope), negative);
        _mm256_storeu_ps(z + 8 * i, activated);
        auto* head = _head_sum.data() + 8 * i;
        _mm256_storeu_ps(head, _mm256_add_ps(_mm256_loadu_ps(head), activated));
    }
    addProduct8(_layer_in.data(), layer.l1x1_w.data(), z, frames);
    const auto residual = _mm256_loadu_ps(layer.l1x1_b.data());
    for (int i = 0; i < frames; ++i)
    {
        auto* input = _layer_in.data() + 8 * i;
        _mm256_storeu_ps(input, _mm256_add_ps(_mm256_loadu_ps(input), residual));
    }
}
} // namespace
} // namespace nam::wavenet::a2_fast
#endif
