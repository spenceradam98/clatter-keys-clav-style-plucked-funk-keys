#include "PluginEditor.h"
#include "Presets.h"

using namespace juce;

namespace ck
{
// ---- PickupSelector ----------------------------------------------------------------------------

PickupSelector::PickupSelector (ClatterKeysProcessor& p, ClatterKeysContent& o) : proc (p), owner (o)
{
    setTooltip ("Pickup: Neck is round and plucky, Bridge thin and biting, Both is fat, and Both Out-of-Phase "
                "cancels the fundamental for the hollow, nasal quack.");
    if (auto* prm = proc.apvts.getParameter ("pickup"))
        attach = std::make_unique<ParameterAttachment> (*prm, [this] (float v) { shown = roundToInt (v); repaint(); });
    if (attach) attach->sendInitialUpdate();
}

int PickupSelector::mode() const { return shown; }

Rectangle<float> PickupSelector::segment (int i) const
{
    const float gap = 4.0f, top = (float) getHeight() - 30.0f;
    const float w = ((float) getWidth() - 3 * gap) / 4.0f;
    return { i * (w + gap), top, w, 30.0f };
}

void PickupSelector::paint (Graphics& g)
{
    const auto& t = owner.theme();
    const float stringY = 26.0f, x0 = 10.0f, x1 = (float) getWidth() - 10.0f;
    const bool neckOn = shown != Bridge, bridgeOn = shown != Neck, oop = shown == BothOutOfPhase;

    // the string between the tangent end (left) and the bridge (right)
    g.setColour (t.textDim);
    g.fillRect (x0 - 4, stringY - 12, 4.0f, 24.0f);
    g.fillRect (x1, stringY - 12, 4.0f, 24.0f);
    g.setColour (t.stringOn.withAlpha (0.9f));
    g.drawLine (x0, stringY, x1, stringY, 1.6f);

    auto pickup = [&] (float frac, bool on, const String& name, const String& pol)
    {
        const float cx = x1 - (x1 - x0) * frac;
        auto r = Rectangle<float> (22.0f, 34.0f).withCentre ({ cx, stringY });
        if (on) { g.setColour (t.accent.withAlpha (0.3f)); g.fillRoundedRectangle (r.expanded (4), 5.0f); }
        g.setColour (on ? t.accent : t.track);
        g.fillRoundedRectangle (r, 3.0f);
        g.setColour (on ? t.panel.withAlpha (1.0f) : t.textDim);
        for (int k = 0; k < 4; ++k) g.fillEllipse (cx - 2.5f, r.getY() + 4 + k * 7.0f, 5.0f, 5.0f);
        g.setColour (on ? t.text : t.textDim);
        g.setFont (Font (FontOptions (10.0f, Font::bold)));
        g.drawText (name, Rectangle<float> (70.0f, 12.0f).withCentre ({ cx, stringY + 27 }), Justification::centred);
        if (pol.isNotEmpty())
        {
            g.setColour (t.accent2);
            g.setFont (Font (FontOptions (15.0f, Font::bold)));
            g.drawText (pol, Rectangle<float> (16.0f, 16.0f).withCentre ({ cx + 19, stringY - 13 }), Justification::centred);
        }
    };
    pickup (0.27f * 1.6f, neckOn, "NECK", oop ? "+" : "");
    pickup (0.075f * 1.6f + 0.04f, bridgeOn, "BRIDGE", oop ? "-" : "");

    const char* names[] = { "NECK", "BRIDGE", "BOTH", "OUT-PHASE" };
    for (int i = 0; i < 4; ++i)
    {
        auto r = segment (i);
        const bool on = i == shown;
        g.setColour (on ? t.accent : t.panel.withAlpha (1.0f).brighter (0.06f));
        g.fillRoundedRectangle (r, t.corner * 0.5f);
        // rocker: lit segments show a darker lower lip, like a pressed switch
        g.setColour (Colours::black.withAlpha (on ? 0.25f : 0.1f));
        g.fillRoundedRectangle (r.removeFromBottom (on ? 6.0f : 3.0f), t.corner * 0.5f);
        r = segment (i);
        g.setColour (on ? t.accent : t.panelEdge);
        g.drawRoundedRectangle (r, t.corner * 0.5f, 1.2f);
        g.setColour (on ? (t.accent.getPerceivedBrightness() > 0.6f ? Colours::black : Colours::white) : t.text);
        g.setFont (Font (FontOptions (11.0f, Font::bold)));
        g.drawText (names[i], r.withTrimmedBottom (on ? 4 : 2).toNearestInt(), Justification::centred);
    }
}

void PickupSelector::mouseDown (const MouseEvent& e)
{
    for (int i = 0; i < 4; ++i)
        if (segment (i).contains (e.position))
        {
            if (attach) attach->setValueAsCompleteGesture ((float) i);
            return;
        }
    // clicking a pickup in the drawing cycles through the modes
    if (attach) attach->setValueAsCompleteGesture ((float) ((shown + 1) % 4));
}

// ---- StringView ----------------------------------------------------------------------------------

void StringView::paint (Graphics& g)
{
    const auto& t = owner.theme();
    auto r = getLocalBounds().toFloat();
    g.setColour (t.scopeBg);
    g.fillRoundedRectangle (r, t.corner * 0.6f);
    const float gap = (r.getHeight() - 8) / kMaxVoices;
    const int poly = (int) proc.apvts.getRawParameterValue ("polyphony")->load();
    const auto& e = proc.getEngine();
    for (int v = 0; v < kMaxVoices; ++v)
    {
        const float y = r.getY() + 4 + gap * (v + 0.5f);
        const int note = e.voiceNote (v);
        const float lvl = jlimit (0.0f, 1.0f, e.voiceLevel (v) * 3.0f);
        const bool held = e.voiceHeld (v);
        if (v >= poly) { g.setColour (t.stringOff.withAlpha (0.2f)); g.drawLine (r.getX() + 10, y, r.getRight() - 10, y, 0.6f); continue; }
        Path p;
        const float x0 = r.getX() + 10, x1 = r.getRight() - 10;
        p.startNewSubPath (x0, y);
        for (int k = 1; k <= 40; ++k)
        {
            const float u = k / 40.0f;
            const float amp = note >= 0 ? lvl * gap * 0.45f * std::sin (u * MathConstants<float>::pi)
                                          * std::sin ((float) frame * (0.9f + note * 0.02f) + v) : 0.0f;
            p.lineTo (x0 + (x1 - x0) * u, y + amp);
        }
        g.setColour (note < 0 ? t.stringOff.withAlpha (0.6f) : held ? t.stringOn : t.stringOn.withAlpha (0.45f));
        g.strokePath (p, PathStrokeType (note >= 0 ? 1.4f : 0.8f));
    }
}

// ---- Scope -------------------------------------------------------------------------------------

void Scope::paint (Graphics& g)
{
    const auto& t = owner.theme();
    auto r = getLocalBounds().toFloat();
    g.setColour (t.scopeBg);
    g.fillRoundedRectangle (r, t.corner * 0.6f);
    g.setColour (t.scope.withAlpha (0.12f));
    for (int i = 1; i < 4; ++i) g.drawHorizontalLine ((int) (r.getHeight() * i / 4), 4.0f, r.getWidth() - 4);

    proc.getEngine().copyScope (buf.data(), (int) buf.size());
    const int show = 900;
    int start = (int) buf.size() - show - 1;
    for (int i = start; i > 1; --i)
        if (buf[(size_t) i - 1] < 0 && buf[(size_t) i] >= 0) { start = i; break; }
    float pk = 0.05f;
    for (int i = 0; i < show; ++i) pk = jmax (pk, std::abs (buf[(size_t) (start + i)]));
    Path p;
    for (int i = 0; i < show; ++i)
    {
        const float x = r.getX() + 4 + (r.getWidth() - 8) * i / (float) (show - 1);
        const float y = r.getCentreY() - buf[(size_t) (start + i)] / pk * r.getHeight() * 0.42f;
        if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
    }
    g.setColour (t.scope.withAlpha (0.25f));
    g.strokePath (p, PathStrokeType (4.0f));
    g.setColour (t.scope);
    g.strokePath (p, PathStrokeType (1.6f));
}

// ---- Content ---------------------------------------------------------------------------------

ClatterKeysContent::ClatterKeysContent (ClatterKeysProcessor& p)
    : proc (p), pickups (p, *this), strings (p, *this), scope (p, *this),
      keyboard (p.keyboardState, MidiKeyboardComponent::horizontalKeyboard)
{
    setLookAndFeel (&lnf);

    addKnob ("BRIGHTNESS", "brightness", "How long the high harmonics ring, and the pickup tone. Low is woody, high is glassy.");
    addKnob ("MUTE", "mute", "The felt mute slider: damps the strings even while keys are held. Up high, every note is a short clack. "
                             "The mod wheel adds more.");
    addKnob ("DECAY", "decay", "How long a held string rings with Mute at zero (higher notes ring shorter, like a real string).");
    addKnob ("DRIFT", "drift", "Detune drift: each string sits slightly off and wanders a little, like an instrument that's been on tour.");
    addKnob ("TUNE", "tune", "Fine tune in cents.").slider.getProperties().set ("bipolar", true);
    addKnob ("HAMMER", "hammer", "Hammer hardness: soft is a round thud, hard is a sharp, bright clack with a little grit. Velocity adds to it.");
    addKnob ("VEL CURVE", "vel_curve", "Velocity curve: left is soft (easy to play loud), right is hard (you have to dig in).")
        .slider.getProperties().set ("bipolar", true);
    addKnob ("THUMP", "thump", "Key-up thump: the knock of the key and the felt landing on the string when you let go. "
                               "It's part of the choppy sound.");
    addKnob ("REL DAMP", "release_damp", "Release damping: how fast the felt stops the string after the key lifts. "
                                         "Short gives the clack, long lets notes hang.");
    addKnob ("VOICES", "polyphony", "Polyphony: how many strings can sound at once (6 to 16). The oldest string is stolen with a quick fade.");
    addKnob ("BEND", "bend_range", "Pitch wheel range in semitones.");
    addKnob ("DRIVE", "drive", "Output drive: from clean to a gritty amp push. Hit it hard before an auto-wah.");
    addKnob ("OUTPUT", "output", "Output level.").slider.getProperties().set ("bipolar", true);

    addAndMakeVisible (pickups);
    addAndMakeVisible (strings);
    addAndMakeVisible (scope);

    keyboard.setAvailableRange (24, 96);
    keyboard.setLowestVisibleKey (36);
    keyboard.setOctaveForMiddleC (4);
    keyboard.setKeyWidth ((W - 32) / 36.0f);
    addAndMakeVisible (keyboard);

    addAndMakeVisible (presetButton);
    presetButton.onClick = [this] { showPresetMenu(); };
    presetButton.setTooltip ("Presets");
    for (auto* b : { &prevButton, &nextButton, &saveButton }) addAndMakeVisible (*b);
    prevButton.onClick = [this] { proc.stepPreset (-1); };
    nextButton.onClick = [this] { proc.stepPreset (1); };
    saveButton.onClick = [this] { savePresetDialog(); };

    for (size_t i = 0; i < themes().size(); ++i) themeBox.addItem (themes()[i].name, (int) i + 1);
    themeBox.onChange = [this] { applyTheme (themeBox.getSelectedItemIndex()); };
    addAndMakeVisible (themeBox);
    themeBox.setTooltip ("UI theme");
    const float scales[] = { 0.75f, 1.0f, 1.25f, 1.5f };
    for (int i = 0; i < 4; ++i) scaleBox.addItem (String (roundToInt (scales[i] * 100)) + "%", i + 1);
    scaleBox.setSelectedItemIndex (proc.uiScale < 0.9f ? 0 : proc.uiScale < 1.1f ? 1 : proc.uiScale < 1.4f ? 2 : 3, dontSendNotification);
    scaleBox.onChange = [this, scales]
    {
        proc.uiScale = scales[jlimit (0, 3, scaleBox.getSelectedItemIndex())];
        if (onScaleChange) onScaleChange (proc.uiScale);
    };
    addAndMakeVisible (scaleBox);
    scaleBox.setTooltip ("UI size");

    voiceLabel.setJustificationType (Justification::centredRight);
    addAndMakeVisible (voiceLabel);

    themeBox.setSelectedItemIndex (jlimit (0, (int) themes().size() - 1, proc.themeIndex), dontSendNotification);
    applyTheme (themeBox.getSelectedItemIndex());
    setSize (W, H);
    startTimerHz (30);
}

ClatterKeysContent::~ClatterKeysContent()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

ClatterKeysContent::Knob& ClatterKeysContent::addKnob (const String& label, const char* paramId, const String& tip)
{
    auto k = std::make_unique<Knob>();
    k->label = label.trim();
    k->slider.setName (label);
    k->slider.setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
    k->slider.setTextBoxStyle (Slider::TextBoxBelow, false, 80, 16);
    k->slider.setRotaryParameters (MathConstants<float>::pi * 1.25f, MathConstants<float>::pi * 2.75f, true);
    k->slider.setTooltip (tip);
    k->slider.setPopupDisplayEnabled (false, false, this);
    addAndMakeVisible (k->slider);
    k->attach = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, paramId, k->slider);
    if (auto* p = proc.apvts.getParameter (paramId))
        k->slider.setDoubleClickReturnValue (true, p->convertFrom0to1 (p->getDefaultValue()));
    knobs.push_back (std::move (k));
    return *knobs.back();
}

