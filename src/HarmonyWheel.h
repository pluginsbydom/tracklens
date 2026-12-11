#pragma once

#include <array>
#include <optional>
#include <JuceHeader.h>
#include "AnalysisTypes.h"

namespace tracklens
{
// A circle of fifths with C at the top: majors on the outer ring, their relative minors on the inner one.
class HarmonyWheel final : public juce::Component
{
public:
    static constexpr int positions = 12;
    static constexpr std::size_t wedgeCount = 2 * positions;

    struct State
    {
        std::array<bool, wedgeCount> lit {};
        std::optional<double> progress;     // While analyzing, wedges light clockwise instead.
        std::optional<std::size_t> raised;
        std::optional<std::size_t> tonic;
        juce::String centre;

        bool operator== (const State&) const = default;
    };

    HarmonyWheel();

    [[nodiscard]] static int positionOf (int pitchClass) noexcept;
    // The wedge for a chord. Diminished and missing chords have none.
    [[nodiscard]] static std::optional<std::size_t> wedgeFor (int rootPitchClass, ChordQuality quality) noexcept;
    // Space left around the rings for the raised wedge and the tonic arc.
    static constexpr int margin = 18;

    // With `fromFullColour`, every wedge starts lit and the ones that should not be fade out.
    void setState (const State& next, bool fromFullColour = false);

    // Moves the animations on. Returns true while something is still moving.
    bool advance (double seconds);

    void paint (juce::Graphics&) override;
    void resized() override;
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;

private:
    [[nodiscard]] juce::Path wedgePath (std::size_t wedge, float lift, float from, float to) const;
    [[nodiscard]] float lightOf (std::size_t wedge) const;

    State state;
    std::array<juce::Path, wedgeCount> restingWedges;
    std::array<float, wedgeCount> lift {};
    double shownProgress = 0.0;
    double fadeSeconds = 0.0;
    float radius = 0.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (HarmonyWheel)
};
}
