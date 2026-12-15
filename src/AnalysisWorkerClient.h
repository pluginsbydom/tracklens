#pragma once

#include <atomic>
#include <deque>
#include <JuceHeader.h>
#include "AnalysisTypes.h"

namespace tracklens
{
class AnalysisWorkerClient final : private juce::Thread,
                                   private juce::AsyncUpdater
{
public:
    class Listener
    {
    public:
        virtual ~Listener() = default;
        virtual void analysisProgress (double fraction, const juce::String& stage) = 0;
        virtual void analysisCompleted (const AnalysisResult& result) = 0;
        virtual void analysisFailed (const juce::String& message) = 0;
    };

    AnalysisWorkerClient();
    ~AnalysisWorkerClient() override;

    void addListener (Listener* listener);
    void removeListener (Listener* listener);
    bool startJob (const juce::File& sourceFile,
                   const juce::File& outputDirectory,
                   bool forceReprocess = false,
                   bool mainChordsOnly = false);
    void cancelJob();

    [[nodiscard]] bool isRunningJob() const noexcept { return running.load() || isThreadRunning(); }

private:
    struct QueuedEvent
    {
        enum class Type { progress, complete, error } type = Type::progress;
        double fraction = 0.0;
        juce::String message;
        AnalysisResult result;
    };

    void run() override;
    void handleAsyncUpdate() override;
    void enqueue (QueuedEvent event);
    void parseEventLine (const juce::String& line);
    [[nodiscard]] juce::String createRequestLine() const;
    [[nodiscard]] juce::StringArray resolveCommand() const;
    [[nodiscard]] juce::File partialJobDirectory() const;

    mutable juce::CriticalSection stateLock;
    juce::ListenerList<Listener> listeners;
    std::deque<QueuedEvent> eventQueue;
    juce::File source;
    juce::File outputRoot;
    juce::String jobId;
    bool force = false;
    bool mainChords = false;
    std::atomic<bool> running { false };
    std::atomic<bool> cancelled { false };

#if JUCE_WINDOWS
    void* workerJob = nullptr;
#elif JUCE_MAC
    int workerPid = 0; // also the id of the process group that holds everything the worker starts
#endif

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AnalysisWorkerClient)
};
}
