#include "MorphPage.h"

#include "SchlagController.h"
#include "SchlagTexts.h"
#include "SchlagParameters.h"
#include "model/Morph.h"
#include "model/RandomKit.h"
#include "model/VoiceEngines.h"

using namespace juce;
using namespace klangtheme;
using namespace polyui;
using namespace schlagui;

namespace
{
// Starts a fresh undo transaction for one user action, after flushing any
// pending parameter edits into the previous transaction.
inline void beginUndoTransaction (juce::AudioProcessorValueTreeState& apvts,
                                  const juce::String& name)
{
    apvts.copyState();
    if (apvts.undoManager != nullptr)
        apvts.undoManager->beginNewTransaction (name);
}

// Selected-Voices button on the RANDOM card: click toggles it immediately,
// and dragging across the row paints the same target state (ON or OFF) onto
// every button crossed.
class RandomVoiceButton : public MacroSixPushButton
{
public:
    explicit RandomVoiceButton (const juce::String& text)
        : MacroSixPushButton (text)
    {
    }

    int voiceIndex = 0;
    std::function<void(RandomVoiceButton&, bool)> onPaint;
    std::function<void()> onGestureEnd;

    void mouseDown (const juce::MouseEvent&) override
    {
        if (! isEnabled())
            return;
        painting = true;
        paintOn = ! getToggleState();
        applyPaint (*this, paintOn);
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (! painting)
            return;
        auto* parent = getParentComponent();
        if (parent == nullptr)
            return;
        const auto pos = e.getEventRelativeTo (parent).position;
        for (auto* child : parent->getChildren())
        {
            if (auto* button = dynamic_cast<RandomVoiceButton*> (child))
                if (button->getBounds().contains (pos.roundToInt()))
                    if (button->getToggleState() != paintOn)
                        applyPaint (*button, paintOn);
        }
    }

    void mouseUp (const juce::MouseEvent&) override
    {
        if (! painting)
            return;
        painting = false;
        if (onGestureEnd != nullptr)
            onGestureEnd();
    }

private:
    void applyPaint (RandomVoiceButton& button, bool on)
    {
        if (button.onPaint != nullptr)
            button.onPaint (button, on);
        else
            button.setToggleState (on, juce::dontSendNotification);
    }

    bool painting = false;
    bool paintOn = false;
};

// Red "Master" caption under the Master morph knob (matches the knob caption
// font of the individual voices, in the theme's accent red).
class MasterCaption : public juce::Component
{
public:
    MasterCaption()
    {
        setInterceptsMouseClicks (false, false);
    }

    void paint (juce::Graphics& g) override
    {
        g.setFont (Font (klangfont::options (designtokens::typography::heading,
                                             Font::bold)));
        g.setColour (klangtheme::color::accent::red);
        g.drawText ("Master", getLocalBounds(), Justification::centred, false);
    }
};

// Vector dice button for "I feel lucky": KLANG rounded button look with a
// drawn die (rounded square outline, four white corner pips, red centre pip).
class LuckyDiceButton : public juce::Button
{
public:
    LuckyDiceButton() : juce::Button ("I feel lucky")
    {
        schlag::tooltips::apply (*this, "luckyDice");
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
        setTitle ("I feel lucky");
        setDescription ("Randomize the selected voices");
    }

    void paintButton (juce::Graphics& g, bool highlighted, bool down) override
    {
        g.setOpacity (isEnabled() ? 1.0f : 0.35f);
        const auto r = getLocalBounds().toFloat().reduced (0.5f);
        const auto fill = down
                              ? klangtheme::buttonPressedFill()
                              : (highlighted ? klangtheme::buttonActiveFill()
                                             : klangtheme::buttonFill());
        g.setColour (fill);
        g.fillRoundedRectangle (r, 4.0f);
        g.setColour (klangtheme::color::border::hairline);
        g.drawRoundedRectangle (r.reduced (0.5f), 4.0f,
                                klangtheme::geometry::strokeHairline);

        const float dieSize = jmin (r.getWidth(), r.getHeight()) * 0.58f;
        const auto die = Rectangle<float> (dieSize, dieSize).withCentre (r.getCentre());
        g.setColour (klangtheme::color::text::primaryWhite);
        g.drawRoundedRectangle (die, 3.0f, 1.55f);

        const float pipR = jmax (1.3f, dieSize * 0.095f);
        const float inset = dieSize * 0.27f;
        const float left = die.getX() + inset;
        const float right = die.getRight() - inset;
        const float top = die.getY() + inset;
        const float bottom = die.getBottom() - inset;
        const Point<float> corners[4] = {
            { left, top }, { right, top }, { left, bottom }, { right, bottom }
        };
        g.setColour (klangtheme::color::text::primaryWhite);
        for (const auto& c : corners)
            g.fillEllipse (c.x - pipR, c.y - pipR, pipR * 2.0f, pipR * 2.0f);

        g.setColour (klangtheme::color::accent::red);
        g.fillEllipse (die.getCentreX() - pipR, die.getCentreY() - pipR,
                       pipR * 2.0f, pipR * 2.0f);
    }
};

// UI-only status entry for the KIT A preset selector ("RANDOM" after a dice
// roll, "Saved Morph Kit" after Save Morph to Kit A). Sits over the combo box
// without intercepting mouse clicks, so the real selector still opens
// underneath.
class KitAStatusOverlay : public juce::Component
{
public:
    KitAStatusOverlay()
    {
        setInterceptsMouseClicks (false, false);
        setVisible (false);
    }

