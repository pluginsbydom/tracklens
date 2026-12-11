#pragma once

#include <atomic>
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
    std::atomic<bool> playing { false };

    // The audio thread try-locks audioLock and outputs silence if it fails, so hold that one only
    // to change what is loaded or where it plays from. Readers take controlLock, always before audioLock.
    mutable juce::CriticalSection controlLock;
    juce::CriticalSection audioLock;
    bool audioWasPlaying = false;
    double deviceSampleRate = 44100.0;
    int blockSize = 512;
    bool prepared = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PreviewPlayer)
};
}
