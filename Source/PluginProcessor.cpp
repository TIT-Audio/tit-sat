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
        p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "xover" + String (i + 1), 1 }, "Crossover " + String (i + 1), NormalisableRange<float> (20.f, 20000.f, 0.f, 0.3f), defX[i],
                     AudioParameterFloatAttributes().withLabel ("Hz")));
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { "slope", 1 }, "Crossover slope", StringArray { "6 dB/oct", "12 dB/oct", "24 dB/oct", "48 dB/oct" }, 2));
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { "hq", 1 }, "High quality", StringArray { "Off", "Good (8x)", "Superb (32x)" }, 0));
    p.push_back (std::make_unique<AudioParameterBool> (ParameterID { "ms", 1 }, "Mid/Side", false));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "outGain", 1 }, "Output", NormalisableRange<float> (-24.f, 24.f, 0.01f), 0.f, AudioParameterFloatAttributes().withLabel ("dB")));
    for (int b = 0; b < titsat::kMaxBands; ++b)
    {
        auto id = [b] (const char* n) { return ParameterID { bandId (b, n), 1 }; };
        const String nm = "Band " + String (b + 1) + " ";
        p.push_back (std::make_unique<AudioParameterBool> (id ("on"), nm + "On", true));
        p.push_back (std::make_unique<AudioParameterChoice> (id ("style"), nm + "Style", styles, 2));
        p.push_back (std::make_unique<AudioParameterFloat> (id ("drive"), nm + "Drive", NormalisableRange<float> (0.f, 1.f, 0.001f), 0.5f));
        p.push_back (std::make_unique<AudioParameterFloat> (id ("mix"), nm + "Mix", NormalisableRange<float> (0.f, 1.f, 0.001f), 1.f));
        p.push_back (std::make_unique<AudioParameterFloat> (id ("fbAmt"), nm + "Feedback", NormalisableRange<float> (0.f, 1.f, 0.001f), 0.f));
        p.push_back (std::make_unique<AudioParameterFloat> (id ("fbFreq"), nm + "Feedback freq", NormalisableRange<float> (20.f, 5000.f, 0.f, 0.4f), 200.f));
        p.push_back (std::make_unique<AudioParameterFloat> (id ("dyn"), nm + "Dynamics", NormalisableRange<float> (-1.f, 1.f, 0.001f), 0.f));
        p.push_back (std::make_unique<AudioParameterChoice> (id ("toneType"), nm + "Tone type", StringArray { "Bass", "Mid", "Treble", "Presence" }, 0));
        p.push_back (std::make_unique<AudioParameterFloat> (id ("toneAmt"), nm + "Tone", NormalisableRange<float> (-1.f, 1.f, 0.001f), 0.f));
        p.push_back (std::make_unique<AudioParameterFloat> (id ("level"), nm + "Level", NormalisableRange<float> (-48.f, 36.f, 0.01f), 0.f, AudioParameterFloatAttributes().withLabel ("dB")));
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
    titsat::Params p; p.nBands = (int) g ("bands"); for (int i = 0; i < 5; ++i) p.xover[(size_t) i] = g ("xover" + juce::String (i + 1));
    p.slope = (int) g ("slope"); p.ms = g ("ms") > 0.5f;
    for (int b = 0; b < titsat::kMaxBands; ++b)
    {
        auto& q = p.band[(size_t) b]; auto f = [&] (const char* n) { return g (bandId (b, n)); };
        q.on = f ("on") > 0.5f; q.style = (int) f ("style"); q.drive = f ("drive"); q.mix = f ("mix"); q.fbAmt = f ("fbAmt"); q.fbFreq = f ("fbFreq"); q.dyn = f ("dyn");
        q.toneType = (int) f ("toneType"); q.toneAmt = f ("toneAmt"); q.levelDb = f ("level"); q.pan = f ("pan");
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
    const float og = juce::Decibels::decibelsToGain (apvts.getRawParameterValue ("outGain")->load());
    if (os != nullptr)
    {
        juce::dsp::AudioBlock<float> blk (b.getArrayOfWritePointers(), (size_t) nc, (size_t) n);
        auto up = os->processSamplesUp (blk);
        core.process (up.getChannelPointer (0), nc > 1 ? up.getChannelPointer (1) : nullptr, (int) up.getNumSamples());
        os->processSamplesDown (blk);
    }
    else core.process (b.getWritePointer (0), nc > 1 ? b.getWritePointer (1) : nullptr, n);
    b.applyGain (og);
}

juce::AudioProcessorEditor* TitSatProcessor::createEditor() { return new TitSatEditor (*this); }
void TitSatProcessor::getStateInformation (juce::MemoryBlock& d) { if (auto x = apvts.copyState().createXml()) copyXmlToBinary (*x, d); }
void TitSatProcessor::setStateInformation (const void* d, int s) { if (auto x = getXmlFromBinary (d, s)) apvts.replaceState (juce::ValueTree::fromXml (*x)); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new TitSatProcessor(); }
