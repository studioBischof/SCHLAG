#include "SeqPage.h"

#include "model/LockTargets.h"
#include "model/PresetManager.h"

#include <algorithm>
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

struct LockSection
{
    const char* name;
    int first;
    int count;
};

struct LockVoice
{
    const char* name;
    const char* prefix;
    int start;
    int count;
    const LockSection* sections;
    int sectionCount;
};

constexpr LockSection kDrumLockSections[] = {
    { "Oscillator", 0, 4 },
    { "Amp EG", 4, 3 },
    { "Modulation", 7, 6 },
    { "FM", 13, 4 },
    { "Transient", 17, 3 },
    { "Filter", 20, 4 },
    { "LFO", 24, 8 },
    { "Mix", 32, 4 }
};

constexpr LockSection kSnareLockSections[] = {
    { "Oscillator", 0, 6 },
    { "Amp EG", 6, 4 },
    { "Modulation", 10, 6 },
    { "Transient", 16, 3 },
    { "Filter", 19, 4 },
    { "LFO", 23, 8 },
    { "Mix", 31, 4 }
};

constexpr LockSection kCymbalLockSections[] = {
    { "Oscillator", 0, 4 },
    { "Amp EG", 4, 4 },
    { "Modulation", 8, 3 },
    { "FM", 11, 6 },
    { "Transient", 17, 3 },
    { "Filter", 20, 4 },
    { "LFO", 24, 8 },
    { "Mix", 32, 4 }
};

constexpr LockVoice kLockVoices[] = {
    { "Drum 1", "D1 ", 2, 36, kDrumLockSections, 8 },
    { "Drum 2", "D2 ", 42, 36, kDrumLockSections, 8 },
    { "Drum 3", "D3 ", 78, 36, kDrumLockSections, 8 },
    { "Snare", "Snare ", 114, 35, kSnareLockSections, 7 },
    { "Cymbal", "Cym ", 149, 36, kCymbalLockSections, 8 },
    { "Hi-Hat", "Hat ", 185, 36, kCymbalLockSections, 8 }
};

String lockTargetLabel(int choiceIndex, const char* prefix = nullptr)
{
    if (choiceIndex < 0 || choiceIndex >= schlag::kLockTargetCount)
        return {};
    String label(schlag::kLockTargets[(size_t) choiceIndex].label);
    if (prefix != nullptr)
    {
        const String prefixText(prefix);
        if (prefixText.isNotEmpty() && label.startsWith(prefixText))
            label = label.substring(prefixText.length()).trim();
    }
    return label;
}

