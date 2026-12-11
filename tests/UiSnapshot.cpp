// Renders the TrackLens window to PNG files, so its looks can be checked without a DAW.
// Usage: TrackLensUiSnapshot <output folder>. Everything shown is invented.

#include <JuceHeader.h>
#include <iostream>
#include "../src/LookAndFeel.h"
#include "../src/TrackLensView.h"

using namespace tracklens;

namespace
{
constexpr int defaultWidth = 960, defaultHeight = 720;

struct Chord
{
    int root;
    ChordQuality quality;
};
namespace chords
{
constexpr Chord am { 9, ChordQuality::minor }, f { 5, ChordQuality::major }, c { 0, ChordQuality::major },
    g { 7, ChordQuality::major }, dm { 2, ChordQuality::minor }, e { 4, ChordQuality::major },
    bdim { 11, ChordQuality::diminished }, none { -1, ChordQuality::none };
}

std::vector<ChordSegment> sequence (const std::vector<Chord>& chords, const double length)
{
    std::vector<ChordSegment> out;
    for (std::size_t i = 0; i < chords.size(); ++i)
    {
        ChordSegment segment;
        segment.startSeconds = static_cast<double> (i) * length;
        segment.endSeconds = segment.startSeconds + length;
        segment.rootPitchClass = chords[i].root;
        segment.quality = chords[i].quality;
        segment.label = chordLabel (segment.rootPitchClass, segment.quality);
        segment.confidence = 0.55 + 0.45 * static_cast<double> ((i * 7) % 5) / 4.0;
        out.push_back (segment);
    }
    return out;
}

AnalysisResult demoAnalysis()
{
    using namespace chords;
    AnalysisResult result;
    result.durationSeconds = 60.0;
    result.bpm = 120.2;
    result.tempoConfidence = 1.0;
    result.scale.tonicPitchClass = 9;
    result.scale.mode = "minor";
    result.scale.label = "A minor";
    result.scale.confidence = 0.64;
    for (double beat = 0.0; beat < 60.0; beat += 0.5)
        result.beatTimes.push_back (beat);
    result.chords = sequence ({ none, am, f, c, g, am, f, c, g, am, f, c, g, dm, e, am, bdim, e, am, f, c, g, am, f, c, g, dm, e, am, none }, 2.0);
    result.mainChordsAnalyzed = true;
    result.mainChordsKind = "repeated";
    result.mainChords = sequence ({ am, f, c, g }, 2.0);
    result.mainChordOccurrences = 8;
    return result;
}

ViewState demoState (const AnalysisResult& analysis)
{
    ViewState state;
    state.sourceName = "Paper lanterns.wav";
    state.status = "Analysis complete.";
    state.progress = 1.0;
    state.analysis = std::make_shared<const AnalysisResult> (analysis);
    state.sourceExists = state.cacheExists = state.canPlay = true;
    state.duration = analysis.durationSeconds;
    return state;
}

ViewState busyState (const double progress, const juce::String& stage)
{
    auto state = demoState (demoAnalysis());
    state.status = stage;
    state.analysis = nullptr;
    state.analyzing = true;
    state.progress = progress;
    return state;
}

class Snapshots
{
public:
    explicit Snapshots (juce::File outputFolder) : folder (std::move (outputFolder)) {}

    void save (juce::Component& component, const juce::String& name)
    {
        for (const auto scale : { 1.0f, 1.5f })
        {
            const auto image = component.createComponentSnapshot (component.getLocalBounds(), true, scale);
            const auto file = folder.getChildFile (name + (scale > 1.0f ? "@1.5x.png" : ".png"));
            file.deleteFile();
            juce::FileOutputStream stream (file);
            failed = failed || ! stream.openedOk() || ! juce::PNGImageFormat().writeImageToStream (image, stream);
        }
    }

    // Shows the states in turn, lets any animation run for a while, and saves the last one.
    void save (const juce::String& name, const std::vector<ViewState>& states, const double settle = 1000.0,
               const int width = defaultWidth, const int height = defaultHeight, const bool dragOver = false)
    {
        TrackLensView view;
        view.setLookAndFeel (&look);
        view.setSize (width, height);
        for (const auto& state : states)
            view.setState (state);
        view.setDragOver (dragOver);
        view.advance (settle);
        save (view, name);
        view.setLookAndFeel (nullptr);
    }

    bool failed = false;

private:
    TrackLensLookAndFeel look;
    juce::File folder;
};
}

