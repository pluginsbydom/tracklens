#pragma once

#include <JuceHeader.h>

namespace tracklens
{
// On macOS, JUCE's application data folders are the Library folders, one level above the usual place.
inline juce::File applicationDataFolder (const juce::File::SpecialLocationType location)
{
    const auto folder = juce::File::getSpecialLocation (location);
   #if JUCE_MAC
    return folder.getChildFile ("Application Support");
   #else
    return folder;
   #endif
}

inline juce::File userDataFolder()
{
    return applicationDataFolder (juce::File::userApplicationDataDirectory).getChildFile ("TrackLens");
}

// Where the installer puts everything that is not the plugin itself.
inline juce::File installFolder()
{
   #if JUCE_MAC
    const auto root = applicationDataFolder (juce::File::commonApplicationDataDirectory);
   #else
    const auto root = juce::File::getSpecialLocation (juce::File::globalApplicationsDirectory);
   #endif
    return root.getChildFile ("Plugins by Dom").getChildFile ("TrackLens");
}
}
