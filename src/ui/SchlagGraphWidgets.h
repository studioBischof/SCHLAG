#pragma once

// Header-only graph widgets for the voice page:
//  - CurvePlot: white line for the AEG envelope and filter frequency response
//  - ScopeSection: framed SCOPE card with PRE/POST/LFO switch and live trace
// Kept header-only so the explicit source lists in CMakeLists.txt stay untouched.

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <functional>
#include <limits>
#include <memory>
#include <vector>

#include "DesignTokens.h"
#include "GraphToggleButton.h"
#include "KlangLookAndFeel.h"
#include "KlangTheme.h"
#include "PluginLookAndFeel.h"
#include "UiFont.h"
#include "UiTheme.h"
#include "PolyWidgets.h"
#include "SchlagController.h"

namespace schlagui
{

// ---------------------------------------------------------------------------
// White-line curve plot (AEG envelope / filter response). Values are
// normalised 0..1 with 0 at the bottom and 1 at the top. The filter plot can
// overlay the live voice spectrum behind the response curve; the AEG plot can
// draw the live note playhead as a white dot. Both support the shared hover
// icon toggle and the Settings ANIMATIONS modes (Off / On / Icon).
class CurvePlot : public juce::Component
{
public:
    static constexpr int kSpectrumPoints = 128;
    static constexpr int kSpectrumFftOrder = 11;
    static constexpr int kSpectrumFftSize = 1 << kSpectrumFftOrder;

    explicit CurvePlot (bool showReferenceLine = false,
                        bool spectrumDisplayIn = false)
        : referenceLine (showReferenceLine),
          spectrumDisplay (spectrumDisplayIn)
    {
        setInterceptsMouseClicks (true, true);
        setMouseCursor (juce::MouseCursor::NormalCursor);
        setTitle(spectrumDisplay ? "Filter response graph" : "Envelope graph");
        setDescription(spectrumDisplay
                           ? "Filter frequency response and live voice spectrum"
                           : "Amplitude envelope curve");

        if (spectrumDisplay)
        {
            // FFT state lives on the heap: two CurvePlot members sit in the
            // editor's stack footprint and the buffers are only needed for the
            // filter graph.
            spectrum = std::make_unique<SpectrumState>();
            spectrum->fft = std::make_unique<juce::dsp::FFT> (kSpectrumFftOrder);
            spectrumLevels.assign ((size_t) kSpectrumPoints, 0.0f);
            for (int i = 0; i < kSpectrumFftSize; ++i)
                spectrum->window[(size_t) i] =
                    0.5f
                    - 0.5f
                          * std::cos (2.0f * juce::MathConstants<float>::pi
                                      * (float) i
                                      / (float) (kSpectrumFftSize - 1));
        }
    }

    bool isSpectrumGraph() const noexcept { return spectrumDisplay; }
    bool isIconModeEnabled() const noexcept { return iconModeEnabled; }
    bool hasLivePlayhead() const noexcept { return livePlayheadVisible; }
    bool hasLiveSpectrum() const noexcept { return spectrumNonZero; }

    void resized() override
    {
        curvePathValid = false;
        comparePathValid = false;
    }

    void setCurve (std::vector<float> normalizedValues, float referenceY = -1.0f)
    {
        std::vector<juce::Point<float>> uniform;
        if (! normalizedValues.empty())
        {
            uniform.reserve (normalizedValues.size());
            const float denom = (float) juce::jmax (1, (int) normalizedValues.size() - 1);
            for (size_t i = 0; i < normalizedValues.size(); ++i)
                uniform.push_back ({ (float) i / denom, normalizedValues[i] });
        }
        if (points == uniform && std::abs (referenceY - reference) < 1.0e-5f)
            return;
        points = std::move (uniform);
        reference = referenceY;
        curvePathValid = false;
        repaint();
    }

    // Non-uniform points with x/y normalised 0..1 (used for the log-time AEG
    // polyline including explicit repeat-cycle samples).
    void setPoints (std::vector<juce::Point<float>> normalizedPoints)
    {
        if (points == normalizedPoints)
            return;
        points = std::move (normalizedPoints);
        curvePathValid = false;
        repaint();
    }

    void setReferenceLine (float normalizedY)
    {
        if (std::abs (normalizedY - reference) < 1.0e-5f)
            return;
        reference = normalizedY;
        repaint();
    }

    void setCaption (const juce::String& newCaption)
    {
        if (caption == newCaption)
            return;
        caption = newCaption;
        // The caption reserves a row at the top of the plot, so cached
        // paths built for the old plot rectangle are no longer valid.
        curvePathValid = false;
        comparePathValid = false;
        repaint();
    }

