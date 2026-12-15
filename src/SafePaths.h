#pragma once

#include <JuceHeader.h>

namespace tracklens
{
// Project files can come from strangers. Even checking whether a network path exists makes Windows
// sign in to that server, and macOS mount it, so paths read from a project must be local before they are touched.
inline juce::File localFileFromProject (const juce::String& path)
{
#if JUCE_WINDOWS
    const auto normalised = path.trim().replaceCharacter ('/', '\\');
    if (normalised.startsWith ("\\\\") || ! juce::File::isAbsolutePath (normalised))
        return {};
    return juce::File (normalised);
#else
    const auto trimmed = path.trim();
    if (! trimmed.startsWithChar ('/') || trimmed.startsWith ("//"))
        return {};
    const juce::File file (trimmed);
    for (const auto* mounts : { "/net", "/Network" })
        if (file == juce::File (mounts) || file.isAChildOf (juce::File (mounts)))
            return {};
    return file;
#endif
}

// The worker only ever writes manifests inside the cache, so a project may only point there.
inline juce::File cachedManifestFromProject (const juce::String& path, const juce::File& cacheRoot)
{
    const auto file = localFileFromProject (path);
    return file.isAChildOf (cacheRoot) && file.getFileName() == "analysis.json" ? file : juce::File();
}
}
