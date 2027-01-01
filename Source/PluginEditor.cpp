#include "PluginEditor.h"

// ------------------------------------------------------------------ display
int TitSatEditor::Display::bandAt (float x) const
{
    const int nb = (int) ed.param ("bands"); int i = 0;
    while (i < nb - 1 && x > xoverX (i)) ++i;
    return i;
}
juce::Rectangle<float> TitSatEditor::Display::levelHandle (int b) const
{
    const int nb = (int) ed.param ("bands");
    const float x0 = b == 0 ? 0.f : xoverX (b - 1), x1 = b == nb - 1 ? (float) getWidth() : xoverX (b);
    const float cx = 0.5f * (x0 + x1), y = dbToY (ed.param (TitSatProcessor::bandId (b, "level")));
    return { cx - 16.f, y - 5.f, 32.f, 10.f };
}
juce::Rectangle<float> TitSatEditor::Display::slopeIcon (int x) const { return { (float) x - 10.f, (float) getHeight() * 0.42f - 8.f, 20.f, 16.f }; }
juce::Rectangle<float> TitSatEditor::Display::soloBtn (int x) const { return { (float) x + 3.f, 4.f, 14.f, 14.f }; }
juce::Rectangle<float> TitSatEditor::Display::muteBtn (int x) const { return { (float) x + 3.f, 20.f, 14.f, 14.f }; }

void TitSatEditor::Display::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat();
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff24121c), 0.f, 0.f, juce::Colour (0xff120a10), 0.f, r.getHeight(), false)); g.fillRect (r);
    const int nb = (int) ed.param ("bands");
    // decade grid
    g.setColour (juce::Colour (0x14ffffff)); g.setFont (10.f);
    for (float f : { 50.f, 100.f, 200.f, 500.f, 1000.f, 2000.f, 5000.f, 10000.f }) { const float x = fToX (f); g.drawVerticalLine ((int) x, 0.f, r.getHeight()); g.drawText (f >= 1000.f ? juce::String (f / 1000.f) + "k" : juce::String (f), (int) x + 2, (int) r.getHeight() - 14, 36, 12, juce::Justification::left); }
    // selected band highlight
    { const int b = ed.sel; const float x0 = b == 0 ? 0.f : xoverX (b - 1), x1 = b == nb - 1 ? r.getWidth() : xoverX (b);
      g.setColour (juce::Colour (0x22ff2fb0)); g.fillRect (x0, 0.f, x1 - x0, r.getHeight()); }
    for (int b = 0; b < nb; ++b)
    {
        const float x0 = b == 0 ? 0.f : xoverX (b - 1), x1 = b == nb - 1 ? r.getWidth() : xoverX (b);
        const bool mute = ed.param (TitSatProcessor::bandId (b, "mute")) > 0.5f, solo = ed.param (TitSatProcessor::bandId (b, "solo")) > 0.5f, off = ed.param (TitSatProcessor::bandId (b, "on")) < 0.5f;
        const auto h = levelHandle (b);
        g.setColour (juce::Colour (off || mute ? 0x44888888 : 0x66ff7ac0)); g.drawHorizontalLine ((int) h.getCentreY(), x0 + 4.f, x1 - 4.f);
        g.setColour (juce::Colour (0xffd8d8e0)); g.fillRoundedRectangle (h, 3.f);
        if (b < nb - 1 || nb >= 1) { const int sx = (int) (b == 0 ? 0.f : x0);
            g.setFont (10.f); auto sb = soloBtn (sx), mb = muteBtn (sx);
            g.setColour (solo ? juce::Colour (0xffffd24a) : juce::Colour (0x66ffffff)); g.drawText ("S", sb, juce::Justification::centred);
            g.setColour (mute ? juce::Colour (0xffff5a5a) : juce::Colour (0x66ffffff)); g.drawText ("M", mb, juce::Justification::centred); }
    }
    for (int i = 0; i < nb - 1; ++i)
    {
        const int x = (int) xoverX (i);
        g.setColour (juce::Colour (0x99ffffff)); g.drawVerticalLine (x, 0.f, r.getHeight());
        auto ic = slopeIcon (x); g.setColour (juce::Colour (0xcc1b1b24)); g.fillRoundedRectangle (ic, 3.f); g.setColour (juce::Colours::white); g.setFont (9.f);
        static const char* sl[] = { "6", "12", "24", "36", "48" }; g.drawText (sl[juce::jlimit (0, 4, (int) ed.param ("slope" + juce::String (i + 1)))], ic, juce::Justification::centred);
    }
    g.setColour (juce::Colour (0x66ffffff)); g.setFont (11.f);
    if (nb < titsat::kMaxBands) g.drawText ("Click here to add a band", getLocalBounds().withHeight (20).withTrimmedLeft (0), juce::Justification::centred);
}

