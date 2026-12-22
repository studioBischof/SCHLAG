#include "SchlagEditorComponent.h"

#include <algorithm>
#include <cmath>

#include "BrowserPopup.h"
#include "SchlagController.h"
#include "SchlagData.h"
#include "SchlagGraphWidgets.h"
#include "SchlagLogo.h"
#include "model/Morph.h"
#include "model/PresetManager.h"
#include "model/Routing.h"
#include "model/VisualCurves.h"
#include "ui/ExplanationTooltip.h"
#include "ui/PresetDialog.h"

using namespace juce;
using namespace klangtheme;
using namespace polyui;
using namespace schlagui;

namespace
{
// Voice-mixer faders: longer than the original 128 px now that the LED row
// below them is gone. The card stays at its original height so the 16 px gap
// to the MIX card above is kept.
constexpr int kMixerFaderH = 140;

// The KLANG vertical fader draws its groove inside the component from
// 12.5 px (thumb radius 8 + cap inset 4.5) to height - 12.5 px. The level
// meter line uses the same span so both end on the same line.
constexpr int kMixerMeterTop = 12;
constexpr int kMixerMeterH = kMixerFaderH - 25;

// Voice-page graph geometry: curve panel above AEG/FILTER knobs, SCOPE card
// below CLICK in the first column.
constexpr int kCurveHeight = 60;
constexpr int kCurveGap = 8;
constexpr int kCurveOffset = kCurveHeight + kCurveGap;
constexpr int kScopeHeight = 140;

// The VOICE MIXER faders are the kit's per-voice Volume parameters
// (p88..p93: Drum 1-3, Snare, Cymbal, Hihat).
constexpr int kMixerVolumeParam[6] = { 88, 89, 90, 91, 92, 93 };

const MockParamDef* findParamDef(int index)
{
    static const std::array<const MockParamDef*, 256> table = []
    {
        std::array<const MockParamDef*, 256> t {};
        for (const auto& p : mockParams())
            if (p.index >= 0 && p.index < (int) t.size())
                t[(size_t) p.index] = &p;
        return t;
    }();
    return index >= 0 && index < (int) table.size() ? table[(size_t) index] : nullptr;
}

const String& paramIdForIndex(int index)
{
    static const std::array<String, 256> ids = []
    {
        std::array<String, 256> t;
        for (int i = 0; i < (int) t.size(); ++i)
            t[(size_t) i] = "p" + String (i);
        return t;
    }();
    jassert (index >= 0 && index < (int) ids.size());
    return ids[(size_t) jlimit (0, (int) ids.size() - 1, index)];
}

// First juce::Slider in a component subtree (MacroSixKnob hosts a MacroSixSlider).
Slider* findSliderIn(Component& root)
{
    for (auto* child : root.getChildren())
    {
        if (auto* slider = dynamic_cast<Slider*>(child))
            return slider;
        if (auto* nested = findSliderIn(*child))
            return nested;
    }
    return nullptr;
}
} // namespace

// ---------------------------------------------------------------------------
// Small painted helpers
// ---------------------------------------------------------------------------
void HeaderMeter::setLevel (float newLevel)
{
    newLevel = juce::jlimit (0.0f, 1.0f, newLevel);
    if (std::abs (newLevel - level) < 0.002f)
        return;
    level = newLevel;
    repaint();
}

void HeaderMeter::paint (Graphics& g)
{
    // Same recessed bar as KLANG's V05 header meter: rectangular with softly
    // rounded corners (14 x 28, radius 4) and a clipped level fill.
    const auto r = getLocalBounds().toFloat();
    const auto frame = r.reduced (0.5f);
    g.setColour (color::surface::controlWell);
    g.fillRoundedRectangle (r, geometry::radiusControl);
    g.setColour (color::border::hairline);
    g.drawRoundedRectangle (frame, geometry::radiusControl, geometry::strokeHairline);

    const auto inner = r.reduced (2.0f);
    if (inner.getWidth() <= 0.0f || inner.getHeight() <= 0.0f)
        return;

    const float fillH = inner.getHeight() * juce::jlimit (0.0f, 1.0f, level);
    if (fillH > 0.5f)
    {
        Graphics::ScopedSaveState ss (g);
        Path clip;
        clip.addRoundedRectangle (inner, geometry::radiusControl * 0.5f);
        g.reduceClipRegion (clip);
        g.setColour (color::indicator::ink);
        g.fillRect (inner.withTop (inner.getBottom() - fillH));
    }
}

VoiceLevelMeter::VoiceLevelMeter() { startTimerHz(20); }
VoiceLevelMeter::~VoiceLevelMeter() { stopTimer(); }

void VoiceLevelMeter::setLevel(float newLevel)
{
    newLevel = juce::jlimit(0.0f, 1.0f, newLevel);
    if (std::abs(newLevel - level) < 0.002f)
        return;
    level = newLevel;
    repaint();
}

void VoiceLevelMeter::setSource(SchlagController* controller, int voiceIndex)
{
    source = controller;
    sourceVoice = voiceIndex;
    if (source != nullptr)
    {
        level = 0.0f;
        repaint();
    }
}

void VoiceLevelMeter::paint(Graphics& g)
{
    const auto r = getLocalBounds().toFloat();
    const float radius = r.getWidth() * 0.5f;

    // Rail behind the level.
    g.setColour(color::text::mutedGray.withAlpha(0.38f));
    g.fillRoundedRectangle(r, radius);

    // Level fills from the bottom up.
    const float h = r.getHeight() * juce::jlimit(0.0f, 1.0f, level);
    if (h >= 1.0f)
    {
        const float fillH = juce::jmax(1.0f, h);
        g.setColour(color::indicator::ink);
        g.fillRoundedRectangle(r.withTop(r.getBottom() - fillH),
                               juce::jmin(radius, fillH * 0.5f));
    }
}

void VoiceLevelMeter::timerCallback()
{
    if (source == nullptr)
        return;

    // Fast attack on the engine's held voice peak; the controller already
    // peak-holds short hits, the release here also lets the meter fall when
    // the host stops processing audio.
    const float target = juce::jlimit(0.0f, 1.0f, source->getVoiceLevel(sourceVoice));
    float newLevel;
    if (target > level)
        newLevel = target;
    else
        newLevel = juce::jmax(target, level * 0.85f);
    if (newLevel < 0.002f)
        newLevel = 0.0f;

    if (std::abs(newLevel - level) >= 0.002f)
    {
        level = newLevel;
        repaint();
    }
}

MixerCurveOverlay::MixerCurveOverlay(AudioProcessorValueTreeState& state)
    : apvts(state)
{
}

void MixerCurveOverlay::mouseDown(const MouseEvent& e)
{
    lastIndex = -1;
    apply(e);
}

void MixerCurveOverlay::mouseDrag(const MouseEvent& e) { apply(e); }
void MixerCurveOverlay::mouseUp(const MouseEvent&) { lastIndex = -1; }

void MixerCurveOverlay::setFader(int index, float y)
{
    // The drawn fader track spans 12.5 px .. height - 12.5 px (see layoutMixer).
    const float topY = 12.5f;
    const float bottomY = (float) getHeight() - 12.5f;
    const float norm = juce::jlimit(
        0.0f, 1.0f, (bottomY - y) / (bottomY - topY));

    if (auto* p = apvts.getParameter(
            "p" + String(kMixerVolumeParam[juce::jlimit(0, 5, index)])))
        p->setValueNotifyingHost(norm);
}

void MixerCurveOverlay::apply(const MouseEvent& e)
{
    // Fader centres sit at 12 + i * 34 inside the overlay.
    const int index = juce::jlimit(
        0, 5, juce::roundToInt(((float) e.x - 12.0f) / 34.0f));

    if (lastIndex < 0)
    {
        setFader(index, (float) e.y);
        lastIndex = index;
        return;
    }

    if (index != lastIndex)
    {
        const int a = juce::jmin(lastIndex, index);
        const int b = juce::jmax(lastIndex, index);
        for (int i = a; i <= b; ++i)
            setFader(i, (float) e.y);
    }
    else
    {
        setFader(index, (float) e.y);
    }
    lastIndex = index;
}

LabeledToggle::LabeledToggle(AudioProcessorValueTreeState& state,
                             const String& paramIdIn, const String& labelText)
    : paramId(paramIdIn)
{
    label.setText(labelText.toUpperCase(), dontSendNotification);
    styleCaptionLabel(label);
    label.setJustificationType(Justification::centredLeft);
    addAndMakeVisible(label);

    toggle = std::make_unique<MacroSixToggle>(state, paramId, "");
    toggle->setLabelVisible(false);
    addAndMakeVisible(*toggle);

    StringArray choiceNames;
    if (auto* choice = dynamic_cast<AudioParameterChoice*>(state.getParameter(paramId)))
        choiceNames = choice->choices;
    overlay = std::make_unique<DisplayOverlay>(choiceNames);
    addAndMakeVisible(*overlay);
    overlay->setVisible(false);

    // Track the APVTS base value so the overlay only shows an active override
    // when it differs from the parameter's own state.
    if (auto* param = state.getParameter(paramId))
    {
        baseAttachment = std::make_unique<ParameterAttachment>(
            *param,
            [this] (float v)
            {
                baseIndex = roundToInt(v);
                overlay->setDisplayIndex(displayIndex);
                overlay->setVisible(displayIndex >= 0 && displayIndex != baseIndex);
            },
            nullptr);
        baseAttachment->sendInitialUpdate();
    }
}

void LabeledToggle::resized()
{
    auto r = getLocalBounds();
    label.setBounds(r.removeFromTop(designtokens::choiceLabelHeight));
    toggle->setBounds(r.removeFromTop(designtokens::choiceBoxHeight));
    if (overlay != nullptr)
        overlay->setBounds(toggle->getBounds());
}

void LabeledToggle::setDisplayIndex(int index)
{
    displayIndex = index;
    if (overlay != nullptr)
    {
        overlay->setDisplayIndex(index);
        overlay->setVisible(index >= 0 && index != baseIndex);
    }
}

LabeledToggle::DisplayOverlay::DisplayOverlay(StringArray choiceNames)
    : names(std::move(choiceNames))
{
    setInterceptsMouseClicks(false, false);
    setVisible(false);
}

void LabeledToggle::DisplayOverlay::setDisplayIndex(int index)
{
    if (displayIndex == index)
        return;
    displayIndex = index;
    repaint();
}

// Same V05 toggle look as MacroSixToggle (new theme), driven by the morph
// preview index instead of the underlying toggle's current state.
void LabeledToggle::DisplayOverlay::paint(Graphics& g)
{
    if (displayIndex < 0 || names.size() < 2)
        return;

    const auto r = getLocalBounds().toFloat();
    if (r.getWidth() <= 1.0f || r.getHeight() <= 1.0f)
        return;

    const bool second = displayIndex > 0;
    const auto toggleHeight =
        jmin(designtokens::typography::toggleMax,
             (float) getHeight() * designtokens::typography::heightRatio);
    const auto normalFont = Font(klangfont::options(toggleHeight));
    const auto boldFont = Font(klangfont::options(toggleHeight, Font::bold));

    {
        Graphics::ScopedSaveState ss(g);
        Path clip;
        clip.addRoundedRectangle(r, geometry::radiusControl);
        g.reduceClipRegion(clip);

        g.setColour(buttonFill());
        g.fillRect(r);

        const float cellW = r.getWidth() * 0.5f;
        for (int i = 0; i < 2; ++i)
        {
            const auto cell = Rectangle<float>(
                r.getX() + (float) i * cellW, r.getY(), cellW, r.getHeight());
            const bool active = (i == 1) == second;

            if (active)
            {
                g.setColour(buttonActiveFill());
                g.fillRect(cell);
                g.setColour(segmented::activeBorder);
                g.drawRect(cell.reduced(0.5f), geometry::strokeHairline);
                g.setColour(color::border::bevelTop);
                g.drawHorizontalLine((int) std::round(cell.getY()) + 1,
                                     cell.getX() + 1.0f,
                                     cell.getRight() - 1.0f);
            }

            if (i > 0)
            {
                g.setColour(color::border::hairline);
                g.drawVerticalLine((int) std::round(cell.getX()),
                                   r.getY(), r.getBottom());
            }

            g.setFont(active ? boldFont : normalFont);
            g.setColour(active ? segmented::activeText
                               : segmented::inactiveText);
            g.drawFittedText(names[i], cell.toNearestInt(),
                             Justification::centred, 1, 0.8f);
        }

        g.setColour(color::border::hairline);
        g.drawRoundedRectangle(r.reduced(0.5f), geometry::radiusControl,
                               geometry::strokeHairline);
    }
}

