#include "PluginEditor.h"
#include "CapturePanel.h"
#include "ScopeView.h"
#include "BinaryData.h"

using namespace juce;

namespace
{
    ocean::dsp::reverb::Params ReverseParamRefsView (AudioProcessorValueTreeState& s)
    {
        ReverseParamRefs refs;
        refs.attach (s);
        return refs.read();
    }

    const StringArray kRateNames { "1/4", "1/8", "1/16", "1/32", "1/64" };

    void setParamGesture (RangedAudioParameter& p, float normalised)
    {
        p.beginChangeGesture();
        p.setValueNotifyingHost (normalised);
        p.endChangeGesture();
    }
}

//==============================================================================
// LookAndFeel
//==============================================================================
MoceanVocalFXEditor::LookAndFeel::LookAndFeel()
{
    setColour (Slider::textBoxTextColourId, Theme::text);
    setColour (Slider::textBoxOutlineColourId, Colours::transparentBlack);
    setColour (Slider::textBoxBackgroundColourId, Colours::transparentBlack);
    setColour (Label::textColourId, Theme::textDim);
    setColour (ToggleButton::textColourId, Theme::text);
    setColour (ToggleButton::tickColourId, Theme::accent);
    setColour (ComboBox::backgroundColourId, Theme::panelHi);
    setColour (ComboBox::textColourId, Theme::text);
    setColour (ComboBox::outlineColourId, Theme::outline);
    setColour (ComboBox::arrowColourId, Theme::accent);
    setColour (PopupMenu::backgroundColourId, Theme::panel);
    setColour (PopupMenu::textColourId, Theme::text);
    setColour (PopupMenu::highlightedBackgroundColourId, Theme::accent.withAlpha (0.3f));
    setColour (TooltipWindow::backgroundColourId, Theme::panelHi);
    setColour (TooltipWindow::textColourId, Theme::text);
    setColour (TooltipWindow::outlineColourId, Theme::accent.withAlpha (0.5f));
}

void MoceanVocalFXEditor::LookAndFeel::drawRotarySlider (Graphics& g, int x, int y, int w, int h, float pos,
                                                         float start, float end, Slider& s)
{
    auto bounds = Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (4.0f);
    auto radius = jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
    auto centre = bounds.getCentre();
    auto stroke = jmax (2.0f, radius * 0.16f);
    auto arcR   = radius - stroke * 0.5f;
    auto angle  = start + pos * (end - start);

    Path track;
    track.addCentredArc (centre.x, centre.y, arcR, arcR, 0.0f, start, end, true);
    g.setColour (Theme::outline);
    g.strokePath (track, PathStrokeType (stroke, PathStrokeType::curved, PathStrokeType::rounded));

    // Bipolar knobs (range crosses zero) fill from the middle.
    const bool bipolar = s.getMinimum() < 0.0 && s.getMaximum() > 0.0;
    const float from = bipolar ? start + (float) s.valueToProportionOfLength (0.0) * (end - start) : start;
    Path value;
    value.addCentredArc (centre.x, centre.y, arcR, arcR, 0.0f, jmin (from, angle), jmax (from, angle), true);
    g.setColour (s.isEnabled() ? Theme::accent : Theme::textDim);
    g.strokePath (value, PathStrokeType (stroke, PathStrokeType::curved, PathStrokeType::rounded));

    g.setColour (Theme::panelHi);
    g.fillEllipse (Rectangle<float> (radius * 1.15f, radius * 1.15f).withCentre (centre));
    g.setColour (Theme::text);
    g.drawLine (Line<float> (centre.getPointOnCircumference (radius * 0.12f, angle),
                             centre.getPointOnCircumference (radius * 0.5f, angle)), stroke * 0.55f);
}

void MoceanVocalFXEditor::LookAndFeel::drawComboBox (Graphics& g, int w, int h, bool, int, int, int, int, ComboBox& box)
{
    auto r = Rectangle<float> (0, 0, (float) w, (float) h).reduced (0.5f);
    g.setColour (Theme::panelHi);
    g.fillRoundedRectangle (r, 5.0f);
    g.setColour (box.hasKeyboardFocus (false) ? Theme::accent : Theme::outline);
    g.drawRoundedRectangle (r, 5.0f, 1.0f);

    Path arrow;
    const float ax = (float) w - 12.0f, ay = (float) h * 0.5f;
    arrow.addTriangle (ax - 4.0f, ay - 2.0f, ax + 4.0f, ay - 2.0f, ax, ay + 3.0f);
    g.setColour (Theme::accent);
    g.fillPath (arrow);
}

Font MoceanVocalFXEditor::LookAndFeel::getComboBoxFont (ComboBox& box)
{
    return Font (FontOptions (jlimit (10.0f, 14.0f, (float) box.getHeight() * 0.52f)));
}

void MoceanVocalFXEditor::LookAndFeel::positionComboBoxText (ComboBox& box, Label& label)
{
    label.setBounds (4, 1, box.getWidth() - 20, box.getHeight() - 2);
    label.setFont (getComboBoxFont (box));
}

