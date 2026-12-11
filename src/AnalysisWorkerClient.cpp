#include "AnalysisWorkerClient.h"

#include <array>
#include <cstring>
#include <string>
#include <vector>

#if JUCE_WINDOWS
 #define WIN32_LEAN_AND_MEAN
 #include <windows.h>
#endif

namespace tracklens
{
namespace
{
juce::String quoteArgument (juce::String value)
{
    value = value.replace ("\"", "\\\"");
    return "\"" + value + "\"";
}

juce::File installedWorkerFile()
{
    for (const auto& folder : { juce::File::getSpecialLocation (juce::File::globalApplicationsDirectory)
                                  .getChildFile ("Plugins by Dom").getChildFile ("TrackLens"),
                              juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                                  .getChildFile ("TrackLens") })
    {
        const auto worker = folder.getChildFile ("worker").getChildFile ("tracklens_worker.exe");
        if (worker.existsAsFile())
            return worker;
    }
    return {};
}

#if JUCE_WINDOWS
// The job object holds the worker and every process it starts, and Windows ends them all when the
// job closes: a packaged worker is a launcher plus a child, so ending one process is not enough.
// Only the two listed pipe ends are inherited, so no other worker can hold this one's pipes open.
bool launchWorker (const juce::String& command, HANDLE stdinRead, HANDLE stdoutWrite, HANDLE& job, HANDLE& process)
{
    const std::wstring wideCommand (command.toWideCharPointer());
    std::vector<wchar_t> mutableCommand (wideCommand.begin(), wideCommand.end());
    mutableCommand.push_back (L'\0');

    job = CreateJobObjectW (nullptr, nullptr);
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits {};
    limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;

    SIZE_T attributeBytes = 0;
    InitializeProcThreadAttributeList (nullptr, 2, 0, &attributeBytes);
    std::vector<char> attributeStorage (attributeBytes);
    const auto attributes = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST> (attributeStorage.data());

    BOOL created = FALSE;
    PROCESS_INFORMATION information {};
    if (job != nullptr
        && SetInformationJobObject (job, JobObjectExtendedLimitInformation, &limits, sizeof (limits))
        && InitializeProcThreadAttributeList (attributes, 2, 0, &attributeBytes))
    {
        HANDLE inherited[] { stdinRead, stdoutWrite };
        STARTUPINFOEXW startup {};
        startup.StartupInfo.cb = sizeof (startup);
        startup.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
        startup.StartupInfo.hStdInput = stdinRead;
        startup.StartupInfo.hStdOutput = stdoutWrite;
        startup.StartupInfo.hStdError = stdoutWrite;
        startup.lpAttributeList = attributes;

        created = UpdateProcThreadAttribute (attributes, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST,
                                             inherited, sizeof (inherited), nullptr, nullptr)
               && UpdateProcThreadAttribute (attributes, 0, PROC_THREAD_ATTRIBUTE_JOB_LIST,
                                             &job, sizeof (job), nullptr, nullptr)
               && CreateProcessW (nullptr, mutableCommand.data(), nullptr, nullptr, TRUE,
                                  CREATE_NO_WINDOW | EXTENDED_STARTUPINFO_PRESENT,
                                  nullptr, nullptr, &startup.StartupInfo, &information);
        DeleteProcThreadAttributeList (attributes);
    }

    if (! created)
    {
        if (job != nullptr)
            CloseHandle (job);
        job = nullptr;
        return false;
    }

    CloseHandle (information.hThread);
    process = information.hProcess;
    return true;
}
#endif
}

AnalysisWorkerClient::AnalysisWorkerClient() : juce::Thread ("TrackLens analysis worker") {}

AnalysisWorkerClient::~AnalysisWorkerClient()
{
    cancelJob();
    signalThreadShouldExit();
    stopThread (5000);
    cancelPendingUpdate();
}

void AnalysisWorkerClient::addListener (Listener* listener)    { listeners.add (listener); }
void AnalysisWorkerClient::removeListener (Listener* listener) { listeners.remove (listener); }

bool AnalysisWorkerClient::startJob (const juce::File& sourceFile,
                                     const juce::File& outputDirectory,
                                     const bool forceReprocess,
                                     const bool mainChordsOnly)
{
    if (isRunningJob() || ! sourceFile.existsAsFile() || ! outputDirectory.createDirectory())
        return false;

    {
        const juce::ScopedLock lock (stateLock);
        source = sourceFile;
        outputRoot = outputDirectory;
        jobId = juce::Uuid().toString();
        force = forceReprocess;
        mainChords = mainChordsOnly;
        eventQueue.clear();
    }
    cancelled.store (false);
    running.store (true);
    if (! startThread())
    {
        running.store (false);
        return false;
    }
    return true;
}

void AnalysisWorkerClient::cancelJob()
{
    if (! running.load())
        return;
    cancelled.store (true);
#if JUCE_WINDOWS
    const juce::ScopedLock lock (stateLock);
    if (workerJob != nullptr)
        TerminateJobObject (static_cast<HANDLE> (workerJob), 2);
#endif
}

juce::String AnalysisWorkerClient::createRequestLine() const
{
    const juce::ScopedLock lock (stateLock);
    auto* object = new juce::DynamicObject();
    object->setProperty ("jobId", jobId);
    object->setProperty ("inputPath", source.getFullPathName());
    object->setProperty ("outputDir", outputRoot.getFullPathName());
    object->setProperty ("force", force);
    object->setProperty ("analysisMode", mainChords ? "mainChords" : "full");
    return juce::JSON::toString (juce::var (object), true) + "\n";
}

juce::String AnalysisWorkerClient::resolveCommandLine() const
{
    const auto installed = installedWorkerFile();
    if (installed.existsAsFile())
        return quoteArgument (installed.getFullPathName());

#if TRACKLENS_DEV_WORKER
    const auto configuredWorker = juce::SystemStats::getEnvironmentVariable ("TRACKLENS_WORKER", {});
    if (configuredWorker.isNotEmpty())
        return quoteArgument (configuredWorker);

    auto script = juce::SystemStats::getEnvironmentVariable ("TRACKLENS_WORKER_SCRIPT", {});
    if (script.isEmpty())
        script = TRACKLENS_WORKER_SCRIPT;

    auto python = juce::SystemStats::getEnvironmentVariable ("TRACKLENS_PYTHON", {});
    if (python.isEmpty())
    {
        const auto workspace = juce::File (script).getParentDirectory().getParentDirectory().getParentDirectory();
        const auto environmentPython = juce::File (script).getParentDirectory().getParentDirectory().getChildFile (".venv")
            .getChildFile ("Scripts").getChildFile ("python.exe");
        const auto portablePython = workspace.getChildFile (".tools")
            .getChildFile ("python311").getChildFile ("python.exe");
        if (environmentPython.existsAsFile())
            python = environmentPython.getFullPathName();
        else
            python = portablePython.existsAsFile() ? portablePython.getFullPathName() : "python";
    }
    return quoteArgument (python) + " -u " + quoteArgument (script);
#else
    return {};
#endif
}

juce::File AnalysisWorkerClient::partialJobDirectory() const
{
    const juce::ScopedLock lock (stateLock);
    return outputRoot.getChildFile (".partial").getChildFile (jobId);
}

void AnalysisWorkerClient::enqueue (QueuedEvent event)
{
    {
        const juce::ScopedLock lock (stateLock);
        eventQueue.push_back (std::move (event));
    }
    triggerAsyncUpdate();
}

void AnalysisWorkerClient::handleAsyncUpdate()
{
    std::deque<QueuedEvent> events;
    {
        const juce::ScopedLock lock (stateLock);
        events.swap (eventQueue);
    }
    for (const auto& event : events)
    {
        if (event.type == QueuedEvent::Type::progress)
            listeners.call ([&] (Listener& listener) { listener.analysisProgress (event.fraction, event.message); });
        else if (event.type == QueuedEvent::Type::complete)
            listeners.call ([&] (Listener& listener) { listener.analysisCompleted (event.result); });
        else
            listeners.call ([&] (Listener& listener) { listener.analysisFailed (event.message); });
    }
}

void AnalysisWorkerClient::parseEventLine (const juce::String& line)
{
    const auto parsed = juce::JSON::parse (line);
    auto* object = parsed.getDynamicObject();
    if (object == nullptr)
        return;

    const auto type = object->getProperty ("type").toString();
    if (type == "progress")
    {
        enqueue ({ QueuedEvent::Type::progress,
                   juce::jlimit (0.0, 1.0, static_cast<double> (object->getProperty ("fraction"))),
                   object->getProperty ("stage").toString(), {} });
        return;
    }
    if (type == "error")
    {
        auto message = object->getProperty ("message").toString();
        if (message.isEmpty())
            message = "The analysis worker reported an unknown error.";
        enqueue ({ QueuedEvent::Type::error, 0.0, message, {} });
        return;
    }
    if (type != "complete")
        return;

    juce::File storedSource;
    {
        const juce::ScopedLock lock (stateLock);
        storedSource = source;
    }
    AnalysisResult result;
    juce::String error;
    const auto manifest = juce::File (object->getProperty ("manifestPath").toString());
    if (! loadAnalysisManifest (manifest, storedSource, result, error))
    {
        enqueue ({ QueuedEvent::Type::error, 0.0, error, {} });
        return;
    }
    result.jobId = object->getProperty ("jobId").toString();
    result.cacheHit = static_cast<bool> (object->getProperty ("cached"));
    QueuedEvent event;
    event.type = QueuedEvent::Type::complete;
    event.result = std::move (result);
    enqueue (std::move (event));
}

void AnalysisWorkerClient::run()
{
#if JUCE_WINDOWS
    HANDLE stdoutRead = nullptr, stdoutWrite = nullptr;
    HANDLE stdinRead = nullptr, stdinWrite = nullptr;
    bool terminalEventSeen = false;
    juce::String diagnostic;

    auto fail = [this] (const juce::String& message)
    {
        enqueue ({ QueuedEvent::Type::error, 0.0, message, {} });
    };

    if (! CreatePipe (&stdoutRead, &stdoutWrite, nullptr, 0)
        || ! SetHandleInformation (stdoutWrite, HANDLE_FLAG_INHERIT, HANDLE_FLAG_INHERIT)
        || ! CreatePipe (&stdinRead, &stdinWrite, nullptr, 0)
        || ! SetHandleInformation (stdinRead, HANDLE_FLAG_INHERIT, HANDLE_FLAG_INHERIT))
    {
        if (stdoutRead != nullptr) CloseHandle (stdoutRead);
        if (stdoutWrite != nullptr) CloseHandle (stdoutWrite);
        if (stdinRead != nullptr) CloseHandle (stdinRead);
        if (stdinWrite != nullptr) CloseHandle (stdinWrite);
        running.store (false);
        fail ("Could not create pipes for the analysis worker.");
        return;
    }

    HANDLE job = nullptr, process = nullptr;
    const auto command = resolveCommandLine();
    const auto created = command.isNotEmpty() && launchWorker (command, stdinRead, stdoutWrite, job, process);
    CloseHandle (stdoutWrite);
    CloseHandle (stdinRead);
    if (! created)
    {
        CloseHandle (stdoutRead);
        CloseHandle (stdinWrite);
        running.store (false);
        fail (command.isEmpty() ? "The TrackLens worker is not installed. Reinstall TrackLens."
                                : "Could not start the TrackLens worker. Reinstall TrackLens.");
        return;
    }

    {
        const juce::ScopedLock lock (stateLock);
        workerJob = job;
        if (cancelled.load())
            TerminateJobObject (job, 2);
    }

    const auto requestString = createRequestLine();
    const auto* request = requestString.toRawUTF8();
    const auto requestBytes = static_cast<DWORD> (std::strlen (request));
    DWORD written = 0;
    if (! WriteFile (stdinWrite, request, requestBytes, &written, nullptr) || written != requestBytes)
        diagnostic = "Could not send the request to the analysis worker.";
    CloseHandle (stdinWrite);

    std::string pending;
    std::array<char, 4096> buffer {};
    DWORD bytesRead = 0;
    while (ReadFile (stdoutRead, buffer.data(), static_cast<DWORD> (buffer.size()), &bytesRead, nullptr) && bytesRead > 0)
    {
        pending.append (buffer.data(), bytesRead);
        std::size_t newline = 0;
        while ((newline = pending.find ('\n')) != std::string::npos)
        {
            auto rawLine = pending.substr (0, newline);
            pending.erase (0, newline + 1);
            const auto line = juce::String::fromUTF8 (rawLine.data(), static_cast<int> (rawLine.size())).trim();
            if (line.isEmpty())
                continue;
            const auto parsed = juce::JSON::parse (line);
            if (auto* event = parsed.getDynamicObject())
            {
                const auto eventType = event->getProperty ("type").toString();
                terminalEventSeen = terminalEventSeen || eventType == "complete" || eventType == "error";
                parseEventLine (line);
            }
            else
            {
                diagnostic = line.substring (0, 600);
            }
        }
    }

    CloseHandle (stdoutRead);
    WaitForSingleObject (process, 5000);
    DWORD exitCode = 1;
    GetExitCodeProcess (process, &exitCode);
    {
        const juce::ScopedLock lock (stateLock);
        workerJob = nullptr;
    }
    CloseHandle (job);
    CloseHandle (process);

    if (cancelled.load())
    {
        partialJobDirectory().deleteRecursively();
        fail ("Analysis cancelled.");
    }
    else if (! terminalEventSeen)
    {
        auto message = "The analysis worker exited without a result (code " + juce::String (exitCode) + ").";
        if (diagnostic.isNotEmpty())
            message += " " + diagnostic;
        fail (message);
    }
#else
    enqueue ({ QueuedEvent::Type::error, 0.0, "The TrackLens worker launcher currently supports Windows only.", {} });
#endif
    running.store (false);
}
}