ClickableSectionFrame::ClickableSectionFrame(const String& titleText)
    : MacroSixSectionFrame(titleText) {}

void ClickableSectionFrame::setTitleClickable(bool shouldBeClickable)
{
    titleClickable = shouldBeClickable;
    setInterceptsMouseClicks(shouldBeClickable, true);
    setMouseCursor(shouldBeClickable ? MouseCursor::PointingHandCursor
                                     : MouseCursor::NormalCursor);
}

void ClickableSectionFrame::setDualTitle(const String& left,
                                         const String& right, bool openActive)
{
    dualTitle = true;
    leftTitle = left;
    rightTitle = right;
    rightActive = openActive;
    repaint();
}

void ClickableSectionFrame::clearDualTitle()
{
    dualTitle = false;
    showSubTitles = false;
    repaint();
}

void ClickableSectionFrame::mouseDown(const MouseEvent& e)
{
    if (! titleClickable || e.y >= designtokens::contentTop || ! onStateClick)
        return;
    if (! dualTitle)
        return;

    // Design rule for dual-title toggles: a click on the left title selects the
    // left state, a click on the right title the right state, and a click on
    // the rule between the two titles toggles to the other state.
    const auto titleFont = klangSectionTitleFont();
    const float inset = (float) designtokens::titleInsetX;
    const float leftW =
        (float) GlyphArrangement::getStringWidth(titleFont, leftTitle);
    const float rightW =
        (float) GlyphArrangement::getStringWidth(titleFont, rightTitle);
    const float x = (float) e.x;

    if (x <= inset + leftW)
        onStateClick(false);
    else if (x >= (float) getWidth() - inset - rightW)
        onStateClick(true);
    else
        onStateClick(! rightActive);
}

void ClickableSectionFrame::paint(Graphics& g)
{
    if (! dualTitle)
    {
        MacroSixSectionFrame::paint(g);
        return;
    }

    const auto rf = getLocalBounds().toFloat();
    const bool newTheme = editorUsesNewTheme();
    if (newTheme)
    {
        g.setColour(klangtheme::color::surface::panel);
        g.fillRoundedRectangle(rf, klangtheme::geometry::radiusPanel);
        g.setColour(klangtheme::color::border::hairline);
        g.drawRoundedRectangle(rf.reduced(0.5f),
                               klangtheme::geometry::radiusPanel,
                               klangtheme::geometry::strokeHairline);
    }
    else
    {
        g.setColour(klangtheme::color::border::hairline);
        g.drawRect(getLocalBounds(), 1);
    }

    const auto titleFont = klangSectionTitleFont();
    const auto activeColour =
        newTheme ? klangtheme::color::text::primaryWhite
                 : klangtheme::color::accent::red;
    const auto inactiveColour = klangtheme::color::text::mutedGray;
    const int inset = designtokens::titleInsetX;
    const int titleY = designtokens::titleInsetY;
    const int titleH = designtokens::titleTextHeight;

    g.setFont(titleFont);
    g.setColour(rightActive ? inactiveColour : activeColour);
    g.drawText(leftTitle, inset, titleY, getWidth() / 2 - inset, titleH,
               Justification::centredLeft, false);
    g.setColour(rightActive ? activeColour : inactiveColour);
    g.drawText(rightTitle, getWidth() / 2, titleY,
               getWidth() / 2 - inset, titleH,
               Justification::centredRight, false);

    const float leftW = GlyphArrangement::getStringWidth(titleFont, leftTitle);
    const float rightW =
        GlyphArrangement::getStringWidth(titleFont, rightTitle);
    const float lineStart = (float) inset + leftW
                            + (float) designtokens::titleRuleTextGap;
    const float lineEnd = (float) getWidth() - (float) inset - rightW
                          - (float) designtokens::titleRuleTextGap;
    if (lineEnd > lineStart)
    {
        g.setColour(klangtheme::color::border::hairline);
        g.drawHorizontalLine(designtokens::titleRuleY, lineStart, lineEnd);
    }

    if (showSubTitles)
    {
        const int halfW = (getWidth() - 2 * inset
                           - designtokens::columnGap) / 2;
        g.setFont(Font(klangfont::options(9.0f, Font::bold)));
        g.setColour(activeColour);
        g.drawText("OSC", inset, 30, halfW, 12,
                   Justification::centredLeft, false);
        g.drawText("AEG", inset + halfW + designtokens::columnGap, 30,
                   halfW, 12, Justification::centredLeft, false);
    }
}

// ---------------------------------------------------------------------------
// Voice page tab with signal highlight
// ---------------------------------------------------------------------------
VoiceTabButton::VoiceTabButton(const String& text) : MacroSixPushButton(text) {}

void VoiceTabButton::setSignalLevel(float newLevel)
{
    newLevel = jlimit(0.0f, 1.0f, newLevel);
    if (std::abs(newLevel - signalLevel) < 0.01f)
        return;
    signalLevel = newLevel;
    repaint();
}

void VoiceTabButton::setMidiSoloHighlight(bool shouldHighlight)
{
    if (midiSoloHighlight == shouldHighlight)
        return;
    midiSoloHighlight = shouldHighlight;
    repaint();
}

void VoiceTabButton::paintButton(Graphics& g, bool highlighted, bool down)
{
    if (signalLevel <= 0.01f && ! midiSoloHighlight)
    {
        MacroSixPushButton::paintButton(g, highlighted, down);
        return;
    }

    const auto r = getLocalBounds();
    const float strength = jmax(signalLevel, midiSoloHighlight ? 0.35f : 0.0f);
    const auto accent = midiSoloHighlight ? color::accent::red : polytheme::accent;
    const bool lightBackground =
        polytheme::background.getPerceivedBrightness() > 0.5f;

    // Signal highlight: a compact rounded bar around the label text, with
    // equal corners and no border on any side. It stays much flatter than the
    // tab so only a little surface shows above and below the title.
    const int highlightH = jmin (r.getHeight() - 2, 18);
    const auto area = Rectangle<int> (r.getX() + 2,
                                      r.getCentreY() - highlightH / 2,
                                      r.getWidth() - 4, highlightH).toFloat();
    g.setColour(accent.withAlpha(0.38f * strength));
    g.fillRoundedRectangle(area, geometry::radiusControl);

    auto font = Font(klangfont::options(
        jmin(12.5f, (float) getHeight() * designtokens::typography::heightRatio)));
    font = font.boldened();
    g.setFont(font);
    if (midiSoloHighlight)
        g.setColour(color::accent::red);
    else
        g.setColour(lightBackground ? accent : color::text::primaryWhite);
    g.drawFittedText(getButtonText(), r.reduced(2, 0), Justification::centred, 1, 0.7f);
}

// ---------------------------------------------------------------------------
// Main SCHLAG editor surface
// ---------------------------------------------------------------------------
SchlagEditorComponent::SchlagEditorComponent(AudioProcessorValueTreeState& state,
                                             int initialTheme,
                                             SchlagController* controllerIn)
    : apvts(state), controller(controllerIn)
{
    setLookAndFeel(&editorLookAndFeel());
    setOpaque(true);

    applyTheme(polytheme::clampTheme(initialTheme), false);

    buildHeader();
    midiSoloActive = controller != nullptr && controller->isMidiSoloActive();
    midiSoloButton.setToggleState(midiSoloActive, dontSendNotification);
    buildSections();
    buildMixer();
    scopeSection = std::make_unique<ScopeSection>(controller);
    addAndMakeVisible(*scopeSection);
    setupHeaderButton(copyButton, "Copy Voice", 10);
    setupHeaderButton(pasteButton, "Paste Voice", 10);
    copyButton.setTooltip("Works for same Voice Type.");
    pasteButton.setTooltip("Works for same Voice Type.");
    copyButton.onClick = [this]
    {
        if (controller != nullptr)
        {
            controller->copyVoice(currentVoice);
            updatePasteButtonState();
        }
        copyButton.flashFor(120);
    };
    pasteButton.onClick = [this]
    {
        if (controller != nullptr && controller->canPasteVoice(currentVoice))
        {
            controller->pasteVoice(currentVoice);
            updatePasteButtonState();
        }
        pasteButton.flashFor(120);
    };
    rebuildVoiceControls();

    fxOverlay = std::make_unique<FxOverlay>(apvts, [this] { setPage(0); });
    addChildComponent(*fxOverlay);
    fxOverlay->setBounds(designtokens::edgeMargin, kBodyTop,
                         kContentRight - designtokens::edgeMargin, kBodyHeight);

    seqPage = std::make_unique<PatternPage>(apvts, controller);
    addChildComponent(*seqPage);
    seqPage->setBounds(designtokens::edgeMargin, kBodyTop,
                       kContentRight - designtokens::edgeMargin, kBodyHeight);
    seqPage->onPresetLoaded = [this](int index)
    {
        auto* pm = presetManager();
        if (pm == nullptr || index < 0 || index >= (int) pm->getPresets().size())
            return;
        currentPresetIndex = index;
        presetBox.setSelectedId (index + 1, dontSendNotification);
        updateCurrentPresetDescription();
        if (morphPage != nullptr)
            morphPage->clearKitAOverlay();
    };

    morphPage = std::make_unique<MorphPage>(
        apvts, controller,
        [this] { refreshPresetList(); });
    addChildComponent(*morphPage);
    morphPage->setBounds(designtokens::edgeMargin, kBodyTop,
                         kContentRight - designtokens::edgeMargin, kBodyHeight);

    settingsPage = std::make_unique<SettingsPage>(
        apvts,
        [this](int theme) { setTheme(theme); }, currentTheme,
        [this]
        {
            if (auto* pm = presetManager())
            {
                pm->rescan();
                refreshPresetList();
            }
        });
    addChildComponent(*settingsPage);
    settingsPage->setBounds(designtokens::edgeMargin, kBodyTop,
                            kContentRight - designtokens::edgeMargin, kBodyHeight);

    setSize(kEditorW, kEditorH);
    setPage(0);
    syncMidiSoloVoice();
    updateVisualCurves();

    // KLANG-style hover card for the closed preset dropdown: shows the
    // description stored with the current preset.
    hoverExplanationTips = std::make_unique<polyui::HoverExplanationTipController>(*this);
    hoverExplanationTips->addAnchor(
        &presetBox,
        [this]
        {
            return currentPresetDescription.isNotEmpty()
                       ? currentPresetDescription
                       : juce::String ("Load preset");
        },
        [this] { return juce::jmax (220, saveAsButton.getRight() - presetBox.getX()); });
    updateCurrentPresetDescription();

    if (controller != nullptr)
    {
        headerMeterLevel = 0.0f;
        headerMeter.setLevel (0.0f);
        startTimerHz(30);
    }
}

