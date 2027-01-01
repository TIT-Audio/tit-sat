#include "PluginProcessor.h"
#include "PluginEditor.h"

juce::AudioProcessorValueTreeState::ParameterLayout TitSatProcessor::layout()
{
    using namespace juce;
    std::vector<std::unique_ptr<RangedAudioParameter>> p;
    StringArray styles; for (int i = 0; i < titsat::kNumStyles; ++i) styles.add (titsat::styleTable()[i].name);
    p.push_back (std::make_unique<AudioParameterInt> (ParameterID { "bands", 1 }, "Bands", 1, titsat::kMaxBands, 1));
    const float defX[5] = { 150.f, 600.f, 2500.f, 6000.f, 12000.f };
    for (int i = 0; i < 5; ++i)
    {
        p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "xover" + String (i + 1), 1 }, "Crossover " + String (i + 1), NormalisableRange<float> (20.f, 20000.f, 0.f, 0.3f), defX[i], AudioParameterFloatAttributes().withLabel ("Hz")));
        p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { "slope" + String (i + 1), 1 }, "Crossover " + String (i + 1) + " slope", StringArray { "6 dB/oct", "12 dB/oct", "24 dB/oct", "36 dB/oct", "48 dB/oct" }, 2));
    }
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { "hq", 1 }, "Oversampling", StringArray { "Off", "2x", "4x", "8x", "16x" }, 2));
    p.push_back (std::make_unique<AudioParameterBool> (ParameterID { "linear", 1 }, "Linear phase", false));
    p.push_back (std::make_unique<AudioParameterBool> (ParameterID { "autogain", 1 }, "Auto gain", false));
    auto dbp = [] (const char* id, const char* nm, float lo, float hi, float def) { return std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, nm, NormalisableRange<float> (lo, hi, 0.01f), def, AudioParameterFloatAttributes().withLabel ("dB")); };
    p.push_back (dbp ("inGain", "Input gain", -24.f, 24.f, 0.f)); p.push_back (dbp ("outGain", "Output gain", -24.f, 24.f, 0.f));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "inPan", 1 }, "Input pan", NormalisableRange<float> (-1.f, 1.f, 0.001f), 0.f));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "outPan", 1 }, "Output pan", NormalisableRange<float> (-1.f, 1.f, 0.001f), 0.f));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "mix", 1 }, "Mix", NormalisableRange<float> (0.f, 1.f, 0.001f), 1.f));
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { "gmode", 1 }, "Input/output mode", StringArray { "Stereo", "L / R", "M / S" }, 0));
    p.push_back (dbp ("inGain2", "Input gain R/S", -24.f, 24.f, 0.f)); p.push_back (dbp ("outGain2", "Output gain R/S", -24.f, 24.f, 0.f));
    for (int b = 0; b < titsat::kMaxBands; ++b)
    {
        auto id = [b] (const char* n) { return ParameterID { bandId (b, n), 1 }; };
        const String nm = "Band " + String (b + 1) + " ";
        p.push_back (std::make_unique<AudioParameterBool> (id ("solo"), nm + "Solo", false));
        p.push_back (std::make_unique<AudioParameterBool> (id ("mute"), nm + "Mute", false));
        p.push_back (std::make_unique<AudioParameterChoice> (id ("mode"), nm + "Channel mode", StringArray { "Stereo", "L / R", "M / S" }, 0));
        p.push_back (std::make_unique<AudioParameterFloat> (id ("drivePan"), nm + "Drive pan", NormalisableRange<float> (-1.f, 1.f, 0.001f), 0.f));
        p.push_back (std::make_unique<AudioParameterFloat> (id ("pan"), nm + "Pan", NormalisableRange<float> (-1.f, 1.f, 0.001f), 0.f));
        // four channel sets per band: set 0 (left / stereo), 1 (right), 2 (mid), 3 (side)
        for (int k = 0; k < 4; ++k)
        {
            auto sid = [b, k] (const char* n) { return ParameterID { setId (b, k, n), 1 }; };
            const String sn = nm + String ("L R M S").substring (k * 2, k * 2 + 1) + " ";
            p.push_back (std::make_unique<AudioParameterBool> (sid ("on"), sn + "On", true));
            p.push_back (std::make_unique<AudioParameterChoice> (sid ("style"), sn + "Style", styles, titsat::kDefaultStyle));
            p.push_back (std::make_unique<AudioParameterFloat> (sid ("drive"), sn + "Drive", NormalisableRange<float> (0.f, 1.f, 0.001f), 0.5f));
            p.push_back (std::make_unique<AudioParameterFloat> (sid ("mix"), sn + "Mix", NormalisableRange<float> (0.f, 1.f, 0.001f), 1.f));
            p.push_back (std::make_unique<AudioParameterFloat> (sid ("fbAmt"), sn + "Feedback", NormalisableRange<float> (0.f, 1.f, 0.001f), 0.f));
            p.push_back (std::make_unique<AudioParameterFloat> (sid ("fbFreq"), sn + "Feedback freq", NormalisableRange<float> (20.f, 5000.f, 0.f, 0.4f), 200.f,
                AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (v, 2); }).withValueFromStringFunction ([] (const String& t) { return t.getFloatValue(); })));
            p.push_back (std::make_unique<AudioParameterFloat> (sid ("dyn"), sn + "Dynamics", NormalisableRange<float> (-1.f, 1.f, 0.001f), 0.f));
            for (auto* tn : { "bass", "mid", "treble", "presence" }) p.push_back (std::make_unique<AudioParameterFloat> (sid (tn), sn + String (tn), NormalisableRange<float> (-24.f, 24.f, 0.01f), 0.f, AudioParameterFloatAttributes().withLabel ("dB")));
            p.push_back (std::make_unique<AudioParameterFloat> (sid ("level"), sn + "Level", NormalisableRange<float> (-48.f, 36.f, 0.01f), 0.f, AudioParameterFloatAttributes().withLabel ("dB")));
        }
    }
    return { p.begin(), p.end() };
}

