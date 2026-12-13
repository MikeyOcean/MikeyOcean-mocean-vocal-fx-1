#include "ScopeView.h"
#include "PluginEditor.h"   // Theme

using namespace juce;

ScopeView::ScopeView (MoceanVocalFXProcessor& p) : processor (p)
{
    setTooltip ("Live view of the last 6 seconds. Teal = what goes in (lined up with the output, so swells show "
                "right before the words). Coral = what comes out. Coral strip = stutter active, purple glow = reverse swell. "
                "Bright lines = bars, faint lines = beats (when the DAW is playing).");
    setOpaque (false);
    startTimerHz (30);
}

void ScopeView::pull()
{
    auto& fifo = processor.scopeFifo;
    const int ready = fifo.getNumReady();
    if (ready <= 0) return;
    int s1, n1, s2, n2;
    fifo.prepareToRead (ready, s1, n1, s2, n2);
    for (int i = 0; i < n1; ++i) { history[(size_t) writeIndex] = processor.scopeData[(size_t) (s1 + i)]; writeIndex = (writeIndex + 1) % kHistory; }
    for (int i = 0; i < n2; ++i) { history[(size_t) writeIndex] = processor.scopeData[(size_t) (s2 + i)]; writeIndex = (writeIndex + 1) % kHistory; }
    fifo.finishedRead (n1 + n2);
    repaint();
}

void ScopeView::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (Theme::background);
    g.fillRoundedRectangle (r, 8.0f);
    g.setColour (Theme::outline);
    g.drawRoundedRectangle (r.reduced (0.5f), 8.0f, 1.0f);
    r = r.reduced (6.0f, 4.0f);

    const double sr = processor.getSampleRate() > 0 ? processor.getSampleRate() : 48000.0;
    const int shown = jmin (kHistory - 1, (int) (6.0 * sr / MoceanVocalFXProcessor::kScopeBin));
    const int latBins = (int) std::lround ((double) processor.uiStatus.latencySamples.load() / MoceanVocalFXProcessor::kScopeBin);
    const float binW = r.getWidth() / (float) shown;
    const float mid = r.getCentreY(), half = r.getHeight() * 0.42f;

    auto bin = [this] (int agoBins) -> const MoceanVocalFXProcessor::ScopeBin&
    {
        return history[(size_t) ((writeIndex - 1 - agoBins + kHistory * 4) % kHistory)];
    };
    auto shape = [] (float v) { return std::sqrt (jmin (1.0f, v)); };   // gentle curve so quiet parts stay visible

    // grid + markers
    for (int k = 0; k < shown; ++k)
    {
        const auto& b = bin (shown - 1 - k);
        const float x = r.getX() + (float) k * binW;
        if (b.bar)       { g.setColour (Theme::outline.brighter (0.35f)); g.drawVerticalLine ((int) x, r.getY(), r.getBottom()); }
        else if (b.beat) { g.setColour (Theme::outline);                  g.drawVerticalLine ((int) x, r.getY(), r.getBottom()); }
        if (b.swell > 0.003f)
        {
            g.setColour (Colour (0xff8f7bff).withAlpha (jlimit (0.08f, 0.6f, b.swell * 3.0f)));
            g.fillRect (x, r.getY(), binW + 0.5f, 3.0f);
        }
        if (b.stutter)
        {
            g.setColour (Theme::accent2.withAlpha (0.8f));
            g.fillRect (x, r.getBottom() - 3.0f, binW + 0.5f, 3.0f);
        }
    }

    // input (teal bars, shifted by the latency so it lines up with the output)
    {
        Path p;
        for (int k = 0; k < shown; ++k)
        {
            const int ago = (shown - 1 - k) + latBins;
            if (ago >= kHistory) continue;
            const float v = shape (bin (ago).in) * half;
            if (v < 0.5f) continue;
            p.addRectangle (r.getX() + (float) k * binW, mid - v, jmax (1.0f, binW), 2.0f * v);
        }
        g.setColour (Theme::accent.withAlpha (0.45f));
        g.fillPath (p);
    }

    // output (coral outline)
    {
        Path top, bottom;
        for (int k = 0; k < shown; ++k)
        {
            const float v = shape (bin (shown - 1 - k).out) * half;
            const float x = r.getX() + (float) k * binW;
            if (k == 0) { top.startNewSubPath (x, mid - v); bottom.startNewSubPath (x, mid + v); }
            else        { top.lineTo (x, mid - v);          bottom.lineTo (x, mid + v); }
        }
        g.setColour (Theme::accent2.withAlpha (0.9f));
        g.strokePath (top, PathStrokeType (1.2f));
        g.strokePath (bottom, PathStrokeType (1.2f));
    }

    // legend
    g.setFont (FontOptions (10.0f, Font::bold));
    auto legend = r.removeFromTop (12.0f).removeFromRight (250.0f);
    auto item = [&] (const String& t, Colour c)
    {
        auto a = legend.removeFromLeft (t.length() > 3 ? 90.0f : 70.0f);
        g.setColour (c);
        g.fillRoundedRectangle (a.removeFromLeft (8.0f).withSizeKeepingCentre (8.0f, 8.0f), 2.0f);
        g.setColour (Theme::textDim);
        g.drawText (t, a.withTrimmedLeft (3.0f), Justification::centredLeft);
    };
    item ("IN", Theme::accent);
    item ("OUT", Theme::accent2);
    item ("SWELL", Colour (0xff8f7bff));
}