void SchlagEditorComponent::updateCurrentPresetDescription()
{
    auto* pm = presetManager();
    if (pm == nullptr)
    {
        currentPresetDescription.clear();
        return;
    }
    const auto& list = pm->getPresets();
    if (currentPresetIndex >= 0 && currentPresetIndex < (int) list.size())
        currentPresetDescription = list[(size_t) currentPresetIndex].description;
    else
        currentPresetDescription.clear();
}

void SchlagEditorComponent::timerCallback()
{
    if (controller == nullptr)
        return;

    for (int i = 0; i < 6; ++i)
    {
        const float target = jlimit(0.0f, 1.0f, controller->getVoiceLevel(i));
        float& level = voiceTabSignal[(size_t) i];
        if (target > level)
            level = target;
        else
            level = jmax(target, level * 0.85f);
        if (level < 0.002f)
            level = 0.0f;

        if (auto* tab = voiceSignalTabs[(size_t) i])
            tab->setSignalLevel(jlimit(0.0f, 1.0f, level * 2.2f));
    }

    // Header level meter: master output peak (live in plugin mode).
    const float outputTarget = jlimit (0.0f, 1.0f, controller->getOutputLevel());
    if (outputTarget > headerMeterLevel)
        headerMeterLevel = outputTarget;
    else
        headerMeterLevel = jmax (outputTarget, headerMeterLevel * 0.85f);
    if (headerMeterLevel < 0.002f)
        headerMeterLevel = 0.0f;
    headerMeter.setLevel (headerMeterLevel);

    // While the scope is showing the LFO, keep the background AEG/filter
    // graphs idle so the audio-driven LFO trace keeps a smooth frame rate.
    const bool lfoScopeActive = scopeSection != nullptr
                                && scopeSection->isLfoModeActive();
    updatePanEnabledState();
    if (! lfoScopeActive)
    {
        refreshMorphPreview();
        updateVisualCurves();
    }
}

void SchlagEditorComponent::refreshMorphPreview()
{
    auto raw = [this] (const String& id) -> float
    {
        auto* value = apvts.getRawParameterValue (id);
        return value != nullptr ? value->load() : 0.0f;
    };

    const bool morphOn = raw ("morphOn") > 0.5f;
    const int morphPercent = (int) std::lround ((double) raw ("morph"));
    const uint8_t* kitB = nullptr;
    if (morphOn && morphPercent > 0)
        kitB = schlag::embeddedPresetKitData ((int) std::lround ((double) raw ("morphKitB")));
    const bool morphActive = kitB != nullptr && morphPercent > 0;
    if (! morphActive && ! lastMorphPreviewActive)
        return;
    lastMorphPreviewActive = morphActive;

    uint8_t voiceMask = 0;
    for (int i = 0; i < 6; ++i)
        if (raw ("morphVoice" + String (i + 1)) > 0.5f)
            voiceMask |= (uint8_t) (1u << i);
    voiceMask = schlag::effectiveMorphVoiceMask (voiceMask);

    for (auto& s : sections)
    {
        for (auto& control : s.controls)
        {
            if (control.paramIndex < 0 || control.comp == nullptr)
                continue;
            const auto* def = findParamDef (control.paramIndex);
            if (def == nullptr)
                continue;

            const String& id = paramIdForIndex (control.paramIndex);
            const int offset = (def->kind == 1) ? def->offset : 0;
            const int baseEngine = jlimit (0, 127,
                                           (int) std::lround ((double) raw (id)) + offset);
            const int desiredEngine = morphActive
                                          ? schlag::morphedEngineValue (baseEngine, *def, kitB,
                                                                        morphPercent, voiceMask)
                                          : baseEngine;
            const int desiredStored = desiredEngine - offset;

            if (auto* knob = dynamic_cast<MacroSixKnob*> (control.comp.get()))
            {
                if (auto* slider = findSliderIn (*knob))
                    if (std::abs (slider->getValue() - (double) desiredStored) > 0.001)
                        slider->setValue ((double) desiredStored, dontSendNotification);
            }
            else if (auto* choice = dynamic_cast<MacroSixChoice*> (control.comp.get()))
            {
                auto* combo = dynamic_cast<ComboBox*> (&choice->comboBox());
                if (combo != nullptr)
                {
                    const int count = combo->getNumItems();
                    if (count > 0)
                    {
                        const int index = jlimit (0, count - 1, desiredStored);
                        if (combo->getSelectedItemIndex() != index)
                            combo->setSelectedItemIndex (index, dontSendNotification);
                    }
                }
            }
            else if (auto* labeled = dynamic_cast<LabeledToggle*> (control.comp.get()))
            {
                labeled->setDisplayIndex ((morphActive && desiredEngine != baseEngine)
                                              ? desiredStored
                                              : -1);
            }
        }
    }
}

void SchlagEditorComponent::setTheme(int themeIndex)
{
    applyTheme(themeIndex, true);
    if (onThemeChanged)
        onThemeChanged(currentTheme);
}

schlag::PresetManager* SchlagEditorComponent::presetManager() const
{
    return controller != nullptr ? controller->getPresetManager() : nullptr;
}

void SchlagEditorComponent::refreshPresetList()
{
    auto* pm = presetManager();
    if (pm == nullptr)
        return;
    const auto& list = pm->getPresets();
    presetBox.clear(dontSendNotification);
    for (int i = 0; i < (int) list.size(); ++i)
        presetBox.addItem(list[(size_t) i].name, i + 1);
    if (currentPresetIndex < 0 || currentPresetIndex >= (int) list.size())
        currentPresetIndex = 0;
    presetBox.setSelectedId(currentPresetIndex + 1, dontSendNotification);
    updateCurrentPresetDescription();
}

void SchlagEditorComponent::loadPresetAt(int index)
{
    auto* pm = presetManager();
    if (pm == nullptr)
        return;
    // A manual preset choice overrides any pending kit-follow load.
    if (controller != nullptr)
        controller->cancelPendingKitFollow();
    if (pm->loadPreset (index, apvts))
    {
        if (morphPage != nullptr)
            morphPage->clearKitAOverlay();
        currentPresetIndex = index;
        presetBox.setSelectedId (index + 1, dontSendNotification);
        updateCurrentPresetDescription();

        // Preset -> pattern: show the pattern(s) that belong to this preset's
        // kit (built-in ELABS/ENTROPIA or the imported project sets). Kits
        // used by several patterns get a selector in the SEQ page.
        if (controller != nullptr)
        {
            if (auto* model = controller->getPatternModel())
            {
                const auto locations = pm->getPatternLocationsForPreset (index);
                if (! locations.empty())
                {
                    bool ok = true;
                    if (model->loadedProject() != locations.front().project)
                        ok = pm->loadProjectPatterns (locations.front().project, *model);
                    if (ok)
                    {
                        if (seqPage != nullptr)
                        {
                            seqPage->setPresetPatternChoices (locations, 0);
                            seqPage->showPattern (locations.front().slot, true);
                        }
                        else
                        {
                            model->requestPattern (locations.front().slot, true);
                        }
                    }
                    else if (seqPage != nullptr)
                    {
                        seqPage->clearPresetPatternChoices();
                    }
                }
                else if (seqPage != nullptr)
                {
                    seqPage->clearPresetPatternChoices();
                }
            }
        }
    }
}

void SchlagEditorComponent::stepPreset(int delta)
{
    auto* pm = presetManager();
    if (pm == nullptr)
        return;
    const int count = (int) pm->getPresets().size();
    if (count <= 0)
        return;
    const int next = ((currentPresetIndex + delta) % count + count) % count;
    loadPresetAt(next);
}

void SchlagEditorComponent::loadPatternSet(int project)
{
    auto* pm = presetManager();
    if (pm == nullptr || controller == nullptr)
        return;
    if (auto* model = controller->getPatternModel())
    {
        if (pm->loadProjectPatterns (project, *model) && seqPage != nullptr)
            seqPage->patternSetLoaded();
    }
}

namespace
{
constexpr int kPatternSetIdBase = 1000;
}

void SchlagEditorComponent::showPresetMenu()
{
    // Same browser and theming as KLANG's preset menu (polyui::BrowserPopup):
    // two-column flyout, folder tree on the left, entries on the right, with
    // the KLANG hover/selection states for Dark and Cream.
    auto* pm = presetManager();
    if (pm == nullptr)
        return;
    if (presetBrowser != nullptr && presetBrowser->isVisible())
        return;

    // Rebuild the list so presets saved while the editor is running appear.
    pm->rescan();
    refreshPresetList();
    const auto& list = pm->getPresets();

    polyui::BrowserFolderNode tree;
    auto addEntry = [](polyui::BrowserFolderNode& node, const juce::String& name, int id,
                       const juce::String& description = {})
    {
        polyui::BrowserEntry entry;
        entry.folder = node.key;
        entry.name = name;
        entry.description = description;
        entry.id = id;
        node.entries.push_back(std::move(entry));
    };

    // Init Kit lives at the bank root (pinned above the folders).
    for (int i = 0; i < (int) list.size(); ++i)
        if (list[(size_t) i].kind == schlag::PresetInfo::Kind::InitKit)
            addEntry(tree, list[(size_t) i].name, i, list[(size_t) i].description);

    // ELABS factory kits.
    if (std::any_of(list.begin(), list.end(),
                    [](const schlag::PresetInfo& info) { return info.folder == "ELABS"; }))
    {
        auto& elabs = tree.getOrCreateFolder("ELABS", "ELABS");
        for (int i = 0; i < (int) list.size(); ++i)
            if (list[(size_t) i].folder == "ELABS")
                addEntry(elabs, list[(size_t) i].name, i, list[(size_t) i].description);
    }

    // Imported kits: original bank paths directly at the root (no synthetic
    // "User Presets" wrapper folder).
    for (int i = 0; i < (int) list.size(); ++i)
    {
        if (list[(size_t) i].folder != "User Presets")
            continue;
        const auto& bank = list[(size_t) i].bank.isNotEmpty()
                               ? list[(size_t) i].bank
                               : juce::String ("USER");
        auto& bankNode = tree.getOrCreateFolder (bank, "Imported/" + bank);
        addEntry(bankNode, list[(size_t) i].name, i, list[(size_t) i].description);
    }

    // Presets saved from the plugin (Documents/SCHLAG/presets), grouped by
    // their Save-As subfolder below "My Presets".
    for (int i = 0; i < (int) list.size(); ++i)
    {
        if (list[(size_t) i].folder != "My Presets")
            continue;
        auto& saved = tree.getOrCreateFolder("My Presets", "My Presets");
        polyui::BrowserFolderNode* node = &saved;
        const auto folderKey = list[(size_t) i].folderKey;
        if (folderKey.isNotEmpty())
        {
            juce::StringArray parts;
            parts.addTokens (folderKey, "/", "");
            juce::String key = "My Presets";
            for (const auto& part : parts)
            {
                key += "/" + part;
                node = &node->getOrCreateFolder (part, key);
            }
        }
        addEntry(*node, list[(size_t) i].name, i, list[(size_t) i].description);
    }

    // Pattern sets from the imported ELABS RLX projects.
    if (controller != nullptr && controller->getPatternModel() != nullptr
        && schlag::PresetManager::getProjectCount() > 0)
    {
        auto& sets = tree.getOrCreateFolder("Pattern Sets", "Pattern Sets");
        for (int p = 0; p < schlag::PresetManager::getProjectCount(); ++p)
        {
            polyui::BrowserEntry entry;
            entry.folder = sets.key;
            entry.name = schlag::PresetManager::getProjectName(p);
            entry.description =
                String(schlag::PresetManager::getProjectNonEmptyPatterns(p)) + " patterns";
            entry.id = kPatternSetIdBase + p;
            sets.entries.push_back(std::move(entry));
        }
    }

    if (presetBrowser == nullptr)
    {
        presetBrowser = std::make_unique<polyui::BrowserPopup>();
        presetBrowser->dimBehind = true;
        presetBrowser->leftHeaderTitle = "PRESETS";
        presetBrowser->emptyEntryText = "No presets";
        presetBrowser->emptyFolderText = "Empty folder";
        presetBrowser->openFirstFolderIfUnselected = false;
        presetBrowser->foldersBeforeRootEntries = true;
        presetBrowser->onEntryExplanation = [this](const polyui::BrowserEntry& entry)
        {
            if (auto* pm = presetManager())
            {
                const auto& presets = pm->getPresets();
                if (entry.id >= 0 && entry.id < (int) presets.size())
                    return presets[(size_t) entry.id].description;
            }
            return entry.description;
        };
        presetBrowser->onEntryChosen = [this](int id)
        {
            if (id >= kPatternSetIdBase)
                loadPatternSet(id - kPatternSetIdBase);
            else
                loadPresetAt(id);
        };
        presetBrowser->onEntryContextMenu = [this](int id, juce::Point<int> screenPosition)
        {
            showPresetContextMenu(id, screenPosition);
        };
        // The base combo never entered its own popup; clear its flag anyway.
        presetBrowser->onClosed = [this] { presetBox.hidePopup(); };
        addChildComponent(*presetBrowser);
    }

    presetBrowser->setBounds(getLocalBounds());
    presetBrowser->explanationSectionWidth = 260;
    presetBrowser->open(std::move(tree), currentPresetIndex,
                        getLocalArea(&presetBox, presetBox.getLocalBounds()));
}

