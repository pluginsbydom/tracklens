#include "HarmonyWheel.h"
#include "LookAndFeel.h"

#include <cmath>
#include <numbers>

namespace tracklens
{
namespace
{
constexpr float step = std::numbers::pi_v<float> / 6.0f;
constexpr float halfGap = 1.25f;
constexpr float liftPixels = 8.0f;
constexpr double liftTime = 0.12;
constexpr double fadeTime = 0.6;

constexpr float innerEdge = 0.42f, ringEdge = 0.70f;

constexpr std::size_t ringOf (const std::size_t wedge) { return wedge / HarmonyWheel::positions; }
constexpr int positionIn (const std::size_t wedge) { return static_cast<int> (wedge % HarmonyWheel::positions); }

int majorPitchClass (const int position) { return (position * 7) % 12; }

juce::Colour colourOf (const std::size_t wedge)
{
    const auto major = majorPitchClass (positionIn (wedge));
    return ringOf (wedge) == 0 ? colours::chord (major, ChordQuality::major)
                               : colours::chord ((major + 9) % 12, ChordQuality::minor);
}

juce::String nameOf (const std::size_t wedge)
{
    const auto major = majorPitchClass (positionIn (wedge));
    return ringOf (wedge) == 0 ? chordLabel (major, ChordQuality::major)
                               : chordLabel ((major + 9) % 12, ChordQuality::minor);
}

juce::Font fitted (const juce::String& text, const float size, const float maximumWidth)
{
    const auto width = textWidth (font (size, Weight::bold), text);
    return font (width > maximumWidth ? size * maximumWidth / width : size, Weight::bold);
}
}

HarmonyWheel::HarmonyWheel()
{
    setInterceptsMouseClicks (false, false);
    setTitle ("Harmony wheel");
}

int HarmonyWheel::positionOf (const int pitchClass) noexcept
{
    return (pitchClass * 7) % positions;
}

std::optional<std::size_t> HarmonyWheel::wedgeFor (const int root, const ChordQuality quality) noexcept
{
    if (root < 0 || root >= 12)
        return {};
    if (quality == ChordQuality::major)
        return static_cast<std::size_t> (positionOf (root));
    if (quality == ChordQuality::minor)
        return static_cast<std::size_t> (positions + positionOf (root + 3));
    return {};
}

void HarmonyWheel::setState (const State& next, const bool fromFullColour)
{
    if (next == state && ! fromFullColour)
        return;

    if (next.progress.has_value() && (! state.progress.has_value() || *next.progress < shownProgress))
        shownProgress = state.progress.has_value() ? *next.progress : 0.0;
    if (fromFullColour)
        fadeSeconds = fadeTime;
    if (next.progress.has_value())
        fadeSeconds = 0.0;

    const auto centreChanged = next.centre != state.centre;
    state = next;
    if (centreChanged)
        setDescription (state.centre);
    repaint();
}

bool HarmonyWheel::advance (const double seconds)
{
    auto moving = false;
    if (state.progress.has_value() && ! juce::approximatelyEqual (shownProgress, *state.progress))
    {
        const auto remaining = (*state.progress - shownProgress) * std::exp (-6.0 * seconds);
        moving = std::abs (remaining) > 0.0005;
        shownProgress = moving ? *state.progress - remaining : *state.progress;
        repaint();
    }
    if (fadeSeconds > 0.0)
    {
        fadeSeconds = juce::jmax (0.0, fadeSeconds - seconds);
        moving = moving || fadeSeconds > 0.0;
        repaint();
    }
    for (std::size_t i = 0; i < wedgeCount; ++i)
    {
        const auto target = state.raised == i ? 1.0f : 0.0f;
        if (juce::approximatelyEqual (lift[i], target))
            continue;
        const auto change = static_cast<float> (juce::jmin (1.0, seconds / liftTime));
        lift[i] = target > lift[i] ? juce::jmin (target, lift[i] + change) : juce::jmax (target, lift[i] - change);
        moving = moving || ! juce::approximatelyEqual (lift[i], target);
        repaint();
    }
    return moving;
}

float HarmonyWheel::lightOf (const std::size_t wedge) const
{
    if (state.lit[wedge])
        return 1.0f;
    const auto remaining = static_cast<float> (fadeSeconds / fadeTime);
    return remaining * remaining;
}

// `from` and `to` are fractions of the wedge's own angle. Gaps stay parallel-sided at every radius.
juce::Path HarmonyWheel::wedgePath (const std::size_t wedge, const float lifted, const float from, const float to) const
{
    const auto outer = ringOf (wedge) == 0;
    const auto outward = lifted * liftPixels;
    // A raised minor wedge pushes the major above it, rather than covering it.
    const auto pushed = outer ? lift[wedge + positions] * liftPixels : 0.0f;
    const auto inside = radius * (outer ? ringEdge : innerEdge) + (outer ? halfGap : 0.0f) + pushed;
    const auto outside = outer ? radius + outward : radius * ringEdge - halfGap + outward;

    const auto start = (static_cast<float> (positionIn (wedge)) - 0.5f) * step;
    const auto gapIn = std::asin (halfGap / inside);
    const auto gapOut = std::asin (halfGap / outside);
    const auto at = [&] (const float fraction, const float gap) { return start + gap + fraction * (step - 2.0f * gap); };
    const auto centre = getLocalBounds().toFloat().getCentre();

    juce::Path path;
    path.addCentredArc (centre.x, centre.y, outside, outside, 0.0f, at (from, gapOut), at (to, gapOut), true);
    path.addCentredArc (centre.x, centre.y, inside, inside, 0.0f, at (to, gapIn), at (from, gapIn), false);
    path.closeSubPath();
    return path;
}

void HarmonyWheel::resized()
{
    radius = static_cast<float> (juce::jmin (getWidth(), getHeight())) * 0.5f - static_cast<float> (margin);
    if (radius <= 0.0f)
        return;
    const auto current = std::exchange (lift, {});
    for (std::size_t i = 0; i < wedgeCount; ++i)
        restingWedges[i] = wedgePath (i, 0.0f, 0.0f, 1.0f);
    lift = current;
}

void HarmonyWheel::paint (juce::Graphics& g)
{
    if (radius <= 0.0f)
        return;

    const auto centre = getLocalBounds().toFloat().getCentre();
    const auto majorFont = font (juce::jlimit (14.0f, 26.0f, radius * 0.105f), Weight::medium);
    const auto minorFont = font (juce::jlimit (12.0f, 21.0f, radius * 0.085f), Weight::medium);

    for (std::size_t i = 0; i < wedgeCount; ++i)
    {
        const auto major = ringOf (i) == 0;
        const auto pushed = major ? lift[i + positions] : 0.0f;
        const auto moved = lift[i] > 0.0f || pushed > 0.0f;
        const auto path = moved ? wedgePath (i, lift[i], 0.0f, 1.0f) : restingWedges[i];

        auto light = lightOf (i);
        g.setColour (colours::glassDeep);
        if (state.progress.has_value())
        {
            light = juce::jlimit (0.0f, 1.0f, static_cast<float> (shownProgress * positions) - static_cast<float> (positionIn (i)));
            g.fillPath (path);
            g.setColour (colourOf (i));
            if (light > 0.0f)
                g.fillPath (light < 1.0f ? wedgePath (i, 0.0f, 0.0f, light) : path);
        }
        else
        {
            g.setColour (colours::glassDeep.interpolatedWith (colourOf (i), light));
            g.fillPath (path);
        }

        const auto inside = major ? ringEdge : innerEdge;
        const auto outside = major ? 1.0f : ringEdge;
        const auto angle = static_cast<float> (positionIn (i)) * step;
        const auto middle = centre.getPointOnCircumference (
            radius * (inside + outside) * 0.5f + lift[i] * liftPixels * 0.5f + pushed * liftPixels * 0.5f, angle);
        g.setColour (colours::slate.interpolatedWith (colours::ink, light));
        g.setFont (major ? majorFont : minorFont);
        g.drawText (nameOf (i), juce::Rectangle<float> (80.0f, 30.0f).withCentre (middle), juce::Justification::centred, false);
    }

    if (state.tonic.has_value())
    {
        // The arc touches its own ring: outside the majors, inside the minors.
        const auto arcRadius = ringOf (*state.tonic) == 0 ? radius + 7.0f + lift[*state.tonic] * liftPixels
                                                          : radius * innerEdge - 7.0f;
        const auto gap = std::asin (halfGap / arcRadius);
        const auto middle = static_cast<float> (positionIn (*state.tonic)) * step;
        juce::Path arc;
        arc.addCentredArc (centre.x, centre.y, arcRadius, arcRadius, 0.0f,
                           middle - step * 0.5f + gap, middle + step * 0.5f - gap, true);
        g.setColour (colours::ink.withAlpha (1.0f - static_cast<float> (fadeSeconds / fadeTime)));
        g.strokePath (arc, juce::PathStrokeType (4.0f));
    }

    if (state.centre.isNotEmpty())
    {
        g.setColour (colours::ink);
        g.setFont (fitted (state.centre, juce::jlimit (44.0f, 72.0f, radius * 0.24f), radius * innerEdge * 1.6f));
        g.drawText (state.centre, juce::Rectangle<float> (radius, 100.0f).withCentre (centre),
                    juce::Justification::centred, false);
    }
}

std::unique_ptr<juce::AccessibilityHandler> HarmonyWheel::createAccessibilityHandler()
{
    return std::make_unique<juce::AccessibilityHandler> (*this, juce::AccessibilityRole::image);
}
}
