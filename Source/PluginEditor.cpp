#include "PluginEditor.h"
#include "BinaryData.h"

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
juce::Rectangle<float> TitSatEditor::Display::slopeIcon (int x) const { return { juce::jlimit (0.f, (float) getWidth() - 20.f, (float) x - 10.f), (float) getHeight() * 0.42f - 8.f, 20.f, 16.f }; }
juce::Rectangle<float> TitSatEditor::Display::soloBtn (int x) const { return { (float) x + 3.f, 4.f, 14.f, 14.f }; }
juce::Rectangle<float> TitSatEditor::Display::muteBtn (int x) const { return { (float) x + 3.f, 20.f, 14.f, 14.f }; }

void TitSatEditor::Display::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat();
    g.setGradientFill (juce::ColourGradient (juce::Colour (0x9924121c), 0.f, 0.f, juce::Colour (0xaa120a10), 0.f, r.getHeight(), false)); g.fillRect (r);
    const int nb = (int) ed.param ("bands");
    // decade grid
    g.setColour (juce::Colour (0x14ffffff)); g.setFont (10.f);
    for (float f : { 50.f, 100.f, 200.f, 500.f, 1000.f, 2000.f, 5000.f, 10000.f }) { const float x = fToX (f); g.drawVerticalLine ((int) x, 0.f, r.getHeight()); g.drawText (f >= 1000.f ? juce::String (f / 1000.f) + "k" : juce::String (f), (int) x + 2, (int) r.getHeight() - 14, 36, 12, juce::Justification::left); }
    // analyzer (same engine as TIT MB): FFT curve or bars, input grey / output pink
    {
        const float H = r.getHeight(), W = r.getWidth();
        auto yOf = [H] (float db) { return H * (0.02f + 0.96f * juce::jlimit (0.f, 1.f, -db / 100.f)); };
        auto draw = [&] (titspec::StereoSpectrum& sp, juce::Colour c, bool fill)
        {
            const int nbar = sp.numBars(); if (nbar < 2) return;
            if (! ed.fftMode)
            {
                std::vector<float> dsm = sp.smooth(); titspec::toneSkirt (dsm);
                for (int k = 0; k < nbar; ++k)
                {
                    const float x0 = std::round (fToX ((float) sp.edges()[(size_t) k])), x1 = std::round (fToX ((float) sp.edges()[(size_t) k + 1])); if (x1 <= x0 + 1.f) continue;
                    const float y = std::round (yOf (dsm[(size_t) k])); g.setColour (c.withAlpha (fill ? 0.35f : 0.55f));
                    if (fill) g.fillRect (x0, y, x1 - x0 - 1.f, H - y); else g.fillRect (x0, y, x1 - x0 - 1.f, 1.f);
                }
            }
            else
            {
                juce::Path p; bool first = true;
                for (int k = 0; k < nbar; ++k) { const float x = fToX ((float) std::sqrt (sp.edges()[(size_t) k] * sp.edges()[(size_t) k + 1])), y = yOf (sp.smooth()[(size_t) k]); if (first) { p.startNewSubPath (x, y); first = false; } else p.lineTo (x, y); }
                if (fill) { juce::Path f (p); f.lineTo (W, H); f.lineTo (0.f, H); f.closeSubPath(); g.setColour (c.withAlpha (0.28f)); g.fillPath (f); }
                g.setColour (c.withAlpha (fill ? 0.8f : 0.6f)); g.strokePath (p, juce::PathStrokeType (1.3f, juce::PathStrokeType::curved));
            }
        };
        if (ed.analyzerMode == 1 || ed.analyzerMode == 3) draw (ed.specPre, juce::Colour (0xffb0b0c0), ed.analyzerMode == 1);
        if (ed.analyzerMode == 2 || ed.analyzerMode == 3) draw (ed.specPost, juce::Colour (0xffff4fc3), true);
    }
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
    iconPress = false; moved = false;
    for (int i = 0; i < nb - 1; ++i) if (slopeIcon ((int) xoverX (i)).expanded (2.f).contains (p)) { drag = Cross; dragIdx = i; iconPress = true; return; }
    for (int b = 0; b < nb; ++b)
    {
        const float x0 = b == 0 ? 0.f : xoverX (b - 1);
        if (soloBtn ((int) x0).contains (p)) { const auto id = TitSatProcessor::bandId (b, "solo"); ed.setParam (id, ed.param (id) > 0.5f ? 0.f : 1.f); return; }
        if (muteBtn ((int) x0).contains (p)) { const auto id = TitSatProcessor::bandId (b, "mute"); ed.setParam (id, ed.param (id) > 0.5f ? 0.f : 1.f); return; }
        if (levelHandle (b).expanded (4.f).contains (p)) { drag = Level; dragIdx = b; ed.selectBand (b); return; }
    }
    for (int i = 0; i < nb - 1; ++i) if (std::abs (p.x - xoverX (i)) < 9.f) { drag = Cross; dragIdx = i; return; }
    if (p.y < 0.3f * (float) getHeight() && nb < titsat::kMaxBands) { if (ed.proc.addBandAt (xToF (p.x))) { ed.selectBand (bandAt (p.x)); } return; }
    ed.selectBand (bandAt (p.x));
}
void TitSatEditor::Display::mouseDrag (const juce::MouseEvent& e)
{
    const int nb = (int) ed.param ("bands");
    if (drag == Cross)
    {
        moved = true;
        const float lo = dragIdx == 0 ? 40.f : ed.param ("xover" + juce::String (dragIdx)) * 1.05f, hi = dragIdx == nb - 2 ? 14000.f : ed.param ("xover" + juce::String (dragIdx + 2)) / 1.05f;
        ed.setParam ("xover" + juce::String (dragIdx + 1), juce::jlimit (lo, hi, xToF (e.position.x)));
    }
    else if (drag == Level) ed.setParam (TitSatProcessor::bandId (dragIdx, "level"), yToDb (e.position.y));
    repaint();
}
void TitSatEditor::Display::mouseUp (const juce::MouseEvent&)
{
    if (drag == Cross && iconPress && ! moved)
    {
        const int i = dragIdx; juce::PopupMenu m; const int cur = (int) ed.param ("slope" + juce::String (i + 1)); const char* nm[] = { "6 dB/oct", "12 dB/oct", "24 dB/oct", "36 dB/oct", "48 dB/oct" };
        for (int k = 0; k < 5; ++k) m.addItem (k + 1, nm[k], true, k == cur);
        m.showMenuAsync (juce::PopupMenu::Options(), [this, i] (int res) { if (res > 0) ed.setParam ("slope" + juce::String (i + 1), (float) (res - 1)); repaint(); });
    }
    drag = None; iconPress = false;
}
void TitSatEditor::Display::mouseDoubleClick (const juce::MouseEvent& e)
{
    const int nb = (int) ed.param ("bands");
    for (int i = 0; i < nb - 1; ++i) if (slopeIcon ((int) xoverX (i)).expanded (2.f).contains (e.position) || std::abs (e.position.x - xoverX (i)) < 9.f)
    { ed.setParam ("xover" + juce::String (i + 1), 40.f * std::pow (14000.f / 40.f, (float) (i + 1) / (float) nb)); repaint(); return; }
    for (int b = 0; b < nb; ++b) if (levelHandle (b).expanded (4.f).contains (e.position)) { ed.setParam (TitSatProcessor::bandId (b, "level"), 0.f); repaint(); }
}

