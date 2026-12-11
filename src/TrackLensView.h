#pragma once

#include <functional>
#include <memory>
#include <JuceHeader.h>
#include "AnalysisTypes.h"
#include "ChordTimeline.h"
#include "HarmonyWheel.h"

namespace tracklens
{
struct ViewState
{
    juce::String sourceName;
    juce::String status;
    bool statusIsError = false;
    bool analyzing = false;
    double progress = 0.0;
    std::shared_ptr<const AnalysisResult> analysis;   // Null until there is a result.
    double tempoMultiplier = 1.0;
    bool sourceExists = false;
    bool cacheExists = false;

    bool canPlay = false;
    bool playing = false;
    double position = 0.0;
    double duration = 0.0;
};

// The whole window. Knows nothing about the processor.
class TrackLensView final : public juce::Component
{
public:
    TrackLensView();

    void setState (const ViewState& next);
    void setDragOver (bool shouldShow);

    // Moves the animations on. Returns true while something is still moving.
    bool advance (double seconds);

    void paint (juce::Graphics&) override;
    void resized() override;

    std::function<void()> onChooseFile, onPlay, onPause, onExport, onReanalyze, onFindMainChords, onCancel, onDeleteCache;
    std::function<void (double)> onSeek, onTempoMultiplier;
    // Asked once per frame while playing.
    std::function<double()> getPosition;

private:
    enum class Screen { empty, busy, unanalyzed, results };

    struct BandViewport final : juce::Viewport
    {
        void visibleAreaChanged (const juce::Rectangle<int>&) override { if (onScroll) onScroll(); }
        std::function<void()> onScroll;
    };

    [[nodiscard]] Screen screen() const;
    [[nodiscard]] bool hasBand() const { return state.duration > 0.0; }
    void refresh();
    void refreshWheel (bool fromFullColour = false);
    void refreshBand();
    void showPosition (double seconds);
    void seek (double seconds);
    void followPlayhead (double seconds);
    void updateFrames();
    void onFrame (double timestamp);

    void layOut();
    void layOutHeader();
    void layOutFooter();
    void layOutHero (juce::Rectangle<int> column);
    void layOutResults (juce::Rectangle<int> column);

    ViewState state;
    bool dragOver = false;
    bool animating = false;
    double reveal = 1.0;

    juce::Label wordmark, sourceLabel, statusLabel, heroTitle, heroBody;
    juce::Label bpmValue, bpmUnit, bpmConfidence, scaleValue, scaleConfidence, mainChordsCaption, mainChordsDetail, timeLabel;
    juce::TextButton browseButton { "Choose file" };
    juce::TextButton cancelButton { "Cancel" };
    juce::TextButton halfTempoButton { "0.5x" };
    juce::TextButton detectedTempoButton { "Detected" };
    juce::TextButton doubleTempoButton { "2x" };
    juce::TextButton mainChordsButton { "Find main chords" };
    juce::TextButton playButton { "Play" };
    juce::TextButton deleteCacheButton { "Delete cache" };
    juce::TextButton reanalyzeButton { "Reanalyze" };
    juce::TextButton exportButton { "Export MIDI" };
    HarmonyWheel wheel;
    ChordBlocks mainChords;
    ChordTimeline timeline;
    BandViewport band;
    SongMap songMap;
    juce::TooltipWindow tooltips { this };

    std::unique_ptr<juce::VBlankAttachment> frames;
    double lastFrame = 0.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TrackLensView)
};
}