void MoceanVocalFXEditor::LookAndFeel::drawToggleButton (Graphics& g, ToggleButton& b, bool highlighted, bool)
{
    auto r = b.getLocalBounds().toFloat().reduced (1.0f);
    const bool on = b.getToggleState();
    g.setColour (on ? Theme::accent.withAlpha (0.22f) : Theme::panelHi);
    g.fillRoundedRectangle (r, 5.0f);
    g.setColour (on ? Theme::accent : (highlighted ? Theme::textDim : Theme::outline));
    g.drawRoundedRectangle (r, 5.0f, 1.0f);
    g.setColour (on ? Theme::text : Theme::textDim);
    g.setFont (FontOptions (jmin (13.0f, r.getHeight() * 0.55f), Font::bold));
    g.drawText (b.getButtonText(), r, Justification::centred);
}

//==============================================================================
// StutterPad
//==============================================================================
StutterPad::StutterPad (RangedAudioParameter& h, MoceanVocalFXProcessor::UiStatus& s) : hold (h), status (s)
{
    setTooltip ("STUTTER: hold to stutter the vocal, release to return to the dry vocal. "
                "Automatable and MIDI-mappable (also responds to the MIDI note set below).");
    setMouseCursor (MouseCursor::PointingHandCursor);
}

void StutterPad::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (6.0f);
    const float d = jmin (r.getWidth(), r.getHeight());
    auto c = Rectangle<float> (d, d).withCentre (r.getCentre());

    const auto base = lit ? Theme::accent2 : (pressed ? Theme::accent : Theme::panelHi);
    g.setColour (base.withAlpha (lit ? 0.25f : 0.12f));
    g.fillEllipse (c.expanded (4.0f));
    g.setGradientFill (ColourGradient (base.brighter (0.25f), c.getCentreX(), c.getY(),
                                       base.darker (0.35f), c.getCentreX(), c.getBottom(), false));
    g.fillEllipse (c);
    g.setColour (lit ? Theme::accent2.brighter (0.4f) : Theme::accent);
    g.drawEllipse (c, 2.0f);

    g.setColour (Theme::text);
    g.setFont (FontOptions (d * 0.14f, Font::bold));
    g.drawText ("STUTTER", c, Justification::centred);
}

void StutterPad::mouseDown (const MouseEvent&)
{
    pressed = true;
    hold.beginChangeGesture();
    hold.setValueNotifyingHost (1.0f);
    repaint();
}

void StutterPad::mouseUp (const MouseEvent&)
{
    pressed = false;
    hold.setValueNotifyingHost (0.0f);
    hold.endChangeGesture();
    repaint();
}

void StutterPad::refresh()
{
    const bool nowLit = status.stutterActive.load();
    if (nowLit != lit) { lit = nowLit; repaint(); }
}

//==============================================================================
// StepSequencer
//==============================================================================
StepSequencer::StepSequencer (AudioProcessorValueTreeState& s) : apvts (s)
{
    for (int i = 0; i < 16; ++i)
    {
        onParams[(size_t) i]   = apvts.getParameter (ParamIDs::aStep (i));
        probParams[(size_t) i] = apvts.getParameter (ParamIDs::aProb (i));
    }
    stepsParam = apvts.getParameter (ParamIDs::aSteps);
    setTooltip ("Pattern: click a step to turn it on or off. Drag up or down on a step to set its chance (bar height). "
                "Used when Trigger is set to Pattern; each step is one Rate long and follows the host transport.");
}

int StepSequencer::numSteps() const { return stepsParam != nullptr && stepsParam->getValue() < 0.5f ? 8 : 16; }

Rectangle<float> StepSequencer::cellBounds (int i) const
{
    const float w = (float) getWidth() / 16.0f;
    return Rectangle<float> (w * (float) i, 0.0f, w, (float) getHeight()).reduced (2.0f);
}

int StepSequencer::stepAt (Point<float> p) const
{
    const int i = (int) (p.x / ((float) getWidth() / 16.0f));
    return isPositiveAndBelow (i, numSteps()) ? i : -1;
}

void StepSequencer::paint (Graphics& g)
{
    const int n = numSteps();
    for (int i = 0; i < 16; ++i)
    {
        auto r = cellBounds (i);
        const bool active = i < n;
        const bool on = active && onParams[(size_t) i]->getValue() > 0.5f;
        const float prob = probParams[(size_t) i]->getValue();

        g.setColour (i % 4 == 0 ? Theme::panelHi.brighter (0.06f) : Theme::panelHi);
        g.fillRoundedRectangle (r, 4.0f);
        if (on)
        {
            auto bar = r.withTrimmedTop (r.getHeight() * (1.0f - prob));
            g.setColour ((i == playing ? Theme::accent2 : Theme::accent).withAlpha (0.85f));
            g.fillRoundedRectangle (bar, 4.0f);
        }
        g.setColour (i == playing ? Theme::accent2 : Theme::outline);
        g.drawRoundedRectangle (r, 4.0f, i == playing ? 2.0f : 1.0f);
        if (! active)
        {
            g.setColour (Theme::background.withAlpha (0.65f));
            g.fillRoundedRectangle (r, 4.0f);
        }
    }
}

void StepSequencer::mouseDown (const MouseEvent& e)
{
    dragStep = stepAt (e.position);
    dragged = false;
    if (dragStep >= 0)
    {
        dragStartProb = probParams[(size_t) dragStep]->getValue();
        probParams[(size_t) dragStep]->beginChangeGesture();
    }
}

