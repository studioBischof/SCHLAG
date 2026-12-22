#pragma once

// Header-only graph widgets for the voice page:
//  - CurvePlot: white line for the AEG envelope and filter frequency response
//  - ScopeSection: framed SCOPE card with PRE/POST/LFO switch and live trace
// Kept header-only so the explicit source lists in CMakeLists.txt stay untouched.

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <functional>
#include <limits>
#include <vector>

#include "DesignTokens.h"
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
// normalised 0..1 with 0 at the bottom and 1 at the top.
class CurvePlot : public juce::Component
{
public:
    explicit CurvePlot (bool showReferenceLine = false)
        : referenceLine (showReferenceLine)
    {
        setInterceptsMouseClicks (false, false);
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
        repaint();
    }

    // Non-uniform points with x/y normalised 0..1 (used for the log-time AEG
    // polyline including explicit repeat-cycle samples).
    void setPoints (std::vector<juce::Point<float>> normalizedPoints)
    {
        if (points == normalizedPoints)
            return;
        points = std::move (normalizedPoints);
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
        repaint();
    }

    void clearCompareCurve()
    {
        if (comparePoints.empty())
            return;
        comparePoints.clear();
        repaint();
    }

    bool hasCompareCurve() const noexcept { return ! comparePoints.empty(); }

    void paint (juce::Graphics& g) override
    {
        const auto bounds = getLocalBounds().toFloat();
        if (bounds.getWidth() <= 1.0f || bounds.getHeight() <= 1.0f)
            return;

        const float radius = klangtheme::geometry::radiusControl;
        g.setColour (klangtheme::color::surface::controlWell);
        g.fillRoundedRectangle (bounds, radius);
        g.setColour (klangtheme::color::border::hairline);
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
            g.setColour (klangtheme::color::border::hairline);
            g.drawHorizontalLine (juce::roundToInt (y), plot.getX(), plot.getRight());
        }

        auto drawCurve = [&] (const std::vector<juce::Point<float>>& data, juce::Colour colour)
        {
            if (data.size() < 2)
                return;
            juce::Path path;
            for (size_t i = 0; i < data.size(); ++i)
            {
                const float nx = juce::jlimit (0.0f, 1.0f, data[i].x);
                const float ny = juce::jlimit (0.0f, 1.0f, data[i].y);
                const float x = plot.getX() + nx * plot.getWidth();
                const float y = plot.getBottom() - ny * plot.getHeight();
                if (i == 0)
                    path.startNewSubPath (x, y);
                else
                    path.lineTo (x, y);
            }
            g.setColour (colour);
            g.strokePath (path, juce::PathStrokeType (1.35f, juce::PathStrokeType::curved,
                                                      juce::PathStrokeType::rounded));
        };

        // The open-decay comparison sits behind the white main curve.
        if (comparePoints.size() >= 2)
            drawCurve (comparePoints, compareColour);
        drawCurve (points, klangtheme::color::text::primaryWhite);
    }

private:
    std::vector<juce::Point<float>> points;
    std::vector<juce::Point<float>> comparePoints;
    juce::Colour compareColour = klangtheme::color::accent::red;
    bool referenceLine = false;
    float reference = -1.0f;
    juce::String caption;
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
            if (active)
            {
                const float width =
                    juce::GlyphArrangement::getStringWidth (font, labels[i]);
                g.fillRect (juce::Rectangle<float> (
                    (float) textArea.getRight() - width,
                    (float) area.getBottom() - 2.0f, width, 2.0f));
            }
        }
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        const int clicked = juce::jlimit (
            0, 2, e.getPosition().x * 3 / juce::jmax (1, getWidth()));
        if (clicked != mode)
        {
            mode = clicked;
            repaint();
            if (onModeChanged != nullptr)
                onModeChanged (mode);
        }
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

    void mouseDown (const juce::MouseEvent&) override
    {
        if (onCycleMode != nullptr)
            onCycleMode();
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
