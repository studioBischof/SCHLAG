#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include "KlangTheme.h"

// Shared hover button for the graph displays: a small ghost icon in the top
// right corner that toggles the live animation on or off (same design as
// KLANG's graph toggle button).
namespace schlaggraph
{

enum class ToggleIcon
{
    Spectrum,
    Playhead
};

inline juce::Rectangle<float> toggleButtonBounds(
    juce::Rectangle<float> graphBounds) noexcept
{
    constexpr float size = 19.0f;
    constexpr float margin = 6.0f;
    return { graphBounds.getRight() - margin - size,
             graphBounds.getY() + margin, size, size };
}

inline void paintToggleButton(juce::Graphics& g,
                              juce::Rectangle<float> buttonRect,
                              ToggleIcon icon, bool hovered, bool enabled)
{
    const float radius = 3.0f;

    if (hovered)
    {
        g.setColour(klangtheme::color::surface::controlCap);
        g.fillRoundedRectangle(buttonRect, radius);
        g.setColour(klangtheme::color::border::hairline.brighter(0.15f));
        g.drawRoundedRectangle(buttonRect.reduced(0.5f), radius, 1.0f);
    }
    else
    {
        g.setColour(klangtheme::color::border::hairline.withAlpha(
            enabled ? 0.55f : 0.70f));
        g.drawRoundedRectangle(buttonRect.reduced(0.5f), radius, 1.0f);
    }

    const float iconAlpha = enabled ? (hovered ? 1.0f : 0.86f) : 0.62f;
    const auto ink = klangtheme::color::text::primaryWhite.withAlpha(iconAlpha);

    if (icon == ToggleIcon::Spectrum)
    {
        // Pure bar spectrum, no baseline line.
        const auto inner = buttonRect.reduced(3.8f);
        static constexpr float barHeights[] = { 0.40f, 0.76f, 1.0f, 0.58f };
        const float step = inner.getWidth() / 4.0f;
        const float barWidth = step * 0.54f;

        g.setColour(ink);

        for (int i = 0; i < 4; ++i)
        {
            const float height = inner.getHeight() * barHeights[i];
            const float x = inner.getX() + (float) i * step
                            + (step - barWidth) * 0.5f;
            const float y = inner.getBottom() - height;
            g.fillRoundedRectangle(x, y, barWidth, height, 0.6f);
        }
    }
    else
    {
        // Three equal circles without a line: main circle in the top-right
        // corner, two motion-blur circles diagonally down-left behind it
        // (the farthest circle is drawn first, behind the other two).
        const float radius = 3.9f;
        const auto toLocal = [&buttonRect](float x, float y)
        {
            return juce::Point<float>(buttonRect.getX() + x * buttonRect.getWidth() / 19.0f,
                                      buttonRect.getY() + y * buttonRect.getHeight() / 19.0f);
        };

        const auto farthest = toLocal(7.2f, 11.8f);
        const auto middle = toLocal(10.6f, 8.4f);
        const auto main = toLocal(14.0f, 5.0f);

        g.setColour(ink.withMultipliedAlpha(0.20f));
        g.fillEllipse(farthest.x - radius, farthest.y - radius, radius * 2.0f,
                      radius * 2.0f);

        g.setColour(ink.withMultipliedAlpha(0.42f));
        g.fillEllipse(middle.x - radius, middle.y - radius, radius * 2.0f,
                      radius * 2.0f);

        const auto maskColour = hovered
                                    ? klangtheme::color::surface::controlCap
                                    : klangtheme::color::surface::controlWell;
        g.setColour(maskColour);
        g.fillEllipse(main.x - radius, main.y - radius, radius * 2.0f,
                      radius * 2.0f);

        g.setColour(ink);
        g.fillEllipse(main.x - radius, main.y - radius, radius * 2.0f,
                      radius * 2.0f);
    }
}

} // namespace schlaggraph
