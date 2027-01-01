#include "SeqPage.h"

#include "SchlagTexts.h"
#include "model/LockTargets.h"
#include "model/PresetManager.h"
#include "model/VoiceDestinations.h"
#include "model/VoiceEngines.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <utility>
#include <vector>

using namespace juce;
using namespace klangtheme;
using namespace polyui;
using namespace schlagui;

namespace
{
// Track-row controls: keep a clear 16 px gap between the length box and the
// step grid so length drags can be started safely.
constexpr int kTrackLabelX = 2;
constexpr int kTrackLabelW = 38;
constexpr int kTrackSoloX = 42;
constexpr int kTrackMuteX = 60;
constexpr int kTrackLengthX = 78;
constexpr int kTrackLengthW = 18;
constexpr int kTrackToggleW = 16;

// Flat face with the raised edge used by active steps and detail-lane bars:
// darker outline, light top bevel and dark lower edge.
void paintRimmedBar(Graphics& g, Rectangle<float> r, Colour colour,
                    float alpha, float radius, bool subduedLowerEdge)
{
    g.setColour(colour.withAlpha(alpha));
    g.fillRoundedRectangle(r, radius);

    g.setColour(colour.withMultipliedBrightness(0.52f).withAlpha(
        jmin(1.0f, alpha * 0.9f)));
    g.drawRoundedRectangle(r.reduced(0.5f), radius, 1.0f);

    if (r.getWidth() > 5.0f && r.getHeight() > 6.0f)
    {
        g.setColour(juce::Colours::white.withAlpha(0.42f * alpha));
        g.fillRoundedRectangle(
            Rectangle<float>(r.getX() + 2.0f, r.getY() + 1.1f,
                             r.getWidth() - 4.0f, 1.0f),
            0.6f);
        g.setColour(juce::Colours::black.withAlpha(
            subduedLowerEdge ? 0.08f : 0.22f * alpha));
        g.fillRoundedRectangle(
            Rectangle<float>(r.getX() + 2.0f, r.getBottom() - 1.9f,
                             r.getWidth() - 4.0f, 0.9f),
            0.5f);
    }
}

// Sequencer LOCK 1/2 parameter menu: same engine-aware grouping as the
// modulation destination menus (voices in slot order, sections and entries
// alphabetically), with the folderless entries alphabetically below.
PopupMenu makeLockTargetPopup(int currentIndex,
                              const std::array<int, 6>& engines)
{
    PopupMenu menu;
    menu.setLookAndFeel(&editorLookAndFeel());

    auto addItem = [currentIndex](PopupMenu& target, int choiceIndex,
                                  const String& label)
    {
        if (choiceIndex < 0 || choiceIndex >= schlag::kLockTargetCount)
            return;
        target.addItem(choiceIndex + 1, label, true, choiceIndex == currentIndex);
    };

    for (int slot = 0; slot < 6; ++slot)
    {
        const int engine = engines[(size_t) slot];
        const auto entries = schlag::voiceDestinationEntries(slot, engine, true);
        if (entries.empty())
            continue;

        PopupMenu voiceMenu;
        std::vector<String> sectionNames;
        for (const auto& entry : entries)
            if (std::find(sectionNames.begin(), sectionNames.end(), entry.section)
                == sectionNames.end())
                sectionNames.push_back(entry.section);
        std::stable_sort(sectionNames.begin(), sectionNames.end(),
                         [](const String& a, const String& b)
                         {
                             return a.compareIgnoreCase(b) < 0;
                         });

        for (const auto& sectionName : sectionNames)
        {
            std::vector<const schlag::VoiceDestinationEntry*> items;
            for (const auto& entry : entries)
                if (entry.section == sectionName)
                    items.push_back(&entry);
            std::stable_sort(items.begin(), items.end(),
                             [](const auto* a, const auto* b)
                             {
                                 return a->label.compareIgnoreCase(b->label) < 0;
                             });
            PopupMenu sectionMenu;
            for (const auto* entry : items)
            {
                const int choice = schlag::lockChoiceForVoiceParam(slot,
                                                                   entry->param);
                if (choice < 0)
                    continue;
                sectionMenu.addItem(choice + 1, entry->label, true,
                                    choice == currentIndex);
            }
            if (sectionMenu.getNumItems() > 0)
                voiceMenu.addSubMenu(sectionName, sectionMenu);
        }
        if (voiceMenu.getNumItems() > 0)
            menu.addSubMenu(schlag::voiceDestinationFolderLabel(slot, engine),
                            voiceMenu);
    }

    std::vector<int> leaves;
    for (int index : { 0, 1, 38, 39, 40, 41 })
        if (index >= 0 && index < schlag::kLockTargetCount)
            leaves.push_back(index);
    std::stable_sort(leaves.begin(), leaves.end(), [engines](int a, int b)
    {
        return schlag::lockTargetDisplayLabel(a, engines)
                   .compareIgnoreCase(schlag::lockTargetDisplayLabel(b, engines)) < 0;
    });
    for (int index : leaves)
        addItem(menu, index, schlag::lockTargetDisplayLabel(index, engines));

    return menu;
}

struct SeqOptionRowLayout
{
    int kitLabelX = 134;
    int kitLabelW = 112;
    int kitButtonsX = 254;
    int noteLabelX = 374;
    int noteLabelW = 102;
    int noteButtonsX = 484;
};

// Shared top-row geometry: captions sit right next to their OFF/ON pairs
// with the usual text-to-control gap, independent of the caption length.
SeqOptionRowLayout seqOptionRowLayout()
{
    const Font captionFont (klangfont::options (9.0f, Font::bold));
    const auto textWidth = [&captionFont] (const String& text)
    {
        return (int) std::ceil (GlyphArrangement::getStringWidth (captionFont, text));
    };

    constexpr int captionGap = 8; // caption -> its OFF/ON pair
    constexpr int groupGap = 16;  // pair -> next caption
    constexpr int pairWidth = 2 * 52;

    SeqOptionRowLayout layout;
    layout.kitLabelX = 134;
    layout.kitLabelW = textWidth ("PRESETS CHANGE KITS") + 2;
    layout.kitButtonsX = layout.kitLabelX + layout.kitLabelW + captionGap;
    layout.noteLabelX = layout.kitButtonsX + pairWidth + groupGap;
    layout.noteLabelW = textWidth ("PRESETS SET NOTES") + 2;
    layout.noteButtonsX = layout.noteLabelX + layout.noteLabelW + captionGap;
    return layout;
}
} // namespace