// ------------------------------------------------------------------ editor
void TitSatEditor::addKnob (Knob& k, const juce::String& id, const char* text, bool rotary)
{
    k.a.reset();
    k.s.setSliderStyle (rotary ? juce::Slider::RotaryVerticalDrag : juce::Slider::LinearVertical);
    k.s.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 60, 14); k.s.setColour (juce::Slider::textBoxTextColourId, juce::Colours::white); k.s.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    content.addAndMakeVisible (k.s);
    k.l.setText (text, juce::dontSendNotification); k.l.setJustificationType (juce::Justification::centred); k.l.setColour (juce::Label::textColourId, juce::Colour (0xffc8c8d4)); k.l.setFont (juce::FontOptions (11.f)); content.addAndMakeVisible (k.l);
    k.a = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, id, k.s);
}

void TitSatEditor::showStyleMenu()
{
    juce::PopupMenu m; const int cur = (int) param (TitSatProcessor::setId (sel, curSet, "style"));
    const char* groups[] = { "Valve", "Reel", "Stage", "Warmth", "Iron", "FX" };
    for (auto* gname : groups)
    {
        juce::PopupMenu sub;
        for (int i = 0; i < titsat::kNumStyles; ++i) if (juce::String (titsat::styleGroup (i)) == gname) sub.addItem (i + 1, titsat::styleTable()[i].name, true, i == cur);
        m.addSubMenu (gname, sub);
    }
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&styleBtn), [this] (int r) { if (r > 0) setParam (TitSatProcessor::setId (sel, curSet, "style"), (float) (r - 1)); });
}

