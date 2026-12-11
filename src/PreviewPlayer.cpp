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
    const juce::ScopedLock scopedLock (lock);
    blockSize = juce::jmax (1, samplesPerBlockExpected);
    deviceSampleRate = outputSampleRate > 0.0 ? outputSampleRate : 44100.0;
    transport.prepareToPlay (blockSize, deviceSampleRate);
    prepared = true;
}

void PreviewPlayer::releaseResources()
{
    const juce::ScopedLock scopedLock (lock);
    transport.releaseResources();
    prepared = false;
}

void PreviewPlayer::renderNextBlock (juce::AudioBuffer<float>& output)
{
    output.clear();
    const juce::ScopedTryLock scopedLock (lock);
    if (! scopedLock.isLocked() || readerSource == nullptr)
        return;
    juce::AudioSourceChannelInfo info (&output, 0, output.getNumSamples());
    transport.getNextAudioBlock (info);
}

bool PreviewPlayer::load (const juce::File& source, juce::String& error)
{
    const juce::ScopedLock scopedLock (lock);
    auto reader = std::unique_ptr<juce::AudioFormatReader> (formatManager.createReaderFor (source));
    if (reader == nullptr)
    {
        transport.stop();
        transport.setSource (nullptr);
        readerSource.reset();
        error = "Could not open the source audio for preview.";
        return false;
    }

    transport.stop();
    transport.setSource (nullptr);
    readerSource.reset();
    const auto sourceRate = reader->sampleRate;
    readerSource = std::make_unique<juce::AudioFormatReaderSource> (reader.release(), true);
    transport.setSource (readerSource.get(), 32768, &readAheadThread, sourceRate, 2);
    if (prepared)
        transport.prepareToPlay (blockSize, deviceSampleRate);
    return true;
}

void PreviewPlayer::unload()
{
    const juce::ScopedLock scopedLock (lock);
    transport.stop();
    transport.setSource (nullptr);
    readerSource.reset();
}

void PreviewPlayer::play()
{
    const juce::ScopedLock scopedLock (lock);
    if (readerSource == nullptr)
        return;
    if (transport.getCurrentPosition() >= transport.getLengthInSeconds() - 0.01)
        transport.setPosition (0.0);
    transport.start();
}

void PreviewPlayer::stop()
{
    const juce::ScopedLock scopedLock (lock);
    transport.stop();
}

void PreviewPlayer::setPositionSeconds (const double seconds)
{
    const juce::ScopedLock scopedLock (lock);
    transport.setPosition (juce::jlimit (0.0, transport.getLengthInSeconds(), seconds));
}

double PreviewPlayer::positionSeconds() const
{
    const juce::ScopedLock scopedLock (lock);
    return transport.getCurrentPosition();
}

double PreviewPlayer::durationSeconds() const
{
    const juce::ScopedLock scopedLock (lock);
    return transport.getLengthInSeconds();
}

bool PreviewPlayer::isPlaying() const
{
    const juce::ScopedLock scopedLock (lock);
    return transport.isPlaying();
}

bool PreviewPlayer::hasAudio() const
{
    const juce::ScopedLock scopedLock (lock);
    return readerSource != nullptr;
}
}
