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
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { "hq", 1 }, "High quality", StringArray { "Off", "Good (8x)", "Superb (32x)" }, 0));
    p.push_back (std::make_unique<AudioParameterBool> (ParameterID { "ms", 1 }, "Mid/Side", false));
    auto dbp = [] (const char* id, const char* nm, float lo, float hi, float def) { return std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, nm, NormalisableRange<float> (lo, hi, 0.01f), def, AudioParameterFloatAttributes().withLabel ("dB")); };
    p.push_back (dbp ("inGain", "Input gain", -24.f, 24.f, 0.f)); p.push_back (dbp ("outGain", "Output gain", -24.f, 24.f, -1.f));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "inPan", 1 }, "Input pan", NormalisableRange<float> (-1.f, 1.f, 0.001f), 0.f));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "outPan", 1 }, "Output pan", NormalisableRange<float> (-1.f, 1.f, 0.001f), 0.f));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "mix", 1 }, "Mix", NormalisableRange<float> (0.f, 1.f, 0.001f), 1.f));
    for (int b = 0; b < titsat::kMaxBands; ++b)
    {
        auto id = [b] (const char* n) { return ParameterID { bandId (b, n), 1 }; };
        const String nm = "Band " + String (b + 1) + " ";
        p.push_back (std::make_unique<AudioParameterBool> (id ("on"), nm + "On", true));
        p.push_back (std::make_unique<AudioParameterBool> (id ("solo"), nm + "Solo", false));
        p.push_back (std::make_unique<AudioParameterBool> (id ("mute"), nm + "Mute", false));
        p.push_back (std::make_unique<AudioParameterChoice> (id ("style"), nm + "Style", styles, titsat::kDefaultStyle));
        p.push_back (std::make_unique<AudioParameterFloat> (id ("drive"), nm + "Drive", NormalisableRange<float> (0.f, 1.f, 0.001f), 0.5f));
        p.push_back (std::make_unique<AudioParameterFloat> (id ("drivePan"), nm + "Drive pan", NormalisableRange<float> (-1.f, 1.f, 0.001f), 0.f));
        p.push_back (std::make_unique<AudioParameterFloat> (id ("mix"), nm + "Mix", NormalisableRange<float> (0.f, 1.f, 0.001f), 1.f));
        p.push_back (std::make_unique<AudioParameterFloat> (id ("fbAmt"), nm + "Feedback", NormalisableRange<float> (0.f, 1.f, 0.001f), 0.f));
        p.push_back (std::make_unique<AudioParameterFloat> (id ("fbFreq"), nm + "Feedback freq", NormalisableRange<float> (20.f, 5000.f, 0.f, 0.4f), 200.f));
        p.push_back (std::make_unique<AudioParameterFloat> (id ("dyn"), nm + "Dynamics", NormalisableRange<float> (-1.f, 1.f, 0.001f), 0.f));
        p.push_back (dbp (bandId (b, "bass").toRawUTF8(), (nm + "Bass").toRawUTF8(), -24.f, 24.f, 0.f));
        p.push_back (dbp (bandId (b, "mid").toRawUTF8(), (nm + "Mid").toRawUTF8(), -24.f, 24.f, 0.f));
        p.push_back (dbp (bandId (b, "treble").toRawUTF8(), (nm + "Treble").toRawUTF8(), -24.f, 24.f, 0.f));
        p.push_back (dbp (bandId (b, "presence").toRawUTF8(), (nm + "Presence").toRawUTF8(), -24.f, 24.f, 0.f));
        p.push_back (dbp (bandId (b, "level").toRawUTF8(), (nm + "Level").toRawUTF8(), -48.f, 36.f, 0.f));
        p.push_back (std::make_unique<AudioParameterFloat> (id ("pan"), nm + "Pan", NormalisableRange<float> (-1.f, 1.f, 0.001f), 0.f));
    }
    return { p.begin(), p.end() };
}

TitSatProcessor::TitSatProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true).withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "TITSAT", layout()) {}

