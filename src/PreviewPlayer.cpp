#include "PreviewPlayer.h"

namespace tracklens
{
PreviewPlayer::PreviewPlayer()
{
    formatManager.registerBasicFormats();
    readAheadThread.startThread (juce::Thread::Priority::normal);
}

PreviewPlayer::~PreviewPlayer()
{
    unload();
    readAheadThread.stopThread (3000);
}

void PreviewPlayer::prepareToPlay (const int samplesPerBlockExpected, const double outputSampleRate)
{
    const juce::ScopedLock control (controlLock);
    const juce::ScopedLock audio (audioLock);
    blockSize = juce::jmax (1, samplesPerBlockExpected);
    deviceSampleRate = outputSampleRate > 0.0 ? outputSampleRate : 44100.0;
    transport.prepareToPlay (blockSize, deviceSampleRate);
    audioWasPlaying = false;
    prepared = true;
}

void PreviewPlayer::releaseResources()
{
    const juce::ScopedLock control (controlLock);
    const juce::ScopedLock audio (audioLock);
    transport.releaseResources();
    prepared = false;
}

void PreviewPlayer::renderNextBlock (juce::AudioBuffer<float>& output)
{
    output.clear();
    const juce::ScopedTryLock audio (audioLock);
    if (! audio.isLocked() || readerSource == nullptr)
        return;

    const auto shouldPlay = playing.load();
    const auto fadeOut = audioWasPlaying && ! shouldPlay;
    audioWasPlaying = shouldPlay;
    if (! shouldPlay && ! fadeOut)
        return;

    const auto numSamples = output.getNumSamples();
    juce::AudioSourceChannelInfo info (&output, 0, numSamples);
    transport.getNextAudioBlock (info);

    if (fadeOut)
    {
        const auto fadeSamples = juce::jmin (256, numSamples);
        output.applyGainRamp (0, fadeSamples, 1.0f, 0.0f);
        output.clear (fadeSamples, numSamples - fadeSamples);
    }
}

bool PreviewPlayer::load (const juce::File& source, juce::String& error)
{
    auto reader = std::unique_ptr<juce::AudioFormatReader> (formatManager.createReaderFor (source));
    const juce::ScopedLock control (controlLock);
    const juce::ScopedLock audio (audioLock);
    unload();
    if (reader == nullptr)
    {
        error = "Could not open the source audio for preview.";
        return false;
    }

    const auto sourceRate = reader->sampleRate;
    readerSource = std::make_unique<juce::AudioFormatReaderSource> (reader.release(), true);
    transport.setSource (readerSource.get(), 32768, &readAheadThread, sourceRate, 2);
    if (prepared)
        transport.prepareToPlay (blockSize, deviceSampleRate);
    return true;
}

void PreviewPlayer::unload()
{
    const juce::ScopedLock control (controlLock);
    const juce::ScopedLock audio (audioLock);
    playing.store (false);
    audioWasPlaying = false;
    transport.setSource (nullptr);
    readerSource.reset();
}

void PreviewPlayer::play()
{
    const juce::ScopedLock control (controlLock);
    if (readerSource == nullptr || isPlaying())
        return;

    const juce::ScopedLock audio (audioLock);
    if (transport.getCurrentPosition() >= transport.getLengthInSeconds() - 0.01)
        transport.setPosition (0.0);
    transport.start();
    playing.store (true);
}

void PreviewPlayer::stop()
{
    // AudioTransportSource::stop() sleeps until the audio thread answers, which freezes the
    // host when it is not rendering. The audio thread fades out and goes silent by itself.
    playing.store (false);
}

void PreviewPlayer::setPositionSeconds (const double seconds)
{
    const juce::ScopedLock control (controlLock);
    transport.setPosition (juce::jlimit (0.0, transport.getLengthInSeconds(), seconds));
}

double PreviewPlayer::positionSeconds() const
{
    const juce::ScopedLock control (controlLock);
    return transport.getCurrentPosition();
}

double PreviewPlayer::durationSeconds() const
{
    const juce::ScopedLock control (controlLock);
    return transport.getLengthInSeconds();
}

bool PreviewPlayer::isPlaying() const
{
    const juce::ScopedLock control (controlLock);
    return playing.load() && transport.isPlaying();
}

bool PreviewPlayer::hasAudio() const
{
    const juce::ScopedLock control (controlLock);
    return readerSource != nullptr;
}
}