void TitSatEditor::selectBand (int b)
{
    sel = juce::jlimit (0, (int) param ("bands") - 1, b);
    auto id = [this] (const char* n) { return TitSatProcessor::setId (sel, curSet, n); };
    addKnob (drive, id ("drive"), "DRIVE"); addKnob (drivePan, TitSatProcessor::bandId (sel, "drivePan"), "DRIVE PAN"); addKnob (pan, TitSatProcessor::bandId (sel, "pan"), "BAND PAN"); addKnob (mix, id ("mix"), "MIX"); addKnob (fbAmt, id ("fbAmt"), "FEEDBACK"); addKnob (fbFreq, id ("fbFreq"), "FREQ"); fbFreq.s.setNumDecimalPlacesToDisplay (2);
    addKnob (dyn, id ("dyn"), "DYNAMICS"); addKnob (level, id ("level"), "LEVEL");
    addKnob (bass, id ("bass"), "BASS", false); addKnob (mid, id ("mid"), "MID", false); addKnob (treble, id ("treble"), "TREBLE", false); addKnob (presence, id ("presence"), "PRES", false);
    for (Knob* k : { &bass, &mid, &treble, &presence }) k->s.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    onA = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, id ("on"), onBtn);
    resized(); repaint();
}

TitSatEditor::TitSatEditor (TitSatProcessor& p) : juce::AudioProcessorEditor (&p), proc (p)
{
    setLookAndFeel (&laf); addAndMakeVisible (content); content.onPaint = [this] (juce::Graphics& g) { paintContent (g); };
    bg = juce::ImageCache::getFromMemory (BinaryData::bg_v1_jpg, BinaryData::bg_v1_jpgSize);
    content.addAndMakeVisible (display);
    for (auto* b : { &aBtn, &bBtn, &copyBtn, &presetBtn, &optBtn }) content.addAndMakeVisible (b);
    aBtn.onClick = [this] { proc.selectAB (0); selectBand (sel); syncAB(); }; bBtn.onClick = [this] { proc.selectAB (1); selectBand (sel); syncAB(); };
    copyBtn.onClick = [this] { proc.copyToOther(); }; presetBtn.onClick = [this] { showPresetMenu(); }; optBtn.onClick = [this] { showOptions(); };
    if (proc.isDefaultState()) { presetName = "Default"; presetBtn.setButtonText ("Default"); }
    fftMode = TitSatProcessor::settingInt ("analyzerFft", 1) != 0; analyzerMode = juce::jlimit (0, 3, TitSatProcessor::settingInt ("analyzerView", 3)); syncAB();
    for (auto* b : { &chanBtn, &tabA, &tabB, &gmodeBtn, &msBtn, &styleBtn, &onBtn, &removeBtn, &hqBtn, &linBtn, &agBtn }) content.addAndMakeVisible (b);
    onBtn.setClickingTogglesState (true);
    styleBtn.onClick = [this] { showStyleMenu(); };
    chanBtn.setTooltip ("Band channel mode: stereo (same settings on both), L / R (own settings for left and right) or M / S (own settings for mid and side)");
    chanBtn.onClick = [this]
    {
        juce::PopupMenu m; const int cur = (int) param (TitSatProcessor::bandId (sel, "mode")); const char* nm[] = { "Stereo (L+R linked)", "L / R (separate settings)", "M / S (separate settings)" };
        for (int i = 0; i < 3; ++i) m.addItem (i + 1, nm[i], true, i == cur);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&chanBtn), [this] (int r) { if (r > 0) { setParam (TitSatProcessor::bandId (sel, "mode"), (float) (r - 1)); curSet = setFor (0); selectBand (sel); } });
    };
    tabA.onClick = [this] { curSet = setFor (0); selectBand (sel); }; tabB.onClick = [this] { curSet = setFor (1); selectBand (sel); };
    tabA.setTooltip ("Settings of the first channel of this band (left or mid)"); tabB.setTooltip ("Settings of the second channel of this band (right or side)");
    gmodeBtn.setTooltip ("Input / output gain mode: stereo (gain + pan), L / R (one gain per channel) or M / S (mid and side gains)");
    gmodeBtn.onClick = [this]
    {
        juce::PopupMenu m; const int cur = (int) param ("gmode"); const char* nm[] = { "Stereo (gain + pan)", "L / R gains", "M / S gains" };
        for (int i = 0; i < 3; ++i) m.addItem (i + 1, nm[i], true, i == cur);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&gmodeBtn), [this] (int r) { if (r > 0) { setParam ("gmode", (float) (r - 1)); bindGlobal(); } });
    };
    msBtn.setClickingTogglesState (false);
    msBtn.setTooltip ("Channel mode for the whole plugin: switches every band and the input / output gains to mid / side (or back to stereo)");
    msBtn.onClick = [this]
    {
        const bool on = msBtn.getToggleState(); const int nb = (int) param ("bands");
        for (int b = 0; b < 6; ++b) setParam (TitSatProcessor::bandId (b, "mode"), on ? 0.f : 2.f);
        setParam ("gmode", on ? 0.f : 2.f); (void) nb;
        curSet = setFor (0); selectBand (sel); bindGlobal();
    };
    removeBtn.onClick = [this] { proc.removeBand (sel); selectBand (sel); };
    linBtn.setClickingTogglesState (true); linBtn.setTooltip ("Linear phase band splitting (adds latency)");
    hqBtn.onClick = [this]
    {
        juce::PopupMenu m; const int cur = (int) param ("hq"); const char* nm[] = { "Off", "2x", "4x", "8x", "16x" };
        for (int i = 0; i < 5; ++i) m.addItem (i + 1, nm[i], true, i == cur);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&hqBtn), [this] (int r) { if (r > 0) setParam ("hq", (float) (r - 1)); });
    };
    agBtn.setClickingTogglesState (true); agBtn.setTooltip ("Auto gain: the output keeps the same loudness as the input");
    agA = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (p.apvts, "autogain", agBtn);
    linA = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (p.apvts, "linear", linBtn);
    addKnob (gmix, "mix", "MIX"); bindGlobal();
    selectBand (0); startTimerHz (30);
    setResizeLimits (720, 450, 1920, 1200); setResizable (true, true); if (auto* c = getConstrainer()) c->setFixedAspectRatio (960.0 / 600.0);
    setSize (960, 600);
}