void StepSequencer::mouseDrag (const MouseEvent& e)
{
    if (dragStep < 0 || std::abs (e.getDistanceFromDragStartY()) < 3) return;
    dragged = true;
    const float v = jlimit (0.0f, 1.0f, dragStartProb - (float) e.getDistanceFromDragStartY() / (float) getHeight());
    probParams[(size_t) dragStep]->setValueNotifyingHost (v);
    repaint();
}

void StepSequencer::mouseUp (const MouseEvent&)
{
    if (dragStep < 0) return;
    probParams[(size_t) dragStep]->endChangeGesture();
    if (! dragged)
    {
        auto* p = onParams[(size_t) dragStep];
        setParamGesture (*p, p->getValue() > 0.5f ? 0.0f : 1.0f);
    }
    dragStep = -1;
    repaint();
}

//==============================================================================
// Editor
//==============================================================================
MoceanVocalFXEditor::MoceanVocalFXEditor (MoceanVocalFXProcessor& p)
    : AudioProcessorEditor (&p), processor (p),
      pad (*p.apvts.getParameter (ParamIDs::aHold), p.uiStatus),
      sequencer (p.apvts)
{
    setLookAndFeel (&lnf);

    // Global
    addKnob (ParamIDs::inGain,  "INPUT",  "Input gain into both effect modules");
    addKnob (ParamIDs::outGain, "OUTPUT", "Final output gain");
    addToggle (ParamIDs::aOn, "A  STUTTER", "Turn the Stutter module (A) on or off (click-free)");
    addToggle (ParamIDs::bOn, "B  REVERSE REVERB", "Turn the Reverse Reverb module (B) on or off");

    // Reverse reverb (module B)
    addCombo (ParamIDs::bMode, "MODE", "Swell Into Note: the swell rises into each word and peaks right as it starts "
                                       "(adds latency your DAW compensates on playback; not for live recording). "
                                       "Reversed Tail: zero latency; the reverb of what you just sang plays backwards, "
                                       "swelling into the next grid line.");
    addCombo (ParamIDs::bWindow, "LENGTH", "How long each swell is (synced to tempo). Longer = slower build. "
                                           "In Swell Into Note mode the latency is about 2.25 x this length.");
    addCombo (ParamIDs::bSwellOn, "SWELL ON", "Swell Into Note mode. Phrases: a swell only leads into a phrase that starts "
                                              "after a quieter stretch, peaking on its first word (the classic sound). "
                                              "Always: a swell before every window, a continuous reverse wash.");
    addCombo (ParamIDs::bTimeMode, "TIME", "Sync: length follows the host tempo. Free: length in milliseconds.");
    addKnob (ParamIDs::bWindowMs, "FREE LEN", "Swell length in Free mode (ms)");
    addKnob (ParamIDs::bSize, "SIZE", "Size of the reverb space");
    addKnob (ParamIDs::bDecay, "DECAY", "Reverb decay time (seconds). Longer decay = longer, smoother swell.");
    addKnob (ParamIDs::bPreDelay, "GAP", "Swell Into Note / Capture: a short gap between the swell's peak and the word. "
                                         "Reversed Tail: the reverb's pre-delay.");
    addKnob (ParamIDs::bDamp, "DAMPING", "Darkens the reverb tail inside the reverb (lower = darker)");
    addKnob (ParamIDs::bLowCut, "LOW CUT", "Removes low end from the swell so it doesn't muddy the vocal");
    addKnob (ParamIDs::bHighCut, "HIGH CUT", "Removes harsh highs from the swell");
    addKnob (ParamIDs::bMix, "MIX", "Level of the reverse swell (the dry vocal stays at full level)");
    addKnob (ParamIDs::bShape, "SHAPE", "0 = natural swell. Higher = stays quiet longer, then rushes into the word.");
    addKnob (ParamIDs::bXfade, "X-FADE", "Fade length at the edges of each swell (ms)");
    addKnob (ParamIDs::bFeedback, "FEEDBACK", "Feeds the swell back into the reverb for longer, layered washes");
    addKnob (ParamIDs::bWidth, "WIDTH", "Stereo width of the swell (0 = mono, 100% = natural, 150% = extra wide)");
    addCombo (ParamIDs::bTrem, "CHOP", "Chops the swell in time (1/8, 1/16, 1/32), the gated reverse-swell sound");
    addKnob (ParamIDs::bTremDepth, "CHOP AMT", "How deep the chop is");
    addCombo (ParamIDs::routing, "ROUTING", "A into B: the swell is built from the stutter output "
                                            "(a roll can swell). Parallel: both effects take the dry vocal.");

    // Stutter: trigger + timing
    addToggle (ParamIDs::aLatch, "LATCH", "Latch: keeps the stutter running until you switch it off. Automatable.");
    addNumber (ParamIDs::aMidiNote, "MIDI NOTE", "Playing this MIDI note triggers the stutter while the note is held "
                                                 "(route MIDI to the plugin in your DAW)");
    addCombo (ParamIDs::aTrigMode, "TRIGGER", "Manual: pad, latch or MIDI. Auto: Phrase End stutters the end of a line "
                                              "when the vocal drops below the threshold. Auto: Transient stutters the start "
                                              "of words. Pattern: the step sequencer below. The pad always works.");
    addCombo (ParamIDs::aRate, "RATE", "Length of each repeat (tempo-synced). Also the step length in Pattern mode.");
    addCombo (ParamIDs::aFeel, "FEEL", "Straight, triplet or dotted repeats");
    addCombo (ParamIDs::aRepeats, "REPEATS", "Hold: repeats while the pad/note is held. A number: plays that many "
                                             "repeats from one press (one-shot), and is used by the auto triggers.");
    addCombo (ParamIDs::aSource, "SLICE", "Live: the stutter grabs the word you're singing now "
                                          "(the first repeat is the live vocal). Just Sung: repeats the slice you just sang.");
    addCombo (ParamIDs::aQuantize, "QUANTIZE", "When the host is playing, waits for the next grid line before the "
                                               "stutter starts so repeats land on the beat");
    addCombo (ParamIDs::aTimeMode, "TIME", "Sync: rates follow the host tempo. Free: repeat length in milliseconds.");
    addKnob (ParamIDs::aFreeMs, "FREE TIME", "Repeat length in Free mode (ms)");

    // Shaping
    addKnob (ParamIDs::aDecay, "DECAY", "Volume drop per repeat (dB). 0 = every repeat at full volume.");
    addKnob (ParamIDs::aFadeIn, "BUILD", "Repeats start quieter and build up to full volume");
    addKnob (ParamIDs::aPitch, "PITCH", "Pitch change per repeat in semitones (up = riser, down = tape-drop)");
    addToggle (ParamIDs::aPitchGlide, "GLIDE", "Glide the pitch smoothly instead of stepping per repeat");
    addCombo (ParamIDs::aReverse, "REVERSE", "Play repeats backwards: all of them, or every other one");
    addKnob (ParamIDs::aGate, "GATE", "How much of each repeat is heard. Lower = choppier.");
    addKnob (ParamIDs::aSwing, "SWING", "Delays every other repeat for a swung, bouncy feel");
    addCombo (ParamIDs::aPanMode, "PAN", "Move repeats around the stereo field: ping-pong, random spread or sweep");
    addKnob (ParamIDs::aPanAmt, "PAN AMT", "How far the repeats are panned");
    addKnob (ParamIDs::aXfade, "SLICE FADE", "Crossfade at every slice edge (ms). Short = tight, long = smooth.");
    addKnob (ParamIDs::aHP, "LOW CUT", "High-pass filter on the stutter only (leftmost = off)");
    addKnob (ParamIDs::aLP, "HIGH CUT", "Low-pass filter on the stutter only (rightmost = off)");
    addKnob (ParamIDs::aMix, "MIX", "Level of the stutter");
    addToggle (ParamIDs::aDuck, "REPLACE DRY", "On: the stutter replaces the dry vocal while it plays. Off: layered on top.");

    // Roll
    addToggle (ParamIDs::aRampOn, "ROLL", "Build-up roll: the repeats speed up from Start rate to End rate "
                                          "(e.g. 1/8 to 1/32) over the roll length");
    addCombo (ParamIDs::aRampStart, "START", "Rate at the start of the roll");
    addCombo (ParamIDs::aRampEnd, "END", "Rate at the end of the roll");
    addCombo (ParamIDs::aRampLen, "LENGTH", "How long the roll takes to reach the end rate");
    addCombo (ParamIDs::aRampCurve, "CURVE", "Linear: even steps. Accelerate: stays slow then rushes. Decelerate: rushes then settles.");

    // Auto + pattern
    addKnob (ParamIDs::aThresh, "THRESHOLD", "Auto triggers: vocal level that counts as singing");
    addKnob (ParamIDs::aAutoHold, "HOLD", "Auto Phrase End: how long the vocal must stay below the threshold");
    addKnob (ParamIDs::aAutoRel, "RE-ARM", "Auto triggers: minimum time between two auto stutters");
    addCombo (ParamIDs::aSteps, "STEPS", "Pattern length: 8 or 16 steps");
    addNumber (ParamIDs::aSeed, "SEED", "Random seed for step chances. Same seed = same result on every playback/bounce.");

    addAndMakeVisible (pad);
    addAndMakeVisible (sequencer);
    capture = std::make_unique<CapturePanel> (p);
    addAndMakeVisible (*capture);
    scope = std::make_unique<ScopeView> (p);
    addAndMakeVisible (*scope);

    // Header: logo + preset browser
    logo = ImageCache::getFromMemory (MvfxAssets::ocean_logo_png, MvfxAssets::ocean_logo_pngSize);
    presetBox.setTooltip ("Presets: factory sounds first, then your own saved presets");
    prevPreset.setTooltip ("Previous preset");
    nextPreset.setTooltip ("Next preset");
    savePreset.setTooltip ("Save the current settings as your own preset");
    deletePreset.setTooltip ("Delete the selected user preset (factory presets can't be deleted)");
    for (auto* b : { &prevPreset, &nextPreset, &savePreset, &deletePreset })
    {
        b->setColour (TextButton::buttonColourId, Theme::panelHi);
        b->setColour (TextButton::textColourOffId, Theme::text);
        addAndMakeVisible (*b);
    }
    addAndMakeVisible (presetBox);
    presetBox.onChange = [this]
    {
        const int id = presetBox.getSelectedId();
        if (id <= 0) return;
        if (id < 1000) processor.presets.loadFactory (id - 1);
        else           processor.presets.loadUser (presetBox.getItemText (presetBox.indexOfItemId (id)));
        shownPreset = processor.presets.currentName();
    };
    prevPreset.onClick   = [this] { stepPreset (-1); };
    nextPreset.onClick   = [this] { stepPreset (+1); };
    savePreset.onClick   = [this] { askSavePreset(); };
    deletePreset.onClick = [this] { askDeletePreset(); };
    refreshPresetList();

    setResizable (true, true);
    setResizeLimits (baseWidth * 3 / 4, baseHeight * 3 / 4, baseWidth * 2, baseHeight * 2);
    if (auto* c = getConstrainer())
        c->setFixedAspectRatio ((double) baseWidth / (double) baseHeight);
    setSize (baseWidth, baseHeight);

    startTimerHz (30);
}