void SchlagEditorComponent::showPresetContextMenu(int entryId,
                                                  juce::Point<int> screenPosition)
{
    auto* pm = presetManager();
    if (pm == nullptr)
        return;
    const auto& list = pm->getPresets();
    if (entryId < 0 || entryId >= (int) list.size())
        return;
    const auto info = list[(size_t) entryId]; // copy: the list is rebuilt on delete
    if (info.kind != schlag::PresetInfo::Kind::UserPreset || ! info.file.existsAsFile())
        return;

    juce::PopupMenu menu;
    menu.setLookAndFeel(&editorLookAndFeel());
    menu.addItem(1, "Show in Explorer");
    menu.addItem(2, "Delete Preset");
    if (presetBrowser != nullptr)
        presetBrowser->setContextMenuActive(true);

    juce::Component::SafePointer<SchlagEditorComponent> safeThis(this);
    menu.showMenuAsync(
        juce::PopupMenu::Options()
            .withTargetScreenArea(
                juce::Rectangle<int>(screenPosition.x, screenPosition.y, 1, 1))
            .withMinimumWidth(170),
        [safeThis, info](int result)
        {
            if (safeThis == nullptr)
                return;
            if (safeThis->presetBrowser != nullptr)
            {
                safeThis->presetBrowser->setContextMenuActive(false);
                if (result != 0)
                    safeThis->presetBrowser->close();
            }
            if (result == 1)
            {
                info.file.revealToUser();
            }
            else if (result == 2)
            {
                info.file.deleteFile();
                if (auto* manager = safeThis->presetManager())
                {
                    manager->rescan();
                    safeThis->refreshPresetList();
                }
            }
        });
}

namespace
{
juce::String validatePresetNameInput (const juce::String& raw)
{
    const auto trimmed = raw.trim();
    if (trimmed.isEmpty())
        return "Name cannot be empty.";
    if (trimmed.length() > 96)
        return "Name is too long (maximum 96 characters).";
    for (int i = 0; i < trimmed.length(); ++i)
    {
        const auto c = trimmed[i];
        if (! (juce::CharacterFunctions::isLetterOrDigit (c)
               || c == ' ' || c == '_' || c == '-' || c == '+' || c == '&'))
            return "Only letters, numbers, spaces, _ - + and & are allowed.";
    }
    return {};
}

void collectPresetFolderOptions (const juce::File& folder, const juce::String& key,
                                 const juce::String& label,
                                 std::vector<polyui::PresetFolderOption>& out)
{
    auto subfolders = folder.findChildFiles (juce::File::findDirectories, false);
    std::sort (subfolders.begin(), subfolders.end(),
               [] (const juce::File& a, const juce::File& b)
               {
                   return a.getFileName().compareIgnoreCase (b.getFileName()) < 0;
               });
    for (const auto& sub : subfolders)
    {
        const auto name = sub.getFileName();
        const auto childKey = key.isEmpty() ? name : key + "/" + name;
        const auto childLabel = label + " / " + name;
        out.push_back ({ childKey, childLabel });
        collectPresetFolderOptions (sub, childKey, childLabel, out);
    }
}
} // namespace

void SchlagEditorComponent::savePreset(bool askForName)
{
    showSavePresetDialog (askForName);
}

void SchlagEditorComponent::showSavePresetDialog(bool saveAs)
{
    auto* pm = presetManager();
    if (pm == nullptr)
        return;
    const auto& list = pm->getPresets();

    schlag::PresetInfo selected;
    bool hasSelected = false;
    if (currentPresetIndex >= 0 && currentPresetIndex < (int) list.size())
    {
        selected = list[(size_t) currentPresetIndex];
        hasSelected = true;
    }
    const bool hasUserFile = hasSelected
                             && selected.kind == schlag::PresetInfo::Kind::UserPreset
                             && selected.file.existsAsFile();
    const bool saveAsMode = saveAs || ! hasUserFile;

    std::vector<polyui::PresetFolderOption> folders;
    folders.push_back ({ {}, "Presets" });
    if (pm->getUserFolder().isDirectory())
        collectPresetFolderOptions (pm->getUserFolder(), {}, "Presets", folders);

    juce::String initialFolder = hasUserFile ? selected.folderKey : juce::String();
    bool folderFound = false;
    for (const auto& option : folders)
        if (option.key.equalsIgnoreCase (initialFolder))
        {
            initialFolder = option.key;
            folderFound = true;
            break;
        }
    if (! folderFound)
        initialFolder.clear();

    juce::String initialName;
    if (saveAsMode)
    {
        if (hasSelected)
            initialName = selected.kind == schlag::PresetInfo::Kind::UserPreset
                              ? selected.name + " Copy"
                              : selected.name;
        else
            initialName = "Preset";
    }
    juce::String initialDescription = currentPresetDescription;
    if (hasUserFile && selected.description.isNotEmpty())
        initialDescription = selected.description;

    if (presetDialog == nullptr)
    {
        presetDialog = std::make_unique<polyui::PresetNameDialog>();
        addChildComponent (*presetDialog);
    }
    presetDialog->setBounds (getLocalBounds());
    presetDialog->validateName = [](const juce::String& value, const juce::String&)
    {
        return validatePresetNameInput (value);
    };
    presetDialog->validateFolderName = [](const juce::String& folderKey)
    {
        auto leaf = folderKey;
        const int slash = leaf.lastIndexOfChar ('/');
        if (slash >= 0)
            leaf = leaf.substring (slash + 1);
        return validatePresetNameInput (leaf);
    };

    if (saveAsMode)
    {
        presetDialog->configure ("Save Preset as:", {}, initialName, "Save",
                                 &folders, initialFolder, true, initialDescription);
    }
    else
    {
        auto display = selected.file.getRelativePathFrom (pm->getUserFolder())
                           .replaceCharacter ('\\', '/');
        if (display.endsWithIgnoreCase (".xml"))
            display = display.dropLastCharacters (4);
        if (display.isEmpty())
            display = selected.name;
        presetDialog->configure ("Save Preset:", {}, {}, "Save",
                                 nullptr, {}, true, initialDescription, display);
    }

    presetDialog->onCancel = [this]
    {
        if (presetDialog != nullptr)
            presetDialog->setVisible (false);
    };
    presetDialog->onAccept = [this, saveAsMode, selected] (const juce::String& rawName,
                                                           const juce::String& folderKey,
                                                           const juce::String& description)
    {
        if (presetDialog != nullptr)
            presetDialog->setVisible (false);
        auto* manager = presetManager();
        if (manager == nullptr)
            return;
        int index = -1;
        if (! saveAsMode)
        {
            if (selected.file.existsAsFile())
                index = manager->saveUserPresetToFile (selected.file, selected.name,
                                                       apvts, description);
        }
        else
        {
            const auto trimmed = rawName.trim();
            if (trimmed.isEmpty())
                return;
            index = manager->saveUserPreset (trimmed, apvts, description, folderKey);
        }
        if (index >= 0)
        {
            currentPresetIndex = index;
            currentPresetDescription = description.trim();
            refreshPresetList();
        }
    };

    presetDialog->setVisible (true);
    presetDialog->toFront (true);
    presetDialog->focusFirstControl();
}

int SchlagEditorComponent::getTheme() const noexcept { return currentTheme; }

SchlagEditorComponent::~SchlagEditorComponent()
{
    stopTimer();
    setLookAndFeel(nullptr);
}

void SchlagEditorComponent::setVoice(int voice)
{
    currentVoice = jlimit(0, 5, voice);
    currentPage = 0;
    syncMidiSoloVoice();
    updateTabs();
    rebuildVoiceControls();
    updateVisualCurves();
}

void SchlagEditorComponent::setMidiSoloActive(bool shouldBeActive)
{
    midiSoloActive = shouldBeActive;
    midiSoloButton.setToggleState (midiSoloActive, dontSendNotification);
    if (controller != nullptr)
        controller->setMidiSolo (midiSoloActive);
    updateMidiSoloHighlights();
    midiSoloButton.repaint();
}

void SchlagEditorComponent::syncMidiSoloVoice()
{
    if (controller == nullptr)
        return;
    // Hi-Hat uses engine voice 5 (closed) as the MIDI Solo target.
    controller->setMidiSoloVoice (currentVoice == 5 ? 5 : currentVoice);
}

void SchlagEditorComponent::updateMidiSoloHighlights()
{
    for (int i = 0; i < 6; ++i)
        if (auto* tab = voiceSignalTabs[(size_t) i])
            tab->setMidiSoloHighlight (midiSoloActive && i == currentVoice);
}

void SchlagEditorComponent::setPage(int page)
{
    currentPage = jlimit(0, 4, page);
    updateTabs();
    updatePageVisibility();
}

void SchlagEditorComponent::updateTabs()
{
    for (int i = 0; i < 6; ++i)
    {
        if (auto* tab = voiceSignalTabs[(size_t) i])
            tab->setMidiSoloHighlight (midiSoloActive && i == currentVoice);
        if (voiceTabs[(size_t) i] != nullptr)
            voiceTabs[(size_t) i]->setToggleState(
                currentPage == 0 && i == currentVoice, dontSendNotification);
    }
    if (fxTab != nullptr)
        fxTab->setToggleState(currentPage == 1, dontSendNotification);
    if (seqTab != nullptr)
        seqTab->setToggleState(currentPage == 2, dontSendNotification);
    if (morphTab != nullptr)
        morphTab->setToggleState(currentPage == 3, dontSendNotification);
    if (settingsTab != nullptr)
        settingsTab->setToggleState(currentPage == 4, dontSendNotification);
}

