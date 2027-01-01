#pragma once
#include "PluginProcessor.h"

// house look: pink ring knobs on dark bodies, like the rest of the TIT plugins
class TitSatLook : public juce::LookAndFeel_V4
{
public:
    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider&) override
    {
        auto b = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (3.f);
        const float d = juce::jmin (b.getWidth(), b.getHeight()); b = b.withSizeKeepingCentre (d, d);
        const float cx = b.getCentreX(), cy = b.getCentreY(), r = d * 0.5f, th = juce::jmax (4.f, d * 0.09f), ar = r - th * 0.5f, ang = a0 + pos * (a1 - a0);
        juce::Path track; track.addCentredArc (cx, cy, ar, ar, 0.f, a0, a1, true);
        g.setColour (juce::Colour (0x552c2c38)); g.strokePath (track, juce::PathStrokeType (th, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        juce::Path val; val.addCentredArc (cx, cy, ar, ar, 0.f, a0, ang, true);
        g.setColour (juce::Colour (0xffff2fb0)); g.strokePath (val, juce::PathStrokeType (th, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        const float br = ar - th - 2.f;
        g.setColour (juce::Colour (0xcc1b1b24)); g.fillEllipse (cx - br, cy - br, br * 2.f, br * 2.f);
        g.setColour (juce::Colour (0x77ffffff)); g.drawEllipse (cx - br, cy - br, br * 2.f, br * 2.f, 1.2f);
        juce::Path p; p.addRoundedRectangle (-1.8f, -br + 2.f, 3.6f, br * 0.5f, 1.8f);
        g.setColour (juce::Colours::white); g.fillPath (p, juce::AffineTransform::rotation (ang).translated (cx, cy));
    }
    void drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float, float, juce::Slider::SliderStyle, juce::Slider&) override
    {
        const float cx = (float) x + (float) w * 0.5f;
        g.setColour (juce::Colour (0xff0d0d12)); g.fillRoundedRectangle (cx - 2.f, (float) y, 4.f, (float) h, 2.f);
        g.setColour (juce::Colour (0xffff2fb0)); g.fillRoundedRectangle (cx - 2.f, juce::jmin (pos, (float) y + (float) h * 0.5f), 4.f, std::abs (pos - ((float) y + (float) h * 0.5f)), 2.f);
        g.setColour (juce::Colour (0xffd8d8e0)); g.fillRoundedRectangle (cx - 9.f, pos - 4.f, 18.f, 8.f, 3.f);
    }
    void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down) override
    {
        auto r = b.getLocalBounds().toFloat().reduced (1.f); const bool on = b.getToggleState();
        g.setColour (on ? juce::Colour (0xffff2fb0) : juce::Colour (0xcc1b1b24)); g.fillRoundedRectangle (r, 5.f);
        g.setColour (on ? juce::Colour (0xffff7ac0) : juce::Colour (down ? 0xffffffff : over ? 0xaaffffff : 0x66ffffff)); g.drawRoundedRectangle (r.reduced (0.5f), 5.f, 1.2f);
    }
};

class TitSatEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit TitSatEditor (TitSatProcessor&);
    ~TitSatEditor() override { setLookAndFeel (nullptr); }
    void paint (juce::Graphics&) override;
    void resized() override;
private:
    struct Content : juce::Component { std::function<void (juce::Graphics&)> onPaint; void paint (juce::Graphics& g) override { if (onPaint) onPaint (g); } } content;
    juce::Image bg, bgScaled; juce::Rectangle<int> strip, bar; void paintContent (juce::Graphics&);
    titspec::StereoSpectrum specPre, specPost; double specSr = 0; bool fftMode = true; int analyzerMode = 3;   // 0 off, 1 in, 2 out, 3 in+out
    void showOptions();
    juce::TextButton optBtn { "OPTIONS" };
    juce::TextButton aBtn { "A" }, bBtn { "B" }, copyBtn { "COPY" }, presetBtn { "PRESET" }; juce::String presetName;
    void showPresetMenu(); void syncAB();
    void timerCallback() override;

    // spectrum display: bands, crossovers (drag to move, click the icon for the slope), level handles, solo / mute
    struct Display : juce::Component
    {
        explicit Display (TitSatEditor& o) : ed (o) {}
        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
        void mouseDoubleClick (const juce::MouseEvent&) override;
        TitSatEditor& ed;
        enum Kind { None, Cross, Level };
        Kind drag = None; int dragIdx = 0; bool iconPress = false, moved = false;
        float fToX (float f) const { return (float) getWidth() * (std::log10 (f) - 1.30103f) / 3.f; }
        float xToF (float x) const { return std::pow (10.f, 1.30103f + 3.f * x / (float) getWidth()); }
        float dbToY (float db) const { return 24.f + (1.f - (db + 48.f) / 84.f) * ((float) getHeight() - 48.f); }
        float yToDb (float y) const { return juce::jlimit (-48.f, 36.f, (1.f - (y - 24.f) / ((float) getHeight() - 48.f)) * 84.f - 48.f); }
        int bandAt (float x) const;
        juce::Rectangle<float> levelHandle (int b) const;
        juce::Rectangle<float> slopeIcon (int x) const;
        juce::Rectangle<float> soloBtn (int x) const, muteBtn (int x) const;
        float xoverX (int i) const { return fToX (ed.param ("xover" + juce::String (i + 1))); }
    } display { *this };

    struct Knob { juce::Slider s; juce::Label l; std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> a; };
    void addKnob (Knob&, const juce::String& id, const char* text, bool rotary = true);
    void selectBand (int b);
    void showStyleMenu();
    float param (const juce::String& id) const { return proc.apvts.getRawParameterValue (id)->load(); }
    void setParam (const juce::String& id, float v) { if (auto* q = proc.apvts.getParameter (id)) q->setValueNotifyingHost (q->convertTo0to1 (v)); }

    TitSatProcessor& proc; TitSatLook laf;
    int sel = 0, curSet = 0, curGmode = -1;   // curSet: channel set being edited (0 L/stereo, 1 R, 2 M, 3 S)
    juce::TextButton tabA { "L" }, tabB { "R" }, gmodeBtn { "IO: ST" };
    int setFor (int tab) const;   // the set index of tab 0/1 for the band's current mode
    void bindGlobal();
    juce::TextButton chanBtn, styleBtn, onBtn { "ON" }, removeBtn { "X" }, hqBtn, msBtn { "M/S" }, linBtn { "LINEAR PHASE" }, agBtn { "AUTO GAIN" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> onA, msA, linA, agA;
    Knob drivePan, pan, drive, mix, fbAmt, fbFreq, dyn, level, inGain, outGain, inPan, outPan, gmix;
    Knob bass, mid, treble, presence;
};
