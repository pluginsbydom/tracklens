#include "PluginEditor.h"

TrackLensAudioProcessorEditor::TrackLensAudioProcessorEditor (TrackLensAudioProcessor& owner)
    : AudioProcessorEditor (&owner), processor (owner)
{
    addAndMakeVisible (view);
    // After the view is added: only then does JUCE tell its controls about the new look.
    setLookAndFeel (&lookAndFeel);

    view.onChooseFile = [this] { chooseSourceFile(); };
    view.onPlay = [this] { processor.playPreview(); };
    view.onPause = [this] { processor.stopPreview(); };
    view.onSeek = [this] (const double seconds) { processor.setPreviewPosition (seconds); };
    view.onTempoMultiplier = [this] (const double multiplier) { processor.setTempoMultiplier (multiplier); };
    view.onExport = [this] { chooseMidiFile(); };
    view.onReanalyze = [this] { reanalyze (false); };
    view.onFindMainChords = [this] { reanalyze (true); };
    view.onCancel = [this] { processor.cancelAnalysis(); };
    view.onDeleteCache = [this] { confirmDeleteCache(); };
    view.getPosition = [this] { return processor.previewPosition(); };

    setResizable (true, true);
    setResizeLimits (820, 640, 1500, 1080);
    setSize (960, 720);

    processor.addChangeListener (this);
    refreshFromProcessor();
    startTimerHz (15);
}

TrackLensAudioProcessorEditor::~TrackLensAudioProcessorEditor()
{
    stopTimer();
    processor.removeChangeListener (this);
    setLookAndFeel (nullptr);
}

void TrackLensAudioProcessorEditor::resized()
{
    view.setBounds (getLocalBounds());
}

bool TrackLensAudioProcessorEditor::isSupportedAudioFile (const juce::File& file)
{
    return file.hasFileExtension ("wav;flac;mp3");
}

bool TrackLensAudioProcessorEditor::isInterestedInFileDrag (const juce::StringArray& files)
{
    // A drop during a job does nothing, so do not invite one.
    return files.size() == 1 && isSupportedAudioFile (juce::File (files[0])) && ! processor.isAnalyzing();
}

void TrackLensAudioProcessorEditor::fileDragEnter (const juce::StringArray&, int, int)
{
    view.setDragOver (true);
}

void TrackLensAudioProcessorEditor::fileDragExit (const juce::StringArray&)
{
    view.setDragOver (false);
}

void TrackLensAudioProcessorEditor::filesDropped (const juce::StringArray& files, int, int)
{
    view.setDragOver (false);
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
                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Export failed", error,
                                                        {}, safe.getComponent());
            else
                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Export complete",
                                                        "The tempo-aware chord MIDI file is ready for FL Studio.",
                                                        {}, safe.getComponent());
        });
}

void TrackLensAudioProcessorEditor::reanalyze (const bool mainChordsOnly)
{
    const auto source = processor.getSourceFile();
    if (source.existsAsFile())
        processor.startAnalysis (source, true, mainChordsOnly);
}

void TrackLensAudioProcessorEditor::confirmDeleteCache()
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
                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Cache", error,
                                                        {}, safe.getComponent());
        }));
}

void TrackLensAudioProcessorEditor::timerCallback()
{
    if (state.analyzing != processor.isAnalyzing())
        refreshFromProcessor();
    else
        updateTransport();
}

void TrackLensAudioProcessorEditor::changeListenerCallback (juce::ChangeBroadcaster*)
{
    refreshFromProcessor();
}

void TrackLensAudioProcessorEditor::updateTransport()
{
    state.progress = processor.getProgress();
    state.playing = processor.isPreviewPlaying();
    state.position = processor.previewPosition();
    state.duration = processor.previewDuration();
    view.setState (state);
}

void TrackLensAudioProcessorEditor::refreshFromProcessor()
{
    const auto result = processor.getAnalysis();
    state.sourceName = processor.getSourceName();
    state.status = processor.getStatus();
    state.statusIsError = processor.isStatusError();
    state.analyzing = processor.isAnalyzing();
    state.analysis = result.durationSeconds > 0.0 ? std::make_shared<const tracklens::AnalysisResult> (result) : nullptr;
    state.tempoMultiplier = processor.getTempoMultiplier();
    state.sourceExists = processor.getSourceFile().existsAsFile();
    state.cacheExists = result.isUsable();
    state.canPlay = processor.hasPreview();
    updateTransport();
}
