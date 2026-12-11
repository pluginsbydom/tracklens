#include "AnalysisTypes.h"

#include <array>

namespace tracklens
{
namespace
{
constexpr std::array<const char*, 12> pitchNames {
    "C", "Db", "D", "Eb", "E", "F", "Gb", "G", "Ab", "A", "Bb", "B"
};

double numberProperty (juce::DynamicObject& object, const juce::Identifier& name, double fallback = 0.0)
{
    const auto value = object.getProperty (name);
    return value.isDouble() || value.isInt() || value.isInt64()
        ? static_cast<double> (value)
        : fallback;
}
}

juce::String qualityToString (const ChordQuality quality)
{
    switch (quality)
    {
        case ChordQuality::major:      return "major";
        case ChordQuality::minor:      return "minor";
        case ChordQuality::diminished: return "diminished";
        case ChordQuality::none:       return "none";
    }
    return "none";
}

ChordQuality qualityFromString (const juce::String& value)
{
    if (value == "major")      return ChordQuality::major;
    if (value == "minor")      return ChordQuality::minor;
    if (value == "diminished") return ChordQuality::diminished;
    return ChordQuality::none;
}

juce::String pitchClassName (const int pitchClass)
{
    return pitchClass >= 0 && pitchClass < 12 ? pitchNames[static_cast<std::size_t> (pitchClass)] : juce::String {};
}

juce::String chordLabel (const int rootPitchClass, const ChordQuality quality)
{
    if (quality == ChordQuality::none || rootPitchClass < 0 || rootPitchClass >= 12)
        return "N";

    auto label = pitchClassName (rootPitchClass);
    if (quality == ChordQuality::minor)      label += "m";
    if (quality == ChordQuality::diminished) label += "dim";
    return label;
}

std::array<int, 3> chordIntervals (const ChordQuality quality)
{
    switch (quality)
    {
        case ChordQuality::minor:      return { 0, 3, 7 };
        case ChordQuality::diminished: return { 0, 3, 6 };
        case ChordQuality::major:      return { 0, 4, 7 };
        case ChordQuality::none:       return { 0, 0, 0 };
    }
    return { 0, 0, 0 };
}

bool loadAnalysisManifest (const juce::File& manifest,
                           const juce::File& storedSource,
                           AnalysisResult& result,
                           juce::String& error)
{
    if (! manifest.existsAsFile())
    {
        error = "The analysis manifest is missing.";
        return false;
    }

    const auto parsed = juce::JSON::parse (manifest.loadFileAsString());
    auto* object = parsed.getDynamicObject();
    if (object == nullptr || static_cast<int> (object->getProperty ("schemaVersion")) != 1)
    {
        error = "The analysis manifest is invalid or unsupported.";
        return false;
    }

    AnalysisResult loaded;
    loaded.manifestFile = manifest;
    loaded.sourceFile = storedSource.existsAsFile()
        ? storedSource
        : juce::File (object->getProperty ("inputPath").toString());
    loaded.jobId = object->getProperty ("jobId").toString();
    loaded.sampleRate = numberProperty (*object, "sampleRate");
    loaded.durationSeconds = numberProperty (*object, "duration");

    if (auto* tempo = object->getProperty ("tempo").getDynamicObject())
    {
        loaded.bpm = numberProperty (*tempo, "bpm");
        loaded.tempoConfidence = juce::jlimit (0.0, 1.0, numberProperty (*tempo, "confidence"));
    }

    if (auto* scale = object->getProperty ("scale").getDynamicObject())
    {
        loaded.scale.tonicPitchClass = static_cast<int> (scale->getProperty ("tonicPitchClass"));
        loaded.scale.mode = scale->getProperty ("mode").toString();
        loaded.scale.label = scale->getProperty ("label").toString();
        loaded.scale.confidence = juce::jlimit (0.0, 1.0, numberProperty (*scale, "confidence"));
    }

    if (auto* beats = object->getProperty ("beats").getArray())
        for (const auto& beat : *beats)
            if (beat.isDouble() || beat.isInt() || beat.isInt64())
                loaded.beatTimes.push_back (static_cast<double> (beat));

    const auto readChords = [&loaded] (const juce::var& array, std::vector<ChordSegment>& destination)
    {
        const auto* chords = array.getArray();
        if (chords == nullptr)
            return;
        for (const auto& value : *chords)
        {
            auto* chord = value.getDynamicObject();
            if (chord == nullptr)
                continue;

            ChordSegment segment;
            segment.startSeconds = numberProperty (*chord, "start");
            segment.endSeconds = numberProperty (*chord, "end");
            segment.rootPitchClass = static_cast<int> (chord->getProperty ("rootPitchClass"));
            segment.quality = qualityFromString (chord->getProperty ("quality").toString());
            segment.label = chord->getProperty ("label").toString();
            segment.confidence = juce::jlimit (0.0, 1.0, numberProperty (*chord, "confidence"));
            if (segment.label.isEmpty())
                segment.label = chordLabel (segment.rootPitchClass, segment.quality);

            if (segment.startSeconds >= 0.0 && segment.endSeconds > segment.startSeconds
                && segment.endSeconds <= loaded.durationSeconds + 0.1)
                destination.push_back (std::move (segment));
        }
    };
    readChords (object->getProperty ("chords"), loaded.chords);
    if (auto* main = object->getProperty ("mainChords").getDynamicObject())
    {
        loaded.mainChordsAnalyzed = true;
        loaded.mainChordsKind = main->getProperty ("kind").toString();
        if (loaded.mainChordsKind == "repeated" || loaded.mainChordsKind == "dominant")
        {
            readChords (main->getProperty ("chords"), loaded.mainChords);
            std::erase_if (loaded.mainChords, [] (const auto& chord) { return ! chord.hasNotes(); });
            if (loaded.mainChords.size() > 8)
                loaded.mainChords.resize (8);
            if (auto* occurrences = main->getProperty ("occurrences").getArray())
                loaded.mainChordOccurrences = occurrences->size();
            loaded.mainChordsConfidence = juce::jlimit (0.0, 1.0, numberProperty (*main, "confidence"));
        }
    }

    if (loaded.durationSeconds <= 0.0 || loaded.sampleRate <= 0.0)
    {
        error = "The analysis manifest has invalid audio metadata.";
        return false;
    }

    result = std::move (loaded);
    return true;
}
}