    // Optional second envelope drawn behind the white main curve (Hi-Hat Decay
    // Open / Closed comparison).
    void setCompareCurve (std::vector<float> normalizedValues, juce::Colour colour)
    {
        std::vector<juce::Point<float>> uniform;
        if (! normalizedValues.empty())
        {
            uniform.reserve (normalizedValues.size());
            const float denom = (float) juce::jmax (1, (int) normalizedValues.size() - 1);
            for (size_t i = 0; i < normalizedValues.size(); ++i)
                uniform.push_back ({ (float) i / denom, normalizedValues[i] });
        }
        setComparePoints (std::move (uniform), colour);
    }

    void setComparePoints (std::vector<juce::Point<float>> normalizedPoints,
                           juce::Colour colour)
    {
        comparePoints = std::move (normalizedPoints);
        compareColour = colour;
        comparePathValid = false;
        repaint();
    }

    void clearCompareCurve()
    {
        if (comparePoints.empty())
            return;
        comparePoints.clear();
        comparePathValid = false;
        repaint();
    }

    bool hasCompareCurve() const noexcept { return ! comparePoints.empty(); }

    // ---- animation control (Settings ANIMATIONS + graph hover icon) -------
    std::function<void(bool)> onAnimationToggled;

    void setAnimationEnabled (bool enabled)
    {
        if (animationEnabled == enabled)
            return;

        animationEnabled = enabled;

        if (! animationEnabled)
        {
            livePlayheadVisible = false;
            std::fill (spectrumLevels.begin(), spectrumLevels.end(), 0.0f);
            spectrumNonZero = false;
            lastSpectrumRevision = std::numeric_limits<std::uint64_t>::max();
        }

        repaint();
    }

    bool isAnimationEnabled() const noexcept { return animationEnabled; }

    void setIconMode (bool enabled)
    {
        if (iconModeEnabled == enabled)
            return;

        iconModeEnabled = enabled;

        if (! iconModeEnabled)
            buttonHovered = false;

        repaint();
    }

    void clearLiveAnimation()
    {
        const bool hadPlayhead = livePlayheadVisible;
        const bool hadSpectrum = spectrumNonZero
                                 || std::any_of (spectrumLevels.begin(),
                                                 spectrumLevels.end(),
                                                 [] (float v) { return v > 0.0f; });
        livePlayheadVisible = false;
        std::fill (spectrumLevels.begin(), spectrumLevels.end(), 0.0f);
        spectrumNonZero = false;
        lastSpectrumRevision = std::numeric_limits<std::uint64_t>::max();
        if (hadPlayhead || hadSpectrum)
            repaint();
    }

    // Normalised AEG playhead position in the plot (0..1) or hidden while idle.
    void setLivePlayhead (float normalizedX, float normalizedY, bool visible)
    {
        if (! animationEnabled || ! visible)
        {
            if (! livePlayheadVisible)
                return;
            livePlayheadVisible = false;
            repaint();
            return;
        }

        normalizedX = juce::jlimit (0.0f, 1.0f, normalizedX);
        normalizedY = juce::jlimit (0.0f, 1.0f, normalizedY);
        if (livePlayheadVisible
            && std::abs (normalizedX - livePlayheadX) < 1.0e-5f
            && std::abs (normalizedY - livePlayheadY) < 1.0e-5f)
            return;

        livePlayheadVisible = true;
        livePlayheadX = normalizedX;
        livePlayheadY = normalizedY;
        repaint();
    }

