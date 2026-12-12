#include "PluginEditor.h"

using namespace juce;

MoceanVocalFXEditor::LookAndFeel::LookAndFeel()
{
    setColour (Slider::textBoxTextColourId, Theme::text);
    setColour (Slider::textBoxOutlineColourId, Colours::transparentBlack);
    setColour (Label::textColourId, Theme::textDim);
    setColour (ToggleButton::textColourId, Theme::text);
    setColour (ToggleButton::tickColourId, Theme::accent);
    setColour (TooltipWindow::backgroundColourId, Theme::panel);
    setColour (TooltipWindow::textColourId, Theme::text);
}

void MoceanVocalFXEditor::LookAndFeel::drawRotarySlider (Graphics& g, int x, int y, int w, int h, float pos,
                                                         float start, float end, Slider&)
{
    auto bounds  = Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (6.0f);
    auto radius  = jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
    auto centre  = bounds.getCentre();
    auto stroke  = radius * 0.14f;
    auto arcR    = radius - stroke * 0.5f;
    auto angle   = start + pos * (end - start);

    Path track;
    track.addCentredArc (centre.x, centre.y, arcR, arcR, 0.0f, start, end, true);
    g.setColour (Theme::outline);
    g.strokePath (track, PathStrokeType (stroke, PathStrokeType::curved, PathStrokeType::rounded));

    Path value;
    value.addCentredArc (centre.x, centre.y, arcR, arcR, 0.0f, start, angle, true);
    g.setColour (Theme::accent);
    g.strokePath (value, PathStrokeType (stroke, PathStrokeType::curved, PathStrokeType::rounded));

    g.setColour (Theme::panel.brighter (0.15f));
    g.fillEllipse (Rectangle<float> (radius * 1.2f, radius * 1.2f).withCentre (centre));

    auto tip = centre.getPointOnCircumference (radius * 0.5f, angle);
    g.setColour (Theme::text);
    g.drawLine (Line<float> (centre.getPointOnCircumference (radius * 0.15f, angle), tip), stroke * 0.6f);
}

MoceanVocalFXEditor::MoceanVocalFXEditor (MoceanVocalFXProcessor& p)
    : AudioProcessorEditor (&p), processor (p)
{
    setLookAndFeel (&lnf);

    auto setupKnob = [this] (Slider& s, Label& l, const String& name, const String& tip)
    {
        s.setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
        s.setTextBoxStyle (Slider::TextBoxBelow, false, 70, 18);
        s.setTooltip (tip);
        addAndMakeVisible (s);
        l.setText (name, dontSendNotification);
        l.setJustificationType (Justification::centred);
        addAndMakeVisible (l);
    };

    setupKnob (inGainKnob,  inGainLabel,  "INPUT",  "Input gain into both effect modules");
    setupKnob (outGainKnob, outGainLabel, "OUTPUT", "Final output gain");

    aOnButton.setTooltip ("Turn the Stutter module (A) on or off");
    bOnButton.setTooltip ("Turn the Reverse Reverb module (B) on or off");
    addAndMakeVisible (aOnButton);
    addAndMakeVisible (bOnButton);

    inGainAtt  = std::make_unique<SliderAttachment> (processor.apvts, ParamIDs::inGain,  inGainKnob);
    outGainAtt = std::make_unique<SliderAttachment> (processor.apvts, ParamIDs::outGain, outGainKnob);
    aOnAtt     = std::make_unique<ButtonAttachment> (processor.apvts, ParamIDs::aOn, aOnButton);
    bOnAtt     = std::make_unique<ButtonAttachment> (processor.apvts, ParamIDs::bOn, bOnButton);

    setResizable (true, true);
    setResizeLimits (baseWidth * 3 / 4, baseHeight * 3 / 4, baseWidth * 2, baseHeight * 2);
    if (auto* c = getConstrainer())
        c->setFixedAspectRatio ((double) baseWidth / (double) baseHeight);
    setSize (baseWidth, baseHeight);
}

MoceanVocalFXEditor::~MoceanVocalFXEditor()
{
    setLookAndFeel (nullptr);
}

void MoceanVocalFXEditor::paint (Graphics& g)
{
    const float s = (float) getWidth() / (float) baseWidth;
    g.fillAll (Theme::background);

    // Header
    g.setColour (Theme::text);
    g.setFont (FontOptions (22.0f * s, Font::bold));
    g.drawText ("MOCEAN VOCAL FX 1", Rectangle<float> (20 * s, 10 * s, 400 * s, 34 * s), Justification::centredLeft);
    g.setColour (Theme::accent);
    g.setFont (FontOptions (12.0f * s));
    g.drawText ("STUTTER  /  REVERSE REVERB", Rectangle<float> (20 * s, 38 * s, 400 * s, 16 * s), Justification::centredLeft);

    for (auto* r : { &sectionA, &sectionB })
    {
        g.setColour (Theme::panel);
        g.fillRoundedRectangle (*r, 10.0f * s);
        g.setColour (Theme::outline);
        g.drawRoundedRectangle (*r, 10.0f * s, 1.0f);
    }

    g.setColour (Theme::textDim);
    g.setFont (FontOptions (13.0f * s));
    g.drawText ("A", sectionA.reduced (14 * s).removeFromTop (20 * s), Justification::topRight);
    g.drawText ("B", sectionB.reduced (14 * s).removeFromTop (20 * s), Justification::topRight);
    g.drawText ("Stutter engine arrives in Phase 2", sectionA, Justification::centred);
    g.drawText ("Reverse reverb arrives in Phase 3", sectionB, Justification::centred);
}

void MoceanVocalFXEditor::resized()
{
    const float s = (float) getWidth() / (float) baseWidth;
    auto area = getLocalBounds().toFloat();

    auto header = area.removeFromTop (64 * s);
    auto knobs  = header.removeFromRight (220 * s);
    auto k1 = knobs.removeFromLeft (110 * s).reduced (4 * s);
    auto k2 = knobs.reduced (4 * s);
    inGainLabel.setBounds  (k1.removeFromBottom (14 * s).toNearestInt());
    outGainLabel.setBounds (k2.removeFromBottom (14 * s).toNearestInt());
    inGainKnob.setBounds  (k1.toNearestInt());
    outGainKnob.setBounds (k2.toNearestInt());
    inGainKnob.setTextBoxStyle  (Slider::NoTextBox, false, 0, 0);
    outGainKnob.setTextBoxStyle (Slider::NoTextBox, false, 0, 0);

    area = area.reduced (16 * s, 8 * s);
    area.removeFromBottom (8 * s);
    sectionA = area.removeFromLeft (area.getWidth() * 0.5f - 6 * s);
    area.removeFromLeft (12 * s);
    sectionB = area;

    aOnButton.setBounds (sectionA.reduced (12 * s).removeFromTop (24 * s).withWidth (160 * s).toNearestInt());
    bOnButton.setBounds (sectionB.reduced (12 * s).removeFromTop (24 * s).withWidth (200 * s).toNearestInt());
}
