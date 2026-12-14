#include "PluginEditor.h"
#include "CapturePanel.h"
#include "ScopeView.h"
#include "BinaryData.h"
#include <ocean/dsp/core/Utilities.h>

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
namespace
{
    float hash01 (uint64_t a, uint64_t b) { return (float) ocean::dsp::hashToUnit (a, b); }

    /** The water surface across a vessel of radius vr centred on c. */
    Path waterPath (Point<float> c, float vr, float level, float amp, float phase, float tilt, float freq)
    {
        Path p;
        const float bottom = c.y + vr + 2.0f, left = c.x - vr - 2.0f, right = c.x + vr + 2.0f;
        constexpr int N = 28;
        for (int i = 0; i <= N; ++i)
        {
            const float t = (float) i / N;
            const float x = left + (right - left) * t;
            const float y = level + amp * std::sin (phase + t * MathConstants<float>::twoPi * freq)
                          + tilt * (x - c.x) * 0.35f;
            if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
        }
        p.lineTo (right, bottom);
        p.lineTo (left, bottom);
        p.closeSubPath();
        return p;
    }
}

MoceanVocalFXEditor::LookAndFeel::LookAndFeel()
{
    regular  = Typeface::createSystemTypefaceFor (MvfxAssets::InterRegular_ttf, MvfxAssets::InterRegular_ttfSize);
    semibold = Typeface::createSystemTypefaceFor (MvfxAssets::InterSemiBold_ttf, MvfxAssets::InterSemiBold_ttfSize);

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
    setColour (PopupMenu::headerTextColourId, Theme::accent);
    setColour (PopupMenu::highlightedBackgroundColourId, Theme::accent.withAlpha (0.25f));
    setColour (PopupMenu::highlightedTextColourId, Theme::text);
    setColour (TooltipWindow::backgroundColourId, Theme::panelHi);
    setColour (TooltipWindow::textColourId, Theme::text);
    setColour (TooltipWindow::outlineColourId, Theme::accent.withAlpha (0.5f));
    setColour (TextButton::buttonColourId, Theme::panelHi);
    setColour (TextButton::textColourOffId, Theme::text);
    setColour (AlertWindow::backgroundColourId, Theme::panel);
    setColour (AlertWindow::textColourId, Theme::text);
    setColour (AlertWindow::outlineColourId, Theme::outline);
    setColour (TextEditor::backgroundColourId, Theme::background);
    setColour (TextEditor::outlineColourId, Theme::outline);
    setColour (TextEditor::focusedOutlineColourId, Theme::accent);

    // All text in the plugin (including g.setFont in paint routines) uses Inter.
    LookAndFeel::setDefaultLookAndFeel (this);
}

MoceanVocalFXEditor::LookAndFeel::~LookAndFeel()
{
    if (&juce::LookAndFeel::getDefaultLookAndFeel() == this)
        juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
}

Typeface::Ptr MoceanVocalFXEditor::LookAndFeel::getTypefaceForFont (const Font& f)
{
    if (regular != nullptr && f.getTypefaceName() == Font::getDefaultSansSerifFontName())
        return f.isBold() ? semibold : regular;
    return LookAndFeel_V4::getTypefaceForFont (f);
}