void TitSatProcessor::setupOversampling (int hq)
{
    hqNow = hq; const int stages = hq == 1 ? 3 : hq == 2 ? 5 : 0;   // 8x, 32x
    os.reset();
    if (stages > 0)
    {
        os = std::make_unique<juce::dsp::Oversampling<float>> (2, stages, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, false);
        os->initProcessing ((size_t) block); setLatencySamples ((int) std::lround (os->getLatencyInSamples()));
    }
    else setLatencySamples (0);
    core.prepare ((float) (fs * (stages > 0 ? (double) (1 << stages) : 1.0)));
}

void TitSatProcessor::prepareToPlay (double sr, int b) { fs = sr; block = b; setupOversampling (hqNow < 0 ? 0 : hqNow); }

titsat::Params TitSatProcessor::currentParams (float) const
{
    auto g = [this] (const juce::String& id) { return apvts.getRawParameterValue (id)->load(); };
    titsat::Params p; p.nBands = (int) g ("bands");
    for (int i = 0; i < 5; ++i) { p.xover[(size_t) i] = g ("xover" + juce::String (i + 1)); p.slope[(size_t) i] = (int) g ("slope" + juce::String (i + 1)); }
    p.ms = g ("ms") > 0.5f; p.inGainDb = g ("inGain"); p.outGainDb = g ("outGain"); p.inPan = g ("inPan"); p.outPan = g ("outPan"); p.mix = g ("mix");
    for (int b = 0; b < titsat::kMaxBands; ++b)
    {
        auto& q = p.band[(size_t) b]; auto f = [&] (const char* n) { return g (bandId (b, n)); };
        q.on = f ("on") > 0.5f; q.solo = f ("solo") > 0.5f; q.mute = f ("mute") > 0.5f; q.style = (int) f ("style"); q.drive = f ("drive"); q.drivePan = f ("drivePan");
        q.mix = f ("mix"); q.fbAmt = f ("fbAmt"); q.fbFreq = f ("fbFreq"); q.dyn = f ("dyn");
        q.tone = { f ("bass"), f ("mid"), f ("treble"), f ("presence") }; q.levelDb = f ("level"); q.pan = f ("pan");
    }
    return p;
}

void TitSatProcessor::processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals nd;
    const int n = b.getNumSamples(), nc = juce::jmin (2, b.getNumChannels()); if (nc < 1 || n < 1) return;
    const int hq = (int) apvts.getRawParameterValue ("hq")->load();
    if (hq != hqNow) setupOversampling (hq);
    core.setParams (currentParams (0.f));
    if (os != nullptr)
    {
        juce::dsp::AudioBlock<float> blk (b.getArrayOfWritePointers(), (size_t) nc, (size_t) n);
        auto up = os->processSamplesUp (blk);
        core.process (up.getChannelPointer (0), nc > 1 ? up.getChannelPointer (1) : nullptr, (int) up.getNumSamples());
        os->processSamplesDown (blk);
    }
    else core.process (b.getWritePointer (0), nc > 1 ? b.getWritePointer (1) : nullptr, n);
}

// ---- band management (used by the editor): every band keeps its own controls, crossovers stay sorted
namespace
{
const char* kBandCtl[] = { "on", "solo", "mute", "style", "drive", "drivePan", "mix", "fbAmt", "fbFreq", "dyn", "bass", "mid", "treble", "presence", "level", "pan" };
void setPlain (juce::AudioProcessorValueTreeState& s, const juce::String& id, float v) { if (auto* q = s.getParameter (id)) q->setValueNotifyingHost (q->convertTo0to1 (v)); }
float getPlain (juce::AudioProcessorValueTreeState& s, const juce::String& id) { return s.getRawParameterValue (id)->load(); }
}
void TitSatProcessor::copyBand (int from, int to)
{
    for (auto* c : kBandCtl) setPlain (apvts, bandId (to, c), getPlain (apvts, bandId (from, c)));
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
juce::File TitSatProcessor::presetDir()
{ auto d = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("TIT Audio").getChildFile ("TITSAT presets"); d.createDirectory(); return d; }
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
