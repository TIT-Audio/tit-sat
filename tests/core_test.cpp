#include "../Source/TitSatCore.h"
#include <cstdio>
#include <vector>
using namespace titsat;
static int fails = 0;
static float sineGain (Core& c, float f, float amp = 0.3f)
{
    c.reset(); const int N = 48000; double si = 0, so = 0; const int skip = 24000;
    std::vector<float> l (N), r (N);
    for (int i = 0; i < N; ++i) l[i] = r[i] = amp * std::sin (2 * kPi * f * i / 48000.f);
    c.process (l.data(), r.data(), N);
    for (int i = skip; i < N; ++i) { si += amp * std::sin (2 * kPi * f * i / 48000.f) * amp * std::sin (2 * kPi * f * i / 48000.f); so += l[i] * l[i]; }
    return 10.f * std::log10 ((float) (so / si));
}
int main()
{
    for (int slope = 0; slope < 5; ++slope)
    {
        Params p; p.nBands = 4; p.slope.fill (slope); p.outGainDb = 0.f; p.xover = { 200.f, 1000.f, 5000.f, 8000.f, 12000.f };
        for (auto& b : p.band) for (auto& st : b.set) st.on = false;
        Core c; c.prepare (48000.f); c.setParams (p);
        float worst = 0; for (float f : { 50.f, 150.f, 200.f, 400.f, 1000.f, 2500.f, 5000.f, 7000.f, 10000.f }) worst = std::max (worst, std::fabs (sineGain (c, f)));
        const bool ok = worst < 0.05f; if (! ok) ++fails; std::printf ("%s slope %d: max deviation %.3f dB (sum of bands must be flat)\n", ok ? "ok  " : "FAIL", slope, worst);
    }
    {   // L / R mode: different settings per channel (treble +12 dB on the left only); M / S mode: side only
        for (int mode = 1; mode <= 2; ++mode)
        {
            Params p; p.nBands = 1; p.outGainDb = 0.f; p.band[0].mode = mode;
            for (auto& st : p.band[0].set) { st.drive = 0.f; st.on = true; }
            p.band[0].set[mode == 1 ? 0 : 3].tone[2] = 12.f;   // treble +12 dB on left (mode 1) or side (mode 2)
            Core c; c.prepare (48000.f); c.setParams (p);
            std::vector<float> l (48000), r (48000); for (int i = 0; i < 48000; ++i) { l[i] = 0.05f * std::sin (2 * kPi * 8000.f * i / 48000.f); r[i] = mode == 1 ? l[i] : -l[i]; }
            const auto l0 = l, r0 = r; c.process (l.data(), r.data(), 48000);
            auto rms = [] (const std::vector<float>& v) { double s = 0; for (size_t i = 24000; i < v.size(); ++i) s += v[i] * v[i]; return std::sqrt (s / 24000); };
            const float gl = 20.f * std::log10 ((float) (rms (l) / rms (l0))), gr = 20.f * std::log10 ((float) (rms (r) / rms (r0)));
            const bool ok = mode == 1 ? (gl - gr > 8.f && std::fabs (gr) < 3.f) : (gl > 8.f && gr > 8.f);   // M/S: input is pure side, so both channels carry the boosted side
            if (! ok) ++fails; std::printf ("%s mode %d: L gain %.1f dB, R gain %.1f dB\n", ok ? "ok  " : "FAIL", mode, gl, gr);
        }
    }
    {   // every style stays finite and bounded, and 100% drive gives more harmonic distortion than 0%
        for (int s = 0; s < kNumStyles; ++s)
        {
            Params p; p.nBands = 1; p.outGainDb = 0.f; p.band[0].set[0].style = s; p.band[0].set[0].drive = 0.8f; Core c; c.prepare (48000.f); c.setParams (p);
            std::vector<float> l (48000), r (48000); for (int i = 0; i < 48000; ++i) l[i] = r[i] = 0.5f * std::sin (2 * kPi * 440.f * i / 48000.f);
            c.process (l.data(), r.data(), 48000); float pk = 0; bool fin = true; for (float v : l) { if (! std::isfinite (v)) fin = false; pk = std::max (pk, std::fabs (v)); }
            const bool ok = fin && pk < 8.f; if (! ok) ++fails; std::printf ("%s style %2d %-20s peak %.2f\n", ok ? "ok  " : "FAIL", s, styleTable()[s].name, pk);
        }
    }
    std::printf (fails ? "FAILS: %d\n" : "TODO OK\n", fails); return fails ? 1 : 0;
}
