#include "ChordTimeline.h"
#include "LookAndFeel.h"

#include <algorithm>
#include <cmath>

namespace tracklens
{
namespace
{
constexpr float playheadWidth = 2.0f;

juce::Colour blockColour (const ChordSegment& chord)
{
    const auto unsure = static_cast<float> (1.0 - juce::jlimit (0.0, 1.0, chord.confidence));
    return colours::chord (chord.rootPitchClass, chord.quality).interpolatedWith (colours::glass, 0.4f * unsure);
}

double markSpacing (const double pixelsPerSecond)
{
    for (const auto seconds : { 1.0, 2.0, 5.0, 10.0, 30.0 })
        if (seconds * pixelsPerSecond >= 100.0)
            return seconds;
    return 60.0;
}
}

juce::String formatTime (const double seconds)
{
    const auto total = juce::jmax (0, juce::roundToInt (seconds));
    return juce::String (total / 60).paddedLeft ('0', 2) + ":"
        + juce::String (total % 60).paddedLeft ('0', 2);
}

const ChordSegment* chordAt (const AnalysisResult& analysis, const double seconds) noexcept
{
    const auto next = std::upper_bound (analysis.chords.begin(), analysis.chords.end(), seconds,
                                        [] (const double time, const ChordSegment& chord) { return time < chord.startSeconds; });
    if (next == analysis.chords.begin())
        return nullptr;
    const auto& chord = *std::prev (next);
    return seconds < chord.endSeconds ? &chord : nullptr;
}

ChordTimeline::ChordTimeline()
{
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
    setTitle ("Chord timeline");
}

void ChordTimeline::setSong (std::shared_ptr<const AnalysisResult> next, const double durationSeconds)
{
    if (next == analysis && juce::approximatelyEqual (duration, durationSeconds))
        return;
    analysis = std::move (next);
    duration = durationSeconds;
    raised = nullptr;

    juce::StringArray labels;
    if (analysis != nullptr)
        for (const auto& chord : analysis->chords)
            labels.add (chord.label);
    setDescription (labels.joinIntoString (", "));
    repaint();
}

float ChordTimeline::xForSeconds (const double seconds) const noexcept
{
    return duration > 0.0 ? static_cast<float> (seconds / duration * getWidth()) : 0.0f;
}

juce::Rectangle<float> ChordTimeline::blockFor (const ChordSegment& chord) const
{
    const auto left = xForSeconds (chord.startSeconds);
    const auto right = xForSeconds (chord.endSeconds);
    const auto top = static_cast<float> (marksHeight + (&chord == raised ? 0 : liftHeight));
    return { left, top, juce::jmax (1.0f, right - left - 1.0f), static_cast<float> (getHeight()) - top };
}

void ChordTimeline::repaintChord (const ChordSegment* chord)
{
    if (chord != nullptr)
        repaint (blockFor (*chord).withTop (0.0f).getSmallestIntegerContainer().expanded (1, 0));
}

void ChordTimeline::repaintPlayhead()
{
    repaint (juce::roundToInt (xForSeconds (playhead)) - 3, 0, 6, getHeight());
}

void ChordTimeline::setPlayhead (const double seconds, const bool raiseChord)
{
    const auto next = juce::jlimit (0.0, duration, seconds);
    if (std::abs (xForSeconds (next) - xForSeconds (playhead)) > 0.25f)
    {
        repaintPlayhead();
        playhead = next;
        repaintPlayhead();
    }

    const auto* chord = raiseChord && analysis != nullptr ? chordAt (*analysis, next) : nullptr;
    if (chord != raised)
    {
        repaintChord (raised);
        raised = chord;
        repaintChord (raised);
    }
}

void ChordTimeline::setRevealedWidth (const int x)
{
    if (x == revealedWidth)
        return;
    revealedWidth = x;
    repaint();
}

void ChordTimeline::paint (juce::Graphics& g)
{
    const auto clip = g.getClipBounds();
    const auto bandTop = marksHeight + liftHeight;

    // The blank band shows wherever no chord is drawn.
    g.setColour (colours::glassDeep);
    g.fillRect (clip.getX(), bandTop, clip.getWidth(), getHeight() - bandTop);

    if (duration > 0.0)
    {
        const auto pixelsPerSecond = getWidth() / duration;
        const auto spacing = markSpacing (pixelsPerSecond);
        g.setFont (font (13.0f));
        const auto first = juce::jmax (0.0, std::floor ((clip.getX() - 60) / pixelsPerSecond / spacing)) * spacing;
        for (auto second = first; second < duration && xForSeconds (second) < static_cast<float> (clip.getRight()); second += spacing)
        {
            const auto x = juce::roundToInt (xForSeconds (second));
            const auto total = juce::roundToInt (second);
            g.setColour (colours::slate);
            g.drawText (juce::String (total / 60) + ":" + juce::String (total % 60).paddedLeft ('0', 2),
                        x + 6, 0, 48, marksHeight - 4, juce::Justification::centredLeft, false);
            g.fillRect (x, 3, 1, marksHeight - 10);
        }
    }

    if (analysis != nullptr)
    {
        const juce::Graphics::ScopedSaveState saved (g);
        g.reduceClipRegion (0, 0, juce::jlimit (0, getWidth(), revealedWidth), getHeight());

        const auto nameFont = font (16.0f, Weight::bold);
        const auto raisedFont = font (24.0f, Weight::bold);
        for (const auto& chord : analysis->chords)
        {
            const auto block = blockFor (chord);
            if (block.getX() > static_cast<float> (clip.getRight()))
                break;
            if (block.getRight() + 1.0f < static_cast<float> (clip.getX()))
                continue;

            // Ground shows between blocks, and above the low ones.
            g.setColour (colours::glass);
            g.fillRect (block.withWidth (block.getWidth() + 1.0f));
            g.setColour (blockColour (chord));
            g.fillRect (block);

            if (! chord.hasNotes())
                continue;
            constexpr auto inset = 8.0f;
            auto name = &chord == raised ? raisedFont : nameFont;
            if (textWidth (name, chord.label) > block.getWidth() - inset - 2.0f)
                name = nameFont;
            if (textWidth (name, chord.label) > block.getWidth() - inset - 2.0f)
                continue;
            g.setColour (colours::ink);
            g.setFont (name);
            g.drawText (chord.label, block.reduced (0.0f, 8.0f).withTrimmedLeft (inset), juce::Justification::topLeft, false);
        }

        g.setColour (colours::ink.withAlpha (0.4f));
        for (const auto beat : analysis->beatTimes)
        {
            const auto x = xForSeconds (beat);
            if (x >= static_cast<float> (clip.getX() - 1) && x <= static_cast<float> (clip.getRight() + 1))
                g.fillRect (x, static_cast<float> (getHeight() - 7), 1.0f, 7.0f);
        }
    }

    if (duration > 0.0)
    {
        g.setColour (colours::ink);
        g.fillRect (juce::jmin (xForSeconds (playhead), static_cast<float> (getWidth()) - playheadWidth),
                    static_cast<float> (marksHeight - 6), playheadWidth, static_cast<float> (getHeight()));
    }
}

void ChordTimeline::mouseDown (const juce::MouseEvent& event)
{
    if (duration <= 0.0 || getWidth() <= 0 || onSeek == nullptr)
        return;
    onSeek (juce::jlimit (0.0, duration, static_cast<double> (event.position.x) / getWidth() * duration));
}

SongMap::SongMap()
    : Slider (LinearHorizontal, NoTextBox)
{
    setTitle ("Position");
    setScrollWheelEnabled (false);
    textFromValueFunction = [] (const double seconds) { return formatTime (seconds); };
}

void SongMap::setSong (std::shared_ptr<const AnalysisResult> next, const double durationSeconds)
{
    if (next == analysis && juce::approximatelyEqual (duration, durationSeconds))
        return;
    analysis = std::move (next);
    duration = durationSeconds;
    setRange (0.0, juce::jmax (1.0, duration));
    repaint();
}

void SongMap::setVisiblePart (const juce::Range<double> part)
{
    if (part == visiblePart)
        return;
    visiblePart = part;
    repaint();
}

void SongMap::setRevealedFraction (const double fraction)
{
    if (juce::approximatelyEqual (fraction, revealed))
        return;
    revealed = fraction;
    repaint();
}

void SongMap::showPosition (const double seconds)
{
    if (isMouseButtonDown())
        return;
    const auto pixel = [this] (const double value) { return std::floor (value / getMaximum() * getWidth()); };
    if (! juce::approximatelyEqual (pixel (seconds), pixel (getValue())))
        setValue (seconds, juce::dontSendNotification);
}

void SongMap::paint (juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat();
    const auto width = bounds.getWidth();
    g.fillAll (colours::glassDeep);

    const auto showsAll = visiblePart.getLength() > 0.999;
    const auto left = static_cast<float> (visiblePart.getStart()) * width;
    const auto right = static_cast<float> (visiblePart.getEnd()) * width;

    if (analysis != nullptr && duration > 0.0)
    {
        const juce::Graphics::ScopedSaveState saved (g);
        g.reduceClipRegion (bounds.withWidth (static_cast<float> (revealed) * width).toNearestInt());
        for (const auto& chord : analysis->chords)
        {
            const auto x1 = static_cast<float> (chord.startSeconds / duration) * width;
            const auto x2 = static_cast<float> (chord.endSeconds / duration) * width;
            g.setColour (blockColour (chord));
            g.fillRect (x1, 0.0f, x2 - x1, bounds.getHeight());
        }
    }

    if (! showsAll && analysis != nullptr)
    {
        g.setColour (colours::glass.withAlpha (0.55f));
        g.fillRect (bounds.withRight (left));
        g.fillRect (bounds.withLeft (right));

        g.setColour (colours::ink);
        constexpr auto foot = 6.0f, line = 2.0f;
        for (const auto y : { 0.0f, bounds.getHeight() - line })
        {
            g.fillRect (left, y, foot, line);
            g.fillRect (right - foot, y, foot, line);
        }
        g.fillRect (left, 0.0f, line, bounds.getHeight());
        g.fillRect (right - line, 0.0f, line, bounds.getHeight());
    }

    g.setColour (colours::ink);
    g.fillRect (juce::jlimit (0.0f, width - playheadWidth, static_cast<float> (getValue() / getMaximum()) * width),
                0.0f, playheadWidth, bounds.getHeight());
}

void ChordBlocks::setChords (std::vector<ChordSegment> next, const bool isProgression)
{
    chords = std::move (next);
    joined = isProgression;

    juce::StringArray labels;
    blockWidth = 56;
    for (const auto& chord : chords)
    {
        labels.add (chord.label);
        blockWidth = juce::jmax (blockWidth, juce::roundToInt (textWidth (font (22.0f, Weight::bold), chord.label)) + 24);
    }
    setTitle (labels.joinIntoString (joined ? juce::String::fromUTF8 ("  \xe2\x86\x92  ") : "  /  "));
    repaint();
}

int ChordBlocks::columnsFor (const int width) const
{
    const auto gap = joined ? 0 : looseGap;
    const auto count = juce::jmax (1, static_cast<int> (chords.size()));
    const auto fit = juce::jlimit (1, count, (width + gap) / juce::jmax (1, blockWidth + gap));
    // Even rows: five chords become three and two, not four and one.
    const auto rows = (count + fit - 1) / fit;
    return (count + rows - 1) / rows;
}

int ChordBlocks::heightForWidth (const int width) const
{
    const auto columns = columnsFor (width);
    const auto rows = (static_cast<int> (chords.size()) + columns - 1) / columns;
    return juce::jmax (0, rows * (blockHeight + rowGap) - rowGap);
}

void ChordBlocks::paint (juce::Graphics& g)
{
    const auto columns = columnsFor (getWidth());
    const auto gap = joined ? 0 : looseGap;
    g.setFont (font (22.0f, Weight::bold));
    for (int i = 0; i < static_cast<int> (chords.size()); ++i)
    {
        const auto& chord = chords[static_cast<std::size_t> (i)];
        const juce::Rectangle<int> block (i % columns * (blockWidth + gap), i / columns * (blockHeight + rowGap),
                                          joined ? blockWidth - 1 : blockWidth, blockHeight);
        g.setColour (colours::chord (chord.rootPitchClass, chord.quality));
        g.fillRect (block);
        g.setColour (colours::ink);
        g.drawText (chord.label, block, juce::Justification::centred, false);
    }
}

std::unique_ptr<juce::AccessibilityHandler> ChordBlocks::createAccessibilityHandler()
{
    return std::make_unique<juce::AccessibilityHandler> (*this, juce::AccessibilityRole::staticText);
}
}
