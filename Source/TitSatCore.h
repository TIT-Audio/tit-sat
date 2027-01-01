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
    void setLowShelf (float fc, float fs, float db) { const float A = std::pow (10.f, db / 40.f), w = 2.f * kPi * fc / fs, c = std::cos (w), s = std::sin (w), al = s / 2.f * std::sqrt (2.f), sq = 2.f * std::sqrt (A) * al, n = 1.f / ((A + 1.f) + (A - 1.f) * c + sq);
        b0 = A * ((A + 1.f) - (A - 1.f) * c + sq) * n; b1 = 2.f * A * ((A - 1.f) - (A + 1.f) * c) * n; b2 = A * ((A + 1.f) - (A - 1.f) * c - sq) * n; a1 = -2.f * ((A - 1.f) + (A + 1.f) * c) * n; a2 = ((A + 1.f) + (A - 1.f) * c - sq) * n; }
    void setHighShelf (float fc, float fs, float db) { const float A = std::pow (10.f, db / 40.f), w = 2.f * kPi * fc / fs, c = std::cos (w), s = std::sin (w), al = s / 2.f * std::sqrt (2.f), sq = 2.f * std::sqrt (A) * al, n = 1.f / ((A + 1.f) - (A - 1.f) * c + sq);
        b0 = A * ((A + 1.f) + (A - 1.f) * c + sq) * n; b1 = -2.f * A * ((A - 1.f) + (A + 1.f) * c) * n; b2 = A * ((A + 1.f) + (A - 1.f) * c - sq) * n; a1 = 2.f * ((A - 1.f) - (A + 1.f) * c) * n; a2 = ((A + 1.f) - (A - 1.f) * c - sq) * n; }
};

