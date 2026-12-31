#pragma once
// The FFT behind the Leslie's convolutions. Two real blocks x and h of N samples multiplied as polynomials give lo + z^N hi, and at
// the N roots of z^N = i that is lo + i hi: one complex FFT of N points does the work of a real one of 2N ("right-angle"
// convolution). Those roots are the FFT's own, turned: each sample is first multiplied by e^(i pi n / 2N). A block of 2N real
// samples goes in the same way, its second half as the imaginary part (what runs past the end comes back with its sign turned).
// The spectra stay in the order the FFT leaves them, so nothing is ever put back in order.

#include "../Vectors.h"
#include <cmath>
#include <vector>

namespace lowrey::leslie
{
class RightAngleFft
{
public:
    void prepare (int points)   // a power of two; allocates
    {
        constexpr double kPi = 3.14159265358979323846;
        N = points;
        for (auto* v : { &turnRe, &turnIm, &wRe, &wIm }) v->assign ((size_t) N, 0.0f);
        for (int i = 0; i < N; ++i)
        {
            turnRe[(size_t) i] = (float) std::cos (0.5 * kPi * i / N);
            turnIm[(size_t) i] = (float) std::sin (0.5 * kPi * i / N);
        }
        // e^(-i pi j / half) for each size of butterfly, one after the other: half's own begin at [half]
        for (int half = 1; half < N; half *= 2)
            for (int j = 0; j < half; ++j)
            {
                wRe[(size_t) (half + j)] = (float) std::cos (kPi * j / half);
                wIm[(size_t) (half + j)] = (float) -std::sin (kPi * j / half);
            }
    }

    // real samples ('late': the second half of a block of 2N, or nullptr) -> N real parts, then N imaginary parts
    void forward (const float* x, const float* late, float* to) const noexcept
    {
        float *re = to, *im = to + N;
        for (int i = 0; i < N; ++i)
        {
            const float c = turnRe[(size_t) i], s = turnIm[(size_t) i], l = late != nullptr ? late[i] : 0.0f;
            re[i] = x[i] * c - l * s; im[i] = x[i] * s + l * c;
        }
        for (int half = N / 2; half >= 1; half /= 2)
            for (int i = 0; i < N; i += 2 * half)
            {
                float *ra = re + i, *ia = im + i, *rb = ra + half, *ib = ia + half;
                const float *c = wRe.data() + half, *s = wIm.data() + half;
                int j = 0;
                for (; j + 4 <= half; j += 4) apart<Four> (ra + j, ia + j, rb + j, ib + j, Four::load (c + j), Four::load (s + j));
                for (; j < half; ++j)         apart<One> (ra + j, ia + j, rb + j, ib + j, One::load (c + j), One::load (s + j));
            }
    }

    // the way back, without the 1/N: the first half in x, the second in 'late'
    void inverse (float* re, float* im) const noexcept
    {
        for (int half = 1; half < N; half *= 2)
            for (int i = 0; i < N; i += 2 * half)
            {
                float *ra = re + i, *ia = im + i, *rb = ra + half, *ib = ia + half;
                const float *c = wRe.data() + half, *s = wIm.data() + half;
                int j = 0;
                for (; j + 4 <= half; j += 4) together<Four> (ra + j, ia + j, rb + j, ib + j, Four::load (c + j), Four::load (s + j));
                for (; j < half; ++j)         together<One> (ra + j, ia + j, rb + j, ib + j, One::load (c + j), One::load (s + j));
            }
        for (int i = 0; i < N; ++i)
        {
            const float c = turnRe[(size_t) i], s = turnIm[(size_t) i], r = re[i], m = im[i];
            re[i] = r * c + m * s; im[i] = m * c - r * s;
        }
    }

    // the same for four spectra at once, their numbers side by side; only the second half is made, into im
    void inverseLate (float* re, float* im) const noexcept
    {
        for (int half = 1; half < N; half *= 2)
            for (int i = 0; i < N; i += 2 * half)
                for (int j = 0; j < half; ++j)
                {
                    const int a = 4 * (i + j), b = a + 4 * half;
                    together<Four> (re + a, im + a, re + b, im + b, Four::all (wRe[(size_t) (half + j)]), Four::all (wIm[(size_t) (half + j)]));
                }
        for (int i = 0; i < N; ++i)
            (Four::load (im + 4 * i) * Four::all (turnRe[(size_t) i]) - Four::load (re + 4 * i) * Four::all (turnIm[(size_t) i])).store (im + 4 * i);
    }

private:
    struct One   // a single float, written as a Four
    {
        float v;
        static One load (const float* p) noexcept { return { *p }; }
        void store (float* p) const noexcept { *p = v; }
        friend One operator+ (One a, One b) noexcept { return { a.v + b.v }; }
        friend One operator- (One a, One b) noexcept { return { a.v - b.v }; }
        friend One operator* (One a, One b) noexcept { return { a.v * b.v }; }
    };
    // a butterfly: the sum, and the difference turned by w
    template <typename T> static void apart (float* ra, float* ia, float* rb, float* ib, T c, T s) noexcept
    {
        const T a = T::load (ra), b = T::load (ia), d = T::load (rb), e = T::load (ib), x = a - d, y = b - e;
        (a + d).store (ra); (b + e).store (ia);
        (x * c - y * s).store (rb); (x * s + y * c).store (ib);
    }
    // and undone (but for a factor of two)
    template <typename T> static void together (float* ra, float* ia, float* rb, float* ib, T c, T s) noexcept
    {
        const T a = T::load (ra), b = T::load (ia), d = T::load (rb), e = T::load (ib), x = d * c + e * s, y = e * c - d * s;
        (a + x).store (ra); (b + y).store (ia);
        (a - x).store (rb); (b - y).store (ib);
    }

    int N = 0;
    std::vector<float> turnRe, turnIm, wRe, wIm;
};
} // namespace lowrey::leslie