PatternPage::PatternPage(AudioProcessorValueTreeState& state,
                         SchlagController* controllerIn)
    : apvts(state), controller(controllerIn)
{
    patternBox.setLookAndFeel(&editorLookAndFeel());
    patternBox.setColour(ComboBox::backgroundColourId, color::surface::controlWell);
    patternBox.setColour(ComboBox::textColourId, color::text::primaryWhite);
    patternBox.setColour(ComboBox::outlineColourId, color::border::hairline);
    patternBox.setColour(ComboBox::arrowColourId, polytheme::accent);
    for (int i = 0; i < schlag::kNumPatterns; ++i)
        patternBox.addItem("PATTERN " + String(i + 1).paddedLeft('0', 2), i + 1);
    patternBox.setSelectedId(patternIndex + 1, dontSendNotification);
    patternBox.onChange = [this]
    {
        const int selected = patternBox.getSelectedItemIndex();
        if (selected < 0 || selected >= schlag::kNumPatterns)
            return;
        patternIndex = selected;
        pendingPatternSelection = selected;
        playheads.fill(0);
        if (auto* model = activeModel())
        {
            model->requestPattern(patternIndex, true);
            refreshFromModel();
        }
        updatePatternLabel();
        repaint();
    };
    schlag::tooltips::applyWithProvider (patternBox, "patternBox",
        [this]() -> juce::String
        {
            if (auto* model = activeModel())
            {
                const int active = model->activePattern() % schlag::kNumPatterns;
                const int pending = model->pendingPattern() % schlag::kNumPatterns;
                const String activeText =
                    String(active + 1).paddedLeft('0', 2);

                if (pending != active)
                {
                    String dynamic = schlag::tooltips::text("patternLabelPending");
                    if (dynamic.isNotEmpty())
                        return dynamic.replace("{active}", activeText)
                                      .replace("{pending}", String(pending + 1).paddedLeft('0', 2));
                }

                String dynamic = schlag::tooltips::text("patternLabel");
                if (dynamic.isNotEmpty())
                    return dynamic.replace("{active}", activeText);
            }
            return schlag::tooltips::text("patternBox");
        });
    patternBox.setTitle("Pattern");
    patternBox.setDescription("Sequencer pattern selection");
    addAndMakeVisible(patternBox);

    auto setupButton = [this](MacroSixPushButton& b, const String& text)
    {
        b.setButtonText(text);
        b.setDrawsBox(true);
        b.setCalmText(false);
        b.setV05MaxFontHeight(10.5f);
        addAndMakeVisible(b);
    };

    setupButton(prevButton, "<");
    setupButton(nextButton, ">");
    setupButton(loadPatternButton, "LOAD");
    setupButton(savePatternButton, "SAVE");
    setupButton(copyPatternButton, "COPY");
    setupButton(pastePatternButton, "PASTE");
    // COPY / PASTE sit to the right of LOAD / SAVE.
    setupButton(duplicateButton, "DUPLICATE x2");
    setupButton(halveButton, "HALVE /2");
    setupButton(playButton, "PLAY");
    setupButton(recButton, "REC");
    recButton.setRedDotWhenActive(true);
    setupButton(syncButton, "SYNC");
    setupButton(resetButton, "RESET");
    schlag::tooltips::apply(prevButton, "seqPrev");
    schlag::tooltips::apply(nextButton, "seqNext");
    schlag::tooltips::apply(loadPatternButton, "seqLoad");
    schlag::tooltips::apply(savePatternButton, "seqSave");
    schlag::tooltips::apply(copyPatternButton, "copyPattern");
    schlag::tooltips::apply(pastePatternButton, "pastePattern");
    schlag::tooltips::apply(duplicateButton, "seqDuplicate");
    schlag::tooltips::apply(halveButton, "seqHalve");
    schlag::tooltips::apply(playButton, "seqPlay");
    schlag::tooltips::apply(recButton, "seqRec");
    schlag::tooltips::apply(syncButton, "seqSync");
    schlag::tooltips::apply(resetButton, "seqReset");
    prevButton.setTitle("Previous pattern");
    nextButton.setTitle("Next pattern");
    loadPatternButton.setTitle("Load pattern");
    savePatternButton.setTitle("Save pattern");
    playButton.setTitle("Play");
    recButton.setTitle("Record");
    syncButton.setTitle("Sync to host");
    resetButton.setTitle("Reset pattern");

    const int patternRowY = 4 + rowShift;
    // The pattern row starts at the left page edge; every button shifts with it.
    patternBox.setBounds(0, patternRowY, 114, 26);
    prevButton.setBounds(118, patternRowY, 24, 26);
    nextButton.setBounds(146, patternRowY, 24, 26);
    loadPatternButton.setBounds(174, patternRowY, 42, 26);
    savePatternButton.setBounds(220, patternRowY, 44, 26);
    // Wider breathing room around the grouped actions (SAVE | COPY, PASTE |
    // DUPLICATE x2, HALVE /2 | PLAY) and extra width for DUPLICATE x2.
    copyPatternButton.setBounds(288, patternRowY, 44, 26);
    pastePatternButton.setBounds(336, patternRowY, 46, 26);
    duplicateButton.setBounds(406, patternRowY, 80, 26);
    halveButton.setBounds(490, patternRowY, 58, 26);
    playButton.setBounds(572, patternRowY, 52, 26);
    recButton.setBounds(628, patternRowY, 52, 26);
    syncButton.setBounds(684, patternRowY, 52, 26);
    resetButton.setBounds(56, detailTopPx(), 48, 18);
    pastePatternButton.setEnabled(false);

    prevButton.onClick = [this]
    {
        patternIndex = (patternIndex + 63) % 64;
        pendingPatternSelection = patternIndex;
        if (auto* model = activeModel())
        {
            model->requestPattern(patternIndex, true);
            refreshFromModel();
        }
        updatePatternLabel();
        prevButton.flashFor(120);
        playheads.fill(0);
        repaint();
    };
    nextButton.onClick = [this]
    {
        patternIndex = (patternIndex + 1) % 64;
        pendingPatternSelection = patternIndex;
        if (auto* model = activeModel())
        {
            model->requestPattern(patternIndex, true);
            refreshFromModel();
        }
        updatePatternLabel();
        nextButton.flashFor(120);
        playheads.fill(0);
        repaint();
    };
    loadPatternButton.onClick = [this]
    {
        if (onLoadPattern)
            onLoadPattern();
        loadPatternButton.flashFor(120);
    };
    savePatternButton.onClick = [this]
    {
        if (onSavePattern)
            onSavePattern();
        savePatternButton.flashFor(120);
    };
    copyPatternButton.onClick = [this]
    {
        if (auto* model = activeModel())
        {
            std::lock_guard<std::mutex> lock(model->getMutex());
            patternClipboard = model->pattern(patternIndex);
            pastePatternButton.setEnabled(true);
        }
        copyPatternButton.flashFor(120);
    };
    pastePatternButton.onClick = [this]
    {
        auto* model = activeModel();
        if (model == nullptr || ! patternClipboard.has_value())
            return;
        schlag::PatternBytes next = *patternClipboard;
        bool changed = false;
        {
            std::lock_guard<std::mutex> lock(model->getMutex());
            changed = next != model->pattern(patternIndex);
        }
        if (changed)
        {
            model->beginEdit(patternIndex);
            {
                std::lock_guard<std::mutex> lock(model->getMutex());
                model->pattern(patternIndex) = next;
                cached = next;
            }
            model->markDirty(patternIndex);
        }
        refreshFromModel();
        updatePatternLabel();
        repaint();
        pastePatternButton.flashFor(120);
    };
    auto patternAction = [this](MacroSixPushButton& button, auto&& fn)
    {
        button.onClick = [this, &button, fn = std::forward<decltype(fn)>(fn)]
        {
            if (auto* model = activeModel())
            {
                schlag::PatternBytes next;
                {
                    std::lock_guard<std::mutex> lock(model->getMutex());
                    next = model->pattern(patternIndex);
                }
                fn(next);
                bool changed = false;
                {
                    std::lock_guard<std::mutex> lock(model->getMutex());
                    changed = next != model->pattern(patternIndex);
                }
                if (changed)
                {
                    model->beginEdit(patternIndex);
                    {
                        std::lock_guard<std::mutex> lock(model->getMutex());
                        model->pattern(patternIndex) = next;
                        cached = next;
                    }
                    model->markDirty(patternIndex);
                }
                refreshFromModel();
                updatePatternLabel();
                repaint();
            }
            button.flashFor(120);
        };
    };
    patternAction(duplicateButton, [](schlag::PatternBytes& p) { schlag::doublePattern(p); });
    patternAction(halveButton, [](schlag::PatternBytes& p) { schlag::halvePattern(p); });
    patternAction(resetButton, [](schlag::PatternBytes& p) { schlag::clearPattern(p); });
    playButton.onClick = [this]
    {
        playing = ! playing;
        playButton.setToggleState(playing, dontSendNotification);
        if (controller != nullptr)
            controller->setTransportPlaying(playing);
        if (activeModel() == nullptr)
        {
            if (playing)
                startTimerHz(12);
            else
                stopTimer();
        }
        repaint();
    };
    recButton.onClick = [this]
    {
        recording = ! recording;
        recButton.setToggleState(recording, dontSendNotification);
        if (controller != nullptr)
            controller->setRecording(recording);
        recButton.flashFor(120);
    };
    if (auto* syncParam = apvts.getParameter ("seqSync"))
    {
        syncAttachment = std::make_unique<ParameterAttachment>(
            *syncParam,
            [this] (float v)
            {
                syncButton.setToggleState(v > 0.5f, dontSendNotification);
                syncButton.repaint();
            },
            nullptr);
        syncAttachment->sendInitialUpdate();
        syncButton.onClick = [syncParam]
        {
            auto* choice = dynamic_cast<AudioParameterChoice*> (syncParam);
            const bool on = choice != nullptr && choice->getIndex() != 0;
            syncParam->setValueNotifyingHost (syncParam->convertTo0to1 (on ? 0.0f : 1.0f));
        };
    }

    static const char* const tabNames[7] = { "VELOCITY", "PROB", "NOTE",
                                             "RATCHET", "SHIFT", "LOCK 1",
                                             "LOCK 2" };
    for (int i = 0; i < 7; ++i)
    {
        auto tab = std::make_unique<MacroSixPushButton>(tabNames[i]);
        tab->setDrawsBox(true);
        tab->setCalmText(false);
        tab->setV05MaxFontHeight(10.5f);
        tab->setClickingTogglesState(false);
        // Tooltip text from Documents/SCHLAG/Tooltips.json (seqTab.<index>).
        schlag::tooltips::apply(*tab, "seqTab." + String(i));
        tab->onClick = [this, i]
        {
            detailTab = i;
            if (i >= 5)
                activeLock = i - 5;
            for (int k = 0; k < (int) detailTabs.size(); ++k)
                detailTabs[(size_t) k]->setToggleState(k == detailTab,
                                                       dontSendNotification);
            updateLockChooser();
            repaint();
        };
        addAndMakeVisible(*tab);
        detailTabs.push_back(std::move(tab));
    }
    // Detail tabs plus LOCK 1 / LOCK 2 form one left-hand list under the
    // section title; the active lock's target choice sits below the value
    // well, left-aligned with it.
    for (int i = 0; i < (int) detailTabs.size(); ++i)
        detailTabs[(size_t) i]->setBounds(0, detailTopPx() + 20 + i * 28, 104, 26);
    detailTabs[0]->setToggleState(true, dontSendNotification);
    updateStepLayout();

    auto setupLockPopup = [this] (MacroSixChoice& choice, const String& paramId)
    {
        auto* choicePtr = &choice;
        choice.setOnShowPopup([this, choicePtr, paramId]
        {
            Component::SafePointer<MacroSixChoice> safeChoice(choicePtr);
            auto* parameter = dynamic_cast<AudioParameterChoice*>(apvts.getParameter(paramId));
            if (safeChoice == nullptr || parameter == nullptr)
                return;
            auto menu = makeLockTargetPopup(
                parameter->getIndex(), schlag::voiceEnginesFromApvts (apvts));
            Component::SafePointer<PatternPage> safeThis(this);
            menu.showMenuAsync(
                PopupMenu::Options().withTargetComponent(&safeChoice->comboBox()),
                [safeThis, paramId](int result)
                {
                    if (safeThis == nullptr || result <= 0)
                        return;
                    if (auto* p = dynamic_cast<AudioParameterChoice*>(
                            safeThis->apvts.getParameter(paramId)))
                        p->setValueNotifyingHost(
                            p->convertTo0to1((float) (result - 1)));
                });
        });
    };

    lock1Choice = std::make_unique<MacroSixChoice>(
        apvts, "lock1Dest", "Lock 1 Parameter");
    setupLockPopup(*lock1Choice, "lock1Dest");
    schlag::tooltips::apply(*lock1Choice, "lock1Dest");
    addAndMakeVisible(*lock1Choice);
    lock1Choice->setBounds(112, 408 + rowShift, 200, 46);
    lock2Choice = std::make_unique<MacroSixChoice>(
        apvts, "lock2Dest", "Lock 2 Parameter");
    setupLockPopup(*lock2Choice, "lock2Dest");
    schlag::tooltips::apply(*lock2Choice, "lock2Dest");
    addChildComponent(*lock2Choice);
    lock2Choice->setBounds(112, 408 + rowShift, 200, 46);
    updateLockChooser();
    rebuildLockChooserLabels();

    // PRESETS CHANGE KITS / PRESETS SET NOTES segment pairs below the lock row.
    auto setupOptionButton = [this](int index, const String& text, int segment)
    {
        auto button = std::make_unique<MacroSixPushButton>(text);
        button->setDrawsBox(true);
        button->setCalmText(false);
        button->setV05MaxFontHeight(9.5f);
        button->setClickingTogglesState(false);
        button->setV05SegmentGroup(segment, 2, false);
        addAndMakeVisible(*button);
        seqOptionButtons[(size_t) index] = std::move(button);
    };
    setupOptionButton(0, "OFF", 0);
    setupOptionButton(1, "ON", 1);
    setupOptionButton(2, "OFF", 0);
    setupOptionButton(3, "ON", 1);
    // First row: PRESETS CHANGE KITS and PRESETS SET NOTES sit beside SEQ ON/OFF.
    const auto optionRow = seqOptionRowLayout();
    seqOptionButtons[0]->setBounds(optionRow.kitButtonsX, 4, 52, 26);
    seqOptionButtons[1]->setBounds(optionRow.kitButtonsX + 52, 4, 52, 26);
    seqOptionButtons[2]->setBounds(optionRow.noteButtonsX, 4, 52, 26);
    seqOptionButtons[3]->setBounds(optionRow.noteButtonsX + 52, 4, 52, 26);
    schlag::tooltips::apply(*seqOptionButtons[0], "presetsChangeKits");
    schlag::tooltips::apply(*seqOptionButtons[1], "presetsChangeKits");
    schlag::tooltips::apply(*seqOptionButtons[2], "presetsSetNotes");
    schlag::tooltips::apply(*seqOptionButtons[3], "presetsSetNotes");

    auto attachOption = [this](const char* id, int offIndex, int onIndex,
                               std::unique_ptr<ParameterAttachment>& attachment)
    {
        auto* param = apvts.getParameter(id);
        if (param == nullptr)
            return;
        attachment = std::make_unique<ParameterAttachment>(
            *param,
            [this, offIndex, onIndex](float v)
            {
                const bool on = v > 0.5f;
                seqOptionButtons[(size_t) offIndex]->setToggleState(! on, dontSendNotification);
                seqOptionButtons[(size_t) onIndex]->setToggleState(on, dontSendNotification);
                seqOptionButtons[(size_t) offIndex]->repaint();
                seqOptionButtons[(size_t) onIndex]->repaint();
            },
            nullptr);
        attachment->sendInitialUpdate();
        seqOptionButtons[(size_t) offIndex]->onClick = [param]
        {
            param->setValueNotifyingHost(param->convertTo0to1(0.0f));
        };
        seqOptionButtons[(size_t) onIndex]->onClick = [param]
        {
            param->setValueNotifyingHost(param->convertTo0to1(1.0f));
        };
    };
    attachOption("kitFollow", 0, 1, kitFollowAttachment);
    attachOption("noteLock", 2, 3, noteLockAttachment);

    presetPatternButton.setDrawsBox(true);
    presetPatternButton.setCalmText(false);
    presetPatternButton.setV05MaxFontHeight(9.5f);
    presetPatternButton.setBounds(410, 434 + rowShift, 250, 26);
    schlag::tooltips::applyWithProvider(presetPatternButton, "presetPatternButton",
        [this]() -> juce::String
        {
            if (presetPatternChoices.size() > 1)
            {
                const int index = jlimit(0, (int) presetPatternChoices.size() - 1,
                                         presetPatternChoice);
                const auto& location = presetPatternChoices[(size_t) index];
                auto* pm = controller != nullptr ? controller->getPresetManager() : nullptr;
                const String project = pm != nullptr
                                           ? pm->projectName(location.project)
                                           : schlag::PresetManager::getProjectName(location.project);
                String info = schlag::tooltips::text("presetPatternInfo");
                if (info.isNotEmpty())
                    return info.replace("{project}", project)
                               .replace("{slot}", String(location.slot + 1))
                               .replace("{count}", String((int) presetPatternChoices.size()));
            }
            return schlag::tooltips::text("presetPatternButton");
        });
    presetPatternButton.onClick = [this]
    {
        if (presetPatternChoices.size() <= 1)
            return;
        presetPatternChoice = (presetPatternChoice + 1) % (int) presetPatternChoices.size();
        loadPatternLocation (presetPatternChoices[(size_t) presetPatternChoice]);
        updatePresetPatternButton();
        presetPatternButton.flashFor(120);
        repaint();
    };
    addChildComponent(presetPatternButton);

    if (auto* model = activeModel())
    {
        // Plugin mode: mirrored from the shared PatternModel, nothing mocked.
        refreshFromModel();
        mutes.fill(false);
        solos.fill(false);
        const uint8_t savedMutes = model->mutes.load (std::memory_order_acquire);
        for (int t = 0; t < 7; ++t)
            mutes[(size_t) t] = (savedMutes & (uint8_t) (1u << t)) != 0;
        playing = controller->isTransportPlaying();
        playButton.setToggleState(playing, dontSendNotification);
        recording = controller->isRecording();
        recButton.setToggleState(recording, dontSendNotification);
        startTimerHz(24);
        updatePatternLabel();
        return;
    }

    // Mock pattern (matches the screenshot's first bar roughly).
    auto setSteps = [this](int track, std::initializer_list<int> steps)
    {
        for (int s : steps)
            stepBits[(size_t) track] |= (1ULL << s);
    };
    setSteps(0, { 0, 3, 6, 8, 12 });
    setSteps(1, { 4, 12 });
    setSteps(2, { 1, 7, 12 });
    setSteps(3, { 3, 10 });
    setSteps(4, { 0, 2, 4, 6, 8, 10, 12 });
    setSteps(5, { 1, 3, 5, 7, 9, 11, 13 });
    setSteps(6, { 12 });

    for (int t = 0; t < 7; ++t)
        for (int s = 0; s < 64; ++s)
            if (isOn(t, s))
                velocities[(size_t) t][(size_t) s] =
                    (uint8_t) (92 + ((s * 17 + t * 11) % 36));
}

