#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include "TitSatCore.h"

class TitSatProcessor : public juce::AudioProcessor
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
    const juce::String getName() const override { return "TIT SAT"; }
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
    bool addBandAt (float freq); void removeBand (int b); void copyBand (int from, int to);
    static juce::String bandId (int band, const char* name) { return "b" + juce::String (band + 1) + "_" + name; }
private:
    titsat::Params currentParams (float fsCore) const;
    void setupOversampling (int hq);
    int abIndex = 0; juce::ValueTree abSlot[2]; bool abInit = false;
    double fs = 48000.0; int block = 512, hqNow = -1;
    titsat::Core core;
    std::unique_ptr<juce::dsp::Oversampling<float>> os;
};