void MoceanVocalFXEditor::LookAndFeel::drawRotarySlider (Graphics& g, int x, int y, int w, int h, float pos,
                                                         float start, float end, Slider& s)
{
    auto bounds = Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (3.0f);
    const float r = jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
    const auto c = bounds.getCentre();
    const bool enabled = s.isEnabled();
    const float alpha = enabled ? 1.0f : 0.4f;
    const float ringW = jlimit (2.0f, 8.0f, r * 0.10f);
    const float ringR = r - ringW * 0.5f;
    const float angle = start + pos * (end - start);

    // ---- outer ring: track + value arc with a soft glow ----------------------------
    Path track;
    track.addCentredArc (c.x, c.y, ringR, ringR, 0.0f, start, end, true);
    g.setColour (Theme::outline.withAlpha (alpha));
    g.strokePath (track, PathStrokeType (ringW, PathStrokeType::curved, PathStrokeType::rounded));

    const bool bipolar = s.getMinimum() < 0.0 && s.getMaximum() > 0.0;
    const float from = bipolar ? start + (float) s.valueToProportionOfLength (0.0) * (end - start) : start;
    Path arc;
    arc.addCentredArc (c.x, c.y, ringR, ringR, 0.0f, jmin (from, angle), jmax (from, angle), true);
    g.setColour (Theme::accent.withAlpha (0.18f * alpha));
    g.strokePath (arc, PathStrokeType (ringW * 2.4f, PathStrokeType::curved, PathStrokeType::rounded));
    g.setGradientFill (ColourGradient (Theme::accentDeep.withAlpha (alpha), c.x - r, c.y + r,
                                       Theme::accentBright.withAlpha (alpha), c.x + r, c.y - r, false));
    g.strokePath (arc, PathStrokeType (ringW, PathStrokeType::curved, PathStrokeType::rounded));

    // ---- vessel ----------------------------------------------------------------------
    const float vr = r - ringW * 2.3f;
    if (vr < 4.0f) return;
    const auto vessel = Rectangle<float> (vr * 2.0f, vr * 2.0f).withCentre (c);
    g.setGradientFill (ColourGradient (Colour (0xff15232d), c.x, c.y - vr, Colour (0xff070d12), c.x, c.y + vr, false));
    g.fillEllipse (vessel);

    // ---- water: level = value, wave sloshes while the knob moves ---------------------------
    auto& props = s.getProperties();
    const float agit  = (float) props.getWithDefault ("agit", 0.0f);
    const float phase = (float) props.getWithDefault ("phase", 0.0f);
    const float tilt  = (float) props.getWithDefault ("tilt", 0.0f);
    const float level = c.y + vr - 2.0f * vr * jlimit (0.0f, 1.0f, pos);
    const float amp   = vr * (0.035f + 0.16f * agit);

    {
        Graphics::ScopedSaveState save (g);
        Path clip;
        clip.addEllipse (vessel.reduced (0.5f));
        g.reduceClipRegion (clip);

        // back wave (depth)
        g.setColour (Theme::accent.withAlpha (0.28f * alpha));
        g.fillPath (waterPath (c, vr, level - amp * 0.4f, amp * 0.8f, phase * 0.83f + 1.9f, -tilt * agit * 0.6f, 1.1f));

        // front wave
        const auto front = waterPath (c, vr, level, amp, phase, tilt * agit, 1.35f);
        g.setGradientFill (ColourGradient (Theme::accentBright.withAlpha (0.95f * alpha), c.x, level - amp,
                                           Theme::accentDeep.withAlpha (0.95f * alpha), c.x, c.y + vr, false));
        g.fillPath (front);

        // surface sheen
        Path surface;
        constexpr int N = 28;
        for (int i = 0; i <= N; ++i)
        {
            const float t = (float) i / N;
            const float px = c.x - vr + 2.0f * vr * t;
            const float py = level + amp * std::sin (phase + t * MathConstants<float>::twoPi * 1.35f) + tilt * agit * (px - c.x) * 0.35f;
            if (i == 0) surface.startNewSubPath (px, py); else surface.lineTo (px, py);
        }
        g.setColour (Colours::white.withAlpha (0.35f * alpha));
        g.strokePath (surface, PathStrokeType (jmax (1.0f, vr * 0.05f)));

        // bubbles rising while it's stirred
        if (agit > 0.04f)
        {
            const auto seed = (uint64_t) (pointer_sized_int) &s;
            for (int i = 0; i < 6; ++i)
            {
                const float bx = c.x + vr * (hash01 (seed, (uint64_t) i) * 1.4f - 0.7f);
                const float rise = std::fmod (phase * (0.10f + 0.05f * hash01 (seed, (uint64_t) i + 40)) + hash01 (seed, (uint64_t) i + 9), 1.0f);
                const float by = (c.y + vr) - rise * (c.y + vr - level);
                const float br = vr * (0.035f + 0.04f * hash01 (seed, (uint64_t) i + 77));
                g.setColour (Colours::white.withAlpha (0.55f * agit * alpha * (1.0f - rise * 0.5f)));
                g.drawEllipse (bx - br, by - br, br * 2.0f, br * 2.0f, jmax (0.8f, br * 0.5f));
            }
        }
    }

    // ---- glass: rim and highlight ------------------------------------------------------------
    g.setColour (Colours::white.withAlpha (0.07f));
    g.drawEllipse (vessel, 1.0f);
    Path gloss;
    gloss.addCentredArc (c.x, c.y, vr * 0.82f, vr * 0.82f, 0.0f, -2.2f, -0.9f, true);
    g.setColour (Colours::white.withAlpha (0.13f));
    g.strokePath (gloss, PathStrokeType (jmax (1.0f, vr * 0.08f), PathStrokeType::curved, PathStrokeType::rounded));

    // ---- pointer dot on the ring -------------------------------------------------------------------
    const auto tip = c.getPointOnCircumference (ringR, angle);
    g.setColour (Colours::white.withAlpha (alpha));
    g.fillEllipse (Rectangle<float> (ringW * 1.15f, ringW * 1.15f).withCentre (tip));
}