MoceanVocalFXEditor::~MoceanVocalFXEditor()
{
    stopTimer();
    capture.reset();
    scope.reset();
    setLookAndFeel (nullptr);
}

MoceanVocalFXEditor::Cell& MoceanVocalFXEditor::addKnob (const String& id, const String& name, const String& tip)
{
    auto c = std::make_unique<Cell>();
    c->id = id;
    auto s = std::make_unique<Slider> (Slider::RotaryHorizontalVerticalDrag, Slider::TextBoxBelow);
    s->setTooltip (tip);
    s->setPopupDisplayEnabled (true, true, this);
    c->sliderAtt = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (processor.apvts, id, *s);
    c->control = std::move (s);
    c->label = std::make_unique<Label> (id + "_l", name);
    c->label->setJustificationType (Justification::centred);
    addAndMakeVisible (*c->label);
    addAndMakeVisible (*c->control);
    cells.push_back (std::move (c));
    return *cells.back();
}

MoceanVocalFXEditor::Cell& MoceanVocalFXEditor::addNumber (const String& id, const String& name, const String& tip)
{
    auto& c = addKnob (id, name, tip);
    auto* s = static_cast<Slider*> (c.control.get());
    s->setSliderStyle (Slider::IncDecButtons);
    s->setTextBoxStyle (Slider::TextBoxLeft, false, 54, 20);
    s->setColour (TextButton::buttonColourId, Theme::panelHi);
    s->setColour (TextButton::textColourOffId, Theme::accent);
    return c;
}

