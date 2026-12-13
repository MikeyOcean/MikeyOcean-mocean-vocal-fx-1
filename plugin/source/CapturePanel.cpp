#include "CapturePanel.h"
#include "PluginEditor.h"   // Theme

using namespace juce;
using State = ocean::dsp::capture::TakeRecorder::State;

namespace
{
    String formatTime (int64_t samples, double sr)
    {
        const double secs = sr > 0.0 ? (double) samples / sr : 0.0;
        const int m = (int) (secs / 60.0);
        return String (m) + ":" + String (secs - m * 60.0, 1).paddedLeft ('0', 4);
    }

    String suffixFor (int kind) { return kind == 0 ? " FX" : (kind == 1 ? " Dry" : " Swell"); }

    String timestampedName (int kind)
    {
        return "Mocean Take " + Time::getCurrentTime().formatted ("%Y-%m-%d %H%M%S") + suffixFor (kind) + ".wav";
    }

    void styleButton (TextButton& b, Colour c)
    {
        b.setColour (TextButton::buttonColourId, Theme::panelHi);
        b.setColour (TextButton::buttonOnColourId, c.withAlpha (0.35f));
        b.setColour (TextButton::textColourOffId, Theme::text);
        b.setColour (TextButton::textColourOnId, Theme::text);
    }
}

//==============================================================================
CapturePanel::DragTile::DragTile (CapturePanel& o, Kind k) : owner (o), kind (k)
{
    setTooltip (kind == Kind::Fx  ? "Drag this onto a track in your DAW to drop in the processed take (with the effects you played)."
              : kind == Kind::Dry ? "Drag this onto a track in your DAW to drop in the raw recorded take."
                                  : "Drag a reverse-reverb swell built from the first word of your take (current Reverse Reverb "
                                    "settings). It is exactly one swell LENGTH long and peaks where the word starts: drop it "
                                    "that length before the word (e.g. 1/2 note) on its own track.");
    setMouseCursor (MouseCursor::DraggingHandCursor);
}

void CapturePanel::DragTile::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (1.0f);
    const auto c = kind == Kind::Fx ? Theme::accent2 : (kind == Kind::Dry ? Theme::accent : Colour (0xff8f7bff));
    g.setColour (c.withAlpha (isMouseOver() ? 0.30f : 0.16f));
    g.fillRoundedRectangle (r, 6.0f);
    g.setColour (c);
    {
        const float dashes[] = { 4.0f, 3.0f };
        Path p;
        p.addRoundedRectangle (r, 6.0f);
        PathStrokeType (1.2f).createDashedStroke (p, p, dashes, 2);
        g.fillPath (p);
    }
    g.setColour (Theme::text);
    g.setFont (FontOptions (jmin (13.0f, r.getHeight() * 0.32f), Font::bold));
    g.drawText (kind == Kind::Fx ? "DRAG FX" : (kind == Kind::Dry ? "DRAG DRY" : "DRAG SWELL"), r, Justification::centred);
}

void CapturePanel::DragTile::mouseDrag (const MouseEvent& e)
{
    if (dragging || e.getDistanceFromDragStart() < 6) return;
    dragging = true;
    const auto file = owner.writeFile (kind, MoceanVocalFXProcessor::getExportFolder()
                                               .getChildFile (timestampedName ((int) kind)));
    if (file.existsAsFile())
        DragAndDropContainer::performExternalDragDropOfFiles ({ file.getFullPathName() }, false, this);
}

void CapturePanel::DragTile::mouseUp (const MouseEvent&) { dragging = false; }

//==============================================================================
int64_t CapturePanel::Waveform::shownSamples() const
{
    // Show at least 8 s so short takes don't look stretched; grow with the take.
    return std::max<int64_t> (rec.takeLength(), (int64_t) (8.0 * rec.sampleRate()));
}

void CapturePanel::Waveform::mouseDown (const MouseEvent& e)
{
    if (rec.takeLength() <= 0 || rec.state() != State::Idle) return;
    const auto pos = (int64_t) ((double) e.position.x / jmax (1, getWidth()) * (double) shownSamples());
    swellMarker = jlimit<int64_t> (0, rec.takeLength() - 1, pos);
    repaint();
}

void CapturePanel::Waveform::mouseDoubleClick (const MouseEvent&)
{
    swellMarker = -1;
    repaint();
}