void TitSatEditor::Display::mouseDown (const juce::MouseEvent& e)
{
    const int nb = (int) ed.param ("bands"); const auto p = e.position; drag = None;
    for (int i = 0; i < nb - 1; ++i) if (slopeIcon ((int) xoverX (i)).contains (p))
    {
        juce::PopupMenu m; const int cur = (int) ed.param ("slope" + juce::String (i + 1)); const char* nm[] = { "6 dB/oct", "12 dB/oct", "24 dB/oct", "36 dB/oct", "48 dB/oct" };
        for (int k = 0; k < 5; ++k) m.addItem (k + 1, nm[k], true, k == cur);
        m.showMenuAsync (juce::PopupMenu::Options(), [this, i] (int res) { if (res > 0) ed.setParam ("slope" + juce::String (i + 1), (float) (res - 1)); repaint(); });
        return;
    }
    for (int b = 0; b < nb; ++b)
    {
        const float x0 = b == 0 ? 0.f : xoverX (b - 1);
        if (soloBtn ((int) x0).contains (p)) { const auto id = TitSatProcessor::bandId (b, "solo"); ed.setParam (id, ed.param (id) > 0.5f ? 0.f : 1.f); return; }
        if (muteBtn ((int) x0).contains (p)) { const auto id = TitSatProcessor::bandId (b, "mute"); ed.setParam (id, ed.param (id) > 0.5f ? 0.f : 1.f); return; }
        if (levelHandle (b).expanded (4.f).contains (p)) { drag = Level; dragIdx = b; ed.selectBand (b); return; }
    }
    for (int i = 0; i < nb - 1; ++i) if (std::abs (p.x - xoverX (i)) < 5.f) { drag = Cross; dragIdx = i; return; }
    if (p.y < 0.3f * (float) getHeight() && nb < titsat::kMaxBands) { if (ed.proc.addBandAt (xToF (p.x))) { ed.selectBand (bandAt (p.x)); } return; }
    ed.selectBand (bandAt (p.x));
}
void TitSatEditor::Display::mouseDrag (const juce::MouseEvent& e)
{
    const int nb = (int) ed.param ("bands");
    if (drag == Cross)
    {
        const float lo = dragIdx == 0 ? 20.f : ed.param ("xover" + juce::String (dragIdx)) * 1.05f, hi = dragIdx == nb - 2 ? 20000.f : ed.param ("xover" + juce::String (dragIdx + 2)) / 1.05f;
        ed.setParam ("xover" + juce::String (dragIdx + 1), juce::jlimit (lo, hi, xToF (e.position.x)));
    }
    else if (drag == Level) ed.setParam (TitSatProcessor::bandId (dragIdx, "level"), yToDb (e.position.y));
    repaint();
}
void TitSatEditor::Display::mouseDoubleClick (const juce::MouseEvent& e)
{
    const int nb = (int) ed.param ("bands");
    for (int b = 0; b < nb; ++b) if (levelHandle (b).expanded (4.f).contains (e.position)) { ed.setParam (TitSatProcessor::bandId (b, "level"), 0.f); repaint(); }
}

// ------------------------------------------------------------------ editor
void TitSatEditor::addKnob (Knob& k, const juce::String& id, const char* text, bool rotary)
{
    k.a.reset();
    k.s.setSliderStyle (rotary ? juce::Slider::RotaryVerticalDrag : juce::Slider::LinearVertical);
    k.s.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 60, 14); k.s.setColour (juce::Slider::textBoxTextColourId, juce::Colours::white); k.s.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    addAndMakeVisible (k.s);
    k.l.setText (text, juce::dontSendNotification); k.l.setJustificationType (juce::Justification::centred); k.l.setColour (juce::Label::textColourId, juce::Colour (0xffc8c8d4)); k.l.setFont (juce::FontOptions (11.f)); addAndMakeVisible (k.l);
    k.a = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, id, k.s);
}

void TitSatEditor::showStyleMenu()
{
    juce::PopupMenu m; const int cur = (int) param (TitSatProcessor::bandId (sel, "style"));
    const char* groups[] = { "Tube", "Tape", "Amp", "Saturation", "Transformer", "FX" };
    for (auto* gname : groups)
    {
        juce::PopupMenu sub;
        for (int i = 0; i < titsat::kNumStyles; ++i) if (juce::String (titsat::styleGroup (i)) == gname) sub.addItem (i + 1, titsat::styleTable()[i].name, true, i == cur);
        m.addSubMenu (gname, sub);
    }
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&styleBtn), [this] (int r) { if (r > 0) setParam (TitSatProcessor::bandId (sel, "style"), (float) (r - 1)); });
}