    void setStatusText (const juce::String& newText)
    {
        statusText = newText;
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        const auto bounds = getLocalBounds().toFloat();
        g.setColour (klangtheme::dropdownFill());
        g.fillRoundedRectangle (bounds, klangtheme::geometry::radiusControl);
        g.setColour (klangtheme::color::border::hairline);
        g.drawRoundedRectangle (bounds.reduced (0.5f),
                                klangtheme::geometry::radiusControl,
                                klangtheme::geometry::strokeHairline);

        const float cx = (float) getWidth() - 14.0f;
        const float cy = bounds.getCentreY();
        Path arrow;
        arrow.startNewSubPath (cx - 4.0f, cy - 2.0f);
        arrow.lineTo (cx, cy + 2.0f);
        arrow.lineTo (cx + 4.0f, cy - 2.0f);
        g.setColour (polytheme::accent);
        g.strokePath (arrow, PathStrokeType (klangtheme::knob::pointerThickness,
                                             PathStrokeType::curved,
                                             PathStrokeType::rounded));

        g.setColour (klangtheme::color::text::primaryWhite);
        g.setFont (Font (klangfont::options (
            klangtheme::typography::base
            * klangtheme::typography::valueControlScale)));
        g.drawFittedText (statusText, 8, 1, getWidth() - 28, getHeight() - 2,
                          Justification::centredLeft, 1, 0.8f);
    }

private:
    juce::String statusText { "RANDOM" };
};
} // namespace

MorphPage::MorphPage(AudioProcessorValueTreeState& state,
                     SchlagController* controllerIn,
                     std::function<void()> onPresetsChangedIn,
                     std::function<void()> onRandomPresetIn)
    : apvts(state),
      controller(controllerIn),
      onPresetsChanged(std::move(onPresetsChangedIn)),
      onRandomPreset(std::move(onRandomPresetIn))
{
    const auto presets = schlag::morphPresetNames();
    addKitCard(0, "KIT A", "morphKitA", presets);
    addKitCard(1, "KIT B", "morphKitB", presets);
    addRandomCard();
    addVoiceMorphCard();

    // Selecting / loading another Kit A clears the status display.
    if (auto* param = apvts.getParameter("morphKitA"))
    {
        morphKitAAttachment = std::make_unique<ParameterAttachment>(
            *param,
            [this](float) { clearKitAOverlay(); },
            nullptr);
        morphKitAAttachment->sendInitialUpdate();
    }

    saveMorphButton.setButtonText("Save Morph to Kit A");
    saveMorphButton.setDrawsBox(true);
    saveMorphButton.setCalmText(false);
    saveMorphButton.setV05MaxFontHeight(9.5f);
    saveMorphButton.onClick = [this]
    {
        // Bake the morphed sound into the base parameters (Kit A) and reset the
        // morph amount; the current preset name stays.
        // One complete user action = one undo step.
        beginUndoTransaction (apvts, "Save Morph to Kit A");
        schlag::bakeMorphIntoKitA (apvts);
        apvts.copyState();
        showKitAOverlay ("Saved Morph Kit");
        saveMorphButton.flashFor(150);
    };
}

void MorphPage::paint(Graphics& g)
{
    g.fillAll(color::bg::saturnBlack);
}

