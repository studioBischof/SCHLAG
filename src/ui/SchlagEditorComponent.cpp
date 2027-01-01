#include "SchlagEditorComponent.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <numeric>
#include <set>
#include <typeinfo>

#include "BrowserPopup.h"
#include "SchlagController.h"
#include "SchlagData.h"
#include "SchlagGraphWidgets.h"
#include "SchlagLogo.h"
#include "SchlagTexts.h"
#include "model/GuiState.h"
#include "model/Morph.h"
#include "model/OscWaveParams.h"
#include "model/PresetManager.h"
#include "model/SampleLibrary.h"
#include "model/SampleRefs.h"
#include "model/Routing.h"
#include "model/VoiceDestinations.h"
#include "model/VoiceEngines.h"
#include "model/VisualCurves.h"
#include "ui/ExplanationTooltip.h"
#include "ui/PresetDialog.h"

using namespace juce;
using namespace klangtheme;
using namespace polyui;
using namespace schlagui;

namespace
{
// Visibility through the whole parent chain (unlike isShowing(), which also
// requires a native peer; headless checks have no peer).
bool isEffectivelyVisible(const juce::Component* component)
{
    for (const auto* c = component; c != nullptr; c = c->getParentComponent())
        if (! c->isVisible())
            return false;

    return component != nullptr;
}

bool isSingleToggleKey(const juce::KeyPress& key)
{
    return key.getKeyCode() == juce::KeyPress::returnKey
           || key.getKeyCode() == juce::KeyPress::spaceKey;
}
} // namespace

// Overlay shown after loading a preset/state when referenced sample files are
// missing from Documents/SCHLAG/samples. One missing oscillator wave is shown
// at a time: assign a replacement sample or cancel (leave it unassigned).
class MissingSamplesOverlay : public juce::Component
{
public:
    MissingSamplesOverlay(juce::AudioProcessorValueTreeState& apvtsIn,
                          std::function<void()> onAppliedIn)
        : apvts(apvtsIn), onApplied(std::move(onAppliedIn))
    {
        setVisible(false);
        setInterceptsMouseClicks(true, true);

        addAndMakeVisible(title);
        title.setText("MISSING SAMPLE", dontSendNotification);
        title.setFont(Font(klangfont::options(14.0f, Font::bold)));
        title.setColour(Label::textColourId, polytheme::accent);
        title.setInterceptsMouseClicks(false, false);

        addAndMakeVisible(message);
        message.setFont(Font(klangfont::options(10.5f)));
        message.setColour(Label::textColourId, color::text::primaryWhite);
        message.setJustificationType(Justification::centredLeft);
        message.setInterceptsMouseClicks(false, false);

        addAndMakeVisible(sampleBox);
        sampleBox.setLookAndFeel(&editorLookAndFeel());
        sampleBox.setColour(ComboBox::backgroundColourId, color::surface::controlWell);
        sampleBox.setColour(ComboBox::textColourId, color::text::primaryWhite);
        sampleBox.setColour(ComboBox::outlineColourId, color::border::hairline);
        sampleBox.setColour(ComboBox::arrowColourId, polytheme::accent);
        sampleBox.setTextWhenNothingSelected("Choose a replacement sample");
        schlag::tooltips::apply (sampleBox, "missingSampleBox");

        addAndMakeVisible(assignButton);
        assignButton.setButtonText("ASSIGN SAMPLE");
        assignButton.setDrawsBox(true);
        assignButton.setCalmText(false);
        assignButton.setV05MaxFontHeight(10.0f);
        assignButton.onClick = [this] { assignSelected(); };
        schlag::tooltips::apply (assignButton, "missingAssign");

        addAndMakeVisible(cancelButton);
        cancelButton.setButtonText("CANCEL");
        cancelButton.setDrawsBox(true);
        cancelButton.setCalmText(false);
        cancelButton.setV05MaxFontHeight(10.0f);
        cancelButton.onClick = [this] { skipCurrent(); };
        schlag::tooltips::apply (cancelButton, "missingCancel");
        setTitleAndDescription();
    }

    ~MissingSamplesOverlay() override
    {
        sampleBox.setLookAndFeel(nullptr);
    }

    void setTitleAndDescription()
    {
        setTitle("Missing sample");
        setDescription("Assign a replacement sample or leave it unassigned");
        sampleBox.setTitle("Replacement sample");
        sampleBox.setDescription("Choose a replacement sample from Documents/SCHLAG/samples");
        assignButton.setTitle("Assign sample");
        assignButton.setDescription("Assign the selected sample to the missing oscillator wave");
        cancelButton.setTitle("Cancel");
        cancelButton.setDescription("Skip this missing sample");
    }

    void enqueue (std::vector<schlag::samplerefs::MissingSample> items)
    {
        pending.insert (pending.end(), items.begin(), items.end());
        if (! isVisible())
            showNext();
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colours::black.withAlpha (0.55f));
        const auto card = cardBounds().toFloat();
        g.setColour (color::surface::panel);
        g.fillRoundedRectangle (card, geometry::radiusPanel);
        g.setColour (color::border::hairline);
        g.drawRoundedRectangle (card.reduced (0.5f), geometry::radiusPanel,
                                geometry::strokeHairline);
    }

    void resized() override
    {
        const auto card = cardBounds();
        title.setBounds (card.getX() + 18, card.getY() + 14,
                         card.getWidth() - 36, 22);
        message.setBounds (card.getX() + 18, card.getY() + 42,
                           card.getWidth() - 36, 48);
        sampleBox.setBounds (card.getX() + 18, card.getY() + 94,
                             card.getWidth() - 36, 28);
        assignButton.setBounds (card.getX() + 18, card.getY() + 138, 150, 28);
        cancelButton.setBounds (card.getX() + 178, card.getY() + 138, 90, 28);
    }

private:
    juce::Rectangle<int> cardBounds() const
    {
        const int w = juce::jlimit (320, 480, juce::jmax (320, getWidth() - 40));
        const int h = 184;
        return juce::Rectangle<int> (w, h).withCentre (getLocalBounds().getCentre());
    }

    static juce::String paramLabel (const juce::String& paramId)
    {
        int index = -1;
        if (schlag::samplerefs::isWaveParamId (paramId, &index))
            for (const auto& def : mockParams())
                if (def.index == index)
                    return def.name;
        return paramId;
    }

    void showNext()
    {
        if (pending.empty())
        {
            current = {};
            setVisible (false);
            repaint();
            return;
        }
        current = pending.front();
        pending.erase (pending.begin());

        message.setText ("The preset uses \"" + current.fileName
                             + "\"\nfor " + paramLabel (current.paramId)
                             + ", but the file was not found in\n"
                               "Documents/SCHLAG/samples.",
                         dontSendNotification);

        sampleBox.clear (dontSendNotification);
        sampleBox.setEnabled (false);
        assignButton.setEnabled (false);
        if (const auto snapshot = schlag::SampleLibrary::instance().current())
        {
            for (int i = 0; i < (int) snapshot->size(); ++i)
            {
                const auto& entry = (*snapshot)[(size_t) i];
                const auto label = entry.fileName.isNotEmpty() ? entry.fileName
                                                               : entry.displayName;
                sampleBox.addItem (label, i + 1);
            }
        }
        if (sampleBox.getNumItems() > 0)
        {
            sampleBox.setSelectedItemIndex (0, dontSendNotification);
            sampleBox.setEnabled (true);
            assignButton.setEnabled (true);
        }
        setVisible (true);
        toFront (true);
        resized();
        repaint();
    }

    void assignSelected()
    {
        const int selected = sampleBox.getSelectedItemIndex();
        if (selected < 0)
            return;
        const int choice = schlag::kOscWaveStockCount + selected;
        if (auto* param = dynamic_cast<juce::AudioParameterChoice*> (
                apvts.getParameter (current.paramId)))
        {
            param->setValueNotifyingHost (param->convertTo0to1 ((float) choice));
            schlag::samplerefs::setSampleRefForParam (apvts, current.paramId, choice);
        }
        if (onApplied != nullptr)
            onApplied();
        if (! pending.empty())
            showNext();
        else
        {
            current = {};
            setVisible (false);
            repaint();
        }
    }

    void skipCurrent()
    {
        if (! pending.empty())
            showNext();
        else
        {
            current = {};
            setVisible (false);
            repaint();
        }
    }

    juce::AudioProcessorValueTreeState& apvts;
    std::function<void()> onApplied;
    std::vector<schlag::samplerefs::MissingSample> pending;
    schlag::samplerefs::MissingSample current;
    juce::Label title, message;
    juce::ComboBox sampleBox;
    MacroSixPushButton assignButton { "ASSIGN SAMPLE" };
    MacroSixPushButton cancelButton { "CANCEL" };
};

namespace
{
// The KLANG vertical fader draws its groove inside the component from
// 12.5 px (thumb radius 8 + cap inset 4.5) to height - 12.5 px. The level
// meter line uses the same span so both end on the same line.
constexpr int kMixerMeterTop = 12;

// Voice-page graph geometry: curve panel above AEG/FILTER knobs, SCOPE card
// below CLICK in the first column.
constexpr int kCurveHeight = 60;
constexpr int kCurveGap = 8;
constexpr int kCurveOffset = kCurveHeight + kCurveGap;
constexpr int kScopeHeight = 140;

// Combined TONE section (OSC / FM / MOD / CLICK inside one card). The first
// sub-heading row uses the same title coordinates as the normal section
// frames (titleInsetY / contentTop) so it lines up with FILTER, MIX, etc.
constexpr int kToneHeadingHeight = 21;
constexpr int kToneBlockGap = 24;
constexpr int kToneColumnGap = 16;
constexpr int kToneContentInset = 12;
constexpr int kToneContentTop = designtokens::titleInsetY;
constexpr int kToneContentBottom = 29;

// Merged MIX + VOICE MIXER card: the second sub-heading follows the MIX
// controls with the same block gap as the combined TONE card. Body height
// holds the mixer faders, captions and SOLO row plus the bottom padding.
constexpr int kMixerBlockGap = kToneBlockGap;
constexpr int kMixerBodyHeight = 158 + 4 + 12 + 4 + 20 + 8;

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

// COARSE is the 0..127 LXR kit note field offset by MIDI note 60, so its
// actual value range is -60..+67 (MIDI note 0..127 around C4). Keep that
// asymmetry in the value/parameter range, but draw and drag zero at the
// physical centre: half the knob travel covers -60..0, the other half 0..+67.
NormalisableRange<double> makeZeroCentredRange (double minValue, double maxValue)
{
    jassert (minValue < 0.0 && maxValue > 0.0);
    const double negativeSpan = -minValue;
    const double positiveSpan = maxValue;
    return NormalisableRange<double>(
        minValue, maxValue,
        [negativeSpan, positiveSpan] (double, double, double proportion)
        {
            const double p = jlimit (0.0, 1.0, proportion);
            if (p <= 0.5)
                return -negativeSpan + p * 2.0 * negativeSpan;
            return (p - 0.5) * 2.0 * positiveSpan;
        },
        [negativeSpan, positiveSpan] (double, double, double value)
        {
            const double v = jlimit (-negativeSpan, positiveSpan, value);
            if (v <= 0.0)
                return 0.5 * (v + negativeSpan) / negativeSpan;
            return 0.5 + 0.5 * v / positiveSpan;
        },
        [minValue, maxValue] (double, double, double value)
        {
            return jlimit (minValue, maxValue, std::round (value));
        });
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

// ComboBox draws its current item in a private Label child. Its text is
// truncated when the natural single-line width no longer fits the text area
// (drawFittedText then wraps/scales/ellipsises it).
Label* findComboBoxTextLabel (ComboBox& box)
{
    for (auto* child : box.getChildren())
        if (auto* label = dynamic_cast<Label*> (child))
            return label;
    return nullptr;
}

bool isComboTextTruncated (ComboBox& box)
{
    const auto text = box.getText();
    if (text.isEmpty())
        return false;
    auto* label = findComboBoxTextLabel (box);
    if (label == nullptr)
        return false;
    const auto textArea = label->getBorderSize().subtractedFrom (label->getLocalBounds());
    if (textArea.getWidth() <= 0)
        return false;
    const float naturalWidth = GlyphArrangement::getStringWidth (label->getFont(), text);
    return naturalWidth > (float) textArea.getWidth() + 0.5f;
}

void collectComboBoxes (Component& root, std::vector<Component*>& out)
{
    if (auto* combo = dynamic_cast<ComboBox*> (&root))
        out.push_back (combo);
    for (auto* child : root.getChildren())
        collectComboBoxes (*child, out);
}

// ---------------------------------------------------------------------------
// Modulation destination menus: the engine table has 6 voices x ~38
// destinations (+ Off / global Sample Rate + two engine-only role targets).
// Grouping the flat 231-entry list into voice and section submenus keeps
// every popup short. Indices 0..228 are still the original hardware
// AudioParameterChoice values, so presets and automation stay untouched; the
// visible labels/grouping follow each slot's engine.
String destinationChoiceName(const MockParamDef& def, int index)
{
    return index >= 0 && index < (int) def.choices.size()
               ? String(def.choices[(size_t) index])
               : String();
}

PopupMenu makeDestinationPopup(const MockParamDef& def, int currentIndex,
                               const std::array<int, 6>& engines)
{
    PopupMenu menu;
    menu.setLookAndFeel(&editorLookAndFeel());

    auto addChoice = [&def, currentIndex](PopupMenu& target, int index)
    {
        if (index < 0 || index >= (int) def.choices.size())
            return;
        target.addItem(index + 1, destinationChoiceName(def, index), true,
                       index == currentIndex);
    };

    // Destination menus put the voices first in slot order, with each voice's
    // sections and entries reflecting its currently assigned engine, then the
    // folderless entries alphabetically below.
    for (int slot = 0; slot < 6; ++slot)
    {
        const int engine = engines[(size_t) slot];
        const auto entries = schlag::voiceDestinationEntries(slot, engine, false);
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
                const int choice = schlag::modTargetChoiceForParam(slot, entry->param);
                if (choice < 0 || choice >= (int) def.choices.size())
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

    std::vector<int> leaves { 0 };
    if (def.choices.size() > 1)
        leaves.push_back(1);
    std::stable_sort(leaves.begin(), leaves.end(), [&def](int a, int b)
    {
        return destinationChoiceName(def, a).compareIgnoreCase(
                   destinationChoiceName(def, b)) < 0;
    });
    for (int index : leaves)
        addChoice(menu, index);

    return menu;
}

void sortPresetBrowserFolder(polyui::BrowserFolderNode& node)
{
    const auto byName = [](const auto& a, const auto& b)
    {
        const int cmp = a.name.compareIgnoreCase(b.name);
        return cmp != 0 ? cmp < 0 : a.name < b.name;
    };
    std::sort(node.entries.begin(), node.entries.end(), byName);
    std::sort(node.folders.begin(), node.folders.end(), byName);
    for (auto& folder : node.folders)
        sortPresetBrowserFolder(folder);
}

// Primary voice-page sections per the shared KLANG section highlighting
// (OSC, AEG, FM, CLICK, FILTER, MOD); LFO, MIX, SCOPE and VOICE MIXER are
// secondary.
bool isPrimaryVoiceSectionGroup (int group)
{
    return group == 0 || group == 1 || group == 2 || group == 3 || group == 4
           || group == 5 || group == 8;
}

// Dropdowns that sit without a caption heading: Filter Type, and the wave
// selectors of OSC, FM and CLICK (they only take the 28 px combo height).
bool isCaptionlessChoiceParam (int paramIndex)
{
    return (paramIndex >= 191 && paramIndex <= 196)
           || (paramIndex >= 1 && paramIndex <= 7)
           || (paramIndex >= 20 && paramIndex <= 26)
           || (paramIndex >= 203 && paramIndex <= 208);
}

constexpr int kPatternSetIdBase = 1000;

// Single source of truth for the preset-browser folder tree: the browser
// popup displays it, and the header < / > buttons step through the entries of
// the current preset's folder in this exact order.
polyui::BrowserFolderNode buildPresetBrowserTree (schlag::PresetManager& pm,
                                                  bool patternMode,
                                                  bool includePatternSets)
{
    const auto& list = pm.getPresets();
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
    auto addPresetEntry = [&](polyui::BrowserFolderNode& node, int i)
    {
        if (patternMode && pm.getPatternLocationsForPreset(i).empty())
            return;
        // Descriptions are shown only as the hover tooltip/explanation card
        // (presetBrowser->onEntryExplanation), never as a second menu line.
        addEntry(node, list[(size_t) i].name, i);
    };

    // Init Kit and root-level user presets live at the top level after the
    // folders (Init Kit is kept as the last root entry).
    int initKitId = -1;
    for (int i = 0; i < (int) list.size(); ++i)
        if (list[(size_t) i].kind == schlag::PresetInfo::Kind::InitKit)
        {
            initKitId = i;
            addPresetEntry(tree, i);
        }

    // ELABS factory kits.
    if (std::any_of(list.begin(), list.end(),
                    [](const schlag::PresetInfo& info) { return info.folder == "ELABS"; }))
    {
        auto& elabs = tree.getOrCreateFolder("ELABS", "Factory/ELABS");
        for (int i = 0; i < (int) list.size(); ++i)
            if (list[(size_t) i].folder == "ELABS")
                addPresetEntry(elabs, i);
    }

    // Factory banks ELABS, LXR01, LXR02 and TR-Patches are embedded at the
    // root. Every other bank/folder (including USER, HRTL DLC, UNTZKITS) is
    // user-folder content and added by the user-preset loop below.
    for (int i = 0; i < (int) list.size(); ++i)
    {
        if (list[(size_t) i].folder != "User Presets")
            continue;
        const auto& bank = list[(size_t) i].bank;
        if (bank == "LXR01" || bank == "LXR02" || bank == "TR-Patches")
        {
            auto& bankNode = tree.getOrCreateFolder (bank, "Factory/" + bank);
            addPresetEntry(bankNode, i);
        }
    }

    // User presets from Documents/SCHLAG/presets: subfolder presets appear in
    // top-level user folders, presets without a folder appear as root entries.
    for (int i = 0; i < (int) list.size(); ++i)
    {
        if (list[(size_t) i].folder != "My Presets")
            continue;
        const auto folderKey = list[(size_t) i].folderKey;
        if (folderKey.isEmpty())
        {
            addPresetEntry(tree, i);
            continue;
        }
        polyui::BrowserFolderNode* node = &tree;
        juce::StringArray parts;
        parts.addTokens (folderKey, "/", "");
        juce::String key = "User";
        for (const auto& part : parts)
        {
            key += "/" + part;
            node = &node->getOrCreateFolder (part, key);
        }
        addPresetEntry(*node, i);
    }

    // Pattern sets: embedded factory projects and user pattern sets imported
    // from LXR folders or saved from the SEQ page (stored under .pattern_sets).
    // They belong to the sequencer's LOAD PATTERN browser only, split into
    // Factory and User Patterns folders.
    if (includePatternSets && patternMode && pm.projectCount() > 0)
    {
        auto& sets = tree.getOrCreateFolder ("Pattern Sets", "Pattern Sets");
        auto& factorySets = sets.getOrCreateFolder ("Factory", "Pattern Sets/Factory");
        auto& userSets = sets.getOrCreateFolder ("User Patterns", "Pattern Sets/User Patterns");
        const int factoryCount = schlag::PresetManager::getProjectCount();
        for (int p = 0; p < pm.projectCount(); ++p)
        {
            const int patternCount = pm.projectNonEmptyPatterns(p);
            polyui::BrowserEntry entry;
            auto& folder = p < factoryCount ? factorySets : userSets;
            entry.folder = folder.key;
            entry.name = pm.projectName(p) + " (" + juce::String (patternCount) + ")";
            entry.id = kPatternSetIdBase + p;
            folder.entries.push_back(std::move(entry));
        }
    }

    sortPresetBrowserFolder(tree);

    // Root display order: factory folders first, then a separator, then the
    // user folders, then root-level presets with Init Kit kept at the end.
    std::vector<polyui::BrowserFolderNode> factoryFolders, userFolders;
    for (auto& folder : tree.folders)
    {
        if (folder.key.startsWith ("Factory/"))
            factoryFolders.push_back (std::move (folder));
        else
            userFolders.push_back (std::move (folder));
    }
    const int factoryCount = (int) factoryFolders.size();
    tree.folders.clear();
    for (auto& folder : factoryFolders)
        tree.folders.push_back (std::move (folder));
    for (auto& folder : userFolders)
        tree.folders.push_back (std::move (folder));
    if (factoryCount > 0)
    {
        if (factoryCount < (int) tree.folders.size())
            tree.folders[(size_t) factoryCount].dividerBefore = true;
        else if (! tree.entries.empty())
            tree.entries.front().dividerBefore = true;
    }
    if (initKitId >= 0)
    {
        for (int i = 0; i < (int) tree.entries.size(); ++i)
            if (tree.entries[(size_t) i].id == initKitId)
            {
                auto initEntry = tree.entries[(size_t) i];
                tree.entries.erase (tree.entries.begin() + i);
                tree.entries.push_back (std::move (initEntry));
                break;
            }
    }
    return tree;
}

bool collectPresetIdsInSameFolder (const polyui::BrowserFolderNode& node, int presetId,
                                   std::vector<int>& out)
{
    for (const auto& entry : node.entries)
        if (entry.id == presetId)
        {
            for (const auto& sibling : node.entries)
                if (sibling.id < kPatternSetIdBase)
                    out.push_back (sibling.id);
            return true;
        }
    for (const auto& folder : node.folders)
        if (collectPresetIdsInSameFolder (folder, presetId, out))
            return true;
    return false;
}

// Folder-grouped preset order for combo items and header prev/next: folders
// first in browser display order, then the root entries (matching the browser).
void collectPresetTreeIds (const polyui::BrowserFolderNode& node, std::vector<int>& out)
{
    for (const auto& folder : node.folders)
        collectPresetTreeIds (folder, out);
    for (const auto& entry : node.entries)
        if (entry.id < kPatternSetIdBase)
            out.push_back (entry.id);
}

// Steps a choice parameter through the same alphabetically sorted order the
// MacroSixChoice drop-down shows (< / > buttons).
void stepChoiceParameter(AudioProcessorValueTreeState& apvts, const String& id,
                         const MockParamDef& def, int delta)
{
    auto* param = dynamic_cast<AudioParameterChoice*>(apvts.getParameter(id));
    if (param == nullptr || def.choices.empty())
        return;
    std::vector<int> order;
    if (schlag::isOscWaveParamIndex (def.index))
    {
        // Only stock waveforms + samples that actually exist.
        for (int i = 0; i < schlag::kOscWaveStockCount; ++i)
            order.push_back (i);
        const int samples = schlag::SampleLibrary::instance().count();
        for (int i = 0; i < samples; ++i)
            order.push_back (schlag::kOscWaveStockCount + i);
    }
    else
    {
        order.resize (def.choices.size());
        std::iota(order.begin(), order.end(), 0);
        std::sort(order.begin(), order.end(), [&def](int a, int b)
        {
            return String(def.choices[(size_t) a]).compareIgnoreCase(
                       String(def.choices[(size_t) b])) < 0;
        });
    }
    const int count = (int) order.size();
    if (count <= 0)
        return;
    const int current = param->getIndex();
    int pos = 0;
    for (int i = 0; i < count; ++i)
        if (order[(size_t) i] == current)
        {
            pos = i;
            break;
        }
    pos = (pos + delta + count) % count;
    param->setValueNotifyingHost(
        param->convertTo0to1((float) order[(size_t) pos]));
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
    interaction::declare(*this, interaction::Cursor::Arrow,
                         interaction::Hover::Drag);
}

void MixerCurveOverlay::mouseDown(const MouseEvent& e)
{
    lastIndex = -1;
    apply(e);
}

void MixerCurveOverlay::mouseDrag(const MouseEvent& e) { apply(e); }
void MixerCurveOverlay::mouseUp(const MouseEvent&) { lastIndex = -1; }

void MixerCurveOverlay::mouseEnter(const MouseEvent& e) { updateHoveredVoice(e); }
void MixerCurveOverlay::mouseMove(const MouseEvent& e) { updateHoveredVoice(e); }

void MixerCurveOverlay::updateHoveredVoice(const MouseEvent& e)
{
    hoveredVoiceIndex = juce::jlimit(
        0, 5, juce::roundToInt(((float) e.x - 12.0f) / 34.0f));
}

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
    if (onUserEditStart != nullptr)
        onUserEditStart();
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

// Single latched on/off button face (LFO Sync, Velo>Vol): one rounded button
// whose active state is bold on the lighter fill instead of an Off|On pair.
void paintSingleToggleButton(Graphics& g, Rectangle<int> bounds, bool on,
                             const String& text, float fontReferenceHeight,
                             float maxFontHeight = designtokens::typography::toggleMax)
{
    if (bounds.getWidth() <= 1 || bounds.getHeight() <= 1)
        return;

    const auto r = bounds.toFloat();
    const auto toggleHeight =
        jmin(maxFontHeight,
             fontReferenceHeight * designtokens::typography::heightRatio);
    const auto font = Font(klangfont::options(toggleHeight,
                                              on ? Font::bold : Font::plain));

    g.setColour(on ? buttonActiveFill() : buttonFill());
    g.fillRoundedRectangle(r, geometry::radiusControl);
    g.setColour(on ? segmented::activeBorder : segmented::inactiveBorder);
    g.drawRoundedRectangle(r.reduced(0.5f), geometry::radiusControl,
                           geometry::strokeHairline);
    if (on)
    {
        g.setColour(color::border::bevelTop);
        g.drawHorizontalLine((int) std::round(r.getY()) + 1,
                             r.getX() + 1.0f, r.getRight() - 1.0f);
    }

    g.setFont(font);
    g.setColour(on ? segmented::activeText : segmented::inactiveText);
    g.drawFittedText(text, bounds, Justification::centred, 1, 0.8f);
}

LabeledToggle::LabeledToggle(AudioProcessorValueTreeState& state,
                             const String& paramIdIn, const String& labelText)
    : paramId(paramIdIn)
{
    setTitle(labelText.toUpperCase());
    setDescription("Toggle");
    label.setText(labelText.toUpperCase(), dontSendNotification);
    styleCaptionLabel(label);
    label.setJustificationType(Justification::centredLeft);
    addAndMakeVisible(label);

    StringArray choiceNames;
    auto* choice = dynamic_cast<AudioParameterChoice*>(state.getParameter(paramId));
    if (choice != nullptr)
        choiceNames = choice->choices;
    choiceParam = choice;
    singleButtonMode = choiceNames.size() == 2
                       && choiceNames[0].equalsIgnoreCase("Off")
                       && choiceNames[1].equalsIgnoreCase("On");

    if (singleButtonMode)
    {
        // The caption text lives inside the switch itself (e.g. VELO>VOL)
        // in caption size so it fits the narrow 3-column MOD cell; the top
        // label row stays reserved so the switch lines up with the dropdown
        // boxes next to it.
        label.setVisible(false);
        setMouseCursor(MouseCursor::PointingHandCursor);
    }
    else
    {
        toggle = std::make_unique<MacroSixToggle>(state, paramId, labelText);
        toggle->setLabelVisible(false);
        addAndMakeVisible(*toggle);
    }
    overlay = std::make_unique<DisplayOverlay>(choiceNames, singleButtonMode,
                                               labelText.toUpperCase());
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
                if (singleButtonMode)
                    repaint();
            },
            nullptr);
        baseAttachment->sendInitialUpdate();
    }
}

