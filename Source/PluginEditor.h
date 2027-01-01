#pragma once
#include "PluginProcessor.h"

// Temporary interface (plain controls) until the final layout is copied from the screen recording.
class TitSatEditor : public juce::AudioProcessorEditor
{
public:
    explicit TitSatEditor (TitSatProcessor&);
    void paint (juce::Graphics&) override;
    void resized() override;
private:
    struct Knob { juce::Slider s; juce::Label l; std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> a; };
    void addKnob (Knob&, const juce::String& id, const char* text);
    void selectBand (int b);
    TitSatProcessor& proc;
    int sel = 0;
    juce::ComboBox style, toneType, slope, hq; juce::TextButton ms { "M/S" }, on { "ON" };
    juce::ComboBox bandsBox;
    std::vector<juce::TextButton*> bandBtns; std::vector<std::unique_ptr<juce::TextButton>> bandBtnStore;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> styleA, toneA, slopeA, hqA;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> msA, onA;
    Knob drive, mix, fbAmt, fbFreq, dyn, toneAmt, level, pan, outGain, x1, x2, x3, x4, x5;
    std::unique_ptr<juce::ParameterAttachment> bandsA;
};
