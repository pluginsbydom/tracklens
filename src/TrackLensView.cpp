#include "TrackLensView.h"
#include "LookAndFeel.h"
#include "ReducedMotion.h"

#include <cmath>
#include <tuple>

namespace tracklens
{
namespace
{
constexpr int margin = 24;
constexpr int barHeight = 64;
constexpr int buttonHeight = 36;
constexpr int songMapHeight = 18;
constexpr int songMapGap = 4;
constexpr int columnGap = 56;
constexpr int minimumColumnWidth = 372;
constexpr int maximumColumnWidth = 560;
constexpr double pixelsPerSecond = 36.0;
constexpr double revealTime = 0.6;
constexpr double forever = 1000.0;

juce::String confidenceText (const double confidence)
{
    return juce::String (juce::roundToInt (confidence * 100.0)) + "% confidence";
}

juce::String mainChordsDetailText (const AnalysisResult& analysis)
{
    if (! analysis.mainChordsAnalyzed)
        return "Finds the progression the song keeps coming back to.";
    if (analysis.mainChords.empty())
        return "No clear main chords. Try audio with clearer harmony.";
    if (analysis.mainChordsKind != "repeated")
        return "The most common chords. No progression repeats clearly.";
    return "Repeats " + juce::String (analysis.mainChordOccurrences)
        + " times. This may be the chorus, but it is an estimate.";
}

// The height a label needs to show all of its text, up to a number of lines.
int heightFor (const juce::Label& label, const int width, const int maximumLines)
{
    juce::AttributedString text;
    text.append (label.getText(), label.getFont());
    juce::TextLayout layout;
    layout.createLayout (text, static_cast<float> (width - 4));
    return juce::roundToInt (std::ceil (static_cast<float> (juce::jlimit (1, maximumLines, layout.getNumLines()))
                                        * label.getFont().getHeight()));
}

float baselineIn (const juce::Label& label)
{
    const auto f = label.getFont();
    return (static_cast<float> (label.getHeight()) - f.getHeight()) * 0.5f + f.getAscent();
}

int widthOf (const juce::Label& label)
{
    return juce::roundToInt (std::ceil (textWidth (label.getFont(), label.getText()))) + 2;
}
}

TrackLensView::TrackLensView()
{
    setOpaque (true);
    // A click on the background then gives the keyboard a place to start from.
    setWantsKeyboardFocus (true);

    const auto addLabel = [this] (juce::Label& label, const juce::Font& f, const juce::Colour colour)
    {
        label.setFont (f);
        label.setColour (juce::Label::textColourId, colour);
        label.setBorderSize ({});
        label.setMinimumHorizontalScale (1.0f);
        label.setInterceptsMouseClicks (false, false);
        addChildComponent (label);
    };
    addLabel (wordmark, font (20.0f, Weight::bold), colours::ink);
    addLabel (sourceLabel, font (18.0f, Weight::bold), colours::ink);
    addLabel (statusLabel, font (14.0f), colours::slate);
    addLabel (heroTitle, font (34.0f, Weight::bold), colours::ink);
    addLabel (heroBody, font (16.0f), colours::slate);
    addLabel (bpmValue, font (44.0f, Weight::bold), colours::ink);
    addLabel (bpmUnit, font (20.0f, Weight::medium), colours::ink);
    addLabel (bpmConfidence, font (14.0f), colours::slate);
    addLabel (scaleValue, font (44.0f, Weight::bold), colours::ink);
    addLabel (scaleConfidence, font (14.0f), colours::slate);
    addLabel (mainChordsCaption, font (16.0f, Weight::bold), colours::ink);
    addLabel (mainChordsDetail, font (14.0f), colours::slate);
    addLabel (timeLabel, font (14.0f, Weight::medium), colours::ink);
    for (auto* label : { &heroTitle, &heroBody, &mainChordsDetail })
        label->setJustificationType (juce::Justification::topLeft);
    // Their tooltips carry whatever does not fit.
    sourceLabel.setInterceptsMouseClicks (true, false);
    statusLabel.setInterceptsMouseClicks (true, false);

    wordmark.setText ("TrackLens", juce::dontSendNotification);
    bpmUnit.setText ("BPM", juce::dontSendNotification);
    mainChordsCaption.setText ("Main chords", juce::dontSendNotification);
    wordmark.setVisible (true);

    addAndMakeVisible (wheel);
    addChildComponent (mainChords);

    const auto addButton = [this] (juce::TextButton& button, const ButtonStyle style, std::function<void()> action)
    {
        setButtonStyle (button, style);
        button.setMouseClickGrabsKeyboardFocus (false);
        button.setHasFocusOutline (true);
        button.onClick = std::move (action);
        addChildComponent (button);
    };
    const auto call = [] (const std::function<void()>& callback) { if (callback) callback(); };
    addButton (browseButton, ButtonStyle::outline, [this, call] { call (onChooseFile); });
    addButton (cancelButton, ButtonStyle::outline, [this, call] { call (onCancel); });
    addButton (mainChordsButton, ButtonStyle::outline, [this, call] { call (onFindMainChords); });
    addButton (playButton, ButtonStyle::transport, [this, call] { call (state.playing ? onPause : onPlay); });
    addButton (deleteCacheButton, ButtonStyle::quiet, [this, call] { call (onDeleteCache); });
    addButton (reanalyzeButton, ButtonStyle::outline, [this, call] { call (onReanalyze); });
    addButton (exportButton, ButtonStyle::primary, [this, call] { call (onExport); });
    mainChordsButton.setTooltip ("Re-analyze for a short repeating progression or the song's dominant chords.");

    const auto addTempo = [this, &addButton] (juce::TextButton& button, const double multiplier)
    {
        addButton (button, ButtonStyle::segment, [this, multiplier] { if (onTempoMultiplier) onTempoMultiplier (multiplier); });
    };
    addTempo (halfTempoButton, 0.5);
    addTempo (detectedTempoButton, 1.0);
    addTempo (doubleTempoButton, 2.0);
    halfTempoButton.setConnectedEdges (juce::Button::ConnectedOnRight);
    detectedTempoButton.setConnectedEdges (juce::Button::ConnectedOnLeft | juce::Button::ConnectedOnRight);
    doubleTempoButton.setConnectedEdges (juce::Button::ConnectedOnLeft);

    timeline.onSeek = [this] (const double seconds) { seek (seconds); };
    band.setViewedComponent (&timeline, false);
    band.setScrollBarsShown (false, false, false, true);
    band.setWantsKeyboardFocus (false);
    band.onScroll = [this] { refreshBand(); };
    addChildComponent (band);

    songMap.onValueChange = [this] { seek (songMap.getValue()); };
    songMap.setMouseClickGrabsKeyboardFocus (false);
    songMap.setHasFocusOutline (true);
    addChildComponent (songMap);

    refresh();
    refreshWheel();
}

TrackLensView::Screen TrackLensView::screen() const
{
    if (state.analysis != nullptr)
        return Screen::results;
    if (state.analyzing)
        return Screen::busy;
    return state.sourceName.isEmpty() ? Screen::empty : Screen::unanalyzed;
}

void TrackLensView::setState (const ViewState& next)
{
    const auto previous = std::exchange (state, next);
    // A result arrives just before its job ends. Wait for the end, so it appears once and in full.
    if (previous.analyzing && state.analyzing && previous.sourceName == state.sourceName)
        state.analysis = previous.analysis;

    const auto content = [] (const ViewState& s)
    {
        return std::tie (s.sourceName, s.status, s.statusIsError, s.analyzing, s.analysis, s.tempoMultiplier,
                         s.sourceExists, s.cacheExists, s.canPlay, s.playing, s.duration);
    };
    if (content (previous) != content (state))
        refresh();

    const auto finished = previous.analyzing && ! state.analyzing && state.analysis != nullptr && state.progress >= 1.0;
    if (finished)
        reveal = 0.0;
    showPosition (state.position);
    refreshWheel (finished);

    animating = advance (0.0);
    if (animating && prefersReducedMotion())
        animating = advance (forever);
    updateFrames();
}

void TrackLensView::setDragOver (const bool shouldShow)
{
    if (dragOver == shouldShow)
        return;
    dragOver = shouldShow;
    refresh();
    refreshWheel();
    repaint();
}

void TrackLensView::updateFrames()
{
    if (! state.playing && ! animating)
    {
        frames.reset();
    }
    else if (frames == nullptr)
    {
        lastFrame = 0.0;
        frames = std::make_unique<juce::VBlankAttachment> (this, [this] (const double timestamp) { onFrame (timestamp); });
    }
}

void TrackLensView::onFrame (const double timestamp)
{
    // Sixty frames a second is plenty on a faster display too.
    if (timestamp - lastFrame < 0.012)
        return;
    const auto elapsed = lastFrame > 0.0 ? juce::jlimit (0.0, 0.1, timestamp - lastFrame) : 0.0;
    lastFrame = timestamp;
    if (state.playing && getPosition)
        showPosition (getPosition());
    animating = advance (prefersReducedMotion() ? forever : elapsed);
}

bool TrackLensView::advance (const double seconds)
{
    auto moving = wheel.advance (seconds);
    if (reveal < 1.0)
    {
        reveal = juce::jmin (1.0, reveal + seconds / revealTime);
        moving = moving || reveal < 1.0;
        refreshBand();
    }
    return moving;
}

void TrackLensView::refreshBand()
{
    const auto remaining = 1.0 - reveal;
    const auto shown = 1.0 - remaining * remaining * remaining;
    const auto view = band.getViewArea();
    timeline.setRevealedWidth (reveal < 1.0 ? view.getX() + juce::roundToInt (shown * view.getWidth())
                                            : std::numeric_limits<int>::max());
    songMap.setRevealedFraction (shown);

    const auto width = static_cast<double> (juce::jmax (1, timeline.getWidth()));
    songMap.setVisiblePart ({ view.getX() / width, juce::jmin (1.0, view.getRight() / width) });
}

void TrackLensView::showPosition (const double seconds)
{
    state.position = seconds;
    const auto sounding = state.playing || seconds > 0.05;
    timeline.setPlayhead (seconds, sounding);
    songMap.showPosition (seconds);
    timeLabel.setText (formatTime (seconds) + " / " + formatTime (state.duration), juce::dontSendNotification);
    if (state.playing)
        followPlayhead (seconds);
    refreshWheel();
}

void TrackLensView::seek (const double seconds)
{
    if (onSeek)
        onSeek (seconds);
    showPosition (seconds);
    if (songMap.isMouseButtonDown() || songMap.hasKeyboardFocus (false))
        followPlayhead (seconds);
}

void TrackLensView::followPlayhead (const double seconds)
{
    const auto view = band.getViewArea();
    if (timeline.getWidth() <= view.getWidth())
        return;
    const auto x = juce::roundToInt (timeline.xForSeconds (seconds));
    if (x < view.getX() + 4 || x > view.getRight() - 48)
        band.setViewPosition (juce::jlimit (0, timeline.getWidth() - view.getWidth(), x - view.getWidth() / 8), 0);
}

void TrackLensView::refreshWheel (const bool fromFullColour)
{
    HarmonyWheel::State next;
    const auto now = screen();

    if (dragOver || now == Screen::empty || now == Screen::unanalyzed)
    {
        next.lit.fill (true);
    }
    else if (state.analyzing)
    {
        next.progress = state.progress;
        next.centre = juce::String (juce::roundToInt (state.progress * 100.0)) + "%";
    }
    else
    {
        const auto& analysis = *state.analysis;
        const auto light = [&next] (const std::optional<std::size_t> wedge) { if (wedge) next.lit[*wedge] = true; };
        if (analysis.scale.isAvailable())
        {
            const auto minor = analysis.scale.mode == "minor";
            const auto tonic = analysis.scale.tonicPitchClass;
            const auto quality = minor ? ChordQuality::minor : ChordQuality::major;
            const auto relativeMajor = minor ? tonic + 3 : tonic;
            for (const auto fifth : { 0, 7, 5 })
            {
                light (HarmonyWheel::wedgeFor ((relativeMajor + fifth) % 12, ChordQuality::major));
                light (HarmonyWheel::wedgeFor ((relativeMajor + fifth + 9) % 12, ChordQuality::minor));
            }
            next.tonic = HarmonyWheel::wedgeFor (tonic, quality);
            next.centre = chordLabel (tonic, quality);
        }
        else
        {
            for (const auto& chord : analysis.chords)
                light (HarmonyWheel::wedgeFor (chord.rootPitchClass, chord.quality));
        }

        if (state.playing || state.position > 0.05)
        {
            const auto* chord = chordAt (analysis, state.position);
            const auto named = chord != nullptr && chord->hasNotes();
            next.centre = named ? chord->label : juce::String {};
            if (named)
                next.raised = HarmonyWheel::wedgeFor (chord->rootPitchClass, chord->quality);
            // A chord from outside the key shows its color while it sounds.
            light (next.raised);
        }
    }
    wheel.setState (next, fromFullColour);
}

void TrackLensView::refresh()
{
    const auto now = screen();
    const auto set = [] (juce::Label& label, const juce::String& text) { label.setText (text, juce::dontSendNotification); };

    set (sourceLabel, state.sourceName);
    set (statusLabel, state.status);
    statusLabel.setColour (juce::Label::textColourId, state.statusIsError ? colours::error : colours::slate);
    set (heroTitle, dragOver ? "Drop to analyze this song" : "Drop a song\nto see its harmony");
    set (heroBody, "Tempo, scale and chords from a WAV, FLAC or MP3.");

    if (now == Screen::results)
    {
        const auto& analysis = *state.analysis;
        const auto hasTempo = analysis.hasTempo();
        set (bpmValue, hasTempo ? juce::String (analysis.bpm * state.tempoMultiplier, 1) : "No clear tempo");
        bpmValue.setFont (font (hasTempo ? 44.0f : 22.0f, Weight::bold));
        set (bpmConfidence, confidenceText (analysis.tempoConfidence));

        const auto hasScale = analysis.scale.isAvailable();
        set (scaleValue, hasScale ? analysis.scale.label : "No clear scale");
        scaleValue.setFont (font (hasScale ? 44.0f : 22.0f, Weight::bold));
        set (scaleConfidence, confidenceText (analysis.scale.confidence));

        mainChords.setChords (analysis.mainChords, analysis.mainChordsKind == "repeated");
        set (mainChordsDetail, mainChordsDetailText (analysis));
    }

    halfTempoButton.setToggleState (state.tempoMultiplier == 0.5, juce::dontSendNotification);
    detectedTempoButton.setToggleState (state.tempoMultiplier == 1.0, juce::dontSendNotification);
    doubleTempoButton.setToggleState (state.tempoMultiplier == 2.0, juce::dontSendNotification);
    playButton.setButtonText (state.playing ? "Pause" : "Play");
    playButton.setToggleState (state.playing, juce::dontSendNotification);
    setButtonStyle (browseButton, now == Screen::empty ? ButtonStyle::primary : ButtonStyle::outline);
    setButtonStyle (reanalyzeButton, now == Screen::unanalyzed ? ButtonStyle::primary : ButtonStyle::outline);

    timeline.setSong (state.analysis, state.duration);
    songMap.setSong (state.analysis, state.duration);
    layOut();
}

void TrackLensView::paint (juce::Graphics& g)
{
    g.fillAll (dragOver ? colours::glassLit : colours::glass);
}

void TrackLensView::resized()
{
    layOut();
}

void TrackLensView::layOut()
{
    if (getWidth() <= 0 || getHeight() <= 0)
        return;

    for (auto* component : std::initializer_list<juce::Component*> {
             &sourceLabel, &statusLabel, &heroTitle, &heroBody, &bpmValue, &bpmUnit, &bpmConfidence, &scaleValue,
             &scaleConfidence, &mainChordsCaption, &mainChordsDetail, &mainChords, &mainChordsButton,
             &halfTempoButton, &detectedTempoButton, &doubleTempoButton })
        component->setVisible (false);

    auto area = getLocalBounds().withTrimmedTop (barHeight);
    band.setVisible (hasBand());
    songMap.setVisible (hasBand());
    timeLabel.setVisible (hasBand());
    if (hasBand())
    {
        area.removeFromBottom (barHeight);
        songMap.setBounds (area.removeFromBottom (songMapHeight));
        area.removeFromBottom (songMapGap);
        const auto blocks = juce::jlimit (96, 150, juce::roundToInt (getHeight() * 0.155));
        band.setBounds (area.removeFromBottom (ChordTimeline::marksHeight + ChordTimeline::liftHeight + blocks));
        timeline.setSize (juce::jmax (band.getWidth(), juce::roundToInt (state.duration * pixelsPerSecond)), band.getHeight());
    }

    // Without the band below it the wheel can be larger.
    const auto share = hasBand() ? 0.45 : 0.5;
    const auto diameter = juce::jmin (juce::roundToInt (getWidth() * share) - margin, area.getHeight() - margin,
                                      getWidth() - 2 * margin - columnGap - minimumColumnWidth);
    const auto side = diameter + 2 * HarmonyWheel::margin;
    wheel.setBounds (margin - HarmonyWheel::margin, area.getCentreY() - side / 2, side, side);

    layOutHeader();
    layOutFooter();
    const auto columnLeft = margin + diameter + columnGap;
    const auto column = area.withLeft (columnLeft)
                            .withWidth (juce::jmin (maximumColumnWidth, getWidth() - margin - columnLeft));
    if (dragOver || screen() != Screen::results)
        layOutHero (column);
    else
        layOutResults (column);
    refreshBand();
}

void TrackLensView::layOutHeader()
{
    const auto now = screen();
    auto bar = getLocalBounds().removeFromTop (barHeight).reduced (margin, 0);
    wordmark.setBounds (bar.removeFromLeft (widthOf (wordmark)));
    bar.removeFromLeft (28);

    cancelButton.setVisible (state.analyzing && (now == Screen::results || ! dragOver));
    browseButton.setVisible (! state.analyzing && ! (now == Screen::empty && dragOver));
    auto* action = state.analyzing ? &cancelButton : &browseButton;
    if (now == Screen::results || (now == Screen::unanalyzed && ! state.analyzing))
    {
        action->changeWidthToFitText (buttonHeight);
        action->setTopRightPosition (bar.getRight(), bar.getCentreY() - buttonHeight / 2);
        bar.setRight (action->getX() - margin);
    }

    // Elsewhere the song and its status are the headline, in the column.
    if (now == Screen::results)
    {
        sourceLabel.setFont (font (18.0f, Weight::bold));
        statusLabel.setFont (font (14.0f));
        auto lines = bar.withSizeKeepingCentre (bar.getWidth(), 44);
        sourceLabel.setBounds (lines.removeFromTop (24));
        statusLabel.setBounds (lines);
        sourceLabel.setVisible (true);
        statusLabel.setVisible (true);
    }
    else if (now == Screen::empty)
    {
        statusLabel.setFont (font (14.0f));
        statusLabel.setBounds (bar);
        statusLabel.setVisible (true);
    }
    sourceLabel.setJustificationType (now == Screen::results ? juce::Justification::centredLeft : juce::Justification::topLeft);
    statusLabel.setJustificationType (sourceLabel.getJustificationType());
    if (now == Screen::empty)
        statusLabel.setJustificationType (juce::Justification::centredLeft);
    for (auto* label : { &sourceLabel, &statusLabel })
        label->setTooltip (widthOf (*label) > label->getWidth() ? label->getText() : juce::String {});
}

void TrackLensView::layOutFooter()
{
    auto bar = getLocalBounds().removeFromBottom (barHeight).reduced (margin, (barHeight - buttonHeight) / 2);
    const auto results = screen() == Screen::results;
    const auto idle = ! state.analyzing;

    playButton.setVisible (state.canPlay && hasBand());
    if (playButton.isVisible())
    {
        // Wide enough for either word, so the time beside it stays put.
        playButton.setBounds (bar.removeFromLeft (100));
        bar.removeFromLeft (12);
    }
    timeLabel.setBounds (bar.withWidth (120));

    exportButton.setVisible (results && idle && state.analysis->hasTempo() && state.analysis->hasChords());
    deleteCacheButton.setVisible (results && idle && state.cacheExists);
    reanalyzeButton.setVisible (idle && state.sourceExists && ! (screen() == Screen::unanalyzed && dragOver));
    for (auto* button : { &exportButton, &reanalyzeButton, &deleteCacheButton })
    {
        if (! results || ! button->isVisible())
            continue;
        button->changeWidthToFitText (buttonHeight);
        button->setBounds (bar.removeFromRight (button->getWidth()));
        bar.removeFromRight (12);
    }
}

void TrackLensView::layOutHero (juce::Rectangle<int> column)
{
    const auto now = screen();
    const auto ownTitle = dragOver || now == Screen::empty;
    auto& title = ownTitle ? heroTitle : sourceLabel;
    auto* body = dragOver ? nullptr : now == Screen::empty ? &heroBody : &statusLabel;
    auto* button = dragOver ? nullptr
                 : now == Screen::empty ? &browseButton
                 : now == Screen::busy ? &cancelButton
                 : reanalyzeButton.isVisible() ? &reanalyzeButton : nullptr;

    // A name with no spaces cannot wrap, so a long one gets smaller type.
    title.setFont (font (34.0f, Weight::bold));
    for (const auto& word : juce::StringArray::fromTokens (title.getText(), false))
        if (textWidth (title.getFont(), word) > static_cast<float> (column.getWidth()))
            title.setFont (font (22.0f, Weight::bold));
    const auto titleHeight = heightFor (title, column.getWidth(), 3);
    auto height = titleHeight;
    auto bodyHeight = 0;
    if (body != nullptr)
    {
        body->setFont (font (16.0f));
        bodyHeight = heightFor (*body, column.getWidth(), 5);
        height += 12 + bodyHeight;
    }
    if (button != nullptr)
        height += 28 + 40;

    column = column.withSizeKeepingCentre (column.getWidth(), height);
    title.setBounds (column.removeFromTop (titleHeight));
    title.setVisible (true);
    if (body != nullptr)
    {
        column.removeFromTop (12);
        body->setBounds (column.removeFromTop (bodyHeight));
        body->setVisible (true);
    }
    if (now == Screen::busy || now == Screen::unanalyzed)
    {
        sourceLabel.setTooltip (state.sourceName);
        statusLabel.setTooltip (state.status);
    }
    if (button != nullptr)
    {
        column.removeFromTop (28);
        button->changeWidthToFitText (40);
        button->setTopLeftPosition (column.getPosition());
    }
}

void TrackLensView::layOutResults (juce::Rectangle<int> column)
{
    constexpr int valueHeight = 52, plainHeight = 30, lineHeight = 20, segmentHeight = 32;
    const auto& analysis = *state.analysis;
    const auto hasTempo = analysis.hasTempo();
    const auto hasScale = analysis.scale.isAvailable();
    const auto canFind = state.sourceExists && ! state.analyzing;
    const auto hasBlocks = ! analysis.mainChords.empty();
    const auto showMain = canFind || state.analyzing || analysis.mainChordsAnalyzed;

    const auto tempoHeight = hasTempo ? valueHeight + lineHeight : plainHeight;
    const auto scaleHeight = hasScale ? valueHeight + lineHeight : plainHeight;
    const auto blocksHeight = hasBlocks ? mainChords.heightForWidth (column.getWidth()) : 0;
    const auto detailHeight = heightFor (mainChordsDetail, column.getWidth(), 2);
    const auto mainHeight = showMain ? buttonHeight + (hasBlocks ? 8 + blocksHeight + 10 : 2) + detailHeight : 0;

    const auto content = tempoHeight + scaleHeight + mainHeight;
    const auto gap = juce::jlimit (12, 40, (column.getHeight() - content) / (showMain ? 3 : 2));
    column = column.withSizeKeepingCentre (column.getWidth(), content + gap * (showMain ? 2 : 1));

    auto tempo = column.removeFromTop (tempoHeight);
    auto line = tempo.removeFromTop (hasTempo ? valueHeight : plainHeight);
    bpmValue.setBounds (line.withWidth (widthOf (bpmValue)));
    bpmValue.setVisible (true);
    if (hasTempo)
    {
        bpmUnit.setSize (widthOf (bpmUnit), 28);
        bpmUnit.setTopLeftPosition (bpmValue.getRight() + 8,
                                    bpmValue.getY() + juce::roundToInt (baselineIn (bpmValue) - baselineIn (bpmUnit)));
        bpmConfidence.setBounds (tempo);
        bpmUnit.setVisible (true);
        bpmConfidence.setVisible (true);

        auto segments = line.withSizeKeepingCentre (line.getWidth(), segmentHeight);
        for (auto* button : { &doubleTempoButton, &detectedTempoButton, &halfTempoButton })
        {
            button->changeWidthToFitText (segmentHeight);
            button->setBounds (segments.removeFromRight (button->getWidth()));
            // Overlapping hides the seam at fractional display scales.
            segments.setRight (segments.getRight() + 1);
            button->setVisible (true);
        }
    }

    column.removeFromTop (gap);
    auto scale = column.removeFromTop (scaleHeight);
    scaleValue.setBounds (scale.removeFromTop (hasScale ? valueHeight : plainHeight));
    scaleValue.setVisible (true);
    scaleConfidence.setBounds (scale);
    scaleConfidence.setVisible (hasScale);

    if (! showMain)
        return;
    column.removeFromTop (gap);
    auto caption = column.removeFromTop (buttonHeight);
    mainChordsButton.setVisible (canFind);
    mainChordsButton.changeWidthToFitText (buttonHeight);
    mainChordsButton.setTopRightPosition (caption.getRight(), caption.getY());
    mainChordsCaption.setBounds (caption);
    mainChordsCaption.setVisible (true);
    if (hasBlocks)
    {
        column.removeFromTop (8);
        mainChords.setBounds (column.removeFromTop (blocksHeight));
        mainChords.setVisible (true);
        column.removeFromTop (10);
    }
    else
    {
        column.removeFromTop (2);
    }
    mainChordsDetail.setBounds (column.removeFromTop (detailHeight));
    mainChordsDetail.setVisible (true);
}
}