MoceanVocalFXEditor::Cell& MoceanVocalFXEditor::addCombo (const String& id, const String& name, const String& tip)
{
    auto c = std::make_unique<Cell>();
    c->id = id;
    auto box = std::make_unique<ComboBox>();
    box->setTooltip (tip);
    if (auto* choice = dynamic_cast<AudioParameterChoice*> (processor.apvts.getParameter (id)))
        box->addItemList (choice->choices, 1);
    c->comboAtt = std::make_unique<AudioProcessorValueTreeState::ComboBoxAttachment> (processor.apvts, id, *box);
    c->control = std::move (box);
    c->label = std::make_unique<Label> (id + "_l", name);
    c->label->setJustificationType (Justification::centred);
    addAndMakeVisible (*c->label);
    addAndMakeVisible (*c->control);
    cells.push_back (std::move (c));
    return *cells.back();
}

MoceanVocalFXEditor::Cell& MoceanVocalFXEditor::addToggle (const String& id, const String& name, const String& tip)
{
    auto c = std::make_unique<Cell>();
    c->id = id;
    auto b = std::make_unique<ToggleButton> (name);
    b->setTooltip (tip);
    c->buttonAtt = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment> (processor.apvts, id, *b);
    c->control = std::move (b);
    addAndMakeVisible (*c->control);
    cells.push_back (std::move (c));
    return *cells.back();
}

MoceanVocalFXEditor::Cell* MoceanVocalFXEditor::find (const String& id)
{
    for (auto& c : cells)
        if (c->id == id) return c.get();
    return nullptr;
}

void MoceanVocalFXEditor::layoutRow (Rectangle<float> row, const StringArray& ids, float s)
{
    const float w = row.getWidth() / (float) ids.size();
    for (auto& id : ids)
    {
        auto cellR = row.removeFromLeft (w).reduced (4.0f * s, 2.0f * s);
        auto* c = find (id);
        if (c == nullptr) continue;

        if (auto* slider = dynamic_cast<Slider*> (c->control.get()))
        {
            if (slider->getSliderStyle() == Slider::IncDecButtons)
            {
                c->label->setBounds (cellR.removeFromTop (14.0f * s).toNearestInt());
                c->label->setFont (FontOptions (11.0f * s, Font::bold));
                slider->setBounds (cellR.withSizeKeepingCentre (cellR.getWidth(), 24.0f * s).toNearestInt());
                continue;
            }
            c->label->setBounds (cellR.removeFromTop (14.0f * s).toNearestInt());
            c->label->setFont (FontOptions (11.0f * s, Font::bold));
            slider->setTextBoxStyle (Slider::TextBoxBelow, false, (int) (cellR.getWidth()), (int) (16.0f * s));
            slider->setBounds (cellR.toNearestInt());
        }
        else if (auto* box = dynamic_cast<ComboBox*> (c->control.get()))
        {
            c->label->setBounds (cellR.removeFromTop (14.0f * s).toNearestInt());
            c->label->setFont (FontOptions (11.0f * s, Font::bold));
            box->setBounds (cellR.withSizeKeepingCentre (cellR.getWidth(), 24.0f * s).toNearestInt());
        }
        else
        {
            c->control->setBounds (cellR.withSizeKeepingCentre (cellR.getWidth(), 26.0f * s).toNearestInt());
        }
    }
}

