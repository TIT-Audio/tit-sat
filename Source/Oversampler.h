#pragma once
// Oversampler for the saturators: a cascade of 2x half-band FIR stages (linear phase), 2 channels.
// Same filter family as juce::dsp::Oversampling (FIR equiripple half-band, same stop-band depths), but
//  - the history lives in a double-length circular buffer, so nothing is shifted per sample,
//  - the dot products run in SSE (4 taps at once) where available,
//  - the stages above the first one only have to keep the audio band clean, so their transition bands are as wide as that allows
//    (about 4x shorter filters at 8x and 16x). Nothing is allocated after construction.
#include <juce_dsp/juce_dsp.h>
#include <vector>
#include <array>
#include <memory>
#include <cmath>
#if defined(__SSE2__) || defined(_M_X64) || (defined(_M_IX86_FP) && _M_IX86_FP >= 2)
 #include <emmintrin.h>
 #define TITSAT_OS_SSE 1
#endif

namespace titsat
{
// filter set of one 2x stage, shared by all oversamplers of the same depth
struct HalfBandDesign
{
    int Mu = 0, Md = 0;                         // centre tap index of the up / down filters (odd)
    std::vector<float> gUp, gDn;                // half of the symmetric taps (pairs j and M-j share g[j]), each repeated 4 times for the SIMD loops
    float cUp = 0.f, cDn = 0.f;                 // centre taps
    int latOrderUp = 0, latOrderDn = 0;         // filter orders (for the latency)

    static void fill (const juce::dsp::FIR::Coefficients<float>& c, int& M, std::vector<float>& g, float& centre, int& order)
    {
        const int N = (int) c.getFilterOrder() + 1; order = N - 1; M = (N - 1) / 2; jassert ((M & 1) == 1);
        const float* f = c.getRawCoefficients();
        g.assign ((size_t) (((M + 1) / 2) * 4), 0.f);
        for (int j = 0; 2 * j < M; ++j) for (int l = 0; l < 4; ++l) g[(size_t) (j * 4 + l)] = f[2 * j];
        centre = f[M];
    }
    void design (float twUp, float dbUp, float twDn, float dbDn)
    {
        using FD = juce::dsp::FilterDesign<float>;
        auto up = FD::designFIRLowpassHalfBandEquirippleMethod (twUp, dbUp); auto dn = FD::designFIRLowpassHalfBandEquirippleMethod (twDn, dbDn);
        fill (*up, Mu, gUp, cUp, latOrderUp); fill (*dn, Md, gDn, cDn, latOrderDn);
    }
};

// stage widths / depths for an oversampling of 2^n; juceWidths = exactly the values juce::dsp::Oversampling uses (for testing)
inline std::array<HalfBandDesign, 4> makeDesigns (bool juceWidths)
{
    std::array<HalfBandDesign, 4> d;
    for (int n = 0; n < 4; ++n)
    {
        float twUp = 0.10f * (n == 0 ? 0.5f : 1.f), twDn = 0.12f * (n == 0 ? 0.5f : 1.f);
        if (! juceWidths && n > 0) { twUp = twDn = 0.6f * (0.5f - 0.45f / (float) (1 << n)); }   // keep 0..0.45 fs clean, the rest may be soft
        d[(size_t) n].design (twUp, -90.f + 10.f * (float) n, twDn, -75.f + 10.f * (float) n);
    }
    return d;
}

class Oversampler
{
public:
    // stages = 1..4 (2x..16x)
    Oversampler (const std::array<HalfBandDesign, 4>& designs, int numStages, int maxBlock) : ns (numStages < 1 ? 1 : numStages > 4 ? 4 : numStages)
    {
        for (int s = 0; s < ns; ++s)
        {
            auto& st = stage[(size_t) s]; const auto& d = designs[(size_t) s]; st.d = &d;
            const int nIn = maxBlock << s;                       // samples entering an up stage / leaving a down stage
            st.Lo = (d.Md + 1) / 2; st.tmp.assign ((size_t) nIn + 8, 0.f);
            for (int c = 0; c < 2; ++c)
            {
                st.out[(size_t) c].assign ((size_t) (2 * nIn) + 8, 0.f);
                st.extUp[(size_t) c].assign ((size_t) (d.Mu + nIn) + 16, 0.f);
                st.extE[(size_t) c].assign ((size_t) (d.Md + nIn) + 16, 0.f);
                st.extO[(size_t) c].assign ((size_t) (st.Lo + nIn) + 16, 0.f);
            }
        }
        scr.assign ((size_t) maxBlock + 8, 0.f); reset();
    }

    void reset() { for (int s = 0; s < ns; ++s) for (int c = 0; c < 2; ++c) { auto& st = stage[(size_t) s]; std::fill (st.extUp[(size_t) c].begin(), st.extUp[(size_t) c].end(), 0.f); std::fill (st.extE[(size_t) c].begin(), st.extE[(size_t) c].end(), 0.f); std::fill (st.extO[(size_t) c].begin(), st.extO[(size_t) c].end(), 0.f); } }

    float getLatencyInSamples() const
    {
        float lat = 0.f; float order = 1.f;
        for (int s = 0; s < ns; ++s) { order *= 2.f; lat += 0.5f * (float) (stage[(size_t) s].d->latOrderUp + stage[(size_t) s].d->latOrderDn) / order; }
        return lat;
    }