void TitSatEditor::selectBand (int b)
{
    sel = juce::jlimit (0, (int) param ("bands") - 1, b);
    auto id = [this] (const char* n) { return TitSatProcessor::bandId (sel, n); };
    addKnob (drive, id ("drive"), "DRIVE"); addKnob (mix, id ("mix"), "MIX"); addKnob (fbAmt, id ("fbAmt"), "FEEDBACK"); addKnob (fbFreq, id ("fbFreq"), "FREQ");
    addKnob (dyn, id ("dyn"), "DYNAMICS"); addKnob (level, id ("level"), "LEVEL");
    addKnob (bass, id ("bass"), "BASS", false); addKnob (mid, id ("mid"), "MID", false); addKnob (treble, id ("treble"), "TREBLE", false); addKnob (presence, id ("presence"), "PRES", false);
    for (Knob* k : { &bass, &mid, &treble, &presence }) k->s.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    onA = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, id ("on"), onBtn);
    resized(); repaint();
}

TitSatEditor::TitSatEditor (TitSatProcessor& p) : juce::AudioProcessorEditor (&p), proc (p)
{
    setLookAndFeel (&laf); addAndMakeVisible (display);
    for (auto* b : { &styleBtn, &onBtn, &removeBtn, &hqBtn, &msBtn, &linBtn }) addAndMakeVisible (b);
    onBtn.setClickingTogglesState (true); msBtn.setClickingTogglesState (true);
    styleBtn.onClick = [this] { showStyleMenu(); };
    removeBtn.onClick = [this] { proc.removeBand (sel); selectBand (sel); };
    linBtn.setEnabled (false); linBtn.setTooltip ("Linear phase: not available yet");
    hqBtn.onClick = [this]
    {
        juce::PopupMenu m; const int cur = (int) param ("hq"); const char* nm[] = { "Off", "Good (8x)", "Superb (32x)" };
        for (int i = 0; i < 3; ++i) m.addItem (i + 1, nm[i], true, i == cur);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&hqBtn), [this] (int r) { if (r > 0) setParam ("hq", (float) (r - 1)); });
    };
    msA = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (p.apvts, "ms", msBtn);
    addKnob (inGain, "inGain", "INPUT"); addKnob (inPan, "inPan", "IN PAN"); addKnob (outGain, "outGain", "OUTPUT"); addKnob (outPan, "outPan", "OUT PAN"); addKnob (gmix, "mix", "MIX");
    selectBand (0); startTimerHz (20);
    setResizable (true, true); setResizeLimits (760, 480, 1800, 1000); setSize (960, 600);
}

void TitSatEditor::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff15151c)); g.setColour (juce::Colours::white); g.setFont (juce::FontOptions (18.f)); g.drawText ("TIT SAT", 14, 6, 200, 24, juce::Justification::left);
    const auto n = juce::String ("Band ") + juce::String (sel + 1);
    g.setColour (juce::Colour (0xffc8c8d4)); g.setFont (juce::FontOptions (12.f)); g.drawText (n, getWidth() - 140, 10, 126, 16, juce::Justification::right);
}

void TitSatEditor::timerCallback()
{
    hqBtn.setButtonText ("HQ: " + juce::String (juce::StringArray { "Off", "Good", "Superb" }[(int) param ("hq")]));
    styleBtn.setButtonText (titsat::styleTable()[(int) param (TitSatProcessor::bandId (sel, "style"))].name);
    const int nb = (int) param ("bands"); if (sel >= nb) selectBand (nb - 1);
    repaint();
}

void TitSatEditor::resized()
{
    auto r = getLocalBounds().reduced (10); r.removeFromTop (28);
    auto bottom = r.removeFromBottom (110 + 0);      // global bar
    auto strip = r.removeFromBottom (150);           // selected band controls
    display.setBounds (r.withTrimmedBottom (6));
    auto place = [] (Knob& k, juce::Rectangle<int> a) { k.l.setBounds (a.removeFromTop (14)); k.s.setBounds (a); };
    // band strip
    auto top = strip.removeFromTop (26);
    onBtn.setBounds (top.removeFromLeft (44).reduced (2)); styleBtn.setBounds (top.removeFromLeft (200).reduced (2)); removeBtn.setBounds (top.removeFromRight (34).reduced (2));
    const int w = strip.getWidth(); const int cw = w / 12;
    auto row = strip;
    place (mix, row.removeFromLeft (cw)); place (fbAmt, row.removeFromLeft (cw)); place (fbFreq, row.removeFromLeft (cw)); place (dyn, row.removeFromLeft (cw));
    place (drive, row.removeFromLeft (cw * 2));
    for (Knob* k : { &bass, &mid, &treble, &presence }) place (*k, row.removeFromLeft (cw * 2 / 4 + 10));
    place (level, row.removeFromLeft (cw));
    // global bar
    auto gb = bottom.removeFromTop (28);
    linBtn.setBounds (gb.removeFromLeft (130).reduced (2)); hqBtn.setBounds (gb.removeFromLeft (120).reduced (2)); msBtn.setBounds (gb.removeFromLeft (60).reduced (2));
    const int gw = bottom.getWidth() / 5;
    place (inGain, bottom.removeFromLeft (gw)); place (inPan, bottom.removeFromLeft (gw)); place (gmix, bottom.removeFromLeft (gw)); place (outPan, bottom.removeFromLeft (gw)); place (outGain, bottom.removeFromLeft (gw));
}
