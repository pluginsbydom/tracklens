#pragma once

#include <JuceHeader.h>

namespace tracklens
{
class PreviewPlayer final
{
public:
    PreviewPlayer();
    ~PreviewPlayer();

    void prepareToPlay (int samplesPerBlockExpected, double outputSampleRate);
    void releaseResources();
    void renderNextBlock (juce::AudioBuffer<float>& output);

    bool load (const juce::File& source, juce::String& error);
    void unload();
    void play();
    void stop();
    void setPositionSeconds (double seconds);

    [[nodiscard]] double positionSeconds() const;
    [[nodiscard]] double durationSeconds() const;
    [[nodiscard]] bool isPlaying() const;
    [[nodiscard]] bool hasAudio() const;

private:
    juce::AudioFormatManager formatManager;
    juce::TimeSliceThread readAheadThread { "TrackLens audio reader" };
    std::unique_ptr<juce::AudioFormatReaderSource> readerSource;
    juce::AudioTransportSource transport;
    mutable juce::CriticalSection lock;
    double deviceSampleRate = 44100.0;
    int blockSize = 512;
    bool prepared = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PreviewPlayer)
};
}