    // returns the oversampled block (2 channels, n * 2^stages samples); it may be edited in place
    juce::dsp::AudioBlock<float> processSamplesUp (const juce::dsp::AudioBlock<const float>& in)
    {
        const int n0 = (int) in.getNumSamples(); const int nc = (int) std::min<size_t> (2, in.getNumChannels());
        const float* src[2] = { in.getChannelPointer (0), in.getChannelPointer ((size_t) (nc > 1 ? 1 : 0)) };
        int n = n0;
        for (int s = 0; s < ns; ++s)
        {
            auto& st = stage[(size_t) s];
            for (int c = 0; c < 2; ++c) { upStage (st, c, src[c], st.out[(size_t) c].data(), n); src[c] = st.out[(size_t) c].data(); }
            n *= 2;
        }
        last = { stage[(size_t) ns - 1].out[0].data(), stage[(size_t) ns - 1].out[1].data() };
        return juce::dsp::AudioBlock<float> (last.data(), (size_t) 2, (size_t) n);
    }

    void processSamplesDown (juce::dsp::AudioBlock<float>& out)
    {
        const int nOut = (int) out.getNumSamples(); const int nc = (int) out.getNumChannels();
        int n = nOut << ns;
        for (int s = ns - 1; s >= 0; --s)
        {
            auto& st = stage[(size_t) s]; n >>= 1;
            for (int c = 0; c < 2; ++c)
            {
                float* dst = s > 0 ? stage[(size_t) s - 1].out[(size_t) c].data() : (c < nc ? out.getChannelPointer ((size_t) c) : scratch (n));
                dnStage (st, c, st.out[(size_t) c].data(), dst, n);
            }
        }
    }

private:
    struct Stage
    {
        const HalfBandDesign* d = nullptr; int Lo = 0;
        std::array<std::vector<float>, 2> out, extUp, extE, extO;   // extX: [history | current block]
        std::vector<float> tmp;
    };
    std::array<Stage, 4> stage; int ns; std::array<float*, 2> last {}; std::vector<float> scr;
    float* scratch (int n) { if ((int) scr.size() < n + 8) scr.assign ((size_t) n + 8, 0.f); return scr.data(); }   // only when the host gives a mono block (never in the plugin)

    // y[i] = sum over the symmetric window x[i .. i+M]  (x = start of the window of output i), for i in [0, n)
    static void fir (const float* x, const float* g4, int M, float* y, int n)
    {
        const int pairs = (M + 1) / 2; int i = 0;
#ifdef TITSAT_OS_SSE
        for (; i + 8 <= n; i += 8)
        {
            __m128 a0 = _mm_setzero_ps (), a1 = _mm_setzero_ps ();
            for (int j = 0; j < pairs; ++j)
            {
                const __m128 g = _mm_loadu_ps (g4 + 4 * j);
                a0 = _mm_add_ps (a0, _mm_mul_ps (g, _mm_add_ps (_mm_loadu_ps (x + i + j), _mm_loadu_ps (x + i + M - j))));
                a1 = _mm_add_ps (a1, _mm_mul_ps (g, _mm_add_ps (_mm_loadu_ps (x + i + 4 + j), _mm_loadu_ps (x + i + 4 + M - j))));
            }
            _mm_storeu_ps (y + i, a0); _mm_storeu_ps (y + i + 4, a1);
        }
        for (; i + 4 <= n; i += 4)
        {
            __m128 a0 = _mm_setzero_ps ();
            for (int j = 0; j < pairs; ++j) a0 = _mm_add_ps (a0, _mm_mul_ps (_mm_loadu_ps (g4 + 4 * j), _mm_add_ps (_mm_loadu_ps (x + i + j), _mm_loadu_ps (x + i + M - j))));
            _mm_storeu_ps (y + i, a0);
        }
#endif
        for (; i < n; ++i) { float a = 0.f; for (int j = 0; j < pairs; ++j) a += g4[4 * j] * (x[i + j] + x[i + M - j]); y[i] = a; }
    }

    // 2x up: n input samples -> 2n output samples
    static void upStage (Stage& st, int c, const float* in, float* out, int n)
    {
        const auto& d = *st.d; const int M = d.Mu; float* e = st.extUp[(size_t) c].data();
        for (int i = 0; i < n; ++i) e[M + i] = 2.f * in[i];
        float* tmp = st.tmp.data(); fir (e, d.gUp.data(), M, tmp, n);              // i-th even output
        const int oi = (M + 1) / 2; const float cu = d.cUp;
        for (int i = 0; i < n; ++i) { out[2 * i] = tmp[i]; out[2 * i + 1] = cu * e[i + oi]; }
        for (int i = 0; i < M; ++i) e[i] = e[n + i];                               // keep the last M inputs as the history of the next block
    }
    // 2x down: 2n input samples -> n output samples (in != out)
    static void dnStage (Stage& st, int c, const float* in, float* out, int n)
    {
        const auto& d = *st.d; const int M = d.Md, L = st.Lo; float* e = st.extE[(size_t) c].data(); float* o = st.extO[(size_t) c].data();
        for (int i = 0; i < n; ++i) { e[M + i] = in[2 * i]; o[L + i] = in[2 * i + 1]; }
        fir (e, d.gDn.data(), M, out, n);
        const float cd = d.cDn; for (int i = 0; i < n; ++i) out[i] += cd * o[i];
        for (int i = 0; i < M; ++i) e[i] = e[n + i];
        for (int i = 0; i < L; ++i) o[i] = o[n + i];
    }
};
} // namespace titsat