void MorphPage::paintOverChildren(Graphics& g)
{
    if (highlightedCards.empty() || ! editorUsesNewTheme() || klangtheme::creamBase)
        return;
    const auto colour = klangtheme::midDarkBase
                            ? klangtheme::sectionHighlight::midDarkTint
                            : klangtheme::sectionHighlight::darkTint;
    const float alpha = klangtheme::midDarkBase
                            ? klangtheme::sectionHighlight::midDarkAlpha
                            : klangtheme::sectionHighlight::darkAlpha;
    g.setColour(colour.withAlpha(alpha));
    for (auto* card : highlightedCards)
        if (card != nullptr)
            g.fillRoundedRectangle(card->getBounds().toFloat(),
                                   klangtheme::geometry::radiusPanel);
}

MacroSixSectionFrame* MorphPage::addCard(const String& title, int x, int y)
{
    auto frame = std::make_unique<MacroSixSectionFrame>(title);
    frame->setInterceptsMouseClicks(false, true);
    addAndMakeVisible(*frame);
    frame->setBounds(x, y, 224, 190);
    auto* raw = frame.get();
    cards.push_back(std::move(frame));
    return raw;
}

void MorphPage::setupSmallButton(MacroSixPushButton& b, const String& text)
{
    b.setButtonText(text);
    b.setDrawsBox(true);
    b.setCalmText(false);
    b.setV05MaxFontHeight(11.0f);
}

void MorphPage::stepPreset(const String& paramId, int delta)
{
    if (auto* p = dynamic_cast<AudioParameterChoice*>(
            apvts.getParameter(paramId)))
    {
        const int count = p->choices.size();
        if (count <= 0)
            return;
        const int next = (p->getIndex() + delta + count) % count;
        beginUndoTransaction (apvts,
                              paramId == "morphKitA" ? "Select Kit A" : "Select Kit B");
        p->setValueNotifyingHost(p->convertTo0to1((float) next));
        apvts.copyState();
    }
}

void MorphPage::addKitCard(int index, const String& title,
                           const String& paramId,
                           const StringArray& presets)
{
    // KIT A is the first column, KIT B the fourth column of the top row;
    // VOICE MORPH spans the two middle columns. Together they form the
    // highlighted primary row of the Morph page.
    auto* card = addCard(title, index == 0 ? 0 : 720, 0);
    card->setPrimarySection(true);
    highlightedCards.push_back(card);

    auto knob = std::make_unique<MacroSixKnob>(
        apvts, paramId, "Select", MacroSixKnobStyle::Rotary);
    knob->setValueLabels(presets);
    schlag::tooltips::apply (*knob, paramId);
    card->addAndMakeVisible(*knob);
    knob->setBounds(80, 78, 64, 78);
    controls.push_back(std::move(knob));

    auto choice = std::make_unique<MacroSixChoice>(apvts, paramId, "Preset");
    choice->setSortedItems(true);
    choice->setLabelVisible(false);
    schlag::tooltips::apply (*choice, paramId);
    card->addAndMakeVisible(*choice);
    choice->setBounds(12, 36, 144, 28);
    controls.push_back(std::move(choice));

    if (index == 0)
    {
        auto overlay = std::make_unique<KitAStatusOverlay>();
        kitAOverlay = overlay.get();
        card->addChildComponent(*kitAOverlay);
        kitAOverlay->setBounds(12, 36, 144, 28);
        kitAOverlay->setVisible(false);
        controls.push_back(std::move(overlay));
    }

    auto prev = std::make_unique<MacroSixPushButton>("<");
    setupSmallButton(*prev, "<");
    schlag::tooltips::apply (*prev, index == 0 ? "morphKitAPrev" : "morphKitBPrev");
    card->addAndMakeVisible(*prev);
    prev->setBounds(160, 36, 24, 28);
    prev->onClick = [this, paramId, raw = prev.get()]
    {
        stepPreset(paramId, -1);
        raw->flashFor(120);
    };
    controls.push_back(std::move(prev));

    auto next = std::make_unique<MacroSixPushButton>(">");
    setupSmallButton(*next, ">");
    schlag::tooltips::apply (*next, index == 0 ? "morphKitANext" : "morphKitBNext");
    card->addAndMakeVisible(*next);
    next->setBounds(188, 36, 24, 28);
    next->onClick = [this, paramId, raw = next.get()]
    {
        stepPreset(paramId, 1);
        raw->flashFor(120);
    };
    controls.push_back(std::move(next));
}

