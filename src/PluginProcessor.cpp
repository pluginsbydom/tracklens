#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "SafePaths.h"
#include "MidiExporter.h"

TrackLensAudioProcessor::TrackLensAudioProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
    worker.addListener (this);
}

TrackLensAudioProcessor::~TrackLensAudioProcessor()
{
    worker.removeListener (this);
    worker.cancelJob();
}

void TrackLensAudioProcessor::prepareToPlay (const double sampleRate, const int samplesPerBlock)
{
    preview.prepareToPlay (samplesPerBlock, sampleRate);
}

void TrackLensAudioProcessor::releaseResources()
{
    preview.releaseResources();
}

bool TrackLensAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    return layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

void TrackLensAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    preview.renderNextBlock (buffer);
}

juce::AudioProcessorEditor* TrackLensAudioProcessor::createEditor()
{
    return new TrackLensAudioProcessorEditor (*this);
}

juce::File TrackLensAudioProcessor::cacheRoot() const
{
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
        .getChildFile ("TrackLens").getChildFile ("cache");
}

bool TrackLensAudioProcessor::startAnalysis (const juce::File& source, const bool forceReprocess,
                                            const bool mainChordsOnly)
{
    if (worker.isRunningJob() || ! source.existsAsFile())
        return false;

    preview.stop();
    juce::String previewError;
    preview.load (source, previewError);
    {
        const juce::ScopedLock lock (stateLock);
        if (source != currentSource)
        {
            currentResult = {};
            tempoMultiplier = 1.0;
        }
        currentSource = source;
    }
    updateStatus (0.01, mainChordsOnly ? "Reanalyzing the main chords..." : "Starting local analysis...");
    if (! worker.startJob (source, cacheRoot(), forceReprocess, mainChordsOnly))
    {
        updateStatus (0.0, "Could not start analysis. Check the cache folder and worker setup.", true);
        return false;
    }
    return true;
}

void TrackLensAudioProcessor::cancelAnalysis() { worker.cancelJob(); }

bool TrackLensAudioProcessor::deleteCurrentCache (juce::String& error)
{
    if (worker.isRunningJob())
    {
        error = "Cancel the active analysis before deleting its cache.";
        return false;
    }

    juce::File directory;
    {
        const juce::ScopedLock lock (stateLock);
        directory = currentResult.manifestFile.getParentDirectory();
    }
    const auto root = cacheRoot();
    if (! directory.isAChildOf (root) || directory == root)
    {
        error = "The selected cache path is outside TrackLens's cache root.";
        return false;
    }
    if (directory.exists() && ! directory.deleteRecursively())
    {
        error = "Could not delete the analysis cache.";
        return false;
    }
    {
        const juce::ScopedLock lock (stateLock);
        currentResult = {};
    }
    updateStatus (0.0, "Cache deleted. Reanalyze the source when ready.");
    return true;
}

bool TrackLensAudioProcessor::exportMidi (const juce::File& destination, juce::String& error) const
{
    tracklens::AnalysisResult result;
    double multiplier = 1.0;
    {
        const juce::ScopedLock lock (stateLock);
        result = currentResult;
        multiplier = tempoMultiplier;
    }
    return tracklens::exportChordMidi (result, multiplier, destination, error);
}

void TrackLensAudioProcessor::playPreview()                       { preview.play(); sendChangeMessage(); }
void TrackLensAudioProcessor::stopPreview()                       { preview.stop(); sendChangeMessage(); }
void TrackLensAudioProcessor::setPreviewPosition (double seconds) { preview.setPositionSeconds (seconds); }
bool TrackLensAudioProcessor::isPreviewPlaying() const             { return preview.isPlaying(); }
double TrackLensAudioProcessor::previewPosition() const            { return preview.positionSeconds(); }
bool TrackLensAudioProcessor::hasPreview() const                   { return preview.hasAudio(); }

double TrackLensAudioProcessor::previewDuration() const
{
    const auto audioDuration = preview.durationSeconds();
    if (audioDuration > 0.0)
        return audioDuration;
    const juce::ScopedLock lock (stateLock);
    return currentResult.durationSeconds;
}

void TrackLensAudioProcessor::setTempoMultiplier (const double multiplier)
{
    if (multiplier != 0.5 && multiplier != 1.0 && multiplier != 2.0)
        return;
    {
        const juce::ScopedLock lock (stateLock);
        tempoMultiplier = multiplier;
    }
    sendChangeMessage();
}