void TitSatEditor::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colours::black);
    if (bg.isValid())
    {   // the picture covers the whole window without being stretched (the excess is cropped, centred); scaled once per size
        const int W = getWidth(), H = getHeight();
        if (bgScaled.getWidth() != W || bgScaled.getHeight() != H)
        {
            const int iw = bg.getWidth(), ih = bg.getHeight();
            const double sc = juce::jmax ((double) W / iw, (double) H / ih); const int sw = juce::jmin (iw, (int) std::ceil (W / sc)), sh = juce::jmin (ih, (int) std::ceil (H / sc));
            bgScaled = juce::Image (juce::Image::RGB, W, H, false);
            juce::Graphics gg (bgScaled); gg.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
            gg.drawImage (bg, 0, 0, W, H, (iw - sw) / 2, (ih - sh) / 2, sw, sh);
        }
        g.drawImageAt (bgScaled, 0, 0);
    }
}

void TitSatEditor::paintContent (juce::Graphics& g)
{
    g.setColour (juce::Colours::white); g.setFont (juce::FontOptions (24.f, juce::Font::bold)); g.drawText ("TIT EXCITER", 22, 8, 200, 30, juce::Justification::centredLeft);
    g.setColour (juce::Colours::white.withAlpha (0.7f)); g.setFont (juce::FontOptions (13.f)); g.drawText ("Saturation", 134, 12, 200, 30, juce::Justification::centredLeft);
    g.setColour (juce::Colour (0x66ffffff)); g.setFont (juce::FontOptions (12.f)); g.drawText ("Band " + juce::String (sel + 1), 400, 14, 120, 22, juce::Justification::centredLeft);
    for (auto r : { strip, bar }) { g.setColour (juce::Colour (0x44000000)); g.fillRoundedRectangle (r.toFloat(), 10.f); g.setColour (juce::Colour (0x55ffffff)); g.drawRoundedRectangle (r.toFloat().reduced (0.5f), 10.f, 1.f); }
}