TitSatProcessor::TitSatProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true).withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "TITEXCITER", layout()) {}

// oversampling idx: 0 = off, 1..4 = 2x..16x. Nothing is allocated here: prepareToPlay made every object already.
void TitSatProcessor::applyOversampling (int idx, bool fromAudio)
{
    idx = juce::jlimit (0, 4, idx); osNow = idx; core = &cores[(size_t) idx];
    core->reset();
    if (idx > 0) { osM[idx - 1]->reset(); for (auto& ob : osB) ob[idx - 1]->reset(); }
    osLatency = idx > 0 ? juce::roundToInt (osM[idx - 1]->getLatencyInSamples()) : 0;
    linLatency = kLinDelay + kLinBlock + osLatency;
    dryDelay.reset(); dryDelay.setDelay ((float) linLatency);
    for (auto& cv : linConv) cv.reset();
    kernelsValid = false;
    if (fromAudio) reportLatency (linNow ? linLatency : osLatency); else setLatencySamples (linNow ? linLatency : osLatency);
}

void TitSatProcessor::prepareToPlay (double sr, int b)
{
    fs = sr; block = juce::jmax (64, b); sampleRateAtomic = sr;
    for (int i = 0; i < 5; ++i) cores[(size_t) i].prepare ((float) (fs * (double) (1 << i)));
    osDesign = titsat::makeDesigns (false);
    for (int i = 0; i < 4; ++i)
    {
        osM[i] = std::make_unique<titsat::Oversampler> (osDesign, i + 1, block);
        for (auto& ob : osB) ob[i] = std::make_unique<titsat::Oversampler> (osDesign, i + 1, block);
    }
    juce::dsp::ProcessSpec spec { fs, (juce::uint32) block, 2 };
    for (int j = 0; j < titsat::kMaxBands; ++j) { linConv[(size_t) j].reset(); bandBuf[(size_t) j].setSize (2, block, false, true, true); }
    xBuf.setSize (2, block, false, true, true); dryBuf.setSize (2, block, false, true, true); sumBuf.setSize (2, block, false, true, true);
    dryDelay.prepare (spec); agIn = agOut = 0.0; agGain = 1.f;
    linNow = apvts.getRawParameterValue ("linear")->load() > 0.5f;   // start in the state the host will ask for, so no latency change is needed while playing
    applyOversampling ((int) apvts.getRawParameterValue ("hq")->load(), false);
}