void CapturePanel::Waveform::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (Theme::background);
    g.fillRoundedRectangle (r, 6.0f);
    g.setColour (Theme::outline);
    g.drawRoundedRectangle (r.reduced (0.5f), 6.0f, 1.0f);

    const auto st = rec.state();
    const int64_t len = rec.takeLength();
    const double sr = rec.sampleRate();
    if (len <= 0)
    {
        g.setColour (Theme::textDim);
        g.setFont (FontOptions (13.0f));
        g.drawText (st == State::Recording ? "Recording..." : "No take yet. Press REC and sing (or play your vocal track in the DAW).",
                    r, Justification::centred);
        return;
    }

    const int64_t shown = shownSamples();
    const int64_t bin = rec.samplesPerBin();
    const int binsUsed = (int) std::min<int64_t> (ocean::dsp::capture::TakeRecorder::kOverviewBins, (len + bin - 1) / bin);
    const float mid = r.getCentreY(), half = r.getHeight() * 0.45f;
    const float pxPerBin = r.getWidth() * (float) bin / (float) shown;

    auto drawOverview = [&] (bool printed, Colour c)
    {
        Path p;
        for (int b = 0; b < binsUsed; ++b)
        {
            const float v = jmin (1.0f, printed ? rec.printOverview (b) : rec.takeOverview (b));
            const float x = r.getX() + (float) b * pxPerBin;
            p.addRectangle (x, mid - v * half, jmax (1.0f, pxPerBin - 0.3f), jmax (1.0f, 2.0f * v * half));
        }
        g.setColour (c);
        g.fillPath (p);
    };

    drawOverview (false, Theme::accent.withAlpha (0.55f));
    if (rec.printLength() > 0)
        drawOverview (true, Theme::accent2.withAlpha (0.55f));

    // Beat grid at the capture tempo isn't known here; draw 1-second ticks
    g.setColour (Theme::outline);
    for (double t = 1.0; t * sr < (double) shown; t += 1.0)
    {
        const float x = r.getX() + r.getWidth() * (float) (t * sr / (double) shown);
        g.drawVerticalLine ((int) x, r.getBottom() - 6.0f, r.getBottom());
    }

    if (st == State::Playing)
    {
        const float x = r.getX() + r.getWidth() * (float) rec.playPosition() / (float) shown;
        g.setColour (Theme::text);
        g.drawLine (x, r.getY() + 2.0f, x, r.getBottom() - 2.0f, 1.5f);
    }
    else if (st == State::Recording)
    {
        const float x = r.getX() + r.getWidth() * (float) len / (float) shown;
        g.setColour (Colour (0xffff4d4d));
        g.drawLine (x, r.getY() + 2.0f, x, r.getBottom() - 2.0f, 1.5f);
    }

    if (swellMarker >= 0 && swellMarker < len)
    {
        const float x = r.getX() + r.getWidth() * (float) swellMarker / (float) shown;
        const Colour purple (0xff8f7bff);
        g.setColour (purple);
        g.drawLine (x, r.getY() + 2.0f, x, r.getBottom() - 2.0f, 2.0f);
        g.setFont (FontOptions (10.5f, Font::bold));
        g.drawText ("SWELL INTO NEXT WORD >", Rectangle<float> (x + 4.0f, r.getY() + 3.0f, 170.0f, 14.0f), Justification::centredLeft);
    }

    g.setColour (Theme::textDim);
    g.setFont (FontOptions (11.0f));
    g.drawText (formatTime (len, sr), r.reduced (8.0f, 4.0f), Justification::topRight);
}