void TitSatEditor::syncAB() { aBtn.setToggleState (proc.currentAB() == 0, juce::dontSendNotification); bBtn.setToggleState (proc.currentAB() == 1, juce::dontSendNotification); }

void TitSatEditor::showPresetMenu()
{
    juce::PopupMenu m; const juce::StringArray names = TitSatProcessor::listPresets();
    m.addItem (2, "Default", true, presetName == "Default");   // built-in: starting point from scratch
    m.addItem (1, "Save as...");
    m.addSeparator();
    for (int i = 0; i < names.size(); ++i) m.addItem (100 + i, names[i], true, names[i] == presetName);
    juce::PopupMenu del; for (int i = 0; i < names.size(); ++i) del.addItem (300 + i, names[i]);
    m.addSeparator(); m.addSubMenu ("Delete", del, names.size() > 0);
    juce::Component::SafePointer<TitSatEditor> sf (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&presetBtn), [sf, names] (int r)
    {
        if (sf == nullptr || r == 0) return;
        auto refresh = [sf] { sf->presetBtn.setButtonText (sf->presetName.isNotEmpty() ? sf->presetName : "PRESET"); sf->selectBand (sf->sel); };
        if (r == 1)
        {
            auto* w = new juce::AlertWindow ("Save preset", "Name:", juce::MessageBoxIconType::NoIcon);
            w->addTextEditor ("n", sf->presetName); w->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey)); w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
            w->enterModalState (true, juce::ModalCallbackFunction::create ([sf, w] (int res)
            { if (res == 1 && sf != nullptr) { auto n = w->getTextEditorContents ("n").trim(); if (sf->proc.savePreset (n)) { sf->presetName = n; sf->presetBtn.setButtonText (n); } } }), true);
        }
        else if (r == 2) { sf->proc.resetToDefault(); sf->presetName = "Default"; sf->curSet = 0; refresh(); }
        else if (r >= 100 && r < 300) { if (sf->proc.loadPreset (names[r - 100])) { sf->presetName = names[r - 100]; refresh(); } }
        else if (r >= 300) { TitSatProcessor::deletePreset (names[r - 300]); if (sf->presetName == names[r - 300]) { sf->presetName = {}; refresh(); } }
    });
}

int TitSatEditor::setFor (int tab) const
{
    const int mode = (int) param (TitSatProcessor::bandId (sel, "mode"));
    return mode == 1 ? tab : mode == 2 ? 2 + tab : 0;
}