void MoceanVocalFXEditor::refreshPresetList()
{
    presetBox.clear (dontSendNotification);
    auto& pm = processor.presets;
    presetBox.addSectionHeading ("Factory");
    for (int i = 0; i < pm.numFactory(); ++i)
        presetBox.addItem (pm.factoryName (i), i + 1);
    const auto user = pm.userPresetNames();
    if (! user.isEmpty())
    {
        presetBox.addSeparator();
        presetBox.addSectionHeading ("My Presets");
        for (int i = 0; i < user.size(); ++i)
            presetBox.addItem (user[i], 1000 + i);
    }

    shownPreset = pm.currentName();
    int selected = 0;
    for (int i = 0; i < presetBox.getNumItems(); ++i)
        if (presetBox.getItemText (i) == shownPreset) selected = presetBox.getItemId (i);
    if (selected != 0) presetBox.setSelectedId (selected, dontSendNotification);
    else               presetBox.setText (shownPreset, dontSendNotification);
    deletePreset.setEnabled (selected >= 1000);
}

void MoceanVocalFXEditor::stepPreset (int delta)
{
    const int n = presetBox.getNumItems();
    if (n == 0) return;
    int idx = presetBox.getSelectedItemIndex();
    idx = idx < 0 ? 0 : (idx + delta + n) % n;
    presetBox.setSelectedItemIndex (idx, sendNotificationSync);
    refreshPresetList();
}

void MoceanVocalFXEditor::askSavePreset()
{
    auto* w = new AlertWindow ("Save preset", "Name your preset:", MessageBoxIconType::NoIcon, this);
    w->addTextEditor ("name", processor.presets.currentName() == "Init" ? String() : processor.presets.currentName());
    w->addButton ("Save", 1, KeyPress (KeyPress::returnKey));
    w->addButton ("Cancel", 0, KeyPress (KeyPress::escapeKey));
    Component::SafePointer<MoceanVocalFXEditor> safe (this);
    w->enterModalState (true, ModalCallbackFunction::create ([safe, w] (int result)
    {
        if (result != 1 || safe == nullptr) return;
        const auto r = safe->processor.presets.saveUser (w->getTextEditorContents ("name"));
        if (r.failed())
            AlertWindow::showMessageBoxAsync (MessageBoxIconType::WarningIcon, "Couldn't save", r.getErrorMessage());
        safe->refreshPresetList();
    }), true);
}

void MoceanVocalFXEditor::askDeletePreset()
{
    if (presetBox.getSelectedId() < 1000) return;
    const auto name = presetBox.getText();
    Component::SafePointer<MoceanVocalFXEditor> safe (this);
    deleteBox = AlertWindow::showScopedAsync (
        MessageBoxOptions{}.withIconType (MessageBoxIconType::QuestionIcon)
                           .withTitle ("Delete preset")
                           .withMessage ("Delete \"" + name + "\"? This can't be undone.")
                           .withButton ("Delete", 1)
                           .withButton ("Cancel", 0)
                           .withAssociatedComponent (this),
        [safe, name] (int result)
        {
            if (result != 1 || safe == nullptr) return;
            safe->processor.presets.deleteUser (name);
            safe->processor.presets.setCurrentName (name + " (deleted)");
            safe->refreshPresetList();
        });
}

void MoceanVocalFXEditor::paint (Graphics& g)
{
    const float s = (float) getWidth() / (float) baseWidth;
    g.fillAll (Theme::background);

    if (logo.isValid())
        g.drawImage (logo, logoArea, RectanglePlacement::centred | RectanglePlacement::onlyReduceInSize);
    {
        auto t = titleArea;
        g.setColour (Theme::text);
        g.setFont (FontOptions (22.0f * s, Font::bold));
        g.drawText ("MOCEAN VOCAL FX 1", t.removeFromTop (t.getHeight() * 0.58f), Justification::bottomLeft);
        g.setColour (Theme::accent);
        g.setFont (FontOptions (12.0f * s));
        g.drawText ("STUTTER  /  REVERSE REVERB   |   MIKEY OCEAN", t, Justification::topLeft);
    }

    for (auto* r : { &sectionA, &sectionB })
    {
        g.setColour (Theme::panel);
        g.fillRoundedRectangle (*r, 10.0f * s);
        g.setColour (Theme::outline);
        g.drawRoundedRectangle (*r, 10.0f * s, 1.0f);
    }

    // Section dividers / sub-headings in A
    g.setColour (Theme::textDim);
    g.setFont (FontOptions (10.5f * s, Font::bold));
    for (auto* list : { &headings, &headingsB })
    for (auto& h : *list)
    {
        g.setColour (Theme::accent.withAlpha (0.8f));
        g.drawText (h.first, h.second, Justification::centredLeft);
        g.setColour (Theme::outline);
        g.drawHorizontalLine ((int) h.second.getCentreY(), h.second.getX() + 110 * s, h.second.getRight());
    }

    g.setColour (processor.uiStatus.stutterActive.load() ? Theme::accent2 : Theme::textDim);
    g.setFont (FontOptions (12.0f * s, Font::bold));
    g.drawText (statusText, statusArea, Justification::centredRight);

    g.setColour (Theme::textDim);
    g.setFont (FontOptions (11.0f * s, Font::bold));
    g.drawText (latencyText, latencyArea, Justification::centredRight);
    if (swellLevel > 0.002f)
    {
        g.setColour (Theme::accent.withAlpha (jlimit (0.15f, 1.0f, swellLevel * 4.0f)));
        g.fillEllipse (latencyArea.withWidth (latencyArea.getHeight()).reduced (5.0f * s));
    }
}