    // One filter-spectrum animation frame from the controller's post-voice
    // sample ring. Falls back to a smooth decay when no fresh audio arrived.
    void updateLiveSpectrum (const SchlagController& controller, int voice)
    {
        if (! spectrumDisplay || ! animationEnabled || spectrum == nullptr)
            return;

        const auto revision = controller.getVoiceSpectrumRevision();
        if (revision == lastSpectrumRevision)
        {
            if (spectrumNonZero)
                decaySpectrum();
            return;
        }
        lastSpectrumRevision = revision;

        // Fast idle path (KLANG optimisation): no signal in the latest block
        // -> fade out without reading the ring buffer or running the FFT.
        if (controller.getVoiceSpectrumPeak (voice) < 1.0e-6f)
        {
            if (spectrumNonZero)
                decaySpectrum();
            return;
        }

        const int count = controller.readVoiceSpectrumSamples (
            voice, spectrum->samples.data(), kSpectrumFftSize);
        if (count <= 0)
        {
            if (spectrumNonZero)
                decaySpectrum();
            return;
        }

        float maxAbs = 0.0f;
        for (int i = 0; i < kSpectrumFftSize; ++i)
        {
            const float sample = i < count ? spectrum->samples[(size_t) i] : 0.0f;
            const float clean = std::isfinite (sample) ? sample : 0.0f;
            maxAbs = juce::jmax (maxAbs, std::abs (clean));
            spectrum->scratch[(size_t) i] = clean * spectrum->window[(size_t) i];
        }

        if (maxAbs < 1.0e-6f)
        {
            if (spectrumNonZero)
                decaySpectrum();
            return;
        }

        for (int i = kSpectrumFftSize; i < kSpectrumFftSize * 2; ++i)
            spectrum->scratch[(size_t) i] = 0.0f;

        spectrum->fft->performFrequencyOnlyForwardTransform (spectrum->scratch.data(),
                                                             true);

        const double sampleRate =
            juce::jmax (8000.0, controller.getVoiceSpectrumSampleRate());
        const float binHz = (float) sampleRate / (float) kSpectrumFftSize;
        const int fftOutSize = kSpectrumFftSize / 2 + 1;
        const float normalization = 4.0f / (float) kSpectrumFftSize;
        const float stepOctaves =
            std::log2 (1000.0f) / (float) (kSpectrumPoints - 1);
        const float bandFactor = std::pow (2.0f, stepOctaves * 0.5f);
        constexpr float kMinDb = -60.0f;
        constexpr float kMaxDb = 0.0f;

        bool changed = false;
        bool anyLevel = false;

        for (int i = 0; i < kSpectrumPoints; ++i)
        {
            const float t = (float) i / (float) (kSpectrumPoints - 1);
            const float hz = 20.0f * std::pow (1000.0f, t);

            int lo = (int) std::floor ((hz / bandFactor) / binHz);
            int hi = (int) std::ceil ((hz * bandFactor) / binHz);
            lo = juce::jlimit (1, fftOutSize - 1, lo);
            hi = juce::jlimit (1, fftOutSize - 1, hi);

            if (hi <= lo)
            {
                const int centre =
                    juce::jlimit (1, fftOutSize - 1,
                                  (int) std::lround (hz / binHz));
                lo = juce::jmax (1, centre - 1);
                hi = juce::jmin (fftOutSize - 1, centre + 1);
            }

            float magnitude = 0.0f;
            for (int b = lo; b <= hi; ++b)
                magnitude = juce::jmax (magnitude,
                                        spectrum->scratch[(size_t) b]);

            const float db = juce::Decibels::gainToDecibels (
                magnitude * normalization, kMinDb);
            const float target =
                juce::jlimit (0.0f, 1.0f, (db - kMinDb) / (kMaxDb - kMinDb));

            const float old = spectrumLevels[(size_t) i];
            float next = target > old
                             ? old + (target - old) * 0.65f
                             : old * 0.90f;

            if (next < 0.004f)
                next = 0.0f;

            if (std::abs (next - old) > 1.0e-4f)
                changed = true;

            spectrumLevels[(size_t) i] = next;

            if (next > 0.0f)
                anyLevel = true;
        }

        spectrumNonZero = anyLevel;

        if (changed)
            repaint();
    }