void MoceanVocalFXEditor::LookAndFeel::drawComboBox (Graphics& g, int w, int h, bool, int, int, int, int, ComboBox& box)
{
    auto r = Rectangle<float> (0, 0, (float) w, (float) h).reduced (0.5f);
    const float cr = jmin (6.0f, r.getHeight() * 0.3f);
    g.setGradientFill (ColourGradient (Theme::panelHi.brighter (0.06f), 0, 0, Theme::panelHi.darker (0.15f), 0, (float) h, false));
    g.fillRoundedRectangle (r, cr);
    g.setColour (box.hasKeyboardFocus (false) || box.isMouseOver (true) ? Theme::accent.withAlpha (0.8f) : Theme::outline);
    g.drawRoundedRectangle (r, cr, 1.0f);

    Path chevron;
    const float ax = (float) w - 11.0f, ay = (float) h * 0.5f;
    chevron.startNewSubPath (ax - 3.5f, ay - 1.5f);
    chevron.lineTo (ax, ay + 2.0f);
    chevron.lineTo (ax + 3.5f, ay - 1.5f);
    g.setColour (Theme::accent.withAlpha (box.isEnabled() ? 1.0f : 0.4f));
    g.strokePath (chevron, PathStrokeType (1.6f, PathStrokeType::curved, PathStrokeType::rounded));
}

Font MoceanVocalFXEditor::LookAndFeel::getComboBoxFont (ComboBox& box)
{
    return Font (FontOptions (jlimit (10.0f, 13.5f, (float) box.getHeight() * 0.5f)));
}

void MoceanVocalFXEditor::LookAndFeel::positionComboBoxText (ComboBox& box, Label& label)
{
    label.setBounds (6, 1, box.getWidth() - 22, box.getHeight() - 2);
    label.setFont (getComboBoxFont (box));
}

void MoceanVocalFXEditor::LookAndFeel::drawToggleButton (Graphics& g, ToggleButton& b, bool highlighted, bool)
{
    auto r = b.getLocalBounds().toFloat().reduced (1.0f);
    const bool on = b.getToggleState();
    const float cr = r.getHeight() * 0.5f;   // pill

    if (on)
    {
        g.setColour (Theme::accent.withAlpha (0.12f));
        g.fillRoundedRectangle (r.expanded (1.0f), cr + 1.0f);
        g.setGradientFill (ColourGradient (Theme::accentDeep.withAlpha (0.65f), r.getX(), r.getY(),
                                           Theme::accent.withAlpha (0.45f), r.getRight(), r.getBottom(), false));
    }
    else
    {
        g.setColour (Theme::panelHi);
    }
    g.fillRoundedRectangle (r, cr);
    g.setColour (on ? Theme::accentBright.withAlpha (0.9f) : (highlighted ? Theme::textDim : Theme::outline));
    g.drawRoundedRectangle (r, cr, 1.0f);

    // status LED
    const float d = jmin (7.0f, r.getHeight() * 0.28f);
    auto led = Rectangle<float> (d, d).withCentre ({ r.getX() + cr, r.getCentreY() });
    if (on)
    {
        g.setColour (Theme::accentBright.withAlpha (0.35f));
        g.fillEllipse (led.expanded (2.5f));
    }
    g.setColour (on ? Theme::accentBright : Theme::outline.brighter (0.2f));
    g.fillEllipse (led);

    g.setColour (on ? Theme::text : Theme::textDim);
    g.setFont (FontOptions (jmin (12.5f, r.getHeight() * 0.5f), Font::bold));
    g.drawText (b.getButtonText(), r.withTrimmedLeft (cr * 0.9f), Justification::centred);
}

void MoceanVocalFXEditor::LookAndFeel::drawButtonBackground (Graphics& g, Button& b, const Colour&, bool over, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (0.5f);
    const float cr = jmin (7.0f, r.getHeight() * 0.3f);
    const bool on = b.getToggleState();
    auto base = b.findColour (on ? TextButton::buttonOnColourId : TextButton::buttonColourId);
    if (down) base = base.brighter (0.15f); else if (over) base = base.brighter (0.07f);
    g.setGradientFill (ColourGradient (base.brighter (0.05f), 0, r.getY(), base.darker (0.12f), 0, r.getBottom(), false));
    g.fillRoundedRectangle (r, cr);
    g.setColour (over || on ? Theme::accent.withAlpha (0.7f) : Theme::outline);
    g.drawRoundedRectangle (r, cr, 1.0f);
}

Font MoceanVocalFXEditor::LookAndFeel::getTextButtonFont (TextButton&, int h)
{
    return Font (FontOptions (jlimit (10.0f, 14.0f, (float) h * 0.45f), Font::bold));
}

