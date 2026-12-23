#include "MorphPage.h"

#include "SchlagController.h"
#include "SchlagParameters.h"
#include "model/Morph.h"
#include "model/PresetManager.h"
#include "model/RandomKit.h"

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

// Morph ON/OFF toggle: the shared MacroSixToggle attachment has no undo
// manager, so wrap its click into its own transaction (and flush at once).
class MorphOnToggle : public MacroSixToggle
{
public:
    explicit MorphOnToggle (juce::AudioProcessorValueTreeState& state)
        : MacroSixToggle (state, "morphOn", ""), apvts (state)
    {
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        beginUndoTransaction (apvts, "Morph On");
        MacroSixToggle::mouseDown (e);
        apvts.copyState();
    }

private:
    juce::AudioProcessorValueTreeState& apvts;
};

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

inline void ensureMorphOnForLocalGesture (juce::AudioProcessorValueTreeState& apvts)
{
    const auto* morphOn = apvts.getRawParameterValue ("morphOn");
    if (morphOn != nullptr && morphOn->load() <= 0.5f)
        if (auto* on = apvts.getParameter ("morphOn"))
            on->setValueNotifyingHost (on->convertTo0to1 (1.0f));
}

// Vector dice button for "I feel lucky": KLANG rounded button look with a
// drawn die (rounded square outline, four white corner pips, red centre pip).
class LuckyDiceButton : public juce::Button
{
public:
    LuckyDiceButton() : juce::Button ("I feel lucky")
    {
        setTooltip ("I feel lucky - random voices");
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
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
    onToggle = std::make_unique<MorphOnToggle>(apvts);
    onToggle->setLabelVisible(false);
    addAndMakeVisible(*onToggle);
    const float titleW = GlyphArrangement::getStringWidth(
        klangSectionTitleFont(), "MORPH");
    onToggle->setBounds(roundToInt(titleW) + 14, 2, 90, 28);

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

    // "I feel lucky" belongs to the Morph section: while Morph is switched
    // off the dice is disabled too.
    if (auto* param = apvts.getParameter("morphOn"))
    {
        morphOnAttachment = std::make_unique<ParameterAttachment>(
            *param,
            [this](float v)
            {
                if (diceButton != nullptr)
                {
                    const bool enabled = v > 0.5f;
                    if (diceButton->isEnabled() != enabled)
                    {
                        diceButton->setEnabled (enabled);
                        diceButton->repaint();
                    }
                }
            },
            nullptr);
        morphOnAttachment->sendInitialUpdate();
    }

    saveMorphButton.setButtonText("Save Morph to Kit A");
    saveMorphButton.setDrawsBox(true);
    saveMorphButton.setCalmText(false);
    saveMorphButton.setV05MaxFontHeight(9.5f);
    saveMorphButton.onClick = [this]
    {
        // Bake the morphed sound into the base parameters (Kit A), reset the
        // morph amount and switch Morph off; the current preset name stays.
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
    g.setFont(klangSectionTitleFont());
    g.setColour(color::text::primaryWhite);
    g.drawText("MORPH", 0, designtokens::titleInsetY, 220,
               designtokens::titleTextHeight,
               Justification::centredLeft, false);
}

MacroSixSectionFrame* MorphPage::addCard(const String& title, int x)
{
    auto frame = std::make_unique<MacroSixSectionFrame>(title);
    frame->setInterceptsMouseClicks(false, true);
    addAndMakeVisible(*frame);
    frame->setBounds(x, 48, 224, 190);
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
    auto* card = addCard(title, index * 240);

    auto knob = std::make_unique<MacroSixKnob>(
        apvts, paramId, "Select", MacroSixKnobStyle::Rotary);
    knob->setValueLabels(presets);
    card->addAndMakeVisible(*knob);
    knob->setBounds(80, 78, 64, 78);
    controls.push_back(std::move(knob));

    auto choice = std::make_unique<MacroSixChoice>(apvts, paramId, "Preset");
    choice->setSortedItems(true);
    choice->setLabelVisible(false);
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
    auto* card = addCard("RANDOM", 480);

    // "I feel lucky" dice centered in the card; the voice selection switches
    // below only filter this random function.
    auto dice = std::make_unique<LuckyDiceButton>();
    auto* diceRaw = dice.get();
    diceButton = diceRaw;
    card->addAndMakeVisible(*diceRaw);
    diceRaw->setBounds(83, 32, 58, 58);
    diceRaw->onClick = [this, diceRaw]
    {
        // Morph section off -> the random effect is off too.
        const auto* morphOn = apvts.getRawParameterValue ("morphOn");
        if (morphOn != nullptr && morphOn->load() <= 0.5f)
            return;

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
        button->setButtonText(voiceLabels[i]);
        button->setDrawsBox(true);
        button->setCalmText(false);
        button->setV05MaxFontHeight(8.5f);
        button->setClickingTogglesState(false);
        button->setV05SegmentGroup(i, 6, false);
        auto* raw = button.get();
        card->addAndMakeVisible(*raw);
        raw->setBounds(14 + i * 33, 126, 31, 20);

        const String paramId = "morphVoice" + String(i + 1);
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
    auto* card = addCard("VOICE MORPH", 0);
    card->setBounds(0, 252, 704, 190);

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
        ensureMorphOnForLocalGesture(apvts);
    };
    card->addAndMakeVisible(*masterKnob);
    masterKnob->setBounds(20, 60, 76, 68);
    controls.push_back(std::move(masterKnob));

    auto masterCaption = std::make_unique<MasterCaption>();
    card->addAndMakeVisible(*masterCaption);
    masterCaption->setBounds(20, 128, 76, 14);
    controls.push_back(std::move(masterCaption));

    card->addAndMakeVisible(saveMorphButton);
    saveMorphButton.setBounds(12, 150, 112, 28);

    static const char* voiceLabels[6] = { "DR1", "DR2", "DR3", "SNR", "CYM", "HAT" };
    for (int i = 0; i < 6; ++i)
    {
        const int x = 118 + i * 98;
        auto knob = std::make_unique<MacroSixKnob>(
            apvts, "voiceMorph" + String(i + 1), voiceLabels[i],
            MacroSixKnobStyle::Rotary);
        knob->onUserValueChange = [this](double, double)
        {
            ensureMorphOnForLocalGesture(apvts);
        };
        knob->setBounds(x, 60, 76, 82);
        card->addAndMakeVisible(*knob);
        controls.push_back(std::move(knob));
    }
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