// Sequencer LOCK 1/2 parameter menu: same grouping as the modulation
// destination menus (voices first in fixed order, sections and entries
// alphabetically), with the folderless entries alphabetically below.
PopupMenu makeLockTargetPopup(int currentIndex)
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

    for (const auto& voice : kLockVoices)
    {
        PopupMenu voiceMenu;
        std::vector<int> sectionOrder;
        for (int s = 0; s < voice.sectionCount; ++s)
            sectionOrder.push_back(s);
        std::stable_sort(sectionOrder.begin(), sectionOrder.end(),
                         [&voice](int a, int b)
        {
            return String(voice.sections[a].name).compareIgnoreCase(
                       String(voice.sections[b].name)) < 0;
        });

        for (int sectionIndex : sectionOrder)
        {
            const auto& section = voice.sections[sectionIndex];
            PopupMenu sectionMenu;
            std::vector<int> itemOrder;
            for (int i = 0; i < section.count; ++i)
                itemOrder.push_back(i);
            std::stable_sort(itemOrder.begin(), itemOrder.end(),
                             [&voice, &section](int a, int b)
            {
                const int ia = voice.start + section.first + a;
                const int ib = voice.start + section.first + b;
                return lockTargetLabel(ia, voice.prefix)
                           .compareIgnoreCase(lockTargetLabel(ib, voice.prefix)) < 0;
            });
            for (int offset : itemOrder)
            {
                const int choiceIndex = voice.start + section.first + offset;
                addItem(sectionMenu, choiceIndex,
                        lockTargetLabel(choiceIndex, voice.prefix));
            }
            voiceMenu.addSubMenu(String(section.name), sectionMenu);
        }
        menu.addSubMenu(String(voice.name), voiceMenu);
    }

    std::vector<int> leaves;
    for (int index : { 0, 1, 38, 39, 40, 41 })
        if (index >= 0 && index < schlag::kLockTargetCount)
            leaves.push_back(index);
    std::stable_sort(leaves.begin(), leaves.end(), [](int a, int b)
    {
        return lockTargetLabel(a).compareIgnoreCase(lockTargetLabel(b)) < 0;
    });
    for (int index : leaves)
        addItem(menu, index, lockTargetLabel(index));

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
    onToggle = std::make_unique<MacroSixToggle>(apvts, "seqOn", "");
    onToggle->setLabelVisible(false);
    addAndMakeVisible(*onToggle);
    onToggle->setBounds(38, 4, 84, 26);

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
    patternBox.setTooltip("Select pattern");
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
    syncButton.setTooltip("Sync sequencer to the DAW timeline (OFF: run only from PLAY).");
    setupButton(resetButton, "RESET");

    const int patternRowY = 4 + rowShift;
    // The pattern row starts at the left page edge; every button shifts with it.
    patternBox.setBounds(0, patternRowY, 114, 26);
    prevButton.setBounds(118, patternRowY, 24, 26);
    nextButton.setBounds(146, patternRowY, 24, 26);
    loadPatternButton.setBounds(174, patternRowY, 42, 26);
    savePatternButton.setBounds(220, patternRowY, 44, 26);
    copyPatternButton.setBounds(268, patternRowY, 44, 26);
    pastePatternButton.setBounds(316, patternRowY, 46, 26);
    duplicateButton.setBounds(366, patternRowY, 64, 26);
    halveButton.setBounds(434, patternRowY, 58, 26);
    playButton.setBounds(496, patternRowY, 52, 26);
    recButton.setBounds(552, patternRowY, 52, 26);
    syncButton.setBounds(608, patternRowY, 52, 26);
    resetButton.setBounds(56, detailY, 48, 18);
    pastePatternButton.setEnabled(false);
    copyPatternButton.setTooltip("Copy the selected pattern slot to the pattern clipboard.");
    pastePatternButton.setTooltip("Paste the copied pattern into the selected pattern slot.");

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
    static const char* const tabTips[7] = {
        "Step velocity (1..127): loudness of this step",
        "Step probability (0..100%): chance that the step fires",
        "Step note (0..127): pitch of this step; turns NOTE LOCK off",
        "Ratchet / flam repeats inside the step (off, x2, x3, x4, x6, x8)",
        "Shift: negative = earlier (into the previous step), positive = later; up to 7/8 step",
        "Parameter lock 1: click a target parameter, then paint the lock value per step",
        "Parameter lock 2: click a target parameter, then paint the lock value per step"
    };
    for (int i = 0; i < 7; ++i)
    {
        auto tab = std::make_unique<MacroSixPushButton>(tabNames[i]);
        tab->setDrawsBox(true);
        tab->setCalmText(false);
        tab->setV05MaxFontHeight(10.5f);
        tab->setClickingTogglesState(false);
        tab->setTooltip(tabTips[i]);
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
        detailTabs[(size_t) i]->setBounds(0, 252 + rowShift + i * 30, 104, 28);
    detailTabs[0]->setToggleState(true, dontSendNotification);

    auto setupLockPopup = [this] (MacroSixChoice& choice, const String& paramId)
    {
        auto* choicePtr = &choice;
        choice.setOnShowPopup([this, choicePtr, paramId]
        {
            Component::SafePointer<MacroSixChoice> safeChoice(choicePtr);
            auto* parameter = dynamic_cast<AudioParameterChoice*>(apvts.getParameter(paramId));
            if (safeChoice == nullptr || parameter == nullptr)
                return;
            auto menu = makeLockTargetPopup(parameter->getIndex());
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
    addAndMakeVisible(*lock1Choice);
    lock1Choice->setBounds(112, 408 + rowShift, 200, 46);
    lock2Choice = std::make_unique<MacroSixChoice>(
        apvts, "lock2Dest", "Lock 2 Parameter");
    setupLockPopup(*lock2Choice, "lock2Dest");
    addChildComponent(*lock2Choice);
    lock2Choice->setBounds(112, 408 + rowShift, 200, 46);
    updateLockChooser();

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
    seqOptionButtons[0]->setTooltip("ON: selecting a preset in the main preset dropdown also loads its associated pattern. Loading patterns in SEQ never changes the kit.");
    seqOptionButtons[1]->setTooltip("ON: selecting a preset in the main preset dropdown also loads its associated pattern. Loading patterns in SEQ never changes the kit.");
    seqOptionButtons[2]->setTooltip("ON: presets set notes - every step plays at the pitch of the loaded preset; the note stored in the pattern is ignored.");
    seqOptionButtons[3]->setTooltip("ON: presets set notes - every step plays at the pitch of the loaded preset; the note stored in the pattern is ignored.");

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
    presetPatternButton.setBounds(410, 486 + rowShift, 250, 26);
    presetPatternButton.setTooltip("Switch between the patterns that belong to the selected preset kit.");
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
    presetPatternButton.setTooltip (
        project + " pattern " + String (location.slot + 1)
        + " - click for the next pattern of this preset ("
        + String ((int) presetPatternChoices.size()) + " total)");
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

    // Page title left of the ON/OFF switch, matching the FX page heading.
    g.setFont(Font(klangfont::options(15.0f, Font::bold)));
    g.setColour(polytheme::accent);
    g.drawText("SEQ", 0, 4, 36, 26, Justification::centredLeft, false);

    // 32 steps fill the whole section width while every track fits into 32;
    // the grid only expands to 64 columns when a track needs more than 32.
    const int stepsShown = visibleSteps();
    const int barCount = stepsShown / 16;
    const float cellW = (float) gridW / (float) stepsShown;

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
        g.drawText(trackNames[t], kTrackLabelX, y, kTrackLabelW, laneH,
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
            const auto cell = Rectangle<float>(
                gridX + s * cellW + 0.5f, y + 2.0f,
                cellW - 1.0f, laneH - 4.0f);
            const bool inside = s < lengthAt(t);
            const bool on = inside && isOn(t, s);

            if (on)
            {
                const float v = (float) velocityAt(t, s) / 127.0f;
                const float alpha = silenced ? 0.30f : 0.45f + 0.55f * v;
                const auto stepColour = t == selectedTrack ? color::accent::red
                                                           : color::indicator::ink;
                g.setColour(stepColour.withAlpha(alpha));
            }
            else
            {
                auto base = (s % 4 == 0)
                                ? klangtheme::segmented::activeFill
                                : klangtheme::segmented::inactiveFill;
                if (! inside)
                    base = base.withMultipliedAlpha(0.4f);
                if (silenced)
                    base = base.withMultipliedAlpha(0.6f);
                g.setColour(base);
            }
            g.fillRoundedRectangle(cell, 1.5f);

            // Each lane has its own playhead: a shorter track wraps without
            // moving the playhead markers of the longer tracks.
            if (playing && playheads[(size_t) t] == s)
            {
                g.setColour(color::text::primaryWhite);
                g.drawRoundedRectangle(cell.expanded(0.5f), 1.5f, 1.2f);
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
    g.drawText(trackNames[selectedTrack], 0, detailY, 54, 18,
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
        g.setColour(color::indicator::ink.withAlpha(0.9f));
        g.fillRoundedRectangle(bar, 1.5f);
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
        g.drawText("PRESET PATTERN", 410, 462 + rowShift, 180, 16,
                   Justification::centredLeft, false);
}

void PatternPage::mouseDown(const MouseEvent& e)
{
    dragMode = DragMode::None;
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
        && e.y >= detailY && e.y < detailY + detailH)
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
        if (e.y < detailY || e.y >= detailY + detailH)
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

void PatternPage::mouseUp(const MouseEvent&)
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
}

int PatternPage::trackAt(int y) const
{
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
    const float v = jlimit(
        0.0f, 1.0f,
        ((float) (detailY + detailH - 8) - (float) y)
            / ((float) detailH - 16.0f));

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
        String tip = "PATTERN " + String(active + 1).paddedLeft('0', 2);
        if (pending != active)
            tip += " -> " + String(pending + 1).paddedLeft('0', 2);
        patternBox.setTooltip(tip);
        return;
    }
    patternBox.setSelectedId(patternIndex + 1, dontSendNotification);
}

void PatternPage::updateLockChooser()
{
    if (lock1Choice != nullptr)
        lock1Choice->setVisible(activeLock == 0);
    if (lock2Choice != nullptr)
        lock2Choice->setVisible(activeLock == 1);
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