titsat::Params TitSatProcessor::currentParams (float) const
{
    auto g = [this] (const juce::String& id) { return apvts.getRawParameterValue (id)->load(); };
    titsat::Params p; p.nBands = (int) g ("bands");
    for (int i = 0; i < 5; ++i) { p.xover[(size_t) i] = g ("xover" + juce::String (i + 1)); p.slope[(size_t) i] = (int) g ("slope" + juce::String (i + 1)); }
    p.inGainDb = g ("inGain"); p.outGainDb = g ("outGain"); p.inPan = g ("inPan"); p.outPan = g ("outPan"); p.mix = g ("mix");
    p.gmode = (int) g ("gmode"); p.inGain2Db = g ("inGain2"); p.outGain2Db = g ("outGain2");
    for (int b = 0; b < titsat::kMaxBands; ++b)
    {
        auto& q = p.band[(size_t) b]; auto f = [&] (const char* n) { return g (bandId (b, n)); };
        q.solo = f ("solo") > 0.5f; q.mute = f ("mute") > 0.5f; q.mode = (int) f ("mode"); q.drivePan = f ("drivePan"); q.pan = f ("pan");
        for (int k = 0; k < 4; ++k)
        {
            auto& s = q.set[(size_t) k]; auto h = [&] (const char* n) { return g (setId (b, k, n)); };
            s.on = h ("on") > 0.5f; s.style = (int) h ("style"); s.drive = h ("drive"); s.mix = h ("mix"); s.fbAmt = h ("fbAmt"); s.fbFreq = h ("fbFreq"); s.dyn = h ("dyn");
            s.tone = { h ("bass"), h ("mid"), h ("treble"), h ("presence") }; s.levelDb = h ("level");
        }
    }
    return p;
}


// zero-phase low-pass with the magnitude of a Linkwitz-Riley split of the given slope (6/12/24/36/48 dB per octave): 1 / (1 + (f/fc)^n)
static void zeroPhaseLowpass (float fc, int slopeIdx, double fs, std::vector<float>& h)
{
    constexpr int order = 12, N = 1 << order; static const int nExp[5] = { 1, 2, 4, 6, 8 };
    static juce::dsp::FFT fft (order); static std::vector<std::complex<float>> spec, out;
    if (spec.empty()) { spec.resize ((size_t) N); out.resize ((size_t) N); }
    for (int k = 0; k <= N / 2; ++k)
    {
        const double f = (double) k * fs / (double) N, x = f / (double) juce::jmax (1.f, fc);
        const float m = (float) (1.0 / (1.0 + std::pow (x, (double) nExp[juce::jlimit (0, 4, slopeIdx)])));
        spec[(size_t) k] = { m, 0.f }; if (k > 0 && k < N / 2) spec[(size_t) (N - k)] = { m, 0.f };
    }
    fft.perform (spec.data(), out.data(), true);
    h.resize ((size_t) TitSatProcessor::kLinTaps); double sum = 0.0;
    for (int i = 0; i < TitSatProcessor::kLinTaps; ++i)
    {
        const int d = i - TitSatProcessor::kLinDelay; const float v = out[(size_t) ((d + N) % N)].real();
        const float w = 0.5f * (1.f + std::cos (juce::MathConstants<float>::pi * (float) d / (float) (TitSatProcessor::kLinDelay + 1)));
        h[(size_t) i] = v * w; sum += (double) h[(size_t) i];
    }
    if (std::abs (sum) > 1e-9) for (auto& v : h) v = (float) ((double) v / sum);   // unity gain at DC
}

// band kernels: band j = LP(j) - LP(j-1), the last band = delta - LP(last); the sum of all bands is a pure delay (flat)
void TitSatProcessor::updateKernels (const titsat::Params& p)
{
    std::array<float, 11> key {}; key[0] = (float) p.nBands; for (int i = 0; i < 5; ++i) { key[(size_t) (1 + i)] = p.xover[(size_t) i]; key[(size_t) (6 + i)] = (float) p.slope[(size_t) i]; }
    if (kernelsValid && key == kernelKey) return;
    if (kernelsValid && sinceDesign < 1024) return;   // while a crossover is dragged, design at most once per 1024 samples
    sinceDesign = 0; kernelKey = key; kernelsValid = true;
    const int nb = juce::jlimit (1, titsat::kMaxBands, p.nBands);
    std::vector<float>& prev = kTmp; static std::vector<float> lp, ir; bool first = true;
    lp.assign ((size_t) kLinTaps, 0.f); ir.assign ((size_t) kLinTaps, 0.f);
    for (int j = 0; j < nb; ++j)
    {
        if (j < nb - 1) zeroPhaseLowpass (p.xover[(size_t) j], p.slope[(size_t) j], fs, lp);
        else { std::fill (lp.begin(), lp.end(), 0.f); lp[(size_t) kLinDelay] = 1.f; }
        for (int i = 0; i < kLinTaps; ++i) ir[(size_t) i] = lp[(size_t) i] - (first ? 0.f : prev[(size_t) i]);
        linConv[(size_t) j].setKernel (ir.data());
        prev = lp; first = false;
    }
}