void LabeledToggle::resized()
{
    auto r = getLocalBounds();
    label.setBounds(r.removeFromTop(designtokens::choiceLabelHeight));
    switchBounds = r.removeFromTop(designtokens::choiceBoxHeight);
    if (toggle != nullptr)
        toggle->setBounds(switchBounds);
    if (overlay != nullptr)
        overlay->setBounds(switchBounds);
}

void LabeledToggle::paint(Graphics& g)
{
    if (! singleButtonMode)
        return;
    paintSingleToggleButton(g, switchBounds, baseIndex > 0, label.getText(),
                            (float) getHeight(),
                            designtokens::typography::heading);
}

void LabeledToggle::mouseDown(const MouseEvent& e)
{
    if (! singleButtonMode || choiceParam == nullptr
        || ! switchBounds.contains(e.getPosition()))
        return;
    if (userEditStart != nullptr)
        userEditStart();
    choiceParam->setValueNotifyingHost(
        choiceParam->convertTo0to1(baseIndex > 0 ? 0.0f : 1.0f));
}

bool LabeledToggle::activateWithKey(const juce::KeyPress& key)
{
    if (! singleButtonMode || choiceParam == nullptr
        || ! isSingleToggleKey(key))
        return false;
    if (userEditStart != nullptr)
        userEditStart();
    choiceParam->setValueNotifyingHost(
        choiceParam->convertTo0to1(baseIndex > 0 ? 0.0f : 1.0f));
    return true;
}

bool LabeledToggle::arrowStep(int delta)
{
    if (delta == 0)
        return false;
    if (singleButtonMode)
        return activateWithKey(juce::KeyPress(juce::KeyPress::returnKey));
    return toggle != nullptr && toggle->arrowStep(delta);
}

bool LabeledToggle::canStepWithArrowKeys() const
{
    if (! isEnabled())
        return false;
    return singleButtonMode ? choiceParam != nullptr : toggle != nullptr;
}