//==============================================================================
// Water animation: knobs slosh when their value changes (by hand or automation), then settle.
//==============================================================================
void MoceanVocalFXEditor::WaterAnimator::stir (Slider& s)
{
    auto& p = s.getProperties();
    const float pos  = (float) s.valueToProportionOfLength (s.getValue());
    const float last = (float) p.getWithDefault ("lastPos", pos);
    const float delta = pos - last;
    p.set ("lastPos", pos);
    if (std::abs (delta) < 1.0e-5f) return;

    const float agit = jmin (1.0f, (float) p.getWithDefault ("agit", 0.0f) + 0.22f + 3.0f * std::abs (delta));
    const float tilt = jlimit (-1.0f, 1.0f, (float) p.getWithDefault ("tilt", 0.0f) + (delta > 0 ? 0.6f : -0.6f));
    p.set ("agit", agit);
    p.set ("tilt", tilt);
    if (! knobs.contains (&s)) knobs.add (&s);
    if (! isTimerRunning()) startTimerHz (60);
}

void MoceanVocalFXEditor::WaterAnimator::timerCallback()
{
    for (int i = knobs.size(); --i >= 0;)
    {
        auto* s = knobs[i];
        auto& p = s->getProperties();
        float agit = (float) p.getWithDefault ("agit", 0.0f) * 0.955f;
        const float tilt = (float) p.getWithDefault ("tilt", 0.0f) * 0.92f;
        const float phase = (float) p.getWithDefault ("phase", 0.0f) + 0.10f + 0.32f * agit;
        if (agit < 0.004f) { agit = 0.0f; knobs.remove (i); }
        p.set ("agit", agit);
        p.set ("tilt", tilt);
        p.set ("phase", std::fmod (phase, 1000.0f));
        s->repaint();
    }
    if (knobs.isEmpty()) stopTimer();
}

//==============================================================================
// StutterPad: a pool of water. Ripples ring out on every repeat while it stutters.
//==============================================================================
StutterPad::StutterPad (RangedAudioParameter& h, MoceanVocalFXProcessor::UiStatus& s) : hold (h), status (s)
{
    setTooltip ("STUTTER: hold to stutter the vocal, release to return to the dry vocal. "
                "Automatable and MIDI-mappable (also responds to the MIDI note set below).");
    setMouseCursor (MouseCursor::PointingHandCursor);
}

void StutterPad::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (8.0f);
    const float d = jmin (r.getWidth(), r.getHeight());
    const auto c = r.getCentre();
    auto circle = Rectangle<float> (d, d).withCentre (c);
    const float rad = d * 0.5f;
    const auto accent = lit ? Theme::accent2 : Theme::accent;

    // outer glow
    for (int i = 3; i > 0; --i)
    {
        g.setColour (accent.withAlpha ((lit ? 0.07f : 0.03f) * (float) i));
        g.fillEllipse (circle.expanded ((float) (4 - i) * 3.0f));
    }

    // dark glass bowl
    g.setGradientFill (ColourGradient (Colour (0xff1a2a35), c.x, c.y - rad, Colour (0xff060b10), c.x, c.y + rad, false));
    g.fillEllipse (circle);

    // water inside: rises while pressed / stuttering
    {
        Graphics::ScopedSaveState save (g);
        Path clip;
        clip.addEllipse (circle.reduced (3.0f));
        g.reduceClipRegion (clip);
        const float level = c.y + rad - 2.0f * rad * (lit ? 0.62f : (pressed ? 0.5f : 0.34f));
        const float amp = rad * (lit ? 0.06f : 0.025f);
        g.setColour (accent.withAlpha (0.25f));
        g.fillPath (waterPath (c, rad, level - amp, amp, phase * 0.8f + 2.0f, 0.0f, 1.1f));
        g.setGradientFill (ColourGradient (accent.brighter (0.25f).withAlpha (0.85f), c.x, level,
                                           accent.darker (0.9f).withAlpha (0.9f), c.x, c.y + rad, false));
        g.fillPath (waterPath (c, rad, level, amp, phase, 0.0f, 1.4f));
    }

    // ripples
    for (auto& rp : ripples)
    {
        const float rr = rad * (0.35f + 0.9f * rp.age);
        g.setColour (accent.brighter (0.4f).withAlpha (0.55f * (1.0f - rp.age)));
        g.drawEllipse (Rectangle<float> (rr * 2.0f, rr * 2.0f).withCentre (c), 2.0f * (1.0f - rp.age) + 0.6f);
    }

    g.setColour (lit ? Theme::accent2.brighter (0.3f) : Theme::accent.withAlpha (0.9f));
    g.drawEllipse (circle, 2.0f);
    Path gloss;
    gloss.addCentredArc (c.x, c.y, rad * 0.86f, rad * 0.86f, 0.0f, -2.3f, -0.8f, true);
    g.setColour (Colours::white.withAlpha (0.10f));
    g.strokePath (gloss, PathStrokeType (rad * 0.05f, PathStrokeType::curved, PathStrokeType::rounded));

    g.setColour (Theme::text);
    g.setFont (FontOptions (d * 0.13f, Font::bold));
    g.drawText ("STUTTER", circle, Justification::centred);
}