double TrackLensAudioProcessor::getTempoMultiplier() const
{
    const juce::ScopedLock lock (stateLock);
    return tempoMultiplier;
}

tracklens::AnalysisResult TrackLensAudioProcessor::getAnalysis() const
{
    const juce::ScopedLock lock (stateLock);
    return currentResult;
}

double TrackLensAudioProcessor::getProgress() const
{
    const juce::ScopedLock lock (stateLock);
    return progress;
}

juce::String TrackLensAudioProcessor::getStatus() const
{
    const juce::ScopedLock lock (stateLock);
    return status;
}

bool TrackLensAudioProcessor::isStatusError() const
{
    const juce::ScopedLock lock (stateLock);
    return statusIsError;
}

juce::String TrackLensAudioProcessor::getSourceName() const
{
    const juce::ScopedLock lock (stateLock);
    return currentSource.getFileName();
}

juce::File TrackLensAudioProcessor::getSourceFile() const
{
    const juce::ScopedLock lock (stateLock);
    return currentSource;
}

bool TrackLensAudioProcessor::isAnalyzing() const { return worker.isRunningJob(); }

void TrackLensAudioProcessor::updateStatus (const double fraction, const juce::String& message, const bool isError)
{
    {
        const juce::ScopedLock lock (stateLock);
        progress = juce::jlimit (0.0, 1.0, fraction);
        status = message;
        statusIsError = isError;
    }
    sendChangeMessage();
}

void TrackLensAudioProcessor::analysisProgress (const double fraction, const juce::String& stage)
{
    updateStatus (fraction, stage);
}

void TrackLensAudioProcessor::analysisCompleted (const tracklens::AnalysisResult& result)
{
    {
        const juce::ScopedLock lock (stateLock);
        currentResult = result;
        currentSource = result.sourceFile;
    }
    if (result.sourceFile.existsAsFile() && ! preview.hasAudio())
    {
        juce::String ignored;
        preview.load (result.sourceFile, ignored);
    }
    updateStatus (1.0, result.mainChordsAnalyzed
        ? (result.mainChords.empty() ? "No clear main chords found." : "Main chord analysis complete.")
        : (result.cacheHit ? "Loaded analysis from cache." : "Analysis complete."));
}

void TrackLensAudioProcessor::analysisFailed (const juce::String& message)
{
    updateStatus (0.0, message, message != "Analysis cancelled.");
}

bool TrackLensAudioProcessor::restoreManifest (const juce::File& manifest, const juce::File& storedSource)
{
    tracklens::AnalysisResult result;
    juce::String error;
    if (! tracklens::loadAnalysisManifest (manifest, storedSource, result, error))
        return false;
    {
        const juce::ScopedLock lock (stateLock);
        currentResult = result;
        currentSource = result.sourceFile;
    }
    if (result.sourceFile.existsAsFile())
    {
        juce::String ignored;
        preview.load (result.sourceFile, ignored);
    }
    return true;
}

void TrackLensAudioProcessor::getStateInformation (juce::MemoryBlock& destinationData)
{
    juce::ValueTree state ("TrackLensState");
    {
        const juce::ScopedLock lock (stateLock);
        state.setProperty ("source", currentSource.getFullPathName(), nullptr);
        state.setProperty ("manifest", currentResult.manifestFile.getFullPathName(), nullptr);
        state.setProperty ("tempoMultiplier", tempoMultiplier, nullptr);
    }
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destinationData);
}

void TrackLensAudioProcessor::setStateInformation (const void* data, const int sizeInBytes)
{
    const auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName ("TrackLensState"))
        return;
    const auto state = juce::ValueTree::fromXml (*xml);
    const auto source = tracklens::localFileFromProject (state.getProperty ("source").toString());
    const auto manifestPath = state.getProperty ("manifest").toString();
    const auto manifest = tracklens::cachedManifestFromProject (manifestPath, cacheRoot());
    setTempoMultiplier (static_cast<double> (state.getProperty ("tempoMultiplier", 1.0)));
    if (manifest.existsAsFile() && restoreManifest (manifest, source))
        updateStatus (1.0, source.existsAsFile() ? "Restored cached analysis."
                                                 : "Restored analysis; source audio is missing.", ! source.existsAsFile());
    else if (manifestPath.isNotEmpty())
        updateStatus (0.0, "Cached analysis is missing. Analyze the source again.", true);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new TrackLensAudioProcessor();
}
