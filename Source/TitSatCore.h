#pragma once
// TIT SAT: multiband saturation engine (up to 6 bands, crossover slopes 6/12/24/48 dB/oct,
// per-band style / drive / feedback / dynamics / tone / level / mix). Header-only, no JUCE dependency,
// so it can be tested offline. The shapers are a first version: every style is a parametric model that
// will be fitted against measurements.
#include <cmath>
#include <vector>
#include <array>
#include <algorithm>

namespace titsat
{
constexpr int kMaxBands = 6;
constexpr int kNumStyles = 28;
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

// ---------------------------------------------------------------- styles
enum Family { Std, Smudge, Breakdown, Foldback, Rectify, Destroy };
// Each style: drive-100 % input gain (dB), waveshaper hardness p and bias b (v/(1+|v|^p)^(1/p)), output compensation (dB) and a 11-band voicing EQ (dB) at 31.5,63,125,250,500,1k,2k,4k,8k,12k,16k Hz.
// Fitted to measurements of the reference unit (1 kHz harmonic series and sweeps); FX styles other than Foldback are still approximations.
struct StyleDef { const char* name; Family fam; float gDb, p, bias, outDb; float eq[11]; };
constexpr float kEqFreq[11] = { 31.5f, 63.f, 125.f, 250.f, 500.f, 1000.f, 2000.f, 4000.f, 8000.f, 12000.f, 16000.f };
inline const StyleDef* styleTable()
{
    static const StyleDef t[kNumStyles] = {
        { "Subtle Tube", Std, 8.3f, 1.49f, -0.012f, -5.3f, { 0.4f, 0.2f, 0.1f, 0.1f, 0.0f, -0.0f, -0.0f, -0.0f, -0.1f, 0.4f, -1.4f } },
        { "Clean Tube", Std, 17.1f, 1.31f, 0.052f, -8.8f, { -0.7f, 0.3f, 0.1f, -0.0f, -0.0f, -0.0f, -0.0f, 0.1f, 0.7f, -0.5f, -0.5f } },
        { "Warm Tube", Std, 17.2f, 1.37f, 0.232f, -6.8f, { 0.9f, 0.7f, -0.0f, -0.5f, -0.8f, -0.1f, -0.6f, -0.8f, -0.4f, 1.5f, 1.1f } },
        { "Broken Tube", Std, 59.8f, 5.25f, 0.189f, -30.4f, { -1.8f, -13.0f, 2.5f, -0.7f, 0.1f, 0.4f, 0.3f, 0.1f, 0.3f, 0.1f, -0.1f } },
        { "Subtle Tape", Std, 2.2f, 2.10f, 0.000f, -1.3f, { 0.0f, 0.0f, -0.0f, -0.0f, 0.0f, -0.0f, 0.0f, -0.0f, 0.0f, -0.0f, 0.1f } },
        { "Clean Tape", Std, 26.0f, 2.24f, 0.000f, -16.3f, { -0.0f, 0.0f, -0.0f, -0.0f, -0.0f, 0.0f, -0.0f, 0.1f, 0.4f, 0.6f, 0.6f } },
        { "Warm Tape", Std, 25.4f, 2.27f, 0.000f, -16.0f, { 1.6f, 1.1f, 0.4f, -0.1f, -0.3f, 0.0f, -0.3f, -0.2f, 0.3f, 1.1f, -0.5f } },
        { "Old Tape", Std, 40.7f, 1.44f, 0.000f, -22.7f, { 0.5f, -0.1f, -0.0f, 0.0f, -0.0f, 0.0f, 0.1f, 1.1f, 1.4f, -4.0f, -19.4f } },
        { "American Amp A", Std, 52.4f, 5.07f, 0.714f, -26.5f, { -7.2f, 5.9f, 2.1f, 1.9f, 0.2f, -2.6f, 1.4f, 5.9f, -3.6f, -27.4f, -28.7f } },
        { "American Amp B", Std, 53.4f, 1.62f, 0.352f, -29.3f, { -43.3f, 11.1f, 4.1f, 14.7f, -2.5f, -0.3f, 3.9f, 14.2f, -32.1f, -16.8f, -27.1f } },
        { "British Rock Amp", Std, 62.0f, 2.15f, -0.044f, -28.5f, { -19.8f, 2.4f, 0.7f, 4.7f, 1.2f, -0.2f, 3.5f, 5.7f, -6.9f, -26.1f, -29.0f } },
        { "British Pop Amp", Std, 68.9f, 28.04f, 0.758f, -33.7f, { -42.7f, 9.4f, 4.4f, 7.7f, 5.3f, -2.0f, 1.7f, 14.9f, -0.2f, -29.6f, -28.2f } },
        { "Smooth Amp", Std, 21.4f, 21.92f, 0.820f, -24.4f, { -21.7f, 4.1f, 9.7f, 1.2f, -2.0f, -0.3f, 4.4f, 10.1f, 3.2f, -17.6f, -19.9f } },
        { "Crunchy Amp", Std, 52.5f, 9.65f, -0.740f, -39.5f, { -18.3f, 3.6f, 6.5f, 1.4f, 2.9f, -1.6f, 0.8f, 8.8f, 8.0f, -27.1f, -30.0f } },
        { "Lead Amp", Std, 75.6f, 40.00f, 1.291f, -38.8f, { -8.2f, 7.4f, 12.3f, 3.1f, -1.4f, -1.3f, 1.8f, 7.7f, 8.0f, -25.8f, -30.6f } },
        { "Screaming Amp", Std, 80.0f, 1.65f, 0.014f, -28.0f, { -0.2f, 3.4f, -3.5f, 3.5f, -0.2f, -3.3f, 5.8f, 4.0f, -0.5f, -10.1f, -29.7f } },
        { "Power Amp", Std, 80.0f, 1.67f, 0.038f, -18.9f, { 8.6f, 0.1f, 3.1f, 2.1f, -1.1f, 4.0f, -8.7f, 4.0f, -11.5f, -24.0f, -29.3f } },
        { "Subtle Saturation", Std, -1.0f, 1.13f, 0.000f, 2.5f, { 0.0f, 0.0f, -0.0f, -0.0f, 0.0f, -0.0f, 0.0f, 0.0f, -0.0f, 0.1f, -0.3f } },
        { "Gentle Saturation", Std, 24.2f, 2.43f, -0.000f, -16.0f, { -0.0f, 0.0f, -0.0f, -0.0f, -0.0f, 0.0f, -0.0f, 0.0f, 0.5f, 0.5f, 1.7f } },
        { "Heavy Saturation", Std, 72.7f, 1.00f, -0.000f, -27.9f, { 0.0f, -0.0f, 0.0f, 0.0f, 0.0f, -0.0f, 0.0f, -0.0f, -0.0f, -0.0f, -0.0f } },
        { "Subtle Transformer", Std, 7.6f, 9.34f, 0.055f, -6.1f, { -0.2f, 0.1f, 0.0f, 0.0f, -0.0f, -0.0f, -0.0f, -0.0f, 0.0f, 0.0f, 0.1f } },
        { "Gentle Transformer", Std, 21.9f, 9.49f, -0.049f, -16.7f, { -0.4f, 0.1f, 0.1f, 0.0f, -0.0f, -0.0f, -0.0f, 0.2f, -0.4f, -0.3f, -0.3f } },
        { "Warm Transformer", Std, 37.9f, 8.45f, 0.051f, -22.2f, { -0.6f, 1.5f, 0.8f, 0.2f, -0.0f, -0.1f, -0.0f, 0.2f, 0.1f, -0.4f, -0.2f } },
        { "Smudge", Smudge, 24.0f, 2.00f, 0.000f, -14.0f, { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f } },
        { "Breakdown", Breakdown, 36.0f, 2.00f, 0.000f, -22.0f, { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f } },
        { "Foldback", Foldback, 40.0f, 2.00f, 0.000f, -26.9f, { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f } },
        { "Rectify", Rectify, 30.0f, 2.00f, 0.000f, -14.0f, { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f } },
        { "Destroy", Destroy, 36.0f, 2.00f, 0.000f, -26.0f, { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f } },
    };
    return t;
}
// drive knob -> input gain / output compensation, as fractions of the drive-100 % value (measured on one style, assumed for all)
// at drive 0 the measured unit still has -2.3 dB of input gain and +3.7 dB of output gain
constexpr float kG0 = -2.3f, kO0 = 3.7f;
inline float driveCurveG (float d) { static const float k[5] = { 0.f, 0.159f, 0.401f, 0.708f, 1.f }; d = std::max (0.f, std::min (1.f, d)) * 4.f; const int i = std::min (3, (int) d); return k[i] + (k[i + 1] - k[i]) * (d - (float) i); }
inline float driveCurveO (float d) { static const float k[5] = { 0.f, 0.234f, 0.583f, 0.938f, 1.f }; d = std::max (0.f, std::min (1.f, d)) * 4.f; const int i = std::min (3, (int) d); return k[i] + (k[i + 1] - k[i]) * (d - (float) i); }
// menu grouping, in the order of the style list
inline const char* styleGroup (int i) { return i < 4 ? "Tube" : i < 8 ? "Tape" : i < 17 ? "Amp" : i < 20 ? "Saturation" : i < 23 ? "Transformer" : "FX"; }
constexpr int kDefaultStyle = 6;   // Warm Tape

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
    float inGainDb = 0.f, inPan = 0.f, outGainDb = -1.f, outPan = 0.f, mix = 1.f;   // global: input/output gain, pans and dry/wet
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
struct Shaper
{
    Biq dcHp, toneF[4], pre, post, eq[11]; bool eqOn[11] = {}; int eqStyle = -1; std::vector<float> dl; int wp = 0; float lastDr = -1.f, gc = 1.f, ogc = 1.f; int lastSt = -1; bool fbCleared = false; float fbState = 0.f, env = 0.f, smudgeA[4] = { 0, 0, 0, 0 }, hold = 0.f, bq = 0.f; int ctr = 0; float lastOut = 0.f;
    void prepare (float fs) { eqStyle = -1; lastSt = -1; fbCleared = false; dcHp.setHP1 (8.f, fs); dl.assign ((size_t) (fs / 20.f) + 4, 0.f); wp = 0; }
    void reset() { dcHp.reset(); for (auto& f : toneF) f.reset(); for (auto& f : eq) f.reset(); pre.reset(); post.reset(); std::fill (dl.begin(), dl.end(), 0.f); fbState = env = hold = bq = lastOut = 0.f; ctr = 0; for (auto& a : smudgeA) a = 0.f; }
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
        case Foldback: return std::sin (v);
        case Rectify:  return std::tanh (std::fabs (v) * 1.2f);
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
        std::array<Split, kMaxBands - 1> sp;                                        // crossover splitters
        std::array<std::array<Split, kMaxBands - 1>, kMaxBands> comp;               // phase compensation (band j passes the all-pass of crossovers after it)
        std::array<Shaper, kMaxBands> sh;
    };
    std::array<Chan, 2> ch;

