#include "ChordTimeline.h"

#include <cmath>

namespace tracklens
{
namespace
{
const auto background = juce::Colour (0xff111722);
const auto grid = juce::Colour (0xff35445c);
const auto text = juce::Colour (0xffdce5f5);
}

ChordTimeline::ChordTimeline()
{
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

void ChordTimeline::setAnalysis (AnalysisResult result)
{
    analysis = std::move (result);
    playheadSeconds = juce::jlimit (0.0, analysis.durationSeconds, playheadSeconds);
    repaint();
}

void ChordTimeline::setPlayhead (const double seconds)
{
    const auto next = juce::jlimit (0.0, analysis.durationSeconds, seconds);
    if (std::abs (next - playheadSeconds) > 0.002)
    {
        playheadSeconds = next;
        repaint();
    }
}

float ChordTimeline::xForSeconds (const double seconds) const
{
    if (analysis.durationSeconds <= 0.0)
        return 0.0f;
    return static_cast<float> (seconds / analysis.durationSeconds * static_cast<double> (getWidth()));
}

juce::Colour ChordTimeline::colourFor (const ChordQuality quality) const
{
    switch (quality)
    {
        case ChordQuality::major:      return juce::Colour (0xff35d6a3);
        case ChordQuality::minor:      return juce::Colour (0xff678cff);
        case ChordQuality::diminished: return juce::Colour (0xffffa85c);
        case ChordQuality::none:       return juce::Colour (0xff566070);
    }
    return juce::Colour (0xff566070);
}

void ChordTimeline::paint (juce::Graphics& graphics)
{
    graphics.fillAll (background);
    if (analysis.durationSeconds <= 0.0)
    {
        graphics.setColour (text.withAlpha (0.55f));
        graphics.setFont (juce::FontOptions (15.0f));
        graphics.drawText ("Chord timeline appears after analysis", getLocalBounds(), juce::Justification::centred);
        return;
    }

    const auto height = static_cast<float> (getHeight());
    for (const auto beat : analysis.beatTimes)
    {
        const auto x = xForSeconds (beat);
        graphics.setColour (grid.withAlpha (0.55f));
        graphics.drawVerticalLine (juce::roundToInt (x), 20.0f, height);
    }

    const auto labelStep = analysis.durationSeconds > 300.0 ? 30.0 : analysis.durationSeconds > 90.0 ? 10.0 : 5.0;
    graphics.setFont (juce::FontOptions (11.0f));
    graphics.setColour (text.withAlpha (0.48f));
    for (double second = 0.0; second <= analysis.durationSeconds; second += labelStep)
    {
        const auto x = xForSeconds (second);
        const auto total = juce::roundToInt (second);
        const auto label = juce::String (total / 60) + ":" + juce::String (total % 60).paddedLeft ('0', 2);
        graphics.drawText (label, juce::roundToInt (x) + 4, 2, 45, 16, juce::Justification::centredLeft);
    }

    for (const auto& chord : analysis.chords)
    {
        const auto x1 = xForSeconds (chord.startSeconds);
        const auto x2 = xForSeconds (chord.endSeconds);
        const auto width = juce::jmax (2.0f, x2 - x1);
        const auto active = playheadSeconds >= chord.startSeconds && playheadSeconds < chord.endSeconds;
        auto bounds = juce::Rectangle<float> (x1 + 1.0f, 24.0f, width - 2.0f, height - 32.0f);
        const auto colour = colourFor (chord.quality);
        graphics.setColour (colour.withAlpha (active ? 0.92f : 0.55f + static_cast<float> (chord.confidence) * 0.25f));
        graphics.fillRoundedRectangle (bounds, 6.0f);
        graphics.setColour (active ? juce::Colours::white : colour.brighter (0.3f));
        graphics.drawRoundedRectangle (bounds, 6.0f, active ? 2.0f : 1.0f);
        if (width > 28.0f)
        {
            graphics.setColour (juce::Colours::white.withAlpha (active ? 1.0f : 0.88f));
            graphics.setFont (juce::FontOptions (width > 65.0f ? 16.0f : 13.0f, juce::Font::bold));
            graphics.drawFittedText (chord.label, bounds.toNearestInt().reduced (4),
                                     juce::Justification::centred, 1, 0.75f);
        }
    }

    const auto playheadX = xForSeconds (playheadSeconds);
    graphics.setColour (juce::Colour (0xffffe073));
    graphics.fillRect (playheadX - 1.0f, 0.0f, 2.0f, height);
}

void ChordTimeline::mouseDown (const juce::MouseEvent& event)
{
    if (analysis.durationSeconds <= 0.0 || getWidth() <= 0)
        return;
    const auto seconds = juce::jlimit (0.0, analysis.durationSeconds,
        static_cast<double> (event.position.x) / static_cast<double> (getWidth()) * analysis.durationSeconds);
    if (onSeek)
        onSeek (seconds);
}
}