void TitSatProcessor::processLinear (juce::AudioBuffer<float>& b, int off, int n, int nc, const titsat::Params& p)
{
    const int nb = juce::jlimit (1, titsat::kMaxBands, p.nBands);
    sinceDesign = juce::jmin (sinceDesign + n, 1 << 20); updateKernels (p);
    for (int c = 0; c < 2; ++c) { const int sc = juce::jmin (c, nc - 1); xBuf.copyFrom (c, 0, b, sc, off, n); dryBuf.copyFrom (c, 0, b, sc, off, n); }
    // dry path delayed by the same latency as the wet path
    for (int c = 0; c < 2; ++c) { auto* d = dryBuf.getWritePointer (c); for (int i = 0; i < n; ++i) { dryDelay.pushSample (c, d[i]); d[i] = dryDelay.popSample (c); } }
    core->inStage (xBuf.getWritePointer (0), xBuf.getWritePointer (1), n);
    sumBuf.clear (0, n);
    for (int j = 0; j < nb; ++j)
    {
        auto& bb = bandBuf[(size_t) j];
        for (int c = 0; c < 2; ++c) bb.copyFrom (c, 0, xBuf, c, 0, n);
        linConv[(size_t) j].process (bb.getWritePointer (0), bb.getWritePointer (1), n);
        if (core->gatedNow[j]) { wasGated[(size_t) j] = true; continue; }   // muted / not soloed: no output, nothing to compute
        if (wasGated[(size_t) j]) { wasGated[(size_t) j] = false; if (osNow > 0) osB[j][osNow - 1]->reset(); }
        juce::dsp::AudioBlock<float> blk (bb.getArrayOfWritePointers(), 2, (size_t) n);
        if (osNow > 0)
        {
            auto& ob = *osB[j][osNow - 1];
            auto up = ob.processSamplesUp (blk);
            core->bandStage (j, up.getChannelPointer (0), up.getChannelPointer (1), (int) up.getNumSamples());
            ob.processSamplesDown (blk);
        }
        else core->bandStage (j, bb.getWritePointer (0), bb.getWritePointer (1), n);
        for (int c = 0; c < 2; ++c) sumBuf.addFrom (c, 0, bb, c, 0, n);
    }
    core->outStage (sumBuf.getWritePointer (0), sumBuf.getWritePointer (1), dryBuf.getReadPointer (0), dryBuf.getReadPointer (1), n);
    for (int c = 0; c < nc; ++c) b.copyFrom (c, off, sumBuf, c, 0, n);
}