ClatterKeysContent::Knob* ClatterKeysContent::knob (const String& label)
{
    for (auto& k : knobs) if (k->slider.getName() == label) return k.get();
    jassertfalse;
    return nullptr;
}

void ClatterKeysContent::placeKnobs (const std::vector<Knob*>& list, Rectangle<int> area)
{
    const int n = (int) list.size();
    const int w = area.getWidth() / jmax (1, n);
    for (int i = 0; i < n; ++i)
        list[(size_t) i]->slider.setBounds (Rectangle<int> (area.getX() + i * w, area.getY() + 16, w, area.getHeight() - 16).reduced (4, 0));
}

void ClatterKeysContent::resized()
{
    panels.clear();
    auto panel = [this] (const String& title, int x, int y, int w, int h) { panels.push_back ({ title, { x, y, w, h } }); return Rectangle<int> (x + 10, y + 26, w - 20, h - 34); };

    // header
    presetButton.setBounds (370, 16, 260, 32);
    prevButton.setBounds (334, 16, 32, 32);
    nextButton.setBounds (634, 16, 32, 32);
    saveButton.setBounds (672, 16, 64, 32);
    themeBox.setBounds (W - 250, 20, 140, 26);
    scaleBox.setBounds (W - 102, 20, 82, 26);

    const int knobH = 106;
    // row 1: pickups and string
    auto pu = panel ("PICKUPS", 16, 70, 452, 150);
    pickups.setBounds (pu.getX(), pu.getY() + 2, 330, pu.getHeight() - 2);
    knob ("BRIGHTNESS")->slider.setBounds (Rectangle<int> (pu.getX() + 342, pu.getY() + 16, pu.getWidth() - 342, knobH - 16));
    auto st = panel ("STRING", 480, 70, 504, 150);
    placeKnobs ({ knob ("MUTE"), knob ("DECAY"), knob ("DRIFT"), knob ("TUNE") }, st.withHeight (knobH));

    // row 2: hammer, output, strings display
    auto hm = panel ("HAMMER & KEY", 16, 232, 452, 150);
    placeKnobs ({ knob ("HAMMER"), knob ("VEL CURVE"), knob ("THUMP"), knob ("REL DAMP") }, hm.withHeight (knobH));
    auto out = panel ("OUTPUT", 480, 232, 504, 150);
    placeKnobs ({ knob ("VOICES"), knob ("BEND"), knob ("DRIVE"), knob ("OUTPUT") }, out.withWidth (300).withHeight (knobH));
    strings.setBounds (out.getX() + 308, out.getY() - 20, 92, out.getHeight() + 16);
    scope.setBounds (out.getX() + 406, out.getY() - 20, out.getWidth() - 406, out.getHeight() - 8);
    voiceLabel.setBounds (out.getX() + 406, out.getBottom() - 26, out.getWidth() - 406, 22);

    keyboard.setBounds (16, 394, W - 32, H - 394 - 12);
    background = {};
}

