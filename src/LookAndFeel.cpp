#include "LookAndFeel.h"

#include <array>
#include <cmath>
#include <numbers>
#include <TrackLensFonts.h>

namespace tracklens
{
namespace
{
const juce::Identifier buttonStyleId { "trackLensStyle" };

ButtonStyle styleOf (const juce::Button& button)
{
    return static_cast<ButtonStyle> (static_cast<int> (button.getProperties().getWithDefault (
        buttonStyleId, static_cast<int> (ButtonStyle::outline))));
}

juce::Colour fromOklch (const double lightness, const double chroma, const double hueDegrees)
{
    const auto hue = hueDegrees * std::numbers::pi / 180.0;
    const auto a = chroma * std::cos (hue);
    const auto b = chroma * std::sin (hue);
    const auto cube = [] (const double x) { return x * x * x; };
    const auto l = cube (lightness + 0.3963377774 * a + 0.2158037573 * b);
    const auto m = cube (lightness - 0.1055613458 * a - 0.0638541728 * b);
    const auto s = cube (lightness - 0.0894841775 * a - 1.2914855480 * b);
    const auto encode = [] (const double linear)
    {
        const auto x = juce::jlimit (0.0, 1.0, linear);
        const auto y = x <= 0.0031308 ? 12.92 * x : 1.055 * std::pow (x, 1.0 / 2.4) - 0.055;
        return static_cast<juce::uint8> (juce::roundToInt (y * 255.0));
    };
    return { encode (4.0767416621 * l - 3.3077115913 * m + 0.2309699292 * s),
             encode (-1.2684380046 * l + 2.6097574011 * m - 0.3413193965 * s),
             encode (-0.0041960863 * l - 0.7034186147 * m + 1.7076147010 * s) };
}

struct ChordColours
{
    std::array<juce::Colour, 12> major, minor, diminished;