void StutterPad::mouseDown (const MouseEvent&)
{
    pressed = true;
    hold.beginChangeGesture();
    hold.setValueNotifyingHost (1.0f);
    ripples.push_back ({ 0.0f });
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
    const int rep = status.repeatIndex.load();
    if (nowLit && rep != lastRepeat && rep >= 0)
        ripples.push_back ({ 0.0f });        // one ripple per stutter repeat
    lastRepeat = nowLit ? rep : -1;

    const bool animating = nowLit || pressed || ! ripples.empty();
    if (animating)
    {
        phase += lit ? 0.35f : 0.18f;
        for (auto& rp : ripples) rp.age += 0.045f;
        ripples.erase (std::remove_if (ripples.begin(), ripples.end(), [] (const Ripple& x) { return x.age >= 1.0f; }), ripples.end());
        if (ripples.size() > 8) ripples.erase (ripples.begin());
    }
    if (nowLit != lit || animating) { lit = nowLit; repaint(); }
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
// Simple-view controls
//==============================================================================
SegmentedChoice::SegmentedChoice (RangedAudioParameter& p, std::vector<std::pair<int, String>> opts)
    : options (std::move (opts)),
      attachment (p, [this] (float v) { current = roundToInt (v); repaint(); })
{
    attachment.sendInitialUpdate();
    setMouseCursor (MouseCursor::PointingHandCursor);
}

void SegmentedChoice::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (1.0f);
    const float cr = r.getHeight() * 0.5f;
    g.setColour (Theme::panelHi);
    g.fillRoundedRectangle (r, cr);
    g.setColour (Theme::outline);
    g.drawRoundedRectangle (r, cr, 1.0f);

    const float w = r.getWidth() / (float) options.size();
    for (size_t i = 0; i < options.size(); ++i)
    {
        auto seg = Rectangle<float> (r.getX() + w * (float) i, r.getY(), w, r.getHeight());
        const bool on = options[i].first == current;
        if (on)
        {
            auto pill = seg.reduced (3.0f);
            g.setColour (Theme::accent.withAlpha (0.15f));
            g.fillRoundedRectangle (pill.expanded (2.0f), pill.getHeight() * 0.5f + 2.0f);
            g.setGradientFill (ColourGradient (Theme::accentBright, pill.getX(), pill.getY(), Theme::accentDeep, pill.getX(), pill.getBottom(), false));
            g.fillRoundedRectangle (pill, pill.getHeight() * 0.5f);
        }
        g.setColour (on ? Colour (0xff04151a) : Theme::textDim);
        g.setFont (FontOptions (jmin (15.0f, r.getHeight() * 0.42f), Font::bold));
        g.drawText (options[i].second, seg, Justification::centred);
    }
}

void SegmentedChoice::mouseDown (const MouseEvent& e)
{
    const auto i = (size_t) jlimit (0, (int) options.size() - 1, (int) (e.position.x / ((float) getWidth() / (float) options.size())));
    attachment.setValueAsCompleteGesture ((float) options[i].first);
}

ChoiceToggle::ChoiceToggle (RangedAudioParameter& p, const String& buttonText, int on, int off)
    : ToggleButton (buttonText),
      attachment (p, [this] (float v) { setToggleState (roundToInt (v) == onIndex, dontSendNotification); }),
      onIndex (on), offIndex (off)
{
    attachment.sendInitialUpdate();
    onClick = [this] { attachment.setValueAsCompleteGesture ((float) (getToggleState() ? onIndex : offIndex)); };
}