void ClatterKeysContent::paint (Graphics& g)
{
    const auto& t = theme();
    if (background.isNull())
    {
        background = Image (Image::ARGB, W, H, true);
        Graphics bg (background);
        lnf.paintBackdrop (bg, W, H);
    }
    g.drawImageAt (background, 0, 0);

    // logo: the name set in a row of little key caps
    {
        const String name ("CLATTER KEYS");
        float x = 18.0f;
        g.setFont (Font (FontOptions (20.0f, Font::bold)));
        for (int i = 0; i < name.length(); ++i)
        {
            if (name[i] == ' ') { x += 8.0f; continue; }
            auto r = Rectangle<float> (x, 13.0f, 22.0f, 30.0f);
            g.setColour (Colours::black.withAlpha (0.3f)); g.fillRoundedRectangle (r.translated (0, 2), 3.0f);
            g.setColour (t.knobFace); g.fillRoundedRectangle (r, 3.0f);
            g.setColour (t.knobFace.getPerceivedBrightness() > 0.5f ? Colour (0xff1a1410) : t.accent);
            g.drawText (String::charToString (name[i]), r.withTrimmedBottom (3).toNearestInt(), Justification::centred);
            x += 24.0f;
        }
    }
    g.setColour (t.textDim);
    g.setFont (Font (FontOptions (11.0f, Font::bold)).withExtraKerningFactor (0.2f));
    g.drawText ("STRUCK-STRING FUNK KEYS", 20, 48, 300, 14, Justification::centredLeft);

    for (const auto& p : panels)
    {
        auto r = p.bounds.toFloat();
        g.setColour (Colours::black.withAlpha (0.18f));
        g.fillRoundedRectangle (r.translated (0, 3), t.corner);
        g.setColour (t.panel);
        g.fillRoundedRectangle (r, t.corner);
        g.setColour (t.panelEdge);
        g.drawRoundedRectangle (r.reduced (0.5f), t.corner, 1.2f);
        g.setColour (t.accent);
        g.setFont (Font (FontOptions (12.0f, Font::bold)).withExtraKerningFactor (0.12f));
        g.drawText (p.title, p.bounds.getX() + 12, p.bounds.getY() + 6, p.bounds.getWidth() - 24, 16, Justification::centredLeft);
    }

    g.setFont (Font (FontOptions (11.0f, Font::bold)).withExtraKerningFactor (0.08f));
    for (const auto& k : knobs)
    {
        auto b = k->slider.getBounds();
        g.setColour (t.textDim);
        g.drawText (k->label, b.getX() - 6, b.getY() - 16, b.getWidth() + 12, 14, Justification::centred);
    }
}