    ChordColours()
    {
        const auto hueOfMajor = [] (const int pitchClass) { return 30.0 + 30.0 * ((pitchClass * 7) % 12); };
        for (int root = 0; root < 12; ++root)
        {
            const auto i = static_cast<std::size_t> (root);
            major[i] = fromOklch (0.82, 0.12, hueOfMajor (root));
            minor[i] = fromOklch (0.68, 0.14, hueOfMajor (root + 3));
            diminished[i] = fromOklch (0.82, 0.05, hueOfMajor (root + 1));
        }
    }
};

juce::TextLayout tooltipLayout (const juce::String& text)
{
    juce::AttributedString string;
    string.setJustification (juce::Justification::centredLeft);
    string.append (text, font (13.0f), colours::glass);
    juce::TextLayout layout;
    layout.createLayout (string, 360.0f);
    return layout;
}

constexpr int alertMargin = 24;
}

juce::Colour colours::chord (const int rootPitchClass, const ChordQuality quality)
{
    static const ChordColours table;
    if (rootPitchClass < 0 || rootPitchClass >= 12)
        return glassDeep;
    const auto i = static_cast<std::size_t> (rootPitchClass);
    switch (quality)
    {
        case ChordQuality::major:      return table.major[i];
        case ChordQuality::minor:      return table.minor[i];
        case ChordQuality::diminished: return table.diminished[i];
        case ChordQuality::none:       break;
    }
    return glassDeep;
}

Typefaces::Typefaces()
    : regular (juce::Typeface::createSystemTypefaceFor (TrackLensFonts::Gabarito400_ttf, TrackLensFonts::Gabarito400_ttfSize)),
      medium (juce::Typeface::createSystemTypefaceFor (TrackLensFonts::Gabarito500_ttf, TrackLensFonts::Gabarito500_ttfSize)),
      bold (juce::Typeface::createSystemTypefaceFor (TrackLensFonts::Gabarito700_ttf, TrackLensFonts::Gabarito700_ttfSize))
{
}

juce::Font font (const float pixels, const Weight weight)
{
    const juce::SharedResourcePointer<Typefaces> faces;
    const auto& face = weight == Weight::bold ? faces->bold : weight == Weight::medium ? faces->medium : faces->regular;
    return juce::FontOptions (face).withPointHeight (pixels);
}

float textWidth (const juce::Font& f, const juce::String& text)
{
    return juce::GlyphArrangement::getStringWidth (f, text);
}

void setButtonStyle (juce::Button& button, const ButtonStyle style)
{
    button.getProperties().set (buttonStyleId, static_cast<int> (style));
}

TrackLensLookAndFeel::TrackLensLookAndFeel()
    : LookAndFeel_V4 (ColourScheme { colours::glass, colours::glass, colours::glass,
                                     colours::slate, colours::ink, colours::glassDeep,
                                     colours::glass, colours::ink, colours::ink })
{
    setColour (juce::AlertWindow::backgroundColourId, colours::glass);
    setColour (juce::AlertWindow::textColourId, colours::ink);
}

TrackLensLookAndFeel::~TrackLensLookAndFeel()
{
    if (alert != nullptr)
        alert->setLookAndFeel (nullptr);
}

juce::Typeface::Ptr TrackLensLookAndFeel::getTypefaceForFont (const juce::Font& f)
{
    return f.isBold() ? typefaces->bold : typefaces->regular;
}

juce::Font TrackLensLookAndFeel::getTextButtonFont (juce::TextButton&, int)
{
    return font (14.0f, Weight::medium);
}

int TrackLensLookAndFeel::getTextButtonWidthToFitText (juce::TextButton& button, const int buttonHeight)
{
    const auto text = juce::roundToInt (std::ceil (textWidth (getTextButtonFont (button, buttonHeight), button.getButtonText())));
    switch (styleOf (button))
    {
        case ButtonStyle::quiet:     return text + 24;
        case ButtonStyle::transport: return text + buttonHeight + 16;
        case ButtonStyle::segment:   return text + 28;
        case ButtonStyle::outline:
        case ButtonStyle::primary:   break;
    }
    return text + 36;
}

void TrackLensLookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& button, const juce::Colour&,
                                                 const bool highlighted, const bool down)
{
    const auto bounds = button.getLocalBounds().toFloat();
    const auto hover = down ? 1.0f : highlighted ? 0.6f : 0.0f;

    switch (styleOf (button))
    {
        case ButtonStyle::primary:
            g.setColour (colours::ink.interpolatedWith (colours::slate, hover * 0.5f));
            g.fillRoundedRectangle (bounds, 8.0f);
            return;

        case ButtonStyle::outline:
            g.setColour (colours::glassDeep.withAlpha (hover));
            g.fillRoundedRectangle (bounds, 8.0f);
            g.setColour (colours::slate);
            g.drawRoundedRectangle (bounds.reduced (0.75f), 7.25f, 1.5f);
            return;

        case ButtonStyle::quiet:
            g.setColour (colours::glassDeep.withAlpha (hover));
            g.fillRoundedRectangle (bounds, 8.0f);
            return;

        case ButtonStyle::segment:
        {
            const auto left = ! button.isConnectedOnLeft();
            const auto right = ! button.isConnectedOnRight();
            juce::Path trough;
            trough.addRoundedRectangle (bounds.getX(), bounds.getY(), bounds.getWidth(), bounds.getHeight(),
                                        8.0f, 8.0f, left, right, left, right);
            g.setColour (colours::glassDeep.interpolatedWith (colours::slate, hover * 0.2f));
            g.fillPath (trough);
            if (button.getToggleState())
            {
                g.setColour (colours::ink);
                g.fillRoundedRectangle (bounds, 8.0f);
            }
            return;
        }

        case ButtonStyle::transport:
        {
            const auto circle = bounds.withWidth (bounds.getHeight()).reduced (0.75f);
            g.setColour (colours::glassDeep.withAlpha (hover));
            g.fillEllipse (circle);
            g.setColour (colours::ink);
            g.drawEllipse (circle, 1.5f);

            const auto icon = circle.withSizeKeepingCentre (12.0f, 14.0f);
            if (button.getToggleState())
            {
                g.fillRect (icon.withWidth (4.0f));
                g.fillRect (icon.withLeft (icon.getRight() - 4.0f));
            }
            else
            {
                juce::Path triangle;
                const auto nudged = icon.translated (1.5f, 0.0f);
                triangle.addTriangle (nudged.getTopLeft(), nudged.getBottomLeft(),
                                      { nudged.getRight(), nudged.getCentreY() });
                g.fillPath (triangle);
            }
            return;
        }
    }
}

