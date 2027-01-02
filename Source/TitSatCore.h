#pragma once
// TIT EXCITER: multiband saturation engine (up to 6 bands, crossover slopes 6/12/24/48 dB/oct,
// per-band style / drive / feedback / dynamics / tone / level / mix). Header-only, no JUCE dependency,
// so it can be tested offline. The shapers are a first version: every style is a parametric model that
// will be fitted against measurements.
#include <cmath>
#include <vector>
#include <array>
#include <algorithm>
#if defined(__SSE2__) || defined(_M_X64) || (defined(_M_IX86_FP) && _M_IX86_FP >= 2)
 #include <emmintrin.h>
 #define TITSAT_SSE 1
#endif

namespace titsat
{
constexpr int kMaxBands = 6;
constexpr int kNumStyles = 23;
constexpr float kPi = 3.14159265358979f;

// ---------------------------------------------------------------- filters
struct Biq
{
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    inline float run (float x) { const float y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; }
    void reset() { z1 = z2 = 0; }
    void setLP1 (float fc, float fs) { const float k = std::tan (kPi * fc / fs), n = 1.f / (1.f + k); b0 = b1 = k * n; b2 = 0; a1 = (k - 1.f) * n; a2 = 0; }
    void setHP1 (float fc, float fs) { const float k = std::tan (kPi * fc / fs), n = 1.f / (1.f + k); b0 = n; b1 = -n; b2 = 0; a1 = (k - 1.f) * n; a2 = 0; }
    void setLP2 (float fc, float fs, float q) { const float w = 2.f * kPi * fc / fs, c = std::cos (w), al = std::sin (w) / (2.f * q), n = 1.f / (1.f + al); b0 = b2 = (1.f - c) * 0.5f * n; b1 = (1.f - c) * n; a1 = -2.f * c * n; a2 = (1.f - al) * n; }
    void setHP2 (float fc, float fs, float q) { const float w = 2.f * kPi * fc / fs, c = std::cos (w), al = std::sin (w) / (2.f * q), n = 1.f / (1.f + al); b0 = b2 = (1.f + c) * 0.5f * n; b1 = -(1.f + c) * n; a1 = -2.f * c * n; a2 = (1.f - al) * n; }
    void setPeak (float fc, float fs, float q, float db) { const float A = std::pow (10.f, db / 40.f), w = 2.f * kPi * fc / fs, c = std::cos (w), al = std::sin (w) / (2.f * q), n = 1.f / (1.f + al / A); b0 = (1.f + al * A) * n; b1 = -2.f * c * n; b2 = (1.f - al * A) * n; a1 = b1; a2 = (1.f - al / A) * n; }
    void setLowShelf (float fc, float fs, float db, float q = 0.70710678f) { const float A = std::pow (10.f, db / 40.f), w = 2.f * kPi * fc / fs, c = std::cos (w), s = std::sin (w), al = s / (2.f * q), sq = 2.f * std::sqrt (A) * al, n = 1.f / ((A + 1.f) + (A - 1.f) * c + sq);
        b0 = A * ((A + 1.f) - (A - 1.f) * c + sq) * n; b1 = 2.f * A * ((A - 1.f) - (A + 1.f) * c) * n; b2 = A * ((A + 1.f) - (A - 1.f) * c - sq) * n; a1 = -2.f * ((A - 1.f) + (A + 1.f) * c) * n; a2 = ((A + 1.f) + (A - 1.f) * c - sq) * n; }
    void setHighShelf (float fc, float fs, float db, float q = 0.70710678f) { const float A = std::pow (10.f, db / 40.f), w = 2.f * kPi * fc / fs, c = std::cos (w), s = std::sin (w), al = s / (2.f * q), sq = 2.f * std::sqrt (A) * al, n = 1.f / ((A + 1.f) - (A - 1.f) * c + sq);
        b0 = A * ((A + 1.f) + (A - 1.f) * c + sq) * n; b1 = -2.f * A * ((A - 1.f) + (A + 1.f) * c) * n; b2 = A * ((A + 1.f) + (A - 1.f) * c - sq) * n; a1 = 2.f * ((A - 1.f) - (A + 1.f) * c) * n; a2 = ((A + 1.f) - (A - 1.f) * c - sq) * n; }
};

// slope index: 0 = 6, 1 = 12, 2 = 24, 3 = 36, 4 = 48 dB/oct
struct Split
{
    std::array<Biq, 4> lp, hp; int slope = 2, n = 2; float sign = 1.f; bool first = false;
    void setup (float fc, float fs, int sl)
    {
        slope = sl; first = (sl == 0); sign = (sl == 1 || sl == 3) ? -1.f : 1.f;   // orders 2 and 6 need the high band inverted to sum flat
        fc = std::min (fc, fs * 0.45f);
        if (sl == 0) { lp[0].setLP1 (fc, fs); n = 1; return; }
        if (sl == 1) { for (int i = 0; i < 2; ++i) { lp[i].setLP1 (fc, fs); hp[i].setHP1 (fc, fs); } n = 2; return; }
        if (sl == 2) { for (int i = 0; i < 2; ++i) { lp[i].setLP2 (fc, fs, 0.70710678f); hp[i].setHP2 (fc, fs, 0.70710678f); } n = 2; return; }
        if (sl == 3) { for (int i = 0; i < 4; i += 2) { lp[i].setLP1 (fc, fs); hp[i].setHP1 (fc, fs); lp[i + 1].setLP2 (fc, fs, 1.f); hp[i + 1].setHP2 (fc, fs, 1.f); } n = 4; return; }
        const float q[2] = { 0.54119610f, 1.30656296f };
        for (int i = 0; i < 4; ++i) { lp[i].setLP2 (fc, fs, q[i & 1]); hp[i].setHP2 (fc, fs, q[i & 1]); } n = 4;
    }
    void reset() { for (auto& f : lp) f.reset(); for (auto& f : hp) f.reset(); }
    inline void run (float x, float& lo, float& hi)
    {
        if (first) { lo = lp[0].run (x); hi = x - lo; return; }
        float a = x, b = x; for (int i = 0; i < n; ++i) { a = lp[i].run (a); b = hp[i].run (b); }
        lo = a; hi = b * sign;
    }
};

// Crossover splitter for both channels at once (lane 0 = first channel, lane 1 = second), same filters as Split
#ifdef TITSAT_SSE
using V4 = __m128;
inline V4 vld (const float* p) { return _mm_load_ps (p); }
inline void vst (float* p, V4 v) { _mm_store_ps (p, v); }
inline V4 vadd (V4 a, V4 b) { return _mm_add_ps (a, b); }
inline V4 vsub (V4 a, V4 b) { return _mm_sub_ps (a, b); }
inline V4 vmul (V4 a, V4 b) { return _mm_mul_ps (a, b); }
inline V4 vpack (float a, float b) { return _mm_set_ps (0.f, 0.f, b, a); }
inline float vlane0 (V4 v) { return _mm_cvtss_f32 (v); }
inline float vlane1 (V4 v) { return _mm_cvtss_f32 (_mm_shuffle_ps (v, v, 1)); }
#else
struct V4 { float v[4]; };
inline V4 vld (const float* p) { return { { p[0], p[1], p[2], p[3] } }; }
inline void vst (float* p, V4 a) { for (int i = 0; i < 4; ++i) p[i] = a.v[i]; }
inline V4 vadd (V4 a, V4 b) { return { { a.v[0] + b.v[0], a.v[1] + b.v[1], a.v[2] + b.v[2], a.v[3] + b.v[3] } }; }
inline V4 vsub (V4 a, V4 b) { return { { a.v[0] - b.v[0], a.v[1] - b.v[1], a.v[2] - b.v[2], a.v[3] - b.v[3] } }; }
inline V4 vmul (V4 a, V4 b) { return { { a.v[0] * b.v[0], a.v[1] * b.v[1], a.v[2] * b.v[2], a.v[3] * b.v[3] } }; }
inline V4 vpack (float a, float b) { return { { a, b, 0.f, 0.f } }; }
inline float vlane0 (V4 v) { return v.v[0]; }
inline float vlane1 (V4 v) { return v.v[1]; }
#endif
struct BiqP
{
    alignas(16) float b0[4] = { 1, 1, 1, 1 }, b1[4] = {}, b2[4] = {}, a1[4] = {}, a2[4] = {}, z1[4] = {}, z2[4] = {};
    void setAll (const Biq& q) { for (int l = 0; l < 4; ++l) { b0[l] = q.b0; b1[l] = q.b1; b2[l] = q.b2; a1[l] = q.a1; a2[l] = q.a2; } }
    void reset() { for (int l = 0; l < 4; ++l) z1[l] = z2[l] = 0.f; }
    inline V4 run (V4 x)
    {
        const V4 y = vadd (vmul (vld (b0), x), vld (z1));
        vst (z1, vadd (vsub (vmul (vld (b1), x), vmul (vld (a1), y)), vld (z2)));
        vst (z2, vsub (vmul (vld (b2), x), vmul (vld (a2), y)));
        return y;
    }
};
struct SplitP
{
    std::array<BiqP, 4> lp, hp; int n = 2; float sign = 1.f; bool first = false;
    void setup (float fc, float fs, int sl)
    {
        Split t; t.setup (fc, fs, sl); n = t.n; sign = t.sign; first = t.first;
        for (int i = 0; i < 4; ++i) { lp[(size_t) i].setAll (t.lp[(size_t) i]); hp[(size_t) i].setAll (t.hp[(size_t) i]); }
    }
    void reset() { for (auto& f : lp) f.reset(); for (auto& f : hp) f.reset(); }
    inline void run (V4 x, V4& lo, V4& hi)
    {
        if (first) { lo = lp[0].run (x); hi = vsub (x, lo); return; }
        V4 a = x, b = x; for (int i = 0; i < n; ++i) { a = lp[(size_t) i].run (a); b = hp[(size_t) i].run (b); }
        lo = a; hi = sign < 0.f ? vsub (vpack (0.f, 0.f), b) : b;
    }
};

// ---------------------------------------------------------------- styles
enum Family { Std, FxBlur, FxCrumble, FxWavefold, FxFlip, FxWreck };
// Each style: drive-100 % input gain (dB), waveshaper hardness p and bias b (v/(1+|v|^p)^(1/p)), output compensation (dB) and a 11-band voicing EQ (dB) at 31.5,63,125,250,500,1k,2k,4k,8k,12k,16k Hz.
// Fitted to measurements of the reference unit (1 kHz harmonic series and sweeps); FX styles other than FxWavefold are still approximations.
struct StyleDef { const char* name; Family fam; float gDb, p, bias, outDb; float eq[11]; };
constexpr float kEqFreq[11] = { 31.5f, 63.f, 125.f, 250.f, 500.f, 1000.f, 2000.f, 4000.f, 8000.f, 12000.f, 16000.f };
inline const StyleDef* styleTable()
{
    static const StyleDef t[kNumStyles] = {
        { "Faint Valve", Std, 8.3f, 1.49f, -0.012f, -6.3f, { 0.4f, 0.2f, 0.1f, 0.1f, 0.0f, -0.0f, -0.0f, -0.0f, -0.1f, 0.4f, -1.4f } },
        { "Pure Valve", Std, 17.1f, 1.31f, 0.052f, -9.8f, { -0.7f, 0.3f, 0.1f, -0.0f, -0.0f, -0.0f, -0.0f, 0.1f, 0.7f, -0.5f, -0.5f } },
        { "Cozy Valve", Std, 17.2f, 1.37f, 0.232f, -7.8f, { 0.9f, 0.7f, -0.0f, -0.5f, -0.8f, -0.1f, -0.6f, -0.8f, -0.4f, 1.5f, 1.1f } },
        { "Ruined Valve", Std, 59.8f, 5.25f, 0.189f, -31.4f, { -1.8f, -13.0f, 2.5f, -0.7f, 0.1f, 0.4f, 0.3f, 0.1f, 0.3f, 0.1f, -0.1f } },
        { "Faint Reel", Std, 2.2f, 2.10f, 0.000f, -2.3f, { 0.0f, 0.0f, -0.0f, -0.0f, 0.0f, -0.0f, 0.0f, -0.0f, 0.0f, -0.0f, 0.1f } },
        { "Pure Reel", Std, 26.0f, 2.24f, 0.000f, -17.3f, { -0.0f, 0.0f, -0.0f, -0.0f, -0.0f, 0.0f, -0.0f, 0.1f, 0.4f, 0.6f, 0.6f } },
        { "Cozy Reel", Std, 25.4f, 2.27f, 0.000f, -17.0f, { 1.6f, 1.1f, 0.4f, -0.1f, -0.3f, 0.0f, -0.3f, -0.2f, 0.3f, 1.1f, -0.5f } },
        { "Aged Reel", Std, 40.7f, 1.44f, 0.000f, -23.7f, { 0.5f, -0.1f, -0.0f, 0.0f, -0.0f, 0.0f, 0.1f, 1.1f, 1.4f, -4.0f, -19.4f } },
        { "Isles Stack Pop", Std, 68.9f, 28.04f, 0.758f, -34.7f, { -42.7f, 9.4f, 4.4f, 7.7f, 5.3f, -2.0f, 1.7f, 14.9f, -0.2f, -29.6f, -28.2f } },
        { "Silky Stage", Std, 21.4f, 21.92f, 0.820f, -25.4f, { -21.7f, 4.1f, 9.7f, 1.2f, -2.0f, -0.3f, 4.4f, 10.1f, 3.2f, -17.6f, -19.9f } },
        { "Gritty Stage", Std, 52.5f, 9.65f, -0.740f, -40.5f, { -18.3f, 3.6f, 6.5f, 1.4f, 2.9f, -1.6f, 0.8f, 8.8f, 8.0f, -27.1f, -30.0f } },
        { "Shrieking Stage", Std, 80.0f, 1.65f, 0.014f, -29.0f, { -0.2f, 3.4f, -3.5f, 3.5f, -0.2f, -3.3f, 5.8f, 4.0f, -0.5f, -10.1f, -29.7f } },
        { "Faint Warmth", Std, -1.0f, 1.13f, 0.000f, 1.5f, { 0.0f, 0.0f, -0.0f, -0.0f, 0.0f, -0.0f, 0.0f, 0.0f, -0.0f, 0.1f, -0.3f } },
        { "Mild Warmth", Std, 24.2f, 2.43f, -0.000f, -17.0f, { -0.0f, 0.0f, -0.0f, -0.0f, -0.0f, 0.0f, -0.0f, 0.0f, 0.5f, 0.5f, 1.7f } },
        { "Thick Warmth", Std, 72.7f, 1.00f, -0.000f, -28.9f, { 0.0f, -0.0f, 0.0f, 0.0f, 0.0f, -0.0f, 0.0f, -0.0f, -0.0f, -0.0f, -0.0f } },
        { "Faint Iron", Std, 7.6f, 9.34f, 0.055f, -7.1f, { -0.2f, 0.1f, 0.0f, 0.0f, -0.0f, -0.0f, -0.0f, -0.0f, 0.0f, 0.0f, 0.1f } },
        { "Mild Iron", Std, 21.9f, 9.49f, -0.049f, -17.7f, { -0.4f, 0.1f, 0.1f, 0.0f, -0.0f, -0.0f, -0.0f, 0.2f, -0.4f, -0.3f, -0.3f } },
        { "Cozy Iron", Std, 37.9f, 8.45f, 0.051f, -23.2f, { -0.6f, 1.5f, 0.8f, 0.2f, -0.0f, -0.1f, -0.0f, 0.2f, 0.1f, -0.4f, -0.2f } },
        { "Blur", FxBlur, 24.0f, 2.00f, 0.000f, -15.0f, { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f } },
        { "Crumble", FxCrumble, 36.0f, 2.00f, 0.000f, -23.0f, { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f } },
        { "Wavefold", FxWavefold, 40.0f, 2.00f, 0.000f, -27.9f, { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f } },
        { "Flipper", FxFlip, 30.0f, 2.00f, 0.000f, -15.0f, { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f } },
        { "Wreck", FxWreck, 36.0f, 2.00f, 0.000f, -27.0f, { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f } },
    };
    return t;
}
// drive knob -> input gain / output compensation, as fractions of the drive-100 % value (measured on one style, assumed for all)
// at drive 0 the measured unit still has -2.3 dB of input gain and +3.7 dB of output gain
constexpr float kG0 = -2.3f, kO0 = 2.7f;   // kO0 includes the -1 dB that used to be the default output gain
inline float driveCurveG (float d) { static const float k[5] = { 0.f, 0.159f, 0.401f, 0.708f, 1.f }; d = std::max (0.f, std::min (1.f, d)) * 4.f; const int i = std::min (3, (int) d); return k[i] + (k[i + 1] - k[i]) * (d - (float) i); }
inline float driveCurveO (float d) { static const float k[5] = { 0.f, 0.234f, 0.583f, 0.938f, 1.f }; d = std::max (0.f, std::min (1.f, d)) * 4.f; const int i = std::min (3, (int) d); return k[i] + (k[i + 1] - k[i]) * (d - (float) i); }
// menu grouping, in the order of the style list
inline const char* styleGroup (int i) { return i < 4 ? "Valve" : i < 8 ? "Reel" : i < 12 ? "Stage" : i < 15 ? "Warmth" : i < 18 ? "Iron" : "FX"; }
constexpr int kDefaultStyle = 6;   // Cozy Reel

// ---------------------------------------------------------------- parameters
// settings of one "channel set": each band has four of them (left, right, mid, side); the band's mode decides which ones are used
struct SetP
{
    bool on = true; int style = kDefaultStyle; float drive = 0.5f;   // drive 0..1
    float mix = 1.f, fbAmt = 0.f, fbFreq = 200.f, dyn = 0.f;        // dyn -1 (expander/gate) .. +1 (heavy compression)
    std::array<float, 4> tone { 0.f, 0.f, 0.f, 0.f };               // bass, mid, treble, presence in dB
    float levelDb = 0.f;
};
struct BandParams
{
    bool solo = false, mute = false;
    int mode = 0;                   // 0 stereo (set 0 on both channels), 1 left/right (sets 0 and 1), 2 mid/side (sets 2 and 3)
    float drivePan = 0.f, pan = 0.f;   // drivePan: drive balance between the two channels (stereo mode only); pan -1..1
    std::array<SetP, 4> set;        // 0 left (or stereo), 1 right, 2 mid, 3 side
};
struct Params
{
    int nBands = 1; std::array<float, kMaxBands - 1> xover { 150.f, 600.f, 2500.f, 6000.f, 12000.f }; std::array<int, kMaxBands - 1> slope { 2, 2, 2, 2, 2 }; bool ms = false;
    int gmode = 0;                  // input / output gain mode: 0 stereo (gain + pan), 1 left / right, 2 mid / side
    float inGainDb = 0.f, inPan = 0.f, outGainDb = 0.f, outPan = 0.f, mix = 1.f;   // global: input/output gain, pans and dry/wet
    float inGain2Db = 0.f, outGain2Db = 0.f;   // second channel (right or side) in the L/R and M/S gain modes
    std::array<BandParams, kMaxBands> band;
};
inline int setIndex (const BandParams& b, int c) { return b.mode == 1 ? c : b.mode == 2 ? 2 + c : 0; }
inline void applyGain (int mode, float g1, float g2, float pl, float pr, float& a, float& b)
{
    if (mode == 0) { a *= g1 * pl; b *= g1 * pr; }
    else if (mode == 1) { a *= g1; b *= g2; }
    else { const float m = 0.5f * (a + b) * g1, sd = 0.5f * (a - b) * g2; a = m + sd; b = m - sd; }
}

// ---------------------------------------------------------------- per band, per channel state
// The linear filters that follow the saturator of one band, for both channels at once (lane 0 = first channel, lane 1 = second):
// 11 voicing peaks, the 8 Hz high-pass and 4 tone filters. A filter that does nothing in a lane is an exact pass-through there,
// and a slot nobody uses is skipped, so a band only pays for the filters it really has. Two channels run in one SSE operation.
struct PairF
{
    static constexpr int NF = 16;   // 0..10 voicing peaks, 11 high-pass, 12..15 tone
    struct alignas(16) F { float b0[4] = { 1, 1, 1, 1 }, b1[4] = {}, b2[4] = {}, a1[4] = {}, a2[4] = {}, z1[4] = {}, z2[4] = {}; };
    F f[NF]; bool used[NF][2] = {}; int act[NF] = {}, nAct = 0;
    void clearAll() { for (auto& q : f) q = F(); for (auto& u : used) u[0] = u[1] = false; nAct = 0; }
    void resetState() { for (auto& q : f) for (int l = 0; l < 4; ++l) q.z1[l] = q.z2[l] = 0.f; }
    void set (int k, int lane, const Biq& q) { auto& x = f[k]; x.b0[lane] = q.b0; x.b1[lane] = q.b1; x.b2[lane] = q.b2; x.a1[lane] = q.a1; x.a2[lane] = q.a2; used[k][lane] = true; }
    void off (int k, int lane)
    {
        if (! used[k][lane]) return; auto& x = f[k]; x.b0[lane] = 1.f; x.b1[lane] = x.b2[lane] = x.a1[lane] = x.a2[lane] = 0.f; x.z1[lane] = x.z2[lane] = 0.f; used[k][lane] = false;
    }
    void rebuild() { nAct = 0; for (int k = 0; k < NF; ++k) if (used[k][0] || used[k][1]) act[nAct++] = k; }
    inline void run (float& y0, float& y1)
    {
#ifdef TITSAT_SSE
        __m128 x = _mm_set_ps (0.f, 0.f, y1, y0);
        for (int n = 0; n < nAct; ++n)
        {
            F& q = f[act[n]];
            const __m128 y = _mm_add_ps (_mm_mul_ps (_mm_load_ps (q.b0), x), _mm_load_ps (q.z1));
            _mm_store_ps (q.z1, _mm_add_ps (_mm_sub_ps (_mm_mul_ps (_mm_load_ps (q.b1), x), _mm_mul_ps (_mm_load_ps (q.a1), y)), _mm_load_ps (q.z2)));
            _mm_store_ps (q.z2, _mm_sub_ps (_mm_mul_ps (_mm_load_ps (q.b2), x), _mm_mul_ps (_mm_load_ps (q.a2), y)));
            x = y;
        }
        y0 = _mm_cvtss_f32 (x); y1 = _mm_cvtss_f32 (_mm_shuffle_ps (x, x, 1));
#else
        float v[2] = { y0, y1 };
        for (int n = 0; n < nAct; ++n)
        {
            F& q = f[act[n]];
            for (int l = 0; l < 2; ++l) { const float x = v[l], y = q.b0[l] * x + q.z1[l]; q.z1[l] = q.b1[l] * x - q.a1[l] * y + q.z2[l]; q.z2[l] = q.b2[l] * x - q.a2[l] * y; v[l] = y; }
        }
        y0 = v[0]; y1 = v[1];
#endif
    }
};

struct Shaper
{
    Biq pre, post; std::vector<float> dl; int wp = 0; float lastDr = -1.f, gc = 1.f, ogc = 1.f; int lastSt = -1; bool fbCleared = false; float fbState = 0.f, env = 0.f, smudgeA[4] = { 0, 0, 0, 0 }, hold = 0.f, bq = 0.f; int ctr = 0; float lastOut = 0.f;
    void prepare (float fs) { lastSt = -1; fbCleared = false; dl.assign ((size_t) (fs / 20.f) + 4, 0.f); wp = 0; }
    void reset() { pre.reset(); post.reset(); std::fill (dl.begin(), dl.end(), 0.f); fbState = env = hold = bq = lastOut = 0.f; ctr = 0; for (auto& a : smudgeA) a = 0.f; }
};

// v / (1 + |v|^p)^(1/p), safe for very large inputs
inline float softSat (float v, float p)
{
    const float m = std::fabs (v); if (m < 1e-12f) return v;
    const float t = p * std::log (m); if (t > 30.f) return v > 0.f ? 1.f : -1.f;
    return v / std::exp (std::log1p (std::exp (t)) / p);
}
// lookup tables of the standard (memoryless) styles: |v| up to 16, step 1/256; beyond that the exact formula is used
struct ShapeTables
{
    static constexpr int half = 16 * 256; std::vector<float> t[64]; bool built = false;
    void build();
};
inline float shape (const StyleDef& s, float v)
{
    switch (s.fam)
    {
        case FxWavefold: return std::sin (v);
        case FxFlip:  return std::tanh (std::fabs (v) * 1.2f);
        default:       return softSat (v + s.bias, s.p) - softSat (s.bias, s.p);
    }
}
inline ShapeTables& shapeTables() { static ShapeTables t; return t; }
inline void ShapeTables::build()
{
    if (built) return;
    for (int k = 0; k < kNumStyles; ++k)
    {
        const StyleDef& d = styleTable()[k]; if (d.fam != Std) continue;
        t[k].assign ((size_t) (2 * half + 2), 0.f);
        for (int i = 0; i <= 2 * half + 1; ++i) t[k][(size_t) i] = shape (d, (float) (i - half) / 256.f);
    }
    built = true;
}
inline float shapeFast (int style, const StyleDef& d, float v)
{
    if (d.fam != Std) return shape (d, v);
    const float u = v * 256.f + (float) ShapeTables::half;
    if (! (u > 0.f && u < (float) (2 * ShapeTables::half))) return shape (d, v);
    const int i = (int) u; const float fr = u - (float) i; const auto& t = shapeTables().t[style];
    return t[(size_t) i] + (t[(size_t) i + 1] - t[(size_t) i]) * fr;
}

struct Core
{
    float fs = 48000.f; Params P; int curSlope = -1; float envA = 0.01f, envR = 0.0001f;
    struct Chan
    {
        std::array<Shaper, kMaxBands> sh;
    };
    std::array<Chan, 2> ch;
    std::array<PairF, kMaxBands> pf;
    std::array<SplitP, kMaxBands - 1> sp;                                          // crossover splitters (both channels)
    std::array<std::array<SplitP, kMaxBands - 1>, kMaxBands> comp;                 // phase compensation (band j passes the all-pass of crossovers after it)