void ClatterKeysContent::applyTheme (int index)
{
    index = jlimit (0, (int) themes().size() - 1, index);
    proc.themeIndex = index;
    lnf.setTheme (themes()[(size_t) index]);
    const auto& t = theme();
    for (auto& k : knobs)
    {
        k->slider.setColour (Slider::textBoxTextColourId, t.text);
        k->slider.setColour (Slider::textBoxOutlineColourId, Colours::transparentBlack);
    }
    voiceLabel.setColour (Label::textColourId, t.textDim);
    voiceLabel.setFont (Font (FontOptions (12.0f, Font::bold)));
    background = {};
    sendLookAndFeelChange();
    repaint();
}

void ClatterKeysContent::showPresetMenu()
{
    PopupMenu m;
    m.addSectionHeader ("Factory");
    const auto& f = factoryPresets();
    for (int i = 0; i < (int) f.size(); ++i) m.addItem (i + 1, f[(size_t) i].name, true, proc.getPresetName() == String (f[(size_t) i].name));
    const auto users = proc.userPresets();
    if (! users.isEmpty())
    {
        m.addSectionHeader ("User");
        for (int i = 0; i < users.size(); ++i) m.addItem (1000 + i, users[i].getFileNameWithoutExtension());
    }
    m.addSeparator();
    m.addItem (2000, "Reveal preset folder");
    m.showMenuAsync (PopupMenu::Options().withTargetComponent (presetButton), [this, users] (int r)
    {
        if (r >= 1 && r < 1000) proc.loadFactoryPreset (r - 1);
        else if (r >= 1000 && r < 2000) proc.loadUserPreset (users[r - 1000]);
        else if (r == 2000) { auto d = ClatterKeysProcessor::userPresetFolder(); d.createDirectory(); d.revealToUser(); }
    });
}

