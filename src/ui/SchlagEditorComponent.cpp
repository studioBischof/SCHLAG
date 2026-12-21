#include "SchlagEditorComponent.h"

#include <algorithm>
#include <cmath>

#include "BrowserPopup.h"
#include "SchlagController.h"
#include "SchlagData.h"
#include "SchlagLogo.h"
#include "model/PresetManager.h"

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

// The VOICE MIXER faders are the kit's per-voice Volume parameters
// (p88..p93: Drum 1-3, Snare, Cymbal, Hihat).
constexpr int kMixerVolumeParam[6] = { 88, 89, 90, 91, 92, 93 };

const MockParamDef* findParamDef(int index)
{
    for (const auto& p : mockParams())
        if (p.index == index)
            return &p;
    return nullptr;
}
} // namespace

// ---------------------------------------------------------------------------
// Small painted helpers
// ---------------------------------------------------------------------------
void HeaderMeter::paint(Graphics& g)
{
    const auto r = getLocalBounds().toFloat();
    g.setColour(color::surface::controlWell);
    g.fillRoundedRectangle(r, geometry::radiusControl);
    g.setColour(color::border::hairline);
    g.drawRoundedRectangle(r.reduced(0.5f), geometry::radiusControl,
                           geometry::strokeHairline);

    auto inner = r.reduced(2.0f);
    const float fillH = inner.getHeight() * 0.58f;
    g.setColour(color::indicator::ink);
    g.fillRect(inner.withTop(inner.getBottom() - fillH));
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
                             const String& paramId, const String& labelText)
{
    label.setText(labelText.toUpperCase(), dontSendNotification);
    styleCaptionLabel(label);
    label.setJustificationType(Justification::centredLeft);
    addAndMakeVisible(label);

    toggle = std::make_unique<MacroSixToggle>(state, paramId, "");
    toggle->setLabelVisible(false);
    addAndMakeVisible(*toggle);
}