    void prepare (float sampleRate) { shapeTables().build(); fs = sampleRate; curSlope = -1; envA = 1.f - std::exp (-1.f / (0.002f * fs)); envR = 1.f - std::exp (-1.f / (0.15f * fs)); for (auto& c : ch) for (auto& s : c.sh) s.prepare (fs); for (auto& q : pf) q.clearAll(); update(); reset(); }
    void reset() { for (auto& s : sp) s.reset(); for (auto& a : comp) for (auto& s : a) s.reset(); for (auto& c : ch) { for (auto& s : c.sh) s.reset(); } for (auto& q : pf) q.resetState(); }
    void setParams (const Params& p) { P = p; update(); }
    float lvG[kMaxBands][4] = {};
    bool gatedNow[kMaxBands] = {}, prevGated[kMaxBands] = {};   // muted, or another band is soloed: nothing is computed for the band, its filters restart when it comes back
    void resetBand (int j)
    {
        for (auto& c : ch) c.sh[(size_t) j].reset();
        pf[(size_t) j].resetState(); for (auto& q : comp[(size_t) j]) q.reset();
    }

    void update()
    {
        const int nb = std::max (1, std::min (P.nBands, kMaxBands));
        for (int m = 0; m < nb - 1; ++m) { sp[(size_t) m].setup (P.xover[(size_t) m], fs, P.slope[(size_t) m]); for (int j = 0; j < kMaxBands; ++j) comp[(size_t) j][(size_t) m].setup (P.xover[(size_t) m], fs, P.slope[(size_t) m]); }
        for (auto& c : ch)
        {
            for (int b = 0; b < nb; ++b) setupTone (pf[(size_t) b], (int) (&c - &ch[0]), P.band[(size_t) b].set[(size_t) setIndex (P.band[(size_t) b], (int) (&c - &ch[0]))]);
        }
        for (int b = 0; b < nb; ++b) pf[(size_t) b].rebuild();
        { bool anySolo = false; for (int b = 0; b < nb; ++b) anySolo = anySolo || P.band[(size_t) b].solo;
          for (int b = 0; b < kMaxBands; ++b) { const bool g = b < nb && (P.band[(size_t) b].mute || (anySolo && ! P.band[(size_t) b].solo)); gatedNow[b] = g; if (! g && prevGated[b]) resetBand (b); prevGated[b] = g; } }
        for (int b = 0; b < kMaxBands; ++b) for (int k = 0; k < 4; ++k) lvG[b][k] = std::pow (10.f, P.band[(size_t) b].set[(size_t) k].levelDb / 20.f);
    }
    // filters of one band and channel (lane): voicing peaks of the style, high-pass and tone; a filter with no effect is switched off
    void setupTone (PairF& pfb, int lane, const SetP& b) const
    {
        if (! b.on) { for (int k = 0; k < PairF::NF; ++k) pfb.off (k, lane); return; }
        const StyleDef& sd = styleTable()[std::max (0, std::min (b.style, kNumStyles - 1))]; Biq q;
        for (int i = 0; i < 11; ++i) { if (std::fabs (sd.eq[i]) > 0.15f) { q.setPeak (kEqFreq[i], fs, 1.2f, sd.eq[i]); pfb.set (i, lane, q); } else pfb.off (i, lane); }
        q.setHP1 (8.f, fs); pfb.set (11, lane, q);
        auto tone = [&] (int k, float db) { if (std::fabs (db) > 1e-4f) { pfb.set (12 + k, lane, q); } else pfb.off (12 + k, lane); };
        q.setLowShelf (119.f, fs, b.tone[0], 0.465f); tone (0, b.tone[0]);
        q.setPeak (600.f, fs, 0.335f, b.tone[1]); tone (1, b.tone[1]);
        q.setHighShelf (2504.f, fs, b.tone[2], 0.549f); tone (2, b.tone[2]);
        q.setHighShelf (6992.f, fs, b.tone[3], 0.695f); tone (3, b.tone[3]);
    }