void MoceanVocalFXEditor::resized()
{
    const float s = (float) getWidth() / (float) baseWidth;
    auto area = getLocalBounds().toFloat();

    auto header = area.removeFromTop (76 * s);
    layoutRow (header.removeFromRight (180 * s).reduced (0, 2 * s), { ParamIDs::inGain, ParamIDs::outGain }, s);
    {
        auto h = header.reduced (16 * s, 8 * s);
        logoArea = h.removeFromLeft (64 * s);
        h.removeFromLeft (12 * s);
        titleArea = h.removeFromLeft (330 * s);
        auto bar = h.withSizeKeepingCentre (jmin (h.getWidth(), 470 * s), 30 * s);
        prevPreset.setBounds (bar.removeFromLeft (30 * s).toNearestInt());
        bar.removeFromLeft (4 * s);
        deletePreset.setBounds (bar.removeFromRight (70 * s).toNearestInt());
        bar.removeFromRight (4 * s);
        savePreset.setBounds (bar.removeFromRight (56 * s).toNearestInt());
        bar.removeFromRight (4 * s);
        nextPreset.setBounds (bar.removeFromRight (30 * s).toNearestInt());
        bar.removeFromRight (4 * s);
        presetBox.setBounds (bar.toNearestInt());
    }
    for (auto* id : { ParamIDs::inGain, ParamIDs::outGain })
        if (auto* c = find (id))
            static_cast<Slider*> (c->control.get())->setTextBoxStyle (Slider::NoTextBox, false, 0, 0);

    area = area.reduced (14 * s, 6 * s);
    area.removeFromBottom (6 * s);
    capture->setScale (s);
    capture->setBounds (area.removeFromBottom (128 * s).toNearestInt());
    area.removeFromBottom (10 * s);
    scope->setBounds (area.removeFromBottom (86 * s).toNearestInt());
    area.removeFromBottom (10 * s);
    sectionA = area.removeFromLeft (area.getWidth() * 0.70f);
    area.removeFromLeft (12 * s);
    sectionB = area;

    // Section B
    {
        auto b = sectionB.reduced (12 * s, 10 * s);
        if (auto* c = find (ParamIDs::bOn))
            c->control->setBounds (b.removeFromTop (28 * s).removeFromLeft (190 * s).toNearestInt());
        latencyArea = b.removeFromTop (16 * s);
        auto headingB = [&] (const String& t)
        {
            headings.push_back ({ t, b.removeFromTop (16 * s) });
            b.removeFromTop (2 * s);
        };
        headingsB.clear();
        const auto before = headings.size();
        headingB ("SWELL");
        {
            auto row = b.removeFromTop (46 * s);
            layoutRow (row.removeFromLeft (row.getWidth() * 0.46f), { ParamIDs::bMode }, s);
            layoutRow (row.removeFromLeft (row.getWidth() * 0.55f), { ParamIDs::bSwellOn }, s);
            layoutRow (row, { ParamIDs::bWindow }, s);
        }
        b.removeFromTop (4 * s);
        layoutRow (b.removeFromTop (80 * s), { ParamIDs::bMix, ParamIDs::bShape, ParamIDs::bTimeMode, ParamIDs::bWindowMs }, s);
        b.removeFromTop (12 * s);
        headingB ("SPACE");
        layoutRow (b.removeFromTop (80 * s), { ParamIDs::bSize, ParamIDs::bDecay, ParamIDs::bPreDelay, ParamIDs::bDamp }, s);
        b.removeFromTop (10 * s);
        layoutRow (b.removeFromTop (80 * s), { ParamIDs::bLowCut, ParamIDs::bHighCut, ParamIDs::bWidth, ParamIDs::bXfade }, s);
        b.removeFromTop (12 * s);
        headingB ("MOTION & ROUTING");
        layoutRow (b.removeFromTop (80 * s), { ParamIDs::bFeedback, ParamIDs::bTrem, ParamIDs::bTremDepth, ParamIDs::routing }, s);
        for (auto i = before; i < headings.size(); ++i) headingsB.push_back (headings[i]);
        headings.resize (before);
    }

    // Section A
    auto a = sectionA.reduced (12 * s, 10 * s);
    auto top = a.removeFromTop (28 * s);
    if (auto* c = find (ParamIDs::aOn))
        c->control->setBounds (top.removeFromLeft (150 * s).toNearestInt());
    statusArea = top;

    auto patternArea = a.removeFromBottom (96 * s);
    auto left = a.removeFromLeft (200 * s);

    // Pad column
    pad.setBounds (left.removeFromTop (190 * s).toNearestInt());
    left.removeFromTop (6 * s);
    if (auto* c = find (ParamIDs::aLatch))
        c->control->setBounds (left.removeFromTop (28 * s).reduced (20 * s, 0).toNearestInt());
    left.removeFromTop (8 * s);
    layoutRow (left.removeFromTop (44 * s), { ParamIDs::aMidiNote }, s);
    left.removeFromTop (8 * s);
    layoutRow (left.removeFromTop (44 * s), { ParamIDs::aTrigMode }, s);

    // Right-hand rows
    headings.clear();
    auto heading = [&] (const String& t)
    {
        headings.push_back ({ t, a.removeFromTop (16 * s) });
        a.removeFromTop (2 * s);
    };

    a.removeFromLeft (12 * s);
    heading ("TIMING");
    layoutRow (a.removeFromTop (46 * s), { ParamIDs::aRate, ParamIDs::aFeel, ParamIDs::aRepeats, ParamIDs::aSource,
                                           ParamIDs::aQuantize, ParamIDs::aTimeMode }, s);
    a.removeFromTop (8 * s);
    heading ("SHAPE");
    layoutRow (a.removeFromTop (78 * s), { ParamIDs::aDecay, ParamIDs::aFadeIn, ParamIDs::aPitch, ParamIDs::aGate,
                                           ParamIDs::aSwing, ParamIDs::aFreeMs, ParamIDs::aMix }, s);
    auto toggles = a.removeFromTop (22 * s);
    layoutRow (toggles.removeFromLeft (toggles.getWidth() * 0.5f), { ParamIDs::aPitchGlide, ParamIDs::aDuck }, s);
    a.removeFromTop (8 * s);
    heading ("TONE & SPACE");
    layoutRow (a.removeFromTop (78 * s), { ParamIDs::aReverse, ParamIDs::aPanMode, ParamIDs::aPanAmt, ParamIDs::aXfade,
                                           ParamIDs::aHP, ParamIDs::aLP }, s);
    a.removeFromTop (8 * s);
    heading ("BUILD-UP ROLL");
    layoutRow (a.removeFromTop (46 * s), { ParamIDs::aRampOn, ParamIDs::aRampStart, ParamIDs::aRampEnd,
                                           ParamIDs::aRampLen, ParamIDs::aRampCurve }, s);
    a.removeFromTop (8 * s);
    heading ("AUTO TRIGGER");
    layoutRow (a.removeFromTop (78 * s), { ParamIDs::aThresh, ParamIDs::aAutoHold, ParamIDs::aAutoRel, "", "", "" }, s);

    // Pattern
    { auto hr = patternArea.removeFromTop (16 * s); headings.push_back ({ "PATTERN", hr }); }
    auto patternCtrls = patternArea.removeFromRight (170 * s);
    layoutRow (patternCtrls.removeFromTop (patternCtrls.getHeight() * 0.5f), { ParamIDs::aSteps }, s);
    layoutRow (patternCtrls, { ParamIDs::aSeed }, s);
    sequencer.setBounds (patternArea.reduced (4 * s).toNearestInt());
}

