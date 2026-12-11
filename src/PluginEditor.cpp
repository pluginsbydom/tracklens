#include "PluginEditor.h"

#include <cmath>

namespace
{
const auto background = juce::Colour (0xff0d1119);
const auto panel = juce::Colour (0xff192231);
const auto accent = juce::Colour (0xff35d6a3);
const auto gold = juce::Colour (0xffffd86b);
const auto secondary = juce::Colour (0xff8d9db7);
}

TrackLensAudioProcessorEditor::TrackLensAudioProcessorEditor (TrackLensAudioProcessor& owner)
    : AudioProcessorEditor (&owner), processor (owner)
{
    setSize (920, 740);
    setResizable (true, true);
    setResizeLimits (760, 670, 1400, 1020);

    titleLabel.setText ("TRACKLENS", juce::dontSendNotification);
    titleLabel.setFont (juce::FontOptions (27.0f, juce::Font::bold));
    titleLabel.setColour (juce::Label::textColourId, accent);
    addAndMakeVisible (titleLabel);

    sourceLabel.setText ("Drop a song or loop here", juce::dontSendNotification);
    sourceLabel.setFont (juce::FontOptions (18.0f, juce::Font::bold));
    sourceLabel.setJustificationType (juce::Justification::centred);
    addAndMakeVisible (sourceLabel);

    statusLabel.setJustificationType (juce::Justification::centred);
    statusLabel.setColour (juce::Label::textColourId, secondary);
    addAndMakeVisible (statusLabel);

    const auto setupCard = [this] (juce::Label& caption, juce::Label& value, juce::Label& confidence,
                                   const juce::String& name)
    {
        caption.setText (name, juce::dontSendNotification);
        caption.setColour (juce::Label::textColourId, secondary);
        caption.setJustificationType (juce::Justification::centred);
        value.setText ("N/A", juce::dontSendNotification);
        value.setColour (juce::Label::textColourId, juce::Colours::white);
        value.setFont (juce::FontOptions (30.0f, juce::Font::bold));
        value.setJustificationType (juce::Justification::centred);
        confidence.setColour (juce::Label::textColourId, secondary);
        confidence.setJustificationType (juce::Justification::centred);
        addAndMakeVisible (caption);
        addAndMakeVisible (value);
        addAndMakeVisible (confidence);
    };
    setupCard (bpmCaption, bpmValue, bpmConfidence, "BPM");
    setupCard (scaleCaption, scaleValue, scaleConfidence, "SCALE");
    setupCard (mainChordsCaption, mainChordsValue, mainChordsDetail, "MAIN CHORDS");
    mainChordsValue.setFont (juce::FontOptions (24.0f, juce::Font::bold));
    mainChordsValue.setColour (juce::Label::textColourId, gold);

    timelineCaption.setText ("CHORD TIMELINE", juce::dontSendNotification);
    timelineCaption.setColour (juce::Label::textColourId, secondary);
    timelineCaption.setFont (juce::FontOptions (13.0f, juce::Font::bold));
    addAndMakeVisible (timelineCaption);

    timeLabel.setJustificationType (juce::Justification::centredRight);
    timeLabel.setColour (juce::Label::textColourId, secondary);
    addAndMakeVisible (timeLabel);

    addAndMakeVisible (progressBar);
    progressBar.setColour (juce::ProgressBar::foregroundColourId, accent);
    progressBar.setColour (juce::ProgressBar::backgroundColourId, panel);
    progressBar.setPercentageDisplay (true);

    positionSlider.setSliderStyle (juce::Slider::LinearHorizontal);
    positionSlider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    positionSlider.setRange (0.0, 1.0, 0.001);
    positionSlider.onValueChange = [this]
    {
        if (positionSlider.isMouseButtonDown())
            processor.setPreviewPosition (positionSlider.getValue());
    };
    addAndMakeVisible (positionSlider);

    const auto setupButton = [this] (juce::TextButton& button)
    {
        button.setColour (juce::TextButton::buttonColourId, panel.brighter (0.08f));
        button.setColour (juce::TextButton::buttonOnColourId, accent.darker (0.35f));
        addAndMakeVisible (button);
    };
    for (auto* button : { &browseButton, &halfTempoButton, &detectedTempoButton, &doubleTempoButton,
                          &playButton, &stopButton, &exportButton, &reanalyzeButton,
                          &cancelButton, &deleteCacheButton, &mainChordsButton })
        setupButton (*button);

    browseButton.onClick = [this] { chooseSourceFile(); };
    halfTempoButton.onClick = [this] { processor.setTempoMultiplier (0.5); };
    detectedTempoButton.onClick = [this] { processor.setTempoMultiplier (1.0); };
    doubleTempoButton.onClick = [this] { processor.setTempoMultiplier (2.0); };
    playButton.onClick = [this] { processor.playPreview(); };
    stopButton.onClick = [this] { processor.stopPreview(); };
    exportButton.onClick = [this] { chooseMidiFile(); };
    reanalyzeButton.onClick = [this]
    {
        const auto source = processor.getSourceFile();
        if (source.existsAsFile())
            processor.startAnalysis (source, true);
    };
    mainChordsButton.onClick = [this]
    {
        const auto source = processor.getSourceFile();
        if (source.existsAsFile())
            processor.startAnalysis (source, true, true);
    };
    mainChordsButton.setTooltip ("Re-analyze for a short repeating progression or the song's dominant chords.");
    cancelButton.onClick = [this] { processor.cancelAnalysis(); };
    deleteCacheButton.onClick = [this]
    {
        juce::AlertWindow::showOkCancelBox (
            juce::MessageBoxIconType::WarningIcon, "Delete cached analysis?",
            "This removes TrackLens results for the current source. The audio file is not changed.",
            "Delete", "Keep", this,
            juce::ModalCallbackFunction::create ([safe = juce::Component::SafePointer<TrackLensAudioProcessorEditor> (this)] (int result)
            {
                if (safe == nullptr || result == 0)
                    return;
                juce::String error;
                if (! safe->processor.deleteCurrentCache (error))
                    juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Cache", error);
            }));
    };

    timeline.onSeek = [this] (const double seconds)
    {
        processor.setPreviewPosition (seconds);
        positionSlider.setValue (seconds, juce::dontSendNotification);
    };
    timelineViewport.setViewedComponent (&timeline, false);
    timelineViewport.setScrollBarsShown (false, true);
    timelineViewport.setScrollBarThickness (10);
    timelineViewport.setColour (juce::ScrollBar::thumbColourId, secondary.withAlpha (0.5f));
    addAndMakeVisible (timelineViewport);

    processor.addChangeListener (this);
    refreshFromProcessor();
    startTimerHz (15);
}