    // one band, one sample, in two parts: bandPre = dynamics, feedback input and saturator (returns the signal before the linear filters),
    // bandPost = feedback write and dry/wet. The linear filters run in between, for both channels together (PairF).
    inline float bandPre (Shaper& s, const SetP& b, float x, int chan, float dpan)
    {
        if (! b.on) return x;
        const int stIdx = std::max (0, std::min (b.style, kNumStyles - 1)); const StyleDef& sd = styleTable()[stIdx];
        // dynamics: gate/expander (<0) or compressor (>0) on the band input, before the distortion
        // measured behaviour: dyn>0 lifts levels below ~-10.5 dB towards it (upward compression, ratio 1/(1-dyn), up to +37 dB x dyn);
        // dyn<0 expands levels below ~-13 dB (ratio 1+|dyn|, down to -35 dB x |dyn|); fast attack, ~150 ms release
        const float ax = std::fabs (x); s.env += (ax > s.env ? envA : envR) * (ax - s.env);
        float dynG = 1.f;
        if (b.dyn != 0.f)
        {
            const float lvl = 20.f * std::log10 (s.env + 1e-9f); float gdb = 0.f;
            if (b.dyn > 0.f) { const float T = -10.5f; if (lvl < T) gdb = std::min (37.f * b.dyn, (T - lvl) * b.dyn); }
            else { const float T = -13.f, d = -b.dyn; if (lvl < T) gdb = -std::min (35.f * d, (T - lvl) * d); }
            dynG = std::pow (10.f, gdb / 20.f);
        }
        // feedback: delayed processed signal into the input (skipped completely while the amount is 0)
        const bool fbOn = b.fbAmt != 0.f; float fbv = 0.f; const int dn = (int) s.dl.size();
        if (fbOn)
        {
            s.fbCleared = false;
            const float dsm = std::max (2.f, std::min (fs / std::max (20.f, b.fbFreq), (float) dn - 2.f));
            float rp = (float) s.wp - dsm; while (rp < 0.f) rp += (float) dn; const int i0 = (int) rp, i1 = (i0 + 1) % dn; const float fr = rp - (float) i0;
            fbv = s.dl[(size_t) i0] * (1.f - fr) + s.dl[(size_t) i1] * fr;
        }
        else if (! s.fbCleared) { std::fill (s.dl.begin(), s.dl.end(), 0.f); s.fbCleared = true; }
        const float in = x * dynG + fbv * b.fbAmt * -0.62f;
        const float dr = std::max (0.f, std::min (1.f, b.drive * (chan == 0 ? 1.f - std::max (0.f, dpan) : 1.f + std::min (0.f, dpan))));
        if (dr != s.lastDr || stIdx != s.lastSt)
        {
            s.lastDr = dr; s.lastSt = stIdx;
            s.gc = std::pow (10.f, (kG0 + (sd.gDb - kG0) * driveCurveG (dr)) / 20.f); s.ogc = std::pow (10.f, (kO0 + (sd.outDb - kO0) * driveCurveO (dr)) / 20.f);
        }
        const float g = s.gc, og = s.ogc;
        return shapeFast (stIdx, sd, in * g) * og;
    }
    inline float bandPost (Shaper& s, const SetP& b, float x, float y)
    {
        if (! b.on) return x;
        if (b.fbAmt != 0.f) { const int dn = (int) s.dl.size(); s.dl[(size_t) s.wp] = std::tanh (y); if (++s.wp >= dn) s.wp = 0; }
        return x * (1.f - b.mix) + y * b.mix;
    }