    void prepare (float sampleRate) { shapeTables().build(); fs = sampleRate; curSlope = -1; envA = 1.f - std::exp (-1.f / (0.002f * fs)); envR = 1.f - std::exp (-1.f / (0.15f * fs)); for (auto& c : ch) for (auto& s : c.sh) s.prepare (fs); update(); reset(); }
    void reset() { for (auto& c : ch) { for (auto& s : c.sp) s.reset(); for (auto& a : c.comp) for (auto& s : a) s.reset(); for (auto& s : c.sh) s.reset(); } }
    void setParams (const Params& p) { P = p; update(); }
    float lvG[kMaxBands][4] = {};

    void update()
    {
        const int nb = std::max (1, std::min (P.nBands, kMaxBands));
        for (auto& c : ch)
        {
            for (int m = 0; m < nb - 1; ++m) { c.sp[(size_t) m].setup (P.xover[(size_t) m], fs, P.slope[(size_t) m]); for (int j = 0; j < kMaxBands; ++j) c.comp[(size_t) j][(size_t) m].setup (P.xover[(size_t) m], fs, P.slope[(size_t) m]); }
            for (int b = 0; b < nb; ++b) setupTone (c.sh[(size_t) b], P.band[(size_t) b].set[(size_t) setIndex (P.band[(size_t) b], (int) (&c - &ch[0]))]);
        }
        for (int b = 0; b < kMaxBands; ++b) for (int k = 0; k < 4; ++k) lvG[b][k] = std::pow (10.f, P.band[(size_t) b].set[(size_t) k].levelDb / 20.f);
    }
    void setupEq (Shaper& s, int style) const
    {
        if (s.eqStyle == style) return; s.eqStyle = style; const StyleDef& sd = styleTable()[std::max (0, std::min (style, kNumStyles - 1))];
        for (int i = 0; i < 11; ++i) { s.eqOn[i] = std::fabs (sd.eq[i]) > 0.15f; if (s.eqOn[i]) s.eq[i].setPeak (kEqFreq[i], fs, 1.2f, sd.eq[i]); }
    }
    void setupTone (Shaper& s, const SetP& b) const
    {
        setupEq (s, b.style);
        s.toneF[0].setLowShelf (119.f, fs, b.tone[0], 0.465f); s.toneF[1].setPeak (600.f, fs, 0.335f, b.tone[1]);
        s.toneF[2].setHighShelf (2504.f, fs, b.tone[2], 0.549f); s.toneF[3].setHighShelf (6992.f, fs, b.tone[3], 0.695f);
    }