//==============================================================================
// Editor
//==============================================================================
MoceanVocalFXEditor::MoceanVocalFXEditor (MoceanVocalFXProcessor& p)
    : AudioProcessorEditor (&p), processor (p),
      pad (*p.apvts.getParameter (ParamIDs::aHold), p.uiStatus),
      sequencer (p.apvts)
{
    setLookAndFeel (&lnf.get());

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
    addKnob (ParamIDs::aIntensity, "INTENSITY", "The one-knob STUTTER control (same as the big knob in Simple view). "
                                                "50% = exactly the settings here. Lower blends the stutter in, higher "
                                                "makes it faster, and near the top it adds a build-up roll.");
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

    // ---- Simple view ----------------------------------------------------------------------------
    stutterKnob = &makeBigKnob (ParamIDs::aIntensity, "STUTTER: how hard the stutter hits. Low = blended in, "
                                                      "middle = full stutter, high = faster with a build-up roll at the top.");
    swellKnob = &makeBigKnob (ParamIDs::bMix, "SWELL: how loud the reverse-reverb swell is that builds into your words.");
    rateChoice = std::make_unique<SegmentedChoice> (*p.apvts.getParameter (ParamIDs::aRate),
                                                    std::vector<std::pair<int, String>> { { 1, "1/8" }, { 2, "1/16" }, { 3, "1/32" } });
    rateChoice->setTooltip ("How fast the repeats are. 1/8 = slow and bouncy, 1/32 = fast machine-gun stutter.");
    lengthChoice = std::make_unique<SegmentedChoice> (*p.apvts.getParameter (ParamIDs::bWindow),
                                                      std::vector<std::pair<int, String>> { { 1, "1/4" }, { 2, "1/2" }, { 3, "1 BAR" } });
    lengthChoice->setTooltip ("How long the swell builds before the word. Longer = slower, bigger swell.");
    autoToggle = std::make_unique<ChoiceToggle> (*p.apvts.getParameter (ParamIDs::aTrigMode), "AUTO", 1, 0);
    autoToggle->setTooltip ("AUTO: the plugin stutters the end of each vocal line by itself, leading into the next one. "
                            "Off: stutter only when you hold the pad (or play the MIDI note).");
    noLatencyToggle = std::make_unique<ChoiceToggle> (*p.apvts.getParameter (ParamIDs::bMode), "NO LATENCY", 1, 0);
    noLatencyToggle->setTooltip ("Off (recommended for mixing): the swell builds right into each word; your DAW delays "
                                 "the track to line it up. On: no delay at all (use while recording), the swell builds "
                                 "from what you just sang instead.");
    simpleLatchAtt = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment> (p.apvts, ParamIDs::aLatch, simpleLatch);
    simpleLatch.setTooltip ("LATCH: keeps the stutter going until you switch it off");
    for (Component* c : std::initializer_list<Component*> { rateChoice.get(), lengthChoice.get(), autoToggle.get(),
                                                            noLatencyToggle.get(), &simpleLatch })
        addAndMakeVisible (c);

    for (auto* t : { &simpleTab, &advancedTab })
    {
        t->setClickingTogglesState (false);
        t->setColour (TextButton::buttonOnColourId, Theme::accentDeep);
        addAndMakeVisible (*t);
    }
    simpleTab.setTooltip ("Simple: one big knob per effect");
    advancedTab.setTooltip ("Advanced: every setting");
    simpleTab.onClick   = [this] { setAdvanced (false); };
    advancedTab.onClick = [this] { setAdvanced (true); };
    updateViewVisibility();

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
    // Water sloshes whenever the value changes (mouse, host automation, presets).
    s->getProperties().set ("lastPos", s->valueToProportionOfLength (s->getValue()));
    s->getProperties().set ("phase", (float) (cells.size() * 1.7));
    s->onValueChange = [this, sl = s.get()] { water.stir (*sl); };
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
                c->label->setFont (FontOptions (10.0f * s, Font::bold).withKerningFactor (0.06f));
                slider->setBounds (cellR.withSizeKeepingCentre (cellR.getWidth(), 24.0f * s).toNearestInt());
                continue;
            }
            c->label->setBounds (cellR.removeFromTop (14.0f * s).toNearestInt());
            c->label->setFont (FontOptions (10.0f * s, Font::bold).withKerningFactor (0.06f));
            slider->setTextBoxStyle (Slider::TextBoxBelow, false, (int) (cellR.getWidth()), (int) (16.0f * s));
            slider->setBounds (cellR.toNearestInt());
        }
        else if (auto* box = dynamic_cast<ComboBox*> (c->control.get()))
        {
            c->label->setBounds (cellR.removeFromTop (14.0f * s).toNearestInt());
            c->label->setFont (FontOptions (10.0f * s, Font::bold).withKerningFactor (0.06f));
            box->setBounds (cellR.withSizeKeepingCentre (cellR.getWidth(), 24.0f * s).toNearestInt());
        }
        else
        {
            c->control->setBounds (cellR.withSizeKeepingCentre (cellR.getWidth(), 26.0f * s).toNearestInt());
        }
    }
}

Slider& MoceanVocalFXEditor::makeBigKnob (const String& id, const String& tip)
{
    auto k = std::make_unique<Slider> (Slider::RotaryHorizontalVerticalDrag, Slider::TextBoxBelow);
    k->setTooltip (tip);
    k->setPopupDisplayEnabled (false, false, this);
    bigKnobAtts.push_back (std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (processor.apvts, id, *k));
    k->getProperties().set ("lastPos", k->valueToProportionOfLength (k->getValue()));
    k->onValueChange = [this, sl = k.get()] { water.stir (*sl); };
    addAndMakeVisible (*k);
    bigKnobs.push_back (std::move (k));
    return *bigKnobs.back();
}

bool MoceanVocalFXEditor::isAdvanced() const
{
    return (bool) processor.apvts.state.getProperty ("uiAdvanced", false);
}

