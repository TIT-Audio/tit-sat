#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include "TitSatCore.h"
#include "LinConv.h"
#include "Oversampler.h"
#include "TitSpectrum.h"

class TitSatProcessor : public juce::AudioProcessor, private juce::AsyncUpdater
{
public:
    TitSatProcessor();
    void prepareToPlay (double sr, int block) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& l) const override
    { return l.getMainOutputChannelSet() == l.getMainInputChannelSet() && (l.getMainOutputChannelSet() == juce::AudioChannelSet::stereo() || l.getMainOutputChannelSet() == juce::AudioChannelSet::mono()); }
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "TIT EXCITER"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    juce::AudioProcessorValueTreeState apvts;
    static juce::AudioProcessorValueTreeState::ParameterLayout layout();
    // presets (xml files in the user data folder) and A/B comparison
    static juce::File presetDir(); static juce::StringArray listPresets();
    bool savePreset (const juce::String& name); bool loadPreset (const juce::String& name); static bool deletePreset (const juce::String& name);
    void selectAB (int i); void copyToOther(); int currentAB() const { return abIndex; }
    void resetToDefault();   // the built-in "Default" preset: every parameter back to its starting value
    bool isDefaultState() const;
    bool addBandAt (float freq); void removeBand (int b); void copyBand (int from, int to);
    static juce::String bandId (int band, const char* name) { return "b" + juce::String (band + 1) + "_" + name; }
    // parameter of a channel set (0 = left/stereo, 1 = right, 2 = mid, 3 = side)
    static juce::String setId (int band, int set, const char* name) { return set == 0 ? bandId (band, name) : "b" + juce::String (band + 1) + "_" + "_RMS"[set] + "_" + name; }
    // global settings (text file "key = value") and analyzer feeds (audio -> interface)
    static juce::File settingsFile();
    static juce::String settingStr (const juce::String& key, const juce::String& def);
    static void setSettingStr (const juce::String& key, const juce::String& v);
    static int settingInt (const juce::String& key, int def) { return settingStr (key, juce::String (def)).getIntValue(); }
    static void setSettingInt (const juce::String& key, int v) { setSettingStr (key, juce::String (v)); }
    std::atomic<double> sampleRateAtomic { 48000.0 };
    juce::AbstractFifo preFifo { 65536 }, postFifo { 65536 };
    std::vector<float> preBuf = std::vector<float> (65536), preBufR = std::vector<float> (65536), postBuf = std::vector<float> (65536), postBufR = std::vector<float> (65536);
    // latency is reported to the host from the message thread only (changing it from the audio thread can make a host restart the plugin in a loop)
    void handleAsyncUpdate() override { const int l = pendingLatency.exchange (-1); if (l >= 0 && l != getLatencySamples()) setLatencySamples (l); }
    void reportLatency (int l) { pendingLatency.store (l); triggerAsyncUpdate(); }
    std::atomic<int> pendingLatency { -1 };
    static constexpr int kLinTaps = 2049, kLinDelay = 1024, kLinBlock = 256;
private:
    titsat::Params currentParams (float fsCore) const;
    void applyOversampling (int idx, bool fromAudio);
    int abIndex = 0; juce::ValueTree abSlot[2]; bool abInit = false;
    double fs = 48000.0; int block = 512, osNow = -1;
    // oversampling (Off, 2x, 4x, 8x, 16x): everything is allocated in prepareToPlay, changing it only switches objects
    std::array<titsat::Core, 5> cores;
    titsat::Core* core = &cores[0];
    std::array<titsat::HalfBandDesign, 4> osDesign;
    std::unique_ptr<titsat::Oversampler> osM[4]; std::array<bool, titsat::kMaxBands> wasGated {};
    // linear-phase mode: FIR band splitting at the base rate, every band oversampled on its own
    void setupLinear();
    void updateKernels (const titsat::Params& p);
    void processLinear (juce::AudioBuffer<float>& b, int off, int n, int nc, const titsat::Params& p);
    std::array<titsat::LinConv, titsat::kMaxBands> linConv;
    int sinceDesign = 1 << 20; std::vector<std::complex<float>> dsA, dsB; std::vector<float> kTmp;
    std::unique_ptr<titsat::Oversampler> osB[titsat::kMaxBands][4];
    std::array<juce::AudioBuffer<float>, titsat::kMaxBands> bandBuf;
    juce::AudioBuffer<float> xBuf, dryBuf, sumBuf;
    juce::dsp::DelayLine<float, juce::dsp::DelayLineInterpolationTypes::None> dryDelay { 1 << 16 };
    double agIn = 0.0, agOut = 0.0; float agGain = 1.f;   // auto gain: slow energy of input / output and the applied gain
    std::array<float, 11> kernelKey {}; bool linNow = false; int linLatency = 0, osLatency = 0; bool kernelsValid = false;
};