void TitSatProcessor::processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals nd;
    const int n = b.getNumSamples(), nc = juce::jmin (2, b.getNumChannels()); if (nc < 1 || n < 1) return;
    const int hq = (int) apvts.getRawParameterValue ("hq")->load();
    if (hq != osNow) applyOversampling (hq, true);
    const auto params = currentParams (0.f);
    core->setParams (params);
    const bool lin = apvts.getRawParameterValue ("linear")->load() > 0.5f;
    if (lin != linNow) { linNow = lin; dryDelay.reset(); for (auto& cv : linConv) cv.reset(); kernelsValid = false; reportLatency (lin ? linLatency : osLatency); }
    auto feed = [&] (juce::AbstractFifo& f, std::vector<float>& bl, std::vector<float>& br)
    {
        int s1, z1, s2, z2; f.prepareToWrite (n, s1, z1, s2, z2); const float* L = b.getReadPointer (0); const float* R = b.getReadPointer (nc > 1 ? 1 : 0);
        for (int i = 0; i < z1; ++i) { bl[(size_t) (s1 + i)] = L[i]; br[(size_t) (s1 + i)] = R[i]; }
        for (int i = 0; i < z2; ++i) { bl[(size_t) (s2 + i)] = L[z1 + i]; br[(size_t) (s2 + i)] = R[z1 + i]; }
        f.finishedWrite (z1 + z2);
    };
    feed (preFifo, preBuf, preBufR);
    const bool ag = apvts.getRawParameterValue ("autogain")->load() > 0.5f;
    double pin = 0.0; if (ag) { for (int ch = 0; ch < nc; ++ch) { const auto* d = b.getReadPointer (ch); for (int i = 0; i < n; ++i) pin += (double) d[i] * d[i]; } pin /= (double) (n * nc); }
    if (lin) { for (int off = 0; off < n; off += block) processLinear (b, off, juce::jmin (block, n - off), nc, params); }
    else if (osNow > 0)
    {
        auto& ob = *osM[osNow - 1];
        juce::dsp::AudioBlock<float> whole (b.getArrayOfWritePointers(), (size_t) nc, (size_t) n);
        for (int off = 0; off < n; off += block)   // never more than the prepared block size at once (some hosts exceed it)
        {
            auto blk = whole.getSubBlock ((size_t) off, (size_t) juce::jmin (block, n - off));
            auto up = ob.processSamplesUp (blk);
            core->process (up.getChannelPointer (0), nc > 1 ? up.getChannelPointer (1) : nullptr, (int) up.getNumSamples());
            ob.processSamplesDown (blk);
        }
    }
    else core->process (b.getWritePointer (0), nc > 1 ? b.getWritePointer (1) : nullptr, n);
    if (ag)
    {
        // auto gain: keep the output as loud as the input (slow, ~0.5 s energy average; the OUTPUT knob stays on top of it)
        double pout = 0.0; for (int ch = 0; ch < nc; ++ch) { const auto* d = b.getReadPointer (ch); for (int i = 0; i < n; ++i) pout += (double) d[i] * d[i]; } pout /= (double) (n * nc);
        const double og = std::pow (10.0, params.outGainDb / 20.0); pout /= (og * og);
        const double k = 1.0 - std::exp (-(double) n / (fs * 0.5));
        if (pin > 1e-10) { agIn += k * (pin - agIn); agOut += k * (pout - agOut); }
        float target = agGain;
        if (agIn > 1e-10 && agOut > 1e-10) target = juce::jlimit (0.125f, 8.f, (float) std::sqrt (agIn / agOut));
        const float g0 = agGain; agGain = g0 + (target - g0) * (float) k * 4.f;
        for (int ch = 0; ch < nc; ++ch) { auto* d = b.getWritePointer (ch); for (int i = 0; i < n; ++i) d[i] *= g0 + (agGain - g0) * (float) (i + 1) / (float) n; }
    }
    else { agIn = agOut = 0.0; agGain = 1.f; }
    feed (postFifo, postBuf, postBufR);
}

// ---- band management (used by the editor): every band keeps its own controls, crossovers stay sorted
namespace
{
const char* kBandCtl[] = { "solo", "mute", "mode", "drivePan", "pan" };
const char* kSetCtl[] = { "on", "style", "drive", "mix", "fbAmt", "fbFreq", "dyn", "bass", "mid", "treble", "presence", "level" };
void setPlain (juce::AudioProcessorValueTreeState& s, const juce::String& id, float v) { if (auto* q = s.getParameter (id)) q->setValueNotifyingHost (q->convertTo0to1 (v)); }
float getPlain (juce::AudioProcessorValueTreeState& s, const juce::String& id) { return s.getRawParameterValue (id)->load(); }
}
void TitSatProcessor::copyBand (int from, int to)
{
    for (auto* c : kBandCtl) setPlain (apvts, bandId (to, c), getPlain (apvts, bandId (from, c)));
    for (int k = 0; k < 4; ++k) for (auto* c : kSetCtl) setPlain (apvts, setId (to, k, c), getPlain (apvts, setId (from, k, c)));
}
void TitSatProcessor::resetToDefault()
{
    for (auto* q : getParameters()) if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (q)) r->setValueNotifyingHost (r->getDefaultValue());
}
bool TitSatProcessor::isDefaultState() const
{
    for (auto* q : getParameters()) if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (q)) if (std::abs (r->getValue() - r->getDefaultValue()) > 1e-4f) return false;
    return true;
}
bool TitSatProcessor::addBandAt (float freq)
{
    const int nb = (int) getPlain (apvts, "bands"); if (nb >= titsat::kMaxBands) return false;
    int i = 0; while (i < nb - 1 && freq > getPlain (apvts, "xover" + juce::String (i + 1))) ++i;   // band i contains freq
    for (int k = nb - 1; k > i; --k) copyBand (k, k + 1);
    copyBand (i, i + 1);
    for (int k = nb - 1; k > i; --k) { setPlain (apvts, "xover" + juce::String (k + 1), getPlain (apvts, "xover" + juce::String (k))); setPlain (apvts, "slope" + juce::String (k + 1), getPlain (apvts, "slope" + juce::String (k))); }
    setPlain (apvts, "xover" + juce::String (i + 1), freq); setPlain (apvts, "slope" + juce::String (i + 1), getPlain (apvts, "slope" + juce::String (juce::jmin (i + 2, 5))));
    setPlain (apvts, "bands", (float) (nb + 1)); return true;
}
void TitSatProcessor::removeBand (int b)
{
    const int nb = (int) getPlain (apvts, "bands"); if (nb <= 1) return;   // the last band cannot be removed: it covers the whole spectrum
    for (int k = b; k < nb - 1; ++k) copyBand (k + 1, k);
    const int x = b < nb - 1 ? b : b - 1;   // crossover that disappears
    for (int k = x; k < nb - 2; ++k) { setPlain (apvts, "xover" + juce::String (k + 1), getPlain (apvts, "xover" + juce::String (k + 2))); setPlain (apvts, "slope" + juce::String (k + 1), getPlain (apvts, "slope" + juce::String (k + 2))); }
    setPlain (apvts, "bands", (float) (nb - 1));
}