void SchlagEditorComponent::updatePageVisibility()
{
    const bool voice = currentPage == 0;
    for (auto& s : sections)
        s.frame->setVisible(voice && s.visible);
    if (mixerFrame != nullptr)
        mixerFrame->setVisible(voice);
    if (scopeSection != nullptr)
        scopeSection->setVisible(voice);
    if (fxOverlay != nullptr)
        fxOverlay->setVisible(currentPage == 1);
    if (seqPage != nullptr)
        seqPage->setVisible(currentPage == 2);
    if (morphPage != nullptr)
        morphPage->setVisible(currentPage == 3);
    if (settingsPage != nullptr)
        settingsPage->setVisible(currentPage == 4);
    copyButton.setVisible(voice);
    pasteButton.setVisible(voice);
    updatePasteButtonState();
    if (voice)
        updatePanEnabledState();
}

void SchlagEditorComponent::updatePanEnabledState()
{
    if (currentVoice < 0 || currentVoice > 5)
        return;

    static constexpr int kPanParams[6] = { 94, 95, 96, 99, 100, 101 };
    const int panParam = kPanParams[(size_t) currentVoice];
    const auto* route = apvts.getRawParameterValue ("voiceOut" + String (currentVoice + 1));
    const bool panActive = route == nullptr || route->load() <= 0.5f;

    for (auto& s : sections)
    {
        for (auto& control : s.controls)
        {
            if (control.paramIndex != panParam || control.comp == nullptr)
                continue;
            auto* comp = control.comp.get();
            if (comp->isEnabled() != panActive)
                comp->setEnabled (panActive);
            const float alpha = panActive ? 1.0f : 0.35f;
            if (std::abs (comp->getAlpha() - alpha) > 0.001f)
                comp->setAlpha (alpha);
            if (auto* knob = dynamic_cast<MacroSixKnob*> (comp))
                if (auto* slider = findSliderIn (*knob))
                    if (slider->isEnabled() != panActive)
                        slider->setEnabled (panActive);
        }
    }
}

void SchlagEditorComponent::updatePasteButtonState()
{
    // Mock mode (no controller) keeps the buttons at full strength so the
    // visual mockup stays unchanged; plugin mode greys Paste out when the
    // copied voice cannot be pasted into the current voice.
    const bool canPaste = controller == nullptr || controller->canPasteVoice(currentVoice);
    pasteButton.setEnabled(canPaste);
    pasteButton.setAlpha(canPaste ? 1.0f : 0.45f);
}

void SchlagEditorComponent::applyHiHatOpenLabelColour()
{
    if (currentVoice != 5)
        return;
    const auto red = klangtheme::color::accent::red;
    for (auto& s : sections)
    {
        if (s.group != 0)
            continue;
        for (auto& c : s.controls)
        {
            if (c.paramIndex != 61 || c.comp == nullptr)
                continue;
            std::function<void (Component&)> paintLabels = [&] (Component& comp)
            {
                if (auto* label = dynamic_cast<Label*> (&comp))
                {
                    label->setColour (Label::textColourId, red);
                    return;
                }
                for (auto* child : comp.getChildren())
                    paintLabels (*child);
            };
            paintLabels (*c.comp);
        }
    }
}

void SchlagEditorComponent::updateVisualCurves()
{
    if (currentVoice < 0 || currentVoice > 5)
        return;

    auto raw = [this] (const String& id) -> float
    {
        auto* value = apvts.getRawParameterValue (id);
        return value != nullptr ? value->load() : 0.0f;
    };
    auto paramRaw = [this] (int index) -> float
    {
        auto* value = apvts.getRawParameterValue ("p" + String (index));
        return value != nullptr ? value->load() : 0.0f;
    };

    const bool morphOn = raw ("morphOn") > 0.5f;
    const int morphPercent = (int) std::lround ((double) raw ("morph"));
    const uint8_t* kitB = nullptr;
    if (morphOn && morphPercent > 0)
        kitB = schlag::embeddedPresetKitData ((int) std::lround ((double) raw ("morphKitB")));
    uint8_t voiceMask = 0;
    for (int i = 0; i < 6; ++i)
        if (raw ("morphVoice" + String (i + 1)) > 0.5f)
            voiceMask |= (uint8_t) (1u << i);
    voiceMask = schlag::effectiveMorphVoiceMask (voiceMask);

    auto effective = [&] (int index) -> int
    {
        const auto* def = findParamDef (index);
        if (def == nullptr)
            return 0;
        const int offset = def->kind == 1 ? def->offset : 0;
        const int base = std::clamp ((int) std::lround ((double) paramRaw (index)) + offset,
                                     0, 127);
        int v = base;
        if (schlag::isLegacyOutputParam (index))
            v = schlag::legacyOutputStereo;
        else if (kitB != nullptr)
            v = schlag::morphedEngineValue (base, *def, kitB, morphPercent, voiceMask);
        return std::clamp (v, 0, 127);
    };

    static constexpr int kAegAttackParam[6] = { 49, 51, 53, 55, 57, 59 };
    static constexpr int kAegDecayParam[6] = { 50, 52, 54, 56, 58, 60 };
    static constexpr int kAegSlopeParam[6] = { 62, 63, 64, 65, 66, 67 };
    static constexpr int kFilterFreqParam[6] = { 37, 38, 39, 40, 41, 42 };
    static constexpr int kFilterResoParam[6] = { 43, 44, 45, 46, 47, 48 };
    static constexpr int kFilterTypeParam[6] = { 191, 192, 193, 194, 195, 196 };
    static constexpr int kFilterDriveParam[6] = { 128, 129, 130, 131, 132, 133 };

    const int v = currentVoice;
    const int attack = effective (kAegAttackParam[(size_t) v]);
    const int decay = effective (kAegDecayParam[(size_t) v]); // Hi-Hat closed = p60
    const int openDecay = v == 5 ? effective (61) : decay;     // Hi-Hat open = p61
    const int slope = effective (kAegSlopeParam[(size_t) v]);
    const int repeatParam = v == 3 ? 68 : (v == 4 ? 69 : -1);
    const int repeat = repeatParam >= 0 ? effective (repeatParam) : 0;

    const int filterType = std::clamp (effective (kFilterTypeParam[(size_t) v]), 0, 7);
    const int filterFreq = effective (kFilterFreqParam[(size_t) v]);
    const int filterReso = effective (kFilterResoParam[(size_t) v]);
    const int filterDrive = effective (kFilterDriveParam[(size_t) v]);

    std::array<int, 16> key {};
    key[0] = attack;
    key[1] = decay;
    key[2] = slope;
    key[3] = repeat;
    key[4] = filterType;
    key[5] = filterFreq;
    key[6] = filterReso;
    key[7] = v;
    key[8] = openDecay;
    key[9] = filterDrive;
    if (lastCurveKeyValid && key == lastCurveKey)
        return;

    // 1 ms .. 30 s logarithmic time axis: Attack/Decay knobs are exponential
    // (from ~1 ms to >20 s), so a fixed linear axis would hide one end.
    // 256 samples keep short Repeat cycles resolved as well.
    auto toPlotPoints = [] (const schlag::visualcurves::AegGraph& graph)
    {
        std::vector<juce::Point<float>> out;
        out.reserve (graph.points.size());
        for (const auto& p : graph.points)
            out.push_back ({ p.x, p.y });
        return out;
    };

    if (v == 5)
    {
        aegCurve.setCaption ("AEG");
        aegCurve.setPoints (toPlotPoints (schlag::visualcurves::aegGraph (
            attack, decay, slope, 0, 256, 30.0, 0.001)));
        aegCurve.setComparePoints (toPlotPoints (schlag::visualcurves::aegGraph (
            attack, openDecay, slope, 0, 256, 30.0, 0.001)),
            klangtheme::color::accent::red);
    }
    else
    {
        aegCurve.setCaption ({});
        aegCurve.clearCompareCurve();
        aegCurve.setPoints (toPlotPoints (schlag::visualcurves::aegGraph (
            attack, decay, slope, repeat, 256, 30.0, 0.001)));
    }

    constexpr int kFilterPoints = 128;
    std::vector<float> filterValues;
    filterValues.reserve (kFilterPoints);
    for (int i = 0; i < kFilterPoints; ++i)
    {
        const double t = (double) i / (double) (kFilterPoints - 1);
        const double hz = 20.0 * std::pow (1000.0, t); // 20 Hz .. 20 kHz log
        const float mag = schlag::visualcurves::filterMagnitude (
            filterType, filterFreq, filterReso, hz, filterDrive);
        const float db = 20.0f * std::log10 (jmax (1.0e-4f, mag));
        filterValues.push_back (jlimit (0.0f, 1.0f, (db + 30.0f) / 54.0f));
    }
    filterCurve.setCurve (std::move (filterValues), 30.0f / 54.0f);

    lastCurveKey = key;
    lastCurveKeyValid = true;
}

void SchlagEditorComponent::paint(Graphics& g)
{
    g.fillAll(color::bg::saturnBlack);

    // SCHLAG brand logo (JUCE vector): Roboto Black wordmark with the single
    // highlight-red burst line to the right of the G.
    const auto logoInk = SchlagLogo::getInkBounds();
    const float logoH = 42.0f;
    const float logoW = logoH * logoInk.getWidth() / logoInk.getHeight();
    SchlagLogo::paint (g, Rectangle<float> (18.0f, 2.0f, logoW, logoH),
                       polytheme::accent, color::accent::red);

    g.setFont(Font(klangfont::options(10.5f)));
    g.setColour(polytheme::dimText);
    g.drawText("LXR inspired Drum Synthesizer", 18, 46, 220, 12,
               Justification::centredLeft, false);

    // Micro captions under Undo / Redo.
    g.setFont(Font(klangfont::options(designtokens::typography::micro)));
    g.setColour(polytheme::dimText);
    g.drawText("UNDO", undoButton.getX() - 4, undoButton.getBottom() + 2,
               undoButton.getWidth() + 8, 12, Justification::centred, false);
    g.drawText("REDO", redoButton.getX() - 4, redoButton.getBottom() + 2,
               redoButton.getWidth() + 8, 12, Justification::centred, false);

    // Header knob captions (value while dragging).
    const MacroSixKnob* headerKnobs[4] = { masterTuneKnob.get(),
                                           morphKnob.get(),
                                           sampleRateKnob.get(),
                                           masterVolumeKnob.get() };
    static const char* const knobCaptions[4] = { "TUNE", "MORPH",
                                                 "SMP RATE", "MASTER" };
    for (int i = 0; i < 4; ++i)
    {
        if (headerKnobs[i] == nullptr)
            continue;
        const auto& text = headerKnobDragText[(size_t) i].isNotEmpty()
                               ? headerKnobDragText[(size_t) i]
                               : String(knobCaptions[i]);
        g.drawText(text, headerKnobs[i]->getX() - 6, 38,
                   headerKnobs[i]->getWidth() + 12, 12,
                   Justification::centred, false);
    }

    // Hairline through the page-tab row: close to the text ink between the
    // tabs and on to the right edge, like the KLANG section title rules.
    g.setColour(color::border::hairline);
    const int ruleY = kTopBarHeight + kNavRowHeight / 2;
    auto tabTextBounds = [](MacroSixPushButton* tab) -> std::pair<float, float>
    {
        if (tab == nullptr)
            return { 0.0f, 0.0f };
        const auto font = Font(klangfont::options(12.5f)).boldened();
        const float textW =
            GlyphArrangement::getStringWidth(font, tab->getButtonText());
        const float textX =
            (float) tab->getX() + ((float) tab->getWidth() - textW) * 0.5f;
        return { textX, textX + textW };
    };

    for (int i = 0; i < 9; ++i)
    {
        auto* a = allTabs[(size_t) i].get();
        auto* b = allTabs[(size_t) (i + 1)].get();
        if (a == nullptr || b == nullptr)
            continue;
        const float x1 = tabTextBounds(a).second + 5.0f;
        float x2;
        if (i + 1 >= 6 && i + 1 <= 8)
        {
            auto* toggle = pageToggles[(size_t) (i + 1 - 6)].get();
            x2 = toggle != nullptr ? (float) toggle->getX() + 1.0f
                                   : tabTextBounds(b).first - 5.0f;
        }
        else
        {
            x2 = tabTextBounds(b).first - 5.0f;
        }
        if (x2 > x1)
            g.drawHorizontalLine(ruleY, x1, x2);
    }
    if (auto* last = allTabs[9].get())
    {
        const float x1 = tabTextBounds(last).second + 5.0f;
        const float x2 = (float) kContentRight;
        if (x2 > x1)
            g.drawHorizontalLine(ruleY, x1, x2);
    }
}