TrackLensAudioProcessorEditor::~TrackLensAudioProcessorEditor()
{
    processor.removeChangeListener (this);
    timelineViewport.setViewedComponent (nullptr, false);
}

void TrackLensAudioProcessorEditor::paint (juce::Graphics& graphics)
{
    juce::ColourGradient gradient (background.brighter (0.04f), 0.0f, 0.0f,
                                   background.darker (0.25f), 0.0f, static_cast<float> (getHeight()), false);
    graphics.setGradientFill (gradient);
    graphics.fillAll();

    auto area = getLocalBounds().reduced (20);
    area.removeFromTop (44);
    const auto drop = area.removeFromTop (112);
    graphics.setColour (dragActive ? accent.withAlpha (0.23f) : panel);
    graphics.fillRoundedRectangle (drop.toFloat(), 12.0f);
    graphics.setColour (dragActive ? accent : secondary.withAlpha (0.45f));
    graphics.drawRoundedRectangle (drop.toFloat(), 12.0f, dragActive ? 2.0f : 1.0f);

    area.removeFromTop (12);
    auto cards = area.removeFromTop (112);
    const auto gap = 12;
    const auto cardWidth = (cards.getWidth() - gap) / 2;
    graphics.setColour (panel.withAlpha (0.9f));
    graphics.fillRoundedRectangle (cards.removeFromLeft (cardWidth).toFloat(), 12.0f);
    graphics.fillRoundedRectangle (cards.withTrimmedLeft (gap).toFloat(), 12.0f);

    area.removeFromTop (12);
    graphics.fillRoundedRectangle (area.removeFromTop (94).toFloat(), 12.0f);
    area.removeFromTop (12);
    graphics.setColour (panel.withAlpha (0.82f));
    graphics.fillRoundedRectangle (area.withTrimmedBottom (62).toFloat(), 12.0f);
}