    // one band, one sample
    inline float band (Shaper& s, const SetP& b, float x, int chan, float dpan)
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
        float y = shapeFast (stIdx, sd, in * g) * og;
        for (int i = 0; i < 11; ++i) if (s.eqOn[i]) y = s.eq[i].run (y);
        y = s.dcHp.run (y); for (auto& f : s.toneF) y = f.run (y);
        if (fbOn) { s.dl[(size_t) s.wp] = std::tanh (y); if (++s.wp >= dn) s.wp = 0; }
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
        auto& s0 = ch[0].sh[(size_t) j]; auto& s1 = ch[1].sh[(size_t) j];
        if (bp.mode == 1) { a = band (s0, bp.set[0], a, 0, 0.f) * lvG[j][0]; b = band (s1, bp.set[1], b, 1, 0.f) * lvG[j][1]; }
        else if (bp.mode == 2)
        {
            float m = 0.5f * (a + b), sd = 0.5f * (a - b);
            m = band (s0, bp.set[2], m, 0, 0.f) * lvG[j][2]; sd = band (s1, bp.set[3], sd, 1, 0.f) * lvG[j][3];
            a = m + sd; b = m - sd;
        }
        else { a = band (s0, bp.set[0], a, 0, bp.drivePan) * lvG[j][0]; b = band (s1, bp.set[0], b, 1, bp.drivePan) * lvG[j][0]; }
    }
    void bandStage (int j, float* l, float* r, int n)
    {
        const int nb = std::max (1, std::min (P.nBands, kMaxBands));
        bool anySolo = false; for (int k = 0; k < nb; ++k) anySolo = anySolo || P.band[(size_t) k].solo;
        const auto& bp = P.band[(size_t) j]; const bool gated = bp.mute || (anySolo && ! bp.solo);
        const float pgl = bp.pan > 0.f ? 1.f - bp.pan : 1.f, pgr = bp.pan < 0.f ? 1.f + bp.pan : 1.f;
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
        bool anySolo = false; for (int j = 0; j < nb; ++j) anySolo = anySolo || P.band[(size_t) j].solo;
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
            float sg[2][kMaxBands];
            for (int c = 0; c < 2; ++c)
            {
                auto& C = ch[(size_t) c]; float rest = in[c];
                for (int j = 0; j < nb; ++j)
                {
                    if (j < nb - 1) { float lo, hi; C.sp[(size_t) j].run (rest, lo, hi); sg[c][j] = lo; rest = hi; } else sg[c][j] = rest;
                }
            }
            for (int j = 0; j < nb; ++j)
            {
                const auto& bp = P.band[(size_t) j];
                float v[2] = { sg[0][j], sg[1][j] };
                bandPair (j, bp, v[0], v[1]);
                for (int c = 0; c < 2; ++c)
                    for (int m = j + 1; m < nb - 1; ++m) { float lo, hi; ch[(size_t) c].comp[(size_t) j][(size_t) m].run (v[c], lo, hi); v[c] = lo + hi; }   // all-pass of the crossovers above
                if (bp.mute || (anySolo && ! bp.solo)) continue;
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
