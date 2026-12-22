#pragma once

// SCHLAG logo as JUCE vector graphics.
//
// Vectorised from the 261 x 129 template (preview/logo_vector/
// Schlag_Logo_Vorlage.png): the spiky burst line at the right is one filled
// outline at the template's exact spike coordinates and the "SCHLAG" wordmark
// is the Roboto Black outline (no runtime font needed). Both parts are
// juce::Path data in template coordinates (origin top-left, x right, y down),
// so the logo scales cleanly and can be tinted with the active theme colours.

#include <juce_graphics/juce_graphics.h>

namespace schlagui
{
struct SchlagLogo
{
    static constexpr float templateWidth  = 261.0f;
    static constexpr float templateHeight = 129.0f;

    // Tight ink bounds of the lockup in template coordinates (includes the
    // outer 38 % echo copy shifted toward the explosion direction).
    static constexpr float inkLeft   = 20.38f;
    static constexpr float inkTop    = 10.95f;
    static constexpr float inkRight  = 245.73f;
    static constexpr float inkBottom = 88.94f;

    static juce::Rectangle<float> getInkBounds() noexcept
    {
        return { inkLeft, inkTop, inkRight - inkLeft, inkBottom - inkTop };
    }

    // Red burst line (single filled outline, no stroke) in template space.
    static juce::Path createBurstPath();

    // "SCHLAG" wordmark outlines in template space.
    static juce::Path createWordmarkPath();

    // Draws the logo in template coordinates (apply the graphics transform
    // before calling). The burst is filled with highlightColour only; the
    // wordmark uses wordmarkColour.
    static void draw (juce::Graphics& g,
                      juce::Colour wordmarkColour,
                      juce::Colour highlightColour);

    // Draws the logo uniformly scaled and centred into target, which denotes
    // the area the tight ink bounds should occupy (aspect ratio is preserved).
    static void paint (juce::Graphics& g,
                       juce::Rectangle<float> target,
                       juce::Colour wordmarkColour,
                       juce::Colour highlightColour);
};
} // namespace schlagui