//==============================================================================
CapturePanel::CapturePanel (MoceanVocalFXProcessor& p) : processor (p), rec (p.getRecorder())
{
    styleButton (recButton, Colour (0xffff4d4d));
    styleButton (stopButton, Theme::text);
    styleButton (playButton, Theme::accent);
    styleButton (clearButton, Theme::text);
    styleButton (saveFxButton, Theme::accent2);
    styleButton (saveDryButton, Theme::accent);
    styleButton (saveSwellButton, Colour (0xff8f7bff));
    recButton.setColour (TextButton::textColourOffId, Colour (0xffff6b6b));
    recButton.setClickingTogglesState (false);
    playButton.setClickingTogglesState (false);

    recButton.setTooltip ("Record a take: captures whatever comes into the plugin (your mic in the standalone app, "
                          "or the track's vocal in your DAW). Up to 32 seconds.");
    stopButton.setTooltip ("Stop recording or playback");
    playButton.setTooltip ("Play the take back THROUGH the effects. Hit the STUTTER pad, use the pattern or auto "
                           "triggers while it plays: the result is recorded so you can save or drag it.");
    loopButton.setTooltip ("Loop the take while it plays");
    clearButton.setTooltip ("Delete the take");
    saveFxButton.setTooltip ("Save the processed take (the last time it played through the effects) as a 24-bit WAV");
    saveDryButton.setTooltip ("Save the raw recorded take as a 24-bit WAV");
    waveform.setTooltip ("Teal = your recorded take. Coral = the processed (FX) version from the last playback. "
                         "Click just before a word to build the reverse SWELL into that word (double-click to reset to the first word).");
    bpmSlider.setTooltip ("Tempo for the stutter while you play a take with the DAW stopped (or in the standalone app). "
                          "When your DAW is playing, its tempo is used instead.");

    recButton.onClick   = [this] { waveform.swellMarker = -1; rec.requestRecord(); showMessage ("Recording..."); };
    stopButton.onClick  = [this] { rec.requestStop(); };
    playButton.onClick  = [this]
    {
        if (rec.takeLength() <= 0) { showMessage ("Record a take first (press REC).", true); return; }
        rec.setLoop (loopButton.getToggleState());
        rec.requestPlay();
    };
    clearButton.onClick = [this] { waveform.swellMarker = -1; rec.requestClear(); showMessage ("Take cleared."); };
    loopButton.setToggleState (rec.isLooping(), dontSendNotification);
    loopButton.onClick  = [this] { rec.setLoop (loopButton.getToggleState()); };
    saveFxButton.onClick    = [this] { saveAs (Kind::Fx); };
    saveDryButton.onClick   = [this] { saveAs (Kind::Dry); };
    saveSwellButton.onClick = [this] { saveAs (Kind::Swell); };
    saveSwellButton.setTooltip ("Save a reverse-reverb swell built from the first word of your take as a 24-bit WAV");

    bpmAtt = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (processor.apvts, ParamIDs::capBpm, bpmSlider);
    bpmSlider.setTextBoxStyle (Slider::TextBoxLeft, false, 56, 20);
    bpmSlider.setNumDecimalPlacesToDisplay (1);
    bpmLabel.setJustificationType (Justification::centredLeft);

    for (Component* c : std::initializer_list<Component*> { &recButton, &stopButton, &playButton, &loopButton, &clearButton,
                                                            &saveFxButton, &saveDryButton, &saveSwellButton, &dragFx, &dragDry, &dragSwell, &waveform,
                                                            &bpmSlider, &bpmLabel })
        addAndMakeVisible (c);

    startTimerHz (30);
}

CapturePanel::~CapturePanel() { stopTimer(); }

void CapturePanel::showMessage (const String& m, bool error)
{
    message = m;
    messageIsError = error;
    messageTicks = 30 * 5;
    repaint (statusArea.toNearestInt().expanded (2));
}

File CapturePanel::writeFile (Kind kind, const File& file)
{
    String info;
    const auto result = kind == Kind::Swell ? processor.exportSwell (file, info, jmax<int64_t> (0, waveform.swellMarker))
                                            : processor.exportTake (kind == Kind::Fx, file);
    if (result.failed()) { showMessage (result.getErrorMessage(), true); return {}; }
    showMessage (kind == Kind::Swell ? info : "Saved " + file.getFileName() + " (also in Music/Mocean Vocal FX 1)");
    return file;
}

void CapturePanel::saveAs (Kind kind)
{
    if (rec.state() != State::Idle) { showMessage ("Press STOP before saving.", true); return; }

    auto folder = MoceanVocalFXProcessor::getExportFolder();
    folder.createDirectory();
    chooser = std::make_unique<FileChooser> (kind == Kind::Fx ? "Save processed take" : (kind == Kind::Dry ? "Save raw take" : "Save reverse swell"),
                                             folder.getChildFile (timestampedName ((int) kind)), "*.wav");
    chooser->launchAsync (FileBrowserComponent::saveMode | FileBrowserComponent::canSelectFiles
                              | FileBrowserComponent::warnAboutOverwriting,
                          [this, kind] (const FileChooser& fc)
                          {
                              auto f = fc.getResult();
                              if (f == File()) return;
                              writeFile (kind, f.withFileExtension ("wav"));
                          });
}

void CapturePanel::updateButtons()
{
    const auto st = rec.state();
    recButton.setToggleState (st == State::Recording, dontSendNotification);
    playButton.setToggleState (st == State::Playing, dontSendNotification);
    const bool idle = st == State::Idle;
    const bool hasTake = rec.takeLength() > 0;
    saveDryButton.setEnabled (idle && hasTake);
    saveFxButton.setEnabled (idle && rec.printLength() > 0);
    dragDry.setEnabled (idle && hasTake);
    dragFx.setEnabled (idle && rec.printLength() > 0);
    dragDry.setAlpha (dragDry.isEnabled() ? 1.0f : 0.35f);
    saveSwellButton.setEnabled (idle && hasTake);
    dragSwell.setEnabled (idle && hasTake);
    dragSwell.setAlpha (dragSwell.isEnabled() ? 1.0f : 0.35f);
    dragFx.setAlpha (dragFx.isEnabled() ? 1.0f : 0.35f);
}