    // ---- linear-phase path: the processor splits the bands with FIR filters and calls these three stages
    void inStage (float* l, float* r, int n) const
    {
        const float ig = std::pow (10.f, P.inGainDb / 20.f), ig2 = std::pow (10.f, P.inGain2Db / 20.f);
        const float igl = P.inPan > 0.f ? 1.f - P.inPan : 1.f, igr = P.inPan < 0.f ? 1.f + P.inPan : 1.f;
        for (int i = 0; i < n; ++i)
        {
            float a = l[i], b = r[i]; applyGain (P.gmode, ig, ig2, igl, igr, a, b);
            if (P.ms) { const float m = 0.5f * (a + b), sd = 0.5f * (a - b); a = m; b = sd; }
            l[i] = a; r[i] = b;
        }
    }
    // one band on both channels: stereo (same settings on both), left/right (own settings each) or mid/side (own settings each)
    inline void bandPair (int j, const BandParams& bp, float& a, float& b)
    {
        auto& s0 = ch[0].sh[(size_t) j]; auto& s1 = ch[1].sh[(size_t) j]; auto& q = pf[(size_t) j];
        if (bp.mode == 1)
        {
            const float xa = a, xb = b; float ya = bandPre (s0, bp.set[0], xa, 0, 0.f), yb = bandPre (s1, bp.set[1], xb, 1, 0.f);
            q.run (ya, yb); a = bandPost (s0, bp.set[0], xa, ya) * lvG[j][0]; b = bandPost (s1, bp.set[1], xb, yb) * lvG[j][1];
        }
        else if (bp.mode == 2)
        {
            const float m = 0.5f * (a + b), sd = 0.5f * (a - b);
            float ym = bandPre (s0, bp.set[2], m, 0, 0.f), ys = bandPre (s1, bp.set[3], sd, 1, 0.f);
            q.run (ym, ys); const float mo = bandPost (s0, bp.set[2], m, ym) * lvG[j][2], so = bandPost (s1, bp.set[3], sd, ys) * lvG[j][3];
            a = mo + so; b = mo - so;
        }
        else
        {
            const float xa = a, xb = b; float ya = bandPre (s0, bp.set[0], xa, 0, bp.drivePan), yb = bandPre (s1, bp.set[0], xb, 1, bp.drivePan);
            q.run (ya, yb); a = bandPost (s0, bp.set[0], xa, ya) * lvG[j][0]; b = bandPost (s1, bp.set[0], xb, yb) * lvG[j][0];
        }
    }
    void bandStage (int j, float* l, float* r, int n)
    {
        const int nb = std::max (1, std::min (P.nBands, kMaxBands));
        bool anySolo = false; for (int k = 0; k < nb; ++k) anySolo = anySolo || P.band[(size_t) k].solo;
        const auto& bp = P.band[(size_t) j]; const bool gated = bp.mute || (anySolo && ! bp.solo);
        const float pgl = bp.pan > 0.f ? 1.f - bp.pan : 1.f, pgr = bp.pan < 0.f ? 1.f + bp.pan : 1.f;
        // fast path (same arithmetic as bandPre/bandPost, with everything that does not change inside the block taken out of the loop):
        // stereo or left/right, both sets on, no feedback, no dynamics, table-based style
        const SetP* sA = &bp.set[0]; const SetP* sB = bp.mode == 1 ? &bp.set[1] : &bp.set[0];
        auto okSet = [] (const SetP& x) { const int k = std::max (0, std::min (x.style, kNumStyles - 1)); return x.on && x.fbAmt == 0.f && x.dyn == 0.f && styleTable()[k].fam == Std; };
        if (! gated && bp.mode != 2 && okSet (*sA) && okSet (*sB))
        {
            auto& s0 = ch[0].sh[(size_t) j]; auto& s1 = ch[1].sh[(size_t) j]; auto& q = pf[(size_t) j];
            if (! s0.fbCleared) { std::fill (s0.dl.begin(), s0.dl.end(), 0.f); s0.fbCleared = true; }
            if (! s1.fbCleared) { std::fill (s1.dl.begin(), s1.dl.end(), 0.f); s1.fbCleared = true; }
            const float dpan = bp.mode == 1 ? 0.f : bp.drivePan;
            const int k0 = std::max (0, std::min (sA->style, kNumStyles - 1)), k1 = std::max (0, std::min (sB->style, kNumStyles - 1));
            auto prep = [&] (Shaper& s, const SetP& b, int stIdx, int chan)
            {
                const StyleDef& sd = styleTable()[stIdx];
                const float dr = std::max (0.f, std::min (1.f, b.drive * (chan == 0 ? 1.f - std::max (0.f, dpan) : 1.f + std::min (0.f, dpan))));
                if (dr != s.lastDr || stIdx != s.lastSt)
                { s.lastDr = dr; s.lastSt = stIdx; s.gc = std::pow (10.f, (kG0 + (sd.gDb - kG0) * driveCurveG (dr)) / 20.f); s.ogc = std::pow (10.f, (kO0 + (sd.outDb - kO0) * driveCurveO (dr)) / 20.f); }
            };
            prep (s0, *sA, k0, 0); prep (s1, *sB, k1, 1);
            const float* t0 = shapeTables().t[k0].data(); const float* t1 = shapeTables().t[k1].data();
            const StyleDef& d0 = styleTable()[k0]; const StyleDef& d1 = styleTable()[k1];
            const float g0 = s0.gc, og0 = s0.ogc, g1 = s1.gc, og1 = s1.ogc, m0 = sA->mix, m1 = sB->mix, lv0 = lvG[j][0], lv1 = lvG[j][bp.mode == 1 ? 1 : 0];
            const float hs = (float) ShapeTables::half, hi = (float) (2 * ShapeTables::half);
            auto sh = [hs, hi] (const float* t, const StyleDef& d, float v)
            {
                const float u = v * 256.f + hs;
                if (! (u > 0.f && u < hi)) return shape (d, v);
                const int i = (int) u; const float fr = u - (float) i;
                return t[i] + (t[i + 1] - t[i]) * fr;
            };
            float e0 = s0.env, e1 = s1.env;
            for (int i = 0; i < n; ++i)
            {
                const float xa = l[i], xb = r[i];
                const float ax = std::fabs (xa), bx = std::fabs (xb);
                e0 += (ax > e0 ? envA : envR) * (ax - e0); e1 += (bx > e1 ? envA : envR) * (bx - e1);
                float ya = sh (t0, d0, (xa * 1.f + 0.f * -0.62f) * g0) * og0, yb = sh (t1, d1, (xb * 1.f + 0.f * -0.62f) * g1) * og1;
                q.run (ya, yb);
                const float oa = (xa * (1.f - m0) + ya * m0) * lv0, ob = (xb * (1.f - m1) + yb * m1) * lv1;
                l[i] = oa * pgl; r[i] = ob * pgr;
            }
            s0.env = e0; s1.env = e1;
            return;
        }
        for (int i = 0; i < n; ++i)
        {
            float a = l[i], b = r[i]; bandPair (j, bp, a, b);
            l[i] = gated ? 0.f : a * pgl; r[i] = gated ? 0.f : b * pgr;
        }
    }
    void outStage (float* l, float* r, const float* dryL, const float* dryR, int n) const
    {
        const float og = std::pow (10.f, P.outGainDb / 20.f), og2 = std::pow (10.f, P.outGain2Db / 20.f);
        const float ogl = P.outPan > 0.f ? 1.f - P.outPan : 1.f, ogr = P.outPan < 0.f ? 1.f + P.outPan : 1.f;
        for (int i = 0; i < n; ++i)
        {
            float a = l[i], b = r[i];
            if (P.ms) { const float L = a + b, R = a - b; a = L; b = R; }
            applyGain (P.gmode, og, og2, ogl, ogr, a, b);
            l[i] = dryL[i] * (1.f - P.mix) + a * P.mix; r[i] = dryR[i] * (1.f - P.mix) + b * P.mix;
        }
    }