void MoceanVocalFXEditor::setAdvanced (bool adv)
{
    processor.apvts.state.setProperty ("uiAdvanced", adv, nullptr);   // saved with the session
    updateViewVisibility();
    resized();
    repaint();
}

void MoceanVocalFXEditor::updateViewVisibility()
{
    const bool adv = isAdvanced();
    static const StringArray always { ParamIDs::inGain, ParamIDs::outGain, ParamIDs::aOn, ParamIDs::bOn };
    for (auto& c : cells)
    {
        const bool show = adv || always.contains (c->id);
        if (c->control != nullptr) c->control->setVisible (show);
        if (c->label != nullptr)   c->label->setVisible (show);
    }
    sequencer.setVisible (adv);
    for (auto& k : bigKnobs) k->setVisible (! adv);
    for (Component* c : std::initializer_list<Component*> { rateChoice.get(), lengthChoice.get(), autoToggle.get(),
                                                            noLatencyToggle.get(), &simpleLatch })
        c->setVisible (! adv);
    simpleTab.setToggleState (! adv, dontSendNotification);
    advancedTab.setToggleState (adv, dontSendNotification);
}

void MoceanVocalFXEditor::layoutSimple (float s)
{
    // ---- Stutter: pad | big knob, then RATE + AUTO + LATCH --------------------------------------
    auto a = sectionA.reduced (20 * s, 14 * s);
    a.removeFromTop (40 * s);                            // module switch + status row
    simpleTextA = a.removeFromBottom (36 * s);
    auto controls = a.removeFromBottom (92 * s);
    auto top = a;

    auto padArea = top.removeFromLeft (top.getWidth() * 0.5f);
    pad.setBounds (padArea.withSizeKeepingCentre (jmin (padArea.getWidth(), padArea.getHeight()) * 0.92f,
                                                  jmin (padArea.getWidth(), padArea.getHeight()) * 0.92f).toNearestInt());
    bigLabelA = top.removeFromTop (22 * s);
    const float kd = jmin (top.getWidth(), top.getHeight()) * 0.92f;
    stutterKnob->setBounds (top.withSizeKeepingCentre (kd, kd).toNearestInt());
    stutterKnob->setTextBoxStyle (Slider::TextBoxBelow, false, (int) (90 * s), (int) (22 * s));

    rateLabel = controls.removeFromTop (18 * s);
    auto row = controls.removeFromTop (42 * s);
    rateChoice->setBounds (row.removeFromLeft (row.getWidth() * 0.56f).reduced (4 * s, 0).toNearestInt());
    row.removeFromLeft (12 * s);
    autoToggle->setBounds (row.removeFromLeft (row.getWidth() * 0.5f).reduced (4 * s, 3 * s).toNearestInt());
    simpleLatch.setBounds (row.reduced (4 * s, 3 * s).toNearestInt());

    // ---- Swell: big knob, LENGTH, NO LATENCY -------------------------------------------------------
    auto b = sectionB.reduced (20 * s, 14 * s);
    b.removeFromTop (58 * s);                            // module switch + latency row
    simpleTextB = b.removeFromBottom (36 * s);
    auto bControls = b.removeFromBottom (140 * s);
    bigLabelB = b.removeFromTop (22 * s);
    const float sd = jmin (b.getWidth(), b.getHeight()) * 0.9f;
    swellKnob->setBounds (b.withSizeKeepingCentre (sd, sd).toNearestInt());
    swellKnob->setTextBoxStyle (Slider::TextBoxBelow, false, (int) (90 * s), (int) (22 * s));

    lengthLabel = bControls.removeFromTop (18 * s);
    lengthChoice->setBounds (bControls.removeFromTop (42 * s).reduced (4 * s, 0).toNearestInt());
    bControls.removeFromTop (14 * s);
    noLatencyToggle->setBounds (bControls.removeFromTop (36 * s).withSizeKeepingCentre (jmin (bControls.getWidth(), 200 * s), 34 * s).toNearestInt());

    for (auto* k : { stutterKnob, swellKnob })
        k->setColour (Slider::textBoxTextColourId, Theme::text);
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
    const auto full = getLocalBounds().toFloat();

    // Deep-ocean background: vertical gradient + a soft teal glow behind the header
    g.setGradientFill (ColourGradient (Colour (0xff0d161d), 0, 0, Colour (0xff060a0e), 0, full.getBottom(), false));
    g.fillAll();
    {
        ColourGradient glow (Theme::accent.withAlpha (0.10f), full.getWidth() * 0.18f, 0,
                             Theme::accent.withAlpha (0.0f), full.getWidth() * 0.18f, 220 * s, true);
        g.setGradientFill (glow);
        g.fillRect (full.withHeight (260 * s));
    }
    // header divider
    g.setGradientFill (ColourGradient (Theme::accent.withAlpha (0.0f), 0, 0, Theme::accent.withAlpha (0.0f), full.getWidth(), 0, false));
    {
        ColourGradient line (Theme::accent.withAlpha (0.0f), 0, 76 * s, Theme::accent.withAlpha (0.0f), full.getWidth(), 76 * s, false);
        line.addColour (0.5, Theme::accent.withAlpha (0.35f));
        g.setGradientFill (line);
        g.fillRect (0.0f, 76 * s, full.getWidth(), 1.0f);
    }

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
        const float cr = 12.0f * s;
        // soft drop shadow
        g.setColour (Colours::black.withAlpha (0.35f));
        g.fillRoundedRectangle (r->translated (0, 3 * s).expanded (1.0f), cr);
        // card
        g.setGradientFill (ColourGradient (Colour (0xff15212a), 0, r->getY(), Colour (0xff0e171e), 0, r->getBottom(), false));
        g.fillRoundedRectangle (*r, cr);
        g.setColour (Colours::white.withAlpha (0.06f));
        g.drawRoundedRectangle (r->reduced (0.5f), cr, 1.0f);
        // top highlight
        g.setColour (Colours::white.withAlpha (0.05f));
        g.drawHorizontalLine ((int) r->getY() + 1, r->getX() + cr, r->getRight() - cr);
    }

    // Section dividers / sub-headings in A
    g.setColour (Theme::textDim);
    g.setFont (FontOptions (10.5f * s, Font::bold));
    if (! isAdvanced())
    {
        auto bigLabel = [&] (const String& txt, Rectangle<float> r)
        {
            g.setColour (Theme::text);
            g.setFont (FontOptions (15.0f * s, Font::bold).withKerningFactor (0.12f));
            g.drawText (txt, r, Justification::centred);
        };
        bigLabel ("STUTTER", bigLabelA);
        bigLabel ("SWELL", bigLabelB);
        g.setColour (Theme::textDim);
        g.setFont (FontOptions (10.0f * s, Font::bold).withKerningFactor (0.08f));
        g.drawText ("RATE", rateLabel.withWidth (rateLabel.getWidth() * 0.56f), Justification::centred);
        g.drawText ("LENGTH", lengthLabel, Justification::centred);
        g.setFont (FontOptions (12.0f * s));
        g.setColour (Theme::textDim);
        g.drawFittedText ("Hold the pad (or switch on AUTO). The knob sets how hard it hits.", simpleTextA.toNearestInt(),
                          Justification::centred, 2);
        g.drawFittedText ("Turn it up to hear a reverse swell rise into each new line.", simpleTextB.toNearestInt(),
                          Justification::centred, 2);
    }

    if (isAdvanced())
    for (auto* list : { &headings, &headingsB })
    for (auto& h : *list)
    {
        // small accent tick + label + hairline
        g.setColour (Theme::accent);
        g.fillRoundedRectangle (Rectangle<float> (h.second.getX(), h.second.getCentreY() - 4 * s, 2.5f * s, 8 * s), 1.0f);
        g.setColour (Theme::text.withAlpha (0.75f));
        g.setFont (FontOptions (10.0f * s, Font::bold).withKerningFactor (0.08f));
        g.drawText (h.first, h.second.withTrimmedLeft (8 * s), Justification::centredLeft);
        const float textW = GlyphArrangement::getStringWidth (g.getCurrentFont(), h.first) + 20 * s;
        g.setColour (Colours::white.withAlpha (0.06f));
        g.drawHorizontalLine ((int) h.second.getCentreY(), h.second.getX() + textW, h.second.getRight());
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
        auto tabs = h.removeFromRight (196 * s).withSizeKeepingCentre (196 * s, 30 * s);
        simpleTab.setBounds (tabs.removeFromLeft (tabs.getWidth() * 0.5f).reduced (1 * s, 0).toNearestInt());
        advancedTab.setBounds (tabs.reduced (1 * s, 0).toNearestInt());
        h.removeFromRight (14 * s);
        auto bar = h.withSizeKeepingCentre (jmin (h.getWidth(), 420 * s), 30 * s);
        prevPreset.setBounds (bar.removeFromLeft (30 * s).toNearestInt());
        bar.removeFromLeft (4 * s);
        deletePreset.setBounds (bar.removeFromRight (64 * s).toNearestInt());
        bar.removeFromRight (4 * s);
        savePreset.setBounds (bar.removeFromRight (52 * s).toNearestInt());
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
                                           ParamIDs::aSwing, ParamIDs::aFreeMs, ParamIDs::aMix, ParamIDs::aIntensity }, s);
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

    if (! isAdvanced())
        layoutSimple (s);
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