// ---- presets ----
juce::File TitSatProcessor::settingsFile()
{ return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("TIT Audio").getChildFile ("TITEXCITER.settings"); }
juce::String TitSatProcessor::settingStr (const juce::String& key, const juce::String& def)
{
    auto f = settingsFile(); if (! f.existsAsFile()) return def;
    for (auto& l : juce::StringArray::fromLines (f.loadFileAsString()))
        if (l.upToFirstOccurrenceOf ("=", false, false).trim().equalsIgnoreCase (key)) return l.fromFirstOccurrenceOf ("=", false, false).trim();
    return def;
}
void TitSatProcessor::setSettingStr (const juce::String& key, const juce::String& v)
{
    auto f = settingsFile(); f.getParentDirectory().createDirectory();
    juce::StringArray out; bool done = false;
    if (f.existsAsFile()) for (auto& l : juce::StringArray::fromLines (f.loadFileAsString()))
    { if (l.upToFirstOccurrenceOf ("=", false, false).trim().equalsIgnoreCase (key)) { out.add (key + " = " + v); done = true; } else if (l.isNotEmpty()) out.add (l); }
    if (! done) out.add (key + " = " + v);
    f.replaceWithText (out.joinIntoString ("\n") + "\n");
}

juce::File TitSatProcessor::presetDir()
{ auto d = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("TIT Audio").getChildFile ("TITEXCITER presets"); d.createDirectory(); return d; }
juce::StringArray TitSatProcessor::listPresets()
{ juce::StringArray r; for (auto& f : presetDir().findChildFiles (juce::File::findFiles, false, "*.xml")) r.add (f.getFileNameWithoutExtension()); r.sort (true); return r; }
bool TitSatProcessor::savePreset (const juce::String& name)
{
    const auto nm = juce::File::createLegalFileName (name.trim()); if (nm.isEmpty()) return false;
    auto x = apvts.copyState().createXml(); if (x == nullptr) return false;
    return presetDir().getChildFile (nm + ".xml").replaceWithText (x->toString());
}
bool TitSatProcessor::loadPreset (const juce::String& name)
{
    auto f = presetDir().getChildFile (juce::File::createLegalFileName (name) + ".xml"); if (! f.existsAsFile()) return false;
    if (auto x = juce::XmlDocument::parse (f)) { if (! x->hasTagName (apvts.state.getType())) return false; apvts.replaceState (juce::ValueTree::fromXml (*x)); return true; }
    return false;
}
bool TitSatProcessor::deletePreset (const juce::String& name) { return presetDir().getChildFile (juce::File::createLegalFileName (name) + ".xml").deleteFile(); }

// ---- A/B: two full states; the one not in use is kept aside
void TitSatProcessor::selectAB (int i)
{
    if (! abInit) { abSlot[0] = abSlot[1] = apvts.copyState(); abInit = true; }
    if (i == abIndex) return;
    abSlot[abIndex] = apvts.copyState(); abIndex = i; apvts.replaceState (abSlot[abIndex].createCopy());
}
void TitSatProcessor::copyToOther()
{
    if (! abInit) { abSlot[0] = abSlot[1] = apvts.copyState(); abInit = true; }
    abSlot[1 - abIndex] = apvts.copyState();
}

juce::AudioProcessorEditor* TitSatProcessor::createEditor() { return new TitSatEditor (*this); }
void TitSatProcessor::getStateInformation (juce::MemoryBlock& d) { if (auto x = apvts.copyState().createXml()) copyXmlToBinary (*x, d); }
void TitSatProcessor::setStateInformation (const void* d, int s) { if (auto x = getXmlFromBinary (d, s)) apvts.replaceState (juce::ValueTree::fromXml (*x)); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new TitSatProcessor(); }
