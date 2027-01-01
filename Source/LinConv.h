#pragma once
// Uniform partitioned FFT convolution (overlap-save) for the linear-phase band split.
// Constant work per block (no load spikes), stereo, fixed internal block of 256 samples (latency = 256 + the filter's own delay).
// A new kernel is cross-faded over one block. Nothing is allocated after construction.
#include <juce_dsp/juce_dsp.h>
#include <complex>
#include <array>

namespace titsat
{
class LinConv
{
public:
    static constexpr int B = 256, N = 2 * B, P = 9, L = 2049;   // block, FFT size, partitions (9 x 256 >= 2049 taps), kernel length

    LinConv() : fft (9)
    {
        for (auto& s : sets) s.assign ((size_t) P * (B + 1), {});
        for (auto& f : fdl) f.assign ((size_t) P * (B + 1), {});
        reset();
    }

    void reset()
    {
        for (auto& f : fdl) std::fill (f.begin(), f.end(), std::complex<float> {});
        for (int c = 0; c < 2; ++c) { prevIn[(size_t) c].fill (0.f); inRing[(size_t) c].fill (0.f); outRing[(size_t) c].fill (0.f); }
        pos = 0; head = 0; fading = false;
    }

    // kernel of L taps (h[0..L-1]); the first one is used at once, later ones are cross-faded
    void setKernel (const float* h)
    {
        const int other = haveKernel ? 1 - cur : cur;
        auto& S = sets[(size_t) other];
        for (int p = 0; p < P; ++p)
        {
            for (int i = 0; i < N; ++i) { const int k = p * B + i; tin[(size_t) i] = { (i < B && k < L) ? h[k] : 0.f, 0.f }; }
            fft.perform (tin.data(), tout.data(), false);
            for (int k = 0; k <= B; ++k) S[(size_t) p * (B + 1) + (size_t) k] = tout[(size_t) k];
        }
        fading = haveKernel; haveKernel = true; cur = other;
    }

    bool hasKernel() const { return haveKernel; }

    void process (float* l, float* r, int n)
    {
        float* io[2] = { l, r };
        for (int i = 0; i < n; ++i)
        {
            for (int c = 0; c < 2; ++c) { const float y = outRing[(size_t) c][(size_t) pos]; inRing[(size_t) c][(size_t) pos] = io[c][i]; io[c][i] = y; }
            if (++pos == B) { pos = 0; runBlock(); }
        }
    }

private:
    void runBlock()
    {
        head = (head + 1) % P;
        for (int c = 0; c < 2; ++c)
        {
            for (int i = 0; i < B; ++i) { tin[(size_t) i] = { prevIn[(size_t) c][(size_t) i], 0.f }; tin[(size_t) (B + i)] = { inRing[(size_t) c][(size_t) i], 0.f }; }
            prevIn[(size_t) c] = inRing[(size_t) c];
            fft.perform (tin.data(), tout.data(), false);
            auto& F = fdl[(size_t) c];
            for (int k = 0; k <= B; ++k) F[(size_t) head * (B + 1) + (size_t) k] = tout[(size_t) k];
            if (! haveKernel) { outRing[(size_t) c].fill (0.f); continue; }
            convolve (c, cur, yA);
            if (fading) { convolve (c, 1 - cur, yB); for (int i = 0; i < B; ++i) { const float w = (float) (i + 1) / (float) B; outRing[(size_t) c][(size_t) i] = yB[(size_t) i] + w * (yA[(size_t) i] - yB[(size_t) i]); } }
            else outRing[(size_t) c] = yA;
        }
        fading = false;
    }

    void convolve (int c, int set, std::array<float, B>& y)
    {
        const auto& F = fdl[(size_t) c]; const auto& H = sets[(size_t) set];
        for (int k = 0; k <= B; ++k)
        {
            std::complex<float> a {};
            for (int p = 0; p < P; ++p) a += F[(size_t) ((head - p + P) % P) * (B + 1) + (size_t) k] * H[(size_t) p * (B + 1) + (size_t) k];
            tin[(size_t) k] = a;
            if (k > 0 && k < B) tin[(size_t) (N - k)] = std::conj (a);
        }
        tin[(size_t) B] = { tin[(size_t) B].real(), 0.f }; tin[0] = { tin[0].real(), 0.f };
        fft.perform (tin.data(), tout.data(), true);
        for (int i = 0; i < B; ++i) y[(size_t) i] = tout[(size_t) (B + i)].real() * kInvScale;
    }

    juce::dsp::FFT fft;
    std::array<std::complex<float>, N> tin {}, tout {};
    std::array<std::vector<std::complex<float>>, 2> sets, fdl;
    std::array<std::array<float, B>, 2> prevIn {}, inRing {}, outRing {};
    std::array<float, B> yA {}, yB {};
    int pos = 0, head = 0, cur = 0; bool haveKernel = false, fading = false;
public:
    float kInvScale = 1.f;   // set by the self-test in the processor (the FFT's inverse scaling)
};
} // namespace titsat