void TrackLensLookAndFeel::drawButtonText (juce::Graphics& g, juce::TextButton& button,
                                           const bool highlighted, const bool)
{
    const auto style = styleOf (button);
    auto area = button.getLocalBounds();
    auto justification = juce::Justification::centred;
    auto colour = colours::ink;

    if (style == ButtonStyle::primary || (style == ButtonStyle::segment && button.getToggleState()))
        colour = colours::glass;
    else if (style == ButtonStyle::quiet && ! highlighted)
        colour = colours::slate;
    else if (style == ButtonStyle::transport)
    {
        area.removeFromLeft (button.getHeight() + 10);
        justification = juce::Justification::centredLeft;
    }

    g.setColour (colour);
    g.setFont (getTextButtonFont (button, button.getHeight()));
    g.drawText (button.getButtonText(), area, justification, true);
}

juce::Rectangle<int> TrackLensLookAndFeel::getTooltipBounds (const juce::String& text, const juce::Point<int> position,
                                                             const juce::Rectangle<int> parentArea)
{
    const auto layout = tooltipLayout (text);
    const auto width = juce::roundToInt (std::ceil (layout.getWidth())) + 24;
    const auto height = juce::roundToInt (std::ceil (layout.getHeight())) + 16;
    return juce::Rectangle<int> (position.x + 12, position.y + 20, width, height)
        .constrainedWithin (parentArea.reduced (8));
}

void TrackLensLookAndFeel::drawTooltip (juce::Graphics& g, const juce::String& text, const int width, const int height)
{
    g.fillAll (colours::ink);
    tooltipLayout (text).draw (g, juce::Rectangle<int> (width, height).reduced (12, 8).toFloat());
}

juce::AlertWindow* TrackLensLookAndFeel::createAlertWindow (const juce::String& title, const juce::String& message,
                                                            const juce::String& button1, const juce::String& button2,
                                                            const juce::String& button3, const juce::MessageBoxIconType icon,
                                                            const int numButtons, juce::Component* associatedComponent)
{
    auto* window = LookAndFeel_V2::createAlertWindow (title, message, button1, button2, button3,
                                                      icon, numButtons, associatedComponent);
    alert = window;
    window->setLookAndFeel (this);
    window->setDropShadowEnabled (false);
    window->setSize (window->getWidth(), window->getHeight() + alertMargin);

    // The first button is the one the return key presses.
    auto right = window->getWidth() - alertMargin;
    for (int i = 0; i < window->getNumButtons(); ++i)
    {
        auto* button = dynamic_cast<juce::TextButton*> (window->getButton (i));
        if (button == nullptr)
            continue;
        setButtonStyle (*button, i == 0 ? ButtonStyle::primary : ButtonStyle::outline);
        button->changeWidthToFitText (getAlertWindowButtonHeight());
        button->setHasFocusOutline (true);
        button->setTopRightPosition (right, window->getHeight() - alertMargin - button->getHeight());
        right = button->getX() - 12;
    }
    return window;
}

void TrackLensLookAndFeel::drawAlertBox (juce::Graphics& g, juce::AlertWindow& window, const juce::Rectangle<int>&,
                                         juce::TextLayout& text)
{
    g.fillAll (colours::glass);
    g.setColour (colours::slate);
    g.drawRect (window.getLocalBounds());
    text.draw (g, window.getLocalBounds().reduced (alertMargin).toFloat());
}

std::unique_ptr<juce::FocusOutline> TrackLensLookAndFeel::createFocusOutlineForComponent (juce::Component&)
{
    struct Outline final : juce::FocusOutline::OutlineWindowProperties
    {
        juce::Rectangle<int> getOutlineBounds (juce::Component& c) override { return c.getScreenBounds().expanded (4); }
        void drawOutline (juce::Graphics& g, const int width, const int height) override
        {
            g.setColour (colours::ink);
            g.drawRoundedRectangle (juce::Rectangle<int> (width, height).toFloat().reduced (1.0f), 10.0f, 2.0f);
        }
    };

    // A click on the background hands focus to a control too. Only the keyboard should show it.
    if (juce::ModifierKeys::getCurrentModifiersRealtime().isAnyMouseButtonDown())
        return nullptr;
    return std::make_unique<juce::FocusOutline> (std::make_unique<Outline>());
}

void TrackLensLookAndFeel::drawCornerResizer (juce::Graphics& g, const int width, const int height,
                                              const bool mouseOver, const bool dragging)
{
    g.setColour (mouseOver || dragging ? colours::ink : colours::slate.withAlpha (0.5f));
    const auto w = static_cast<float> (width);
    const auto h = static_cast<float> (height);
    for (const auto inset : { 5.0f, 9.0f })
        g.drawLine (w - inset - 2.0f, h - 2.0f, w - 2.0f, h - inset - 2.0f, 1.25f);
}
}