    // stereo block in place
    void process (float* l, float* r, int n)
    {
        const int nb = std::max (1, std::min (P.nBands, kMaxBands));

        const float ig = std::pow (10.f, P.inGainDb / 20.f), og = std::pow (10.f, P.outGainDb / 20.f), ig2 = std::pow (10.f, P.inGain2Db / 20.f), og2 = std::pow (10.f, P.outGain2Db / 20.f);
        auto panGains = [] (float p, float& gl, float& gr) { gl = p > 0.f ? 1.f - p : 1.f; gr = p < 0.f ? 1.f + p : 1.f; };
        float igl, igr, ogl, ogr; panGains (P.inPan, igl, igr); panGains (P.outPan, ogl, ogr);
        float pgA[kMaxBands][2];
        for (int j = 0; j < nb; ++j) { const auto& bp = P.band[(size_t) j]; pgA[j][0] = bp.pan > 0.f ? 1.f - bp.pan : 1.f; pgA[j][1] = bp.pan < 0.f ? 1.f + bp.pan : 1.f; }
        for (int i = 0; i < n; ++i)
        {
            const float dryL = l[i], dryR = r ? r[i] : l[i];
            float in[2] = { dryL, dryR }, out[2] = { 0, 0 };
            applyGain (P.gmode, ig, ig2, igl, igr, in[0], in[1]);
            if (P.ms) { const float m = 0.5f * (in[0] + in[1]), s = 0.5f * (in[0] - in[1]); in[0] = m; in[1] = s; }
            V4 sgv[kMaxBands]; V4 rest = vpack (in[0], in[1]);
            for (int j = 0; j < nb; ++j)
            {
                if (j < nb - 1) { V4 lo, hi; sp[(size_t) j].run (rest, lo, hi); sgv[j] = lo; rest = hi; } else sgv[j] = rest;
            }
            for (int j = 0; j < nb; ++j)
            {
                if (gatedNow[j]) continue;
                const auto& bp = P.band[(size_t) j];
                float v[2] = { vlane0 (sgv[j]), vlane1 (sgv[j]) };
                bandPair (j, bp, v[0], v[1]);
                if (j + 1 < nb - 1)
                {
                    V4 w = vpack (v[0], v[1]);
                    for (int m = j + 1; m < nb - 1; ++m) { V4 lo, hi; comp[(size_t) j][(size_t) m].run (w, lo, hi); w = vadd (lo, hi); }   // all-pass of the crossovers above
                    v[0] = vlane0 (w); v[1] = vlane1 (w);
                }
                for (int c = 0; c < 2; ++c) out[c] += v[c] * pgA[j][c];
            }
            if (P.ms) { const float L = out[0] + out[1], R = out[0] - out[1]; out[0] = L; out[1] = R; }
            applyGain (P.gmode, og, og2, ogl, ogr, out[0], out[1]);
            out[0] = dryL * (1.f - P.mix) + out[0] * P.mix; out[1] = dryR * (1.f - P.mix) + out[1] * P.mix;   // note: the dry path is not delay-compensated yet
            l[i] = out[0]; if (r) r[i] = out[1];
        }
    }
};
}
