#pragma once

#include <functional>
#include <limits>
#include <memory>
#include <optional>
#include <vector>
#include <JuceHeader.h>
#include "AnalysisTypes.h"

namespace tracklens
{
// The chord sounding at a time, or null.
[[nodiscard]] const ChordSegment* chordAt (const AnalysisResult& analysis, double seconds) noexcept;

// The chords as a full-bleed band of color, with time marks above. Sits inside a viewport.
class ChordTimeline final : public juce::Component
{
public:
    static constexpr int marksHeight = 24;
    static constexpr int liftHeight = 10;

    ChordTimeline();

    // `analysis` may be null: the band then stays blank.
    void setSong (std::shared_ptr<const AnalysisResult> analysis, double durationSeconds);
    void setPlayhead (double seconds, bool raiseChord);
    // Chords are drawn only left of this x.
    void setRevealedWidth (int x);

    [[nodiscard]] double durationSeconds() const noexcept { return duration; }
    [[nodiscard]] float xForSeconds (double seconds) const noexcept;

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;

    std::function<void (double)> onSeek;

private:
    [[nodiscard]] juce::Rectangle<float> blockFor (const ChordSegment&) const;
    void repaintChord (const ChordSegment*);
    void repaintPlayhead();

    std::shared_ptr<const AnalysisResult> analysis;
    const ChordSegment* raised = nullptr;
    double duration = 0.0;
    double playhead = 0.0;
    int revealedWidth = std::numeric_limits<int>::max();

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ChordTimeline)
};

// The position slider, drawn as the whole song in miniature.
class SongMap final : public juce::Slider
{
public:
    SongMap();

    void setSong (std::shared_ptr<const AnalysisResult> analysis, double durationSeconds);
    // The part of the song the band above is showing, as fractions of its length.
    void setVisiblePart (juce::Range<double> part);
    void setRevealedFraction (double fraction);
    // Skips changes too small to move the playhead by a pixel.
    void showPosition (double seconds);

    void paint (juce::Graphics&) override;

private:
    std::shared_ptr<const AnalysisResult> analysis;
    double duration = 0.0;
    juce::Range<double> visiblePart { 0.0, 1.0 };
    double revealed = 1.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SongMap)
};

// The main chords as blocks: joined when they are a progression, apart when they are only common.
class ChordBlocks final : public juce::Component
{
public:
    void setChords (std::vector<ChordSegment> chords, bool joined);
    [[nodiscard]] int heightForWidth (int width) const;

    void paint (juce::Graphics&) override;
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;

private:
    [[nodiscard]] int columnsFor (int width) const;

    std::vector<ChordSegment> chords;
    bool joined = false;
    int blockWidth = 0;

    static constexpr int blockHeight = 48, rowGap = 6, looseGap = 6;
};

[[nodiscard]] juce::String formatTime (double seconds);
}