void PatternPage::patternSetLoaded()
{
    patternIndex = 0;
    pendingPatternSelection = -1;
    selectedTrack = 0;
    playheads.fill(0);
    refreshFromModel();
    // Loading a pattern set in SEQ only replaces the pattern slots; the
    // current kit stays untouched.
    presetPatternChoices.clear();
    presetPatternChoice = 0;
    updatePresetPatternButton();
    updatePatternLabel();
    repaint();
}

void PatternPage::setPresetPatternChoices (
    const std::vector<schlag::PresetManager::PatternLocation>& choices, int selected)
{
    presetPatternChoices = choices;
    presetPatternChoice = jlimit (0, jmax (0, (int) presetPatternChoices.size() - 1), selected);
    updatePresetPatternButton();
    repaint();
}

void PatternPage::clearPresetPatternChoices()
{
    presetPatternChoices.clear();
    presetPatternChoice = 0;
    updatePresetPatternButton();
    repaint();
}

bool PatternPage::undoEdit()
{
    auto* model = activeModel();
    if (model == nullptr || ! model->undo())
        return false;
    refreshFromModel();
    updatePatternLabel();
    repaint();
    return true;
}

bool PatternPage::redoEdit()
{
    auto* model = activeModel();
    if (model == nullptr || ! model->redo())
        return false;
    refreshFromModel();
    updatePatternLabel();
    repaint();
    return true;
}