    void paint (juce::Graphics& g) override
    {
        const auto bounds = getLocalBounds().toFloat();
        if (bounds.getWidth() <= 1.0f || bounds.getHeight() <= 1.0f)
            return;

        const float radius = klangtheme::geometry::radiusControl;
        g.setColour (klangtheme::color::surface::controlWell);
        g.fillRoundedRectangle (bounds, radius);
        g.setColour (graphFrameColour());
        g.drawRoundedRectangle (bounds.reduced (0.5f), radius,
                                klangtheme::geometry::strokeHairline);

        auto plot = bounds.reduced (4.0f, 4.0f);
        if (caption.isNotEmpty())
        {
            const auto captionArea = plot.removeFromTop (10.0f).toNearestInt();
            g.setFont (juce::Font (klangfont::options (
                designtokens::typography::micro, juce::Font::bold)));
            g.setColour (polytheme::dimText);
            g.drawText (caption, captionArea, juce::Justification::centredLeft, false);
        }
        if (referenceLine && reference >= 0.0f && reference <= 1.0f)
        {
            const float y = plot.getBottom() - reference * plot.getHeight();
            g.setColour (graphReferenceLineColour());
            g.drawHorizontalLine (juce::roundToInt (y), plot.getX(), plot.getRight());
        }

        // Live spectrum of the filtered voice behind the filter response curve.
        if (spectrumDisplay && animationEnabled && spectrumNonZero
            && ! spectrumLevels.empty())
        {
            juce::Graphics::ScopedSaveState saveState (g);
            juce::Path clipPath;
            clipPath.addRoundedRectangle (plot, 3.0f);
            g.reduceClipRegion (clipPath);

            juce::Path spectrumPath;
            const int pointCount = (int) spectrumLevels.size();
            for (int i = 0; i < pointCount; ++i)
            {
                const float x =
                    plot.getX()
                    + (float) i / (float) juce::jmax (1, pointCount - 1)
                          * plot.getWidth();
                const float y =
                    plot.getBottom()
                    - juce::jlimit (0.0f, 1.0f, spectrumLevels[(size_t) i])
                          * plot.getHeight();
                if (i == 0)
                    spectrumPath.startNewSubPath (x, y);
                else
                    spectrumPath.lineTo (x, y);
            }

            juce::Path spectrumFill (spectrumPath);
            spectrumFill.lineTo (plot.getBottomRight());
            spectrumFill.lineTo (plot.getBottomLeft());
            spectrumFill.closeSubPath();

            const auto ink = klangtheme::color::text::primaryWhite;
            juce::ColourGradient spectrumGradient (
                ink.withAlpha (0.12f), plot.getX(), plot.getY(),
                ink.withAlpha (0.02f), plot.getX(), plot.getBottom(), false);
            g.setGradientFill (spectrumGradient);
            g.fillPath (spectrumFill);

            g.setColour (ink.withAlpha (0.20f));
            g.strokePath (spectrumPath,
                          juce::PathStrokeType (0.8f, juce::PathStrokeType::curved,
                                                juce::PathStrokeType::rounded));
        }

        // KLANG-style cached curve paths: live animations repaint at 60 fps,
        // so only rebuild the geometry when points or the plot rectangle
        // changed instead of every frame.
        auto drawCurve = [&] (const std::vector<juce::Point<float>>& data,
                              juce::Colour colour, juce::Path& cachedPath,
                              bool& pathValid)
        {
            if (data.size() < 2)
                return;
            if (! pathValid)
            {
                cachedPath.clear();
                for (size_t i = 0; i < data.size(); ++i)
                {
                    const float nx = juce::jlimit (0.0f, 1.0f, data[i].x);
                    const float ny = juce::jlimit (0.0f, 1.0f, data[i].y);
                    const float x = plot.getX() + nx * plot.getWidth();
                    const float y = plot.getBottom() - ny * plot.getHeight();
                    if (i == 0)
                        cachedPath.startNewSubPath (x, y);
                    else
                        cachedPath.lineTo (x, y);
                }
                pathValid = true;
            }
            g.setColour (colour);
            g.strokePath (cachedPath,
                          juce::PathStrokeType (1.35f, juce::PathStrokeType::curved,
                                                juce::PathStrokeType::rounded));
        };

        // The open-decay comparison sits behind the white main curve.
        if (comparePoints.size() >= 2)
            drawCurve (comparePoints, compareColour, cachedComparePath,
                       comparePathValid);
        drawCurve (points, klangtheme::color::text::primaryWhite,
                   cachedCurvePath, curvePathValid);

        // Live AEG note playhead: one white dot at its current stage position
        // on the displayed envelope curve.
        if (animationEnabled && livePlayheadVisible)
        {
            constexpr float dotRadius = 2.4f;
            const float x = plot.getX() + livePlayheadX * plot.getWidth();
            const float y = plot.getBottom() - livePlayheadY * plot.getHeight();
            g.setColour (klangtheme::color::text::primaryWhite);
            g.fillEllipse (x - dotRadius, y - dotRadius, dotRadius * 2.0f,
                           dotRadius * 2.0f);
        }

        if (animationButtonVisible())
            schlaggraph::paintToggleButton (
                g, animationButtonBounds(),
                spectrumDisplay ? schlaggraph::ToggleIcon::Spectrum
                                : schlaggraph::ToggleIcon::Playhead,
                buttonHovered, animationEnabled);
    }

    void mouseEnter (const juce::MouseEvent& e) override
    {
        graphHovered = true;
        updatePointerHover (e.position);
        repaint();
    }

    void mouseMove (const juce::MouseEvent& e) override
    {
        graphHovered = true;
        updatePointerHover (e.position);
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        graphHovered = true;
        updatePointerHover (e.position);
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        graphHovered = true;
        updatePointerHover (e.position);

        if (iconModeEnabled && buttonHovered)
            toggleAnimation();
    }

    void mouseExit (const juce::MouseEvent&) override
    {
        graphHovered = false;
        buttonHovered = false;
        setMouseCursor (juce::MouseCursor::NormalCursor);
        repaint();
    }