void SchlagEditorComponent::mouseDown(const MouseEvent& e)
{
    // Click on the title / subtitle area toggles Dark <-> Paper, like KLANG.
    if (e.y < designtokens::headerHeight && e.x < 160)
        toggleTheme();
}

void SchlagEditorComponent::toggleTheme()
{
    // Same cycle as KLANG: Dark -> Mid-Dark -> Cream -> Dark.
    setTheme(polytheme::nextThemeSlot(currentTheme));
}

void SchlagEditorComponent::resized()
{
    // Second header row: voice tabs, then FX/MASTER, SEQ and MORPH with a
    // small power toggle directly in front of each page title.
    const auto boldTabFont = Font(klangfont::options(12.5f)).boldened();
    float totalTextW = 0.0f;
    for (int i = 0; i < 10; ++i)
        if (auto* tab = allTabs[(size_t) i].get())
            totalTextW += GlyphArrangement::getStringWidth(boldTabFont, tab->getButtonText());
    const float soloButtonW = 108.0f;
    const float soloButtonGap = 12.0f;
    const float toggleWidth = 10.0f;
    const float toggleGap = 0.0f;
    const float available = (float) kContentRight - soloButtonW - soloButtonGap
                            - (float) designtokens::edgeMargin
                            - totalTextW - 3.0f * toggleWidth;
    const float tabGap = jlimit(10.0f, 22.0f, available / 10.0f);
    float cursorX = (float) designtokens::edgeMargin;
    for (int i = 0; i < 10; ++i)
    {
        if (i >= 6 && i <= 8)
        {
            if (auto* toggle = pageToggles[(size_t) (i - 6)].get())
            {
                toggle->setBounds(roundToInt(cursorX), kTopBarHeight,
                                  roundToInt(toggleWidth), kNavRowHeight);
                cursorX += toggleWidth + toggleGap;
            }
        }
        if (auto* tab = allTabs[(size_t) i].get())
        {
            const float textW = GlyphArrangement::getStringWidth(
                boldTabFont, tab->getButtonText());
            const int w = roundToInt(textW) + 20;
            tab->setBounds(roundToInt(cursorX) - 10, kTopBarHeight,
                           w, kNavRowHeight);
            cursorX += textW + tabGap;
        }
    }
    midiSoloButton.setBounds(kContentRight - roundToInt(soloButtonW),
                             kTopBarHeight + 3,
                             roundToInt(soloButtonW), kNavRowHeight - 6);

    // First header row: compacted to the width of the three content columns
    // (x 18 .. 722); all buttons/dropdown share one baseline (y 8..36).
    undoButton.setBounds(170, 8, 24, 28);
    redoButton.setBounds(198, 8, 24, 28);
    presetBox.setBounds(240, 8, 140, 28);
    prevPresetButton.setBounds(386, 8, 24, 28);
    nextPresetButton.setBounds(414, 8, 24, 28);
    saveButton.setBounds(442, 8, 36, 28);
    saveAsButton.setBounds(484, 8, 48, 28);
    if (masterTuneKnob != nullptr)
        masterTuneKnob->setBounds(552, 4, 34, 36);
    if (morphKnob != nullptr)
        morphKnob->setBounds(591, 4, 34, 36);
    if (sampleRateKnob != nullptr)
        sampleRateKnob->setBounds(630, 4, 34, 36);
    if (masterVolumeKnob != nullptr)
        masterVolumeKnob->setBounds(669, 4, 34, 36);
    headerMeter.setBounds(706, 8, 14, 28);

    // Sections
    for (auto& s : sections)
        s.frame->setBounds(s.x, s.y, s.width, s.height);

    // Voice mixer: directly below the last column-2 section (FILTER/MIX).
    if (mixerFrame != nullptr)
    {
        const int mixerX = designtokens::edgeMargin
                           + 2 * (designtokens::columnWidth
                                  + designtokens::columnGap);
        const int voiceBottom = kBodyTop + kBodyHeight - 6;
        const int buttonY = voiceBottom - 28;
        int columnBottom = kBodyTop;
        for (const auto& s : sections)
            if (s.visible && s.column == 2)
                columnBottom = jmax(columnBottom, s.y + s.height);
        const int mixerY = columnBottom + designtokens::sectionGap;
        const int mixerW = designtokens::columnWidth;
        const int minMixerH = designtokens::contentTop + kMixerFaderH + 18;
        const int mixerH = jmax(minMixerH,
                                buttonY - designtokens::sectionGap - mixerY);
        mixerFrame->setBounds(mixerX, mixerY, mixerW, mixerH);
        layoutMixer();

        // Copy/Paste sit under the Voice Mixer, flush with the common bottom edge.
        copyButton.setBounds(mixerX, buttonY, 108, 28);
        pasteButton.setBounds(mixerX + 116, buttonY, 108, 28);
    }

    if (fxOverlay != nullptr)
        fxOverlay->setBounds(designtokens::edgeMargin, kBodyTop,
                             kContentRight - designtokens::edgeMargin,
                             kBodyHeight);
    if (seqPage != nullptr)
        seqPage->setBounds(designtokens::edgeMargin, kBodyTop,
                           kContentRight - designtokens::edgeMargin,
                           kBodyHeight);
    if (morphPage != nullptr)
        morphPage->setBounds(designtokens::edgeMargin, kBodyTop,
                             kContentRight - designtokens::edgeMargin,
                             kBodyHeight);
    if (settingsPage != nullptr)
        settingsPage->setBounds(designtokens::edgeMargin, kBodyTop,
                                kContentRight - designtokens::edgeMargin,
                                kBodyHeight);
}

void SchlagEditorComponent::applyTheme(int themeIndex, bool restyleChildren)
{
    // KLANG theme slots: Dark 0, Cream/Paper 1, Mid-Dark 2 (display order
    // Dark -> Mid-Dark -> Cream). Mid-Dark carries its own factory palette in
    // klangtheme and uses the V05 look like Dark and Cream.
    currentTheme = polytheme::clampTheme(themeIndex);

    polytheme::highlightFollowTextStyle = true;

    const auto backdrop = polytheme::themeDefaultBackdropColour(currentTheme);
    polytheme::backdropColor = backdrop.withAlpha(1.0f);
    polytheme::backdropBrightness = backdrop.getBrightness();
    polytheme::backdropSaturation = backdrop.getSaturation();
    polytheme::backdropTintHue = backdrop.getSaturation() > 0.0001f
                                     ? backdrop.getHue() * 360.0f
                                     : -1.0f;
    polytheme::highlightColor =
        polytheme::themeDefaultHighlightColour(currentTheme);

    applyEditorPalette(currentTheme);
    klangtheme::klangLookAndFeel().applyPaletteColours();

    if (restyleChildren)
    {
        polytheme::styleComponentForTheme(*this);
        if (fxOverlay != nullptr)
            polytheme::styleComponentForTheme(*fxOverlay);

        if (fxOverlay != nullptr)
        {
            fxOverlay->repaint();
            polytheme::styleComponentForTheme(*fxOverlay);
        }
        if (seqPage != nullptr)
            seqPage->repaint();
        if (morphPage != nullptr)
            morphPage->repaint();
        if (settingsPage != nullptr)
        {
            settingsPage->setThemeIndex(currentTheme);
            settingsPage->repaint();
        }
        aegCurve.repaint();
        filterCurve.repaint();
        if (scopeSection != nullptr)
            scopeSection->repaint();
        applyHiHatOpenLabelColour();
        repaint();
    }
}

void SchlagEditorComponent::setupHeaderButton(MacroSixPushButton& button,
                                              const String& text,
                                              int maxFont)
{
    button.setButtonText(text);
    button.setV05MaxFontHeight((float) maxFont);
    button.setDrawsBox(true);
    button.setCalmText(false);
    // Momentary feedback like KLANG's KILL button: a short inverted flash.
    button.onClick = [&button] { button.flashFor(120); };
    addAndMakeVisible(button);
}

