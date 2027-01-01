#include "PluginEditor.h"

void TitSatEditor::addKnob (Knob& k, const juce::String& id, const char* text)
{
    k.s.setSliderStyle (juce::Slider::RotaryVerticalDrag); k.s.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 70, 16); addAndMakeVisible (k.s);
    k.l.setText (text, juce::dontSendNotification); k.l.setJustificationType (juce::Justification::centred); addAndMakeVisible (k.l);
    k.a = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, id, k.s);
}

void TitSatEditor::selectBand (int b)
{
    sel = b;
    auto id = [b] (const char* n) { return TitSatProcessor::bandId (b, n); };
    for (Knob* k : { &drive, &mix, &fbAmt, &fbFreq, &dyn, &toneAmt, &level, &pan }) k->a.reset();
    styleA.reset(); toneA.reset(); onA.reset();
    addKnob (drive, id ("drive"), "DRIVE"); addKnob (mix, id ("mix"), "MIX"); addKnob (fbAmt, id ("fbAmt"), "FEEDBACK"); addKnob (fbFreq, id ("fbFreq"), "FB FREQ");
    addKnob (dyn, id ("dyn"), "DYNAMICS"); addKnob (toneAmt, id ("toneAmt"), "TONE"); addKnob (level, id ("level"), "LEVEL"); addKnob (pan, id ("pan"), "PAN");
    styleA = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (proc.apvts, id ("style"), style);
    toneA = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (proc.apvts, id ("toneType"), toneType);
    onA = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, id ("on"), on);
    for (size_t i = 0; i < bandBtns.size(); ++i) bandBtns[i]->setToggleState ((int) i == b, juce::dontSendNotification);
}

TitSatEditor::TitSatEditor (TitSatProcessor& p) : juce::AudioProcessorEditor (&p), proc (p)
{
    for (int i = 0; i < titsat::kMaxBands; ++i)
    {
        auto b = std::make_unique<juce::TextButton> (juce::String (i + 1)); b->setClickingTogglesState (false); b->onClick = [this, i] { selectBand (i); };
        addAndMakeVisible (*b); bandBtns.push_back (b.get()); bandBtnStore.push_back (std::move (b));
    }
    for (int i = 0; i < titsat::kNumStyles; ++i) style.addItem (titsat::styleTable()[i].name, i + 1);
    toneType.addItemList ({ "Bass", "Mid", "Treble", "Presence" }, 1); slope.addItemList ({ "6 dB/oct", "12 dB/oct", "24 dB/oct", "48 dB/oct" }, 1); hq.addItemList ({ "Off", "Good (8x)", "Superb (32x)" }, 1);
    bandsBox.addItemList ({ "1 band", "2 bands", "3 bands", "4 bands", "5 bands", "6 bands" }, 1);
    for (auto* c : { &style, &toneType, &slope, &hq, &bandsBox }) addAndMakeVisible (c);
    ms.setClickingTogglesState (true); on.setClickingTogglesState (true); addAndMakeVisible (ms); addAndMakeVisible (on);
    slopeA = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (p.apvts, "slope", slope);
    hqA = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (p.apvts, "hq", hq);
    msA = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (p.apvts, "ms", ms);
    bandsBox.onChange = [this] { if (auto* q = proc.apvts.getParameter ("bands")) q->setValueNotifyingHost (q->convertTo0to1 ((float) bandsBox.getSelectedId())); };
    bandsBox.setSelectedId ((int) p.apvts.getRawParameterValue ("bands")->load(), juce::dontSendNotification);
    addKnob (outGain, "outGain", "OUTPUT");
    const char* xl[5] = { "X1", "X2", "X3", "X4", "X5" }; Knob* xs[5] = { &x1, &x2, &x3, &x4, &x5 };
    for (int i = 0; i < 5; ++i) addKnob (*xs[i], "xover" + juce::String (i + 1), xl[i]);
    selectBand (0);
    setResizable (true, true); setResizeLimits (700, 380, 1600, 900); setSize (900, 460);
}

void TitSatEditor::paint (juce::Graphics& g) { g.fillAll (juce::Colour (0xff15151c)); g.setColour (juce::Colours::white); g.setFont (18.f); g.drawText ("TIT SAT", 12, 6, 200, 24, juce::Justification::left); }

void TitSatEditor::resized()
{
    auto r = getLocalBounds().reduced (10); r.removeFromTop (30);
    auto top = r.removeFromTop (28); const int bw = 36;
    for (auto* b : bandBtns) b->setBounds (top.removeFromLeft (bw).reduced (2));
    top.removeFromLeft (10); bandsBox.setBounds (top.removeFromLeft (90)); top.removeFromLeft (6); style.setBounds (top.removeFromLeft (170)); top.removeFromLeft (6); on.setBounds (top.removeFromLeft (50));
    top.removeFromLeft (6); toneType.setBounds (top.removeFromLeft (90));
    auto row = [&] (std::vector<Knob*> ks, juce::Rectangle<int> area) { const int w = area.getWidth() / (int) ks.size(); for (auto* k : ks) { auto c = area.removeFromLeft (w); k->l.setBounds (c.removeFromTop (16)); k->s.setBounds (c); } };
    auto a = r.removeFromTop (r.getHeight() / 2); row ({ &drive, &mix, &fbAmt, &fbFreq, &dyn, &toneAmt, &level, &pan }, a);
    auto bar = r.removeFromTop (28); slope.setBounds (bar.removeFromLeft (110)); bar.removeFromLeft (6); hq.setBounds (bar.removeFromLeft (120)); bar.removeFromLeft (6); ms.setBounds (bar.removeFromLeft (60));
    row ({ &x1, &x2, &x3, &x4, &x5, &outGain }, r);
}
