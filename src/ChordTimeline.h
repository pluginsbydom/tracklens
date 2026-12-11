#pragma once

#include <functional>
#include <JuceHeader.h>
#include "AnalysisTypes.h"

namespace tracklens
{
class ChordTimeline final : public juce::Component
{
public:
    ChordTimeline();

    void setAnalysis (AnalysisResult result);
    void setPlayhead (double seconds);
    [[nodiscard]] double durationSeconds() const noexcept { return analysis.durationSeconds; }

    void paint (juce::Graphics& graphics) override;
    void mouseDown (const juce::MouseEvent& event) override;

    std::function<void(double)> onSeek;

private:
    [[nodiscard]] float xForSeconds (double seconds) const;
    [[nodiscard]] juce::Colour colourFor (ChordQuality quality) const;

    AnalysisResult analysis;
    double playheadSeconds = 0.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ChordTimeline)
};
}