// input / output knobs follow the gain mode: stereo = gain + pan, L / R = one gain each, M / S = mid and side gains
void TitSatEditor::bindGlobal()
{
    curGmode = (int) param ("gmode");
    const char* a1[] = { "INPUT", "IN L", "IN M" }; const char* a2[] = { "IN PAN", "IN R", "IN S" }; const char* b1[] = { "OUTPUT", "OUT L", "OUT M" }; const char* b2[] = { "OUT PAN", "OUT R", "OUT S" };
    addKnob (inGain, "inGain", a1[curGmode]); addKnob (inPan, curGmode == 0 ? "inPan" : "inGain2", a2[curGmode]);
    addKnob (outGain, "outGain", b1[curGmode]); addKnob (outPan, curGmode == 0 ? "outPan" : "outGain2", b2[curGmode]);
    resized(); repaint();
}

void TitSatEditor::showOptions()
{
    juce::PopupMenu m;
    { juce::PopupMenu s; s.addItem (40, "FFT (curve)", true, fftMode); s.addItem (41, "Bars (RTA)", true, ! fftMode); m.addSubMenu ("Analyzer type (also the default at start)", s); }
    { juce::PopupMenu s; const char* nm[] = { "Off", "Input", "Output", "Input + output" }; for (int i = 0; i < 4; ++i) s.addItem (50 + i, nm[i], true, analyzerMode == i); m.addSubMenu ("Analyzer view (also the default at start)", s); }
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&optBtn), [this] (int r)
    {
        if (r == 40 || r == 41) { fftMode = (r == 40); TitSatProcessor::setSettingInt ("analyzerFft", fftMode ? 1 : 0); }
        else if (r >= 50 && r <= 53) { analyzerMode = r - 50; TitSatProcessor::setSettingInt ("analyzerView", analyzerMode); }
        repaint();
    });
}

void TitSatEditor::timerCallback()
{
    const double sr = proc.sampleRateAtomic.load();
    if (sr != specSr) { specSr = sr; specPre.prepare (sr); specPost.prepare (sr); }
    auto pull = [this] (juce::AbstractFifo& f, std::vector<float>& bl, std::vector<float>& br, titspec::StereoSpectrum& sp)
    {
        // a host that sends audio faster than real time (e.g. an analysis tool): skip the backlog, keep only the latest, or the timer would block the interface
        const int maxKeep = juce::jmax (1024, (int) (specSr / 10.0)); const int skip = juce::jmax (0, f.getNumReady() - maxKeep); if (skip > 0) f.finishedRead (skip);
        int s1, z1, s2, z2; f.prepareToRead (f.getNumReady(), s1, z1, s2, z2);
        for (int i = 0; i < z1; ++i) sp.push (bl[(size_t) (s1 + i)], br[(size_t) (s1 + i)]);
        for (int i = 0; i < z2; ++i) sp.push (bl[(size_t) (s2 + i)], br[(size_t) (s2 + i)]);
        f.finishedRead (z1 + z2);
    };
    pull (proc.preFifo, proc.preBuf, proc.preBufR, specPre); pull (proc.postFifo, proc.postBuf, proc.postBufR, specPost);
    if (analyzerMode == 1 || analyzerMode == 3) specPre.update (17.f / 30.f);
    if (analyzerMode == 2 || analyzerMode == 3) specPost.update (17.f / 30.f);
    hqBtn.setButtonText ("OS: " + juce::String (juce::StringArray { "Off", "2x", "4x", "8x", "16x" }[(int) param ("hq")]));
    {
        static const char* mTxt[] = { "MODE: L+R", "MODE: L / R", "MODE: M / S" }; const int mode = juce::jlimit (0, 2, (int) param (TitSatProcessor::bandId (sel, "mode")));
        chanBtn.setButtonText (mTxt[mode]);
        if (setFor (0) != curSet && setFor (1) != curSet) { curSet = setFor (0); selectBand (sel); }   // mode changed (host, preset, another band)
        tabA.setVisible (mode > 0); tabB.setVisible (mode > 0); tabA.setButtonText (mode == 2 ? "M" : "L"); tabB.setButtonText (mode == 2 ? "S" : "R");
        tabA.setToggleState (curSet == setFor (0), juce::dontSendNotification); tabB.setToggleState (curSet == setFor (1), juce::dontSendNotification);
        drivePan.s.setVisible (mode == 0); drivePan.l.setVisible (mode == 0);
        static const char* gTxt[] = { "IO: ST", "IO: L/R", "IO: M/S" }; gmodeBtn.setButtonText (gTxt[juce::jlimit (0, 2, (int) param ("gmode"))]);
        if ((int) param ("gmode") != curGmode) bindGlobal();
        { bool all = (int) param ("gmode") == 2; for (int b = 0; b < (int) param ("bands"); ++b) all = all && (int) param (TitSatProcessor::bandId (b, "mode")) == 2;
          msBtn.setToggleState (all, juce::dontSendNotification); }
    }
    styleBtn.setButtonText (titsat::styleTable()[(int) param (TitSatProcessor::setId (sel, curSet, "style"))].name);
    const int nb = (int) param ("bands"); if (sel >= nb) selectBand (nb - 1);
    repaint();
}