void MorphPage::addRandomCard()
{
    auto* card = addCard("RANDOM", 0, 204);

    // "I feel lucky" dice centered in the card; the voice selection switches
    // below only filter this random function.
    auto dice = std::make_unique<LuckyDiceButton>();
    auto* diceRaw = dice.get();
    card->addAndMakeVisible(*diceRaw);
    diceRaw->setBounds(83, 32, 58, 58);
    diceRaw->onClick = [this, diceRaw]
    {
        const uint32_t seed = (uint32_t) juce::Random::getSystemRandom().nextInt()
                              ^ (uint32_t) juce::Time::getMillisecondCounter();
        if (controller != nullptr)
            controller->randomizeKit (seed);
        else
        {
            beginUndoTransaction (apvts, "I feel lucky");
            schlag::randomizeVoices (apvts, seed);
            apvts.copyState();
        }
        if (onRandomPreset != nullptr)
            onRandomPreset();
        showKitAOverlay ("RANDOM");
        diceRaw->repaint();
    };
    controls.push_back (std::move (dice));

    auto luckyLabel = std::make_unique<Label>();
    luckyLabel->setText ("I FEEL LUCKY", dontSendNotification);
    styleCaptionLabel (*luckyLabel);
    luckyLabel->setJustificationType (Justification::centred);
    luckyLabel->setInterceptsMouseClicks (false, false);
    card->addAndMakeVisible (*luckyLabel);
    luckyLabel->setBounds (68, 90, 88, 14);
    controls.push_back (std::move (luckyLabel));

    auto heading = std::make_unique<Label>();
    heading->setText("Selected Voices", dontSendNotification);
    heading->setFont(Font(klangfont::options(8.5f)));
    heading->setColour(Label::textColourId, color::text::mutedGray);
    heading->setJustificationType(Justification::centredLeft);
    heading->setInterceptsMouseClicks(false, false);
    card->addAndMakeVisible(*heading);
    heading->setBounds(12, 112, 200, 12);
    controls.push_back(std::move(heading));

    // One independent OFF/ON toggle per voice (0..5), default all OFF.
    // Clicking a button toggles it; dragging across the row paints the same
    // target state (ON or OFF) onto every button crossed.
    static const char* voiceLabels[6] = { "DR1", "DR2", "DR3", "SNR", "CYM", "HAT" };
    for (int i = 0; i < 6; ++i)
    {
        auto button = std::make_unique<RandomVoiceButton>(voiceLabels[i]);
        button->voiceIndex = i;
        randomVoiceButtons[(size_t) i] = button.get();
        button->setButtonText(voiceLabels[i]);
        button->setDescription("Include voice in randomize selection");
        button->setDrawsBox(true);
        button->setCalmText(false);
        button->setV05MaxFontHeight(8.5f);
        button->setClickingTogglesState(false);
        button->setV05SegmentGroup(i, 6, false);
        // Independent OFF/ON toggles: hover arrows flip the hovered voice
        // itself instead of walking a radio-style segment group.
        button->getProperties().set("arrowToggleSelf", true);
        auto* raw = button.get();
        const String paramId = "morphVoice" + String(i + 1);
        schlag::tooltips::apply (*raw, paramId);
        card->addAndMakeVisible(*raw);
        raw->setBounds(14 + i * 33, 126, 31, 20);

        if (auto* param = apvts.getParameter(paramId))
        {
            voiceAttachments[(size_t) i] = std::make_unique<ParameterAttachment>(
                *param,
                [raw] (float v)
                {
                    raw->setToggleState(v > 0.5f, dontSendNotification);
                    raw->repaint();
                },
                nullptr);
            voiceAttachments[(size_t) i]->sendInitialUpdate();

            raw->onPaint = [this] (RandomVoiceButton& button, bool on)
            {
                applyRandomVoice (button.voiceIndex, on, &button);
            };
            raw->onGestureEnd = [this] { endRandomVoiceGesture(); };
            // Fallback for programmatic clicks (click() / accessibility /
            // tests); real mouse input is handled by mouseDown/mouseDrag.
            raw->onClick = [this, raw]
            {
                applyRandomVoice (raw->voiceIndex, ! raw->getToggleState(), raw);
                endRandomVoiceGesture();
            };
        }
        controls.push_back(std::move(button));
    }
    refreshVoiceLabels();
}

void MorphPage::refreshVoiceLabels()
{
    const auto engines = schlag::voiceEnginesFromApvts (apvts);
    for (int i = 0; i < 6; ++i)
    {
        const auto label = schlag::voiceEngineMorphLabel (
            i, engines[(size_t) i]);
        if (voiceMorphKnobs[(size_t) i] != nullptr)
            voiceMorphKnobs[(size_t) i]->setTitleText (label);
        if (randomVoiceButtons[(size_t) i] != nullptr)
        {
            randomVoiceButtons[(size_t) i]->setButtonText (label);
            randomVoiceButtons[(size_t) i]->repaint();
        }
    }
}