int main (int argc, char* argv[])
{
    if (argc != 2)
    {
        std::cerr << "Usage: TrackLensUiSnapshot <output folder>\n";
        return 2;
    }
    const juce::ScopedJuceInitialiser_GUI gui;
    const auto folder = juce::File::getCurrentWorkingDirectory().getChildFile (juce::String::fromUTF8 (argv[1]));
    if (! folder.createDirectory())
        return 1;
    Snapshots shots (folder);

    ViewState empty;
    empty.status = "Drop a WAV, FLAC, or MP3 file to begin.";
    shots.save ("01-empty", { empty });
    shots.save ("02-empty-drag", { empty }, 1000.0, defaultWidth, defaultHeight, true);

    auto lost = empty;
    lost.status = "Cached analysis is missing. Analyze the source again.";
    lost.statusIsError = true;
    shots.save ("03-empty-cache-missing", { lost });

    const auto busy = busyState (0.42, "Finding tempo and beats...");
    shots.save ("04-busy", { busy });

    const auto loaded = demoState (demoAnalysis());
    shots.save ("05-loaded", { loaded });
    shots.save ("06-loaded-drag", { loaded }, 1000.0, defaultWidth, defaultHeight, true);

    auto playing = loaded;
    playing.playing = true;
    playing.position = 12.7;
    playing.status = "Restored cached analysis.";
    shots.save ("07-playing", { playing });
    auto foreign = playing;
    foreign.position = 34.5;
    shots.save ("08-playing-foreign-chord", { foreign });

    auto reanalyzing = loaded;
    reanalyzing.analyzing = true;
    reanalyzing.status = "Building the chord timeline...";
    reanalyzing.progress = 0.75;
    shots.save ("09-reanalyzing", { reanalyzing });

    auto ending = busyState (1.0, "Analysis complete.");
    shots.save ("10-finish-150ms", { ending, loaded }, 0.15);
    shots.save ("11-finish-300ms", { ending, loaded }, 0.3);

    auto failed = busyState (0.0, "The analysis worker exited without a result (code 3221225477). "
                                  "Traceback: the audio file ended before its header said it would.");
    failed.analyzing = false;
    failed.statusIsError = true;
    failed.cacheExists = false;
    shots.save ("12-error", { failed });

    auto unreadable = failed;
    unreadable.canPlay = false;
    unreadable.duration = 0.0;
    shots.save ("13-error-no-preview", { unreadable });

    auto missing = loaded;
    missing.status = "Restored analysis; source audio is missing.";
    missing.statusIsError = true;
    missing.sourceExists = missing.canPlay = false;
    shots.save ("14-source-missing", { missing });

    auto longest = demoAnalysis();
    longest.scale.tonicPitchClass = 1;
    longest.scale.mode = "major";
    longest.scale.label = "Db major";
    longest.bpm = 119.9;
    longest.mainChordsKind = "dominant";
    longest.mainChords = sequence ({ { 1, ChordQuality::major }, { 10, ChordQuality::minor }, { 6, ChordQuality::major },
                                     { 8, ChordQuality::major }, { 3, ChordQuality::minor }, { 0, ChordQuality::diminished },
                                     { 5, ChordQuality::minor }, { 10, ChordQuality::diminished } }, 2.0);
    auto longState = demoState (longest);
    longState.sourceName = "The long way home from the last station on the northern line (extended midnight version) [final master 4].flac";
    longState.status = failed.status;
    longState.statusIsError = true;
    longState.tempoMultiplier = 2.0;
    shots.save ("15-longest", { longState });
    shots.save ("16-longest-minimum", { longState }, 1000.0, 820, 640);
    auto longBusy = busy;
    longBusy.sourceName = longState.sourceName;
    shots.save ("17-longest-busy-minimum", { longBusy }, 1000.0, 820, 640);
    longBusy.sourceName = "the_long_way_home_from_the_last_station_on_the_northern_line_final_master_4.flac";
    shots.save ("18-unbroken-busy-minimum", { longBusy }, 1000.0, 820, 640);

    auto unclear = demoAnalysis();
    unclear.bpm = 0.0;
    unclear.scale = {};
    unclear.mainChords.clear();
    unclear.mainChordsKind = "unavailable";
    shots.save ("19-unclear", { demoState (unclear) });

    auto unsearched = demoAnalysis();
    unsearched.mainChordsAnalyzed = false;
    unsearched.mainChords.clear();
    unsearched.durationSeconds = 8.0;
    unsearched.chords = sequence ({ chords::am, chords::f, chords::c, chords::g }, 2.0);
    shots.save ("20-short-loop", { demoState (unsearched) });

    shots.save ("21-empty-minimum", { empty }, 1000.0, 820, 640);
    shots.save ("22-playing-minimum", { playing }, 1000.0, 820, 640);
    shots.save ("23-empty-maximum", { empty }, 1000.0, 1500, 1080);
    shots.save ("24-playing-maximum", { playing }, 1000.0, 1500, 1080);

    TrackLensLookAndFeel look;
    const std::unique_ptr<juce::AlertWindow> confirm (look.createAlertWindow (
        "Delete cached analysis?", "This removes TrackLens results for the current source. The audio file is not changed.",
        "Delete", "Keep", {}, juce::MessageBoxIconType::WarningIcon, 2, nullptr));
    shots.save (*confirm, "25-alert-confirm");
    const std::unique_ptr<juce::AlertWindow> done (look.createAlertWindow (
        "Export complete", "The tempo-aware chord MIDI file is ready for FL Studio.", "OK", {}, {},
        juce::MessageBoxIconType::InfoIcon, 1, nullptr));
    shots.save (*done, "26-alert-done");

    std::cout << "Snapshots: " << folder.getFullPathName() << "\n";
    return shots.failed ? 1 : 0;
}