// slope index: 0 = 6, 1 = 12, 2 = 24, 3 = 48 dB/oct
struct Split
{
    std::array<Biq, 4> lp, hp; int slope = 2, n = 2; float sign = 1.f; bool first = false;
    void setup (float fc, float fs, int sl)
    {
        slope = sl; first = (sl == 0); sign = (sl == 1) ? -1.f : 1.f;
        fc = std::min (fc, fs * 0.45f);
        if (sl == 0) { lp[0].setLP1 (fc, fs); n = 1; return; }
        if (sl == 1) { for (int i = 0; i < 2; ++i) { lp[i].setLP1 (fc, fs); hp[i].setHP1 (fc, fs); } n = 2; return; }
        if (sl == 2) { for (int i = 0; i < 2; ++i) { lp[i].setLP2 (fc, fs, 0.70710678f); hp[i].setHP2 (fc, fs, 0.70710678f); } n = 2; return; }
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
enum Family { Tube, Tape, Sat, Amp, Transformer, Smudge, Breakdown, Foldback, Rectify, Destroy };
struct StyleDef { const char* name; Family fam; float bias, knee, hard, drv; };   // bias: asymmetry (even harmonics), knee: softness, hard: extra hard clip, drv: drive range multiplier
// First version of the table: names and numbers are placeholders until every style is measured.
inline const StyleDef* styleTable()
{
    static const StyleDef t[kNumStyles] = {
        { "Subtle Tube", Tube, 0.10f, 1.f, 0.f, 0.5f }, { "Clean Tube", Tube, 0.15f, 1.f, 0.f, 0.8f }, { "Warm Tube", Tube, 0.25f, 0.8f, 0.f, 1.f }, { "Hot Tube", Tube, 0.35f, 0.6f, 0.1f, 1.3f }, { "Juicy Tube", Tube, 0.45f, 0.5f, 0.2f, 1.6f }, { "Broken Tube", Tube, 0.7f, 0.3f, 0.4f, 1.8f },
        { "Subtle Tape", Tape, 0.f, 1.f, 0.f, 0.5f }, { "Clean Tape", Tape, 0.f, 0.9f, 0.f, 0.8f }, { "Warm Tape", Tape, 0.05f, 0.7f, 0.f, 1.f }, { "Extreme Tape", Tape, 0.05f, 0.4f, 0.1f, 1.6f },
        { "Subtle Saturation", Sat, 0.f, 1.f, 0.f, 0.5f }, { "Saturation", Sat, 0.f, 0.7f, 0.f, 1.f },
        { "Smooth Amp", Amp, 0.1f, 0.8f, 0.f, 1.f }, { "Crunch Amp", Amp, 0.15f, 0.5f, 0.2f, 1.4f }, { "Screaming Amp", Amp, 0.2f, 0.3f, 0.4f, 1.8f }, { "Classic Amp A", Amp, 0.1f, 0.6f, 0.1f, 1.2f }, { "Classic Amp B", Amp, 0.15f, 0.55f, 0.15f, 1.3f }, { "Classic Amp C", Amp, 0.1f, 0.5f, 0.2f, 1.4f }, { "Classic Amp D", Amp, 0.12f, 0.45f, 0.25f, 1.5f },
        { "Subtle Transformer", Transformer, 0.f, 1.f, 0.f, 0.5f }, { "Gentle Transformer", Transformer, 0.f, 0.8f, 0.f, 0.8f }, { "Warm Transformer", Transformer, 0.f, 0.6f, 0.f, 1.2f },
        { "Smudge", Smudge, 0.f, 0.8f, 0.f, 1.f }, { "Breakdown", Breakdown, 0.f, 0.5f, 0.3f, 1.4f }, { "Foldback", Foldback, 0.f, 1.f, 0.f, 1.f }, { "Rectify", Rectify, 0.f, 0.8f, 0.f, 1.f }, { "Destroy", Destroy, 0.f, 1.f, 0.f, 1.f },
        { "Style 28", Sat, 0.f, 0.7f, 0.f, 1.f } };
    return t;
}

// ---------------------------------------------------------------- parameters
struct BandParams
{
    bool on = true; int style = 2; float drive = 0.5f;      // drive 0..1
    float mix = 1.f, fbAmt = 0.f, fbFreq = 1000.f, dyn = 0.f;   // dyn -1 (expander/gate) .. +1 (heavy compression)
    int toneType = 0; float toneAmt = 0.f;                   // 0 bass, 1 mid, 2 treble, 3 presence; amount -1..1
    float levelDb = 0.f, pan = 0.f;                          // pan -1..1 (or mid/side balance)
};
struct Params
{
    int nBands = 1; std::array<float, kMaxBands - 1> xover { 200.f, 1000.f, 4000.f, 8000.f, 12000.f }; int slope = 2; bool ms = false;
    std::array<BandParams, kMaxBands> band;
};

// ---------------------------------------------------------------- per band, per channel state
struct Shaper
{
    Biq dcHp, toneF, pre, post; std::vector<float> dl; int wp = 0; float fbState = 0.f, env = 0.f, smudgeA[4] = { 0, 0, 0, 0 }, hold = 0.f, bq = 0.f; int ctr = 0; float lastOut = 0.f;
    void prepare (float fs) { dcHp.setHP1 (8.f, fs); dl.assign ((size_t) (fs / 20.f) + 4, 0.f); wp = 0; }
    void reset() { dcHp.reset(); toneF.reset(); pre.reset(); post.reset(); std::fill (dl.begin(), dl.end(), 0.f); fbState = env = hold = bq = lastOut = 0.f; ctr = 0; for (auto& a : smudgeA) a = 0.f; }
};

inline float shape (const StyleDef& s, float x, float g)
{
    const float v = x * g;
    switch (s.fam)
    {
        case Tube:   { const float b = s.bias; const float y = std::tanh ((v + b) * s.knee) - std::tanh (b * s.knee); return y / s.knee; }
        case Tape:   { const float y = std::atan (v * s.knee) / s.knee * (2.f / kPi) * 1.5f; return std::tanh (y); }
        case Sat:    { return std::tanh (v * s.knee) / s.knee; }
        case Amp:    { float y = std::tanh ((v + s.bias) * 1.5f); y = std::tanh (y * 2.f) ; return y - std::tanh (s.bias * 1.5f) * 0.f; }
        case Transformer: { return std::tanh (v * s.knee) / s.knee + 0.05f * v * v * v / (1.f + v * v); }
        case Foldback: { float y = v; while (y > 1.f || y < -1.f) y = y > 1.f ? 2.f - y : -2.f - y; return y; }
        case Rectify: { return std::tanh (std::fabs (v) * 1.2f) - 0.5f * std::tanh (v * 0.5f) * 0.f; }
        default:     return std::tanh (v);
    }
}

struct Core
{
    float fs = 48000.f; Params P; int curSlope = -1;
    struct Chan
    {
        std::array<Split, kMaxBands - 1> sp;                                        // crossover splitters
        std::array<std::array<Split, kMaxBands - 1>, kMaxBands> comp;               // phase compensation (band j passes the all-pass of crossovers after it)
        std::array<Shaper, kMaxBands> sh;
    };
    std::array<Chan, 2> ch;

    void prepare (float sampleRate) { fs = sampleRate; curSlope = -1; for (auto& c : ch) for (auto& s : c.sh) s.prepare (fs); update(); reset(); }
    void reset() { for (auto& c : ch) { for (auto& s : c.sp) s.reset(); for (auto& a : c.comp) for (auto& s : a) s.reset(); for (auto& s : c.sh) s.reset(); } }
    void setParams (const Params& p) { P = p; update(); }

    void update()
    {
        const int nb = std::max (1, std::min (P.nBands, kMaxBands));
        for (auto& c : ch)
        {
            for (int m = 0; m < nb - 1; ++m) { c.sp[(size_t) m].setup (P.xover[(size_t) m], fs, P.slope); for (int j = 0; j < kMaxBands; ++j) c.comp[(size_t) j][(size_t) m].setup (P.xover[(size_t) m], fs, P.slope); }
            for (int b = 0; b < nb; ++b) setupTone (c.sh[(size_t) b], P.band[(size_t) b]);
        }
    }
    void setupTone (Shaper& s, const BandParams& b) const
    {
        const float db = b.toneAmt * 12.f;
        switch (b.toneType) { case 0: s.toneF.setLowShelf (120.f, fs, db); break; case 1: s.toneF.setPeak (1000.f, fs, 0.7f, db); break; case 2: s.toneF.setHighShelf (4000.f, fs, db); break; default: s.toneF.setHighShelf (9000.f, fs, db); break; }
    }

    // one band, one sample
    inline float band (Shaper& s, const BandParams& b, float x)
    {
        if (! b.on) return x;
        const StyleDef& sd = styleTable()[std::max (0, std::min (b.style, kNumStyles - 1))];
        // dynamics: gate/expander (<0) or compressor (>0) on the band input, before the distortion
        const float ax = std::fabs (x); s.env += (ax > s.env ? 0.01f : 0.0005f) * (ax - s.env);
        float dynG = 1.f;
        if (b.dyn > 0.f) { const float thr = 0.2f, r = 1.f + 9.f * b.dyn; if (s.env > thr) dynG = std::pow (s.env / thr, 1.f / r - 1.f); }
        else if (b.dyn < 0.f) { const float thr = 0.05f * (-b.dyn) * 4.f; if (s.env < thr && s.env > 1e-6f) dynG = std::pow (s.env / thr, 1.f + 2.f * (-b.dyn)); }
        // feedback: delayed processed signal into the input
        const int dn = (int) s.dl.size(); const float dsm = std::max (2.f, std::min (fs / std::max (20.f, b.fbFreq), (float) dn - 2.f));
        float rp = (float) s.wp - dsm; while (rp < 0.f) rp += (float) dn; const int i0 = (int) rp, i1 = (i0 + 1) % dn; const float fr = rp - (float) i0;
        const float fbv = s.dl[(size_t) i0] * (1.f - fr) + s.dl[(size_t) i1] * fr;
        const float in = x * dynG + fbv * b.fbAmt * 0.9f;
        const float g = std::pow (10.f, b.drive * sd.drv * 36.f / 20.f);
        float y = shape (sd, in, g);
        y *= 1.f / std::sqrt (std::max (1.f, g));          // rough automatic level compensation (to be measured)
        y = s.dcHp.run (y); y = s.toneF.run (y);
        s.dl[(size_t) s.wp] = std::tanh (y); s.wp = (s.wp + 1) % dn;
        return x * (1.f - b.mix) + y * b.mix;
    }

    // stereo block in place
    void process (float* l, float* r, int n)
    {
        const int nb = std::max (1, std::min (P.nBands, kMaxBands));
        for (int i = 0; i < n; ++i)
        {
            float in[2] = { l[i], r ? r[i] : l[i] }, out[2] = { 0, 0 };
            if (P.ms) { const float m = 0.5f * (in[0] + in[1]), s = 0.5f * (in[0] - in[1]); in[0] = m; in[1] = s; }
            for (int c = 0; c < 2; ++c)
            {
                auto& C = ch[(size_t) c]; float rest = in[c];
                for (int j = 0; j < nb; ++j)
                {
                    float sig;
                    if (j < nb - 1) { float lo, hi; C.sp[(size_t) j].run (rest, lo, hi); sig = lo; rest = hi; } else sig = rest;
                    sig = band (C.sh[(size_t) j], P.band[(size_t) j], sig);
                    for (int m = j; m < nb - 1; ++m) if (m > j) { float lo, hi; C.comp[(size_t) j][(size_t) m].run (sig, lo, hi); sig = lo + hi; }   // all-pass of the crossovers above
                    const auto& bp = P.band[(size_t) j]; const float lv = std::pow (10.f, bp.levelDb / 20.f);
                    float pg = 1.f; if (c == 0) pg = bp.pan > 0.f ? 1.f - bp.pan : 1.f; else pg = bp.pan < 0.f ? 1.f + bp.pan : 1.f;
                    out[c] += sig * lv * pg;
                }
            }
            if (P.ms) { const float L = out[0] + out[1], R = out[0] - out[1]; out[0] = L; out[1] = R; }
            l[i] = out[0]; if (r) r[i] = out[1];
        }
    }
};
}
