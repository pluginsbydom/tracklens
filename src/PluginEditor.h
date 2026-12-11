#pragma once

#include <memory>
#include <JuceHeader.h>
#include "ChordTimeline.h"
#include "PluginProcessor.h"

class TrackLensAudioProcessorEditor final : public juce::AudioProcessorEditor,
                                            public juce::FileDragAndDropTarget,
                                            private juce::Timer,
                                            private juce::ChangeListener
{
public:
    explicit TrackLensAudioProcessorEditor (TrackLensAudioProcessor&);
    ~TrackLensAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void fileDragEnter (const juce::StringArray&, int, int) override;
    void fileDragExit (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray& files, int, int) override;

private:
    void timerCallback() override;
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void refreshFromProcessor();
    void updateTransport();
    void updateTimelineSize();
    void chooseSourceFile();
    void chooseMidiFile();
    static bool isSupportedAudioFile (const juce::File& file);
    static juce::String formatTime (double seconds);
    static juce::String confidenceText (double confidence);

    TrackLensAudioProcessor& processor;
    juce::Label titleLabel;
    juce::Label sourceLabel;
    juce::Label statusLabel;
    juce::Label bpmCaption;
    juce::Label bpmValue;
    juce::Label bpmConfidence;
    juce::Label scaleCaption;
    juce::Label scaleValue;
    juce::Label scaleConfidence;
    juce::Label timelineCaption;
    juce::Label mainChordsCaption;
    juce::Label mainChordsValue;
    juce::Label mainChordsDetail;
    juce::Label timeLabel;
    juce::TextButton browseButton { "Choose file" };
    juce::TextButton halfTempoButton { "0.5x" };
    juce::TextButton detectedTempoButton { "Detected" };
    juce::TextButton doubleTempoButton { "2x" };
    juce::TextButton playButton { "Play" };
    juce::TextButton stopButton { "Stop" };
    juce::TextButton exportButton { "Export MIDI" };
    juce::TextButton reanalyzeButton { "Reanalyze" };
    juce::TextButton mainChordsButton { "Find main chords" };
    juce::TextButton cancelButton { "Cancel" };
    juce::TextButton deleteCacheButton { "Delete cache" };
    juce::Slider positionSlider;
    tracklens::ChordTimeline timeline;
    juce::Viewport timelineViewport;
    double displayedProgress = 0.0;
    juce::ProgressBar progressBar { displayedProgress };
    std::unique_ptr<juce::FileChooser> fileChooser;
    bool dragActive = false;
    bool displayedAnalyzing = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TrackLensAudioProcessorEditor)
};
