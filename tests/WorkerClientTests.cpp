// Runs the worker launcher against small shell scripts. macOS only.
#include <JuceHeader.h>
#include <cerrno>
#include <cstdlib>
#include <functional>
#include <iostream>
#include <signal.h>
#include "../src/AnalysisWorkerClient.h"

#define REQUIRE(condition) do { if (!(condition)) { std::cerr << "Check failed at line " << __LINE__ << std::endl; return 1; } } while (false)

namespace
{
struct Recorder final : tracklens::AnalysisWorkerClient::Listener
{
    void analysisProgress (double, const juce::String& stage) override { progress = stage; }
    void analysisCompleted (const tracklens::AnalysisResult&) override {}
    void analysisFailed (const juce::String& message) override { failure = message; ++failures; }

    juce::String progress, failure;
    int failures = 0;
};

bool waitUntil (const std::function<bool()>& condition)
{
    for (int wait = 0; wait < 500 && ! condition(); ++wait)
        juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
    return condition();
}

bool useWorker (const juce::File& folder, const juce::String& script)
{
    const auto file = folder.getChildFile ("fake worker.sh");
    return file.replaceWithText ("#!/bin/sh\n" + script + "\n", false, false, "\n")
        && file.setExecutePermission (true)
        && setenv ("TRACKLENS_WORKER", file.getFullPathName().toRawUTF8(), 1) == 0;
}

int test (const juce::File& folder)
{
    const auto song = folder.getChildFile (juce::String::fromUTF8 ("T\xc3\xa9st song.wav"));
    REQUIRE (song.replaceWithText ("not audio"));
    const auto cache = folder.getChildFile ("cache");

    Recorder recorder;
    tracklens::AnalysisWorkerClient client;
    client.addListener (&recorder);
    auto finished = [&] { return ! client.isRunningJob() && recorder.failures == 1; };
    auto start = [&] { recorder = {}; return client.startJob (song, cache); };

    // The request arrives whole, and events come back.
    REQUIRE (useWorker (folder, "read -r request; echo \"$request\" > '" + folder.getChildFile ("request.json").getFullPathName() + "'\n"
                                "echo '{\"type\":\"progress\",\"fraction\":0.5,\"stage\":\"Half\"}'\n"
                                "echo '{\"type\":\"error\",\"message\":\"Enough\"}'"));
    REQUIRE (start());
    REQUIRE (waitUntil (finished));
    REQUIRE (recorder.progress == "Half");
    REQUIRE (recorder.failure == "Enough");
    REQUIRE (juce::JSON::parse (folder.getChildFile ("request.json")).getProperty ("inputPath", {}).toString() == song.getFullPathName());

    // A worker that ends without reading must not end this process with SIGPIPE.
    REQUIRE (useWorker (folder, "exit 3"));
    for (int attempt = 0; attempt < 20; ++attempt)
    {
        REQUIRE (start());
        REQUIRE (waitUntil (finished));
        REQUIRE (recorder.failure.contains ("(code 3)"));
    }

    // Cancel ends the worker and what it started.
    const auto childFile = folder.getChildFile ("child.pid");
    REQUIRE (useWorker (folder, "read -r request; sleep 300 & echo $! > '" + childFile.getFullPathName() + "'\n"
                                "echo '{\"type\":\"progress\",\"fraction\":0.5,\"stage\":\"Busy\"}'\nwait"));
    REQUIRE (start());
    REQUIRE (waitUntil ([&] { return recorder.progress == "Busy"; }));
    const auto child = childFile.loadFileAsString().trim().getIntValue();
    REQUIRE (child > 0 && kill (child, 0) == 0);
    client.cancelJob();
    REQUIRE (waitUntil (finished));
    REQUIRE (recorder.failure == "Analysis cancelled.");
    REQUIRE (waitUntil ([&] { return kill (child, 0) != 0 && errno == ESRCH; }));

    // Cancel at any moment while the worker is starting.
    REQUIRE (useWorker (folder, "sleep 300"));
    for (int delay = 0; delay < 40; ++delay)
    {
        REQUIRE (start());
        juce::Thread::sleep (delay % 10);
        client.cancelJob();
        REQUIRE (waitUntil (finished));
        REQUIRE (recorder.failure == "Analysis cancelled.");
    }

    setenv ("TRACKLENS_WORKER", "/nonexistent/worker", 1);
    REQUIRE (start());
    REQUIRE (waitUntil (finished));
    REQUIRE (recorder.failure.startsWith ("Could not start"));
    return 0;
}
}

int main()
{
    const juce::ScopedJuceInitialiser_GUI juceRuntime;
    const auto folder = juce::File::getSpecialLocation (juce::File::tempDirectory)
        .getNonexistentChildFile ("tracklens-worker-tests", {}, false);
    REQUIRE (folder.createDirectory());
    const auto result = test (folder);
    folder.deleteRecursively();
    return result;
}