void MoceanVocalFXEditor::timerCallback()
{
    pad.refresh();
    sequencer.setPlayingStep (processor.uiStatus.patternStep.load());
    sequencer.repaint();   // reflect host automation of steps/chances

    String t;
    if (processor.uiStatus.stutterActive.load())
    {
        const int r = processor.uiStatus.repeatIndex.load();
        const int rate = jlimit (0, 4, processor.uiStatus.rateIndex.load());
        t << "STUTTERING  |  REPEAT " << (r + 1) << "  |  " << kRateNames[rate];
    }
    else
    {
        t << (processor.uiStatus.hostPlaying.load() ? "PLAYING" : "STOPPED") << "  |  "
          << String (processor.uiStatus.bpm.load(), 1) << " BPM";
    }
    if (t != statusText)
    {
        statusText = t;
        repaint (statusArea.toNearestInt().expanded (2));
    }

    // Preset name (sessions or host program changes can change it)
    if (processor.presets.currentName() != shownPreset)
        refreshPresetList();

    // Module B status
    {
        const bool running = processor.uiStatus.prepared.load();
        const double sr = running ? processor.getSampleRate() : 48000.0;
        // Before audio starts (no prepareToPlay yet), show what the current settings will need.
        const int lat = running ? processor.uiStatus.latencySamples.load()
                                : ocean::dsp::reverb::ReverseReverb::latencyFor (ReverseParamRefsView (processor.apvts), sr,
                                                                                 processor.captureTempo());
        String lt = lat > 0 ? "LATENCY " + String (lat / sr, 2) + " s  (DAW compensates)" : "ZERO LATENCY";
        const float lvl = processor.uiStatus.swellLevel.load();
        if (lt != latencyText || std::abs (lvl - swellLevel) > 0.01f)
        {
            latencyText = lt;
            swellLevel = lvl;
            repaint (latencyArea.toNearestInt().expanded (2));
        }
        if (auto* c = find (ParamIDs::bWindowMs))
            c->control->setEnabled (processor.apvts.getRawParameterValue (ParamIDs::bTimeMode)->load() > 0.5f);
        if (auto* c = find (ParamIDs::bSwellOn))
            c->control->setEnabled (processor.apvts.getRawParameterValue (ParamIDs::bMode)->load() < 0.5f);
        if (auto* c = find (ParamIDs::bTremDepth))
            c->control->setEnabled (processor.apvts.getRawParameterValue (ParamIDs::bTrem)->load() > 0.5f);
    }

    // Free-time knob only matters in Free mode
    if (auto* c = find (ParamIDs::aFreeMs))
        c->control->setEnabled (processor.apvts.getRawParameterValue (ParamIDs::aTimeMode)->load() > 0.5f);
}