void PatternPage::updatePresetPatternButton()
{
    if (presetPatternChoices.size() <= 1)
    {
        presetPatternButton.setVisible (false);
        return;
    }
    presetPatternChoice = jlimit (0, (int) presetPatternChoices.size() - 1, presetPatternChoice);
    const auto& location = presetPatternChoices[(size_t) presetPatternChoice];
    auto* pm = controller != nullptr ? controller->getPresetManager() : nullptr;
    const String project = pm != nullptr ? pm->projectName (location.project)
                                        : schlag::PresetManager::getProjectName (location.project);
    presetPatternButton.setButtonText (
        project + "  P" + String (location.slot + 1).paddedLeft ('0', 2)
        + "  (" + String (presetPatternChoice + 1) + "/"
        + String ((int) presetPatternChoices.size()) + ")");
    presetPatternButton.setVisible (true);
}

void PatternPage::loadPatternLocation (const schlag::PresetManager::PatternLocation& location)
{
    auto* model = activeModel();
    if (model == nullptr || controller == nullptr)
        return;
    auto* pm = controller->getPresetManager();
    if (pm == nullptr)
        return;
    bool ok = true;
    if (model->loadedProject() != location.project)
        ok = pm->loadProjectPatterns (location.project, *model);
    if (ok)
        showPattern (location.slot);
}

void PatternPage::showPattern (int nr)
{
    patternIndex = jlimit (0, schlag::kNumPatterns - 1, nr);
    pendingPatternSelection = patternIndex;
    playheads.fill(0);
    if (auto* model = activeModel())
    {
        model->requestPattern (patternIndex, true);
        refreshFromModel();
    }
    updatePatternLabel();
    repaint();
}

