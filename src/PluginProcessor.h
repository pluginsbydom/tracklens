#pragma once

#include <JuceHeader.h>
#include "AnalysisTypes.h"
#include "AnalysisWorkerClient.h"
#include "PreviewPlayer.h"

class TrackLensAudioProcessor final : public juce::AudioProcessor,
                                      private tracklens::AnalysisWorkerClient::Listener,
                                      public juce::ChangeBroadcaster
{
public:
    TrackLensAudioProcessor();
    ~TrackLensAudioProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destinationData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    bool startAnalysis (const juce::File& source, bool forceReprocess = false, bool mainChordsOnly = false);
    void cancelAnalysis();
    bool deleteCurrentCache (juce::String& error);
    bool exportMidi (const juce::File& destination, juce::String& error) const;

    void playPreview();
    void stopPreview();
    void setPreviewPosition (double seconds);
    [[nodiscard]] bool isPreviewPlaying() const;
    [[nodiscard]] double previewPosition() const;
    [[nodiscard]] double previewDuration() const;
    [[nodiscard]] bool hasPreview() const;

    void setTempoMultiplier (double multiplier);
    [[nodiscard]] double getTempoMultiplier() const;
    [[nodiscard]] tracklens::AnalysisResult getAnalysis() const;
    [[nodiscard]] double getProgress() const;
    [[nodiscard]] juce::String getStatus() const;
    [[nodiscard]] bool isStatusError() const;
    [[nodiscard]] juce::String getSourceName() const;
    [[nodiscard]] juce::File getSourceFile() const;
    [[nodiscard]] bool isAnalyzing() const;

private:
    void analysisProgress (double fraction, const juce::String& stage) override;
    void analysisCompleted (const tracklens::AnalysisResult& result) override;
    void analysisFailed (const juce::String& message) override;
    void updateStatus (double fraction, const juce::String& message, bool isError = false);
    bool restoreManifest (const juce::File& manifest, const juce::File& storedSource);
    [[nodiscard]] juce::File cacheRoot() const;

    tracklens::AnalysisWorkerClient worker;
    tracklens::PreviewPlayer preview;
    mutable juce::CriticalSection stateLock;
    tracklens::AnalysisResult currentResult;
    juce::File currentSource;
    double progress = 0.0;
    double tempoMultiplier = 1.0;
    juce::String status { "Drop a WAV, FLAC, or MP3 file to begin." };
    bool statusIsError = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TrackLensAudioProcessor)
};