void LabeledToggle::resized()
{
    auto r = getLocalBounds();
    label.setBounds(r.removeFromTop(designtokens::choiceLabelHeight));
    toggle->setBounds(r.removeFromTop(designtokens::choiceBoxHeight));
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

CopyHintComponent::CopyHintComponent()
{
    setInterceptsMouseClicks(false, false);
}

void CopyHintComponent::paint(Graphics& g)
{
    g.setFont(Font(klangfont::options(9.0f)));
    g.setColour(color::text::mutedGray);
    const char* const lines[2] = {
        "COPY / PASTE copies this voice's settings",
        "to another voice of the same type, any preset."
    };
    int y = 0;
    for (const auto* line : lines)
    {
        g.drawText(line, 0, y, getWidth(), 13,
                   Justification::centredLeft, false);
        y += 13;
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

void VoiceTabButton::paintButton(Graphics& g, bool highlighted, bool down)
{
    MacroSixPushButton::paintButton(g, highlighted, down);
    if (signalLevel <= 0.01f)
        return;

    const auto r = getLocalBounds();
    const float strength = signalLevel;

    // Soft wash behind the word plus a brighter label: works for the active
    // tab (already white + underline) and for the inactive ones.
    g.setColour(color::text::primaryWhite.withAlpha(0.14f * strength));
    g.fillRoundedRectangle(r.toFloat().reduced(2.0f, 3.0f),
                           geometry::radiusControl);

    auto font = Font(klangfont::options(
        jmin(12.5f, (float) getHeight() * designtokens::typography::heightRatio)));
    font = font.boldened();
    g.setFont(font);
    g.setColour(color::text::primaryWhite.withAlpha(0.35f + 0.65f * strength));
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
    buildSections();
    buildMixer();
    setupHeaderButton(copyButton, "Copy", 11);
    setupHeaderButton(pasteButton, "Paste", 11);
    addAndMakeVisible(copyHint);
    rebuildVoiceControls();

    fxOverlay = std::make_unique<FxOverlay>(apvts, [this] { setPage(0); });
    addChildComponent(*fxOverlay);
    fxOverlay->setBounds(designtokens::edgeMargin, kBodyTop,
                         kContentRight - designtokens::edgeMargin, kBodyHeight);

    seqPage = std::make_unique<PatternPage>(apvts, controller);
    addChildComponent(*seqPage);
    seqPage->setBounds(designtokens::edgeMargin, kBodyTop,
                       kContentRight - designtokens::edgeMargin, kBodyHeight);

    morphPage = std::make_unique<MorphPage>(apvts);
    addChildComponent(*morphPage);
    morphPage->setBounds(designtokens::edgeMargin, kBodyTop,
                         kContentRight - designtokens::edgeMargin, kBodyHeight);

    settingsPage = std::make_unique<SettingsPage>(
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

    if (controller != nullptr)
        startTimerHz(30);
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
}

void SchlagEditorComponent::loadPresetAt(int index)
{
    auto* pm = presetManager();
    if (pm == nullptr)
        return;
    if (pm->loadPreset(index, apvts))
    {
        currentPresetIndex = index;
        presetBox.setSelectedId(index + 1, dontSendNotification);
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
        pm->loadProjectPatterns(project, *model);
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
    auto addEntry = [](polyui::BrowserFolderNode& node, const juce::String& name, int id)
    {
        polyui::BrowserEntry entry;
        entry.folder = node.key;
        entry.name = name;
        entry.id = id;
        node.entries.push_back(std::move(entry));
    };

    // Init Kit lives at the bank root (pinned above the folders).
    for (int i = 0; i < (int) list.size(); ++i)
        if (list[(size_t) i].kind == schlag::PresetInfo::Kind::InitKit)
            addEntry(tree, list[(size_t) i].name, i);

    // ELABS factory kits.
    if (std::any_of(list.begin(), list.end(),
                    [](const schlag::PresetInfo& info) { return info.folder == "ELABS"; }))
    {
        auto& elabs = tree.getOrCreateFolder("ELABS", "ELABS");
        for (int i = 0; i < (int) list.size(); ++i)
            if (list[(size_t) i].folder == "ELABS")
                addEntry(elabs, list[(size_t) i].name, i);
    }

    // Imported kits: User Presets, nested by their original library bank.
    for (int i = 0; i < (int) list.size(); ++i)
    {
        if (list[(size_t) i].folder != "User Presets")
            continue;
        auto& user = tree.getOrCreateFolder("User Presets", "User Presets");
        const auto& bank = list[(size_t) i].bank;
        if (bank.isNotEmpty())
        {
            auto& bankNode = user.getOrCreateFolder(bank, "User Presets/" + bank);
            addEntry(bankNode, list[(size_t) i].name, i);
        }
        else
        {
            addEntry(user, list[(size_t) i].name, i);
        }
    }

    // Presets saved from the plugin (Documents/SCHLAG/presets).
    for (int i = 0; i < (int) list.size(); ++i)
    {
        if (list[(size_t) i].folder != "My Presets")
            continue;
        auto& saved = tree.getOrCreateFolder("My Presets", "My Presets");
        addEntry(saved, list[(size_t) i].name, i);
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
        presetBrowser->leftHeaderTitle = "PRESETS";
        presetBrowser->emptyEntryText = "No presets";
        presetBrowser->emptyFolderText = "Empty folder";
        presetBrowser->openFirstFolderIfUnselected = false;
        presetBrowser->foldersBeforeRootEntries = true;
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

void SchlagEditorComponent::savePreset(bool askForName)
{
    auto* pm = presetManager();
    if (pm == nullptr)
        return;
    const auto& list = pm->getPresets();
    if (! askForName && currentPresetIndex >= 0 && currentPresetIndex < (int) list.size()
        && list[(size_t) currentPresetIndex].kind == schlag::PresetInfo::Kind::UserPreset)
    {
        const int index = pm->saveUserPreset(list[(size_t) currentPresetIndex].name, apvts);
        if (index >= 0)
        {
            currentPresetIndex = index;
            refreshPresetList();
        }
        return;
    }

    const juce::String suggested =
        currentPresetIndex >= 0 && currentPresetIndex < (int) list.size()
            ? list[(size_t) currentPresetIndex].name
            : juce::String("New Preset");
    presetFileChooser = std::make_unique<juce::FileChooser>(
        "Save Preset", pm->getUserFolder().getChildFile(suggested + ".xml"), "*.xml");
    juce::Component::SafePointer<SchlagEditorComponent> safeThis(this);
    presetFileChooser->launchAsync(
        juce::FileBrowserComponent::saveMode
            | juce::FileBrowserComponent::canSelectFiles
            | juce::FileBrowserComponent::warnAboutOverwriting,
        [safeThis](const juce::FileChooser& chooser)
        {
            const auto file = chooser.getResult();
            if (safeThis == nullptr || file == juce::File())
                return;
            if (auto* manager = safeThis->presetManager())
            {
                const int index = manager->saveUserPreset(file.getFileNameWithoutExtension(),
                                                          safeThis->apvts);
                if (index >= 0)
                {
                    safeThis->currentPresetIndex = index;
                    safeThis->refreshPresetList();
                }
            }
        });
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
    updateTabs();
    rebuildVoiceControls();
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
        if (voiceTabs[(size_t) i] != nullptr)
            voiceTabs[(size_t) i]->setToggleState(
                currentPage == 0 && i == currentVoice, dontSendNotification);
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
    copyHint.setVisible(voice);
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
    const float tabGap = 22.0f;
    const float toggleWidth = 10.0f;
    const float toggleGap = 0.0f;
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
    headerMeter.setBounds(712, 8, 8, 28);

    // Copy / Paste at the bottom left of every voice page, spanning the
    // full section-column width and flush with the modules' bottom edge.
    copyButton.setBounds(designtokens::edgeMargin, 648, 108, 28);
    pasteButton.setBounds(designtokens::edgeMargin + 116, 648, 108, 28);
    copyHint.setBounds(designtokens::edgeMargin, 616,
                       designtokens::columnWidth, 26);

    // Sections
    for (auto& s : sections)
        s.frame->setBounds(s.x, s.y, s.width, s.height);

    // Voice mixer: directly below MIX, in the normal section column.
    if (mixerFrame != nullptr)
    {
        const int mixerX = designtokens::edgeMargin
                           + 2 * (designtokens::columnWidth
                                  + designtokens::columnGap);
        // Same 16 px section gap as everywhere else; the card is 190 px tall
        // (title 32 + fader 140 + label row 18) and ends flush at y = 676.
        const int mixerY = kBodyTop + 180 + designtokens::sectionGap
                           + 180 + designtokens::sectionGap;
        const int mixerW = designtokens::columnWidth;
        const int mixerH = designtokens::contentTop + kMixerFaderH + 18;
        mixerFrame->setBounds(mixerX, mixerY, mixerW, mixerH);
        layoutMixer();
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

    // First row: Undo/Redo, preset dropdown + prev/next, Save / Save As.
    setupHeaderButton(undoButton, "<", 12);
    setupHeaderButton(redoButton, ">", 12);
    if (controller != nullptr)
    {
        undoButton.onClick = [this]
        {
            controller->undo();
            undoButton.flashFor(120);
        };
        redoButton.onClick = [this]
        {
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

    // oscFrame only exists once addSection ran (first left column, group 0):
    // wire the HI-HAT CLOSED / OPEN title switch here, after the loop.
    if (oscFrame != nullptr)
    {
        oscFrame->onStateClick = [this](bool open)
        {
            if (currentVoice != 5 || hiHatOpen == open)
                return;
            hiHatOpen = open;
            rebuildVoiceControls();
        };
    }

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
    const int faderW = 24;
    const int channelPitch = 34;
    const int meterW = 2;
    const int labelH = 12;
    // Captions sit centred between the lower end of the drawn fader (the track
    // bottom, 12.5 px above the fader component's bottom) and the card border.
    const int visibleFaderBottom = 32 + kMixerFaderH - kMixerMeterTop;
    const int cardH = designtokens::contentTop + kMixerFaderH + 18;
    const int labelY = (visibleFaderBottom + cardH) / 2 - labelH / 2;
    for (int i = 0; i < 6; ++i)
    {
        const int faderX = 12 + i * channelPitch;
        auto* fader = mixerControls[(size_t) i].get();
        fader->setBounds(faderX, 32, faderW, kMixerFaderH);

        if (auto* meter = mixerLevelMeters[(size_t) i].get())
            meter->setBounds(faderX + faderW - 2, 32 + kMixerMeterTop, meterW,
                             kMixerMeterH);

        if (auto* label = mixerCaptionLabels[(size_t) i].get())
            label->setBounds(faderX - 5, labelY, channelPitch, labelH);
    }

    if (mixerCurveOverlay != nullptr)
        mixerCurveOverlay->setBounds(12, 32, 198, kMixerFaderH);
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
        oscFrame->setTitleClickable(hiHat);
        if (hiHat)
        {
            oscFrame->showSubTitles = true;
            oscFrame->setDualTitle("HI-HAT CLOSED", "HI-HAT OPEN",
                                   hiHatOpen);
        }
        else
        {
            oscFrame->clearDualTitle();
            oscFrame->setTitle("OSC");
        }
    }

    const int pageIndex = (currentVoice == 5 && hiHatOpen) ? 6 : currentVoice;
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
        // Hi-Hat: OSC and AEG live together in one toggleable CL/OP group.
        if (currentVoice == 5 && s.group == 0)
        {
            s.width = 2 * designtokens::columnWidth
                      + designtokens::columnGap;
            auto addGroup = [&](int groupIndex)
            {
                for (const auto& slot : page[(size_t) groupIndex])
                {
                    if (slot.param < 0)
                        continue;
                    bool isChoice = false;
                    auto comp = makeControl(slot, isChoice);
                    if (comp == nullptr)
                        continue;
                    auto* raw = comp.get();
                    s.frame->addAndMakeVisible(*raw);
                    s.controls.push_back({ std::move(comp), isChoice });
                }
            };
            addGroup(0);
            s.splitCount = (int) s.controls.size();
            addGroup(1);
            s.visible = true;
            s.rowCount = 2;
            s.height = designtokens::contentTop + 16
                       + 2 * designtokens::rowKnobs
                       + designtokens::knobRowGap2 + 8;
            layoutSectionControls(s);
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
            // repeated as a knob in MIX (Pan, Smp Rate, Drive, Output stay).
            const int volumeParam = kMixerVolumeParam[currentVoice];
            slots.erase(std::remove_if(slots.begin(), slots.end(),
                                       [volumeParam](const MockSlot& slot)
                                       { return slot.param == volumeParam; }),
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
            s.controls.push_back({ std::move(comp), isChoice });
        }

        // Empty sections (e.g. FM on the snare) are removed instead of
        // showing an empty card.
        s.visible = !s.controls.empty();
        if (s.visible)
        {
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
        if (currentVoice == 5 && s.group == 0)
            nextY[1] = s.y + s.height + designtokens::sectionGap;
        nextY[s.column] += s.height + designtokens::sectionGap;
        s.frame->setBounds(s.x, s.y, s.width, s.height);
    }

    updatePageVisibility();
}

void SchlagEditorComponent::layoutSectionControls(VoiceSection& s)
{
    const int contentX = designtokens::sectionInsetX;

    if (s.splitCount > 0)
    {
        const int gap = designtokens::knobRowGap2;
        const int halfW = (s.width - 2 * contentX
                           - designtokens::columnGap) / 2;
        const int colW = (halfW - 2 * gap) / 3;
        for (int i = 0; i < (int) s.controls.size(); ++i)
        {
            const bool right = i >= s.splitCount;
            const int local = right ? i - s.splitCount : i;
            const int col = local % 3;
            const int row = local / 3;
            const int x = contentX
                          + (right ? halfW + designtokens::columnGap : 0)
                          + col * (colW + gap);
            const int y = designtokens::contentTop + 16
                          + row * (designtokens::rowKnobs + gap);
            const int h = s.controls[(size_t) i].isChoice
                              ? 46
                              : designtokens::rowKnobs;
            s.controls[(size_t) i].comp->setBounds(x, y, colW, h);
        }
        return;
    }

    const int cols = s.group == 1
                         ? ((int) s.controls.size() >= 4 ? 4 : 3)
                         : 3;
    const int gap = designtokens::knobRowGap2;
    const int rowGap = s.group == 2 ? 16 : gap;
    const int colW = (designtokens::columnWidth
                      - 2 * designtokens::sectionInsetX
                      - (cols - 1) * gap) / cols;

    for (int i = 0; i < (int) s.controls.size(); ++i)
    {
        const int col = i % cols;
        const int row = i / cols;
        const int x = contentX + col * (colW + gap);
        const int y = designtokens::contentTop
                      + row * (designtokens::rowKnobs + rowGap);
        const int h = s.controls[(size_t) i].isChoice ? 46 : designtokens::rowKnobs;
        s.controls[(size_t) i].comp->setBounds(x, y, colW, h);
    }
}
