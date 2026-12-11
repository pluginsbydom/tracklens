#pragma once

#include <JuceHeader.h>
#include <vector>

namespace tracklens
{
enum class ChordQuality
{
    major,
    minor,
    diminished,
    none
};

struct ScaleResult
{
    int tonicPitchClass = -1;
    juce::String mode;
    juce::String label;
    double confidence = 0.0;

    [[nodiscard]] bool isAvailable() const noexcept
    {
        return tonicPitchClass >= 0 && tonicPitchClass < 12
            && (mode == "major" || mode == "minor");
    }
};

struct ChordSegment
{
    double startSeconds = 0.0;
    double endSeconds = 0.0;
    int rootPitchClass = -1;
    ChordQuality quality = ChordQuality::none;
    juce::String label { "N" };
    double confidence = 0.0;

    [[nodiscard]] bool hasNotes() const noexcept
    {
        return rootPitchClass >= 0 && rootPitchClass < 12 && quality != ChordQuality::none;
    }
};

struct AnalysisResult
{
    juce::String jobId;
    juce::File sourceFile;
    juce::File manifestFile;
    double sampleRate = 0.0;
    double durationSeconds = 0.0;
    double bpm = 0.0;
    double tempoConfidence = 0.0;
    ScaleResult scale;
    std::vector<double> beatTimes;
    std::vector<ChordSegment> chords;
    bool mainChordsAnalyzed = false;
    juce::String mainChordsKind;
    std::vector<ChordSegment> mainChords;
    int mainChordOccurrences = 0;
    double mainChordsConfidence = 0.0;
    bool cacheHit = false;

    [[nodiscard]] bool hasTempo() const noexcept { return bpm > 0.0; }
    [[nodiscard]] bool hasChords() const noexcept { return ! chords.empty(); }
    [[nodiscard]] bool isUsable() const noexcept
    {
        return manifestFile.existsAsFile() && durationSeconds > 0.0;
    }
};

[[nodiscard]] juce::String qualityToString (ChordQuality quality);
[[nodiscard]] ChordQuality qualityFromString (const juce::String& value);
[[nodiscard]] juce::String pitchClassName (int pitchClass);
[[nodiscard]] juce::String chordLabel (int rootPitchClass, ChordQuality quality);
[[nodiscard]] std::array<int, 3> chordIntervals (ChordQuality quality);

bool loadAnalysisManifest (const juce::File& manifest,
                           const juce::File& storedSource,
                           AnalysisResult& result,
                           juce::String& error);
}
