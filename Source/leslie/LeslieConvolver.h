#pragma once
// Zero-latency convolution of one impulse response, sample by sample, for the Leslie speakers
// (2026-12-12: the owner's Jensen ideal IR). The first kBlock taps are convolved directly; the
// rest in uniform partitions of kBlock taps by overlap-save FFTs of 2 kBlock points, computed
// once per kBlock input samples, so nothing is delayed. Everything is allocated in prepare();
// process() and reset() allocate nothing.

#include "../AtRest.h"
#include <cmath>
#include <complex>
#include <vector>
#include <algorithm>

namespace lowrey::leslie
{
class Convolver
{
public:
    static constexpr int kBlock = 128;
    static constexpr int kFft = 2 * kBlock;

    // ir at irRate, resampled to sr (windowed sinc, low-passed below the lower Nyquist, gain kept)
    void prepare (const float* ir, int irLen, double irRate, double sr)
    {
        std::vector<float> h;
        if (std::abs (sr - irRate) < 1.0e-6)
            h.assign (ir, ir + irLen);
        else
        {
            const double ratio = irRate / sr;                       // input samples per output sample
            const double cut = std::min (1.0, sr / irRate);         // of the input Nyquist
            const int half = 32;
            const int outLen = (int) std::ceil (irLen / ratio);
            h.assign ((size_t) outLen, 0.0f);
            for (int n = 0; n < outLen; ++n)
            {
                const double t = n * ratio;
                const int c = (int) std::floor (t);
                double acc = 0.0;
                for (int k = c - half + 1; k <= c + half; ++k)
                {
                    if (k < 0 || k >= irLen) continue;
                    const double d = t - k;
                    const double x = 3.14159265358979 * d * cut;
                    const double sinc = std::abs (x) < 1.0e-9 ? 1.0 : std::sin (x) / x;
                    const double w = 0.5 + 0.5 * std::cos (3.14159265358979 * d / (half + 1));   // Hann
                    acc += ir[k] * cut * sinc * w;
                }
                h[(size_t) n] = (float) (acc * ratio);
            }
        }
        length = (int) h.size();
        head.assign ((size_t) kBlock, 0.0f);
        for (int i = 0; i < std::min (kBlock, length); ++i) head[(size_t) (kBlock - 1 - i)] = h[(size_t) i];   // reversed
        parts = std::max (0, (length - kBlock + kBlock - 1) / kBlock);
        makeTables();
        H.assign ((size_t) (parts * kFft), {});
        std::vector<std::complex<float>> buf ((size_t) kFft);
        for (int p = 0; p < parts; ++p)
        {
            std::fill (buf.begin(), buf.end(), std::complex<float> {});
            for (int j = 0; j < kBlock; ++j)
            {
                const int t = (p + 1) * kBlock + j;
                if (t < length) buf[(size_t) j] = h[(size_t) t];
            }
            fft (buf.data(), false);
            std::copy (buf.begin(), buf.end(), H.begin() + (ptrdiff_t) (p * kFft));
        }
        fdl.assign ((size_t) (std::max (1, parts) * kFft), {});
        hist.assign ((size_t) (2 * kBlock), 0.0f);
        seg.assign ((size_t) kFft, 0.0f);
        tail.assign ((size_t) kBlock, 0.0f);
        work.assign ((size_t) kFft, {});
        acc.assign ((size_t) kFft, {});
        reset();
    }

    void reset() noexcept
    {
        std::fill (fdl.begin(), fdl.end(), std::complex<float> {});
        std::fill (hist.begin(), hist.end(), 0.0f);
        std::fill (seg.begin(), seg.end(), 0.0f);
        std::fill (tail.begin(), tail.end(), 0.0f);
        pos = 0; hpos = 0; newest = 0;
    }

    int irLength() const noexcept { return length; }

    inline float process (float x) noexcept
    {
        x = atRest (x);
        // the direct head: the last kBlock inputs, newest last
        hist[(size_t) hpos] = x; hist[(size_t) (hpos + kBlock)] = x;
        const float* b = hist.data() + hpos + 1;   // oldest .. newest (x)
        float y = 0.0f;
        for (int k = 0; k < kBlock; ++k) y += head[(size_t) k] * b[k];
        if (++hpos == kBlock) hpos = 0;

        y += tail[(size_t) pos];
        seg[(size_t) (kBlock + pos)] = x;
        if (++pos == kBlock) { pos = 0; block(); }
        return y;
    }

private:
    // a block of input is complete: its spectrum (with the block before it) goes into the delay
    // line, and the partitions give the tail for the next block
    void block() noexcept
    {
        if (parts == 0) return;
        for (int i = 0; i < kFft; ++i) work[(size_t) i] = seg[(size_t) i];
        std::copy (seg.begin() + kBlock, seg.end(), seg.begin());   // this block becomes "the block before"
        fft (work.data(), false);
        newest = (newest + parts - 1) % parts;
        std::copy (work.begin(), work.end(), fdl.begin() + (ptrdiff_t) (newest * kFft));
        std::fill (acc.begin(), acc.end(), std::complex<float> {});
        for (int p = 0; p < parts; ++p)
        {
            const std::complex<float>* X = fdl.data() + ((newest + p) % parts) * kFft;
            const std::complex<float>* Hp = H.data() + p * kFft;
            for (int i = 0; i < kFft; ++i)   // plain multiply (std::complex's checks NaN, slowly)
                acc[(size_t) i] += std::complex<float> (X[i].real() * Hp[i].real() - X[i].imag() * Hp[i].imag(),
                                                        X[i].real() * Hp[i].imag() + X[i].imag() * Hp[i].real());
        }
        fft (acc.data(), true);
        const float scale = 1.0f / (float) kFft;
        for (int i = 0; i < kBlock; ++i) tail[(size_t) i] = atRest (acc[(size_t) (kBlock + i)].real() * scale);
    }

    void makeTables()
    {
        tw.resize ((size_t) (kFft / 2));
        for (int i = 0; i < kFft / 2; ++i)
            tw[(size_t) i] = std::polar (1.0f, (float) (-2.0 * 3.14159265358979 * i / kFft));
        rev.resize ((size_t) kFft);
        int bits = 0; while ((1 << bits) < kFft) ++bits;
        for (int i = 0; i < kFft; ++i)
        {
            int r = 0; for (int b = 0; b < bits; ++b) if (i & (1 << b)) r |= 1 << (bits - 1 - b);
            rev[(size_t) i] = r;
        }
    }

    // in place radix-2; inverse without the 1/N
    void fft (std::complex<float>* a, bool inverse) const noexcept
    {
        for (int i = 0; i < kFft; ++i) if (i < rev[(size_t) i]) std::swap (a[i], a[rev[(size_t) i]]);
        for (int len = 2; len <= kFft; len <<= 1)
        {
            const int step = kFft / len;
            for (int i = 0; i < kFft; i += len)
                for (int j = 0; j < len / 2; ++j)
                {
                    std::complex<float> w = tw[(size_t) (j * step)];
                    if (inverse) w = std::conj (w);
                    const std::complex<float> u = a[i + j], z = a[i + j + len / 2];
                    const std::complex<float> v (z.real() * w.real() - z.imag() * w.imag(), z.real() * w.imag() + z.imag() * w.real());
                    a[i + j] = u + v; a[i + j + len / 2] = u - v;
                }
        }
    }

    std::vector<float> head, hist, seg, tail;
    std::vector<std::complex<float>> H, fdl, work, acc, tw;
    std::vector<int> rev;
    int length = 0, parts = 0, pos = 0, hpos = 0, newest = 0;
};
} // namespace lowrey::leslie