    bool activateWithKey (const juce::KeyPress& key)
    {
        if (key.getKeyCode() != juce::KeyPress::returnKey
            && key.getKeyCode() != juce::KeyPress::spaceKey)
            return false;
        if (! iconModeEnabled)
            return true;
        toggleAnimation();
        return true;
    }

    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override
    {
        const bool spectrum = spectrumDisplay;
        return polyui::makeActionAccessibility(
            *this, juce::AccessibilityRole::toggleButton,
            [this] { if (iconModeEnabled) toggleAnimation(); },
            [spectrum] {
                return spectrum ? juce::String("Filter response graph")
                                : juce::String("Envelope graph");
            },
            [spectrum] {
                return spectrum
                           ? juce::String("Filter frequency response and live voice spectrum")
                           : juce::String("Amplitude envelope curve");
            },
            [this] {
                return animationEnabled ? juce::String("Animation on")
                                        : juce::String("Animation off");
            },
            true, [this] { return animationEnabled; });
    }

private:
    // Cream's generic hairline is close to the recessed well; graphs need a
    // clearly readable frame and reference line there as well.
    static juce::Colour graphFrameColour()
    {
        if (klangtheme::lightSurface())
            return klangtheme::color::text::primaryWhite.withAlpha (0.42f);
        return klangtheme::color::border::hairline;
    }

    static juce::Colour graphReferenceLineColour()
    {
        if (klangtheme::lightSurface())
            return klangtheme::color::text::primaryWhite.withAlpha (0.55f);
        return klangtheme::color::border::hairline;
    }

    void decaySpectrum()
    {
        bool changed = false;
        bool anyLeft = false;

        for (float& level : spectrumLevels)
        {
            const float old = level;
            level *= 0.90f;

            if (level < 0.004f)
                level = 0.0f;
            else
                anyLeft = true;

            if (std::abs (level - old) > 1.0e-4f)
                changed = true;
        }

        spectrumNonZero = anyLeft;

        if (changed)
            repaint();
    }

    juce::Rectangle<float> animationButtonBounds() const
    {
        return schlaggraph::toggleButtonBounds (getLocalBounds().toFloat());
    }

    bool animationButtonVisible() const noexcept
    {
        return iconModeEnabled && graphHovered;
    }

    void updatePointerHover (juce::Point<float> position)
    {
        const bool overButton =
            animationButtonVisible() && animationButtonBounds().contains (position);

        if (buttonHovered != overButton)
        {
            buttonHovered = overButton;
            repaint();
        }

        setMouseCursor (overButton ? juce::MouseCursor::PointingHandCursor
                                   : juce::MouseCursor::NormalCursor);
    }

    void toggleAnimation()
    {
        setAnimationEnabled (! animationEnabled);
        if (onAnimationToggled != nullptr)
            onAnimationToggled (animationEnabled);
    }

    std::vector<juce::Point<float>> points;
    std::vector<juce::Point<float>> comparePoints;
    juce::Path cachedCurvePath;
    juce::Path cachedComparePath;
    bool curvePathValid = false;
    bool comparePathValid = false;
    juce::Colour compareColour = klangtheme::color::accent::red;
    bool referenceLine = false;
    bool spectrumDisplay = false;
    float reference = -1.0f;
    juce::String caption;

    bool animationEnabled = false;
    bool iconModeEnabled = false;
    bool graphHovered = false;
    bool buttonHovered = false;

    bool livePlayheadVisible = false;
    float livePlayheadX = 0.0f;
    float livePlayheadY = 0.0f;

    struct SpectrumState
    {
        std::unique_ptr<juce::dsp::FFT> fft;
        std::array<float, kSpectrumFftSize> window {};
        std::array<float, kSpectrumFftSize> samples {};
        std::array<float, kSpectrumFftSize * 2> scratch {};
    };

    std::unique_ptr<SpectrumState> spectrum;
    std::vector<float> spectrumLevels;
    bool spectrumNonZero = false;
    std::uint64_t lastSpectrumRevision =
        std::numeric_limits<std::uint64_t>::max();
};

// ---------------------------------------------------------------------------
// PRE / POST / LFO selector on the scope title line.
class ScopeModeSwitch : public juce::Component
{
public:
    std::function<void (int)> onModeChanged;

    explicit ScopeModeSwitch (int initialMode = 0) : mode (juce::jlimit (0, 2, initialMode))
    {
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
        setTitle("Scope mode");
        setDescription("Scope signal source: PRE, POST or LFO");
    }

    void setMode (int newMode)
    {
        newMode = juce::jlimit (0, 2, newMode);
        if (mode == newMode)
            return;
        mode = newMode;
        repaint();
    }

    int getMode() const noexcept { return mode; }