void TrackLensAudioProcessorEditor::resized()
{
    auto area = getLocalBounds().reduced (20);
    auto header = area.removeFromTop (44);
    titleLabel.setBounds (header.removeFromLeft (250));
    browseButton.setBounds (header.removeFromRight (112).reduced (2));

    auto drop = area.removeFromTop (112).reduced (12, 8);
    sourceLabel.setBounds (drop.removeFromTop (32));
    statusLabel.setBounds (drop.removeFromTop (28));
    progressBar.setBounds (drop.removeFromTop (26).reduced (70, 1));

    area.removeFromTop (12);
    auto cards = area.removeFromTop (112);
    const auto cardWidth = (cards.getWidth() - 12) / 2;
    auto bpmCard = cards.removeFromLeft (cardWidth).reduced (10, 4);
    cards.removeFromLeft (12);
    auto scaleCard = cards.reduced (10, 4);
    bpmCaption.setBounds (bpmCard.removeFromTop (20));
    bpmValue.setBounds (bpmCard.removeFromTop (42));
    auto tempoControls = bpmCard.removeFromTop (26);
    halfTempoButton.setBounds (tempoControls.removeFromLeft (52).reduced (2));
    doubleTempoButton.setBounds (tempoControls.removeFromRight (52).reduced (2));
    detectedTempoButton.setBounds (tempoControls.reduced (3, 2));
    bpmConfidence.setBounds (bpmCard);
    scaleCaption.setBounds (scaleCard.removeFromTop (20));
    scaleValue.setBounds (scaleCard.removeFromTop (48));
    scaleConfidence.setBounds (scaleCard);

    area.removeFromTop (12);
    auto mainCard = area.removeFromTop (94).reduced (12, 6);
    auto mainHeader = mainCard.removeFromTop (26);
    mainChordsButton.setBounds (mainHeader.removeFromRight (150));
    mainChordsCaption.setBounds (mainHeader);
    mainChordsValue.setBounds (mainCard.removeFromTop (32));
    mainChordsDetail.setBounds (mainCard);

    area.removeFromTop (12);
    auto footer = area.removeFromBottom (50);
    exportButton.setBounds (footer.removeFromLeft (132).reduced (2, 6));
    reanalyzeButton.setBounds (footer.removeFromLeft (112).reduced (2, 6));
    cancelButton.setBounds (footer.removeFromLeft (86).reduced (2, 6));
    deleteCacheButton.setBounds (footer.removeFromRight (118).reduced (2, 6));

    auto transport = area.removeFromBottom (52);
    playButton.setBounds (transport.removeFromLeft (72).reduced (2, 8));
    stopButton.setBounds (transport.removeFromLeft (72).reduced (2, 8));
    timeLabel.setBounds (transport.removeFromRight (112).reduced (2, 8));
    positionSlider.setBounds (transport.reduced (8, 7));

    timelineCaption.setBounds (area.removeFromTop (25).reduced (12, 0));
    timelineViewport.setBounds (area.reduced (10, 4));
    updateTimelineSize();
}

bool TrackLensAudioProcessorEditor::isSupportedAudioFile (const juce::File& file)
{
    return file.hasFileExtension ("wav;flac;mp3");
}

bool TrackLensAudioProcessorEditor::isInterestedInFileDrag (const juce::StringArray& files)
{
    return files.size() == 1 && isSupportedAudioFile (juce::File (files[0]));
}