void PatternPage::paint(Graphics& g)
{
    g.fillAll(color::bg::saturnBlack);

    const int stepsShown = visibleSteps();
    const int laneH = laneHeightPx();
    const int detailY = detailTopPx();
    const int detailH = detailHeightPx();

    // Upper step-sequencer area (pattern row + grid) sits on the primary
    // highlight panel; the PRESETS CHANGE KITS / PRESETS SET NOTES row above
    // and the detail/velocity area below stay on the page background.
    {
        const int highlightTop = rowShift - 2;
        const auto upper = Rectangle<int>(0, highlightTop, getWidth(),
                                          detailY - 10 - highlightTop).toFloat();
        g.setColour(klangtheme::sectionHighlight::highlightPanel());
        g.fillRoundedRectangle(upper, klangtheme::geometry::radiusPanel);
        g.setColour(klangtheme::color::border::hairline);
        g.drawRoundedRectangle(upper.reduced(0.5f),
                               klangtheme::geometry::radiusPanel,
                               klangtheme::geometry::strokeHairline);
    }

    // 32 steps fill the whole section width while every track fits into 32;
    // the grid only expands to 64 columns when a track needs more than 32.
    const int barCount = stepsShown / 16;
    const float cellW = (float) gridW / (float) stepsShown;
    const float cellSide = jmax (1.0f, cellW - 1.0f);
    // 1-bar view (32 steps): square cells. 4-bar view (64 steps): the columns
    // get narrow, so use the full lane height to keep the steps readable.
    const float cellHeight = stepsShown > 32
                                 ? jmax (1.0f, (float) laneH - 1.0f)
                                 : cellSide;

    // Bar headings.
    g.setFont(Font(klangfont::options(9.0f)));
    g.setColour(color::text::mutedGray);
    for (int bar = 0; bar < barCount; ++bar)
        g.drawText("BAR " + String(bar + 1),
                   gridX + roundToInt(bar * 16 * cellW) + 2, 36 + rowShift, 60, 12,
                   Justification::centredLeft, false);

    // Tracks + steps.
    const bool anySolo = std::any_of(solos.begin(), solos.end(),
                                     [](bool s) { return s; });
    for (int t = 0; t < 7; ++t)
    {
        const int y = lanesY + t * laneH;

        if (t == selectedTrack)
        {
            g.setColour(color::surface::controlWell.withAlpha(0.35f));
            g.fillRect(0, y, gridX + gridW, laneH);
        }

        const bool muted = mutes[(size_t) t];
        const bool soloed = solos[(size_t) t];
        const bool silenced = muted || (anySolo && ! soloed);
        g.setFont(Font(klangfont::options(10.0f, Font::bold)));
        g.setColour(t == selectedTrack ? color::accent::red
                                       : (silenced ? color::text::mutedGray
                                                   : color::text::labelGray));
        g.drawText(trackLabelFor(t), kTrackLabelX, y, kTrackLabelW, laneH,
                   Justification::centredLeft, false);

        auto drawSmallToggle = [&](int x, const String& text, bool active)
        {
            const auto r = Rectangle<int>(x, y + 4, kTrackToggleW, 16);
            g.setColour(active ? color::indicator::ink
                               : color::surface::controlWell);
            g.fillRoundedRectangle(r.toFloat(), 3.0f);
            g.setColour(color::border::hairline);
            g.drawRoundedRectangle(r.toFloat().reduced(0.5f), 3.0f,
                                   geometry::strokeHairline);
            g.setFont(Font(klangfont::options(9.0f, Font::bold)));
            g.setColour(active ? color::bg::saturnBlack
                               : color::text::labelGray);
            g.drawText(text, r, Justification::centred, false);
        };

        // Solo and mute buttons.
        drawSmallToggle(kTrackSoloX, "S", soloed);
        drawSmallToggle(kTrackMuteX, "M", muted);

        // Length box.
        const auto lenRect = Rectangle<int>(kTrackLengthX, y + 4, kTrackLengthW, 16);
        g.setColour(color::surface::controlWell);
        g.fillRoundedRectangle(lenRect.toFloat(), 3.0f);
        g.setColour(color::border::hairline);
        g.drawRoundedRectangle(lenRect.toFloat().reduced(0.5f), 3.0f,
                               geometry::strokeHairline);
        g.setFont(Font(klangfont::options(9.0f, Font::bold)));
        g.setColour(color::text::primaryWhite);
        g.drawText(String(lengthAt(t)), lenRect,
                   Justification::centred, false);

        for (int s = 0; s < stepsShown; ++s)
        {
            const float cellY = (float) y
                                + ((float) laneH - cellHeight) * 0.5f;
            const auto cell = Rectangle<float>(
                gridX + s * cellW + 0.5f, cellY, cellSide, cellHeight);
            const bool inside = s < lengthAt(t);
            const bool on = inside && isOn(t, s);
            const float radius = 2.0f;

            if (on)
            {
                const float v = (float) velocityAt(t, s) / 127.0f;
                const float alpha = silenced ? 0.30f : 0.45f + 0.55f * v;
                const auto stepColour = t == selectedTrack ? color::accent::red
                                                           : color::indicator::ink;

                // Flat face like the knobs; only the rim gets a bevel
                // (darker outline, light top edge, darker lower edge).
                paintRimmedBar(g, cell, stepColour, alpha, radius, silenced);
            }
            else
            {
                auto base = (s % 4 == 0)
                                ? klangtheme::segmented::activeFill
                                : klangtheme::segmented::inactiveFill;
                if (! inside)
                    base = base.withMultipliedAlpha (0.4f);
                if (silenced)
                    base = base.withMultipliedAlpha (0.6f);

                g.setColour (base);
                g.fillRoundedRectangle (cell, radius);

                g.setColour (klangtheme::segmented::inactiveBorder.withAlpha (
                    inside ? 0.9f : 0.4f));
                g.drawRoundedRectangle (cell.reduced (0.5f), radius, 1.0f);

                if (cell.getWidth() > 5.0f && inside)
                {
                    g.setColour (juce::Colours::black.withAlpha (0.20f));
                    g.fillRoundedRectangle (
                        Rectangle<float> (cell.getX() + 2.0f, cell.getY() + 1.1f,
                                          cell.getWidth() - 4.0f, 0.9f),
                        0.5f);
                    g.setColour (color::border::bevelTop.withAlpha (0.55f));
                    g.fillRoundedRectangle (
                        Rectangle<float> (cell.getX() + 2.0f, cell.getBottom() - 1.9f,
                                          cell.getWidth() - 4.0f, 0.9f),
                        0.5f);
                }
            }

            // Keyboard cursor highlight only while the grid owns the focus
            // ring (never visible in mouse or snapshot states).
            if (gridKeyboardFocus && t == selectedTrack
                && s == jlimit(0, jmax(0, stepsShown - 1), keyboardStep))
            {
                g.setColour(color::text::primaryWhite);
                g.drawRoundedRectangle(cell.expanded(1.0f), radius, 1.5f);
            }

            // Each lane has its own playhead: a shorter track wraps without
            // moving the playhead markers of the longer tracks.
            if (playing && playheads[(size_t) t] == s)
            {
                g.setColour(color::text::primaryWhite);
                g.drawRoundedRectangle(cell.expanded(0.5f), radius, 1.2f);
            }
        }
    }

    // Bar separators.
    g.setColour(color::border::hairline);
    for (int bar = 1; bar < barCount; ++bar)
    {
        const int x = gridX + roundToInt(bar * 16 * cellW);
        g.drawVerticalLine(x, (float) lanesY, (float) (lanesY + 7 * laneH));
    }

    // Selected track name next to the detail tabs (top of the left column);
    // only the track lane title and selected steps use the red accent.
    g.setFont(Font(klangfont::options(
        designtokens::typography::heading, Font::bold)));
    g.setColour(color::text::primaryWhite);
    g.drawText(trackLabelFor(selectedTrack), 0, detailY, 54, 18,
               Justification::centredLeft, false);

    // Detail lane well.
    const auto well = Rectangle<int>(gridX, detailY, gridW, detailH).toFloat();
    g.setColour(color::surface::panel);
    g.fillRoundedRectangle(well, geometry::radiusPanel);
    g.setColour(color::border::hairline);
    g.drawRoundedRectangle(well.reduced(0.5f), geometry::radiusPanel,
                           geometry::strokeHairline);

    g.setColour(color::border::hairline);
    for (int bar = 1; bar < barCount; ++bar)
    {
        const int x = gridX + roundToInt(bar * 16 * cellW);
        g.drawVerticalLine(x, (float) detailY, (float) (detailY + detailH));
    }

    // SHIFT is bipolar (-7..+7): zero sits in the middle of the lane.
    if (detailTab == 4)
    {
        g.setColour(color::text::mutedGray.withAlpha(0.55f));
        g.drawHorizontalLine(detailY + detailH / 2,
                             (float) gridX + 1.0f,
                             (float) (gridX + gridW) - 1.0f);
    }

    const float maxBarH = (float) detailH - 16.0f;
    for (int s = 0; s < stepsShown; ++s)
    {
        if (! isOn(selectedTrack, s)
            || s >= lengthAt(selectedTrack))
            continue;

        const float v = detailValue(selectedTrack, s);
        const float h = jmax(2.0f, maxBarH * v);
        const auto bar = Rectangle<float>(
            gridX + s * cellW + 1.5f,
            detailY + detailH - 8.0f - h,
            jmax(2.0f, cellW - 3.0f), h);
        paintRimmedBar(g, bar, color::indicator::ink, 0.9f, 2.0f, false);
    }

    // First-row captions for PRESETS CHANGE KITS / PRESETS SET NOTES, plus
    // PRESET PATTERN above its bottom-row button.
    const auto optionRow = seqOptionRowLayout();
    g.setFont(Font(klangfont::options(9.0f, Font::bold)));
    g.setColour(color::text::labelGray);
    g.drawText("PRESETS CHANGE KITS", optionRow.kitLabelX, 4,
               optionRow.kitLabelW, 26, Justification::centredLeft, false);
    g.drawText("PRESETS SET NOTES", optionRow.noteLabelX, 4,
               optionRow.noteLabelW, 26, Justification::centredLeft, false);
    if (presetPatternChoices.size() > 1)
        g.drawText("PRESET PATTERN", 410, 412 + rowShift, 180, 16,
                   Justification::centredLeft, false);
}

