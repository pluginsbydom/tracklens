#include "AnalysisWorkerClient.h"
#include "AppPaths.h"

#include <array>
#include <initializer_list>
#include <string>
#include <vector>

#if JUCE_WINDOWS
 #define WIN32_LEAN_AND_MEAN
 #include <windows.h>
#elif JUCE_MAC
 #include <cerrno>
 #include <crt_externs.h>
 #include <fcntl.h>
 #include <poll.h>
 #include <signal.h>
 #include <spawn.h>
 #include <sys/wait.h>
 #include <unistd.h>
#endif

namespace tracklens
{
namespace
{
juce::File installedWorkerFile()
{
#if JUCE_WINDOWS
    const auto* name = "tracklens_worker.exe";
#else
    const auto* name = "tracklens_worker";
#endif
    for (const auto& folder : { installFolder(), userDataFolder() })
    {
        const auto worker = folder.getChildFile ("worker").getChildFile (name);
        if (worker.existsAsFile())
            return worker;
    }
    return {};
}

#if JUCE_WINDOWS
juce::String quoteArgument (juce::String value)
{
    value = value.replace ("\"", "\\\"");
    return "\"" + value + "\"";
}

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
#elif JUCE_MAC
bool openPipe (int (&ends)[2])
{
    if (pipe (ends) != 0)
        return false;
    for (const auto end : ends)
        fcntl (end, F_SETFD, FD_CLOEXEC);
    // A worker that has already ended must not end the DAW with SIGPIPE.
    fcntl (ends[1], F_SETNOSIGPIPE, 1);
    return true;
}

void closeEnds (std::initializer_list<int> ends)
{
    for (const auto end : ends)
        if (end >= 0)
            close (end);
}

// The worker leads a new process group, so that one kill ends it and every process it starts.
// It inherits only the two listed pipe ends, so no other worker can hold this one's pipes open.
bool spawnWorker (const juce::StringArray& command, const int stdinRead, const int stdoutWrite, pid_t& pid)
{
    std::vector<std::string> arguments;
    for (const auto& argument : command)
        arguments.push_back (argument.toStdString());
    std::vector<char*> argumentPointers;
    for (auto& argument : arguments)
        argumentPointers.push_back (argument.data());
    argumentPointers.push_back (nullptr);

    posix_spawn_file_actions_t files;
    posix_spawnattr_t attributes;
    posix_spawn_file_actions_init (&files);
    posix_spawnattr_init (&attributes);
    posix_spawn_file_actions_adddup2 (&files, stdinRead, STDIN_FILENO);
    posix_spawn_file_actions_adddup2 (&files, stdoutWrite, STDOUT_FILENO);
    posix_spawn_file_actions_adddup2 (&files, stdoutWrite, STDERR_FILENO);
    const auto configured = posix_spawnattr_setpgroup (&attributes, 0) == 0
                         && posix_spawnattr_setflags (&attributes, POSIX_SPAWN_SETPGROUP | POSIX_SPAWN_CLOEXEC_DEFAULT) == 0;
    const auto created = configured
        && posix_spawnp (&pid, argumentPointers[0], &files, &attributes, argumentPointers.data(), *_NSGetEnviron()) == 0;
    posix_spawnattr_destroy (&attributes);
    posix_spawn_file_actions_destroy (&files);
    return created;
}

// Gives the worker 5 seconds to end by itself. Its id stays reserved until the waitpid that sees it end.
int reapWorker (const pid_t pid)
{
    int status = 0;
    pid_t ended = 0;
    for (int wait = 0; wait < 250 && ended == 0; ++wait)
    {
        ended = waitpid (pid, &status, WNOHANG);
        if (ended == 0)
            juce::Thread::sleep (20);
    }
    if (ended == 0)
    {
        kill (-pid, SIGKILL);
        do
            ended = waitpid (pid, &status, 0);
        while (ended < 0 && errno == EINTR);
    }
    if (ended != pid)
        return 1;
    return WIFEXITED (status) ? WEXITSTATUS (status) : 128 + WTERMSIG (status);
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
#elif JUCE_MAC
    const juce::ScopedLock lock (stateLock);
    if (workerPid != 0)
        kill (-workerPid, SIGKILL);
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

juce::StringArray AnalysisWorkerClient::resolveCommand() const
{
    const auto installed = installedWorkerFile();
    if (installed.existsAsFile())
        return juce::StringArray (installed.getFullPathName());

#if TRACKLENS_DEV_WORKER
    const auto configuredWorker = juce::SystemStats::getEnvironmentVariable ("TRACKLENS_WORKER", {});
    if (configuredWorker.isNotEmpty())
        return juce::StringArray (configuredWorker);

    auto script = juce::SystemStats::getEnvironmentVariable ("TRACKLENS_WORKER_SCRIPT", {});
    if (script.isEmpty())
        script = TRACKLENS_WORKER_SCRIPT;

    auto python = juce::SystemStats::getEnvironmentVariable ("TRACKLENS_PYTHON", {});
    if (python.isEmpty())
    {
        const auto repository = juce::File (script).getParentDirectory().getParentDirectory();
#if JUCE_WINDOWS
        const auto environment = repository.getChildFile (".venv/Scripts/python.exe");
        const auto portable = repository.getSiblingFile (".tools").getChildFile ("python311/python.exe");
        python = environment.existsAsFile() ? environment.getFullPathName()
               : portable.existsAsFile() ? portable.getFullPathName() : "python";
#else
        const auto environment = repository.getChildFile (".venv/bin/python");
        python = environment.existsAsFile() ? environment.getFullPathName() : "python3";
#endif
    }
    return { python, "-u", script };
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
    bool terminalEventSeen = false;
    juce::String diagnostic;
    juce::int64 exitCode = 1;

    auto fail = [this] (const juce::String& message)
    {
        enqueue ({ QueuedEvent::Type::error, 0.0, message, {} });
    };

    std::string pending;
    auto receive = [&] (const char* data, const std::size_t size)
    {
        pending.append (data, size);
        std::size_t newline = 0;
        while ((newline = pending.find ('\n')) != std::string::npos)
        {
            const auto rawLine = pending.substr (0, newline);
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
    };

    const auto command = resolveCommand();
    if (command.isEmpty())
    {
        running.store (false);
        fail ("The TrackLens worker is not installed. Reinstall TrackLens.");
        return;
    }
    const auto requestString = createRequestLine();
    std::array<char, 4096> buffer {};

#if JUCE_WINDOWS
    HANDLE stdoutRead = nullptr, stdoutWrite = nullptr;
    HANDLE stdinRead = nullptr, stdinWrite = nullptr;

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

    juce::StringArray quotedCommand;
    for (const auto& argument : command)
        quotedCommand.add (quoteArgument (argument));

    HANDLE job = nullptr, process = nullptr;
    const auto created = launchWorker (quotedCommand.joinIntoString (" "), stdinRead, stdoutWrite, job, process);
    CloseHandle (stdoutWrite);
    CloseHandle (stdinRead);

    if (! created)
    {
        CloseHandle (stdoutRead);
        CloseHandle (stdinWrite);
        running.store (false);
        fail ("Could not start the TrackLens worker. Reinstall TrackLens.");
        return;
    }

    {
        const juce::ScopedLock lock (stateLock);
        workerJob = job;
        if (cancelled.load())
            TerminateJobObject (job, 2);
    }

    const auto requestBytes = static_cast<DWORD> (requestString.getNumBytesAsUTF8());
    DWORD written = 0;
    if (! WriteFile (stdinWrite, requestString.toRawUTF8(), requestBytes, &written, nullptr) || written != requestBytes)
        diagnostic = "Could not send the request to the analysis worker.";
    CloseHandle (stdinWrite);

    DWORD bytesRead = 0;
    while (ReadFile (stdoutRead, buffer.data(), static_cast<DWORD> (buffer.size()), &bytesRead, nullptr) && bytesRead > 0)
        receive (buffer.data(), bytesRead);

    CloseHandle (stdoutRead);
    WaitForSingleObject (process, 5000);
    DWORD processExitCode = 1;
    GetExitCodeProcess (process, &processExitCode);
    exitCode = processExitCode;
    {
        const juce::ScopedLock lock (stateLock);
        workerJob = nullptr;
    }
    CloseHandle (job);
    CloseHandle (process);
#elif JUCE_MAC
    int input[] { -1, -1 }, output[] { -1, -1 };
    if (! openPipe (input) || ! openPipe (output))
    {
        closeEnds ({ input[0], input[1], output[0], output[1] });
        running.store (false);
        fail ("Could not create pipes for the analysis worker.");
        return;
    }

    pid_t pid = 0;
    const auto created = spawnWorker (command, input[0], output[1], pid);
    closeEnds ({ input[0], output[1] });

    if (! created)
    {
        closeEnds ({ input[1], output[0] });
        running.store (false);
        fail ("Could not start the TrackLens worker. Reinstall TrackLens.");
        return;
    }

    {
        const juce::ScopedLock lock (stateLock);
        workerPid = pid;
        if (cancelled.load())
            kill (-pid, SIGKILL);
    }

    const auto* unsent = requestString.toRawUTF8();
    auto unsentBytes = requestString.getNumBytesAsUTF8();
    while (unsentBytes > 0)
    {
        const auto written = write (input[1], unsent, unsentBytes);
        if (written < 0 && errno == EINTR)
            continue;
        if (written <= 0)
        {
            diagnostic = "Could not send the request to the analysis worker.";
            break;
        }
        unsent += written;
        unsentBytes -= static_cast<std::size_t> (written);
    }
    closeEnds ({ input[1] });

    // Waiting for the pipe to close is not enough on its own: Cancel can miss a process that the worker
    // started at that very moment, and that process keeps the pipe open. So while a Cancel is pending,
    // the whole group is ended again every tenth of a second.
    for (;;)
    {
        pollfd watched { output[0], POLLIN, 0 };
        const auto ready = poll (&watched, 1, 100);
        if (ready < 0)
        {
            if (errno == EINTR)
                continue;
            break;
        }
        if (ready == 0)
        {
            if (cancelled.load())
            {
                const juce::ScopedLock lock (stateLock);
                if (workerPid != 0)
                    kill (-workerPid, SIGKILL);
            }
            continue;
        }
        const auto bytesRead = read (output[0], buffer.data(), buffer.size());
        if (bytesRead > 0)
            receive (buffer.data(), static_cast<std::size_t> (bytesRead));
        else if (bytesRead == 0 || errno != EINTR)
            break;
    }
    closeEnds ({ output[0] });

    // Once reaped, the id may belong to something else, so Cancel must not see it any more.
    {
        const juce::ScopedLock lock (stateLock);
        workerPid = 0;
    }
    exitCode = reapWorker (pid);
#else
    #error The worker launcher supports Windows and macOS only.
#endif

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

    running.store (false);
}
}