void MorphPage::applyRandomVoice (int voiceIndex, bool on, juce::Button* button)
{
    if (voiceIndex < 0 || voiceIndex >= 6)
        return;

    const String paramId = "morphVoice" + String(voiceIndex + 1);
    auto* param = apvts.getParameter(paramId);
    if (param == nullptr)
        return;

    auto* choice = dynamic_cast<AudioParameterChoice*>(param);
    const bool current = choice != nullptr && choice->getIndex() != 0;
    if (button != nullptr)
    {
        button->setToggleState(on, dontSendNotification);
        button->repaint();
    }
    if (current == on)
        return;

    if (! randomVoiceGestureActive)
    {
        beginUndoTransaction (apvts, "Random Voices");
        randomVoiceGestureActive = true;
    }
    param->setValueNotifyingHost(param->convertTo0to1(on ? 1.0f : 0.0f));
}

void MorphPage::endRandomVoiceGesture()
{
    if (! randomVoiceGestureActive)
        return;
    apvts.copyState();
    randomVoiceGestureActive = false;
}

void MorphPage::addVoiceMorphCard()
{
    // The VOICE MORPH section spans the middle two columns (464 px) between
    // KIT A (col 1) and KIT B (col 4).
    auto* card = addCard("VOICE MORPH", 240, 0);
    card->setBounds(240, 0, 464, 190);
    card->setPrimarySection(true);
    highlightedCards.push_back(card);
    morphCard = card;

    // Master morph knob on the left moves all six voice amounts together
    // (0..100 %); individual voice knobs can still deviate afterwards.
    auto masterKnob = std::make_unique<MacroSixKnob>(
        apvts, "morph", "Master", MacroSixKnobStyle::Rotary);
    masterKnob->setLabelVisible(false);
    masterKnob->onUserValueChange = [this](double, double newValue)
    {
        const int percent = jlimit(0, 100, (int) std::lround(newValue));
        for (int voice = 1; voice <= 6; ++voice)
        {
            const String paramId = "voiceMorph" + String(voice);
            const auto* raw = apvts.getRawParameterValue(paramId);
            if (raw != nullptr
                && std::abs((double) raw->load() - (double) percent) < 0.001)
                continue;
            if (auto* param = apvts.getParameter(paramId))
                param->setValueNotifyingHost(param->convertTo0to1((float) percent));
        }
    };
    schlag::tooltips::apply (*masterKnob, "morph");
    card->addAndMakeVisible(*masterKnob);
    masterKnob->setBounds(18, 60, 76, 68);
    controls.push_back(std::move(masterKnob));

    auto masterCaption = std::make_unique<MasterCaption>();
    card->addAndMakeVisible(*masterCaption);
    masterCaption->setBounds(18, 128, 76, 14);
    controls.push_back(std::move(masterCaption));

    card->addAndMakeVisible(saveMorphButton);
    schlag::tooltips::apply (saveMorphButton, "saveMorph");
    // Centred in the lower row of the VOICE MORPH section.
    saveMorphButton.setBounds((464 - 112) / 2, 150, 112, 28);

    static const char* voiceLabels[6] = { "DR1", "DR2", "DR3", "SNR", "CYM", "HAT" };
    // Six compact voice knobs fit the narrowed two-column section beside the
    // Master knob across the full row.
    for (int i = 0; i < 6; ++i)
    {
        const int x = 106 + i * 58;
        const String voiceMorphId = "voiceMorph" + String(i + 1);
        auto knob = std::make_unique<MacroSixKnob>(
            apvts, voiceMorphId, voiceLabels[i],
            MacroSixKnobStyle::Rotary);
        schlag::tooltips::apply (*knob, voiceMorphId);
        voiceMorphKnobs[(size_t) i] = knob.get();
        knob->setBounds(x, 60, 54, 82);
        card->addAndMakeVisible(*knob);
        controls.push_back(std::move(knob));
    }
    refreshVoiceLabels();
}

void MorphPage::showKitAOverlay (const juce::String& text)
{
    if (auto* overlay = dynamic_cast<KitAStatusOverlay*> (kitAOverlay))
    {
        overlay->setStatusText (text);
        overlay->setVisible (true);
        overlay->repaint();
    }
}

void MorphPage::clearKitAOverlay()
{
    if (kitAOverlay != nullptr && kitAOverlay->isVisible())
    {
        kitAOverlay->setVisible (false);
        kitAOverlay->repaint();
    }
}
