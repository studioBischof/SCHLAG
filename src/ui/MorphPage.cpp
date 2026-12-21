#include "MorphPage.h"

using namespace juce;
using namespace klangtheme;
using namespace polyui;
using namespace schlagui;

MorphPage::MorphPage(AudioProcessorValueTreeState& state) : apvts(state)
{
    onToggle = std::make_unique<MacroSixToggle>(apvts, "morphOn", "");
    onToggle->setLabelVisible(false);
    addAndMakeVisible(*onToggle);
    const float titleW = GlyphArrangement::getStringWidth(
        klangSectionTitleFont(), "MORPH");
    onToggle->setBounds(roundToInt(titleW) + 14, 2, 90, 28);

    const auto presets = factoryPresetNames();
    addKitCard(0, "KIT A", "morphKitA", presets);
    addKitCard(1, "KIT B", "morphKitB", presets);
    addMorphCard();

    saveMorphButton.setButtonText("SAVE MORPH AS NEW PRESET");
    saveMorphButton.setDrawsBox(true);
    saveMorphButton.setCalmText(false);
    saveMorphButton.setV05MaxFontHeight(9.5f);
    saveMorphButton.onClick = [this]
    {
        // Saving bakes the morphed sound into a new preset; the new preset
        // has Morph off again.
        if (auto* p = apvts.getParameter("morph"))
            p->setValueNotifyingHost(p->convertTo0to1(0.0f));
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
        p->setValueNotifyingHost(p->convertTo0to1((float) next));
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
    auto* choiceRaw = choice.get();
    choice->setLabelVisible(false);
    card->addAndMakeVisible(*choice);
    choice->setBounds(12, 36, 144, 28);
    choice->setOnShowPopup([this, paramId, target = &choiceRaw->comboBox()]
    {
        auto menu = makeFactoryPresetMenu();
        menu.showMenuAsync(
            PopupMenu::Options().withTargetComponent(target),
            [this, paramId](int result)
            {
                if (result <= 0)
                    return;
                if (auto* p = dynamic_cast<AudioParameterChoice*>(
                        apvts.getParameter(paramId)))
                    p->setValueNotifyingHost(
                        p->convertTo0to1((float) (result - 1)));
            });
    });
    controls.push_back(std::move(choice));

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

void MorphPage::addMorphCard()
{
    auto* card = addCard("MORPH", 480);
    auto knob = std::make_unique<MacroSixKnob>(
        apvts, "morph", "Morph", MacroSixKnobStyle::Rotary);
    card->addAndMakeVisible(*knob);
    knob->setBounds(72, 44, 80, 80);
    controls.push_back(std::move(knob));

    card->addAndMakeVisible(saveMorphButton);
    saveMorphButton.setBounds(12, 148, 200, 28);
}