void PatternPage::mouseDown(const MouseEvent& e)
{
    dragMode = DragMode::None;
    updateCursorAt(e.position);
    gestureUndoPushed = false;
    paintValue = -1;
    detailDragTrack = -1;
    detailDragLastStep = -1;
    invertDragTrack = -1;
    invertFromRight = false;
    invertDragLastStep = -1;
    invertDragVisited = 0;

    const int track = trackAt(e.y);
    if (track >= 0)
    {
        if (e.x >= kTrackSoloX && e.x < kTrackSoloX + kTrackToggleW)
        {
            solos[(size_t) track] = ! solos[(size_t) track];
            updateModelMutes();
            repaint();
            return;
        }
        if (e.x >= kTrackMuteX && e.x < kTrackMuteX + kTrackToggleW)
        {
            mutes[(size_t) track] = ! mutes[(size_t) track];
            updateModelMutes();
            repaint();
            return;
        }
        if (e.x >= kTrackLengthX && e.x < kTrackLengthX + kTrackLengthW + 2)
        {
            selectedTrack = track;
            if (e.getNumberOfClicks() >= 2)
            {
                // Double click resets the track length to the loaded preset's
                // original value (16 for a custom/empty pattern).
                const int resetLength = defaultTrackLength(track);
                if (resetLength != lengthAt(track))
                {
                    ensureGestureUndo();
                    if (auto* model = activeModel())
                    {
                        {
                            std::lock_guard<std::mutex> lock(model->getMutex());
                            auto& pat = model->pattern(patternIndex);
                            schlag::setTrackLength(pat, track, (uint8_t) resetLength);
                            cached = pat;
                        }
                        model->markDirty(patternIndex);
                    }
                    else
                    {
                        trackLength[(size_t) track] = (uint8_t) resetLength;
                    }
                }
                dragMode = DragMode::None;
                gestureUndoPushed = false;
                repaint();
                return;
            }
            dragMode = DragMode::Length;
            lengthDragTrack = track;
            lengthDragStartX = e.x;
            lengthDragStartValue = lengthAt(track);
            repaint();
            return;
        }
        const int lengthHitEnd = kTrackLengthX + kTrackLengthW + 2;
        if (e.x >= lengthHitEnd && e.x < gridX)
        {
            // Start a paint drag from the gap between the Length box and the
            // grid: entering the lane toggles (inverts) every touched step.
            selectedTrack = track;
            dragMode = DragMode::StepInvert;
            invertDragTrack = track;
            invertFromRight = false;
            invertDragLastStep = -1;
            invertDragVisited = 0;
            repaint();
            return;
        }
        if (e.x < gridX)
        {
            selectedTrack = track;
            repaint();
            return;
        }
        const int step = stepAt(e.x);
        if (step >= 0 && step < lengthAt(track))
        {
            selectedTrack = track;
            dragMode = DragMode::Step;
            paintValue = isOn(track, step) ? 0 : 1;
            applyStep(track, step);
            repaint();
            return;
        }
        if (e.x >= gridX + gridW || step >= lengthAt(track))
        {
            // Start from the right side / an inactive block and drag left
            // into the lane: likewise invert every touched active step.
            selectedTrack = track;
            dragMode = DragMode::StepInvert;
            invertDragTrack = track;
            invertFromRight = true;
            invertDragLastStep = lengthAt(track);
            invertDragVisited = 0;
            repaint();
            return;
        }
    }

    if (e.x >= gridX && e.x < gridX + gridW
        && e.y >= detailTopPx() && e.y < detailTopPx() + detailHeightPx())
    {
        const int step = stepAt(e.x);
        // Start anywhere in the detail lane (also on inactive steps); the
        // whole gesture paints one value per step column.
        if (step >= 0 && step < lengthAt(selectedTrack))
        {
            dragMode = DragMode::Detail;
            detailDragTrack = selectedTrack;
            detailDragLastStep = step;
            setDetailAt(selectedTrack, step, e.y);
            repaint();
        }
    }
}

void PatternPage::mouseDrag(const MouseEvent& e)
{
    if (dragMode == DragMode::Length)
    {
        if (lengthDragTrack < 0)
            return;
        const int newLength = jlimit(
            1, 64, lengthDragStartValue + (e.x - lengthDragStartX) / 2);
        if (newLength == lengthAt(lengthDragTrack))
            return;
        ensureGestureUndo();
        if (auto* model = activeModel())
        {
            {
                std::lock_guard<std::mutex> lock(model->getMutex());
                auto& pat = model->pattern(patternIndex);
                schlag::setTrackLength(pat, lengthDragTrack, (uint8_t) newLength);
                cached = pat;
            }
            model->markDirty(patternIndex);
        }
        else
        {
            trackLength[(size_t) lengthDragTrack] = (uint8_t) newLength;
        }
        repaint();
        return;
    }

    if (dragMode == DragMode::StepInvert)
    {
        const int track = invertDragTrack;
        if (track < 0)
            return;
        const int length = lengthAt(track);
        int target = -1;
        if (invertFromRight)
        {
            if (e.x >= gridX + gridW)
                return;
            if (e.x < gridX)
                target = 0;
            else
            {
                target = stepAt(e.x);
                if (target >= length)
                    return;
                target = jlimit(0, length - 1, target);
            }
        }
        else
        {
            if (e.x < gridX)
                return;
            if (e.x >= gridX + gridW)
                target = length - 1;
            else
                target = jlimit(0, length - 1, stepAt(e.x));
        }

        const int first = jlimit(0, length - 1, jmin(invertDragLastStep, target));
        const int last = jlimit(0, length - 1, jmax(invertDragLastStep, target));
        bool changed = false;
        for (int s = first; s <= last; ++s)
        {
            const uint64_t bit = 1ULL << s;
            if ((invertDragVisited & bit) != 0)
                continue;
            invertDragVisited |= bit;
            paintValue = isOn(track, s) ? 0 : 1;
            applyStep(track, s);
            changed = true;
        }
        invertDragLastStep = target;
        if (changed)
            repaint();
        return;
    }

    if (dragMode == DragMode::Step)
    {
        if (paintValue < 0)
            return;
        const int track = trackAt(e.y);
        const int step = stepAt(e.x);
        if (track >= 0 && step >= 0 && step < lengthAt(track))
        {
            selectedTrack = track;
            applyStep(track, step);
            repaint();
        }
        return;
    }

    if (dragMode == DragMode::Detail)
    {
        if (detailDragTrack < 0)
            return;
        if (e.y < detailTopPx() || e.y >= detailTopPx() + detailHeightPx())
            return;
        int step = stepAt(e.x);
        if (e.x < gridX)
            step = 0;
        else if (e.x >= gridX + gridW)
            step = schlag::kSteps - 1;
        step = jlimit (0, lengthAt (detailDragTrack) - 1, step);
        const int last = detailDragLastStep < 0 ? step : detailDragLastStep;
        const int firstStep = jmin (last, step);
        const int lastStep = jmax (last, step);
        for (int s = firstStep; s <= lastStep; ++s)
            setDetailAt (detailDragTrack, s, e.y);
        detailDragLastStep = step;
        repaint();
    }
}

void PatternPage::mouseUp(const MouseEvent& e)
{
    dragMode = DragMode::None;
    gestureUndoPushed = false;
    paintValue = -1;
    lengthDragTrack = -1;
    detailDragTrack = -1;
    detailDragLastStep = -1;
    invertDragTrack = -1;
    invertFromRight = false;
    invertDragLastStep = -1;
    invertDragVisited = 0;
    updateCursorAt(e.position);
}

void PatternPage::mouseMove(const MouseEvent& e)
{
    updateCursorAt(e.position);
}

void PatternPage::mouseExit(const MouseEvent&)
{
    setMouseCursor(MouseCursor::NormalCursor);
}

void PatternPage::setGridKeyboardFocus(bool focused)
{
    if (gridKeyboardFocus == focused)
        return;
    gridKeyboardFocus = focused;
    repaint();
}

juce::Rectangle<int> PatternPage::gridFocusBounds() const
{
    return { gridX, lanesY, gridW, 7 * laneHeightPx() };
}

bool PatternPage::arrowStep(const juce::KeyPress& key)
{
    const int code = key.getKeyCode();
    if (code != juce::KeyPress::leftKey && code != juce::KeyPress::rightKey
        && code != juce::KeyPress::upKey && code != juce::KeyPress::downKey)
        return false;

    gridKeyboardFocus = true;
    if (code == juce::KeyPress::leftKey || code == juce::KeyPress::rightKey)
    {
        const int length = jmax(1, lengthAt(selectedTrack));
        const int delta = code == juce::KeyPress::rightKey ? 1 : -1;
        keyboardStep = ((keyboardStep + delta) % length + length) % length;
    }
    else
    {
        const int delta = code == juce::KeyPress::downKey ? 1 : -1;
        selectedTrack = ((selectedTrack + delta) % 7 + 7) % 7;
        keyboardStep = jlimit(0, jmax(0, lengthAt(selectedTrack) - 1),
                              keyboardStep);
    }
    repaint();
    return true;
}