void TitSatEditor::resized()
{
    const double sc = juce::jmin (getWidth() / 960.0, getHeight() / 600.0);
    content.setBounds (0, 0, 960, 600); content.setTransform (juce::AffineTransform::scale ((float) sc));
    auto r = juce::Rectangle<int> (0, 0, 960, 600).reduced (12);
    auto topBar = r.removeFromTop (34);
    presetBtn.setBounds (topBar.removeFromRight (170).reduced (2)); topBar.removeFromRight (10); optBtn.setBounds (topBar.removeFromRight (90).reduced (2));
    copyBtn.setBounds (topBar.removeFromRight (56).reduced (2)); bBtn.setBounds (topBar.removeFromRight (34).reduced (2)); aBtn.setBounds (topBar.removeFromRight (34).reduced (2));
    bar = r.removeFromBottom (112); strip = r.removeFromBottom (150);
    display.setBounds (r.withTrimmedBottom (8));
    auto place = [] (Knob& k, juce::Rectangle<int> a) { k.l.setBounds (a.removeFromTop (14)); k.s.setBounds (a); };
    auto s = strip.reduced (8, 4);
    auto top = s.removeFromTop (26);
    onBtn.setBounds (top.removeFromLeft (44).reduced (2)); styleBtn.setBounds (top.removeFromLeft (200).reduced (2)); chanBtn.setBounds (top.removeFromLeft (100).reduced (2)); tabA.setBounds (top.removeFromLeft (30).reduced (2)); tabB.setBounds (top.removeFromLeft (30).reduced (2)); removeBtn.setBounds (top.removeFromRight (34).reduced (2));
    const int cw = s.getWidth() / 12;
    place (mix, s.removeFromLeft (cw)); place (fbAmt, s.removeFromLeft (cw)); place (fbFreq, s.removeFromLeft (cw)); place (dyn, s.removeFromLeft (cw));
    place (drive, s.removeFromLeft (cw * 2)); place (drivePan, s.removeFromLeft (cw));
    for (Knob* k : { &bass, &mid, &treble, &presence }) place (*k, s.removeFromLeft (cw * 2 / 4 + 10));
    place (level, s.removeFromLeft (cw)); place (pan, s.removeFromLeft (cw));
    auto gb = bar.reduced (8, 4); auto row1 = gb.removeFromTop (26);
    linBtn.setBounds (row1.removeFromLeft (130).reduced (2)); hqBtn.setBounds (row1.removeFromLeft (120).reduced (2)); agBtn.setBounds (row1.removeFromLeft (100).reduced (2)); gmodeBtn.setBounds (row1.removeFromLeft (90).reduced (2)); msBtn.setBounds (row1.removeFromLeft (60).reduced (2));
    const int gw = gb.getWidth() / 5;
    place (inGain, gb.removeFromLeft (gw)); place (inPan, gb.removeFromLeft (gw)); place (gmix, gb.removeFromLeft (gw)); place (outPan, gb.removeFromLeft (gw)); place (outGain, gb.removeFromLeft (gw));
}