void SchlagEditorComponent::buildHeader()
{
    // Second row: voice tabs + FX + SEQ + MORPH + SETTINGS pages.
    const char* tabTexts[10] = { "DRUM 1", "DRUM 2", "DRUM 3", "SNARE",
                                 "CYMBAL", "HIHAT", "FX", "SEQ",
                                 "MORPH", "SETTINGS" };
    for (int i = 0; i < 10; ++i)
    {
        std::unique_ptr<MacroSixPushButton> tab;
        if (i < 6)
        {
            auto voiceTab = std::make_unique<VoiceTabButton>(tabTexts[i]);
            voiceSignalTabs[(size_t) i] = voiceTab.get();
            tab = std::move(voiceTab);
        }
        else
        {
            tab = std::make_unique<MacroSixPushButton>(tabTexts[i]);
        }
        tab->setDrawsBox(false);
        tab->setCalmText(false);
        tab->setBoldText(true); // same weight active/inactive: constant gaps
        tab->setV05MaxFontHeight(12.5f);
        tab->setClickingTogglesState(false);
        addAndMakeVisible(*tab);
        allTabs.push_back(std::move(tab));
    }
    for (int i = 0; i < 6; ++i)
    {
        voiceTabs[(size_t) i] = allTabs[(size_t) i].get();
        voiceTabs[(size_t) i]->onClick = [this, i] { setVoice(i); };
    }
    fxTab = allTabs[6].get();
    fxTab->onClick = [this] { setPage(1); };
    seqTab = allTabs[7].get();
    seqTab->onClick = [this] { setPage(2); };
    morphTab = allTabs[8].get();
    morphTab->onClick = [this] { setPage(3); };
    settingsTab = allTabs[9].get();
    settingsTab->onClick = [this] { setPage(4); };

    pageToggles[0] = std::make_unique<PowerToggle>(apvts, "fxOn");
    pageToggles[1] = std::make_unique<PowerToggle>(apvts, "seqOn");
    pageToggles[2] = std::make_unique<PowerToggle>(apvts, "morphOn");
    for (auto& t : pageToggles)
        addAndMakeVisible(*t);

    // MIDI Solo toggle in the voice-tab row: red dot while active.
    setupHeaderButton(midiSoloButton, "MIDI SOLO", 10);
    midiSoloButton.setClickingTogglesState(false);
    midiSoloButton.setRedDotWhenActive(true);
    midiSoloButton.setTooltip(
        "MIDI Solo: channel-1 keyboard notes play the selected voice with keyboard pitch and velocity.");
    midiSoloButton.onClick = [this]
    {
        setMidiSoloActive(!midiSoloActive);
        midiSoloButton.flashFor(120);
    };

    // First row: Undo/Redo, preset dropdown + prev/next, Save / Save As.
    setupHeaderButton(undoButton, "<", 12);
    setupHeaderButton(redoButton, ">", 12);
    if (controller != nullptr)
    {
        undoButton.onClick = [this]
        {
            // The SEQ page keeps its own pattern history; the header buttons
            // undo/redo pattern edits there and APVTS edits everywhere else.
            bool patternDone = false;
            if (currentPage == 2 && seqPage != nullptr)
                patternDone = seqPage->undoEdit();
            if (! patternDone)
                controller->undo();
            undoButton.flashFor(120);
        };
        redoButton.onClick = [this]
        {
            bool patternDone = false;
            if (currentPage == 2 && seqPage != nullptr)
                patternDone = seqPage->redoEdit();
            if (! patternDone)
                controller->redo();
            redoButton.flashFor(120);
        };
    }
    setupHeaderButton(prevPresetButton, "<", 12);
    setupHeaderButton(nextPresetButton, ">", 12);
    setupHeaderButton(saveButton, "Save", 11);
    setupHeaderButton(saveAsButton, "Save As", 11);
    if (presetManager() != nullptr)
    {
        prevPresetButton.onClick = [this]
        {
            stepPreset(-1);
            prevPresetButton.flashFor(120);
        };
        nextPresetButton.onClick = [this]
        {
            stepPreset(1);
            nextPresetButton.flashFor(120);
        };
        saveButton.onClick = [this]
        {
            savePreset(false);
            saveButton.flashFor(120);
        };
        saveAsButton.onClick = [this]
        {
            savePreset(true);
            saveAsButton.flashFor(120);
        };
    }

    presetBox.setLookAndFeel(&editorLookAndFeel());
    presetBox.setColour(ComboBox::backgroundColourId, color::surface::controlWell);
    presetBox.setColour(ComboBox::textColourId, color::text::primaryWhite);
    presetBox.setColour(ComboBox::outlineColourId, color::border::hairline);
    presetBox.setColour(ComboBox::arrowColourId, polytheme::accent);
    if (presetManager() != nullptr)
    {
        presetBox.onShowPopup = [this] { showPresetMenu(); };
    }
    else
    {
        // Mockup mode keeps the static factory list from the design prototype.
        const auto presetNames = factoryPresetNames();
        for (int i = 0; i < presetNames.size(); ++i)
            presetBox.addItem(presetNames[i], i + 1);
        presetBox.setSelectedId(3, dontSendNotification); // Init Kit
        presetBox.onShowPopup = [this]
        {
            auto menu = makeFactoryPresetMenu();
            menu.showMenuAsync(
                PopupMenu::Options().withTargetComponent(&presetBox),
                [this](int result)
                {
                    if (result > 0)
                        presetBox.setSelectedId(result, sendNotification);
                });
        };
    }
    addAndMakeVisible(presetBox);
    refreshPresetList();

    auto addHeaderKnob = [this](const String& id, int index)
    {
        auto knob = std::make_unique<MacroSixKnob>(
            apvts, id, "", MacroSixKnobStyle::Rotary);
        knob->setLabelVisible(false);
        knob->onDragText = [this, index](const String& valueText)
        {
            headerKnobDragText[(size_t) index] = valueText;
            repaint();
        };
        addAndMakeVisible(*knob);
        return knob;
    };
    masterTuneKnob = addHeaderKnob("masterTune", 0);
    morphKnob = addHeaderKnob("morph", 1);
    sampleRateKnob = addHeaderKnob("p114", 2);
    masterVolumeKnob = addHeaderKnob("masterVolume", 3);

    addAndMakeVisible(headerMeter);
}

void SchlagEditorComponent::buildSections()
{
    struct Def
    {
        const char* title;
        int group;
        int maxSlots;
    };

    const int columnX[5] = {
        designtokens::edgeMargin,
        designtokens::edgeMargin + (designtokens::columnWidth + designtokens::columnGap),
        designtokens::edgeMargin + 2 * (designtokens::columnWidth + designtokens::columnGap),
        designtokens::edgeMargin + 3 * (designtokens::columnWidth + designtokens::columnGap),
        designtokens::edgeMargin + 4 * (designtokens::columnWidth + designtokens::columnGap),
    };

    auto addSection = [this](const String& title, int group, int maxSlots,
                             int x, int y, int width, int height,
                             int column)
    {
        VoiceSection s;
        s.title = title;
        s.group = group;
        s.maxSlots = maxSlots;
        s.width = width;
        s.x = x;
        s.y = y;
        s.height = height;
        s.column = column;
        s.rowCount = (height - designtokens::contentTop
                      - designtokens::contentBottom + designtokens::knobRowGap2)
                     / (designtokens::rowKnobs + designtokens::knobRowGap2);
        if (group == 0)
        {
            auto clickable =
                std::make_unique<ClickableSectionFrame>(s.title);
            oscFrame = clickable.get();
            s.frame = std::move(clickable);
        }
        else
        {
            s.frame = std::make_unique<MacroSixSectionFrame>(s.title);
        }
        // The frame itself is passive, but its controls must receive clicks.
        s.frame->setInterceptsMouseClicks(false, true);
        addAndMakeVisible(*s.frame);
        sections.push_back(std::move(s));
    };

    auto normalHeight = [](int group, int maxSlots)
    {
        const int cols = group == 1 ? 4 : 3; // AEG uses four columns
        const int rows = (maxSlots + cols - 1) / cols;
        return designtokens::contentTop + rows * designtokens::rowKnobs
               + (rows - 1) * designtokens::knobRowGap2
               + designtokens::contentBottom;
    };

    // Left columns in signal-flow order:
    // 1) OSC -> FM -> CLICK   2) AEG -> MOD -> LFO   3) FILTER -> MIX
    const Def leftDefs[8] = {
        { "OSC", 0, 6 },
        { "FM", 3, 6 },
        { "CLICK", 4, 3 },
        { "AEG", 1, 4 },
        { "MOD", 2, 6 },
        { "LFO", 6, 8 },
        { "FILTER", 5, 4 },
        { "MIX", 7, 6 },
    };
    const int leftColumn[8] = { 0, 0, 0, 1, 1, 1, 2, 2 };
    int columnY[3] = { kBodyTop, kBodyTop, kBodyTop };

    for (int i = 0; i < 8; ++i)
    {
        const int h = normalHeight(leftDefs[i].group, leftDefs[i].maxSlots);
        const int col = leftColumn[i];
        addSection(leftDefs[i].title, leftDefs[i].group, leftDefs[i].maxSlots,
                   columnX[col], columnY[col], designtokens::columnWidth, h,
                   col);
        columnY[col] += h + designtokens::sectionGap;
    }

    // oscFrame only exists once addSection ran (first left column, group 0).
    // Hi-Hat now shows both AEG envelopes side by side under one HI-HAT card,
    // so the old CL/OP title toggle is no longer used.
    if (oscFrame != nullptr)
        oscFrame->onStateClick = nullptr;

    // Right side (spanning columns 4 + 5): the voice mixer page section.
    // Master, Tune and Morph live in the top bar now.
}

void SchlagEditorComponent::buildMixer()
{
    mixerFrame = std::make_unique<MacroSixSectionFrame>("VOICE MIXER");
    mixerFrame->setInterceptsMouseClicks(false, true);
    addAndMakeVisible(*mixerFrame);

    static const char* const mixerNames[6] = { "DR1", "DR2", "DR3",
                                               "SNR", "CYM", "HAT" };
    static const float initialLevels[6] = { 0.85f, 0.55f, 0.35f,
                                            0.75f, 0.20f, 0.60f };
    for (int i = 0; i < 6; ++i)
    {
        // The mixer fader IS the voice's kit Volume parameter (saved with the preset).
        auto fader = std::make_unique<MacroSixKnob>(
            apvts, "p" + String(kMixerVolumeParam[i]), mixerNames[i],
            MacroSixKnobStyle::Vertical);
        fader->setLabelVisible(false); // caption drawn below the fader
        mixerFrame->addAndMakeVisible(*fader);
        mixerControls.push_back(std::move(fader));

        auto meter = std::make_unique<VoiceLevelMeter>();
        if (controller != nullptr)
            meter->setSource(controller, i);
        else
            meter->setLevel(initialLevels[i]);
        meter->setInterceptsMouseClicks(false, false);
        mixerFrame->addAndMakeVisible(*meter);
        mixerLevelMeters[(size_t) i] = std::move(meter);

        auto label = std::make_unique<Label>();
        label->setText(mixerNames[i], dontSendNotification);
        label->setFont(Font(klangfont::options(
            designtokens::typography::heading, Font::bold)));
        label->setColour(Label::textColourId, polytheme::accent);
        label->getProperties().set("polyCaption", true);
        label->setJustificationType(Justification::centred);
        label->setInterceptsMouseClicks(false, false);
        mixerFrame->addAndMakeVisible(*label);
        mixerCaptionLabels.push_back(std::move(label));
    }

    mixerCurveOverlay = std::make_unique<MixerCurveOverlay>(apvts);
    mixerFrame->addAndMakeVisible(*mixerCurveOverlay);
}

void SchlagEditorComponent::layoutMixer()
{
    // Per channel: fader (24 px, drawn slider 16 px centred) with the thin level
    // meter line (2 px) right at its edge (2 px beside the drawn slider), pitch 34 px.
    // The fader grows with the VOICE MIXER card so its bottom edge can align
    // with the other columns.
    const int faderW = 24;
    const int channelPitch = 34;
    const int meterW = 2;
    const int labelH = 12;
    const int cardH = mixerFrame != nullptr && mixerFrame->getHeight() > 0
                          ? mixerFrame->getHeight()
                          : designtokens::contentTop + kMixerFaderH + 18;
    const int faderH = jmax (64, cardH - designtokens::contentTop - 18);
    const int meterH = jmax (24, faderH - 25);
    // Captions sit centred between the lower end of the drawn fader (the track
    // bottom, 12.5 px above the fader component's bottom) and the card border.
    const int visibleFaderBottom = 32 + faderH - kMixerMeterTop;
    const int labelY = (visibleFaderBottom + cardH) / 2 - labelH / 2;
    for (int i = 0; i < 6; ++i)
    {
        const int faderX = 12 + i * channelPitch;
        auto* fader = mixerControls[(size_t) i].get();
        fader->setBounds(faderX, 32, faderW, faderH);

        if (auto* meter = mixerLevelMeters[(size_t) i].get())
            meter->setBounds(faderX + faderW - 2, 32 + kMixerMeterTop, meterW,
                             meterH);

        if (auto* label = mixerCaptionLabels[(size_t) i].get())
            label->setBounds(faderX - 5, labelY, channelPitch, labelH);
    }

    if (mixerCurveOverlay != nullptr)
        mixerCurveOverlay->setBounds(12, 32, 198, faderH);
}

std::unique_ptr<Component> SchlagEditorComponent::makeKnob(const String& id,
                                                           const String& caption)
{
    // KLANG default rotary: caption below the knob, no permanent value
    // inside; the caption shows the value while dragging.
    return std::make_unique<MacroSixKnob>(
        apvts, id, caption, MacroSixKnobStyle::Rotary);
}