    // Left edge of the first label ("PRE") in local coordinates, using the
    // bold font so the title rule keeps at least the standard gap while PRE is
    // active. Shared with ScopeSection's title-line placement.
    int firstLabelLeft() const
    {
        static const juce::StringArray labels { "PRE", "POST", "LFO" };
        const auto boldFont = juce::Font(
            klangfont::options (designtokens::typography::small, juce::Font::bold));
        const int cellWidth = juce::jmax (1, getWidth() / labels.size());
        const float textWidth =
            juce::GlyphArrangement::getStringWidth (boldFont, labels[0]);
        return juce::roundToInt ((float) (cellWidth - 2) - textWidth);
    }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds();
        static const juce::StringArray labels { "PRE", "POST", "LFO" };
        const auto normalFont =
            juce::Font (klangfont::options (designtokens::typography::small));
        const auto boldFont =
            juce::Font (klangfont::options (designtokens::typography::small,
                                            juce::Font::bold));
        const int cellWidth = juce::jmax (1, r.getWidth() / labels.size());
        for (int i = 0; i < labels.size(); ++i)
        {
            const int x0 = r.getX() + i * cellWidth;
            const int x1 = i == labels.size() - 1 ? r.getRight()
                                                  : r.getX() + (i + 1) * cellWidth;
            const juce::Rectangle<int> area (x0, r.getY(), x1 - x0, r.getHeight());
            const bool active = i == mode;
            const auto& font = active ? boldFont : normalFont;
            const auto textArea = area.withTrimmedRight (2);
            g.setFont (font);
            g.setColour (active ? polytheme::accent
                                : polytheme::roles::accentMuted());
            g.drawText (labels[i], textArea, juce::Justification::centredRight, false);
        }
    }

    void mouseDown (const juce::MouseEvent&) override { cycleMode(); }

    void cycleMode()
    {
        // Clicking the PRE / POST / LFO line cycles through all three states.
        mode = (mode + 1) % 3;
        repaint();
        if (onModeChanged != nullptr)
            onModeChanged (mode);
    }

    static juce::String modeName (int index)
    {
        static const char* labels[3] = { "PRE", "POST", "LFO" };
        return labels[juce::jlimit (0, 2, index)];
    }

    bool activateWithKey (const juce::KeyPress& key)
    {
        if (key.getKeyCode() != juce::KeyPress::returnKey
            && key.getKeyCode() != juce::KeyPress::spaceKey)
            return false;
        cycleMode();
        return true;
    }

    bool arrowStep (int delta)
    {
        if (delta == 0)
            return false;
        mode = (mode + (delta > 0 ? 1 : 2)) % 3;
        repaint();
        if (onModeChanged != nullptr)
            onModeChanged (mode);
        return true;
    }

    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override
    {
        return polyui::makeActionAccessibility(
            *this, juce::AccessibilityRole::comboBox,
            [this] { cycleMode(); },
            [] { return juce::String("Scope mode"); },
            [] { return juce::String("Scope signal source: PRE, POST or LFO"); },
            [this] { return modeName (mode); },
            false);
    }

private:
    int mode = 0;
};

// VBlank pacing: keep scope frames aligned to the display refresh and cap at
// ~60 fps on high-refresh displays (120/144/240 Hz).
struct ScopeVBlankPacer
{
    double vblankPeriodMs = 0.0;
    int skip = 1;
    int phase = 0;

    bool shouldPaint (double deltaMs) noexcept
    {
        if (! (deltaMs > 0.5 && deltaMs < 50.0))
            return false;
        vblankPeriodMs = vblankPeriodMs <= 0.0
                             ? deltaMs
                             : vblankPeriodMs + (deltaMs - vblankPeriodMs) * 0.05;
        const int newSkip = juce::jmax (
            1, (int) std::floor ((1000.0 / 60.0) / vblankPeriodMs + 0.25 + 1.0e-9));
        if (newSkip != skip)
        {
            skip = newSkip;
            phase = 0;
        }
        if (++phase < skip)
            return false;
        phase = 0;
        return true;
    }
};

// ---------------------------------------------------------------------------
// Live scope trace. Reads the audio-thread ring buffer through the controller;
// in mock mode (controller == nullptr) it paints a deterministic demo decay.
class ScopeWaveform : public juce::Component, private juce::Timer
{
public:
    explicit ScopeWaveform (SchlagController* controllerIn)
        : controller (controllerIn),
          vblankAttachment (this, [this] { handleVBlank(); })
    {
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
        setTitle("Scope waveform");
        setDescription("Live scope trace; press to cycle PRE, POST and LFO");
        if (controller != nullptr)
            startTimerHz (60);
    }

    ~ScopeWaveform() override { stopTimer(); }

    std::function<void()> onCycleMode;

    void setSelection (int newVoice, int newMode)
    {
        newVoice = juce::jlimit (0, 5, newVoice);
        newMode = juce::jlimit (0, 2, newMode);
        if (voice == newVoice && mode == newMode)
            return;
        voice = newVoice;
        mode = newMode;
        lastRevision = std::numeric_limits<std::uint64_t>::max();
        lastSource = -2;
        repaint();
    }

    void mouseDown (const juce::MouseEvent&) override { cycleMode(); }

    void cycleMode()
    {
        if (onCycleMode != nullptr)
            onCycleMode();
    }

