#pragma once

#include <memory>
#include <JuceHeader.h>
#include "LookAndFeel.h"
#include "PluginProcessor.h"
#include "TrackLensView.h"

// Connects the view to the processor, and owns the file choosers and alert boxes.
class TrackLensAudioProcessorEditor final : public juce::AudioProcessorEditor,
                                            public juce::FileDragAndDropTarget,
                                            private juce::Timer,
                                            private juce::ChangeListener
{
public:
    explicit TrackLensAudioProcessorEditor (TrackLensAudioProcessor&);
    ~TrackLensAudioProcessorEditor() override;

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
    void chooseSourceFile();
    void chooseMidiFile();
    void reanalyze (bool mainChordsOnly);
    void confirmDeleteCache();
    static bool isSupportedAudioFile (const juce::File& file);

    TrackLensAudioProcessor& processor;
    tracklens::TrackLensLookAndFeel lookAndFeel;
    tracklens::ViewState state;
    tracklens::TrackLensView view;
    std::unique_ptr<juce::FileChooser> fileChooser;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TrackLensAudioProcessorEditor)
};