void ClatterKeysContent::savePresetDialog()
{
    saveWindow = std::make_unique<AlertWindow> ("Save preset", "Name:", MessageBoxIconType::NoIcon, this);
    saveWindow->addTextEditor ("name", proc.getPresetName());
    saveWindow->addButton ("Save", 1, KeyPress (KeyPress::returnKey));
    saveWindow->addButton ("Cancel", 0, KeyPress (KeyPress::escapeKey));
    saveWindow->enterModalState (true, ModalCallbackFunction::create ([this] (int r)
    {
        if (r == 1 && saveWindow != nullptr) proc.saveUserPreset (saveWindow->getTextEditorContents ("name"));
        saveWindow.reset();
    }), false);
}

void ClatterKeysContent::timerCallback()
{
    ++strings.frame;
    strings.repaint();
    scope.repaint();
    const auto name = proc.getPresetName();
    if (name != shownPreset) { shownPreset = name; presetButton.setButtonText (name); }
    const int poly = (int) proc.apvts.getRawParameterValue ("polyphony")->load();
    voiceLabel.setText (String (proc.getEngine().activeVoices()) + " / " + String (poly) + " strings", dontSendNotification);
}

// ---- Editor ----------------------------------------------------------------------------------

ClatterKeysEditor::ClatterKeysEditor (ClatterKeysProcessor& p) : AudioProcessorEditor (p), proc (p), content (p)
{
    addAndMakeVisible (content);
    content.onScaleChange = [this] (float s) { setScale (s); };
    setScale (proc.uiScale);
}

void ClatterKeysEditor::setScale (float s)
{
    content.setTransform (AffineTransform::scale (s));
    setSize (roundToInt (ClatterKeysContent::W * s), roundToInt (ClatterKeysContent::H * s));
}

void ClatterKeysEditor::resized() { content.setBounds (0, 0, ClatterKeysContent::W, ClatterKeysContent::H); }
} // namespace ck