bool PatternPage::activateWithKey(const juce::KeyPress& key)
{
    if (key.getKeyCode() != juce::KeyPress::returnKey
        && key.getKeyCode() != juce::KeyPress::spaceKey)
        return false;

    gridKeyboardFocus = true;
    const int track = jlimit(0, 6, selectedTrack);
    const int step = jlimit(0, jmax(0, lengthAt(track) - 1), keyboardStep);
    keyboardStep = step;
    selectedTrack = track;
    gestureUndoPushed = false;
    paintValue = isOn(track, step) ? 0 : 1;
    applyStep(track, step);
    paintValue = -1;
    gestureUndoPushed = false;
    repaint();
    return true;
}

std::unique_ptr<juce::AccessibilityHandler>
PatternPage::createAccessibilityHandler()
{
    return polyui::makeActionAccessibility(
        *this, juce::AccessibilityRole::slider,
        [this] { activateWithKey(juce::KeyPress(juce::KeyPress::returnKey)); },
        [] { return juce::String("Sequencer step grid"); },
        [] { return juce::String("Arrow keys move between tracks and steps; Enter or Space toggles the step"); },
        [this] {
            const int track = jlimit(0, 6, selectedTrack);
            const int step = jlimit(0, jmax(0, lengthAt(track) - 1), keyboardStep);
            return trackLabelFor(track) + " step " + juce::String(step + 1)
                   + (isOn(track, step) ? ": On" : ": Off");
        },
        false);
}

void PatternPage::updateCursorAt(Point<float> position)
{
    if (dragMode == DragMode::Length || dragMode == DragMode::Detail)
    {
        setMouseCursor(MouseCursor::NormalCursor);
        return;
    }

    if (dragMode == DragMode::Step || dragMode == DragMode::StepInvert)
    {
        setMouseCursor(MouseCursor::PointingHandCursor);
        return;
    }

    const int x = roundToInt(position.x);
    const int y = roundToInt(position.y);
    const int track = trackAt(y);

    if (track >= 0)
    {
        if (x >= gridX && x < gridX + gridW)
        {
            setMouseCursor(MouseCursor::PointingHandCursor);
            return;
        }

        if (x >= kTrackLengthX && x < kTrackLengthX + kTrackLengthW + 2)
        {
            setMouseCursor(MouseCursor::NormalCursor);
            return;
        }

        if ((x >= kTrackSoloX && x < kTrackSoloX + kTrackToggleW)
            || (x >= kTrackMuteX && x < kTrackMuteX + kTrackToggleW))
        {
            setMouseCursor(MouseCursor::PointingHandCursor);
            return;
        }

        // The hidden gap between the length box and the grid starts a
        // paint/invert drag across the steps.
        if (x >= kTrackLengthX + kTrackLengthW + 2 && x < gridX)
        {
            setMouseCursor(MouseCursor::PointingHandCursor);
            return;
        }

        setMouseCursor(MouseCursor::NormalCursor);
        return;
    }

    setMouseCursor(MouseCursor::NormalCursor);
}

int PatternPage::trackAt(int y) const
{
    const int laneH = laneHeightPx();
    if (y < lanesY || y >= lanesY + 7 * laneH)
        return -1;
    return (y - lanesY) / laneH;
}

int PatternPage::stepAt(int x) const
{
    if (x < gridX || x >= gridX + gridW)
        return -1;
    const int stepsShown = visibleSteps();
    const float cellW = (float) gridW / (float) stepsShown;
    return jlimit(0, stepsShown - 1, (int) ((float) (x - gridX) / cellW));
}

int PatternPage::visibleSteps() const
{
    int maxLength = 16;
    if (activeModel() != nullptr)
    {
        for (int t = 0; t < 7; ++t)
            maxLength = jmax (maxLength, (int) schlag::trackLength (cached, t));
    }
    else
    {
        for (int t = 0; t < 7; ++t)
            maxLength = jmax (maxLength, (int) trackLength[(size_t) t]);
    }
    return maxLength > 32 ? 64 : 32;
}

int PatternPage::defaultTrackLength(int track) const
{
    auto* model = activeModel();
    if (model != nullptr && controller != nullptr)
    {
        const int project = model->loadedProject();
        if (project >= 0)
            if (auto* pm = controller->getPresetManager())
            {
                const int length = pm->getProjectTrackLength (project, patternIndex, track);
                if (length > 0)
                    return length;
            }
    }
    return 16;
}

schlag::PatternModel* PatternPage::activeModel() const
{
    return controller != nullptr ? controller->getPatternModel() : nullptr;
}

void PatternPage::refreshFromModel()
{
    if (auto* model = activeModel())
    {
        std::lock_guard<std::mutex> lock(model->getMutex());
        cached = model->pattern(patternIndex);
    }
    updateStepLayout();
}

int PatternPage::lengthAt(int track) const
{
    if (activeModel() != nullptr)
        return (int) schlag::trackLength(cached, track);
    return (int) trackLength[(size_t) track];
}

uint8_t PatternPage::velocityAt(int track, int step) const
{
    if (activeModel() != nullptr)
        return schlag::getStep(cached, track, step).velocity;
    return velocities[(size_t) track][(size_t) step];
}

void PatternPage::updateModelMutes()
{
    auto* model = activeModel();
    if (model == nullptr)
        return;

    uint8_t userMutes = 0;
    uint8_t soloMask = 0;
    for (int t = 0; t < 7; ++t)
    {
        if (mutes[(size_t) t])
            userMutes |= (uint8_t) (1u << t);
        if (solos[(size_t) t])
            soloMask |= (uint8_t) (1u << t);
    }
    const bool anySolo = soloMask != 0;
    const uint8_t effective =
        (uint8_t) (userMutes | (anySolo ? (uint8_t) (~soloMask & 0x7f) : 0));
    model->mutes.store(effective);
}

bool PatternPage::isOn(int track, int step) const
{
    if (activeModel() != nullptr)
        return schlag::stepOn(cached, track, step);
    return (stepBits[(size_t) track] & (1ULL << step)) != 0;
}

void PatternPage::ensureGestureUndo()
{
    if (gestureUndoPushed)
        return;
    if (auto* model = activeModel())
        model->beginEdit(patternIndex);
    gestureUndoPushed = true;
}

void PatternPage::applyStep(int track, int step)
{
    if (auto* model = activeModel())
    {
        bool changing = false;
        {
            std::lock_guard<std::mutex> lock(model->getMutex());
            const auto& pat = model->pattern(patternIndex);
            const bool on = schlag::stepOn(pat, track, step);
            if (paintValue > 0)
                changing = ! on || schlag::getStep(pat, track, step).velocity == 0;
            else
                changing = on;
        }
        if (! changing)
            return;

        ensureGestureUndo();
        {
            std::lock_guard<std::mutex> lock(model->getMutex());
            auto& pat = model->pattern(patternIndex);
            if (paintValue > 0)
            {
                if (! schlag::stepOn(pat, track, step))
                    schlag::toggleStep(pat, track, step);
                schlag::StepData d = schlag::getStep(pat, track, step);
                if (d.velocity == 0)
                {
                    d.velocity = 108;
                    schlag::setStep(pat, track, step, d);
                }
            }
            else if (schlag::stepOn(pat, track, step))
            {
                schlag::toggleStep(pat, track, step);
            }
            cached = pat;
        }
        model->markDirty(patternIndex);
        return;
    }

    if (paintValue > 0)
    {
        stepBits[(size_t) track] |= (1ULL << step);
        if (velocities[(size_t) track][(size_t) step] == 0)
            velocities[(size_t) track][(size_t) step] = 108;
    }
    else
    {
        stepBits[(size_t) track] &= ~(1ULL << step);
    }
}

