#pragma once

#include <JuceHeader.h>
#include "AnalysisTypes.h"

namespace tracklens
{
namespace colours
{
const juce::Colour glass { 0xffe6e8f5 };
const juce::Colour glassLit { 0xfff6f7fd };
const juce::Colour glassDeep { 0xffd3d7ec };
const juce::Colour ink { 0xff211c52 };
const juce::Colour slate { 0xff5a5788 };
const juce::Colour error { 0xffb3263e };

// Hue follows the circle of fifths, so chords that belong together look alike.
[[nodiscard]] juce::Colour chord (int rootPitchClass, ChordQuality quality);
}

enum class Weight { regular, medium, bold };
[[nodiscard]] juce::Font font (float pixels, Weight weight = Weight::regular);
[[nodiscard]] float textWidth (const juce::Font& font, const juce::String& text);

enum class ButtonStyle { outline, primary, quiet, segment, transport };
void setButtonStyle (juce::Button& button, ButtonStyle style);

struct Typefaces
{
    Typefaces();
    juce::Typeface::Ptr regular, medium, bold;
};

class TrackLensLookAndFeel final : public juce::LookAndFeel_V4
{
public:
    TrackLensLookAndFeel();
    ~TrackLensLookAndFeel() override;

    juce::Typeface::Ptr getTypefaceForFont (const juce::Font&) override;

    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool highlighted, bool down) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool highlighted, bool down) override;
    juce::Font getTextButtonFont (juce::TextButton&, int buttonHeight) override;
    int getTextButtonWidthToFitText (juce::TextButton&, int buttonHeight) override;

    // Sliders run the full width of their component, so the position lines up with the chords above it.
    int getSliderThumbRadius (juce::Slider&) override { return 0; }

    juce::Rectangle<int> getTooltipBounds (const juce::String& text, juce::Point<int> position,
                                           juce::Rectangle<int> parentArea) override;
    void drawTooltip (juce::Graphics&, const juce::String& text, int width, int height) override;

    juce::AlertWindow* createAlertWindow (const juce::String& title, const juce::String& message,
                                          const juce::String& button1, const juce::String& button2,
                                          const juce::String& button3, juce::MessageBoxIconType,
                                          int numButtons, juce::Component* associatedComponent) override;
    void drawAlertBox (juce::Graphics&, juce::AlertWindow&, const juce::Rectangle<int>&, juce::TextLayout&) override;
    int getAlertWindowButtonHeight() override { return 36; }
    juce::Font getAlertWindowTitleFont() override { return font (20.0f, Weight::bold); }
    juce::Font getAlertWindowMessageFont() override { return font (14.0f); }
    juce::Font getAlertWindowFont() override { return font (14.0f); }

    std::unique_ptr<juce::FocusOutline> createFocusOutlineForComponent (juce::Component&) override;
    void drawCornerResizer (juce::Graphics&, int width, int height, bool mouseOver, bool dragging) override;

private:
    juce::SharedResourcePointer<Typefaces> typefaces;
    juce::Component::SafePointer<juce::AlertWindow> alert;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TrackLensLookAndFeel)
};
}