void TrackLensAudioProcessorEditor::fileDragEnter (const juce::StringArray&, int, int)
{
    dragActive = true;
    repaint();
}

void TrackLensAudioProcessorEditor::fileDragExit (const juce::StringArray&)
{
    dragActive = false;
    repaint();
}

void TrackLensAudioProcessorEditor::filesDropped (const juce::StringArray& files, int, int)
{
    dragActive = false;
    repaint();
    if (files.size() == 1)
        processor.startAnalysis (juce::File (files[0]));
}

void TrackLensAudioProcessorEditor::chooseSourceFile()
{
    fileChooser = std::make_unique<juce::FileChooser> ("Choose a song or loop", juce::File {}, "*.wav;*.flac;*.mp3");
    fileChooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
        [safe = juce::Component::SafePointer<TrackLensAudioProcessorEditor> (this)] (const juce::FileChooser& chooser)
        {
            if (safe != nullptr && chooser.getResult().existsAsFile())
                safe->processor.startAnalysis (chooser.getResult());
        });
}

void TrackLensAudioProcessorEditor::chooseMidiFile()
{
    const auto source = processor.getSourceFile();
    auto suggested = source.existsAsFile()
        ? source.getSiblingFile (source.getFileNameWithoutExtension() + "-chords.mid")
        : juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("tracklens-chords.mid");
    fileChooser = std::make_unique<juce::FileChooser> ("Export chord MIDI", suggested, "*.mid");
    fileChooser->launchAsync (juce::FileBrowserComponent::saveMode
                              | juce::FileBrowserComponent::canSelectFiles
                              | juce::FileBrowserComponent::warnAboutOverwriting,
        [safe = juce::Component::SafePointer<TrackLensAudioProcessorEditor> (this)] (const juce::FileChooser& chooser)
        {
            if (safe == nullptr || chooser.getResult() == juce::File {})
                return;
            auto destination = chooser.getResult().withFileExtension ("mid");
            juce::String error;
            if (! safe->processor.exportMidi (destination, error))
                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Export failed", error);
            else
                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Export complete",
                                                        "The tempo-aware chord MIDI file is ready for FL Studio.");
        });
}

juce::String TrackLensAudioProcessorEditor::formatTime (const double seconds)
{
    const auto total = juce::jmax (0, juce::roundToInt (seconds));
    return juce::String (total / 60).paddedLeft ('0', 2) + ":"
        + juce::String (total % 60).paddedLeft ('0', 2);
}

juce::String TrackLensAudioProcessorEditor::confidenceText (const double confidence)
{
    if (confidence <= 0.0)
        return "Unavailable";
    return juce::String (juce::roundToInt (confidence * 100.0)) + "% confidence";
}

void TrackLensAudioProcessorEditor::timerCallback()
{
    displayedProgress = processor.getProgress();
    if (displayedAnalyzing != processor.isAnalyzing())
        refreshFromProcessor();
    updateTransport();
}

void TrackLensAudioProcessorEditor::changeListenerCallback (juce::ChangeBroadcaster*)
{
    refreshFromProcessor();
}

void TrackLensAudioProcessorEditor::updateTransport()
{
    const auto duration = processor.previewDuration();
    const auto position = processor.previewPosition();
    positionSlider.setRange (0.0, juce::jmax (1.0, duration), 0.001);
    if (! positionSlider.isMouseButtonDown())
        positionSlider.setValue (position, juce::dontSendNotification);
    timeLabel.setText (formatTime (position) + " / " + formatTime (duration), juce::dontSendNotification);
    timeline.setPlayhead (position);
    playButton.setButtonText (processor.isPreviewPlaying() ? "Playing" : "Play");

    if (processor.isPreviewPlaying() && timeline.getWidth() > timelineViewport.getWidth())
    {
        const auto playheadX = juce::roundToInt (duration > 0.0 ? position / duration * timeline.getWidth() : 0.0);
        const auto visible = timelineViewport.getViewArea();
        if (playheadX < visible.getX() + 25 || playheadX > visible.getRight() - 25)
            timelineViewport.setViewPosition (juce::jlimit (0, timeline.getWidth() - visible.getWidth(),
                                                           playheadX - visible.getWidth() / 2), 0);
    }
}