void CapturePanel::timerCallback()
{
    const int st = (int) rec.state();
    if (st != lastState || st != (int) State::Idle)
    {
        lastState = st;
        updateButtons();
        waveform.repaint();
        repaint (statusArea.toNearestInt().expanded (2));
    }
    if (messageTicks > 0 && --messageTicks == 0)
        repaint (statusArea.toNearestInt().expanded (2));
}

void CapturePanel::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (Theme::panel);
    g.fillRoundedRectangle (r, 10.0f * scale);
    g.setColour (Theme::outline);
    g.drawRoundedRectangle (r.reduced (0.5f), 10.0f * scale, 1.0f);

    g.setColour (Theme::text);
    g.setFont (FontOptions (13.0f * scale, Font::bold));
    g.drawText ("CAPTURE", titleArea, Justification::centredLeft);

    String status;
    const auto st = rec.state();
    if (messageTicks > 0)               status = message;
    else if (st == State::Recording)    status = "RECORDING  " + formatTime (rec.takeLength(), rec.sampleRate()) + " / 0:32.0";
    else if (st == State::Playing)      status = "PLAYING THROUGH FX  " + formatTime (rec.playPosition(), rec.sampleRate());
    else if (rec.takeLength() > 0)      status = "Take " + formatTime (rec.takeLength(), rec.sampleRate())
                                                 + (rec.printLength() > 0 ? "  |  FX version ready to save or drag" : "  |  press PLAY FX to process it");
    else                                status = "Record a vocal, play it back through the effects, then save or drag it into your DAW";

    g.setColour (messageTicks > 0 && messageIsError ? Theme::accent2
                 : (st == State::Recording ? Colour (0xffff4d4d) : Theme::textDim));
    g.setFont (FontOptions (11.5f * scale, st != State::Idle ? Font::bold : Font::plain));
    g.drawText (status, statusArea, Justification::centredLeft);
}

void CapturePanel::resized()
{
    const float s = scale;
    auto r = getLocalBounds().toFloat().reduced (12.0f * s, 8.0f * s);

    auto top = r.removeFromTop (20.0f * s);
    titleArea = top.removeFromLeft (90.0f * s);
    statusArea = top;
    r.removeFromTop (6.0f * s);

    auto left = r.removeFromLeft (280.0f * s);
    auto row1 = left.removeFromTop (left.getHeight() * 0.5f).reduced (0, 3.0f * s);
    auto row2 = left.reduced (0, 3.0f * s);
    const float bw = row1.getWidth() / 3.0f;
    recButton.setBounds  (row1.removeFromLeft (bw).reduced (3.0f * s, 0).toNearestInt());
    stopButton.setBounds (row1.removeFromLeft (bw).reduced (3.0f * s, 0).toNearestInt());
    playButton.setBounds (row1.reduced (3.0f * s, 0).toNearestInt());
    loopButton.setBounds (row2.removeFromLeft (bw).reduced (3.0f * s, 0).toNearestInt());
    clearButton.setBounds (row2.removeFromLeft (bw).reduced (3.0f * s, 0).toNearestInt());
    bpmLabel.setFont (FontOptions (10.5f * s, Font::bold));
    auto bpmArea = row2.reduced (3.0f * s, 0);
    bpmLabel.setBounds (bpmArea.removeFromTop (12.0f * s).toNearestInt());
    bpmSlider.setBounds (bpmArea.toNearestInt());

    auto right = r.removeFromRight (420.0f * s);
    auto rTop = right.removeFromTop (right.getHeight() * 0.5f).reduced (0, 3.0f * s);
    auto rBot = right.reduced (0, 3.0f * s);
    const float cw = rTop.getWidth() / 3.0f;
    dragFx.setBounds    (rTop.removeFromLeft (cw).reduced (4.0f * s, 0).toNearestInt());
    dragDry.setBounds   (rTop.removeFromLeft (cw).reduced (4.0f * s, 0).toNearestInt());
    dragSwell.setBounds (rTop.reduced (4.0f * s, 0).toNearestInt());
    saveFxButton.setBounds    (rBot.removeFromLeft (cw).reduced (4.0f * s, 0).toNearestInt());
    saveDryButton.setBounds   (rBot.removeFromLeft (cw).reduced (4.0f * s, 0).toNearestInt());
    saveSwellButton.setBounds (rBot.reduced (4.0f * s, 0).toNearestInt());

    waveform.setBounds (r.reduced (10.0f * s, 2.0f * s).toNearestInt());
}