std::unique_ptr<juce::AccessibilityHandler>
LabeledToggle::createAccessibilityHandler()
{
    if (! singleButtonMode)
        return juce::Component::createAccessibilityHandler();

    return polyui::makeActionAccessibility(
        *this, juce::AccessibilityRole::toggleButton,
        [this] { activateWithKey(juce::KeyPress(juce::KeyPress::returnKey)); },
        [this] {
            const auto text = label.getText();
            return text.isNotEmpty() ? text : paramId;
        },
        [] { return juce::String("Toggle"); },
        [this] { return baseIndex > 0 ? juce::String("On") : juce::String("Off"); },
        true, [this] { return baseIndex > 0; });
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

void LabeledToggle::setOnUserEditStart(std::function<void()> callback)
{
    userEditStart = callback;
    if (toggle != nullptr)
        toggle->onUserEditStart = std::move(callback);
}

LabeledToggle::DisplayOverlay::DisplayOverlay(StringArray choiceNames,
                                              bool singleButton,
                                              String singleButtonLabel)
    : names(std::move(choiceNames)), singleLabel(std::move(singleButtonLabel)),
      singleButtonMode(singleButton)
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

    if (singleButtonMode)
    {
        paintSingleToggleButton(g, getLocalBounds(), displayIndex > 0,
                                singleLabel.isNotEmpty()
                                    ? singleLabel
                                    : (displayIndex > 0 ? "On" : "Off"),
                                (float) getHeight(),
                                designtokens::typography::heading);
        return;
    }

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

LfoSyncToggle::LfoSyncToggle(AudioProcessorValueTreeState& state,
                             const String& paramIdIn,
                             const String& labelText)
    : paramId(paramIdIn)
{
    setTitle(labelText.toUpperCase());
    setDescription("LFO sync switch");
    label.setText(labelText.toUpperCase(), dontSendNotification);
    styleCaptionLabel(label);
    label.setJustificationType(Justification::centredLeft);
    addAndMakeVisible(label);
    setMouseCursor(MouseCursor::PointingHandCursor);

    if (auto* choiceParam =
            dynamic_cast<AudioParameterChoice*>(state.getParameter(paramId)))
    {
        choice = choiceParam;
        lastDivision = jlimit(1, jmax(1, choice->choices.size() - 1), 6);
        attachment = std::make_unique<ParameterAttachment>(
            *choice,
            [this](float v)
            {
                const int count = choice != nullptr ? choice->choices.size() : 12;
                currentIndex = jlimit(0, jmax(0, count - 1), roundToInt(v));
                if (currentIndex > 0)
                    lastDivision = currentIndex;
                repaint();
                if (onSyncChanged != nullptr)
                    onSyncChanged(isSyncOn());
            },
            nullptr);
        attachment->sendInitialUpdate();
    }
}

void LfoSyncToggle::resized()
{
    auto r = getLocalBounds();
    label.setBounds(r.removeFromTop(designtokens::choiceLabelHeight));
    switchBounds = r.removeFromTop(designtokens::choiceBoxHeight);
}

bool LfoSyncToggle::isSyncOn() const noexcept
{
    return (displayIndex >= 0 ? displayIndex : currentIndex) > 0;
}

void LfoSyncToggle::setDisplayIndex(int index)
{
    if (displayIndex == index)
        return;
    displayIndex = index;
    repaint();
    if (onSyncChanged != nullptr)
        onSyncChanged(isSyncOn());
}

void LfoSyncToggle::paint(Graphics& g)
{
    const bool on = isSyncOn();
    paintSingleToggleButton(g, switchBounds, on, on ? "On" : "Off",
                            (float) getHeight());
}

void LfoSyncToggle::mouseDown(const MouseEvent& e)
{
    if (attachment == nullptr || choice == nullptr
        || ! switchBounds.contains(e.getPosition()))
        return;

    toggle();
}

void LfoSyncToggle::toggle()
{
    if (attachment == nullptr || choice == nullptr)
        return;

    if (onUserEditStart != nullptr)
        onUserEditStart();
    const bool currentlyOn = isSyncOn();
    const int maxIndex = jmax(1, choice->choices.size() - 1);
    const int next = currentlyOn
                         ? 0
                         : jlimit(1, maxIndex, lastDivision);
    attachment->setValueAsCompleteGesture((float) next);
}

bool LfoSyncToggle::activateWithKey(const juce::KeyPress& key)
{
    if (! isSingleToggleKey(key) || attachment == nullptr
        || choice == nullptr)
        return false;
    toggle();
    return true;
}

bool LfoSyncToggle::arrowStep(int delta)
{
    if (delta == 0 || attachment == nullptr || choice == nullptr)
        return false;
    toggle();
    return true;
}

std::unique_ptr<juce::AccessibilityHandler>
LfoSyncToggle::createAccessibilityHandler()
{
    return polyui::makeActionAccessibility(
        *this, juce::AccessibilityRole::toggleButton,
        [this] { toggle(); },
        [this] {
            const auto text = label.getText();
            return text.isNotEmpty() ? text : paramId;
        },
        [] { return juce::String("LFO sync switch"); },
        [this] { return isSyncOn() ? juce::String("On") : juce::String("Off"); },
        true, [this] { return isSyncOn(); });
}

ClickableSectionFrame::ClickableSectionFrame(const String& titleText)
    : MacroSixSectionFrame(titleText)
{
    setDescription("Section state toggle");
}

ToneSectionFrame::ToneSectionFrame()
    : MacroSixSectionFrame({}) {}

void ToneSectionFrame::setSubHeadings(std::vector<SubHeading> headings)
{
    subHeadings = std::move(headings);
    repaint();
}

void ToneSectionFrame::paint(Graphics& g)
{
    MacroSixSectionFrame::paint(g);
    if (subHeadings.empty())
        return;

    const bool newTheme = editorUsesNewTheme();
    const auto titleFont = klangSectionTitleFont();
    const auto titleColour =
        newTheme ? klangtheme::color::text::primaryWhite
                 : klangtheme::color::accent::red;
    const auto ruleColour =
        newTheme ? klangtheme::color::border::hairline
                 : klangtheme::color::border::hairline;

    for (const auto& heading : subHeadings)
    {
        const auto area = heading.bounds;
        // Same title row geometry as MacroSixSectionFrame.
        const int textTop = area.getY();
        g.setFont(titleFont);
        g.setColour(titleColour);
        g.drawText(heading.title, area.getX(), textTop, area.getWidth(),
                   designtokens::titleTextHeight, Justification::centredLeft,
                   false);

        const float textWidth =
            GlyphArrangement::getStringWidth(titleFont, heading.title);
        const float lineStart = (float) area.getX() + textWidth
                                + (float) designtokens::titleRuleTextGap;
        const float lineEnd = (float) area.getRight();
        if (lineEnd > lineStart)
        {
            g.setColour(ruleColour);
            g.drawHorizontalLine(area.getY() + designtokens::titleRuleOffset,
                                 lineStart, lineEnd);
        }
    }
}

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

bool ClickableSectionFrame::activateWithKey(const juce::KeyPress& key)
{
    if (! canFocusWithTab() || ! isSingleToggleKey(key) || ! onStateClick)
        return false;
    onStateClick(! rightActive);
    return true;
}

bool ClickableSectionFrame::arrowStep(int delta)
{
    if (! canFocusWithTab() || delta == 0 || ! onStateClick)
        return false;
    onStateClick(delta > 0);
    return true;
}

std::unique_ptr<juce::AccessibilityHandler>
ClickableSectionFrame::createAccessibilityHandler()
{
    return polyui::makeActionAccessibility(
        *this, juce::AccessibilityRole::toggleButton,
        [this] { if (onStateClick) onStateClick(! rightActive); },
        [this] {
            if (dualTitle)
                return leftTitle + " / " + rightTitle;
            return juce::String("Section state");
        },
        [] { return juce::String("Section state toggle"); },
        [this] {
            if (dualTitle)
                return rightActive ? rightTitle : leftTitle;
            return juce::String();
        },
        true, [this] { return rightActive; });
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
VoiceTabButton::VoiceTabButton(const String& text) : MacroSixPushButton(text)
{
    setDescription("Voice page tab");
}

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

    // Keep the active-page underline visible while the signal/MIDI highlight
    // washes over the title.
    if (getToggleState())
    {
        const float width =
            (float) GlyphArrangement::getStringWidth(font, getButtonText());
        g.setColour(color::text::primaryWhite);
        g.fillRect(Rectangle<float>((float) r.getCentreX() - width * 0.5f,
                                    (float) r.getBottom() - 5.0f,
                                    width, 2.0f));
    }
}

// ---------------------------------------------------------------------------
// Main SCHLAG editor surface
// ---------------------------------------------------------------------------
SchlagEditorComponent::SchlagEditorComponent(AudioProcessorValueTreeState& state,
                                             int initialTheme,
                                             SchlagController* controllerIn)
    : apvts(state), controller(controllerIn)
{
    // Load editable user texts (Documents/SCHLAG/Tooltips.json) before the
    // controls are built so every tooltip picks up the current file values.
    schlag::tooltips::load (apvts);

    setLookAndFeel(&editorLookAndFeel());
    setOpaque(true);

    applyTheme(polytheme::clampTheme(initialTheme), false);

   #if ! defined (SCHLAG_DISABLE_SAVED_UI_SETTINGS)
    if (controller != nullptr)
    {
        animationMode = juce::jlimit (0, 2, schlag::loadGuiStateInt ("animationMode", 2));
        aegAnimationOn = schlag::loadGuiStateInt ("aegAnim", 0) != 0;
        filterAnimationOn = schlag::loadGuiStateInt ("filterAnim", 0) != 0;
        voiceViewFollowsMidi = schlag::loadGuiStateInt ("voiceViewFollowsMidi", 0) != 0;
    }
   #else
    juce::ignoreUnused (controller);
   #endif
    aegCurve.setIconMode (false);
    filterCurve.setIconMode (false);

    buildHeader();
    midiSoloActive = controller != nullptr && controller->isMidiSoloActive();
    midiSoloButton.setToggleState(midiSoloActive, dontSendNotification);
    buildSections();
    buildMixer();
    scopeSection = std::make_unique<ScopeSection>(controller);
    addAndMakeVisible(*scopeSection);
    schlag::tooltips::apply (aegCurve, "aegGraph");
    schlag::tooltips::apply (filterCurve, "filterGraph");
    schlag::tooltips::apply (*scopeSection, "scopeSection");
    setupHeaderButton(copyButton, "Copy Voice", 10);
    setupHeaderButton(pasteButton, "Paste Voice", 10);
    setupHeaderButton(loadVoiceButton, "Load Voice", 10);
    schlag::tooltips::apply (copyButton, "copyVoice");
    schlag::tooltips::apply (pasteButton, "pasteVoice");
    schlag::tooltips::apply (loadVoiceButton, "loadVoice");
    copyButton.setTitle("Copy voice");
    copyButton.setDescription("Copy the current voice to the voice clipboard");
    pasteButton.setTitle("Paste voice");
    pasteButton.setDescription("Paste the copied voice into the current voice");
    loadVoiceButton.setTitle("Load voice");
    loadVoiceButton.setDescription("Load one voice from a preset");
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
    loadVoiceButton.onClick = [this]
    {
        showPresetMenuForVoice(currentVoice);
        loadVoiceButton.flashFor(120);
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
    seqPage->onLoadPattern = [this] { showPresetMenuForPattern(); };
    seqPage->onSavePattern = [this] { beginSavePattern(); };

    morphPage = std::make_unique<MorphPage>(
        apvts, controller,
        [this] { refreshPresetList(); });
    addChildComponent(*morphPage);
    morphPage->setBounds(designtokens::edgeMargin, kBodyTop,
                         kContentRight - designtokens::edgeMargin, kBodyHeight);

    settingsPage = std::make_unique<SettingsPage>(
        apvts,
        [this](int theme) { setTheme(theme); }, currentTheme,
        animationMode,
        [this](int mode)
        {
            animationMode = juce::jlimit(0, 2, mode);
           #if ! defined (SCHLAG_DISABLE_SAVED_UI_SETTINGS)
            if (controller != nullptr)
                schlag::writeGuiStateProperty ("animationMode", animationMode);
           #endif
            applyGraphAnimationSettings();
        },
        [this]
        {
            if (auto* pm = presetManager())
            {
                pm->rescan();
                refreshPresetList();
            }
            reloadUserTexts();
        },
        [this] { beginImportPreset(); },
        [this] { beginImportFolder(); },
        [this] { beginImportLxr01(); },
        [this] { scanSampleFolder(); },
        voiceViewFollowsMidi,
        [this](bool enabled)
        {
            setVoiceViewFollow (enabled);
           #if ! defined (SCHLAG_DISABLE_SAVED_UI_SETTINGS)
            if (controller != nullptr)
                schlag::writeGuiStateProperty ("voiceViewFollowsMidi", enabled ? 1 : 0);
           #endif
        },
        controller != nullptr && controller->isMcpRunning(),
        [this](bool enabled) -> juce::String
        {
            if (controller != nullptr)
                controller->setMcpEnabled (enabled);

            if (settingsPage != nullptr)
                settingsPage->setMcpState (
                    controller != nullptr && controller->isMcpRunning(),
                    controller != nullptr ? controller->getMcpStatusText()
                                          : juce::String(),
                    controller != nullptr ? controller->getMcpUrl()
                                          : juce::String());
            return {};
        });
    if (settingsPage != nullptr)
        settingsPage->setMcpState (
            controller != nullptr && controller->isMcpRunning(),
            controller != nullptr ? controller->getMcpStatusText()
                                  : juce::String(),
            controller != nullptr ? controller->getMcpUrl()
                                  : juce::String());
    addChildComponent(*settingsPage);
    settingsPage->setBounds(designtokens::edgeMargin, kBodyTop,
                            kContentRight - designtokens::edgeMargin, kBodyHeight);

    aegCurve.onAnimationToggled = [this] (bool enabled)
    {
        aegAnimationOn = enabled;
        updateGraphAnimationTicker();
       #if ! defined (SCHLAG_DISABLE_SAVED_UI_SETTINGS)
        if (controller != nullptr)
            schlag::writeGuiStateProperty ("aegAnim", enabled);
       #endif
    };
    filterCurve.onAnimationToggled = [this] (bool enabled)
    {
        filterAnimationOn = enabled;
        updateGraphAnimationTicker();
       #if ! defined (SCHLAG_DISABLE_SAVED_UI_SETTINGS)
        if (controller != nullptr)
            schlag::writeGuiStateProperty ("filterAnim", enabled);
       #endif
    };
    applyGraphAnimationSettings();
    initVoiceFollowTracking();

    missingSamplesOverlay = std::make_unique<MissingSamplesOverlay>(
        apvts,
        [this]
        {
            refreshOscWaveChoices();
            refreshMorphPreview();
            updateVisualCurves();
            repaint();
        });
    addChildComponent(*missingSamplesOverlay);
    missingSamplesOverlay->setBounds(getLocalBounds());

    setSize(kEditorW, kEditorH);
    setPage(0);
    refreshVoiceEngineUi();
    syncMidiSoloVoice();
    updateVisualCurves();

    updateCurrentPresetDescription();
    setupHoverExplanationTips();

    // One-time warning when the startup/auto scan already skipped user WAVs
    // because all sample slots are full (not repeated on later rescans/timer).
    if (! sampleOverflowWarned
        && schlag::SampleLibrary::instance().overflowCount() > 0)
    {
        sampleOverflowWarned = true;
        showSampleOverflowWarning();
    }

    // Keyboard focus layer: the editor keeps the host's keyboard focus while
    // Tab / Shift+Tab walks the visible controls and paints a 2 px outline.
    setWantsKeyboardFocus(true);
    addMouseListener(&focusMouseListener, true);
    juce::Desktop::getInstance().addGlobalMouseListener(&hoverArrowMouseListener);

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

    pollInputFollow();
    refreshVoiceEngineUi();
    refreshMixerSoloButtons();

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

    // Background curve updates must still follow knob/automation changes
    // while the scope is in LFO mode; only the live graph animations pause to
    // keep the audio-driven LFO trace smooth.
    updatePanEnabledState();
    updatePwmEnabledState();
    updateLfoSyncUi();
    refreshDestinationMenuLabels();
    showPendingMissingSamples();
    refreshMorphPreview();
    updateVisualCurves();
}

void SchlagEditorComponent::exitMorphForManualEdit()
{
    if (morphEditGuard)
        return;

    const auto ctx = schlag::morphContextFromApvts (apvts);
    if (! schlag::morphContextActive (ctx))
        return;

    morphEditGuard = true;
    if (apvts.undoManager != nullptr)
        apvts.undoManager->beginNewTransaction ("Edit from Morph");
    // The currently heard (morphed) sound becomes the new base state; the
    // morph amounts jump back to zero.
    schlag::bakeMorphIntoKitA (apvts);
    apvts.copyState();
    morphEditGuard = false;

    lastMorphPreviewActive = false;
    updateVisualCurves();
    repaint();
}

void SchlagEditorComponent::refreshMorphPreview()
{
    auto raw = [this] (const String& id) -> float
    {
        auto* value = apvts.getRawParameterValue (id);
        return value != nullptr ? value->load() : 0.0f;
    };

    auto ctx = schlag::morphContextFromApvts (apvts);
    const bool morphActive = schlag::morphContextActive (ctx);
    if (! morphActive && ! lastMorphPreviewActive)
        return;
    lastMorphPreviewActive = morphActive;

    for (auto& s : sections)
    {
        for (auto& control : s.controls)
        {
            if (control.paramIndex < 0 || control.comp == nullptr)
                continue; // alternate role params are not part of the morph set
            const auto* def = findParamDef (control.paramIndex);
            if (def == nullptr)
                continue;

            const String& id = paramIdForIndex (control.paramIndex);
            const int offset = (def->kind == 1) ? def->offset : 0;
            const int baseEngine = jlimit (0, 127,
                                           (int) std::lround ((double) raw (id)) + offset);
            const int desiredEngine = morphActive
                                          ? schlag::morphContextValue (baseEngine, *def, ctx)
                                          : baseEngine;
            const int desiredStored = desiredEngine - offset;

            if (auto* knob = dynamic_cast<MacroSixKnob*> (control.comp.get()))
            {
                if (auto* slider = findSliderIn (*knob))
                    if (std::abs (slider->getValue() - (double) desiredStored) > 0.001)
                    {
                        slider->setValue ((double) desiredStored, dontSendNotification);
                        if ((bool) slider->getProperties()["polyCentreValue"])
                            knob->setCentreValueVisible (true);
                    }
            }
            else if (auto* choice = dynamic_cast<MacroSixChoice*> (control.comp.get()))
            {
                auto* combo = dynamic_cast<ComboBox*> (&choice->comboBox());
                if (combo != nullptr)
                {
                    // Sorted choices map parameter indices to item IDs, not to
                    // display positions, so resolve the current item by ID.
                    const int comboIndex = combo->indexOfItemId (desiredStored + 1);
                    if (comboIndex >= 0 && combo->getSelectedItemIndex() != comboIndex)
                        combo->setSelectedItemIndex (comboIndex, dontSendNotification);
                }
            }
            else if (auto* labeled = dynamic_cast<LabeledToggle*> (control.comp.get()))
            {
                labeled->setDisplayIndex ((morphActive && desiredEngine != baseEngine)
                                              ? desiredStored
                                              : -1);
            }
            else if (auto* syncToggle = dynamic_cast<LfoSyncToggle*> (control.comp.get()))
            {
                syncToggle->setDisplayIndex ((morphActive && desiredEngine != baseEngine)
                                                 ? desiredStored
                                                 : -1);
            }
        }
    }

    // VOICE MIXER faders are the per-voice Volume kit parameters (p88..p93).
    for (int i = 0; i < (int) mixerControls.size() && i < 6; ++i)
    {
        auto* knob = dynamic_cast<MacroSixKnob*> (mixerControls[(size_t) i].get());
        if (knob == nullptr)
            continue;
        const int paramIndex = kMixerVolumeParam[i];
        const auto* def = findParamDef (paramIndex);
        if (def == nullptr)
            continue;
        const String id = paramIdForIndex (paramIndex);
        const int offset = (def->kind == 1) ? def->offset : 0;
        const int baseEngine = jlimit (0, 127,
                                       (int) std::lround ((double) raw (id)) + offset);
        const int desiredEngine = morphActive
                                      ? schlag::morphContextValue (baseEngine, *def, ctx)
                                      : baseEngine;
        const int desiredStored = desiredEngine - offset;
        if (auto* slider = findSliderIn (*knob))
            if (std::abs (slider->getValue() - (double) desiredStored) > 0.001)
                slider->setValue ((double) desiredStored, dontSendNotification);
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
    std::vector<int> order;
    {
        const auto tree = buildPresetBrowserTree (*pm, false, false);
        collectPresetTreeIds (tree, order);
    }
    // Safety net: include presets that were not represented in the tree.
    for (int i = 0; i < (int) list.size(); ++i)
        if (std::find (order.begin(), order.end(), i) == order.end())
            order.push_back (i);
    presetBox.clear(dontSendNotification);
    for (int index : order)
        presetBox.addItem (list[(size_t) index].name, index + 1);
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
    if (pm->loadPreset (index, apvts))
    {
        if (morphPage != nullptr)
            morphPage->clearKitAOverlay();
        currentPresetIndex = index;
        presetBox.setSelectedId (index + 1, dontSendNotification);
        updateCurrentPresetDescription();

        // A main preset change behaves like loading the preset into Kit A:
        // embedded factory kits map 1:1 to the morphKitA choices (0 = Init
        // Kit, kitIndex + 1 = embedded kit), so select that entry (the
        // processor then reloads it and resets the morph amount) and always
        // return the morph engine to its start state.
        if (auto* kitA = dynamic_cast<juce::AudioParameterChoice*> (
                apvts.getParameter ("morphKitA")))
        {
            const auto& list = pm->getPresets();
            int morphChoice = -1;
            if (index >= 0 && index < (int) list.size())
            {
                const auto& info = list[(size_t) index];
                if (info.kind == schlag::PresetInfo::Kind::InitKit)
                    morphChoice = 0;
                else if (info.kitIndex >= 0)
                    morphChoice = info.kitIndex + 1;
            }
            if (morphChoice >= 0 && morphChoice < kitA->choices.size()
                && kitA->getIndex() != morphChoice)
                kitA->setValueNotifyingHost (kitA->convertTo0to1 ((float) morphChoice));
        }
        schlag::resetMorphAmounts (apvts);

        // Preset -> pattern: only the main preset dropdown applies KIT
        // FOLLOW. With KIT FOLLOW ON, selecting a preset also loads its
        // associated pattern set/slot; with OFF the current pattern stays.
        // Pattern loads inside SEQ never change the kit.
        if (controller != nullptr)
        {
            if (auto* model = controller->getPatternModel())
            {
                const auto* kitFollow = apvts.getRawParameterValue ("kitFollow");
                const bool followPattern = kitFollow == nullptr || kitFollow->load() > 0.5f;
                const auto locations = pm->getPatternLocationsForPreset (index);
                if (! followPattern || locations.empty())
                {
                    if (seqPage != nullptr)
                        seqPage->clearPresetPatternChoices();
                }
                else
                {
                    bool ok = true;
                    if (model->loadedProject() != locations.front().project)
                        ok = pm->loadProjectPatterns (locations.front().project, *model);
                    if (ok)
                    {
                        if (seqPage != nullptr)
                        {
                            seqPage->setPresetPatternChoices (locations, 0);
                            seqPage->showPattern (locations.front().slot);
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
            }
        }
        showPendingMissingSamples();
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
    if (currentPresetIndex < 0 || currentPresetIndex >= count)
        currentPresetIndex = 0;

    // Prev/next step through all presets in preset-browser order across
    // folders and wrap around at the very ends (no looping inside one folder).
    auto tree = buildPresetBrowserTree (*pm, false, false);
    std::vector<int> order;
    collectPresetTreeIds (tree, order);
    // Safety net: include presets that were not represented in the tree.
    for (int i = 0; i < count; ++i)
        if (std::find (order.begin(), order.end(), i) == order.end())
            order.push_back (i);
    if (order.empty())
        order.resize ((size_t) count), std::iota (order.begin(), order.end(), 0);
    int pos = 0;
    for (int i = 0; i < (int) order.size(); ++i)
        if (order[(size_t) i] == currentPresetIndex)
        {
            pos = i;
            break;
        }
    const int nextPos = (pos + delta + (int) order.size())
                        % (int) order.size();
    loadPresetAt (order[(size_t) nextPos]);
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

    polyui::BrowserFolderNode tree = buildPresetBrowserTree (
        *pm, presetBrowserPatternMode,
        presetBrowserPatternMode && controller != nullptr
            && controller->getPatternModel() != nullptr);

    if (presetBrowser == nullptr)
    {
        presetBrowser = std::make_unique<polyui::BrowserPopup>();
        presetBrowser->dimBehind = true;
        presetBrowser->leftHeaderTitle = "PRESETS";
        presetBrowser->emptyEntryText = "No presets";
        presetBrowser->emptyFolderText = "Empty folder";
        presetBrowser->openFirstFolderIfUnselected = false;
        presetBrowser->foldersBeforeRootEntries = true;
        // Folder columns open one after another to the right; the first
        // column only lists top-level folders and root entries. Deeper levels
        // open at the hovered folder row (where the pointer is).
        presetBrowser->hierarchicalFolders = true;
        presetBrowser->hierarchicalColumnsAtPointer = true;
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
            const int targetVoice = presetBrowserVoice;
            const bool patternMode = presetBrowserPatternMode;
            presetBrowserVoice = -1;
            presetBrowserPatternMode = false;
            if (id >= kPatternSetIdBase)
            {
                if (targetVoice < 0 && ! patternMode)
                    loadPatternSet(id - kPatternSetIdBase);
                else if (patternMode)
                    loadPatternSet(id - kPatternSetIdBase);
            }
            else if (patternMode)
            {
                loadPatternForPreset(id);
            }
            else if (targetVoice >= 0)
            {
                if (auto* pm = presetManager())
                    if (pm->loadPresetVoice(id, targetVoice, apvts))
                    {
                        refreshMorphPreview();
                        updateVisualCurves();
                        repaint();
                    }
            }
            else
            {
                loadPresetAt(id);
            }
        };
        presetBrowser->onEntryContextMenu = [this](int id, juce::Point<int> screenPosition)
        {
            showPresetContextMenu(id, screenPosition);
        };
        // The base combo never entered its own popup; clear its flag anyway.
        // Do not reset presetBrowserVoice / presetBrowserPatternMode here:
        // BrowserPopup::activateEntry() closes the popup before invoking
        // onEntryChosen, so the chosen entry still needs the mode to route
        // voice/pattern selections correctly. Each opener sets both flags.
        presetBrowser->onClosed = [this]
        {
            presetBox.hidePopup();
        };
        addChildComponent(*presetBrowser);
    }

    presetBrowser->leftHeaderTitle = presetBrowserPatternMode
                                        ? "LOAD PATTERN"
                                        : (presetBrowserVoice >= 0 ? "LOAD VOICE"
                                                                   : "PRESETS");
    presetBrowser->setBounds(getLocalBounds());
    presetBrowser->explanationSectionWidth = 260;
    juce::Rectangle<int> targetArea;
    if (presetBrowserPatternMode && seqPage != nullptr)
    {
        auto& button = seqPage->getLoadPatternButton();
        targetArea = getLocalArea(&button, button.getLocalBounds());
    }
    else if (presetBrowserVoice >= 0)
    {
        targetArea = getLocalArea(&loadVoiceButton, loadVoiceButton.getLocalBounds());
    }
    else
    {
        targetArea = getLocalArea(&presetBox, presetBox.getLocalBounds());
    }
    presetBrowser->open(std::move(tree), currentPresetIndex, targetArea);
}

void SchlagEditorComponent::showPresetMenuForVoice(int voice)
{
    presetBrowserVoice = jlimit(0, 5, voice);
    presetBrowserPatternMode = false;
    showPresetMenu();
    if (presetBrowser == nullptr || ! presetBrowser->isVisible())
        presetBrowserVoice = -1;
}

void SchlagEditorComponent::showPresetMenuForPattern()
{
    if (presetManager() == nullptr || controller == nullptr
        || controller->getPatternModel() == nullptr)
        return;
    presetBrowserVoice = -1;
    presetBrowserPatternMode = true;
    showPresetMenu();
    if (presetBrowser == nullptr || ! presetBrowser->isVisible())
        presetBrowserPatternMode = false;
}

void SchlagEditorComponent::loadPatternForPreset(int presetIndex)
{
    auto* pm = presetManager();
    if (pm == nullptr || controller == nullptr)
        return;
    auto* model = controller->getPatternModel();
    if (model == nullptr)
        return;
    const auto locations = pm->getPatternLocationsForPreset(presetIndex);
    if (locations.empty())
        return;
    const auto& location = locations.front();
    bool ok = true;
    if (model->loadedProject() != location.project)
        ok = pm->loadProjectPatterns(location.project, *model);
    if (! ok)
        return;
    if (seqPage != nullptr)
    {
        seqPage->setPresetPatternChoices(locations, 0);
        seqPage->showPattern(location.slot);
    }
    else
    {
        model->requestPattern(location.slot, true);
    }
}

namespace
{
juce::String validatePresetNameInput (const juce::String& raw);
void collectPresetFolderOptions (const juce::File& folder, const juce::String& key,
                                 const juce::String& label,
                                 std::vector<polyui::PresetFolderOption>& out);
} // namespace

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
    const auto locations = pm->getPatternLocationsForPreset(entryId);
    const bool hasUserFile = info.kind == schlag::PresetInfo::Kind::UserPreset
                             && info.file.existsAsFile();
    schlag::PresetInfo currentInfo;
    const bool hadCurrent = currentPresetIndex >= 0
                            && currentPresetIndex < (int) list.size();
    if (hadCurrent)
        currentInfo = list[(size_t) currentPresetIndex];

    enum MenuId
    {
        kLoadAll = 1,
        kLoadVoiceFirst = 10,
        kLoadPattern = 20,
        kRename = 30,
        kShowFile = 31,
        kDelete = 32,
        kResetFactory = 33
    };
    juce::PopupMenu menu;
    menu.setLookAndFeel(&editorLookAndFeel());
    menu.addItem(kLoadAll, "Load all");
    const auto engines = schlag::voiceEnginesFromApvts (apvts);
    for (int v = 0; v < 6; ++v)
        menu.addItem(kLoadVoiceFirst + v,
                     String("Load ") + schlag::voiceEngineTabTitle (v, engines[(size_t) v]));
    const bool embeddedPreset = info.kind != schlag::PresetInfo::Kind::UserPreset;
    menu.addItem(kLoadPattern, "Load Pattern", ! locations.empty());
    menu.addSeparator();
    menu.addItem(kRename, "Rename", hasUserFile);
    menu.addItem(kResetFactory, "Reset to Factory",
                 embeddedPreset && info.hasOverride);
    menu.addItem(kShowFile, "Show File in OS", hasUserFile);
    menu.addItem(kDelete, "Delete Preset", hasUserFile);
    if (presetBrowser != nullptr)
        presetBrowser->setContextMenuActive(true);

    juce::Component::SafePointer<SchlagEditorComponent> safeThis(this);
    menu.showMenuAsync(
        juce::PopupMenu::Options()
            .withTargetScreenArea(
                juce::Rectangle<int>(screenPosition.x, screenPosition.y, 1, 1))
            .withMinimumWidth(190),
        [safeThis, entryId, info, locations, currentInfo, hadCurrent](int result)
        {
            if (safeThis == nullptr)
                return;
            if (safeThis->presetBrowser != nullptr)
            {
                safeThis->presetBrowser->setContextMenuActive(false);
                if (result != 0)
                    safeThis->presetBrowser->close();
            }
            if (result == 0)
                return;
            auto* pm = safeThis->presetManager();
            if (pm == nullptr)
                return;

            if (result == kLoadAll)
            {
                safeThis->loadPresetAt(entryId);
            }
            else if (result >= kLoadVoiceFirst && result < kLoadVoiceFirst + 6)
            {
                const int voice = result - kLoadVoiceFirst;
                if (pm->loadPresetVoice(entryId, voice, safeThis->apvts))
                {
                    safeThis->refreshMorphPreview();
                    safeThis->updateVisualCurves();
                    safeThis->repaint();
                }
            }
            else if (result == kLoadPattern)
            {
                if (locations.empty() || safeThis->controller == nullptr)
                    return;
                auto* model = safeThis->controller->getPatternModel();
                if (model == nullptr)
                    return;
                const auto& location = locations.front();
                bool ok = true;
                if (model->loadedProject() != location.project)
                    ok = pm->loadProjectPatterns(location.project, *model);
                if (! ok)
                    return;
                if (safeThis->seqPage != nullptr)
                {
                    safeThis->seqPage->setPresetPatternChoices(locations, 0);
                    safeThis->seqPage->showPattern(location.slot);
                }
                else
                {
                    model->requestPattern(location.slot, true);
                }
            }
            else if (result == kResetFactory)
            {
                if (info.kind == schlag::PresetInfo::Kind::UserPreset)
                    return;
                auto sameIdentity = [] (const schlag::PresetInfo& a,
                                        const schlag::PresetInfo& b)
                {
                    if (a.kind == schlag::PresetInfo::Kind::UserPreset
                        || b.kind == schlag::PresetInfo::Kind::UserPreset)
                        return a.kind == schlag::PresetInfo::Kind::UserPreset
                               && b.kind == schlag::PresetInfo::Kind::UserPreset
                               && a.file == b.file;
                    return a.kind == b.kind && a.kitIndex == b.kitIndex
                           && a.name == b.name;
                };
                if (! pm->resetFactoryPreset (entryId))
                    return;
                const auto& newList = pm->getPresets();
                int resetIndex = -1;
                for (int i = 0; i < (int) newList.size(); ++i)
                    if (sameIdentity (newList[(size_t) i], info))
                    {
                        resetIndex = i;
                        break;
                    }
                if (resetIndex < 0)
                {
                    safeThis->refreshPresetList();
                    return;
                }
                const bool currentIsReset =
                    hadCurrent && sameIdentity (currentInfo, info);
                if (currentIsReset)
                {
                    safeThis->loadPresetAt (resetIndex);
                    safeThis->refreshPresetList();
                }
                else
                {
                    if (hadCurrent)
                    {
                        for (int i = 0; i < (int) newList.size(); ++i)
                            if (sameIdentity (newList[(size_t) i], currentInfo))
                            {
                                safeThis->currentPresetIndex = i;
                                break;
                            }
                    }
                    safeThis->refreshPresetList();
                }
            }
            else if (result == kRename)
            {
                if (info.kind == schlag::PresetInfo::Kind::UserPreset
                    && info.file.existsAsFile())
                    safeThis->showRenamePresetDialog(info.file, info.name);
            }
            else if (result == kShowFile)
            {
                if (info.file.existsAsFile())
                    info.file.revealToUser();
            }
            else if (result == kDelete)
            {
                if (info.kind != schlag::PresetInfo::Kind::UserPreset
                    || ! info.file.existsAsFile())
                    return;
                info.file.deleteFile();
                pm->rescan();
                if (hadCurrent)
                {
                    if (currentInfo.kind == schlag::PresetInfo::Kind::UserPreset
                        && currentInfo.file == info.file)
                    {
                        safeThis->currentPresetIndex = 0;
                    }
                    else
                    {
                        const auto& newList = pm->getPresets();
                        for (int i = 0; i < (int) newList.size(); ++i)
                        {
                            const auto& candidate = newList[(size_t) i];
                            const bool same =
                                currentInfo.kind == schlag::PresetInfo::Kind::UserPreset
                                    ? (candidate.kind == schlag::PresetInfo::Kind::UserPreset
                                       && candidate.file == currentInfo.file)
                                    : (candidate.kind == currentInfo.kind
                                       && candidate.kitIndex == currentInfo.kitIndex
                                       && candidate.name == currentInfo.name);
                            if (same)
                            {
                                safeThis->currentPresetIndex = i;
                                break;
                            }
                        }
                    }
                }
                safeThis->refreshPresetList();
            }
        });
}

void SchlagEditorComponent::showRenamePresetDialog(const juce::File& file,
                                                   const juce::String& currentName)
{
    if (! file.existsAsFile())
        return;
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
    presetDialog->configure ("Rename Preset", {}, currentName, "Rename");
    decoratePresetDialogAccessibility();

    presetDialog->onCancel = [this]
    {
        if (presetDialog != nullptr)
            presetDialog->setVisible (false);
    };
    presetDialog->onAccept = [this, file] (const juce::String& rawName,
                                           const juce::String&,
                                           const juce::String&)
    {
        if (presetDialog != nullptr)
            presetDialog->setVisible (false);
        auto* manager = presetManager();
        if (manager == nullptr)
            return;
        const auto& oldList = manager->getPresets();
        schlag::PresetInfo currentInfo;
        const bool hadCurrent = currentPresetIndex >= 0
                                && currentPresetIndex < (int) oldList.size();
        if (hadCurrent)
            currentInfo = oldList[(size_t) currentPresetIndex];

        const int newIndex = manager->renameUserPreset (file, rawName);
        if (newIndex < 0)
            return;
        if (hadCurrent)
        {
            if (currentInfo.kind == schlag::PresetInfo::Kind::UserPreset
                && currentInfo.file == file)
            {
                currentPresetIndex = newIndex;
            }
            else
            {
                const auto& newList = manager->getPresets();
                for (int i = 0; i < (int) newList.size(); ++i)
                {
                    const auto& candidate = newList[(size_t) i];
                    const bool same =
                        currentInfo.kind == schlag::PresetInfo::Kind::UserPreset
                            ? (candidate.kind == schlag::PresetInfo::Kind::UserPreset
                               && candidate.file == currentInfo.file)
                            : (candidate.kind == currentInfo.kind
                               && candidate.kitIndex == currentInfo.kitIndex
                               && candidate.name == currentInfo.name);
                    if (same)
                    {
                        currentPresetIndex = i;
                        break;
                    }
                }
            }
        }
        refreshPresetList();
    };
    presetDialog->setVisible (true);
    presetDialog->toFront (true);
    presetDialog->focusFirstControl();
}

void SchlagEditorComponent::beginImportPreset()
{
    importFileChooser = std::make_unique<juce::FileChooser>(
        "Import Preset", juce::File(), "*.xml;*.snd");
    juce::Component::SafePointer<SchlagEditorComponent> safeThis(this);
    importFileChooser->launchAsync(
        juce::FileBrowserComponent::openMode
            | juce::FileBrowserComponent::canSelectFiles,
        [safeThis](const juce::FileChooser& chooser)
        {
            if (safeThis == nullptr)
                return;
            const auto file = chooser.getResult();
            if (file.existsAsFile())
                safeThis->showImportDestinationDialog(file, false);
        });
}

void SchlagEditorComponent::beginImportFolder()
{
    importFileChooser = std::make_unique<juce::FileChooser>(
        "Import Preset Folder", juce::File(), "*", true);
    juce::Component::SafePointer<SchlagEditorComponent> safeThis(this);
    importFileChooser->launchAsync(
        juce::FileBrowserComponent::openMode
            | juce::FileBrowserComponent::canSelectDirectories,
        [safeThis](const juce::FileChooser& chooser)
        {
            if (safeThis == nullptr)
                return;
            const auto folder = chooser.getResult();
            if (folder.isDirectory())
                safeThis->showImportDestinationDialog(folder, true);
        });
}

void SchlagEditorComponent::beginImportLxr01()
{
    importFileChooser = std::make_unique<juce::FileChooser>(
        "Import LXR-01 Folder", juce::File(), "*", true);
    juce::Component::SafePointer<SchlagEditorComponent> safeThis(this);
    importFileChooser->launchAsync(
        juce::FileBrowserComponent::openMode
            | juce::FileBrowserComponent::canSelectDirectories,
        [safeThis](const juce::FileChooser& chooser)
        {
            if (safeThis == nullptr)
                return;
            const auto folder = chooser.getResult();
            if (folder.isDirectory())
                safeThis->showImportDestinationDialog(folder, true, true);
        });
}

void SchlagEditorComponent::scanSampleFolder()
{
    // Samples live in Documents/SCHLAG/samples (created automatically). The
    // button rescans that folder; active wave choices are remapped by filename
    // so their preset references stay valid when the sort order shifts.
    const auto before = schlag::samplerefs::snapshotCurrentSampleRefs (apvts);
    auto& library = schlag::SampleLibrary::instance();
    library.rescan();
    schlag::samplerefs::remapSampleParameters (apvts, before);
    refreshOscWaveChoices();
    showPendingMissingSamples();
    if (library.overflowCount() > 0)
    {
        sampleOverflowWarned = true;
        showSampleOverflowWarning();
    }
    refreshMorphPreview();
    updateVisualCurves();
    repaint();
}

void SchlagEditorComponent::showSampleOverflowWarning()
{
    const auto text = schlag::SampleLibrary::instance().overflowWarningText();
    if (text.isEmpty())
        return;
    // Non-blocking so headless rendering/tests never stall in a modal loop.
    juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon,
                                            "Sample Slots Full",
                                            text,
                                            "OK");
}

void SchlagEditorComponent::showPendingMissingSamples()
{
    if (missingSamplesOverlay == nullptr)
        return;
    if (! schlag::samplerefs::hasPendingMissingSamples())
        return;
    auto pending = schlag::samplerefs::takeMissingSamples();
    if (! pending.empty())
        missingSamplesOverlay->enqueue (std::move (pending));
}

void SchlagEditorComponent::refreshOscWaveChoices()
{
    auto names = schlag::SampleLibrary::instance().waveChoiceNames();
    for (auto& section : sections)
    {
        for (auto& control : section.controls)
        {
            if (! control.waveChoice)
                continue;
            auto* choiceComp = dynamic_cast<MacroSixChoice*> (control.comp.get());
            if (choiceComp == nullptr)
                continue;
            auto* box = dynamic_cast<juce::ComboBox*> (&choiceComp->comboBox());
            if (box == nullptr)
                continue;
            box->clear (juce::dontSendNotification);
            box->addItemList (names, 1);
            // Empty sample slots stay in the choice list for the parameter
            // value range, but keyboard arrows/wheel must skip them like the
            // mouse waveform menu does.
            const int sampleCount = schlag::SampleLibrary::instance().count();
            const int firstFreeSlot = schlag::kOscWaveStockCount + sampleCount;
            for (int item = firstFreeSlot; item < box->getNumItems(); ++item)
                box->setItemEnabled (box->getItemId (item), false);
            const auto* raw = apvts.getRawParameterValue (control.paramId);
            const int selected = raw != nullptr
                                     ? (int) std::lround ((double) raw->load())
                                     : 0;
            box->setSelectedItemIndex (
                juce::jlimit (0, names.size() - 1, selected),
                juce::dontSendNotification);
        }
    }
}

void SchlagEditorComponent::refreshDestinationMenuLabels()
{
    const auto engines = schlag::voiceEnginesFromApvts (apvts);
    for (auto& section : sections)
    {
        for (auto& control : section.controls)
        {
            const int index = control.paramIndex;
            const bool destination = (index >= 149 && index <= 154)
                                     || (index >= 167 && index <= 172);
            if (! destination)
                continue;
            auto* choiceComp = dynamic_cast<MacroSixChoice*> (control.comp.get());
            if (choiceComp == nullptr)
                continue;
            auto* box = dynamic_cast<juce::ComboBox*> (&choiceComp->comboBox());
            if (box == nullptr)
                continue;
            const auto* def = findParamDef (index);
            if (def == nullptr || def->choices.empty())
                continue;
            box->clear (juce::dontSendNotification);
            for (int i = 0; i < (int) def->choices.size(); ++i)
                box->addItem (schlag::destinationChoiceDisplayLabel (i, def, engines),
                              i + 1);
            const auto* raw = apvts.getRawParameterValue (control.paramId);
            const int selected = raw != nullptr
                                     ? (int) std::lround ((double) raw->load())
                                     : 0;
            box->setSelectedItemIndex (
                juce::jlimit (0, (int) def->choices.size() - 1, selected),
                juce::dontSendNotification);
        }
    }
}

void SchlagEditorComponent::showOscWaveMenu (const juce::String& paramId,
                                             polyui::MacroSixChoice* choice)
{
    auto* parameter = dynamic_cast<juce::AudioParameterChoice*> (
        apvts.getParameter (paramId));
    if (choice == nullptr || parameter == nullptr)
        return;

    const int current = parameter->getIndex();
    juce::PopupMenu menu;
    menu.setLookAndFeel (&editorLookAndFeel());

    static const char* const stockWaves[] = { "Sin", "Tri", "Saw", "Rec", "Noi", "PWM" };
    for (int i = 0; i < schlag::kOscWaveStockCount; ++i)
        menu.addItem (i + 1, stockWaves[i], true, current == i);

    // Only samples that actually exist are listed, grouped deterministically
    // into their library folders (Catalyst, TR-Patches, Imported
    // Samples): the 9 embedded Catalyst samples, the 16 embedded TR-Patches
    // samples and the WAVs in Documents/SCHLAG/samples (auto-created/scanned
    // at startup; SCAN SAMPLE FOLDER rescans manually). Unused slots stay
    // hidden; item IDs/choice values stay kOscWaveStockCount + flat index.
    const auto folders = schlag::SampleLibrary::instance().sampleFolders();
    auto snapshot = schlag::SampleLibrary::instance().current();
    if (! folders.empty())
        menu.addSeparator();
    for (const auto& folder : folders)
    {
        if (folder.indices.empty())
            continue;
        juce::PopupMenu subMenu;
        for (int i : folder.indices)
        {
            if (snapshot == nullptr || i < 0 || i >= (int) snapshot->size())
                continue;
            const auto& sample = (*snapshot)[(size_t) i];
            const int value = schlag::kOscWaveStockCount + i;
            const auto label = sample.label.isNotEmpty()
                                   ? sample.label
                                   : schlag::SampleLibrary::displayLabelForName (
                                         sample.displayName);
            subMenu.addItem (value + 1, label, true, current == value);
        }
        if (subMenu.getNumItems() > 0)
            menu.addSubMenu (folder.name, subMenu);
    }

    juce::Component::SafePointer<SchlagEditorComponent> safeThis (this);
    menu.showMenuAsync (
        juce::PopupMenu::Options().withTargetComponent (&choice->comboBox()),
        [safeThis, paramId] (int result)
        {
            if (safeThis == nullptr || result <= 0)
                return;
            safeThis->exitMorphForManualEdit();
            if (auto* p = dynamic_cast<juce::AudioParameterChoice*> (
                    safeThis->apvts.getParameter (paramId)))
                p->setValueNotifyingHost (
                    p->convertTo0to1 ((float) (result - 1)));
            schlag::samplerefs::setSampleRefForParam (safeThis->apvts, paramId,
                                                      result - 1);
        });
}

void SchlagEditorComponent::showImportDestinationDialog(const juce::File& source,
                                                        bool folder,
                                                        bool lxr01)
{
    auto* pm = presetManager();
    if (pm == nullptr)
        return;
    pm->ensureUserFolder();
    std::vector<polyui::PresetFolderOption> folders;
    folders.push_back ({ {}, "Presets" });
    if (pm->getUserFolder().isDirectory())
        collectPresetFolderOptions (pm->getUserFolder(), {}, "Presets", folders);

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
    juce::String dialogTitle;
    juce::String dialogMessage;
    if (lxr01)
    {
        dialogTitle = "Import LXR-01";
        dialogMessage = "Choose destination in Presets for LXR-01 kits from \""
                        + source.getFileName()
                        + "\". Patterns are added as user pattern sets.";
    }
    else
    {
        const juce::String what = folder ? juce::String ("folder") : juce::String ("preset");
        dialogTitle = folder ? "Import Preset Folder" : "Import Preset";
        dialogMessage = "Choose destination in Presets for \"" + what + " "
                        + source.getFileName() + "\":";
    }
    presetDialog->configure (dialogTitle, dialogMessage,
                             {}, "Import", &folders, {}, false, {}, {});
    decoratePresetDialogAccessibility();
    presetDialog->onCancel = [this]
    {
        if (presetDialog != nullptr)
            presetDialog->setVisible (false);
    };
    presetDialog->onAccept = [this, source, folder, lxr01] (const juce::String&,
                                                           const juce::String& folderKey,
                                                           const juce::String&)
    {
        if (presetDialog != nullptr)
            presetDialog->setVisible (false);
        auto* manager = presetManager();
        if (manager == nullptr)
            return;
        if (lxr01)
            manager->importLxr01Folder (source, folderKey, &apvts);
        else if (folder)
            manager->importPresetFolder (source, folderKey, &apvts);
        else
            manager->importPresetFile (source, folderKey, &apvts);
        refreshPresetList();
    };
    presetDialog->setVisible (true);
    presetDialog->toFront (true);
    presetDialog->focusFirstControl();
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
        if (name.startsWithChar ('.'))
            continue;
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
    const bool embeddedPreset = hasSelected
                                && selected.kind != schlag::PresetInfo::Kind::UserPreset;
    // Save on an embedded factory preset stores an override under
    // .factory_overrides (the preset stays in its factory folder/name);
    // Save As still creates a new user preset copy.
    const bool factoryOverrideMode = ! saveAs && embeddedPreset;
    const bool saveAsMode = ! factoryOverrideMode && (saveAs || ! hasUserFile);
    const int selectedIndex = currentPresetIndex;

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
    if (hasSelected && selected.description.isNotEmpty())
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
    else if (factoryOverrideMode)
    {
        juce::String factoryFolder = "Factory";
        if (selected.kind == schlag::PresetInfo::Kind::FactoryKit)
            factoryFolder = "ELABS";
        else if (selected.kind == schlag::PresetInfo::Kind::LibraryKit)
            factoryFolder = selected.bank.isNotEmpty() ? selected.bank
                                                       : juce::String ("User Presets");
        const auto display = factoryFolder + " / " + selected.name;
        presetDialog->configure ("Save Preset:", {}, {}, "Save",
                                 nullptr, {}, true, initialDescription, display);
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
    decoratePresetDialogAccessibility();

    presetDialog->onCancel = [this]
    {
        if (presetDialog != nullptr)
            presetDialog->setVisible (false);
    };
    presetDialog->onAccept = [this, saveAsMode, factoryOverrideMode, selected,
                              selectedIndex] (const juce::String& rawName,
                                              const juce::String& folderKey,
                                              const juce::String& description)
    {
        if (presetDialog != nullptr)
            presetDialog->setVisible (false);
        auto* manager = presetManager();
        if (manager == nullptr)
            return;
        int index = -1;
        if (factoryOverrideMode)
        {
            index = manager->saveFactoryPresetOverride (selectedIndex, apvts,
                                                        description);
        }
        else if (! saveAsMode)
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

void SchlagEditorComponent::beginSavePattern()
{
    auto* pm = presetManager();
    if (pm == nullptr || controller == nullptr)
        return;
    auto* model = controller->getPatternModel();
    if (model == nullptr)
        return;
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

    juce::String initialName = "My Pattern Set";
    const int loaded = model->loadedProject();
    if (loaded >= schlag::PresetManager::getProjectCount() && loaded < pm->projectCount())
        initialName = pm->projectName (loaded);

    presetDialog->configure ("Save User Patterns",
                             "Save the current 64 pattern slots as a user pattern set:",
                             initialName, "Save", nullptr, {}, false, {}, {});
    decoratePresetDialogAccessibility();
    presetDialog->onCancel = [this]
    {
        if (presetDialog != nullptr)
            presetDialog->setVisible (false);
    };
    presetDialog->onAccept = [this] (const juce::String& rawName,
                                     const juce::String&,
                                     const juce::String&)
    {
        if (presetDialog != nullptr)
            presetDialog->setVisible (false);
        auto* manager = presetManager();
        if (manager == nullptr || controller == nullptr)
            return;
        auto* patModel = controller->getPatternModel();
        if (patModel == nullptr)
            return;
        const auto trimmed = rawName.trim();
        if (trimmed.isEmpty())
            return;
        manager->saveUserPatternSet (trimmed, *patModel);
        refreshPresetList();
    };
    presetDialog->setVisible (true);
    presetDialog->toFront (true);
    presetDialog->focusFirstControl();
}

SchlagEditorComponent::~SchlagEditorComponent()
{
    juce::Desktop::getInstance().removeGlobalMouseListener(
        &hoverArrowMouseListener);
    hoverArrowTarget = nullptr;
    hoverArrowRememberedFocus = nullptr;
    removeMouseListener(&focusMouseListener);
    graphAnimationTicker.stopTimer();
    stopTimer();
    setLookAndFeel(nullptr);
}

void SchlagEditorComponent::applyGraphAnimationSettings()
{
    animationMode = juce::jlimit (0, 2, animationMode);

    const auto applyGraph = [this] (bool iconState, CurvePlot& graph)
    {
        graph.setIconMode (animationMode == 2);
        graph.setAnimationEnabled (animationMode == 1
                                   || (animationMode == 2 && iconState));
    };
    applyGraph (aegAnimationOn, aegCurve);
    applyGraph (filterAnimationOn, filterCurve);

    if (settingsPage != nullptr)
        settingsPage->setAnimationMode (animationMode);

    updateGraphAnimationTicker();
}

void SchlagEditorComponent::updateGraphAnimationTicker()
{
    if (controller == nullptr)
    {
        graphAnimationTicker.stopTimer();
        return;
    }

    const bool animationsActive =
        aegCurve.isAnimationEnabled() || filterCurve.isAnimationEnabled();
    if (animationsActive)
    {
        graphAnimationTicker.onTick = [this]
        {
            if (isShowing())
                refreshGraphAnimations();
        };
        if (! graphAnimationTicker.isTimerRunning())
            graphAnimationTicker.startTimerHz (60);
    }
    else
    {
        graphAnimationTicker.stopTimer();
    }
}

void SchlagEditorComponent::refreshGraphAnimations()
{
    if (controller == nullptr || currentPage != 0)
        return;

    // Static curves follow parameter edits even when the live animations are
    // paused for the LFO scope (also makes this method the regression entry
    // point for the former LFO-scope freeze).
    updateVisualCurves();

    if (scopeSection != nullptr && scopeSection->isLfoModeActive())
        return;

    if (aegCurve.isAnimationEnabled())
    {
        float timeSeconds = 0.0f;
        float level = 0.0f;
        if (controller->getVoiceAegDisplay (currentVoice, timeSeconds, level))
        {
            const float x = schlag::visualcurves::aegLogX (timeSeconds, 256,
                                                           30.0, 0.001);
            aegCurve.setLivePlayhead (x, level, true);
        }
        else
        {
            aegCurve.setLivePlayhead (0.0f, 0.0f, false);
        }
    }

    if (filterCurve.isAnimationEnabled())
        filterCurve.updateLiveSpectrum (*controller, currentVoice);
}

void SchlagEditorComponent::showVoiceTypeMenu(Component& target)
{
    PopupMenu menu;
    menu.setLookAndFeel(&editorLookAndFeel());
    const int current = schlag::voiceEngineForSlot(apvts, currentVoice);
    for (int i = 0; i < schlag::kNumVoiceEngines; ++i)
        menu.addItem(i + 1, schlag::voiceEngineName(i), true, i == current);
    Component::SafePointer<SchlagEditorComponent> safeThis(this);
    const int slot = currentVoice;
    menu.showMenuAsync(
        PopupMenu::Options().withTargetComponent(&target).withMinimumWidth(150),
        [safeThis, slot](int result)
        {
            if (safeThis != nullptr && result > 0)
                safeThis->setVoiceEngine(slot, result - 1);
        });
}

void SchlagEditorComponent::setVoiceEngine(int slot, int engine)
{
    if (slot < 0 || slot >= 6 || engine < 0 || engine >= schlag::kNumVoiceEngines)
        return;
    const int current = schlag::voiceEngineForSlot(apvts, slot);
    if (current == engine)
        return;

    if (apvts.undoManager != nullptr)
        apvts.undoManager->beginNewTransaction("Change Voice Engine");
    schlag::resetVoiceSlotToEngineDefaults(apvts, slot, engine);
    if (auto* param = apvts.getParameter(schlag::voiceEngineParamId(slot)))
        param->setValueNotifyingHost(param->convertTo0to1((float) engine));
    schlag::sanitizeDestinationsForAllEngines(apvts);
    apvts.copyState();

    refreshVoiceEngineUi();
}

void SchlagEditorComponent::refreshVoiceEngineUi()
{
    bool changed = false;
    for (int slot = 0; slot < 6; ++slot)
    {
        const int engine = schlag::voiceEngineForSlot(apvts, slot);
        if (displayedVoiceEngines[(size_t) slot] != engine)
        {
            displayedVoiceEngines[(size_t) slot] = engine;
            changed = true;
            if (auto* tab = voiceTabs[(size_t) slot])
                tab->setButtonText(
                    schlag::voiceEngineTabTitle(slot, engine));
        }
    }
    if (! changed)
        return;

    for (int slot = 0; slot < 6
                       && slot < (int) mixerCaptionLabels.size(); ++slot)
        if (auto* label = mixerCaptionLabels[(size_t) slot].get())
            label->setText (schlag::voiceEngineMixerCaption (
                                slot, displayedVoiceEngines[(size_t) slot]),
                            dontSendNotification);

    if (fxOverlay != nullptr)
        fxOverlay->refreshVoiceEngines();
    if (seqPage != nullptr)
        seqPage->refreshVoiceEngines();
    if (morphPage != nullptr)
        morphPage->refreshVoiceLabels();

    updateTabs();
    resized();
    rebuildVoiceControls();
    updateVisualCurves();
    refreshGraphAnimations();
}

void SchlagEditorComponent::setVoice(int voice)
{
    currentVoice = jlimit(0, 5, voice);
    currentPage = 0;
    syncMidiSoloVoice();
    updateTabs();
    rebuildVoiceControls();
    updateVisualCurves();
    aegCurve.clearLiveAnimation();
    filterCurve.clearLiveAnimation();
    refreshGraphAnimations();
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

void SchlagEditorComponent::setVoiceViewFollow(bool shouldFollow)
{
    if (voiceViewFollowsMidi == shouldFollow)
    {
        if (settingsPage != nullptr)
            settingsPage->setVoiceViewFollow (shouldFollow);
        return;
    }
    voiceViewFollowsMidi = shouldFollow;
    if (settingsPage != nullptr)
        settingsPage->setVoiceViewFollow (shouldFollow);
    // Start from the current parameter values so switching the option on
    // never reacts to stale differences.
    for (size_t i = 0; i < voiceFollowParams.size(); ++i)
        voiceFollowLastValues[i] = voiceFollowParams[i].value->load();
}

void SchlagEditorComponent::initVoiceFollowTracking()
{
    voiceFollowParams.clear();
    voiceFollowLastValues.clear();

    // Voice-page parameters map to their voice via the mock voice pages.
    // Parameters shared by several voices cannot identify a single voice and
    // are skipped.
    const auto& pages = mockVoicePages();
    std::map<int, int> owner;
    for (int v = 0; v < (int) pages.size() && v < 6; ++v)
        for (const auto& sub : pages[(size_t) v])
            for (const auto& slot : sub)
            {
                if (slot.param < 0)
                    continue;
                auto it = owner.find (slot.param);
                if (it == owner.end())
                    owner[slot.param] = v;
                else if (it->second != v)
                    it->second = -1;
            }

    std::array<std::set<String>, 6> ids;
    for (const auto& entry : owner)
        if (entry.second >= 0)
            ids[(size_t) entry.second].insert ("p" + String (entry.first));

    for (int v = 0; v < 6; ++v)
    {
        const String suffix = String (v + 1);
        ids[(size_t) v].insert ("p" + String (kMixerVolumeParam[v]));
        ids[(size_t) v].insert ("sendDelay" + suffix);
        ids[(size_t) v].insert ("sendRing" + suffix);
        ids[(size_t) v].insert ("sendVerb" + suffix);
        ids[(size_t) v].insert ("voiceMorph" + suffix);
        ids[(size_t) v].insert ("voiceOut" + suffix);

        for (const auto& id : ids[(size_t) v])
            if (auto* value = apvts.getRawParameterValue (id))
            {
                voiceFollowParams.push_back ({ value, v });
                voiceFollowLastValues.push_back (value->load());
            }
    }
}

void SchlagEditorComponent::pollInputFollow()
{
    if (controller == nullptr)
        return;

    const int followVoice = controller->takeMidiFollowVoice();
    if (voiceViewFollowsMidi && followVoice >= 0 && followVoice <= 5)
    {
        for (size_t i = 0; i < voiceFollowParams.size(); ++i)
            voiceFollowLastValues[i] = voiceFollowParams[i].value->load();
        if (currentPage != 0 || currentVoice != followVoice)
            setVoice (followVoice);
        return;
    }

    if (voiceFollowParams.empty())
        return;

    std::array<bool, 6> changed {};
    int changedVoices = 0;
    for (size_t i = 0; i < voiceFollowParams.size(); ++i)
    {
        const float now = voiceFollowParams[i].value->load();
        if (std::abs (now - voiceFollowLastValues[i]) > 1.0e-6f)
        {
            voiceFollowLastValues[i] = now;
            const int v = voiceFollowParams[i].voice;
            if (! changed[(size_t) v])
            {
                changed[(size_t) v] = true;
                ++changedVoices;
            }
        }
    }

    if (! voiceViewFollowsMidi || changedVoices != 1)
        return;

    for (int v = 0; v < 6; ++v)
        if (changed[(size_t) v] && (currentPage != 0 || currentVoice != v))
        {
            setVoice (v);
            return;
        }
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
    if (currentPage == 0)
        refreshGraphAnimations();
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
    loadVoiceButton.setVisible(voice);
    updatePasteButtonState();
    if (voice)
    {
        updatePanEnabledState();
        updatePwmEnabledState();
    }
}

void SchlagEditorComponent::updatePwmEnabledState()
{
    if (currentVoice < 0 || currentVoice > 5)
        return;

    static constexpr int kOscWaveParams[6] = { 1, 2, 3, 4, 6, 7 };
    static constexpr int kPwmParams[6] = { 228, 229, 230, 231, 232, 233 };
    const int waveParam = kOscWaveParams[(size_t) currentVoice];
    const int pwmParam = kPwmParams[(size_t) currentVoice];
    const auto* waveDef = findParamDef(waveParam);
    int pwmChoiceIndex = 5;
    if (waveDef != nullptr)
        for (int i = 0; i < (int) waveDef->choices.size(); ++i)
            if (String(waveDef->choices[(size_t) i]).equalsIgnoreCase("PWM"))
            {
                pwmChoiceIndex = i;
                break;
            }
    const auto* waveRaw = apvts.getRawParameterValue("p" + String(waveParam));
    const bool pwmSelected = waveRaw != nullptr
                             && (int) std::lround((double) waveRaw->load())
                                    == pwmChoiceIndex;

    // Follow the displayed dropdown selection too (morph preview can show a
    // different wave without touching the base parameter).
    bool displayedPwm = pwmSelected;
    for (const auto& s : sections)
        for (const auto& control : s.controls)
            if (control.paramIndex == waveParam && control.comp != nullptr)
                if (auto* choice = dynamic_cast<MacroSixChoice*>(control.comp.get()))
                    if (auto* combo = dynamic_cast<ComboBox*>(&choice->comboBox()))
                        displayedPwm = combo->getText().equalsIgnoreCase("PWM");

    for (auto& s : sections)
        for (auto& control : s.controls)
        {
            if (control.paramIndex != pwmParam || control.comp == nullptr)
                continue;
            auto* comp = control.comp.get();
            const bool enabled = displayedPwm;
            if (comp->isEnabled() != enabled)
                comp->setEnabled(enabled);
            const float alpha = enabled ? 1.0f : 0.35f;
            if (std::abs(comp->getAlpha() - alpha) > 0.001f)
                comp->setAlpha(alpha);
            if (auto* knob = dynamic_cast<MacroSixKnob*>(comp))
                if (auto* slider = findSliderIn(*knob))
                    if (slider->isEnabled() != enabled)
                        slider->setEnabled(enabled);
        }
}

void SchlagEditorComponent::updateLfoSyncUi()
{
    if (currentVoice < 0 || currentVoice > 5)
        return;

    const int freqParam = 115 + currentVoice;
    const int syncParam = 179 + currentVoice;
    SlotControl* freqControl = nullptr;
    LfoSyncToggle* syncToggle = nullptr;
    for (auto& s : sections)
    {
        if (s.group != 6)
            continue;
        for (auto& control : s.controls)
        {
            if (control.paramIndex == freqParam)
                freqControl = &control;
            else if (control.paramIndex == syncParam)
                syncToggle = dynamic_cast<LfoSyncToggle*>(control.comp.get());
        }
    }

    bool synced = false;
    if (syncToggle != nullptr)
    {
        synced = syncToggle->isSyncOn();
    }
    else if (auto* raw = apvts.getRawParameterValue("p" + String(syncParam)))
    {
        synced = (int) std::lround((double) raw->load()) > 0;
    }

    if (freqControl != nullptr && freqControl->comp != nullptr)
        freqControl->comp->setVisible(! synced);
    if (lfoSyncDivisionKnob != nullptr)
    {
        lfoSyncDivisionKnob->setVisible(synced);
        if (synced && freqControl != nullptr && freqControl->comp != nullptr)
            lfoSyncDivisionKnob->setBounds(freqControl->comp->getBounds());
    }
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
    if (currentVoice != 5
        || schlag::voiceEngineForSlot(apvts, currentVoice) != schlag::voiceEngineHiHat)
        return;
    const auto red = klangtheme::color::accent::red;
    for (auto& s : sections)
    {
        if (s.group != 1)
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

    auto ctx = schlag::morphContextFromApvts (apvts);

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
        else
            v = schlag::morphContextValue (base, *def, ctx);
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
    const int engine = schlag::voiceEngineForSlot (apvts, v);
    const int attack = effective (kAegAttackParam[(size_t) v]);
    const int decay = effective (kAegDecayParam[(size_t) v]); // Hi-Hat closed = p60
    const int openDecay = (engine == schlag::voiceEngineHiHat && v == 5)
                              ? effective (61) : decay;     // Hi-Hat open = p61
    const int slope = effective (kAegSlopeParam[(size_t) v]);
    int repeat = 0;
    if (engine == schlag::voiceEngineSnare || engine == schlag::voiceEngineCymbal)
        repeat = std::clamp ((int) std::lround ((double) raw (
                                 schlag::voiceRoleParamId (v, engine, 6))), 0, 127);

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
    const MacroSixKnob* headerKnobs[5] = { masterTuneKnob.get(),
                                           sampleRateKnob.get(),
                                           morphKnob.get(),
                                           filterKnob.get(),
                                           masterVolumeKnob.get() };
    static const char* const knobCaptions[5] = { "TUNE", "SMP RATE", "MORPH",
                                                 "FILTER", "MASTER" };
    for (int i = 0; i < 5; ++i)
    {
        if (headerKnobs[i] == nullptr)
            continue;
        const auto& text = headerKnobDragText[(size_t) i].isNotEmpty()
                               ? headerKnobDragText[(size_t) i]
                               : String(knobCaptions[i]);
        g.drawText(text, headerKnobs[i]->getX() - 6, 45,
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
        if (i + 1 >= 6 && i + 1 < 6 + (int) pageToggles.size())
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

void SchlagEditorComponent::paintOverChildren(Graphics& g)
{
    // Keyboard-only focus ring: drawn over children (including dialogs) and
    // never in mouse or snapshot states.
    if (tabFocusVisible && ! isModalPopupOpen())
    {
        auto* target = tabFocusTarget.getComponent();
        if (target != nullptr && isEffectivelyVisible(target)
            && target->isEnabled())
        {
            const auto r = getLocalArea(target, focusRingBounds(*target));
            if (! r.isEmpty())
            {
                g.setColour(klangtheme::color::text::primaryWhite.withAlpha(
                    klangtheme::ui::state::focusVisible));
                g.drawRect(r.expanded(2), 2);
            }
        }
    }

    if (! editorUsesNewTheme() || currentPage != 0)
        return;
    if ((missingSamplesOverlay != nullptr && missingSamplesOverlay->isVisible())
        || (presetBrowser != nullptr && presetBrowser->isVisible())
        || (presetDialog != nullptr && presetDialog->isVisible()))
        return;

    const auto tint = [&g](Rectangle<int> bounds, Colour colour, float alpha)
    {
        if (bounds.getWidth() <= 0 || bounds.getHeight() <= 0)
            return;
        g.setColour(colour.withAlpha(alpha));
        g.fillRoundedRectangle(bounds.toFloat(),
                               klangtheme::geometry::radiusPanel);
    };

    if (currentTheme == polytheme::themePaper)
    {
        // Cream: brighten the primary frames (setPrimarySection) and dim the
        // secondary sections by 10 % like the shared KLANG V05 design.
        const auto& dim = klangtheme::sectionHighlight::creamDim;
        const float alpha = klangtheme::sectionHighlight::creamDimAlpha;
        for (const auto& s : sections)
            if (s.visible && s.frame != nullptr
                && ! isPrimaryVoiceSectionGroup (s.group))
                tint (s.frame->getBounds(), dim, alpha);
        if (scopeSection != nullptr)
            tint (scopeSection->getBounds(), dim, alpha);
    }
    else if (currentTheme == polytheme::themeMidDark
             || currentTheme == polytheme::themeDark)
    {
        // Dark / Mid-Dark: lift the primary sections with the section tint so
        // frames, buttons and knobs move together.
        const bool midDark = currentTheme == polytheme::themeMidDark;
        const auto colour = midDark
                                ? klangtheme::sectionHighlight::midDarkTint
                                : klangtheme::sectionHighlight::darkTint;
        const float alpha = midDark
                                ? klangtheme::sectionHighlight::midDarkAlpha
                                : klangtheme::sectionHighlight::darkAlpha;
        for (const auto& s : sections)
            if (s.visible && s.frame != nullptr
                && isPrimaryVoiceSectionGroup (s.group))
                tint (s.frame->getBounds(), colour, alpha);
    }
}

juce::Component* SchlagEditorComponent::getTabFocusRootForTest() const
{
    return tabFocusRoot();
}

juce::Component* SchlagEditorComponent::tabFocusRoot() const
{
    if (missingSamplesOverlay != nullptr && missingSamplesOverlay->isVisible())
        return missingSamplesOverlay.get();

    if (presetDialog != nullptr && presetDialog->isVisible())
        return presetDialog.get();

    return const_cast<SchlagEditorComponent*>(this);
}

bool SchlagEditorComponent::isModalPopupOpen() const
{
    return presetBrowser != nullptr && presetBrowser->isVisible();
}

juce::Rectangle<int>
SchlagEditorComponent::focusRingBounds(juce::Component& target) const
{
    if (auto* clickable = dynamic_cast<ClickableSectionFrame*>(&target))
        return { 0, 0, clickable->getWidth(), designtokens::contentTop };

    if (auto* page = dynamic_cast<PatternPage*>(&target))
        return page->gridFocusBounds();

    return target.getLocalBounds();
}

void SchlagEditorComponent::decoratePresetDialogAccessibility()
{
    if (presetDialog == nullptr)
        return;

    presetDialog->setTitle("Preset dialog");
    presetDialog->setDescription("Preset action dialog");

    std::function<void(juce::Component&)> annotate =
        [&annotate](juce::Component& component)
    {
        if (auto* editor = dynamic_cast<juce::TextEditor*>(&component))
        {
            const auto hint = editor->getTextToShowWhenEmpty();
            juce::String title = "Preset name";
            if (hint.containsIgnoreCase("description"))
                title = "Preset description";
            else if (hint.containsIgnoreCase("folder"))
                title = "New folder name";
            editor->setTitle(title);
            editor->setDescription("Dialog text field");
        }
        else if (auto* folder = dynamic_cast<polyui::PresetFolderBox*>(&component))
        {
            folder->setTitle("Destination folder");
            folder->setDescription("Choose the destination folder");
        }
        else if (dynamic_cast<juce::Button*>(&component) != nullptr)
        {
            if (component.getDescription().isEmpty())
                component.setDescription("Dialog button");
        }

        for (auto* child : component.getChildren())
            if (child != nullptr)
                annotate(*child);
    };

    annotate(*presetDialog);
}

bool SchlagEditorComponent::openPresetDialogForTest()
{
    if (presetDialog == nullptr)
    {
        presetDialog = std::make_unique<polyui::PresetNameDialog>();
        addChildComponent(*presetDialog);
        presetDialog->setBounds(getLocalBounds());
    }

    presetDialog->validateName = [](const juce::String&, const juce::String&)
    {
        return juce::String();
    };
    presetDialog->validateFolderName = [](const juce::String&)
    {
        return juce::String();
    };
    presetDialog->configure("Test Preset", {}, "New Preset", "Save");
    decoratePresetDialogAccessibility();
    presetDialog->onCancel = [this]
    {
        if (presetDialog != nullptr)
            presetDialog->setVisible(false);
    };
    presetDialog->onAccept = [this](const juce::String&, const juce::String&,
                                    const juce::String&)
    {
        if (presetDialog != nullptr)
            presetDialog->setVisible(false);
    };
    presetDialog->setVisible(true);
    presetDialog->toFront(true);
    presetDialog->focusFirstControl();
    return presetDialog->isVisible();
}

bool SchlagEditorComponent::openPresetBrowserForTest()
{
    if (presetBox.onShowPopup != nullptr)
        presetBox.onShowPopup();

    return presetBrowser != nullptr && presetBrowser->isVisible();
}

bool SchlagEditorComponent::openMissingSampleOverlayForTest()
{
    if (missingSamplesOverlay == nullptr)
        return false;

    schlag::samplerefs::MissingSample sample;
    sample.paramId = "p1";
    sample.fileName = "missing-test.wav";
    missingSamplesOverlay->enqueue ({ sample });
    return missingSamplesOverlay->isVisible();
}

void SchlagEditorComponent::closeOverlaysForTest()
{
    if (missingSamplesOverlay != nullptr)
        missingSamplesOverlay->setVisible(false);
    if (presetDialog != nullptr)
        presetDialog->setVisible(false);
    if (presetBrowser != nullptr && presetBrowser->isVisible())
        presetBrowser->close();
    clearTabFocusHighlight();
}

void SchlagEditorComponent::collectTabTargets(juce::Component& root,
                                               std::vector<juce::Component*>& out)
{
    const auto isLeafFocusable = [](juce::Component& c)
    {
        if (dynamic_cast<polyui::MacroSixKnob*>(&c) != nullptr
            || dynamic_cast<polyui::MacroSixChoice*>(&c) != nullptr
            || dynamic_cast<polyui::MacroSixToggle*>(&c) != nullptr
            || dynamic_cast<polyui::EnvelopeShapeButton*>(&c) != nullptr
            || dynamic_cast<polyui::MacroSixLinkLabel*>(&c) != nullptr
            || dynamic_cast<polyui::PresetFolderBox*>(&c) != nullptr
            || dynamic_cast<LfoSyncToggle*>(&c) != nullptr
            || dynamic_cast<PowerToggle*>(&c) != nullptr
            || dynamic_cast<SendMatrixComponent*>(&c) != nullptr
            || dynamic_cast<CurvePlot*>(&c) != nullptr
            || dynamic_cast<ScopeModeSwitch*>(&c) != nullptr
            || dynamic_cast<ScopeWaveform*>(&c) != nullptr)
            return true;

        if (dynamic_cast<juce::Button*>(&c) != nullptr
            || dynamic_cast<juce::ComboBox*>(&c) != nullptr
            || dynamic_cast<juce::Slider*>(&c) != nullptr
            || dynamic_cast<juce::TextEditor*>(&c) != nullptr)
            return true;

        return false;
    };

    for (auto* child : root.getChildren())
    {
        if (child == nullptr || ! isEffectivelyVisible(child)
            || ! child->isEnabled())
            continue;

        if (auto* labeled = dynamic_cast<LabeledToggle*>(child))
        {
            if (labeled->isSingleButtonMode())
            {
                out.push_back(labeled);
                continue;
            }
            collectTabTargets(*child, out);
            continue;
        }

        if (auto* clickable = dynamic_cast<ClickableSectionFrame*>(child))
        {
            if (clickable->canFocusWithTab())
                out.push_back(clickable);
            collectTabTargets(*child, out);
            continue;
        }

        if (auto* page = dynamic_cast<PatternPage*>(child))
        {
            out.push_back(page);
            collectTabTargets(*child, out);
            continue;
        }

        if (isLeafFocusable(*child))
        {
            out.push_back(child);
            continue;
        }

        collectTabTargets(*child, out);
    }
}

bool SchlagEditorComponent::handleTabKey(bool reverse)
{
    // Open dropdown lists own the keyboard (arrow navigation + Esc). Keep Tab
    // trapped there instead of moving the focus ring behind the modal layer.
    if (isModalPopupOpen())
    {
        clearTabFocusHighlight();
        return true;
    }

    auto* root = tabFocusRoot();
    if (root == nullptr)
        return false;

    std::vector<juce::Component*> targets;
    collectTabTargets(*root, targets);

    if (targets.empty())
    {
        clearTabFocusHighlight();
        return true;
    }

    const bool rootIsContent = (root == this);
    std::sort(targets.begin(), targets.end(),
              [root, rootIsContent](juce::Component* a, juce::Component* b)
              {
                  const auto ra = root->getLocalArea(a, a->getLocalBounds());
                  const auto rb = root->getLocalArea(b, b->getLocalBounds());
                  const auto keyFor = [rootIsContent](
                                          juce::Component* component,
                                          const juce::Rectangle<int>& r)
                  {
                      if (! rootIsContent)
                      {
                          const int order = (int) component->getProperties()
                                                .getWithDefault("tabOrder", -1);
                          if (order >= 0)
                              return std::array<int, 4>{ 0, order, r.getY(),
                                                         r.getX() };
                          return std::array<int, 4>{ 1, 0, r.getY(), r.getX() };
                      }

                      if (r.getY() < schlagui::kBodyTop)
                      {
                          const int rowGroup =
                              r.getY() < designtokens::headerHeight ? 0 : 1;
                          return std::array<int, 4>{ 0, rowGroup, 0, r.getX() };
                      }

                      const int columnWidth =
                          designtokens::columnWidth + designtokens::columnGap;
                      const int col = juce::jlimit(
                          0, schlagui::kNumColumns - 1,
                          (r.getX() - designtokens::edgeMargin) / columnWidth);
                      return std::array<int, 4>{ 1, col, r.getY(), r.getX() };
                  };
                  return keyFor(a, ra) < keyFor(b, rb);
              });

    auto clearSpecialFocus = [](juce::Component* component)
    {
        if (auto* page = dynamic_cast<PatternPage*>(component))
            page->setGridKeyboardFocus(false);
        if (auto* matrix = dynamic_cast<SendMatrixComponent*>(component))
            matrix->clearKeyboardSelection();
    };

    auto* previous = tabFocusTarget.getComponent();
    auto it = std::find(targets.begin(), targets.end(), previous);
    int index = 0;

    if (it == targets.end())
        index = reverse ? (int) targets.size() - 1 : 0;
    else
    {
        index = (int) (it - targets.begin()) + (reverse ? -1 : 1);
        if (index < 0)
            index = (int) targets.size() - 1;
        else if (index >= (int) targets.size())
            index = 0;
    }

    clearSpecialFocus(previous);
    tabFocusTarget = targets[(size_t) index];
    tabFocusVisible = true;

    auto* target = tabFocusTarget.getComponent();
    if (auto* page = dynamic_cast<PatternPage*>(target))
        page->setGridKeyboardFocus(true);
    if (auto* matrix = dynamic_cast<SendMatrixComponent*>(target))
        matrix->resetKeyboardSelection();

    // Real text editors need real keyboard focus for typing; all other
    // controls keep the editor-level key router alive.
    if (auto* editor = dynamic_cast<juce::TextEditor*>(target))
        editor->grabKeyboardFocus();
    else if (auto* peer = getPeer(); peer != nullptr && peer->isFocused())
        grabKeyboardFocus();

    repaint();
    return true;
}

bool SchlagEditorComponent::dispatchTabFocusKey(const juce::KeyPress& key)
{
    if (! tabFocusVisible)
        return false;

    auto* target = tabFocusTarget.getComponent();
    if (target == nullptr || ! isEffectivelyVisible(target)
        || ! target->isEnabled())
        return false;

    int delta = 0;
    if (polyui::arrowKeyDelta(key, delta))
        return dispatchSchlagArrowKeyToTarget(target, key, delta);

    const bool activate = key.getKeyCode() == juce::KeyPress::returnKey
                          || key.getKeyCode() == juce::KeyPress::spaceKey;
    if (activate)
    {
        if (dynamic_cast<juce::TextEditor*>(target) != nullptr)
            return false;
        if (auto* labeled = dynamic_cast<LabeledToggle*>(target))
            return labeled->activateWithKey(key);
        if (auto* sync = dynamic_cast<LfoSyncToggle*>(target))
            return sync->activateWithKey(key);
        if (auto* power = dynamic_cast<PowerToggle*>(target))
            return power->activateWithKey(key);
        if (auto* clickable = dynamic_cast<ClickableSectionFrame*>(target))
            return clickable->activateWithKey(key);
        if (auto* curve = dynamic_cast<CurvePlot*>(target))
            return curve->activateWithKey(key);
        if (auto* scopeMode = dynamic_cast<ScopeModeSwitch*>(target))
            return scopeMode->activateWithKey(key);
        if (auto* scopeWave = dynamic_cast<ScopeWaveform*>(target))
            return scopeWave->activateWithKey(key);
        if (auto* matrix = dynamic_cast<SendMatrixComponent*>(target))
            return matrix->activateWithKey(key);
        if (auto* page = dynamic_cast<PatternPage*>(target))
            return page->activateWithKey(key);
        if (polyui::activateControlWithKey(target, key))
            return true;
    }

    if (key.getKeyCode() == juce::KeyPress::escapeKey)
    {
        clearTabFocusHighlight();
        // Preserve the existing dialog behaviour: Escape still cancels an
        // open preset dialog even while the focus ring was active.
        if (presetDialog != nullptr && presetDialog->isVisible())
        {
            if (auto* peer = getPeer(); peer != nullptr && peer->isFocused())
                presetDialog->grabKeyboardFocus();
            presetDialog->keyPressed(key);
        }
        return true;
    }

    return false;
}

void SchlagEditorComponent::clearTabFocusHighlight()
{
    if (! tabFocusVisible && tabFocusTarget == nullptr)
        return;

    if (auto* page = dynamic_cast<PatternPage*>(tabFocusTarget.getComponent()))
        page->setGridKeyboardFocus(false);
    if (auto* matrix =
            dynamic_cast<SendMatrixComponent*>(tabFocusTarget.getComponent()))
        matrix->clearKeyboardSelection();

    tabFocusVisible = false;
    tabFocusTarget = nullptr;
    repaint();
}

bool SchlagEditorComponent::keyPressed(const juce::KeyPress& key)
{
    if (key.getKeyCode() == juce::KeyPress::tabKey)
        return handleTabKey(key.getModifiers().isShiftDown());

    if (dispatchTabFocusKey(key))
        return true;

    if (dispatchHoverArrowKey(key))
        return true;

    return juce::Component::keyPressed(key);
}

bool SchlagEditorComponent::dispatchSchlagArrowKeyToTarget(
    juce::Component* target, const juce::KeyPress& key, int delta)
{
    if (target == nullptr || ! isEffectivelyVisible(target)
        || ! target->isEnabled())
        return false;

    if (auto* labeled = dynamic_cast<LabeledToggle*>(target))
        return labeled->arrowStep(delta);
    if (auto* sync = dynamic_cast<LfoSyncToggle*>(target))
        return sync->arrowStep(delta);
    if (auto* power = dynamic_cast<PowerToggle*>(target))
        return power->arrowStep(delta);
    if (auto* clickable = dynamic_cast<ClickableSectionFrame*>(target))
        return clickable->arrowStep(delta);
    if (auto* scopeMode = dynamic_cast<ScopeModeSwitch*>(target))
        return scopeMode->arrowStep(delta);
    if (auto* scopeWave = dynamic_cast<ScopeWaveform*>(target))
        return scopeWave->arrowStep(delta);
    if (auto* matrix = dynamic_cast<SendMatrixComponent*>(target))
        return matrix->arrowStep(key);
    if (auto* page = dynamic_cast<PatternPage*>(target))
        return page->arrowStep(key);
    return polyui::dispatchArrowKeyToControl(target, key, delta);
}

bool SchlagEditorComponent::isHoverArrowBlocked() const
{
    if (! isShowing() || ! isVisible())
        return true;

    if (juce::Component::getCurrentlyModalComponent() != nullptr)
        return true;

    if (isModalPopupOpen())
        return true;

    if (presetDialog != nullptr && presetDialog->isVisible())
        return true;

    if (missingSamplesOverlay != nullptr && missingSamplesOverlay->isVisible())
        return true;

    // Text entry (preset dialog fields, rename dialogs, ...) keeps the arrow
    // keys for caret movement.
    if (auto* focused = juce::Component::getCurrentlyFocusedComponent())
        for (auto* c = focused; c != nullptr; c = c->getParentComponent())
            if (dynamic_cast<juce::TextEditor*>(c) != nullptr)
                return true;

    return false;
}

bool SchlagEditorComponent::isHoverArrowOperable(
    juce::Component* component, juce::Point<int> screenPos) const
{
    if (component == nullptr || ! isEffectivelyVisible(component)
        || ! component->isEnabled())
        return false;

    if (auto* labeled = dynamic_cast<LabeledToggle*>(component))
        return labeled->canStepWithArrowKeys();

    if (dynamic_cast<LfoSyncToggle*>(component) != nullptr)
        return true;

    if (dynamic_cast<PowerToggle*>(component) != nullptr)
        return true;

    if (auto* clickable = dynamic_cast<ClickableSectionFrame*>(component))
        return clickable->canFocusWithTab();

    if (dynamic_cast<ScopeModeSwitch*>(component) != nullptr
        || dynamic_cast<ScopeWaveform*>(component) != nullptr
        || dynamic_cast<SendMatrixComponent*>(component) != nullptr)
        return true;

    if (auto* page = dynamic_cast<PatternPage*>(component))
    {
        // Only the step grid itself takes arrow keys, not captions around it.
        const auto local = component->getLocalPoint(nullptr, screenPos);
        return page->gridFocusBounds().contains(local);
    }

    return polyui::isArrowOperableControl(component);
}

bool SchlagEditorComponent::isHoverArrowFocusRestorable(
    juce::Component* component) const
{
    if (component == nullptr || component == this)
        return false;

    if (! isEffectivelyVisible(component) || ! component->isEnabled())
        return false;

    if (! isParentOf(component))
        return false;

    for (auto* c = component; c != nullptr; c = c->getParentComponent())
        if (dynamic_cast<juce::TextEditor*>(c) != nullptr)
            return false;

    const bool dialogOpen =
        (presetBrowser != nullptr && presetBrowser->isVisible())
        || (presetDialog != nullptr && presetDialog->isVisible())
        || (missingSamplesOverlay != nullptr
            && missingSamplesOverlay->isVisible());

    if (dialogOpen)
    {
        bool insideOpenDialog = false;

        for (auto* c = component; c != nullptr;
             c = c->getParentComponent())
        {
            if ((presetDialog != nullptr && c == presetDialog.get())
                || (missingSamplesOverlay != nullptr
                    && c == missingSamplesOverlay.get()))
            {
                insideOpenDialog = true;
                break;
            }
        }

        if (! insideOpenDialog)
            return false;
    }

    return true;
}

juce::Component* SchlagEditorComponent::hoverArrowComponentUnderMouse() const
{
    auto& desktop = juce::Desktop::getInstance();
    auto* sourceComponent =
        desktop.getMainMouseSource().getComponentUnderMouse();

    if (sourceComponent == nullptr)
        return nullptr;

    bool insideThisEditor = false;

    for (auto* c = sourceComponent; c != nullptr; c = c->getParentComponent())
    {
        if (c == this)
        {
            insideThisEditor = true;
            break;
        }
    }

    if (! insideThisEditor)
        return nullptr;

    const auto pos = desktop.getMainMouseSource().getScreenPosition();
    const juce::Point<int> screenPos(juce::roundToInt(pos.x),
                                     juce::roundToInt(pos.y));
    return desktop.findComponentAt(screenPos);
}

juce::Component* SchlagEditorComponent::resolveHoverArrowTarget(
    juce::Component* componentUnderMouse, juce::Point<int> screenPos) const
{
    if (componentUnderMouse == nullptr)
        return nullptr;

    bool insideThisEditor = false;

    for (auto* c = componentUnderMouse; c != nullptr;
         c = c->getParentComponent())
    {
        if (c == this)
        {
            insideThisEditor = true;
            break;
        }
    }

    if (! insideThisEditor)
        return nullptr;

    for (auto* c = componentUnderMouse; c != nullptr && c != this;
         c = c->getParentComponent())
        if (isHoverArrowOperable(c, screenPos))
            return c;

    return nullptr;
}

void SchlagEditorComponent::ensureHoverArrowRootFocus()
{
    auto* focused = juce::Component::getCurrentlyFocusedComponent();

    if (focused == this)
        return;

    if (focused != nullptr && focused != this && isParentOf(focused))
        hoverArrowRememberedFocus = focused;

    if (auto* peer = getPeer(); peer != nullptr && peer->isFocused())
        grabKeyboardFocus();
}

void SchlagEditorComponent::updateHoverArrowTarget(
    juce::Component* componentUnderMouse)
{
    if (isHoverArrowBlocked())
    {
        hoverArrowTarget = nullptr;
        hoverArrowRememberedFocus = nullptr;
        return;
    }

    const auto pos =
        juce::Desktop::getInstance().getMainMouseSource().getScreenPosition();
    const juce::Point<int> screenPos(juce::roundToInt(pos.x),
                                     juce::roundToInt(pos.y));
    auto* newTarget =
        resolveHoverArrowTarget(componentUnderMouse, screenPos);
    auto* currentTarget = hoverArrowTarget.getComponent();

    if (newTarget == currentTarget && newTarget != nullptr)
    {
        ensureHoverArrowRootFocus();
        return;
    }

    if (newTarget == nullptr && currentTarget == nullptr
        && hoverArrowRememberedFocus == nullptr)
        return;

    if (newTarget != nullptr)
    {
        if (currentTarget == nullptr)
        {
            if (auto* focused = juce::Component::getCurrentlyFocusedComponent();
                focused != nullptr && focused != this && isParentOf(focused))
                hoverArrowRememberedFocus = focused;
        }

        hoverArrowTarget = newTarget;
        ensureHoverArrowRootFocus();
        return;
    }

    // Leaving all arrow targets: give the borrowed focus back.
    hoverArrowTarget = nullptr;

    if (juce::Component::getCurrentlyFocusedComponent() == this)
    {
        if (auto* remembered = hoverArrowRememberedFocus.getComponent())
            if (isHoverArrowFocusRestorable(remembered))
                remembered->grabKeyboardFocus();
    }

    hoverArrowRememberedFocus = nullptr;
}

void SchlagEditorComponent::scheduleHoverArrowRefresh()
{
    if (hoverArrowRefreshPending)
        return;

    hoverArrowRefreshPending = true;

    juce::Component::SafePointer<SchlagEditorComponent> safeThis(this);
    juce::MessageManager::callAsync(
        [safeThis]
        {
            if (safeThis != nullptr)
                safeThis->applyHoverArrowRefresh();
        });
}

void SchlagEditorComponent::applyHoverArrowRefresh()
{
    hoverArrowRefreshPending = false;
    updateHoverArrowTarget(hoverArrowComponentUnderMouse());
}

bool SchlagEditorComponent::dispatchHoverArrowKey(const juce::KeyPress& key)
{
    int delta = 0;

    if (! polyui::arrowKeyDelta(key, delta))
        return false;

    if (isHoverArrowBlocked())
        return false;

    const auto pos =
        juce::Desktop::getInstance().getMainMouseSource().getScreenPosition();
    const juce::Point<int> screenPos(juce::roundToInt(pos.x),
                                     juce::roundToInt(pos.y));
    auto* target =
        resolveHoverArrowTarget(hoverArrowComponentUnderMouse(), screenPos);

    if (target == nullptr)
        return false;

    return dispatchSchlagArrowKeyToTarget(target, key, delta);
}

juce::var SchlagEditorComponent::dumpInteraction() const
{
    juce::Array<juce::var> components;

    std::function<void(const juce::Component&)> walk =
        [&](const juce::Component& component)
    {
        auto* obj = new juce::DynamicObject();
        obj->setProperty("type", juce::String(typeid(component).name()));
        obj->setProperty("name", component.getName());
        obj->setProperty("visible", isEffectivelyVisible(&component));
        obj->setProperty("enabled", component.isEnabled());
        obj->setProperty("standard",
                         polyui::interaction::isStandardInteractive(component));
        obj->setProperty("kind",
                         polyui::interaction::standardKindName(component));
        obj->setProperty("declared",
                         polyui::interaction::isDeclared(component));
        obj->setProperty("cursor",
                         polyui::interaction::actualCursorName(component));
        obj->setProperty("hover",
                         polyui::interaction::hoverName(component));

        if (obj->getProperty("visible"))
        {
            if (auto handler =
                    const_cast<juce::Component&>(component)
                        .createAccessibilityHandler())
            {
                obj->setProperty("a11yTitle", handler->getTitle());
                obj->setProperty("a11yDescription",
                                 handler->getDescription());
                obj->setProperty("a11yRole", (int) handler->getRole());
                obj->setProperty("a11yHasValue",
                                 handler->getValueInterface() != nullptr);
                obj->setProperty(
                    "a11yPress",
                    handler->getActions().contains(
                        juce::AccessibilityActionType::press));
            }
        }

        const auto bounds = component.getBounds();
        juce::Array<juce::var> rect;
        rect.add(bounds.getX());
        rect.add(bounds.getY());
        rect.add(bounds.getWidth());
        rect.add(bounds.getHeight());
        obj->setProperty("bounds", rect);

        components.add(juce::var(obj));

        for (int i = 0; i < component.getNumChildComponents(); ++i)
            if (auto* child = component.getChildComponent(i))
                walk(*child);
    };

    walk(*this);

    auto* root = new juce::DynamicObject();
    root->setProperty("components", components);
    return juce::var(root);
}

void SchlagEditorComponent::mouseDown(const MouseEvent& e)
{
    // Click on the title / subtitle area toggles Dark <-> Paper, like KLANG.
    if (e.y < designtokens::headerHeight && e.x < 160)
        toggleTheme();
}

MouseCursor SchlagEditorComponent::getMouseCursor()
{
    // Same clickable title area: show the pointing hand over the logo/title.
    const auto p = getMouseXYRelative();
    if (p.x >= 0 && p.x < 160 && p.y >= 0
        && p.y < designtokens::headerHeight)
        return MouseCursor::PointingHandCursor;

    return Component::getMouseCursor();
}

void SchlagEditorComponent::toggleTheme()
{
    // Same cycle as KLANG: Dark -> Mid-Dark -> Cream -> Dark.
    setTheme(polytheme::nextThemeSlot(currentTheme));
}

void SchlagEditorComponent::resized()
{
    // Second header row: voice tabs, then FX/MASTER, SEQ and MORPH with a
    // small power toggle directly in front of the FX and SEQ page titles.
    const auto boldTabFont = Font(klangfont::options(12.5f)).boldened();
    float totalTextW = 0.0f;
    for (int i = 0; i < 10; ++i)
        if (auto* tab = allTabs[(size_t) i].get())
            totalTextW += GlyphArrangement::getStringWidth(boldTabFont, tab->getButtonText());
    const float soloButtonW = 96.0f;
    const float toggleWidth = 10.0f;
    const float toggleGap = 0.0f;
    const float available = (float) kContentRight - (float) designtokens::edgeMargin
                            - totalTextW - soloButtonW
                            - (float) pageToggles.size() * toggleWidth;
    const float tabGap = jlimit(10.0f, 22.0f, available / 11.0f);
    constexpr int soloButtonH = 18;
    const int col2Right = designtokens::edgeMargin + 2 * designtokens::columnWidth
                          + designtokens::columnGap;
    const int col3Left = designtokens::edgeMargin
                         + 2 * (designtokens::columnWidth + designtokens::columnGap);

    // Voice tabs (column 1 area): size their gaps so HIHAT stops before the
    // right-aligned SOLO KEYS button, which ends at the end of column 2.
    float voiceTextW = 0.0f;
    for (int i = 0; i < 6; ++i)
        if (auto* tab = allTabs[(size_t) i].get())
            voiceTextW += GlyphArrangement::getStringWidth(boldTabFont,
                                                           tab->getButtonText());
    const int soloX = col2Right - roundToInt(soloButtonW);
    const float voiceGap = jlimit(
        6.0f, tabGap,
        ((float) soloX - 12.0f - (float) designtokens::edgeMargin - voiceTextW) / 5.0f);
    float cursorX = (float) designtokens::edgeMargin;
    for (int i = 0; i < 6; ++i)
    {
        if (auto* tab = allTabs[(size_t) i].get())
        {
            const float textW = GlyphArrangement::getStringWidth(
                boldTabFont, tab->getButtonText());
            tab->setBounds(roundToInt(cursorX) - 10, kTopBarHeight,
                           roundToInt(textW) + 20, kNavRowHeight);
            cursorX += textW + voiceGap;
        }
    }
    midiSoloButton.setBounds(soloX,
                             kTopBarHeight + (kNavRowHeight - soloButtonH) / 2,
                             roundToInt(soloButtonW), soloButtonH);
    // FX, SEQ and MORPH start at the left edge of column 3 (the FX toggle bar
    // is flush with the column's left edge); SETTINGS sits right.
    cursorX = (float) col3Left;
    for (int i = 6; i < 9; ++i)
    {
        if (i >= 6 && i < 6 + (int) pageToggles.size())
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
            tab->setBounds(roundToInt(cursorX) - 10, kTopBarHeight,
                           roundToInt(textW) + 20, kNavRowHeight);
            cursorX += textW + tabGap;
        }
    }
    if (auto* settingsTab = allTabs[9].get())
    {
        const float textW = GlyphArrangement::getStringWidth(
            boldTabFont, settingsTab->getButtonText());
        const float textX = (float) kContentRight - textW;
        if (pageToggles.size() >= 4)
            if (auto* toggle = pageToggles[3].get())
                toggle->setBounds(roundToInt(textX) - roundToInt(toggleWidth),
                                  kTopBarHeight, roundToInt(toggleWidth),
                                  kNavRowHeight);
        settingsTab->setBounds(roundToInt(textX) - 10, kTopBarHeight,
                               roundToInt(textW) + 20, kNavRowHeight);
    }

    // First header row: compacted to the content width; all buttons/dropdown
    // share one baseline (y 8..36), the master knobs sit right-aligned.
    // First header row follows the 4-column grid: Undo/Redo flush with the
    // right edge of column 1 (ends at 242), preset dropdown + prev/next span
    // column 2 (258..482), Save starts at the left edge of column 3 (498).
    undoButton.setBounds(188, 16, 24, 28);
    redoButton.setBounds(218, 16, 24, 28);
    presetBox.setBounds(258, 16, 164, 28);
    prevPresetButton.setBounds(428, 16, 24, 28);
    nextPresetButton.setBounds(458, 16, 24, 28);
    saveButton.setBounds(498, 16, 36, 28);
    saveAsButton.setBounds(540, 16, 48, 28);
    if (masterTuneKnob != nullptr)
        masterTuneKnob->setBounds(kContentRight - 221, 11, 34, 36);
    if (sampleRateKnob != nullptr)
        sampleRateKnob->setBounds(kContentRight - 182, 11, 34, 36);
    if (morphKnob != nullptr)
        morphKnob->setBounds(kContentRight - 143, 11, 34, 36);
    if (filterKnob != nullptr)
        filterKnob->setBounds(kContentRight - 104, 11, 34, 36);
    if (masterVolumeKnob != nullptr)
        masterVolumeKnob->setBounds(kContentRight - 65, 11, 34, 36);
    headerMeter.setBounds(kContentRight - 16, 16, 14, 28);

    // Sections
    for (auto& s : sections)
        s.frame->setBounds(s.x, s.y, s.width, s.height);

    // Voice buttons sit in column 4 at the common bottom edge (the merged
    // MIX + VOICE MIXER card above them owns the mixer frame).
    if (mixerFrame != nullptr)
    {
        const int mixerX = designtokens::edgeMargin
                           + 3 * (designtokens::columnWidth
                                  + designtokens::columnGap);
        const int buttonY = kBodyTop + kBodyHeight - 6 - 28;
        const int buttonW = 70;
        const int buttonGap = 7;
        loadVoiceButton.setBounds(mixerX, buttonY, buttonW, 28);
        copyButton.setBounds(mixerX + buttonW + buttonGap, buttonY, buttonW, 28);
        pasteButton.setBounds(mixerX + 2 * (buttonW + buttonGap), buttonY,
                              buttonW, 28);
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
    if (missingSamplesOverlay != nullptr)
        missingSamplesOverlay->setBounds (getLocalBounds());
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
        if (i >= 6)
        {
            const String pageDescription =
                i == 6 ? "Open FX page"
                       : (i == 7 ? "Open sequencer page"
                                 : (i == 8 ? "Open morph page"
                                           : "Open settings page"));
            const String pageKey =
                i == 6 ? "tabFx"
                       : (i == 7 ? "tabSeq"
                                 : (i == 8 ? "tabMorph" : "tabSettings"));
            tab->setDescription(pageDescription);
            schlag::tooltips::apply (*tab, pageKey);
        }
        else
        {
            schlag::tooltips::apply (*tab, "voiceTab." + String (i));
        }
        addAndMakeVisible(*tab);
        allTabs.push_back(std::move(tab));
    }
    for (int i = 0; i < 6; ++i)
    {
        voiceTabs[(size_t) i] = allTabs[(size_t) i].get();
        voiceTabs[(size_t) i]->onClick = [this, i]
        {
            // On the current voice, clicking its title again opens the
            // voice-type dropdown; otherwise the tab switches the voice.
            if (currentPage == 0 && currentVoice == i)
                showVoiceTypeMenu(*voiceTabs[(size_t) i]);
            else
                setVoice(i);
        };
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
    for (auto& t : pageToggles)
        addAndMakeVisible(*t);

    // Solo Keys toggle in the voice-tab row: red dot while active.
    setupHeaderButton(midiSoloButton, "SOLO KEYS", 10);
    midiSoloButton.setClickingTogglesState(false);
    midiSoloButton.getProperties().set("arrowToggleSelf", true);
    midiSoloButton.setRedDotWhenActive(true);
    schlag::tooltips::apply (midiSoloButton, "midiSolo");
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
    undoButton.setTitle("Undo");
    undoButton.setDescription("Undo the last edit");
    schlag::tooltips::apply (undoButton, "undo");
    redoButton.setTitle("Redo");
    redoButton.setDescription("Redo the last undone edit");
    schlag::tooltips::apply (redoButton, "redo");
    prevPresetButton.setTitle("Previous preset");
    prevPresetButton.setDescription("Load the previous preset");
    schlag::tooltips::apply (prevPresetButton, "prevPreset");
    nextPresetButton.setTitle("Next preset");
    nextPresetButton.setDescription("Load the next preset");
    schlag::tooltips::apply (nextPresetButton, "nextPreset");
    saveButton.setTitle("Save preset");
    saveButton.setDescription("Save the current preset");
    schlag::tooltips::apply (saveButton, "save");
    saveAsButton.setTitle("Save preset as");
    saveAsButton.setDescription("Save the current preset under a new name");
    schlag::tooltips::apply (saveAsButton, "saveAs");
    midiSoloButton.setDescription("Channel-1 keyboard notes play the selected voice");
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
    presetBox.setTitle("Preset");
    presetBox.setDescription("Preset selection");
    if (presetManager() != nullptr)
    {
        presetBox.onStepByKey = [this](int delta) { stepPreset(delta); };
        presetBox.onShowPopup = [this]
        {
            presetBrowserVoice = -1;
            presetBrowserPatternMode = false;
            showPresetMenu();
        };
    }
    else
    {
        // Mockup mode keeps the static factory list from the design prototype.
        // Items are shown alphabetically while their result IDs keep the
        // original index used by the selection below (3 = Init Kit).
        const auto presetNames = factoryPresetNames();
        std::vector<int> order (presetNames.size());
        std::iota (order.begin(), order.end(), 0);
        std::stable_sort (order.begin(), order.end(), [&presetNames] (int a, int b)
        {
            const int cmp = presetNames[a].compareIgnoreCase (presetNames[b]);
            return cmp != 0 ? cmp < 0 : a < b;
        });
        for (int index : order)
            presetBox.addItem (presetNames[index], index + 1);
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
        schlag::tooltips::apply (*knob, id);
        return knob;
    };
    masterTuneKnob = addHeaderKnob("masterTune", 0);
    sampleRateKnob = addHeaderKnob("p114", 1);
    morphKnob = addHeaderKnob("morph", 2);
    if (morphKnob != nullptr)
    {
        // Header MORPH is the same master amount as on the Morph page:
        // moving it sets the global morph and all six per-voice amounts.
        morphKnob->onUserValueChange = [this](double, double newValue)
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
    }
    filterKnob = addHeaderKnob("fxFilter", 3);
    if (filterKnob != nullptr)
        filterKnob->setZeroMarkerValue (64.0); // default = filter bypassed
    masterVolumeKnob = addHeaderKnob("masterVolume", 4);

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
        if (group == 8)
        {
            auto tone = std::make_unique<ToneSectionFrame>();
            toneFrame = tone.get();
            s.frame = std::move(tone);
        }
        else if (group == 0)
        {
            auto clickable =
                std::make_unique<ClickableSectionFrame>(s.title);
            oscFrame = clickable.get();
            s.frame = std::move(clickable);
        }
        else if (group == 7)
        {
            // MIX and VOICE MIXER share one card; both headings are painted
            // inside it as sub-headings.
            auto mixed = std::make_unique<ToneSectionFrame>();
            mixerFrame = mixed.get();
            s.frame = std::move(mixed);
        }
        else
        {
            s.frame = std::make_unique<MacroSixSectionFrame>(s.title);
        }
        s.frame->setPrimarySection (isPrimaryVoiceSectionGroup (group));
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

    // The tone-shaping controls before envelope and filter live together in
    // one untitled card (internal sub-blocks OSC / FM / MOD / CLICK).
    // Right side: AEG + FILTER in column 3 (AEG first on drum voices),
    // MIX + VOICE MIXER merged in column 4. LFO and SCOPE sit in the bottom
    // row below the tone card.
    const int toneWidth = 2 * designtokens::columnWidth
                          + designtokens::columnGap;
    const Def leftDefs[5] = {
        { "", 8, 24 },
        { "AEG", 1, 4 },
        { "FILTER", 5, 4 },
        { "LFO", 6, 8 },
        { "MIX", 7, 6 },
    };
    const int leftColumn[5] = { 0, 2, 2, 1, 3 };
    int columnY[4] = { kBodyTop, kBodyTop, kBodyTop, kBodyTop };

    for (int i = 0; i < 5; ++i)
    {
        const int col = leftColumn[i];
        const int width = leftDefs[i].group == 8
                              ? toneWidth
                              : designtokens::columnWidth;
        const int h = leftDefs[i].group == 8
                          ? 304
                          : normalHeight(leftDefs[i].group,
                                         leftDefs[i].maxSlots);
        addSection(leftDefs[i].title, leftDefs[i].group, leftDefs[i].maxSlots,
                   columnX[col], columnY[col], width, h, col);
        columnY[col] += h + designtokens::sectionGap;
    }

    if (oscFrame != nullptr)
        oscFrame->onStateClick = nullptr;

    // Right side (spanning columns 4 + 5): the voice mixer page section.
    // Master, Tune and the Master Filter live in the top bar now.
}

void SchlagEditorComponent::buildMixer()
{
    if (mixerFrame == nullptr)
        return;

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
        if (auto* slider = dynamic_cast<polytheme::MacroSixSlider*> (findSliderIn (*fader)))
            slider->onUserEditStart = [this] { exitMorphForManualEdit(); };
        fader->setLabelVisible(false); // caption drawn below the fader
        mixerFrame->addAndMakeVisible(*fader);
        schlag::tooltips::apply (*fader, "p" + String(kMixerVolumeParam[i]));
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
    mixerCurveOverlay->onUserEditStart = [this] { exitMorphForManualEdit(); };
    mixerFrame->addAndMakeVisible(*mixerCurveOverlay);
    schlag::tooltips::applyWithProvider (*mixerCurveOverlay, "mixerFaders",
        [this]() -> juce::String
        {
            if (mixerCurveOverlay != nullptr)
            {
                const int voice = mixerCurveOverlay->getHoveredVoiceIndex();
                if (voice >= 0 && voice <= 5)
                {
                    const String paramTooltip = schlag::tooltips::text (
                        "p" + String (kMixerVolumeParam[(size_t) voice]));
                    if (paramTooltip.isNotEmpty())
                        return paramTooltip;
                }
            }
            return schlag::tooltips::text ("mixerFaders");
        });

    // Solo toggles live inside the VOICE MIXER section, one per channel strip.
    // A normal click selects only that voice; Shift-click toggles it into/out
    // of a multi-solo set.
    for (int i = 0; i < 6; ++i)
    {
        auto solo = std::make_unique<MacroSixPushButton>("S");
        solo->setClickingTogglesState(false);
        solo->getProperties().set("arrowToggleSelf", true);
        solo->setDrawsBox(true);
        solo->setCalmText(false);
        solo->setInverseActive(true);
        solo->setV05MaxFontHeight(7.5f);
        schlag::tooltips::apply (*solo, "mixerSolo");
        auto* raw = solo.get();
        raw->onClick = [this, i]
        {
            const bool shift = ModifierKeys::getCurrentModifiers().isShiftDown();
            clickMixerSolo (i, shift);
        };
        mixerFrame->addAndMakeVisible(*raw);
        mixerSoloButtons[(size_t) i] = std::move(solo);
    }
    refreshMixerSoloButtons();
}

void SchlagEditorComponent::clickMixerSolo(int voice, bool shiftDown)
{
    if (voice < 0 || voice >= 6)
        return;
    if (controller != nullptr)
    {
        controller->clickVoiceSolo (voice, shiftDown);
        refreshMixerSoloButtons();
        return;
    }
    // Mock mode: mirror the same exclusive / Shift-multi logic on the buttons.
    auto isOn = [this] (int i)
    {
        auto* b = mixerSoloButtons[(size_t) i].get();
        return b != nullptr && b->getToggleState();
    };
    auto setOn = [this] (int i, bool on)
    {
        if (auto* b = mixerSoloButtons[(size_t) i].get())
        {
            b->setToggleState (on, dontSendNotification);
            b->repaint();
        }
    };
    if (shiftDown)
    {
        setOn (voice, ! isOn (voice));
        return;
    }
    bool anyOther = false;
    for (int i = 0; i < 6; ++i)
        if (i != voice && isOn (i))
            anyOther = true;
    if (! anyOther && isOn (voice))
    {
        setOn (voice, false);
        return;
    }
    for (int i = 0; i < 6; ++i)
        setOn (i, i == voice);
}

void SchlagEditorComponent::refreshMixerSoloButtons()
{
    if (controller == nullptr)
        return;
    for (int i = 0; i < 6; ++i)
    {
        if (auto* button = mixerSoloButtons[(size_t) i].get())
        {
            const bool on = controller->isVoiceSolo(i);
            if (button->getToggleState() != on)
            {
                button->setToggleState(on, dontSendNotification);
                button->repaint();
            }
        }
    }
}

void SchlagEditorComponent::layoutMixer()
{
    // Per channel: fader (24 px, drawn slider 16 px centred) with the thin level
    // meter line (2 px) right at its edge (2 px beside the drawn slider), pitch 34 px.
    // The VOICE MIXER card also contains the caption row and a SOLO row below.
    const int faderW = 24;
    const int channelPitch = 34;
    const int meterW = 2;
    const int labelH = 12;
    const int soloW = 30;
    const int soloH = 20;
    const int soloBottomPad = 8;
    const int cardH = mixerFrame != nullptr && mixerFrame->getHeight() > 0
                          ? mixerFrame->getHeight()
                          : designtokens::contentTop + kMixerBodyHeight;
    const int mixerTop = jmax (0, cardH - kMixerBodyHeight);
    const int soloY = cardH - soloBottomPad - soloH;
    const int labelY = soloY - 4 - labelH;
    const int faderH = jmax (64, labelY - 4 - mixerTop);
    const int meterH = jmax (24, faderH - 25);
    for (int i = 0; i < 6; ++i)
    {
        const int faderX = 12 + i * channelPitch;
        auto* fader = mixerControls[(size_t) i].get();
        fader->setBounds(faderX, mixerTop, faderW, faderH);

        if (auto* meter = mixerLevelMeters[(size_t) i].get())
            meter->setBounds(faderX + faderW - 2, mixerTop + kMixerMeterTop,
                             meterW, meterH);

        if (auto* label = mixerCaptionLabels[(size_t) i].get())
            label->setBounds(faderX - 5, labelY, channelPitch, labelH);

        if (auto* solo = mixerSoloButtons[(size_t) i].get())
            solo->setBounds(faderX - 3, soloY, soloW, soloH);
    }

    if (mixerCurveOverlay != nullptr)
        mixerCurveOverlay->setBounds(12, mixerTop, 198, faderH);
}

std::unique_ptr<Component> SchlagEditorComponent::makeKnob(const String& id,
                                                           const String& caption)
{
    // KLANG default rotary: caption below the knob, no permanent value
    // inside; the caption shows the value while dragging.
    auto knob = std::make_unique<MacroSixKnob>(
        apvts, id, caption, MacroSixKnobStyle::Rotary);
    // SliderAttachment resets double-clicks to the parameter default, but the
    // KLANG knob constructor overrides that with 0 for bipolar ranges. Restore
    // the real preset/parameter default here; the coarse knobs override their
    // double-click target to 0 below.
    if (auto* slider = findSliderIn(*knob))
        if (auto* param = apvts.getParameter(id))
        {
            slider->setDoubleClickReturnValue(
                true, param->convertFrom0to1(param->getDefaultValue()));
            if (auto* macroSlider = dynamic_cast<polytheme::MacroSixSlider*> (slider))
                macroSlider->onUserEditStart = [this] { exitMorphForManualEdit(); };
        }
    return knob;
}

void SchlagEditorComponent::rebuildVoiceControls()
{
    lfoSyncDivisionKnob.reset();
    for (auto& s : sections)
    {
        if (s.group == 7)
        {
            // The mixer children stay inside the merged MIX card; only the
            // per-voice MIX controls are rebuilt.
            for (auto& c : s.controls)
                if (c.comp != nullptr)
                    s.frame->removeChildComponent (c.comp.get());
        }
        else
        {
            s.frame->removeAllChildren();
        }
        s.controls.clear();
        s.splitCount = 0;
        s.toneBlocks.clear();
    }

    const int currentEngine = schlag::voiceEngineForSlot(apvts, currentVoice);

    // The merged MIX + VOICE MIXER card keeps the voice-specific first
    // heading (e.g. DRUM 1 MIX) and the fixed VOICE MIXER sub-heading.
    const String voiceTitle = schlag::voiceEngineTabTitle(currentVoice, currentEngine);
    mixSectionTitle = voiceTitle + " MIX";

    const int pageIndex = currentVoice;
    const auto& page = mockVoicePages()[(size_t) pageIndex];

    struct UiSlot
    {
        String paramId;
        int paramIndex = -1;
        MockParamDef def;
        String caption;
        bool waveChoice = false;
        bool captionlessChoice = false;
        bool stepped = false;
    };

    auto makeControl = [&](const UiSlot& slot,
                           bool& isChoice) -> std::unique_ptr<Component>
    {
        isChoice = false;
        const auto* def = &slot.def;
        const String id = slot.paramId;
        const String caption = slot.caption;

        // LFO Sync is a 12-choice engine parameter (off + divisions). In the
        // UI it becomes an Off/On switch; the Freq knob selects the division.
        if (def->index >= 179 && def->index <= 184)
        {
            isChoice = true;
            auto toggle = std::make_unique<LfoSyncToggle>(apvts, id, caption);
            toggle->onSyncChanged = [this](bool) { updateLfoSyncUi(); };
            toggle->onUserEditStart = [this] { exitMorphForManualEdit(); };
            return toggle;
        }

        if (def->kind == 2 && def->choices.size() == 2)
        {
            isChoice = true;
            auto toggle = std::make_unique<LabeledToggle>(apvts, id, caption);
            toggle->setOnUserEditStart([this] { exitMorphForManualEdit(); });
            return toggle;
        }
        if (def->kind == 3)
        {
            isChoice = true;
            auto choice = std::make_unique<MacroSixChoice>(apvts, id, caption);
            auto* choiceRaw = choice.get();
            // UiSlot::def is a temporary copy inside rebuildVoiceControls();
            // capture the definition by value so the popup/menu callbacks stay
            // valid after the slot vector is destroyed.
            MockParamDef defCopy = *def;
            choice->setOnShowPopup([this, id, choiceRaw, defCopy]
            {
                Component::SafePointer<MacroSixChoice> safeChoice(choiceRaw);
                auto* parameter = dynamic_cast<AudioParameterChoice*>(apvts.getParameter(id));
                if (safeChoice == nullptr || parameter == nullptr)
                    return;
                auto menu = makeDestinationPopup(
                    defCopy, parameter->getIndex(),
                    schlag::voiceEnginesFromApvts (apvts));
                Component::SafePointer<SchlagEditorComponent> safeThis(this);
                menu.showMenuAsync(
                    PopupMenu::Options().withTargetComponent(&safeChoice->comboBox()),
                    [safeThis, id](int result)
                    {
                        if (safeThis == nullptr || result <= 0)
                            return;
                        safeThis->exitMorphForManualEdit();
                        if (auto* p = dynamic_cast<AudioParameterChoice*>(
                                safeThis->apvts.getParameter(id)))
                            p->setValueNotifyingHost(p->convertTo0to1((float) (result - 1)));
                    });
            });
            return choice;
        }
        if (def->kind == 2)
        {
            isChoice = true;
            auto choice = std::make_unique<MacroSixChoice>(apvts, id, caption);
            if (slot.waveChoice)
            {
                // Wave controls keep the parameter's natural choice order
                // (stock waveforms then samples) and open the structured
                // waveform menu instead of the flat native combo list.
                auto* choiceRaw = choice.get();
                choice->setOnShowPopup([this, id, choiceRaw]
                {
                    showOscWaveMenu (id, choiceRaw);
                });
            }
            else
            {
                choice->setSortedItems(true);
                if (auto* box = dynamic_cast<polyui::ModelComboBox*> (
                        &choice->comboBox()))
                {
                    auto previous = box->onChange;
                    box->onChange = [this, previous]
                    {
                        exitMorphForManualEdit();
                        if (previous != nullptr)
                            previous();
                    };
                }
            }
            if (slot.captionlessChoice)
                choice->setLabelVisible(false); // no caption heading
            if (slot.stepped)
            {
                MockParamDef defCopy = *def;
                choice->setStepCallback([this, id, defCopy](int delta)
                {
                    exitMorphForManualEdit();
                    stepChoiceParameter(apvts, id, defCopy, delta);
                });
            }
            return choice;
        }

        auto knob = makeKnob(id, caption);
        if (auto* macroKnob = dynamic_cast<MacroSixKnob*>(knob.get()))
        {
            // COARSE (semitones, stored as offset from MIDI note 60) and FINE
            // (one semitone across 127 raw steps, shown as cents) use the
            // KLANG permanent centre readout, without a unit suffix.
            const bool coarse = def->index >= 8 && def->index <= 19
                                && ((def->index - 8) % 2 == 0);
            const bool fine = def->index >= 8 && def->index <= 19
                              && ((def->index - 8) % 2 == 1);
            if (coarse || fine)
            {
                if (auto* slider = findSliderIn(*macroKnob))
                {
                    if (coarse)
                    {
                        slider->textFromValueFunction = [](double value)
                        {
                            return String((int) std::lround(value));
                        };
                        slider->setDoubleClickReturnValue(true, 0.0);
                        const double minValue = slider->getMinimum();
                        const double maxValue = slider->getMaximum();
                        if (minValue < 0.0 && maxValue > 0.0)
                            slider->setNormalisableRange (
                                makeZeroCentredRange (minValue, maxValue));
                    }
                    else
                    {
                        slider->textFromValueFunction = [](double value)
                        {
                            // Same mapping as the engine: fine raw = value + 63,
                            // ratio = 1 + (raw/127 - 0.5) * (2^(1/12) - 1).
                            const double raw = value + 63.0;
                            const double frac = raw / 127.0 - 0.5;
                            const double ratio = 1.0 + frac * 0.05946309435929526456;
                            const double cents = 1200.0 * std::log2(jmax(1.0e-6, ratio));
                            return String((int) std::lround(cents));
                        };
                    }
                }
                macroKnob->setCentreValueVisible(true);
            }
            // Filter Drive (p128..p133) double-click default is 0.
            if (def->index >= 128 && def->index <= 133)
                if (auto* slider = findSliderIn(*macroKnob))
                    slider->setDoubleClickReturnValue(true, 0.0);
        }
        return knob;
    };

    static constexpr int kVoiceOscWaveParam[6] = { 1, 2, 3, 4, 6, 7 };
    static constexpr int kVoicePwmParam[6] = { 228, 229, 230, 231, 232, 233 };
    static constexpr int kVoiceCoarseParam[6] = { 8, 10, 12, 14, 16, 18 };
    static constexpr int kVoiceFineParam[6] = { 9, 11, 13, 15, 17, 19 };
    static constexpr int kVoiceFilterTypeParam[6] = { 191, 192, 193, 194, 195, 196 };
    static constexpr int kVoiceFilterFreqParam[6] = { 37, 38, 39, 40, 41, 42 };
    static constexpr int kVoiceFilterResoParam[6] = { 43, 44, 45, 46, 47, 48 };
    static constexpr int kVoiceFilterDriveParam[6] = { 128, 129, 130, 131, 132, 133 };
    static constexpr int kDrumFmAmtParam[3] = { 82, 84, 86 };
    static constexpr int kDrumFmFreqParam[3] = { 83, 85, 87 };
    static constexpr int kDrumFmWaveParam[3] = { 20, 21, 22 };
    static constexpr int kDrumFmModeParam[3] = { 134, 135, 136 };
    static constexpr int kPitchDecParam[4] = { 70, 71, 72, 73 };
    static constexpr int kPitchSlpParam[4] = { 78, 79, 80, 81 };
    static constexpr int kPitchAmtParam[4] = { 74, 75, 76, 77 };
    static constexpr int kVeloDestParam[6] = { 149, 150, 151, 152, 153, 154 };
    static constexpr int kVeloAmtParam[6] = { 143, 144, 145, 146, 147, 148 };
    static constexpr int kVeloVolParam[6] = { 137, 138, 139, 140, 141, 142 };
    static constexpr int kLfoFreqParam[6] = { 115, 116, 117, 118, 119, 120 };
    static constexpr int kLfoSyncParam[6] = { 179, 180, 181, 182, 183, 184 };
    static constexpr int kLfoAmtParam[6] = { 121, 122, 123, 124, 125, 126 };
    static constexpr int kLfoWaveParam[6] = { 155, 156, 157, 158, 159, 160 };
    static constexpr int kLfoRetrigParam[6] = { 173, 174, 175, 176, 177, 178 };
    static constexpr int kLfoPhaseParam[6] = { 185, 186, 187, 188, 189, 190 };
    static constexpr int kLfoDestParam[6] = { 167, 168, 169, 170, 171, 172 };
    static constexpr int kVoiceAttackParam[6] = { 49, 51, 53, 55, 57, 59 };
    static constexpr int kVoiceDecayParam[6] = { 50, 52, 54, 56, 58, 60 };
    static constexpr int kVoiceSlopeParam[6] = { 62, 63, 64, 65, 66, 67 };

    auto makeCommonSlot = [](int param, const String& caption, int engine) -> UiSlot
    {
        UiSlot out;
        const auto* def = findParamDef(param);
        if (def == nullptr)
            return out;
        out.paramId = "p" + String (param);
        out.paramIndex = param;
        out.def = *def;
        out.caption = caption;
        out.waveChoice = schlag::isOscWaveParamIndex (param);
        out.captionlessChoice = isCaptionlessChoiceParam (param);
        const bool mainOscWave = param >= 1 && param <= 7;
        out.stepped = (param >= 191 && param <= 196)
                      || (mainOscWave
                          && (engine == schlag::voiceEngineDrum
                              || engine == schlag::voiceEngineHiHat));
        return out;
    };

    const auto slotIsChoice = [] (const UiSlot& slot)
    {
        if (slot.def.index >= 179 && slot.def.index <= 184)
            return true;
        return slot.def.kind == 2 || slot.def.kind == 3;
    };
    const auto slotHeight = [&slotIsChoice] (const UiSlot& slot)
    {
        if (slot.captionlessChoice && slotIsChoice (slot))
            return designtokens::choiceBoxHeight;
        return slotIsChoice (slot)
                   ? (designtokens::choiceLabelHeight
                      + designtokens::choiceBoxHeight)
                   : designtokens::rowKnobs;
    };

    auto buildGroupSlots = [&] (int group, std::vector<UiSlot>& slots,
                                std::vector<std::vector<float>>& rowWeights)
    {
        const int v = currentVoice;
        auto addSlot = [&] (int param, const char* caption)
        {
            auto slot = makeCommonSlot (param, caption, currentEngine);
            if (slot.paramId.isNotEmpty())
                slots.push_back (std::move (slot));
        };
        auto addRole = [&] (int role, const char* caption,
                            bool stepped = false)
        {
            const String id = schlag::voiceRoleParamId (v, currentEngine, role);
            if (id.isEmpty())
                return;
            const auto kind = schlag::voiceRoleKind (currentEngine, role);
            if (kind == schlag::VoiceRoleKind::None)
                return;
            UiSlot slot;
            slot.paramId = id;
            slot.paramIndex = -1;
            slot.caption = caption;
            if (kind == schlag::VoiceRoleKind::Wave)
            {
                slot.def.index = 20;
                slot.def.kind = 2;
                slot.def.choices = { "Sin", "Tri", "Saw", "Rec", "Noi", "PWM" };
                slot.waveChoice = true;
                slot.captionlessChoice = true;
                slot.stepped = stepped;
            }
            else if (kind == schlag::VoiceRoleKind::Mode)
            {
                slot.def.kind = 2;
                slot.def.choices = { "FM", "Mix" };
            }
            else
            {
                slot.def.kind = 0;
                slot.def.minValue = 0;
                slot.def.maxValue = 127;
            }
            slots.push_back (std::move (slot));
        };

        if (group == 0)
        {
            if (currentEngine == schlag::voiceEngineSnare)
            {
                addSlot (kVoiceOscWaveParam[v], "Osc Wave");
                addSlot (kVoicePwmParam[v], "PWM");
                addRole (5, "Noise Frq");
                addSlot (kVoiceCoarseParam[v], "Coarse");
                addSlot (kVoiceFineParam[v], "Fine");
                addRole (4, "Noise Mix");
                rowWeights = { { 1.0f, 1.0f, 1.0f }, { 1.0f, 1.0f, 1.0f } };
            }
            else
            {
                addSlot (kVoiceOscWaveParam[v], "Osc Wave");
                if (currentEngine == schlag::voiceEngineHiHat)
                {
                    // Hi-Hat: Coarse / Fine first, PWM after FINE.
                    addSlot (kVoiceCoarseParam[v], "Coarse");
                    addSlot (kVoiceFineParam[v], "Fine");
                    addSlot (kVoicePwmParam[v], "PWM");
                }
                else
                {
                    addSlot (kVoicePwmParam[v], "PWM");
                    addSlot (kVoiceCoarseParam[v], "Coarse");
                    addSlot (kVoiceFineParam[v], "Fine");
                }
                rowWeights = { { 1.0f }, { 1.0f, 1.0f, 1.0f } };
            }
        }
        else if (group == 1)
        {
            if (currentEngine == schlag::voiceEngineHiHat)
            {
                addSlot (kVoiceAttackParam[v], "Attack");
                if (v == 5)
                {
                    addSlot (kVoiceDecayParam[v], "Dec Cl");
                    addSlot (kVoiceSlopeParam[v], "Slope");
                    addSlot (61, "Dec Op");
                }
                else
                {
                    addSlot (kVoiceDecayParam[v], "Decay");
                    addSlot (kVoiceSlopeParam[v], "Slope");
                }
            }
            else if (currentEngine == schlag::voiceEngineSnare
                     || currentEngine == schlag::voiceEngineCymbal)
            {
                addSlot (kVoiceAttackParam[v], "Attack");
                addSlot (kVoiceDecayParam[v], "Decay");
                addRole (6, "Repeat");
                addSlot (kVoiceSlopeParam[v], "Slope");
            }
            else
            {
                addSlot (kVoiceAttackParam[v], "Attack");
                addSlot (kVoiceDecayParam[v], "Decay");
                addSlot (kVoiceSlopeParam[v], "Slope");
            }
        }
        else if (group == 2)
        {
            if (currentEngine == schlag::voiceEngineDrum
                || currentEngine == schlag::voiceEngineSnare)
            {
                addRole (1, "Pitch Dec");
                addRole (3, "Pitch Slp");
                addRole (2, "Pitch Amt");
                addSlot (kVeloDestParam[v], "Velo Dest");
                addSlot (kVeloVolParam[v], "Velo>Vol");
                addSlot (kVeloAmtParam[v], "Velo Amt");
                rowWeights = { { 1.0f, 1.0f, 1.0f }, { 1.0f, 1.0f, 1.0f } };
            }
            else
            {
                addSlot (kVeloDestParam[v], "Velo Dest");
                addSlot (kVeloVolParam[v], "Velo>Vol");
                addSlot (kVeloAmtParam[v], "Velo Amt");
                rowWeights = { { 1.0f, 1.0f, 1.0f } };
            }
        }
        else if (group == 3)
        {
            if (currentEngine == schlag::voiceEngineDrum)
            {
                addRole (0, "FM Wave", true);
                addRole (6, "FM Mode");
                addRole (4, "FM Amt");
                addRole (5, "FM Freq");
                rowWeights = { { 1.0f }, { 1.0f, 1.0f, 1.0f } };
            }
            else if (currentEngine == schlag::voiceEngineCymbal
                     || currentEngine == schlag::voiceEngineHiHat)
            {
                addRole (0, "Osc1 Wave");
                addRole (5, "Freq 1");
                addRole (4, "Gain 1");
                addRole (1, "Osc2 Wave");
                addRole (2, "Freq 2");
                addRole (3, "Gain 2");
                rowWeights = { { 2.0f, 1.0f, 1.0f },
                               { 2.0f, 1.0f, 1.0f } };
            }
        }
        else if (group == 5)
        {
            addSlot (kVoiceFilterTypeParam[v], "Filter Type");
            addSlot (kVoiceFilterFreqParam[v], "Cutoff");
            addSlot (kVoiceFilterResoParam[v], "Resonance");
            addSlot (kVoiceFilterDriveParam[v], "Drive");
            rowWeights = { { 1.0f }, { 1.0f, 1.0f, 1.0f } };
        }
        else if (group == 6)
        {
            addSlot (kLfoWaveParam[v], "Wave");
            addSlot (kLfoSyncParam[v], "Sync");
            addSlot (kLfoRetrigParam[v], "Retrig");
            addSlot (kLfoFreqParam[v], "Freq");
            addSlot (kLfoAmtParam[v], "Amt");
            addSlot (kLfoPhaseParam[v], "Phase");
            addSlot (kLfoDestParam[v], "Dest");
            rowWeights = { { 1.0f, 1.0f, 1.0f },
                           { 1.0f, 1.0f, 1.0f, 1.35f } };
        }
        else
        {
            const auto& sub = page[(size_t) group];
            for (const auto& slot : sub)
            {
                if (slot.param >= 0)
                {
                    auto ui = makeCommonSlot (slot.param, slot.longName,
                                              currentEngine);
                    if (ui.paramId.isNotEmpty())
                        slots.push_back (std::move (ui));
                }
                if (group == 7 && slots.size() == 5)
                    break;
            }
        }
    };

    auto appendControl = [&] (VoiceSection& section, const UiSlot& slot)
    {
        bool isChoice = false;
        auto comp = makeControl (slot, isChoice);
        if (comp == nullptr)
            return;
        auto* raw = comp.get();
        if (slot.paramId.isNotEmpty())
            schlag::tooltips::apply (*raw, slot.paramId);
        section.frame->addAndMakeVisible (*raw);
        section.controls.push_back ({ std::move (comp), isChoice,
                                      slot.paramIndex, slot.paramId,
                                      slot.captionlessChoice,
                                      slot.waveChoice });
    };

    for (auto& s : sections)
    {
        s.splitCount = 0;
        s.hatOscCount = 0;
        s.hatAegCount = 0;
        s.rowWeights.clear();
        s.toneBlocks.clear();

        if (s.group == 8)
        {
            // One TONE card containing the four sub-blocks OSC, FM, MOD and
            // CLICK. Default column split keeps the reading order OSC/FM on
            // the left and MOD/CLICK on the right; Cymbal and Hi-Hat swap FM
            // and MOD so both columns carry the same height (OSC+MOD left,
            // FM+CLICK right).
            struct GroupBundle
            {
                std::vector<UiSlot> slots;
                std::vector<std::vector<float>> rows;
            };
            enum { gOsc = 0, gFm = 1, gMod = 2, gClick = 3 };
            const int groupIds[4] = { 0, 3, 2, 4 };
            const char* groupNames[4] = { "OSC", "FM", "MOD", "CLICK" };
            GroupBundle bundles[4];
            for (int g = 0; g < 4; ++g)
                buildGroupSlots (groupIds[g], bundles[g].slots, bundles[g].rows);

            const bool swapFmMod = currentEngine == schlag::voiceEngineCymbal
                                   || currentEngine == schlag::voiceEngineHiHat;
            const bool snareLayout = currentEngine == schlag::voiceEngineSnare;
            // Snare has no FM: keep the left column full (OSC + CLICK) and
            // leave MOD alone on the right.
            const std::vector<int> leftOrder =
                snareLayout ? std::vector<int> { gOsc, gClick }
                            : (swapFmMod ? std::vector<int> { gOsc, gMod }
                                         : std::vector<int> { gOsc, gFm });
            const std::vector<int> rightOrder =
                snareLayout ? std::vector<int> { gMod }
                            : (swapFmMod ? std::vector<int> { gFm, gClick }
                                         : std::vector<int> { gMod, gClick });

            const int colW = (s.width - 2 * kToneContentInset - kToneColumnGap) / 2;
            int colY[2] = { kToneContentTop, kToneContentTop };
            std::vector<int> colBlocks[2];
            // Drum fits the aligned FM/CLICK row with a slightly tighter
            // block gap and the standard bottom padding (keeps a 16 px gap to
            // the SCOPE/LFO row below).
            const bool drumLayout = currentEngine == schlag::voiceEngineDrum;
            const int blockGap = drumLayout ? 16 : kToneBlockGap;

            auto appendColumn = [&] (const std::vector<int>& order, int col)
            {
                for (int gi : order)
                {
                    auto& bundle = bundles[gi];
                    if (bundle.slots.empty())
                        continue;

                    VoiceSection::ToneBlock block;
                    block.title = groupNames[gi];
                    block.topAlignChoices = drumLayout && gi == gClick;
                    block.rowWeights = bundle.rows;
                    if (block.rowWeights.empty())
                    {
                        // CLICK comes from the generic page table: three
                        // controls in a single row.
                        std::vector<float> row;
                        for (size_t i = 0; i < bundle.slots.size(); ++i)
                            row.push_back (1.0f);
                        if (! row.empty())
                            block.rowWeights.push_back (std::move (row));
                    }
                    block.x = kToneContentInset + col * (colW + kToneColumnGap);
                    block.y = colY[col];
                    block.width = colW;
                    block.firstControl = (int) s.controls.size();

                    const int rowGap = designtokens::knobRowGap2;
                    int rowsHeight = 0;
                    size_t slotIndex = 0;
                    for (size_t row = 0; row < block.rowWeights.size(); ++row)
                    {
                        const int count = (int) block.rowWeights[row].size();
                        int rowHeight = 0;
                        for (int c = 0;
                             c < count && slotIndex < bundle.slots.size();
                             ++c, ++slotIndex)
                            rowHeight = jmax (rowHeight,
                                              slotHeight (bundle.slots[slotIndex]));
                        if (rowHeight <= 0)
                            rowHeight = designtokens::rowKnobs;
                        rowsHeight += rowHeight;
                        if (row > 0)
                            rowsHeight += rowGap;
                    }
                    block.height = kToneHeadingHeight + rowsHeight;

                    for (const auto& slot : bundle.slots)
                        appendControl (s, slot);
                    block.controlCount =
                        (int) s.controls.size() - block.firstControl;
                    if (block.controlCount == 0)
                        continue;
                    s.toneBlocks.push_back (std::move (block));
                    colBlocks[col].push_back ((int) s.toneBlocks.size() - 1);
                    const auto& placed = s.toneBlocks.back();
                    colY[col] = placed.y + placed.height + blockGap;
                }
            };
            appendColumn (leftOrder, 0);
            appendColumn (rightOrder, 1);

            // Align the second-row blocks (Cymbal/Hi-Hat: MOD + CLICK, Drum:
            // FM + CLICK) on one common line.
            if (swapFmMod || drumLayout)
            {
                int secondRowY = -1;
                for (int col = 0; col < 2; ++col)
                    if (colBlocks[col].size() >= 2)
                        secondRowY = jmax (
                            secondRowY,
                            s.toneBlocks[(size_t) colBlocks[col][1]].y);
                if (secondRowY > 0)
                    for (int col = 0; col < 2; ++col)
                        if (colBlocks[col].size() >= 2)
                            s.toneBlocks[(size_t) colBlocks[col][1]].y =
                                secondRowY;
            }

            int contentBottomY = kToneContentTop;
            for (const auto& block : s.toneBlocks)
                contentBottomY = jmax (contentBottomY,
                                       block.y + block.height);
            s.height = contentBottomY
                       + (drumLayout ? designtokens::contentBottom
                                     : kToneContentBottom);
            s.visible = ! s.controls.empty();
            layoutSectionControls (s);
            continue;
        }

        std::vector<UiSlot> slots;
        buildGroupSlots (s.group, slots, s.rowWeights);

        if (s.group == 7 && currentVoice >= 0 && currentVoice < 6)
        {
            // The voice's Volume is the VOICE MIXER fader now, so it is not
            // repeated as a knob in MIX (Pan, Smp Rate, Drive stay). The old
            // per-voice Output routing (p215..p220) moved to Settings.
            const int volumeParam = kMixerVolumeParam[currentVoice];
            slots.erase (std::remove_if (slots.begin(), slots.end(),
                                         [volumeParam] (const UiSlot& slot)
                                         {
                                             return slot.paramIndex == volumeParam
                                                    || schlag::isLegacyOutputParam (slot.paramIndex);
                                         }),
                         slots.end());
        }

        if (s.group == 6)
        {
            // Second knob bound to the Sync parameter: shown in the Freq cell
            // while Sync is on, with the note-division labels.
            const String syncId = "p" + String (kLfoSyncParam[currentVoice]);
            auto divisionKnob = makeKnob (syncId, "Beats");
            if (auto* macro = dynamic_cast<MacroSixKnob*> (divisionKnob.get()))
                macro->setValueLabels (StringArray{
                    "Off", "4/1", "2/1", "1/1", "1/2", "1/3",
                    "1/4", "1/6", "1/8", "1/12", "1/16", "1/32" });
            divisionKnob->setVisible (false);
            schlag::tooltips::apply (*divisionKnob, syncId);
            lfoSyncDivisionKnob = std::move (divisionKnob);
        }

        for (int i = 0; i < s.maxSlots && i < (int) slots.size(); ++i)
            appendControl (s, slots[(size_t) i]);

        if (s.group == 6 && lfoSyncDivisionKnob != nullptr)
            s.frame->addChildComponent (*lfoSyncDivisionKnob);

        // Empty sections (e.g. FM on the snare) are removed instead of
        // showing an empty card.
        s.visible = ! s.controls.empty();
        if (s.visible)
        {
            if (s.group == 1)
                s.frame->addAndMakeVisible (aegCurve);
            else if (s.group == 5)
                s.frame->addAndMakeVisible (filterCurve);

            const int cols = s.group == 1
                                 ? ((int) s.controls.size() >= 4 ? 4 : 3)
                                 : 3;
            const int rows = ! s.rowWeights.empty()
                                 ? (int) s.rowWeights.size()
                                 : jmax (1, ((int) s.controls.size() + cols - 1) / cols);
            const int rowGap = designtokens::knobRowGap2;
            s.rowCount = rows;
            const auto controlHeight = [&] (const SlotControl& control, int row)
            {
                (void) row;
                if (control.captionlessChoice && control.isChoice)
                    return designtokens::choiceBoxHeight;
                return control.isChoice
                           ? (designtokens::choiceLabelHeight
                              + designtokens::choiceBoxHeight)
                           : designtokens::rowKnobs;
            };
            int rowsHeight = rows * designtokens::rowKnobs;
            if (! s.rowWeights.empty())
            {
                rowsHeight = 0;
                int controlIndex = 0;
                for (int row = 0; row < (int) s.rowWeights.size(); ++row)
                {
                    const int count = (int) s.rowWeights[(size_t) row].size();
                    int rowHeight = 0;
                    for (int c = 0; c < count
                                    && controlIndex < (int) s.controls.size();
                         ++c, ++controlIndex)
                        rowHeight = jmax (rowHeight,
                                          controlHeight (s.controls[(size_t) controlIndex], row));
                    rowsHeight += rowHeight > 0 ? rowHeight : designtokens::rowKnobs;
                }
            }
            const int controlsBottom = designtokens::contentTop + rowsHeight
                                       + (rows - 1) * rowGap;
            if (s.group == 7)
            {
                const int mixerHeadingY = controlsBottom + kMixerBlockGap;
                s.height = mixerHeadingY + kToneHeadingHeight
                           + kMixerBodyHeight;
            }
            else
            {
                s.height = controlsBottom + designtokens::contentBottom;
                if (s.group == 1 || s.group == 5)
                    s.height += kCurveOffset;
            }
        }

        layoutSectionControls (s);
    }

    const int voiceBottom = kBodyTop + kBodyHeight - 6;

    VoiceSection* tone = nullptr;
    VoiceSection* filter = nullptr;
    VoiceSection* aeg = nullptr;
    VoiceSection* lfo = nullptr;
    VoiceSection* mix = nullptr;
    for (auto& s : sections)
    {
        if (! s.visible)
            continue;
        if (s.group == 8)
            tone = &s;
        else if (s.group == 5)
            filter = &s;
        else if (s.group == 1)
            aeg = &s;
        else if (s.group == 6)
            lfo = &s;
        else if (s.group == 7)
            mix = &s;
    }

    const int toneWidth = 2 * designtokens::columnWidth
                          + designtokens::columnGap;
    if (tone != nullptr)
    {
        tone->x = designtokens::edgeMargin;
        tone->y = kBodyTop;
        tone->width = toneWidth;
        tone->frame->setBounds (tone->x, tone->y, tone->width, tone->height);
    }

    // Column 3: AEG + FILTER (drum voices put the primary envelope first),
    // stretched evenly down to the common bottom edge.
    const int col2X = designtokens::edgeMargin
                      + 2 * (designtokens::columnWidth
                             + designtokens::columnGap);
    if (aeg != nullptr)
    {
        aeg->x = col2X;
        aeg->y = kBodyTop;
        aeg->frame->setBounds (aeg->x, aeg->y, aeg->width, aeg->height);
    }
    if (filter != nullptr)
    {
        filter->x = col2X;
        filter->y = aeg != nullptr
                        ? aeg->y + aeg->height + designtokens::sectionGap
                        : kBodyTop;
        filter->frame->setBounds (filter->x, filter->y, filter->width,
                                  filter->height);
    }
    if (filter != nullptr && aeg != nullptr)
    {
        const int colBottom = jmax (aeg->y + aeg->height,
                                    filter->y + filter->height);
        const int extra = voiceBottom - colBottom;
        if (extra > 0)
        {
            const int addAeg = extra / 2;
            const int addFilter = extra - addAeg;
            aeg->height += addAeg;
            aeg->frame->setBounds (aeg->x, aeg->y,
                                   aeg->width, aeg->height);
            layoutSectionControls (*aeg);
            filter->y += addAeg;
            filter->height += addFilter;
            filter->frame->setBounds (filter->x, filter->y,
                                      filter->width, filter->height);
            layoutSectionControls (*filter);
        }
    }

    // LFO bottom-aligned in the second column of the bottom row.
    if (lfo != nullptr)
    {
        lfo->x = designtokens::edgeMargin
                 + (designtokens::columnWidth + designtokens::columnGap);
        lfo->y = voiceBottom - lfo->height;
        lfo->frame->setBounds (lfo->x, lfo->y, lfo->width, lfo->height);
    }

    // Column 4: MIX at the top, VOICE MIXER below it, buttons at the bottom.
    const int col3X = designtokens::edgeMargin
                      + 3 * (designtokens::columnWidth
                             + designtokens::columnGap);
    if (mix != nullptr)
    {
        mix->x = col3X;
        mix->y = kBodyTop;
        mix->frame->setBounds (mix->x, mix->y, mix->width, mix->height);
        layoutMixer();
    }

    if (scopeSection != nullptr)
    {
        int lfoHeight = kScopeHeight;
        if (lfo != nullptr)
            lfoHeight = lfo->height;
        const int toneBottom = tone != nullptr
                                   ? tone->y + tone->height
                                   : kBodyTop;
        const int available = voiceBottom
                              - (toneBottom + designtokens::sectionGap);
        const int scopeH = jmax (80, jmin (lfoHeight, available));
        scopeSection->setBounds (designtokens::edgeMargin,
                                 voiceBottom - scopeH,
                                 designtokens::columnWidth, scopeH);
        scopeSection->setVoice (currentVoice);
    }

    if (mixerFrame != nullptr && mix != nullptr)
    {
        const int mixerX = col3X;
        const int buttonY = voiceBottom - 28;
        const int buttonW = 70;
        const int buttonGap = 7;
        loadVoiceButton.setBounds (mixerX, buttonY, buttonW, 28);
        copyButton.setBounds (mixerX + buttonW + buttonGap, buttonY, buttonW,
                              28);
        pasteButton.setBounds (mixerX + 2 * (buttonW + buttonGap), buttonY,
                               buttonW, 28);
    }

    updatePageVisibility();
    updateLfoSyncUi();
    refreshOscWaveChoices();
    refreshDestinationMenuLabels();
    refreshMorphPreview();
    applyHiHatOpenLabelColour();
    if (hoverExplanationTips != nullptr)
        setupHoverExplanationTips();
    repaint();
}

void SchlagEditorComponent::setupHoverExplanationTips()
{
    // KLANG-style hover card for the closed preset dropdown: shows the
    // description stored with the current preset. Voice pages rebuild their
    // controls on every page change, so the controller and all control
    // anchors are recreated together with the current voice controls.
    hoverExplanationTips = std::make_unique<polyui::HoverExplanationTipController>(*this);
    comboAnchors.clear();
    tooltipAnchors.clear();
    hoverExplanationTips->addAnchor(
        &presetBox,
        [this]
        {
            if (isComboTextTruncated (presetBox))
                return presetBox.getText();
            return currentPresetDescription.isNotEmpty()
                       ? currentPresetDescription
                       : schlag::tooltips::text ("presetBox");
        },
        [this] { return juce::jmax (220, saveAsButton.getRight() - presetBox.getX()); });
    registerDropdownTooltipAnchors();
}

void SchlagEditorComponent::reloadUserTexts()
{
    // Rescan Folder: reload Tooltips.json (template gets missing keys), apply
    // the new texts and refresh the page-specific dynamic tooltips.
    schlag::tooltips::reload (apvts);

    if (settingsPage != nullptr)
        settingsPage->reloadTexts();

    if (seqPage != nullptr)
        seqPage->reloadTexts();

    if (hoverExplanationTips != nullptr)
        setupHoverExplanationTips();

    repaint();
}

void SchlagEditorComponent::registerDropdownTooltipAnchors()
{
    if (hoverExplanationTips == nullptr)
        return;

    comboAnchors.erase (
        std::remove_if (comboAnchors.begin(), comboAnchors.end(),
                        [] (const Component::SafePointer<Component>& anchor)
                        {
                            return anchor.getComponent() == nullptr;
                        }),
        comboAnchors.end());

    // Every interactive control is bound via schlag::tooltips::apply() and
    // carries its key in the "tooltipKey" property. Combos inside such a
    // control skip the generic truncated-text anchor so the control tooltip
    // takes over.
    auto hasTooltipKey = [] (Component* component)
    {
        return component != nullptr
               && component->getProperties()["tooltipKey"]
                      .toString().trim().isNotEmpty();
    };
    auto insideKeyedControl = [&hasTooltipKey] (Component* component)
    {
        for (auto* c = component; c != nullptr; c = c->getParentComponent())
            if (hasTooltipKey (c))
                return true;

        return false;
    };

    std::vector<Component*> combos;
    collectComboBoxes (*this, combos);
    for (auto* combo : combos)
    {
        if (combo == &presetBox)
            continue;
        if (insideKeyedControl (combo))
            continue;
        const bool alreadyRegistered = std::any_of (
            comboAnchors.begin(), comboAnchors.end(),
            [combo] (const Component::SafePointer<Component>& anchor)
            {
                return anchor.getComponent() == combo;
            });
        if (alreadyRegistered)
            continue;

        comboAnchors.push_back (combo);
        Component::SafePointer<Component> safeCombo (combo);
        hoverExplanationTips->addAnchor (
            combo,
            [safeCombo]
            {
                auto* box = dynamic_cast<ComboBox*> (safeCombo.getComponent());
                if (box == nullptr || ! isComboTextTruncated (*box))
                    return String();
                return box->getText();
            });
    }

    // Any keyed component shows the current Tooltips.json text (or a dynamic
    // provider) as a hover explanation, read on demand so Rescan Folder
    // updates it live. Components without any text are skipped until the user
    // fills a key (re-registered by reloadUserTexts()).
    std::function<void (Component&)> walk = [&] (Component& component)
    {
        if (hasTooltipKey (&component)
            && schlag::tooltips::componentText (component).isNotEmpty())
        {
            const bool alreadyRegistered = std::any_of (
                tooltipAnchors.begin(), tooltipAnchors.end(),
                [&component] (const Component::SafePointer<Component>& anchor)
                {
                    return anchor.getComponent() == &component;
                });

            if (! alreadyRegistered)
            {
                tooltipAnchors.push_back (&component);
                Component::SafePointer<Component> safeComponent (&component);
                hoverExplanationTips->addAnchor (
                    &component,
                    [safeComponent]
                    {
                        if (auto* c = safeComponent.getComponent())
                            return schlag::tooltips::componentText (*c);
                        return juce::String();
                    },
                    [] { return designtokens::columnWidth; });
            }
        }

        for (auto* child : component.getChildren())
            if (child != nullptr)
                walk (*child);
    };
    walk (*this);
}

void SchlagEditorComponent::layoutSectionControls(VoiceSection& s)
{
    const int contentX = designtokens::sectionInsetX;

    // Merged MIX + VOICE MIXER card: one panel with two painted headings.
    if (s.group == 7)
    {
        if (auto* combined = dynamic_cast<ToneSectionFrame*> (s.frame.get()))
        {
            const int headingWidth =
                s.width - 2 * designtokens::titleInsetX;
            const int mixerHeadingY =
                s.height - kMixerBodyHeight - kToneHeadingHeight;
            std::vector<ToneSectionFrame::SubHeading> headings;
            headings.push_back ({ mixSectionTitle.isNotEmpty() ? mixSectionTitle
                                                               : juce::String ("MIX"),
                                   { designtokens::titleInsetX,
                                     designtokens::titleInsetY,
                                     headingWidth, kToneHeadingHeight } });
            headings.push_back ({ "VOICE MIXER",
                                  { designtokens::titleInsetX, mixerHeadingY,
                                    headingWidth, kToneHeadingHeight } });
            combined->setSubHeadings (std::move (headings));
        }
    }

    // Combined TONE card: sub-blocks laid out on an internal two-column grid.
    if (s.group == 8)
    {
        std::vector<ToneSectionFrame::SubHeading> headings;
        headings.reserve (s.toneBlocks.size());
        for (auto& block : s.toneBlocks)
        {
            headings.push_back ({ block.title,
                                  juce::Rectangle<int> (block.x, block.y,
                                                        block.width,
                                                        kToneHeadingHeight) });
            const int gap = designtokens::knobRowGap2;
            const int rowGap = designtokens::knobRowGap2;
            const int rowWidth = block.width;
            int controlIndex = block.firstControl;
            const int controlEnd = block.firstControl + block.controlCount;
            int rowY = block.y + kToneHeadingHeight;
            for (int row = 0; row < (int) block.rowWeights.size(); ++row)
            {
                const auto& weights = block.rowWeights[(size_t) row];
                const int count = (int) weights.size();
                if (count <= 0)
                    continue;
                const int rowStart = controlIndex;
                int rowHeight = 0;
                for (int c = 0; c < count && rowStart + c < controlEnd; ++c)
                {
                    const auto& control = s.controls[(size_t) (rowStart + c)];
                    const int h = (control.captionlessChoice && control.isChoice)
                                      ? designtokens::choiceBoxHeight
                                      : (control.isChoice
                                             ? (designtokens::choiceLabelHeight
                                                + designtokens::choiceBoxHeight)
                                             : designtokens::rowKnobs);
                    rowHeight = jmax (rowHeight, h);
                }
                if (rowHeight <= 0)
                    rowHeight = designtokens::rowKnobs;
                float totalWeight = 0.0f;
                for (float weight : weights)
                    totalWeight += jmax (0.01f, weight);
                const int available = rowWidth - (count - 1) * gap;
                int left = block.x;
                float cumulative = 0.0f;
                for (int col = 0;
                     col < count && controlIndex < controlEnd; ++col)
                {
                    cumulative += jmax (0.01f, weights[(size_t) col]);
                    const int sumWidths =
                        col == count - 1
                            ? available
                            : (int) std::lround ((double) available
                                                 * (double) cumulative
                                                 / (double) totalWeight);
                    const int right = block.x + sumWidths + col * gap;
                    const int width = jmax (1, right - left);
                    auto& control = s.controls[(size_t) controlIndex++];
                    const int controlH =
                        (control.captionlessChoice && control.isChoice)
                            ? designtokens::choiceBoxHeight
                            : (control.isChoice
                                   ? (designtokens::choiceLabelHeight
                                      + designtokens::choiceBoxHeight)
                                   : designtokens::rowKnobs);
                    int controlY = rowY;
                    if (control.captionlessChoice && control.isChoice
                        && rowHeight > designtokens::choiceBoxHeight
                        && ! block.topAlignChoices)
                        controlY += (rowHeight - designtokens::knobLabelHeight
                                     - designtokens::choiceBoxHeight)
                                    / 2;
                    control.comp->setBounds (left, controlY, width, controlH);
                    left = right + gap;
                }
                rowY += rowHeight + rowGap;
            }
        }
        if (toneFrame != nullptr)
            toneFrame->setSubHeadings (std::move (headings));
        return;
    }

    // Hi-Hat two-column card: shared OSC left, AEG right (white Decay Closed
    // curve + red Decay Open curve, Attack / Dec CL / Slope / Dec Op knobs).
    if (currentVoice == 5 && s.group == 0 && s.hatAegCount > 0)
    {
        const int halfGap = designtokens::columnGap;
        const int halfW = (s.width - 2 * contentX - halfGap) / 2;
        const int oscX = contentX;
        const int aegX = oscX + halfW + halfGap;

        const int oscGap = designtokens::knobRowGap2;
        const int oscCols = 2;
        const int oscColW = (halfW - (oscCols - 1) * oscGap) / oscCols;
        for (int i = 0; i < s.hatOscCount; ++i)
        {
            const int col = i % oscCols;
            const int row = i / oscCols;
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
    const int cols = s.group == 1
                         ? ((int) s.controls.size() >= 4 ? 4 : 3)
                         : 3;
    const int gap = designtokens::knobRowGap2;
    const int rowGap = s.group == 2 ? 16 : gap;
    // Stretched AEG/FILTER cards give their extra height to the curve plot
    // instead of leaving an empty strip under the knobs.
    int curveHeight = kCurveHeight;
    if (hasCurve)
    {
        int knobArea = 0;
        if (! s.rowWeights.empty())
        {
            int controlIndex = 0;
            for (int row = 0; row < (int) s.rowWeights.size(); ++row)
            {
                const int count = (int) s.rowWeights[(size_t) row].size();
                int rowHeight = 0;
                for (int c = 0; c < count
                                && controlIndex < (int) s.controls.size();
                     ++c, ++controlIndex)
                {
                    const auto& control = s.controls[(size_t) controlIndex];
                    const int h = (control.captionlessChoice
                                   && control.isChoice)
                                      ? designtokens::choiceBoxHeight
                                      : (control.isChoice
                                             ? (designtokens::choiceLabelHeight
                                                + designtokens::choiceBoxHeight)
                                             : designtokens::rowKnobs);
                    rowHeight = jmax(rowHeight, h);
                }
                knobArea += rowHeight > 0 ? rowHeight : designtokens::rowKnobs;
                if (row > 0)
                    knobArea += rowGap;
            }
        }
        else
        {
            const int rowCount = jmax(1, ((int) s.controls.size() + cols - 1) / cols);
            knobArea = rowCount * designtokens::rowKnobs
                       + (rowCount - 1) * rowGap;
        }
        const int naturalHeight = designtokens::contentTop + kCurveHeight
                                  + kCurveGap + knobArea
                                  + designtokens::contentBottom;
        curveHeight = kCurveHeight + jmax(0, s.height - naturalHeight);
        const juce::Rectangle<int> curveBounds (
            contentX, designtokens::contentTop,
            s.width - 2 * contentX, curveHeight);
        if (s.group == 1)
            aegCurve.setBounds (curveBounds);
        else
            filterCurve.setBounds (curveBounds);
    }
    const int curveOffset = hasCurve ? curveHeight + kCurveGap : 0;

    if (! s.rowWeights.empty())
    {
        const int contentW = s.width - 2 * contentX;
        const auto controlHeight = [&] (const SlotControl& control, int row)
        {
            (void) row;
            if (control.captionlessChoice && control.isChoice)
                return designtokens::choiceBoxHeight;
            return control.isChoice
                       ? (designtokens::choiceLabelHeight
                          + designtokens::choiceBoxHeight)
                       : designtokens::rowKnobs;
        };
        int controlIndex = 0;
        int rowY = designtokens::contentTop + curveOffset;
        for (int row = 0; row < (int) s.rowWeights.size(); ++row)
        {
            const auto& weights = s.rowWeights[(size_t) row];
            const int count = (int) weights.size();
            if (count <= 0)
                continue;
            const int rowStart = controlIndex;
            int rowHeight = 0;
            for (int c = 0; c < count
                            && rowStart + c < (int) s.controls.size(); ++c)
                rowHeight = jmax (rowHeight,
                                  controlHeight (s.controls[(size_t) (rowStart + c)], row));
            if (rowHeight <= 0)
                rowHeight = designtokens::rowKnobs;
            float totalWeight = 0.0f;
            for (float weight : weights)
                totalWeight += jmax(0.01f, weight);
            const int available = contentW - (count - 1) * gap;
            const int y = rowY;
            int left = contentX;
            float cumulative = 0.0f;
            for (int col = 0; col < count && controlIndex < (int) s.controls.size(); ++col)
            {
                cumulative += jmax(0.01f, weights[(size_t) col]);
                const int sumWidths =
                    col == count - 1
                        ? available
                        : (int) std::lround((double) available
                                            * (double) cumulative
                                            / (double) totalWeight);
                const int right = contentX + sumWidths + col * gap;
                const int width = jmax(1, right - left);
                auto& control = s.controls[(size_t) controlIndex++];
                const int controlH = controlHeight (control, row);
                // Design rule: a captionless dropdown next to knobs aligns
                // vertically with the centre of the knob circle (same as
                // CLICK WAVE), not with the top of the row.
                int controlY = y;
                if (control.captionlessChoice
                    && control.isChoice
                    && rowHeight > designtokens::choiceBoxHeight)
                    controlY += (rowHeight - designtokens::knobLabelHeight
                                 - designtokens::choiceBoxHeight) / 2;
                control.comp->setBounds(left, controlY, width, controlH);
                if (s.group == 6 && lfoSyncDivisionKnob != nullptr
                    && control.paramIndex == 115 + currentVoice)
                    lfoSyncDivisionKnob->setBounds(control.comp->getBounds());
                left = right + gap;
            }
            rowY += rowHeight + rowGap;
        }
        return;
    }

    const int colW = (designtokens::columnWidth
                      - 2 * designtokens::sectionInsetX
                      - (cols - 1) * gap) / cols;

    for (int i = 0; i < (int) s.controls.size(); ++i)
    {
        const int col = i % cols;
        const int row = i / cols;
        const int x = contentX + col * (colW + gap);
        const int y = designtokens::contentTop + curveOffset
                      + row * (designtokens::rowKnobs + rowGap);
        const auto& control = s.controls[(size_t) i];
        const bool centredCombo = control.captionlessChoice
                                  && control.isChoice;
        const int h = centredCombo
                          ? designtokens::choiceBoxHeight
                          : (control.isChoice ? 46 : designtokens::rowKnobs);
        // Centre the captionless combo on the knob circle (the rotary cell
        // reserves knobLabelHeight at the bottom for its caption).
        const int controlY = centredCombo
                                 ? y + (designtokens::rowKnobs
                                        - designtokens::knobLabelHeight
                                        - designtokens::choiceBoxHeight) / 2
                                 : y;
        control.comp->setBounds(x, controlY, colW, h);
    }
}