void TrackLensAudioProcessorEditor::updateTimelineSize()
{
    const auto duration = timeline.durationSeconds();
    const auto minimumWidth = juce::jmax (1, timelineViewport.getWidth() - 2);
    const auto desiredWidth = duration > 0.0 ? juce::roundToInt (duration * 24.0) : minimumWidth;
    timeline.setSize (juce::jmax (minimumWidth, desiredWidth), juce::jmax (100, timelineViewport.getHeight() - 12));
}

void TrackLensAudioProcessorEditor::refreshFromProcessor()
{
    const auto result = processor.getAnalysis();
    const auto multiplier = processor.getTempoMultiplier();
    const auto source = processor.getSourceName();
    sourceLabel.setText (source.isEmpty() ? "Drop a song or loop here" : source, juce::dontSendNotification);
    statusLabel.setText (processor.getStatus(), juce::dontSendNotification);
    displayedProgress = processor.getProgress();

    bpmValue.setText (result.hasTempo() ? juce::String (result.bpm * multiplier, 1) : "N/A", juce::dontSendNotification);
    bpmConfidence.setText (confidenceText (result.tempoConfidence), juce::dontSendNotification);
    scaleValue.setText (result.scale.isAvailable() ? result.scale.label : "N/A", juce::dontSendNotification);
    scaleConfidence.setText (confidenceText (result.scale.confidence), juce::dontSendNotification);
    juce::StringArray mainLabels;
    for (const auto& chord : result.mainChords)
        mainLabels.add (chord.label);
    const auto repeated = result.mainChordsKind == "repeated";
    const auto mainText = mainLabels.isEmpty()
        ? (result.mainChordsAnalyzed ? "No clear main chords found" : "Find the song's main chords")
        : mainLabels.joinIntoString (repeated ? juce::String::fromUTF8 ("  \xe2\x86\x92  ") : "  /  ");
    mainChordsValue.setText (mainText, juce::dontSendNotification);
    mainChordsValue.setTooltip (mainText);
    mainChordsDetail.setText (mainLabels.isEmpty()
        ? (result.mainChordsAnalyzed ? "Try audio with clearer, sustained harmony." : "A compact summary of the recurring harmony.")
        : (repeated ? "Repeated progression: " + juce::String (result.mainChordOccurrences)
                        + " occurrences. Chorus candidate, estimated."
                    : "Dominant chords, most prominent first. No clear repeating progression."),
        juce::dontSendNotification);

    halfTempoButton.setToggleState (multiplier == 0.5, juce::dontSendNotification);
    detectedTempoButton.setToggleState (multiplier == 1.0, juce::dontSendNotification);
    doubleTempoButton.setToggleState (multiplier == 2.0, juce::dontSendNotification);
    const auto hasTempo = result.hasTempo();
    halfTempoButton.setEnabled (hasTempo);
    detectedTempoButton.setEnabled (hasTempo);
    doubleTempoButton.setEnabled (hasTempo);

    timeline.setAnalysis (result);
    updateTimelineSize();
    const auto analyzing = processor.isAnalyzing();
    displayedAnalyzing = analyzing;
    playButton.setEnabled (processor.hasPreview());
    stopButton.setEnabled (processor.hasPreview());
    exportButton.setEnabled (hasTempo && result.hasChords() && ! analyzing);
    deleteCacheButton.setEnabled (result.isUsable() && ! analyzing);
    reanalyzeButton.setEnabled (processor.getSourceFile().existsAsFile() && ! analyzing);
    mainChordsButton.setEnabled (processor.getSourceFile().existsAsFile() && ! analyzing);
    cancelButton.setEnabled (analyzing);
    browseButton.setEnabled (! analyzing);
    repaint();
}