    bool activateWithKey (const juce::KeyPress& key)
    {
        if (key.getKeyCode() != juce::KeyPress::returnKey
            && key.getKeyCode() != juce::KeyPress::spaceKey)
            return false;
        cycleMode();
        return true;
    }

    bool arrowStep (int delta)
    {
        if (delta == 0)
            return false;
        cycleMode();
        return true;
    }

    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override
    {
        return polyui::makeActionAccessibility(
            *this, juce::AccessibilityRole::button,
            [this] { cycleMode(); },
            [] { return juce::String("Scope waveform"); },
            [] { return juce::String("Live scope trace; press to cycle PRE, POST and LFO"); },
            [this] {
                static const char* labels[3] = { "PRE", "POST", "LFO" };
                return juce::String(labels[juce::jlimit (0, 2, mode)]);
            },
            false);
    }

    void paint (juce::Graphics& g) override
    {
        const auto bounds = getLocalBounds().toFloat();
        if (bounds.getWidth() <= 2.0f || bounds.getHeight() <= 2.0f)
            return;

        const float radius = klangtheme::geometry::radiusScope;
        g.setColour (klangtheme::color::scope::bg);
        g.fillRoundedRectangle (bounds, radius);
        g.setColour (klangtheme::color::border::hairline);
        g.drawRoundedRectangle (bounds.reduced (0.5f), radius,
                                klangtheme::geometry::strokeHairline);

        const auto plot = bounds.reduced (4.0f, 3.0f);
        const float centreY = plot.getCentreY();
        g.setColour (klangtheme::color::scope::gridZero);
        g.drawHorizontalLine (juce::roundToInt (centreY), plot.getX(), plot.getRight());

        juce::Path path;
        if (controller == nullptr)
        {
            // Mockup mode: pleasant deterministic decaying waveform.
            const int points = juce::jmax (2, (int) plot.getWidth());
            for (int i = 0; i < points; ++i)
            {
                const float t = (float) i / (float) (points - 1);
                const float envelope = std::exp (-3.2f * t);
                const float v = envelope * std::sin (t * 6.2831853f * 4.5f);
                const float x = plot.getX() + t * plot.getWidth();
                const float y = centreY - v * plot.getHeight() * 0.42f;
                if (i == 0)
                    path.startNewSubPath (x, y);
                else
                    path.lineTo (x, y);
            }
            g.setColour (klangtheme::color::scope::trace);
            g.strokePath (path, juce::PathStrokeType (1.2f,
                                                      juce::PathStrokeType::curved,
                                                      juce::PathStrokeType::rounded));
            return;
        }

        const int expectedSource = mode * 6 + voice;
        if (controller->getScopeSource() != expectedSource)
            return;

        const bool lfoMode = mode == 2;
        const int window = lfoMode ? 512 : 2048;
        const int readCount = lfoMode ? window : window + 1024;
        const int count = controller->readScopeSamples (buffer.data(), readCount);
        if (count < 16)
            return;

        if (lfoMode)
        {
            const int span = juce::jmin (window, count);
            const int start = count - span;
            const float insetY = plot.getHeight() * 0.08f;
            const float gain = (plot.getHeight() * 0.5f - insetY);
            for (int i = 0; i < span; ++i)
            {
                const float v = juce::jlimit (0.0f, 1.0f, buffer[(size_t) (start + i)]);
                const float x = plot.getX()
                                + (float) i / (float) juce::jmax (1, span - 1)
                                      * plot.getWidth();
                const float y = centreY - (v * 2.0f - 1.0f) * gain;
                if (i == 0)
                    path.startNewSubPath (x, y);
                else
                    path.lineTo (x, y);
            }
        }
        else
        {
            double mean = 0.0;
            for (int i = 0; i < count; ++i)
                mean += buffer[(size_t) i];
            mean /= (double) count;
            float peak = 0.0f;
            for (int i = 0; i < count; ++i)
            {
                const float v = buffer[(size_t) i] - (float) mean;
                buffer[(size_t) i] = v;
                peak = juce::jmax (peak, std::abs (v));
            }
            if (peak < 1.0e-4f)
                return;

            int start = 0;
            const int span = juce::jmin (window, count);
            if (count > span)
            {
                const float threshold = peak * 0.15f;
                start = count - span;
                for (int i = count - span; i > 0; --i)
                {
                    if (buffer[(size_t) (i - 1)] < -threshold
                        && buffer[(size_t) i] > threshold)
                    {
                        start = i;
                        break;
                    }
                }
                start = juce::jmin (start, count - span);
            }
            const float gain = plot.getHeight() * 0.45f / peak;
            const float insetY = plot.getHeight() * 0.05f;
            for (int i = 0; i < span; ++i)
            {
                float v = buffer[(size_t) (start + i)] * gain;
                v = juce::jlimit (-(plot.getHeight() * 0.5f - insetY),
                                  plot.getHeight() * 0.5f - insetY, v);
                const float x = plot.getX()
                                + (float) i / (float) juce::jmax (1, span - 1)
                                      * plot.getWidth();
                const float y = centreY - v;
                if (i == 0)
                    path.startNewSubPath (x, y);
                else
                    path.lineTo (x, y);
            }
        }

        g.setColour (klangtheme::color::scope::trace);
        g.strokePath (path, juce::PathStrokeType (1.2f, juce::PathStrokeType::curved,
                                                  juce::PathStrokeType::rounded));
    }

private:
    void repaintIfNewData()
    {
        if (controller == nullptr || ! isShowing())
            return;
        const auto revision = controller->getScopeRevision();
        const int source = controller->getScopeSource();
        if (revision != lastRevision || source != lastSource)
        {
            lastRevision = revision;
            lastSource = source;
            repaint();
        }
    }

