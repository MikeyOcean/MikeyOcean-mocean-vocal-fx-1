#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"

/**
    Scrolling live view: input (teal, aligned for latency) vs output (coral), beat/bar grid,
    a stutter strip along the bottom and a swell glow along the top.
*/
class ScopeView final : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
{
public:
    explicit ScopeView (MoceanVocalFXProcessor&);
    void paint (juce::Graphics&) override;
    /** Pulls new bins from the processor (called by the timer; public for headless snapshots). */
    void pull();

private:
    void timerCallback() override { pull(); }

    MoceanVocalFXProcessor& processor;
    static constexpr int kHistory = 2048;
    std::array<MoceanVocalFXProcessor::ScopeBin, kHistory> history {};
    int writeIndex = 0;   // next slot to write
};
