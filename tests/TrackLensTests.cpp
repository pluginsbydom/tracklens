#include <JuceHeader.h>
#include <iostream>
#define REQUIRE(condition) do { if (!(condition)) { std::cerr << "Check failed at line " << __LINE__ << std::endl; return 1; } } while (false)
#include "../src/SafePaths.h"
#include "../src/AnalysisTypes.h"
#include "../src/MidiExporter.h"

int testSafePaths()
{
    using namespace tracklens;
#if JUCE_WINDOWS
    const juce::String drive = "C:\\";
#else
    const juce::String drive = "/";
#endif
    const juce::File root (drive + "cache");
    for (const auto* path : { "\\\\server\\share\\analysis.json", "//server/share/analysis.json", "\\/server\\share\\analysis.json",
                              " \\\\server\\share\\analysis.json", "\\\\?\\UNC\\server\\share\\analysis.json", "analysis.json", "" })
    {
        REQUIRE (localFileFromProject (path) == juce::File());
        REQUIRE (cachedManifestFromProject (path, root) == juce::File());
    }
#if ! JUCE_WINDOWS
    for (const auto* path : { "/net/server/share/analysis.json", "/cache/../net/server/analysis.json", "/Network/Servers/server/analysis.json",
                              "~/analysis.json", "C:\\cache\\abc\\analysis.json" })
        REQUIRE (localFileFromProject (path) == juce::File());
#endif
    REQUIRE (localFileFromProject (drive + "Music/song.wav") == juce::File (drive + "Music").getChildFile ("song.wav"));
    REQUIRE (cachedManifestFromProject (drive + "cache/abc/analysis.json", root) == root.getChildFile ("abc").getChildFile ("analysis.json"));
    REQUIRE (cachedManifestFromProject (drive + "cache/../other/analysis.json", root) == juce::File());
    REQUIRE (cachedManifestFromProject (drive + "other/analysis.json", root) == juce::File());
    REQUIRE (cachedManifestFromProject (drive + "cache/abc/other.json", root) == juce::File());
    return 0;
}

int main()
{
    if (testSafePaths() != 0)
        return 1;

    using namespace tracklens;
    REQUIRE (qualityFromString ("major") == ChordQuality::major);
    REQUIRE (qualityFromString ("minor") == ChordQuality::minor);
    REQUIRE (qualityFromString ("diminished") == ChordQuality::diminished);
    REQUIRE (chordLabel (0, ChordQuality::major) == "C");
    REQUIRE (chordLabel (9, ChordQuality::minor) == "Am");
    REQUIRE (chordLabel (11, ChordQuality::diminished) == "Bdim");
    const std::array<int, 3> majorIntervals { 0, 4, 7 };
    REQUIRE (chordIntervals (ChordQuality::major) == majorIntervals);

    const auto temporaryRoot = juce::File::getSpecialLocation (juce::File::tempDirectory)
        .getNonexistentChildFile ("tracklens-native-tests", {}, false);
    REQUIRE (temporaryRoot.createDirectory());
    const auto manifest = temporaryRoot.getChildFile ("analysis.json");
    const auto manifestJson = juce::String (R"json({
        "schemaVersion": 1,
        "settingsVersion": "tracklens-dsp-v1",
        "jobId": "test",
        "inputPath": "missing.wav",
        "sampleRate": 22050,
        "duration": 2.0,
        "tempo": {"bpm": 120.0, "confidence": 0.9},
        "scale": {"tonicPitchClass": 0, "mode": "major", "label": "C major", "confidence": 0.8},
        "beats": [0.0, 0.5, 1.0, 1.5],
        "chords": [
            {"start": 0.0, "end": 1.0, "rootPitchClass": 0, "quality": "major", "label": "C", "confidence": 0.9},
            {"start": 1.0, "end": 2.0, "rootPitchClass": 9, "quality": "minor", "label": "Am", "confidence": 0.8}
        ]
    })json");
    REQUIRE (manifest.replaceWithText (manifestJson));

    AnalysisResult result;
    juce::String error;
    REQUIRE (loadAnalysisManifest (manifest, {}, result, error));
    REQUIRE (result.bpm == 120.0);
    REQUIRE (result.scale.label == "C major");
    REQUIRE (result.chords.size() == 2);
    REQUIRE (! result.mainChordsAnalyzed);

    auto extended = juce::JSON::parse (manifestJson);
    const auto summary = juce::JSON::parse (R"json({
        "kind": "repeated", "confidence": 0.7,
        "occurrences": [{"start": 0, "end": 1}, {"start": 1, "end": 2}],
        "chords": [
            {"start": 0, "end": 0.5, "rootPitchClass": 0, "quality": "major", "confidence": 0.9},
            {"start": 0.5, "end": 1, "rootPitchClass": 9, "quality": "minor", "confidence": 0.8}
        ]
    })json");
    extended.getDynamicObject()->setProperty ("mainChords", summary);
    REQUIRE (manifest.replaceWithText (juce::JSON::toString (extended)));
    REQUIRE (loadAnalysisManifest (manifest, {}, result, error));
    REQUIRE (result.mainChordsAnalyzed);
    REQUIRE (result.mainChordsKind == "repeated");
    REQUIRE (result.mainChordOccurrences == 2);
    REQUIRE (result.mainChords.size() == 2);
    REQUIRE (result.mainChords[0].label == "C" && result.mainChords[1].label == "Am");
    REQUIRE (result.chords.size() == 2);

    const auto midiFile = temporaryRoot.getChildFile ("chords.mid");
    REQUIRE (exportChordMidi (result, 0.5, midiFile, error));
    juce::FileInputStream input (midiFile);
    juce::MidiFile midi;
    REQUIRE (input.openedOk() && midi.readFrom (input));
    REQUIRE (midi.getTimeFormat() == 960);
    REQUIRE (midi.getNumTracks() == 2);
    juce::MidiMessageSequence tempos;
    midi.findAllTempoEvents (tempos);
    REQUIRE (tempos.getNumEvents() == 1);
    REQUIRE (std::abs (tempos.getEventPointer (0)->message.getTempoSecondsPerQuarterNote() - 1.0) < 0.001);

    REQUIRE (temporaryRoot.deleteRecursively());
    return 0;
}