    void handleVBlank()
    {
        if (controller == nullptr)
            return;
        const double now = juce::Time::getMillisecondCounterHiRes();
        const double delta = lastVBlankMs > 0.0 ? now - lastVBlankMs : 0.0;
        lastVBlankMs = now;
        vblankSeen = true;
        if (! pacer.shouldPaint (delta))
            return;
        repaintIfNewData();
    }

    void timerCallback() override
    {
        if (controller == nullptr || ! isShowing())
            return;
        const double now = juce::Time::getMillisecondCounterHiRes();
        // While display VBlank callbacks are running, only use the timer as a
        // 2 Hz watchdog so it does not fight the display refresh.
        if (vblankSeen && now - lastVBlankMs < 150.0)
            return;
        if (now - lastFallbackPaintMs < 15.0)
            return;
        lastFallbackPaintMs = now;
        repaintIfNewData();
    }

    SchlagController* controller = nullptr;
    juce::VBlankAttachment vblankAttachment;
    ScopeVBlankPacer pacer;
    bool vblankSeen = false;
    double lastVBlankMs = 0.0;
    double lastFallbackPaintMs = 0.0;
    int voice = 0;
    int mode = 0;
    std::uint64_t lastRevision = std::numeric_limits<std::uint64_t>::max();
    int lastSource = -2;
    std::array<float, 4096> buffer {};
};

// ---------------------------------------------------------------------------
// Framed SCOPE section: card frame + title-line mode switch + waveform.
class ScopeSection : public polyui::MacroSixSectionFrame
{
public:
    explicit ScopeSection (SchlagController* controllerIn)
        : MacroSixSectionFrame ("SCOPE"),
          controller (controllerIn),
          modeSwitch (0),
          waveform (controllerIn)
    {
        // The frame itself is passive, but the mode switch and waveform must
        // receive clicks.
        setInterceptsMouseClicks (false, true);
        setTitleLineRightInset (108);
        modeSwitch.onModeChanged = [this] (int newMode) { setMode (newMode); };
        waveform.onCycleMode = [this] { setMode ((mode + 1) % 3); };
        addAndMakeVisible (modeSwitch);
        addAndMakeVisible (waveform);
    }

    int getMode() const noexcept { return mode; }
    bool isLfoModeActive() const noexcept { return mode == 2 && isVisible(); }

    void setVoice (int newVoice)
    {
        voice = juce::jlimit (0, 5, newVoice);
        waveform.setSelection (voice, mode);
        if (controller != nullptr)
            controller->setScopeSelection (voice, mode);
    }

    void setMode (int newMode)
    {
        newMode = juce::jlimit (0, 2, newMode);
        if (mode == newMode)
            return;
        mode = newMode;
        modeSwitch.setMode (mode);
        waveform.setSelection (voice, mode);
        if (controller != nullptr)
            controller->setScopeSelection (voice, mode);
        repaint();
    }

    void resized() override
    {
        const int switchWidth = juce::jmin (96, getWidth());
        modeSwitch.setBounds (getWidth() - 108, designtokens::titleInsetY,
                              switchWidth, designtokens::titleTextHeight);
        // End the title rule one title inset before PRE, matching the left
        // inset between the card border and the SCOPE title.
        const int preLeft = modeSwitch.getX() + modeSwitch.firstLabelLeft();
        setTitleLineRightInset (juce::jmax (0, getWidth() - preLeft));
        waveform.setBounds (designtokens::sectionInsetX, designtokens::contentTop,
                            getWidth() - 2 * designtokens::sectionInsetX,
                            getHeight() - designtokens::contentTop
                                - designtokens::contentBottom);
    }

    void paintOverChildren (juce::Graphics&) override {}

private:
    SchlagController* controller = nullptr;
    int voice = 0;
    int mode = 0;
    ScopeModeSwitch modeSwitch;
    ScopeWaveform waveform;
};

} // namespace schlagui