void PatternPage::setDetailAt(int track, int step, int y)
{
    const int detailTop = detailTopPx();
    const int detailHeight = detailHeightPx();
    const float v = jlimit(
        0.0f, 1.0f,
        ((float) (detailTop + detailHeight - 8) - (float) y)
            / ((float) detailHeight - 16.0f));

    auto* model = activeModel();
    if (model == nullptr)
    {
        if (detailTab == 0)
            velocities[(size_t) track][(size_t) step] =
                (uint8_t) jlimit(1, 127, (int) std::lround (v * 127.0f));
        return;
    }

    schlag::StepData d;
    {
        std::lock_guard<std::mutex> lock(model->getMutex());
        d = schlag::getStep(model->pattern(patternIndex), track, step);
    }
    const schlag::StepData before = d;

    switch (detailTab)
    {
    case 0:
        d.velocity = (uint8_t) jlimit(1, 127, (int) std::lround (v * 127.0f));
        break;
    case 1:
        d.prob = (uint8_t) jlimit(0, 100, (int) std::lround (v * 100.0f));
        break;
    case 2:
        d.note = (uint8_t) jlimit(0, 127, (int) std::lround (v * 127.0f));
        break;
    case 3:
        d.flam = (uint8_t) jlimit(0, 5, (int) std::floor (v * 6.0f));
        break;
    case 4:
        d.shift = (int8_t) jlimit(-7, 7, (int) std::lround (v * 14.0f) - 7);
        break;
    default:
    {
        const int lockIndex = (detailTab == 6) ? 1 : 0;
        const char* id = lockIndex == 1 ? "lock2Dest" : "lock1Dest";
        int choice = 0;
        if (auto* p = apvts.getRawParameterValue(id))
            choice = (int) std::lround ((double) p->load());
        d.dest[(size_t) lockIndex] = schlag::lockTargetParamForChoice(choice);
        d.value[(size_t) lockIndex] =
            (uint8_t) jlimit(0, 127, (int) std::lround (v * 127.0f));
        break;
    }
    }

    if (d == before)
        return;

    ensureGestureUndo();
    {
        std::lock_guard<std::mutex> lock(model->getMutex());
        auto& pat = model->pattern(patternIndex);
        schlag::setStep(pat, track, step, d);
        cached = pat;
    }
    if (detailTab == 2)
    {
        // Editing a step note must be audible: unlock the note from the kit pitch.
        if (auto* noteLock = apvts.getParameter ("noteLock"))
            noteLock->setValueNotifyingHost (noteLock->convertTo0to1 (0.0f));
    }
    model->markDirty(patternIndex);
}

float PatternPage::detailValue(int track, int step) const
{
    if (activeModel() != nullptr)
    {
        const schlag::StepData d = schlag::getStep(cached, track, step);
        switch (detailTab)
        {
        case 0: return (float) d.velocity / 127.0f;
        case 1: return (float) d.prob / 100.0f;
        case 2: return (float) d.note / 127.0f;
        case 3: return (float) d.flam / 5.0f;
        case 4: return (float) (d.shift + 7) / 14.0f;
        case 5: return (float) d.value[0] / 127.0f;
        default: return (float) d.value[1] / 127.0f;
        }
    }

    switch (detailTab)
    {
    case 0: return (float) velocities[(size_t) track][(size_t) step] / 127.0f;
    case 1: return 0.85f;
    case 2: return 0.55f + 0.1f * (float) ((step + track) % 3);
    case 3: return 0.25f + 0.15f * (float) (step % 2);
    case 4: return 0.50f + 0.08f * (float) ((step % 3) - 1);
    case 5: return 0.35f + 0.10f * (float) (step % 3);
    default: return 0.60f;
    }
}

void PatternPage::updatePatternLabel()
{
    if (auto* model = activeModel())
    {
        const int active = model->activePattern() % schlag::kNumPatterns;
        const int pending = model->pendingPattern() % schlag::kNumPatterns;
        if (pendingPatternSelection >= 0
            && active == pendingPatternSelection)
            pendingPatternSelection = -1;
        const int shown = pendingPatternSelection >= 0
                              ? pendingPatternSelection
                              : (pending != active ? pending : active);
        patternBox.setSelectedId(shown + 1, dontSendNotification);
        return;
    }
    patternBox.setSelectedId(patternIndex + 1, dontSendNotification);
}

void PatternPage::reloadTexts()
{
    // Tooltip texts are read on demand via componentText()/Tooltips.json;
    // just repaint so any visible hover card picks up the new wording.
    repaint();
}

void PatternPage::updateLockChooser()
{
    if (lock1Choice != nullptr)
        lock1Choice->setVisible(activeLock == 0);
    if (lock2Choice != nullptr)
        lock2Choice->setVisible(activeLock == 1);
}

juce::String PatternPage::trackLabelFor(int track) const
{
    return schlag::voiceEngineTrackCaption (track,
                                            schlag::voiceEnginesFromApvts (apvts));
}

void PatternPage::rebuildLockChooserLabels()
{
    const auto engines = schlag::voiceEnginesFromApvts (apvts);
    enum
    {
        kLockVoiceBlockCount = schlag::kLockTargetCount
    };
    auto refreshChoice = [this, &engines] (MacroSixChoice* choice,
                                            const String& paramId)
    {
        if (choice == nullptr)
            return;
        auto* box = dynamic_cast<ComboBox*> (&choice->comboBox());
        if (box == nullptr)
            return;
        box->clear (dontSendNotification);
        for (int i = 0; i < (int) kLockVoiceBlockCount; ++i)
            box->addItem (schlag::lockTargetDisplayLabel (i, engines), i + 1);
        const auto* raw = apvts.getRawParameterValue (paramId);
        const int selected = raw != nullptr
                                 ? (int) std::lround ((double) raw->load())
                                 : 0;
        box->setSelectedItemIndex (
            jlimit (0, (int) kLockVoiceBlockCount - 1, selected),
            dontSendNotification);
    };
    refreshChoice (lock1Choice.get(), "lock1Dest");
    refreshChoice (lock2Choice.get(), "lock2Dest");
}

void PatternPage::refreshVoiceEngines()
{
    rebuildLockChooserLabels();
    repaint();
}

int PatternPage::laneHeightPx() const
{
    const float cellW = (float) gridW / (float) jmax (1, visibleSteps());
    // Square cells use the full cell width; lane rows keep at least the
    // height needed by the track row controls.
    return jmax (24, roundToInt (cellW));
}

int PatternPage::detailTopPx() const
{
    return lanesY + 7 * laneHeightPx() + 12;
}

int PatternPage::detailHeightPx() const
{
    return jmax (48, detailBottom - detailTopPx());
}

void PatternPage::updateStepLayout()
{
    if (detailTabs.empty())
        return;
    const int steps = visibleSteps();
    if (laidOutSteps == steps)
        return;
    laidOutSteps = steps;
    resetButton.setBounds (56, detailTopPx(), 48, 18);
    for (int i = 0; i < (int) detailTabs.size(); ++i)
        if (auto* tab = detailTabs[(size_t) i].get())
            tab->setBounds (0, detailTopPx() + 20 + i * 28, 104, 26);
    repaint();
}

void PatternPage::timerCallback()
{
    if (auto* model = activeModel())
    {
        refreshFromModel();
        const bool running = model->isRunning();
        playing = (controller != nullptr && controller->isTransportPlaying()) || running;
        recording = controller != nullptr && controller->isRecording();
        playButton.setToggleState(playing, dontSendNotification);
        recButton.setToggleState(recording, dontSendNotification);

        for (int t = 0; t < 7; ++t)
            playheads[(size_t) t] = running ? (int) model->stepIndex(t) : 0;
        updatePatternLabel();
        repaint();
        return;
    }

    if (! playing)
        return;
    for (int t = 0; t < 7; ++t)
        playheads[(size_t) t] = (playheads[(size_t) t] + 1)
                                   % jmax (1, lengthAt (t));
    repaint();
}