void SchlagEditorComponent::rebuildVoiceControls()
{
    for (auto& s : sections)
    {
        s.frame->removeAllChildren();
        s.controls.clear();
        s.splitCount = 0;
    }

    if (oscFrame != nullptr)
    {
        const bool hiHat = currentVoice == 5;
        oscFrame->setTitleClickable (false);
        oscFrame->showSubTitles = false;
        oscFrame->clearDualTitle();
        oscFrame->setTitle (hiHat ? "HI-HAT" : "OSC");
    }

    const int pageIndex = currentVoice;
    const auto& page = mockVoicePages()[(size_t) pageIndex];

    auto makeControl = [&](const MockSlot& slot,
                           bool& isChoice) -> std::unique_ptr<Component>
    {
        isChoice = false;
        const auto* def = findParamDef(slot.param);
        if (def == nullptr)
            return nullptr;

        const String id = "p" + String(slot.param);
        const String caption = slot.longName;
        if (def->kind == 2 && def->choices.size() == 2)
        {
            isChoice = true;
            return std::make_unique<LabeledToggle>(apvts, id, caption);
        }
        if (def->kind == 2 || def->kind == 3)
        {
            isChoice = true;
            return std::make_unique<MacroSixChoice>(apvts, id, caption);
        }
        return makeKnob(id, caption);
    };

    for (auto& s : sections)
    {
        s.splitCount = 0;
        s.hatOscCount = 0;
        s.hatAegCount = 0;

        // Hi-Hat: the classic two-column card (OSC + AEG), one AEG block with
        // the extra red Decay Open curve/knob; Filter/Mix/Voice Mixer stay in
        // the third column beside it.
        if (currentVoice == 5 && s.group == 0)
        {
            s.width = 2 * designtokens::columnWidth + designtokens::columnGap;
            s.column = 0;
            auto addSlots = [&] (const MockSubPage& sub) -> int
            {
                int added = 0;
                for (const auto& slot : sub)
                {
                    if (slot.param < 0)
                        continue;
                    bool isChoice = false;
                    auto comp = makeControl (slot, isChoice);
                    if (comp == nullptr)
                        continue;
                    auto* raw = comp.get();
                    s.frame->addAndMakeVisible (*raw);
                    s.controls.push_back ({ std::move (comp), isChoice, slot.param });
                    ++added;
                }
                return added;
            };
            s.hatOscCount = addSlots (page[0]);
            s.hatAegCount = addSlots (page[1]);
            const auto& openPage = mockVoicePages()[6];
            for (const auto& slot : openPage[1])
            {
                if (slot.param != 61)
                    continue;
                bool isChoice = false;
                auto comp = makeControl (slot, isChoice);
                if (comp != nullptr)
                {
                    auto* raw = comp.get();
                    s.frame->addAndMakeVisible (*raw);
                    s.controls.push_back ({ std::move (comp), isChoice, slot.param });
                    ++s.hatAegCount;
                }
            }
            s.frame->addAndMakeVisible (aegCurve);
            applyHiHatOpenLabelColour();
            s.visible = ! s.controls.empty();
            s.rowCount = 2;
            s.height = designtokens::contentTop
                       + 2 * designtokens::rowKnobs
                       + designtokens::knobRowGap2
                       + designtokens::contentBottom;
            layoutSectionControls (s);
            continue;
        }

        if (currentVoice == 5 && s.group == 1)
        {
            s.visible = false;
            s.width = designtokens::columnWidth;
            continue;
        }

        if (s.group == 0)
            s.width = designtokens::columnWidth;

        std::vector<MockSlot> slots;
        const auto& sub = page[(size_t) s.group];
        for (const auto& slot : sub)
        {
            if (slot.param >= 0)
                slots.push_back(slot);
            if (s.group == 7 && slots.size() == 5)
                break;
        }
        if (s.group == 7 && currentVoice >= 0 && currentVoice < 6)
        {
            // The voice's Volume is the VOICE MIXER fader now, so it is not
            // repeated as a knob in MIX (Pan, Smp Rate, Drive stay). The old
            // per-voice Output routing (p215..p220) moved to Settings.
            const int volumeParam = kMixerVolumeParam[currentVoice];
            slots.erase(std::remove_if(slots.begin(), slots.end(),
                                       [volumeParam](const MockSlot& slot)
                                       {
                                           return slot.param == volumeParam
                                                  || schlag::isLegacyOutputParam (slot.param);
                                       }),
                        slots.end());
        }

        for (int i = 0; i < s.maxSlots; ++i)
        {
            std::unique_ptr<Component> comp;
            bool isChoice = false;

            // The voice's mixer fader is not mirrored in MIX any more: every voice
            // page shows the VOICE MIXER with its fader (and level meter) already.
            if (i < (int) slots.size())
            {
                comp = makeControl(slots[(size_t) i], isChoice);
            }

            if (comp == nullptr)
                continue;

            auto* raw = comp.get();
            s.frame->addAndMakeVisible(*raw);
            s.controls.push_back({ std::move(comp), isChoice, slots[(size_t) i].param });
        }

        // Empty sections (e.g. FM on the snare) are removed instead of
        // showing an empty card.
        s.visible = !s.controls.empty();
        if (s.visible)
        {
            if (s.group == 1)
                s.frame->addAndMakeVisible(aegCurve);
            else if (s.group == 5)
                s.frame->addAndMakeVisible(filterCurve);

            const int cols = s.group == 1
                                 ? ((int) s.controls.size() >= 4 ? 4 : 3)
                                 : 3;
            int rows = jmax(1, ((int) s.controls.size() + cols - 1) / cols);
            // MOD reserves its two rows on the other voices so column 2
            // ends flush with the Copy/Paste buttons. On the Hi-Hat it
            // shrinks to one row and moves below the CL/OP group.
            if (s.group == 2 && currentVoice != 5)
                rows = jmax(2, rows);
            const int rowGap = (s.group == 2 && currentVoice != 5)
                                   ? 16
                                   : designtokens::knobRowGap2;
            s.rowCount = rows;
            s.height = designtokens::contentTop + rows * designtokens::rowKnobs
                       + (rows - 1) * rowGap
                       + designtokens::contentBottom;
            if (s.group == 2 && currentVoice == 5)
                s.height = designtokens::contentTop
                           + designtokens::rowKnobs
                           + designtokens::contentBottom;
            if (s.group == 1 || s.group == 5)
                s.height += kCurveOffset;
        }

        layoutSectionControls(s);
    }

    // Reflow each left column so hidden or shorter sections leave no gap.
    int nextY[3] = { kBodyTop, kBodyTop, kBodyTop };
    for (auto& s : sections)
    {
        if (s.column < 0 || s.column > 2 || !s.visible)
            continue;
        s.y = nextY[s.column];
        const int next = s.y + s.height + designtokens::sectionGap;
        if (currentVoice == 5 && s.group == 0)
        {
            // Two-column HI-HAT card: columns 0 and 1 continue below it; the
            // third column (FILTER/MIX/VOICE MIXER) stays at the top.
            nextY[0] = next;
            nextY[1] = next;
        }
        else
        {
            nextY[s.column] = next;
        }
        s.frame->setBounds(s.x, s.y, s.width, s.height);
    }

    // Nudge the LFO card down to the common bottom edge when it is only a
    // small step away (regular voice pages: 8 px). Columns with a large
    // natural gap (e.g. Hi-Hat) stay as they are; SCOPE is never stretched.
    const int voiceBottom = kBodyTop + kBodyHeight - 6;
    for (auto& s : sections)
    {
        if (s.visible && s.group == 6)
        {
            const int deficit = voiceBottom - (s.y + s.height);
            if (deficit > 0 && deficit <= 40)
            {
                s.height += deficit;
                s.frame->setBounds (s.x, s.y, s.width, s.height);
                layoutSectionControls (s);
            }
        }
    }
    if (scopeSection != nullptr)
    {
        int colBottom = kBodyTop;
        for (const auto& s : sections)
            if (s.visible && s.column == 0)
                colBottom = jmax(colBottom, s.y + s.height);
        scopeSection->setBounds(designtokens::edgeMargin,
                                colBottom + designtokens::sectionGap,
                                designtokens::columnWidth, kScopeHeight);
        scopeSection->setVoice(currentVoice);
    }

    if (mixerFrame != nullptr)
    {
        int colBottom = kBodyTop;
        for (const auto& s : sections)
            if (s.visible && s.column == 2)
                colBottom = jmax(colBottom, s.y + s.height);
        const int mixerX = designtokens::edgeMargin
                           + 2 * (designtokens::columnWidth
                                  + designtokens::columnGap);
        const int mixerY = colBottom + designtokens::sectionGap;
        const int buttonY = kBodyTop + kBodyHeight - 6 - 28;
        const int minMixerH = designtokens::contentTop + kMixerFaderH + 18;
        const int mixerH = jmax(minMixerH,
                                buttonY - designtokens::sectionGap - mixerY);
        mixerFrame->setBounds(mixerX, mixerY, designtokens::columnWidth, mixerH);
        layoutMixer();
        copyButton.setBounds(mixerX, buttonY, 108, 28);
        pasteButton.setBounds(mixerX + 116, buttonY, 108, 28);
    }

    updatePageVisibility();
    refreshMorphPreview();
}

void SchlagEditorComponent::layoutSectionControls(VoiceSection& s)
{
    const int contentX = designtokens::sectionInsetX;

    // Hi-Hat two-column card: shared OSC left, AEG right (white Decay Closed
    // curve + red Decay Open curve, Attack / Dec CL / Slope / Dec Op knobs).
    if (currentVoice == 5 && s.group == 0 && s.hatAegCount > 0)
    {
        const int halfGap = designtokens::columnGap;
        const int halfW = (s.width - 2 * contentX - halfGap) / 2;
        const int oscX = contentX;
        const int aegX = oscX + halfW + halfGap;

        const int oscGap = designtokens::knobRowGap2;
        const int oscColW = (halfW - 2 * oscGap) / 3;
        for (int i = 0; i < s.hatOscCount; ++i)
        {
            const int col = i % 3;
            const int row = i / 3;
            const int x = oscX + col * (oscColW + oscGap);
            const int y = designtokens::contentTop
                          + row * (designtokens::rowKnobs + oscGap);
            const auto& c = s.controls[(size_t) i];
            c.comp->setBounds (x, y, oscColW,
                               c.isChoice ? 46 : designtokens::rowKnobs);
        }

        aegCurve.setBounds (aegX, designtokens::contentTop, halfW, kCurveHeight);
        const int gap = designtokens::knobRowGap2;
        const int colW = (halfW - 3 * gap) / 4;
        const int y = designtokens::contentTop + kCurveOffset;
        const int start = s.hatOscCount;
        for (int i = 0; i < s.hatAegCount; ++i)
        {
            const int index = start + i;
            if (index >= (int) s.controls.size())
                break;
            auto& c = s.controls[(size_t) index];
            c.comp->setBounds (aegX + i * (colW + gap), y, colW,
                               c.isChoice ? 46 : designtokens::rowKnobs);
        }
        return;
    }

    const bool hasCurve = s.group == 1 || s.group == 5;
    if (hasCurve)
    {
        const juce::Rectangle<int> curveBounds (
            contentX, designtokens::contentTop,
            s.width - 2 * contentX, kCurveHeight);
        if (s.group == 1)
            aegCurve.setBounds (curveBounds);
        else
            filterCurve.setBounds (curveBounds);
    }

    const int cols = s.group == 1
                         ? ((int) s.controls.size() >= 4 ? 4 : 3)
                         : 3;
    const int gap = designtokens::knobRowGap2;
    const int rowGap = s.group == 2 ? 16 : gap;
    const int colW = (designtokens::columnWidth
                      - 2 * designtokens::sectionInsetX
                      - (cols - 1) * gap) / cols;
    const int curveOffset = hasCurve ? kCurveOffset : 0;

    for (int i = 0; i < (int) s.controls.size(); ++i)
    {
        const int col = i % cols;
        const int row = i / cols;
        const int x = contentX + col * (colW + gap);
        const int y = designtokens::contentTop + curveOffset
                      + row * (designtokens::rowKnobs + rowGap);
        const int h = s.controls[(size_t) i].isChoice ? 46 : designtokens::rowKnobs;
        s.controls[(size_t) i].comp->setBounds(x, y, colW, h);
    }
}
