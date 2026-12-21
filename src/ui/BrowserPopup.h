#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include <algorithm>
#include <functional>
#include <utility>
#include <vector>

#include "UiTheme.h"
#include "PluginLookAndFeel.h"
#include "DesignTokens.h"
#include "UiFont.h"
#include "ui/ExplanationTooltip.h"
#include "ui/UiInteraction.h"

// Theme-aware replacement for the native juce::PopupMenu preset dropdown.
//
// The popup is a two-column flyout: the left column lists every folder (plus
// entries that live directly in the bank root), the right column shows the
// contents of the folder selected on the left. The full folder structure stays
// visible on the left; the right side "opens" just the selected folder.
//
// The popup is a full-editor overlay so clicks outside the panel, Escape and a
// second click on the combo all dismiss it. Colours are read from the global
// polytheme palette at paint time, so a theme switch is picked up by a repaint.
namespace polyui
{
using namespace polytheme;

// One browser row. The tree is shared by the preset and filter menus; id is
// the flat preset index or the filter-type parameter index, name the text.
struct BrowserEntry
{
    juce::String folder;      // relative folder key; empty at root
    juce::String name;        // display name
    juce::String description; // optional second line (model menu)
    int id = -1;              // flat preset index / filter-type index
    // Draws a subtle top divider above this row. Used by the model menu to
    // separate the original standard models from later additions.
    bool dividerBefore = false;
    // Optional section title drawn in its own compact row below the divider
    // (for example "PLAITS V1.2"). When empty, the divider is drawn directly
    // above this entry without an extra heading row.
    juce::String sectionTitle;
};

struct BrowserFolderNode
{
    juce::String name;
    juce::String key;
    std::vector<BrowserFolderNode> folders;
    std::vector<BrowserEntry> entries;

    bool isEmpty() const
    {
        return entries.empty() && folders.empty();
    }

    BrowserFolderNode& getOrCreateFolder(const juce::String& folderName,
                                        const juce::String& folderKey)
    {
        for (auto& folder : folders)
            if (folder.key == folderKey)
                return folder;

        folders.push_back({});
        auto& created = folders.back();
        created.name = folderName;
        created.key = folderKey;
        return created;
    }
};

// Mirrors MacroSixEditor::collectPresetFiles(): the flat order (folders first,
// files alphabetical, root Init pinned to the top) becomes the tree order, so
// the popup and the prev/next buttons stay in sync via BrowserEntry::id.
inline BrowserFolderNode buildPresetTree(const std::vector<juce::File>& files,
                                        const juce::File& root)
{
    BrowserFolderNode tree;

    for (int i = 0; i < (int) files.size(); ++i)
    {
        const auto& file = files[(size_t) i];
        auto relative = file.isAChildOf(root)
                            ? file.getRelativePathFrom(root)
                            : file.getFileName();
        relative = relative.replaceCharacter('\\', '/');

        auto parts = juce::StringArray::fromTokens(relative, "/", "");
        parts.removeEmptyStrings();

        if (parts.isEmpty())
            continue;

        auto* node = &tree;
        juce::String folderKey;

        for (int part = 0; part < parts.size() - 1; ++part)
        {
            folderKey = folderKey.isEmpty() ? parts[part]
                                            : folderKey + "/" + parts[part];
            node = &node->getOrCreateFolder(parts[part], folderKey);
        }

        BrowserEntry entry;
        entry.folder = node->key;
        entry.name = file.getFileNameWithoutExtension();
        entry.id = i;
        node->entries.push_back(std::move(entry));
    }

    return tree;
}

// Filter-type menu: the same two-column browser. Only families with several
// filter variants get a folder; single filters stay as root entries. Root
// entries, folder entries and folders are sorted alphabetically.
// ids are indices into the filterType choice parameter.
inline BrowserFolderNode buildFilterTree(const juce::StringArray& filterNames)
{
    BrowserFolderNode tree;

    auto addEntry = [&filterNames] (BrowserFolderNode& node, int id)
    {
        if (! juce::isPositiveAndBelow(id, filterNames.size()))
            return;

        BrowserEntry entry;
        entry.folder = node.key;
        entry.name = filterNames[id];
        entry.id = id;
        node.entries.push_back(std::move(entry));
    };

    // Single filter types: no folder, shown directly in the left column.
    for (int id : { 1, 4, 9 })
        addEntry(tree, id);

    struct Group
    {
        const char* key;
        const char* label;
        std::initializer_list<int> ids;
    };

    const Group groups[] = {
        { "k35", "K35", { 0, 5 } },
        { "obxd", "OB-Xd", { 2, 3, 6, 7, 8 } },
        { "cascade", "Cascade 24 dB", { 10, 11, 12, 13, 14, 15 } },
    };

    for (const auto& group : groups)
    {
        auto& folder = tree.getOrCreateFolder(group.label, group.key);

        for (int id : group.ids)
            addEntry(folder, id);
    }

    const auto byName = [] (const BrowserEntry& a, const BrowserEntry& b)
    {
        return a.name.compareIgnoreCase(b.name) < 0;
    };

    std::sort(tree.entries.begin(), tree.entries.end(), byName);

    for (auto& folder : tree.folders)
        std::sort(folder.entries.begin(), folder.entries.end(), byName);

    std::sort(tree.folders.begin(), tree.folders.end(),
              [] (const BrowserFolderNode& a, const BrowserFolderNode& b)
              {
                  return a.name.compareIgnoreCase(b.name) < 0;
              });

    return tree;
}

inline bool findFolderKeyForId(const BrowserFolderNode& node, int id,
                                     juce::String& folderKey)
{
    for (const auto& entry : node.entries)
        if (entry.id == id)
        {
            folderKey = entry.folder;
            return true;
        }

    for (const auto& folder : node.folders)
        if (findFolderKeyForId(folder, id, folderKey))
            return true;

    return false;
}

inline const BrowserFolderNode* findFolderByKey(const BrowserFolderNode& node,
                                               const juce::String& key)
{
    if (node.key == key)
        return &node;

    for (const auto& folder : node.folders)
        if (auto* found = findFolderByKey(folder, key))
            return found;

    return nullptr;
}

// Square scrollbar in the theme's contrast ink (JUCE's default is a rounded
// grey pill, which reads as a foreign OS widget next to the square UI). Both
// track and thumb are clearly visible in dark and light themes.
class PresetPopupScrollLookAndFeel : public juce::LookAndFeel_V4
{
public:
    void drawScrollbar(juce::Graphics& g, juce::ScrollBar&, int x, int y,
                       int width, int height, bool isScrollbarVertical,
                       int thumbStartPosition, int thumbSize, bool isMouseOver,
                       bool isMouseDown) override
    {
if (editorUsesNewTheme()) {
        // V05 scrollbar: 4 px capsule track in the contrast colour of the
        // list surface and labelGray thumb, at least 18 px long.
        constexpr float trackThickness = 4.0f;
        const float length = isScrollbarVertical ? (float) height : (float) width;
        const float trackSpan = juce::jmax(0.0f, length - 8.0f);

        if (trackSpan <= 0.0f)
            return;

        const float thumbSpan = juce::jlimit(18.0f, trackSpan,
                                             (float) juce::jmax(18, thumbSize));
        const float maxStart = juce::jmax(1.0f, length - (float) thumbSize);
        const float proportion =
            maxStart > 0.0f ? juce::jlimit(0.0f, 1.0f,
                                           (float) thumbStartPosition / maxStart)
                            : 0.0f;
        const float thumbStart = 4.0f + proportion * (trackSpan - thumbSpan);

        if (isScrollbarVertical)
        {
            const auto track = juce::Rectangle<float>(
                (float) x + ((float) width - trackThickness) * 0.5f,
                (float) y + 4.0f, trackThickness, trackSpan);
            const auto thumb = juce::Rectangle<float>(
                track.getX(), (float) y + thumbStart, trackThickness, thumbSpan);

            g.setColour(klangtheme::overlayScrollTrack());
            g.fillRoundedRectangle(track, trackThickness * 0.5f);
            g.setColour(klangtheme::color::text::labelGray);
            g.fillRoundedRectangle(thumb, trackThickness * 0.5f);
        }
        else
        {
            const auto track = juce::Rectangle<float>(
                (float) x + 4.0f, (float) y + ((float) height - trackThickness) * 0.5f,
                trackSpan, trackThickness);
            const auto thumb = juce::Rectangle<float>(
                (float) x + thumbStart, track.getY(), thumbSpan, trackThickness);

            g.setColour(klangtheme::overlayScrollTrack());
            g.fillRoundedRectangle(track, trackThickness * 0.5f);
            g.setColour(klangtheme::color::text::labelGray);
            g.fillRoundedRectangle(thumb, trackThickness * 0.5f);
        }
} else {
        g.setColour(polytheme::roles::scrollTrack());
        g.fillRect(x, y, width, height);

        auto thumb = isScrollbarVertical
                         ? juce::Rectangle<int>(x + 2, y + thumbStartPosition,
                                                juce::jmax(2, width - 4), thumbSize)
                         : juce::Rectangle<int>(x + thumbStartPosition, y + 2,
                                                thumbSize, juce::jmax(2, height - 4));

        g.setColour(polytheme::roles::scrollThumb(isMouseOver, isMouseDown));
        g.fillRect(thumb);
}
    }
};

class BrowserPopup : public juce::Component, private juce::Timer
{
public:
    BrowserPopup()
    {
        setWantsKeyboardFocus(true);
        addAndMakeVisible(explanationCard);
        explanationCard.setVisible(false);

        for (auto* viewport : { &leftViewport, &rightViewport })
        {
            viewport->setScrollBarsShown(true, false, true, false);
            viewport->setLookAndFeel(&scrollLookAndFeel);
            viewport->getVerticalScrollBar().setLookAndFeel(&scrollLookAndFeel);
        }

        leftViewport.setViewedComponent(&leftList, false);
        rightViewport.setViewedComponent(&rightList, false);
        addAndMakeVisible(leftViewport);
        addAndMakeVisible(rightViewport);
    }

    ~BrowserPopup() override
    {
        for (auto* viewport : { &leftViewport, &rightViewport })
        {
            viewport->getVerticalScrollBar().setLookAndFeel(nullptr);
            viewport->setLookAndFeel(nullptr);
        }
    }

    std::function<void(int)> onEntryChosen;
    // Right-click on an entry or folder (preset browser). The browser stays
    // open; the click position is in screen coordinates.
    std::function<void(int, juce::Point<int>)> onEntryContextMenu;
    std::function<void(const juce::String&, juce::Point<int>)> onFolderContextMenu;
    std::function<void()> onClosed;

    // Mode-B explanation card (§14.6): description-only card beside the
    // highlighted/hovered entry. Text source is the entry's description,
    // unless onEntryExplanation is set and returns a text for the entry.
    // Empty text shows no card. Gated by the GUI option (default on).
    bool explanationTipsEnabled = true;
    std::function<juce::String(const BrowserEntry&)> onEntryExplanation;
    // Design-space width of the section column this menu was opened from;
    // caps the card width (0 = absolute explanationCardW cap only). The
    // card itself shrink-wraps its text below that cap.
    int explanationSectionWidth = 0;

    void setExplanationTipsEnabled(bool enabled)
    {
        explanationTipsEnabled = enabled;

        if (! enabled)
            hideExplanationCard();
        else
            updateExplanationCard();
    }

    // Dropdown lists do not repeat a heading for the list: the combo above
    // already names the context. Keep the option for overlays that need it.
    bool showHeader = false;
    juce::String leftHeaderTitle { "PRESETS" };
    juce::String emptyEntryText { "No presets" };
    juce::String emptyFolderText { "Empty folder" };
    juce::String noFolderText { "Empty folder" };
    bool openFirstFolderIfUnselected { true };
    // Preset browser: show the folder tree above the root-level presets so
    // folders come first, followed by Init and the remaining root presets.
    bool foldersBeforeRootEntries { false };

    void setRowHeightOverride(int height) { rowHeightOverride = height; }
    void setMinimumPanelWidth(int width) { minPanelWidthOverride = width; }
    void setRowFontSizes(float rowSize, float descriptionSize)
    {
        rowFontSizeOverride = rowSize;
        descriptionFontSizeOverride = descriptionSize;
    }

    // Opens the flyout with a fresh tree. anchorInParent is the target combo's
    // bounds in this overlay's coordinate space. The selected item's folder is
    // shown on the right, the item is marked and scrolled into view.
    void open(BrowserFolderNode tree, int selectedIdIn,
              juce::Rectangle<int> anchorInParent)
    {
        root = std::move(tree);
        anchorRect = anchorInParent;
        selectedId = selectedIdIn;
        selectedFolder = nullptr;
        submenuHoverActive = false;
        contextMenuActive = false;
        closeOnPointerLeave = false;
        ++hoverCollapseGeneration;
        ++contextLeaveGeneration;
        leftHover = -1;
        rightHover = -1;
        leftHighlight = -1;
        rightHighlight = -1;

        uiScale = juce::jlimit(0.75f, 2.5f, (float) anchorRect.getHeight() / 28.0f);
        rowHeight = rowHeightOverride > 0
                        ? scaled (rowHeightOverride)
                        : juce::jmax(18, scaled(designtokens::presetPopup::rowH));
        headerHeight = showHeader
                           ? scaled(designtokens::presetPopup::headerH)
                           : 0;

        for (auto* viewport : { &leftViewport, &rightViewport })
            viewport->setScrollBarThickness(juce::jmax(8, scaled(10)));

        rebuildLeftRows();

        // Select the folder that holds the current preset. Root entries have no
        // folder; in that case show the first folder so the right pane is not
        // blank (the current root preset is still marked on the left).
        juce::String folderKey;
        if (selectedId >= 0)
            findFolderKeyForId(root, selectedId, folderKey);

        selectedEntryFolderKey = folderKey;

        const BrowserFolderNode* folder =
            folderKey.isNotEmpty() ? findFolderByKey(root, folderKey) : nullptr;

        if (folder == nullptr && openFirstFolderIfUnselected
            && ! root.folders.empty())
            folder = &root.folders.front();

        selectedFolder = folder;
        rebuildRightRows();

        rightHighlight = rightRowForId(selectedId);

        const bool presetInRightPane =
            rightHighlight >= 0
            && rightRows[(size_t) rightHighlight].entry != nullptr
            && rightRows[(size_t) rightHighlight].entry->id == selectedId;

        if (rightHighlight < 0 && ! rightRows.empty())
            rightHighlight = firstSelectableRow(1);

        leftHighlight = folder != nullptr ? leftRowForFolderKey(folder->key)
                                          : leftRowForId(selectedId);

        if (leftHighlight < 0 && ! leftRows.empty())
            leftHighlight = firstSelectableRow(0);

        activeColumn = presetInRightPane ? 1 : 0;

        // Geometry (position, size, width) is fixed when the popup opens, so
        // opening a folder/submenu only changes the lists and scrollbars, not
        // the panel itself. The panel prefers opening below the combo and is
        // capped to the space below it, so long lists scroll instead of
        // flipping above the dropdown.
        computePanelRect();

        setVisible(true);
        toFront(true);
        layout();

        leftViewport.setViewPosition(0, 0);
        rightViewport.setViewPosition(0, 0);
        scrollRowIntoView(0, leftHighlight, false);

        if (presetInRightPane)
            scrollRowIntoView(1, rightHighlight, true);

        grabKeyboardFocus();
        updateExplanationCard();
        // Scrollbar drags move rows without passing through the highlight
        // setters; poll while open so the card stays on its row.
        startTimerHz(30);
    }

    void close()
    {
        if (! isVisible())
            return;

        stopTimer();
        hideExplanationCard();
        setVisible(false);
        leftHover = -1;
        rightHover = -1;
        submenuHoverActive = false;
        contextMenuActive = false;
        closeOnPointerLeave = false;
        ++hoverCollapseGeneration;
        ++contextLeaveGeneration;
        leftHighlight = -1;
        rightHighlight = -1;

        if (onClosed != nullptr)
            onClosed();
    }

    // While a context menu is shown on top of the browser, keep the browser
    // (including a hover-opened right column) open. After the context menu
    // closes, the browser closes once the pointer leaves the whole panel.
    void setContextMenuActive(bool active)
    {
        if (contextMenuActive == active)
            return;

        contextMenuActive = active;
        ++hoverCollapseGeneration;

        if (active)
        {
            closeOnPointerLeave = true;
            ++contextLeaveGeneration;
            hideExplanationCard();
            return;
        }

        scheduleContextCloseCheck();
        updateExplanationCard();
    }

    // The popup reads polytheme colours while painting, so the editor only
    // needs to trigger a repaint when the theme changes.
    void applyTheme()
    {
        leftList.repaint();
        rightList.repaint();
        explanationCard.repaint();
        repaint();
        updateExplanationCard();
    }

    void paint(juce::Graphics& g) override
    {
        if (mainRect.isEmpty())
            return;

        const bool subVisible = selectedFolder != nullptr && ! subRect.isEmpty();

if (editorUsesNewTheme() && ! klangtheme::lightSurface())
        {
            // Dark: a subtle dimmer behind a long popup keeps the hierarchy
            // readable without hiding the controls underneath.
            const int longH = scaled((float) klangtheme::dropdown::longMenuHeight);
            const bool longMenu = mainRect.getHeight() >= longH
                                  || (subVisible && subRect.getHeight() >= longH);

            if (longMenu)
            {
                g.setColour(juce::Colours::black.withAlpha(
                    klangtheme::dropdown::longMenuScrimAlpha));
                g.fillAll();
            }
        }

        auto paintBox = [this, &g](const juce::Rectangle<int>& box)
        {
if (editorUsesNewTheme()) {
            // V05 dropdown list. Cream: light sheet (#F6F4EF) floating with a
            // broad soft shadow and 1 px ink contour. Dark: overlay #1A1E21
            // (a tick above panelSurface) with a fine hairline and a deep,
            // tight contact shadow. Mid-Dark: overlay sheet with an
            // intermediate shadow.
            const auto rf = box.toFloat();
            const juce::DropShadow shadow(
                klangtheme::overlayShadowColour(),
                juce::jmax(2, juce::roundToInt(
                                  klangtheme::overlayShadowRadius() * uiScale)),
                { juce::roundToInt(
                      klangtheme::overlayShadowOffsetX() * uiScale),
                  juce::roundToInt(
                      klangtheme::overlayShadowOffsetY() * uiScale) });

            juce::Path shadowPath;
            shadowPath.addRoundedRectangle(rf, klangtheme::geometry::radiusControl);
            shadow.drawForPath(g, shadowPath);

            g.setColour(klangtheme::overlayFill());
            g.fillRoundedRectangle(rf, klangtheme::geometry::radiusControl);
            g.setColour(klangtheme::overlayOutline());
            g.drawRoundedRectangle(rf.reduced(0.5f),
                                   klangtheme::geometry::radiusControl,
                                   klangtheme::geometry::strokeHairline);
} else {
            // Soft shadow only below the box: no extra dark fringe on the
            // right/top edges of the first row.
            g.setColour(polytheme::roles::shadow());
            g.fillRect(box.translated(0, scaled(2)));
            g.setColour(background);
            g.fillRect(box);
            g.setColour(outline);
            g.drawRect(box, 1);
}
        };

        // The main list keeps its own box; an open submenu is a second box of
        // equal width to its right that can grow taller on its own. The area
        // below the main list (next to a taller submenu) stays transparent.
        paintBox(mainRect);

        if (subVisible)
            paintBox(subRect);

        if (showHeader && headerHeight > 0)
        {
            const auto inner = mainRect.reduced(1).withTrimmedTop(scaled(2));
            const int headerBottom = inner.getY() + headerHeight;

if (editorUsesNewTheme()) {
            g.setColour(klangtheme::color::border::hairline);
} else {
            g.setColour(outline);
}
            g.fillRect(inner.getX(), headerBottom,
                       inner.getWidth() + (subVisible ? subRect.getWidth() - 1 : 0), 1);

            g.setFont(headerFont());
if (editorUsesNewTheme()) {
            g.setColour(klangtheme::color::text::primaryWhite);
} else {
            g.setColour(dimText);
}
            g.drawText(leftHeaderTitle, leftHeaderBounds().reduced(scaled(10), 0),
                       juce::Justification::centredLeft, true);

            if (subVisible)
            {
if (editorUsesNewTheme()) {
                g.setColour(klangtheme::color::text::primaryWhite);
} else {
                g.setColour(accent);
}
                g.drawText(selectedFolder->name,
                           rightHeaderBounds().reduced(scaled(10), 0),
                           juce::Justification::centredLeft, true);
            }
        }
    }

    void resized() override
    {
        layout();
    }

    bool containsMenuPoint(const juce::Point<int>& point) const
    {
        if (mainRect.contains(point))
            return true;

        return selectedFolder != nullptr && subRect.contains(point);
    }

    void mouseDown(const juce::MouseEvent& e) override
    {
        if (! containsMenuPoint(e.getPosition()))
            close();
    }

    void mouseWheelMove(const juce::MouseEvent& e,
                        const juce::MouseWheelDetails& wheel) override
    {
        if (wheel.deltaY == 0.0f)
            return;

        const int column = (selectedFolder != nullptr && rightViewport.isVisible()
                            && rightViewport.getBounds().contains(e.getPosition()))
                               ? 1
                               : 0;
        scrollByPixels(
            column,
            -wheel.deltaY * (float) juce::jmax(18, rowHeight) * 6.0f);
    }

    void mouseMove(const juce::MouseEvent& e) override
    {
        if (! contextMenuActive && closeOnPointerLeave)
        {
            if (! containsMenuPoint(e.getPosition()))
            {
                scheduleContextCloseCheck();
                return;
            }

            ++contextLeaveGeneration;
        }

        if (selectedFolder == nullptr)
            return;

        const auto rightArea = rightViewport.getBounds()
                                   .getUnion(rightHeaderBounds());

        if (rightArea.contains(e.getPosition()))
            ++hoverCollapseGeneration;
        else
            scheduleHoverCollapse();
    }

    void mouseExit(const juce::MouseEvent&) override
    {
        if (contextMenuActive)
            return;

        if (closeOnPointerLeave)
        {
            scheduleContextCloseCheck();
            return;
        }

        scheduleHoverCollapse();
    }

    bool keyPressed(const juce::KeyPress& key) override
    {
        if (key == juce::KeyPress::escapeKey)
        {
            close();
            return true;
        }

        if (key == juce::KeyPress::upKey)
        {
            moveHighlight(activeColumn, -1);
            return true;
        }

        if (key == juce::KeyPress::downKey)
        {
            moveHighlight(activeColumn, 1);
            return true;
        }

        if (key == juce::KeyPress::homeKey)
        {
            setHighlight(activeColumn, firstSelectableRow(activeColumn), true);
            return true;
        }

        if (key == juce::KeyPress::endKey)
        {
            setHighlight(activeColumn, lastSelectableRow(activeColumn), true);
            return true;
        }

        if (key == juce::KeyPress::returnKey)
        {
            activateHighlighted();
            return true;
        }

        if (key == juce::KeyPress::leftKey)
        {
            focusLeftColumn();
            return true;
        }

        if (key == juce::KeyPress::rightKey)
        {
            openHighlightedFolder();
            return true;
        }

        return false;
    }

private:
    struct Row
    {
        bool isFolder = false;
        bool isSection = false;
        const BrowserFolderNode* folder = nullptr;
        const BrowserEntry* entry = nullptr;
        juce::String sectionTitle;
        int depth = 0;
    };

    // Row list inside one column viewport. It only paints and reports clicks;
    // selection, folder state and scrolling live in BrowserPopup.
    class ColumnList : public juce::Component
    {
    public:
        ColumnList(BrowserPopup& ownerIn, int columnIn)
            : owner(ownerIn), column(columnIn)
        {
            polyui::interaction::declare(
                *this, polyui::interaction::Cursor::Hand,
                polyui::interaction::Hover::List);
        }

        void paint(juce::Graphics& g) override { owner.paintColumn(g, column); }

        void mouseMove(const juce::MouseEvent& e) override
        {
            if (owner.contextMenuActive)
                return;

            owner.setHoverRow(column, owner.rowIndexAt(column, e.y));
        }

        void mouseExit(const juce::MouseEvent&) override
        {
            if (owner.contextMenuActive)
                return;

            owner.setHoverRow(column, -1);

            if (owner.closeOnPointerLeave)
                owner.scheduleContextCloseCheck();
        }

        void mouseDown(const juce::MouseEvent& e) override
        {
            if (e.mods.isPopupMenu())
            {
                // Right-click must not activate/load the entry.
                owner.handleRowContextClick(column, owner.rowIndexAt(column, e.y),
                                            e.getScreenPosition());
                return;
            }

            owner.handleRowClick(column, owner.rowIndexAt(column, e.y));
        }

        void mouseWheelMove(const juce::MouseEvent&,
                            const juce::MouseWheelDetails& wheel) override
        {
            if (wheel.deltaY == 0.0f)
                return;

            owner.scrollByPixels(
                column,
                -wheel.deltaY * (float) juce::jmax(18, owner.rowHeight) * 6.0f);
        }

    private:
        BrowserPopup& owner;
        int column = 0;
    };

    int scaled(float value) const
    {
        return juce::jmax(1, juce::roundToInt(value * uiScale));
    }

    juce::Font rowFont(bool bold) const
    {
        const float size = rowFontSizeOverride > 0.0f
                               ? rowFontSizeOverride
                               : designtokens::typography::popupRow;
        return juce::Font(klangfont::options(
            size * uiScale, bold ? juce::Font::bold : juce::Font::plain));
    }

    // Group headings inside dropdowns (for example the OSC model families).
    // Clearly larger than the row/description text in the V05 look.
    juce::Font sectionTitleFont() const
    {
        if (editorUsesNewTheme())
            return juce::Font(klangfont::options(
                designtokens::typography::popupSection * uiScale,
                juce::Font::bold)
                .withKerningFactor(
                    klangtheme::typography::trackingSectionTitle));

        return rowFont(true);
    }

    // The description line below a row title uses the same font size as the
    // title itself, just not bold (and dimmer, see descriptionColour()).
    // Only an explicit override may make it smaller.
    juce::Font descriptionFont() const
    {
        const float size = descriptionFontSizeOverride > 0.0f
                               ? descriptionFontSizeOverride
                               : (rowFontSizeOverride > 0.0f
                                      ? rowFontSizeOverride
                                      : designtokens::typography::popupRow);
        return juce::Font(klangfont::options(
            size * uiScale, juce::Font::plain));
    }

    // Width a single row label needs (indentation + text + trailing
    // chevron/tick room) so menu widths follow the real text.
    int measureLabelWidth(const juce::String& label, int indent) const
    {
        if (label.isEmpty())
            return 0;

        const int textWidth = juce::roundToInt(
            juce::GlyphArrangement::getStringWidth(rowFont(false), label));
        return indent + textWidth + scaled(26);
    }

    int measureRowsWidth(const std::vector<Row>& rows) const
    {
        int widest = 0;

        for (const auto& row : rows)
        {
            const int indent = scaled(10) + row.depth * scaled(14);

            if (row.isSection)
            {
                const int textWidth = juce::roundToInt(
                    juce::GlyphArrangement::getStringWidth(
                        sectionTitleFont(), row.sectionTitle));
                widest = juce::jmax(
                    widest, indent + textWidth + scaled(26));
            }
            else if (row.isFolder && row.folder != nullptr)
            {
                widest = juce::jmax(
                    widest, measureLabelWidth(row.folder->name, indent));
            }
            else if (row.entry != nullptr)
            {
                widest = juce::jmax(
                    widest, measureLabelWidth(row.entry->name, indent));

                if (row.entry->description.isNotEmpty())
                {
                    const int descriptionWidth = juce::roundToInt(
                        juce::GlyphArrangement::getStringWidth(
                            descriptionFont(), row.entry->description));
                    widest = juce::jmax(widest, indent + descriptionWidth
                                                    + scaled(26));
                }
            }
        }

        return widest;
    }

    // Widest label that can appear in the right column for any folder of the
    // tree. The right column width is reserved from the start (even when the
    // current selection has no open folder), so opening any submenu never
    // changes the left list width or shifts the panel.
    int measureTreeRightWidth(const BrowserFolderNode& node) const
    {
        int widest = 0;
        const int indent = scaled(10);

        for (const auto& entry : node.entries)
            widest = juce::jmax(widest,
                                measureLabelWidth(entry.name, indent));

        for (const auto& folder : node.folders)
        {
            widest = juce::jmax(widest,
                                measureLabelWidth(folder.name, indent));
            widest = juce::jmax(widest, measureTreeRightWidth(folder));
        }

        return widest;
    }

    juce::Colour descriptionColour() const
    {
        // Dark themes get a dimmer second line; Atari is already light-on-dark
        // ink and keeps the normal dim colour.
        return polytheme::atariLook ? dimText : dimText.darker(0.3f);
    }

    juce::Font headerFont() const
    {
        return juce::Font(klangfont::options(
            designtokens::typography::popupHeader * uiScale,
            juce::Font::bold));
    }

    // --- Row model ---------------------------------------------------------

    std::vector<Row>& rowsFor(int column)
    {
        return column == 0 ? leftRows : rightRows;
    }

    const std::vector<Row>& rowsFor(int column) const
    {
        return column == 0 ? leftRows : rightRows;
    }

    int& highlightFor(int column)
    {
        return column == 0 ? leftHighlight : rightHighlight;
    }

    int& hoverFor(int column)
    {
        return column == 0 ? leftHover : rightHover;
    }

    juce::Viewport& viewportFor(int column)
    {
        return column == 0 ? leftViewport : rightViewport;
    }

    ColumnList& listFor(int column)
    {
        return column == 0 ? leftList : rightList;
    }

    const ColumnList& listFor(int column) const
    {
        return column == 0 ? leftList : rightList;
    }

    juce::Rectangle<int> leftHeaderBounds() const
    {
        return { leftViewport.getX(), leftViewport.getY() - headerHeight,
                 leftViewport.getWidth(), headerHeight };
    }

    juce::Rectangle<int> rightHeaderBounds() const
    {
        return { rightViewport.getX(), rightViewport.getY() - headerHeight,
                 rightViewport.getWidth(), headerHeight };
    }

    void appendEntryRows(std::vector<Row>& rows,
                         const std::vector<BrowserEntry>& entries)
    {
        for (const auto& entry : entries)
        {
            if (entry.dividerBefore && entry.sectionTitle.isNotEmpty())
            {
                Row section;
                section.isSection = true;
                section.sectionTitle = entry.sectionTitle;
                rows.push_back(section);
            }

            Row row;
            row.entry = &entry;
            rows.push_back(row);
        }
    }

    void rebuildLeftRows()
    {
        leftRows.clear();

        const auto appendRootEntries = [this]
        {
            appendEntryRows(leftRows, root.entries);
        };

        if (foldersBeforeRootEntries)
        {
            // Presets: folders first (indented tree), then the root presets
            // starting with Init.
            appendFolderRows(root, 0);
            appendRootEntries();
        }
        else
        {
            // Other menus keep root entries first (Init), then the folder
            // tree.
            appendRootEntries();
            appendFolderRows(root, 0);
        }
    }

    void appendFolderRows(const BrowserFolderNode& node, int depth)
    {
        for (const auto& folder : node.folders)
        {
            Row row;
            row.isFolder = true;
            row.folder = &folder;
            row.depth = depth;
            leftRows.push_back(row);

            // Nested folders stay visible; the flyout never hides structure.
            appendFolderRows(folder, depth + 1);
        }
    }

    void rebuildRightRows()
    {
        rightRows.clear();

        if (selectedFolder == nullptr)
            return;

        // Presets of the selected folder first, then its subfolders as rows.
        // The latter can be opened in place once nested folders appear.
        appendEntryRows(rightRows, selectedFolder->entries);

        for (const auto& folder : selectedFolder->folders)
        {
            Row row;
            row.isFolder = true;
            row.folder = &folder;
            rightRows.push_back(row);
        }
    }

    int leftRowForFolderKey(const juce::String& key) const
    {
        for (int i = 0; i < (int) leftRows.size(); ++i)
            if (leftRows[(size_t) i].folder != nullptr
                && leftRows[(size_t) i].folder->key == key)
                return i;

        return -1;
    }

    int leftRowForId(int id) const
    {
        for (int i = 0; i < (int) leftRows.size(); ++i)
            if (leftRows[(size_t) i].entry != nullptr
                && leftRows[(size_t) i].entry->id == id)
                return i;

        return -1;
    }

    int rightRowForId(int id) const
    {
        for (int i = 0; i < (int) rightRows.size(); ++i)
            if (rightRows[(size_t) i].entry != nullptr
                && rightRows[(size_t) i].entry->id == id)
                return i;

        return -1;
    }

    // --- Interaction -------------------------------------------------------

    // Shows the contents of a folder on the right. The folder row stays
    // selected in the left column, whether the folder was clicked there or a
    // subfolder row on the right.
    void selectFolder(const BrowserFolderNode* folder, bool focusRight)
    {
        if (folder == nullptr || folder == selectedFolder)
        {
            if (folder != nullptr && focusRight && ! rightRows.empty())
                activeColumn = 1;

            return;
        }

        selectedFolder = folder;
        rebuildRightRows();

        leftHighlight = leftRowForFolderKey(folder->key);
        rightHighlight = rightRowForId(selectedId);

        if (rightHighlight < 0 && ! rightRows.empty())
            rightHighlight = firstSelectableRow(1);

        activeColumn = focusRight && ! rightRows.empty() ? 1 : 0;

        layout();

        rightViewport.setViewPosition(0, 0);

        // Only centre the current preset when it actually lives in this folder;
        // otherwise start at the top of the new list.
        const bool currentInFolder =
            rightHighlight >= 0
            && rightRows[(size_t) rightHighlight].entry != nullptr
            && rightRows[(size_t) rightHighlight].entry->id == selectedId;

        if (currentInFolder)
            scrollRowIntoView(1, rightHighlight, true);

        scrollRowIntoView(0, leftHighlight, false);
        leftList.repaint();
        rightList.repaint();
        repaint();
    }

    void handleRowContextClick(int column, int rowIndex,
                               juce::Point<int> screenPosition)
    {
        if (! juce::isPositiveAndBelow(rowIndex, (int) rowsFor(column).size()))
            return;

        const auto& row = rowsFor(column)[(size_t) rowIndex];

        if (row.isSection)
            return;

        auto markContextRow = [this, column, rowIndex]
        {
            // Keep the right-clicked row visibly selected and hovered while the
            // context menu is open, even when the mouse moves onto the menu.
            activeColumn = column;
            highlightFor(column) = rowIndex;
            hoverFor(column) = rowIndex;
            leftList.repaint();
            rightList.repaint();
        };

        if (row.isFolder)
        {
            if (row.folder != nullptr && onFolderContextMenu != nullptr)
            {
                markContextRow();
                onFolderContextMenu(row.folder->key, screenPosition);
            }

            return;
        }

        if (row.entry == nullptr || onEntryContextMenu == nullptr)
            return;

        const int entryId = row.entry->id;

        // Keep the browser open beneath the context menu; the editor tells us
        // when the menu closed so the pointer-leave check can resume.
        markContextRow();
        onEntryContextMenu(entryId, screenPosition);
    }

    void handleRowClick(int column, int rowIndex)
    {
        if (! juce::isPositiveAndBelow(rowIndex, (int) rowsFor(column).size()))
            return;

        const auto& row = rowsFor(column)[(size_t) rowIndex];

        if (row.isSection)
            return;

        grabKeyboardFocus();
        activeColumn = column;
        highlightFor(column) = rowIndex;
        submenuHoverActive = false;
        ++hoverCollapseGeneration;

        if (row.isFolder)
            selectFolder(row.folder, column == 1);
        else
            activateEntry(row.entry);
    }

    void activateEntry(const BrowserEntry* entry)
    {
        if (entry == nullptr)
            return;

        const int chosenId = entry->id;
        close();

        if (onEntryChosen != nullptr)
            onEntryChosen(chosenId);
    }

    void activateHighlighted()
    {
        const auto column = activeColumn;
        const int rowIndex = highlightFor(column);

        if (! juce::isPositiveAndBelow(rowIndex, (int) rowsFor(column).size()))
            return;

        const auto row = rowsFor(column)[(size_t) rowIndex];
        submenuHoverActive = false;
        ++hoverCollapseGeneration;

        if (row.isFolder)
            selectFolder(row.folder, column == 1);
        else
            activateEntry(row.entry);
    }

    // Left: back to the folder list, highlight the active folder.
    void focusLeftColumn()
    {
        if (activeColumn == 0)
            return;

        activeColumn = 0;

        if (selectedFolder != nullptr)
        {
            const int index = leftRowForFolderKey(selectedFolder->key);

            if (index >= 0)
            {
                leftHighlight = index;
                scrollRowIntoView(0, index, false);
            }
        }

        leftList.repaint();
        rightList.repaint();
    }

    // Right: open the highlighted folder in the right column.
    void openHighlightedFolder()
    {
        const auto column = activeColumn;
        const int rowIndex = highlightFor(column);
        const auto& rows = rowsFor(column);

        if (! juce::isPositiveAndBelow(rowIndex, (int) rows.size()))
            return;

        const auto& row = rows[(size_t) rowIndex];

        if (row.isFolder)
            selectFolder(row.folder, true);
    }

    void moveHighlight(int column, int delta)
    {
        auto& rows = rowsFor(column);

        if (rows.empty())
            return;

        activeColumn = column;
        const int current = highlightFor(column);
        int next = current;

        if (current < 0)
        {
            next = delta > 0 ? firstSelectableRow(column)
                             : lastSelectableRow(column);
        }
        else
        {
            do
            {
                next += delta;
            } while (juce::isPositiveAndBelow(next, (int) rows.size())
                     && rows[(size_t) next].isSection);

            if (! juce::isPositiveAndBelow(next, (int) rows.size()))
                next = current;
        }

        if (next >= 0)
            setHighlight(column, next, true);
    }

    void setHighlight(int column, int rowIndex, bool scrollIntoView)
    {
        auto& rows = rowsFor(column);

        if (rows.empty())
        {
            highlightFor(column) = -1;
            return;
        }

        int index = juce::jlimit(0, (int) rows.size() - 1, rowIndex);

        if (rows[(size_t) index].isSection)
            index = rowIndex < 0 ? firstSelectableRow(column)
                                 : lastSelectableRow(column);

        if (index < 0)
            return;

        activeColumn = column;
        highlightFor(column) = index;

        if (scrollIntoView)
            scrollRowIntoView(column, highlightFor(column), false);

        leftList.repaint();
        rightList.repaint();
        updateExplanationCard();
    }

    void setHoverRow(int column, int rowIndex)
    {
        const auto& rows = rowsFor(column);

        if (juce::isPositiveAndBelow(rowIndex, (int) rows.size())
            && rows[(size_t) rowIndex].isSection)
            rowIndex = -1;

        if (hoverFor(column) == rowIndex)
            return;

        hoverFor(column) = rowIndex;
        listFor(column).repaint();

        // Submenus open on hover, like a native menu. Clicking still works.
        if (rowIndex >= 0)
        {
            const auto& rows = rowsFor(column);

            if (juce::isPositiveAndBelow(rowIndex, (int) rows.size()))
            {
                const auto& row = rows[(size_t) rowIndex];

                if (row.isFolder && row.folder != nullptr)
                {
                    submenuHoverActive = true;
                    ++hoverCollapseGeneration;
                    selectFolder(row.folder, column == 1);
                    updateExplanationCard();
                    return;
                }
            }
        }

        scheduleHoverCollapse();
        updateExplanationCard();
    }

    void scheduleContextCloseCheck()
    {
        if (! closeOnPointerLeave || contextMenuActive)
            return;

        const int generation = ++contextLeaveGeneration;
        juce::Component::SafePointer<BrowserPopup> safeThis(this);

        juce::Timer::callAfterDelay(140, [safeThis, generation]
        {
            auto* self = safeThis.getComponent();

            if (self == nullptr || generation != self->contextLeaveGeneration
                || self->contextMenuActive || ! self->closeOnPointerLeave)
                return;

            const auto mouse = juce::Desktop::getInstance()
                                   .getMainMouseSource()
                                   .getScreenPosition()
                                   .roundToInt();
            const auto local = self->getLocalPoint(nullptr, mouse);

            if (! self->containsMenuPoint(local))
                self->close();
        });
    }

    void scheduleHoverCollapse()
    {
        if (contextMenuActive || closeOnPointerLeave
            || selectedFolder == nullptr || ! submenuHoverActive)
            return;

        const int generation = ++hoverCollapseGeneration;
        juce::Component::SafePointer<BrowserPopup> safeThis(this);

        // Leave the submenu generously: the pointer may briefly dip below or
        // beside the panel (for example when moving left from the submenu
        // under the main list) without immediately collapsing everything.
        juce::Timer::callAfterDelay(320, [safeThis, generation]
        {
            auto* self = safeThis.getComponent();

            if (self == nullptr || generation != self->hoverCollapseGeneration)
                return;

            if (self->selectedFolder == nullptr)
                return;

            const auto mouse = juce::Desktop::getInstance()
                                   .getMainMouseSource()
                                   .getScreenPosition()
                                   .roundToInt();
            const auto local = self->getLocalPoint(nullptr, mouse);
            const auto rightArea = self->rightViewport.getBounds()
                                       .getUnion(self->rightHeaderBounds());

            // Staying in the main list is fine: the user may just be moving
            // back to pick another entry/folder. A generous halo around the
            // panel is tolerated too; only far-away pointer positions
            // collapse the submenu.
            const auto halo = self->panelRect
                                  .getUnion(rightArea)
                                  .expanded(self->scaled(32));

            if (halo.contains(local))
                return;

            self->collapseHoverSubmenu();
        });
    }

    void collapseHoverSubmenu()
    {
        if (! submenuHoverActive || selectedFolder == nullptr)
            return;

        submenuHoverActive = false;
        selectedFolder = nullptr;
        rightHighlight = -1;
        activeColumn = 0;
        rebuildRightRows();
        layout();
        leftList.repaint();
        rightList.repaint();
        repaint();
    }

    // --- Scrolling ---------------------------------------------------------

    int rowHeightFor(int column, int rowIndex) const
    {
        const auto& rows = rowsFor(column);

        if (! juce::isPositiveAndBelow(rowIndex, (int) rows.size()))
            return rowHeight;

        return rows[(size_t) rowIndex].isSection
                   ? scaled(designtokens::presetPopup::sectionH)
                   : rowHeight;
    }

    int rowTop(int column, int rowIndex) const
    {
        int y = 0;

        for (int i = 0; i < rowIndex; ++i)
            y += rowHeightFor(column, i);

        return y;
    }

    int contentHeightFor(int column) const
    {
        int height = 0;

        for (int i = 0; i < (int) rowsFor(column).size(); ++i)
            height += rowHeightFor(column, i);

        return height;
    }

    int firstSelectableRow(int column) const
    {
        const auto& rows = rowsFor(column);

        for (int i = 0; i < (int) rows.size(); ++i)
            if (! rows[(size_t) i].isSection)
                return i;

        return -1;
    }

    int lastSelectableRow(int column) const
    {
        const auto& rows = rowsFor(column);

        for (int i = (int) rows.size() - 1; i >= 0; --i)
            if (! rows[(size_t) i].isSection)
                return i;

        return -1;
    }

    int rowIndexAt(int column, int y) const
    {
        const auto& rows = rowsFor(column);

        if (y < 0)
            return -1;

        int top = 0;

        for (int i = 0; i < (int) rows.size(); ++i)
        {
            const int height = rowHeightFor(column, i);

            if (y < top + height)
                return i;

            top += height;
        }

        return -1;
    }

    juce::Rectangle<int> rowBounds(int column, int rowIndex) const
    {
        return { 0, rowTop(column, rowIndex), listFor(column).getWidth(),
                 rowHeightFor(column, rowIndex) };
    }

    void scrollByPixels(int column, float deltaY)
    {
        // Make sure the viewed component is as tall as the actual row content
        // (two-line model rows + section rows) before clamping the position.
        updateListSize(column);

        auto& viewport = viewportFor(column);
        const int contentHeight = contentHeightFor(column);
        const int maxY = juce::jmax(0, contentHeight - viewport.getHeight());
        const int y = juce::jlimit(0, maxY,
                                   viewport.getViewPositionY()
                                       + juce::roundToInt(deltaY));
        viewport.setViewPosition(0, y);
        listFor(column).repaint();
        updateExplanationCard();
    }

    void scrollRowIntoView(int column, int rowIndex, bool centre)
    {
        if (rowIndex < 0 || rowHeight <= 0)
            return;

        auto& viewport = viewportFor(column);
        const int viewHeight = viewport.getHeight();

        if (viewHeight <= 0)
            return;

        const int rowH = rowHeightFor(column, rowIndex);
        const int y = rowTop(column, rowIndex);
        int position = viewport.getViewPositionY();

        if (centre)
            position = y - juce::jmax(0, (viewHeight - rowH) / 2);
        else if (y < position)
            position = y;
        else if (y + rowH > position + viewHeight)
            position = y + rowH - viewHeight;

        const int maxY =
            juce::jmax(0, listFor(column).getHeight() - viewHeight);
        viewport.setViewPosition(0, juce::jlimit(0, maxY, position));
    }

    // --- Explanation card (mode B, §14.6) ----------------------------------

    void timerCallback() override { updateExplanationCard(); }

    void hideExplanationCard()
    {
        explanationCard.setVisible(false);
    }

    // Description-only card for the hovered (mouse) or highlighted
    // (keyboard) entry, directly beside the column that holds its row,
    // aligned to the row and flipped/clamped at the window edges.
    void updateExplanationCard()
    {
        if (! explanationTipsEnabled || ! isVisible() || panelRect.isEmpty()
            || contextMenuActive)
        {
            hideExplanationCard();
            return;
        }

        auto entryRow = [this](int col, int index) -> const BrowserEntry*
        {
            if (col != 0 && col != 1)
                return nullptr;

            const auto& rows = rowsFor(col);

            if (juce::isPositiveAndBelow(index, (int) rows.size()))
            {
                const auto& row = rows[(size_t) index];
                return (row.isFolder || row.isSection) ? nullptr : row.entry;
            }

            return nullptr;
        };

        int column = -1;
        int rowIndex = -1;

        if (entryRow(0, leftHover) != nullptr)
        {
            column = 0;
            rowIndex = leftHover;
        }
        else if (entryRow(1, rightHover) != nullptr)
        {
            column = 1;
            rowIndex = rightHover;
        }
        else if (entryRow(activeColumn, highlightFor(activeColumn)) != nullptr)
        {
            column = activeColumn;
            rowIndex = highlightFor(column);
        }

        const BrowserEntry* entry = column >= 0 ? entryRow(column, rowIndex)
                                                : nullptr;

        if (entry == nullptr)
        {
            hideExplanationCard();
            return;
        }

        const juce::String text = onEntryExplanation != nullptr
                                      ? onEntryExplanation(*entry)
                                      : entry->description;

        if (text.isEmpty())
        {
            hideExplanationCard();
            return;
        }

        auto& viewport = viewportFor(column);
        const int rowH = rowHeightFor(column, rowIndex);
        const int cardRowTop = viewport.getY() - viewport.getViewPositionY()
                               + rowTop(column, rowIndex);

        if (cardRowTop + rowH <= viewport.getY()
            || cardRowTop >= viewport.getBottom())
        {
            hideExplanationCard();
            return;
        }

        const auto panel = (column == 1 && ! subRect.isEmpty()) ? subRect
                                                                 : mainRect;

        if (panel.isEmpty())
        {
            hideExplanationCard();
            return;
        }

        explanationCard.setFontScale(uiScale);
        explanationCard.setText(text);

        // Width follows the text. Flag OFF caps at the section column the menu
        // was opened from; flag ON lets the card grow past the section, capped
        // only by the absolute explanationCardW and the window width.
        int maxWidth = juce::jmin(
            scaled(designtokens::presetPopup::explanationCardW),
            juce::jmax(scaled(60), getWidth() - scaled(16)));

        if (! editorUsesNewTheme())
        {
            const int sectionCap = explanationSectionWidth > 0
                                       ? scaled(explanationSectionWidth)
                                       : scaled(designtokens::presetPopup::explanationCardW);
            maxWidth = juce::jmin(maxWidth, sectionCap);
        }
        const int width = ExplanationTip::widthForTextCapped(
            text, explanationCard.tipFont(), uiScale, maxWidth);
        const int height = ExplanationTip::heightForText(
            text, width, explanationCard.tipFont(), uiScale);
        const int gap = scaled(designtokens::presetPopup::explanationGap);
        const auto bounds = getLocalBounds().reduced(
            scaled(designtokens::presetPopup::margin));
        const auto placement = placeExplanationCardBeside(
            panel, cardRowTop, width, height, bounds, gap);

        if (placement.rect != explanationCard.getBounds())
            explanationCard.setBounds(placement.rect);

        explanationCard.setVisible(true);
        explanationCard.toFront(false);
    }

    // --- Layout ------------------------------------------------------------

    void updateListSize(int column)
    {
        auto& viewport = viewportFor(column);
        const int contentHeight = contentHeightFor(column);
        const bool needsScrollbar = contentHeight > viewport.getHeight();
        const int contentWidth =
            juce::jmax(1, viewport.getWidth()
                              - (needsScrollbar
                                     ? viewport.getScrollBarThickness()
                                     : 0));

        listFor(column).setSize(contentWidth,
                                juce::jmax(viewport.getHeight(), contentHeight));
    }

    // Computes the panel rectangle once per open(). Width and height stay
    // fixed while folders submenus are opened/closed; long columns scroll.
    void computePanelRect()
    {
        if (getWidth() <= 0 || getHeight() <= 0)
            return;

        const int margin = scaled(designtokens::presetPopup::margin);
        const int gap = scaled(designtokens::presetPopup::gap);
        const auto area = getLocalBounds().reduced(margin);

        if (area.isEmpty() || anchorRect.isEmpty())
            return;

        // Every menu starts flush with its dropdown (left edge = combo left
        // edge) and grows to the right until all labels are readable. If
        // there is not enough room to the right, the panel grows to the left.
        // The first (root) list keeps its width when a submenu opens; only the
        // panel gains the second column to the right.
        int closedWidth = juce::jmax(anchorRect.getWidth(),
                                     measureRowsWidth(leftRows));

        if (! root.folders.empty())
            closedWidth = juce::jmax(closedWidth, measureTreeRightWidth(root));

        // Named per-menu minimum (OSC descriptions); flat lists otherwise use
        // only anchor and label width. Hard upper bound: at most twice the
        // dropdown width, so a menu never sprawls across the editor.
        if (minPanelWidthOverride > 0)
            closedWidth = juce::jmax(closedWidth, scaled(minPanelWidthOverride));

        const int maxMenuWidth = juce::jmax(
            1, juce::jmin(area.getWidth(), anchorRect.getWidth() * 2));
        closedWidth = juce::jlimit(1, maxMenuWidth, closedWidth);

        // One width logic: the first list's width is the reference for every
        // submenu column. An open folder adds a second column of the same
        // width to the right (1 px divider between them). If both columns do
        // not fit side by side, both shrink equally (never one wider).
        int expandedWidth = closedWidth;

        if (! root.folders.empty())
        {
            const int maxColumnWidth = juce::jmax(1, (area.getWidth() + 1) / 2);

            if (closedWidth > maxColumnWidth)
                closedWidth = maxColumnWidth;

            expandedWidth = closedWidth * 2 - 1;
        }

        int x = juce::jmax(area.getX(), anchorRect.getX());
        const int reservedWidth = juce::jmax(closedWidth, expandedWidth);

        if (x + reservedWidth > area.getRight())
            x = juce::jmax(area.getX(), area.getRight() - reservedWidth);

        panelClosedWidth = closedWidth;
        panelExpandedWidth = expandedWidth;

        // Initial height follows the main/root list; opening a longer submenu
        // can later grow downwards up to panelMaxAllowedHeight (never above).
        // No trailing padding below the last row: the list ends directly at
        // the panel border, matching the top edge.
        const int desiredHeight = contentHeightFor(0) + scaled(2)
                                  + headerHeight;
        const int maxHeight = juce::jmin(area.getHeight(),
                                         scaled(designtokens::presetPopup::panelMaxH));
        int height = juce::jlimit(1, juce::jmax(1, maxHeight), desiredHeight);

        const int belowY = anchorRect.getBottom() + gap;
        const int aboveLimitY = anchorRect.getY() - gap;
        const int belowSpace = juce::jmax(0, area.getBottom() - belowY);
        const int aboveSpace = juce::jmax(0, aboveLimitY - area.getY());
        const int minUsable = scaled(96);

        // Prefer below the combo; a long list is shortened (and scrolls)
        // instead of flipping above. Only open above when there is really no
        // usable space below.
        const bool placeBelow = belowSpace >= minUsable
                                || belowSpace >= aboveSpace;
        const int available = placeBelow ? belowSpace : aboveSpace;

        // Left edge, top and height stay fixed for the whole open session.
        // The height is only capped to the available space at open time
        // (never flipping above the dropdown while a long list is scrolling).
        panelMaxAllowedHeight = juce::jmax(1, juce::jmin(maxHeight, available));
        panelOpenedAbove = !placeBelow;
        height = juce::jmax(1, juce::jmin(height, panelMaxAllowedHeight));

        const int y = placeBelow ? belowY : aboveLimitY - height;
        // Main list geometry is fixed for the whole session. The submenu box
        // is created on demand to the right; it may be taller than the main
        // list without stretching the main list or leaving painted space
        // below it.
        mainRect = { x, y, panelClosedWidth, height };
        subRect = {};
        panelRect = mainRect;
    }

    void layout()
    {
        if (getWidth() <= 0 || getHeight() <= 0)
            return;

        if (panelRect.isEmpty())
            computePanelRect();

        if (panelRect.isEmpty() || mainRect.isEmpty())
            return;

        const bool hasSub = selectedFolder != nullptr;

        if (hasSub)
        {
            // Depth is maximized for the right column up to the space
            // reserved at open time. The main list keeps its own fixed box;
            // the area below it next to a taller submenu stays transparent.
            const int desiredRightHeight =
                contentHeightFor(1) + scaled(2) + headerHeight;
            int subHeight = juce::jlimit(
                1, juce::jmax(1, panelMaxAllowedHeight),
                desiredRightHeight);
            subHeight = juce::jmax(mainRect.getHeight(), subHeight);

            const int subY = panelOpenedAbove
                                 ? mainRect.getBottom() - subHeight
                                 : mainRect.getY();
            subRect = { mainRect.getRight() - 1, subY,
                        panelClosedWidth, subHeight };
            panelRect = mainRect.getUnion(subRect);
        }
        else
        {
            subRect = {};
            panelRect = mainRect;
        }

        auto mainColumns = mainRect.reduced(1)
                               .withTrimmedTop(headerHeight);
        leftViewport.setBounds(mainColumns);

        if (hasSub)
        {
            dividerX = subRect.getX();
            auto subColumns = subRect.reduced(1)
                                 .withTrimmedTop(headerHeight);
            rightViewport.setVisible(true);
            rightViewport.setBounds(subColumns);

            updateListSize(0);
            updateListSize(1);

            leftViewport.setViewPosition(leftViewport.getViewPosition());
            rightViewport.setViewPosition(rightViewport.getViewPosition());
        }
        else
        {
            dividerX = -1;
            rightViewport.setVisible(false);
            rightViewport.setBounds({});

            updateListSize(0);
        }

        updateExplanationCard();
        repaint();
    }

    // --- Painting ----------------------------------------------------------

    void paintColumn(juce::Graphics& g, int column)
    {
        const auto& rows = rowsFor(column);

        if (rows.empty())
        {
            g.setFont(rowFont(false));
if (editorUsesNewTheme()) {
            g.setColour(klangtheme::color::text::labelGray);
} else {
            g.setColour(dimText);
}
            g.drawText(column == 0
                           ? emptyEntryText
                           : (selectedFolder == nullptr ? noFolderText : emptyFolderText),
                       listFor(column).getLocalBounds().reduced(scaled(10), 0),
                       juce::Justification::centredLeft, true);
            return;
        }

        std::unique_ptr<juce::Graphics::ScopedSaveState> clipState;

        if (editorUsesNewTheme())
        {
            // Clip the rows to the rounded panel corners so row highlights never
            // paint square into the rounded edges.
            clipState = std::make_unique<juce::Graphics::ScopedSaveState>(g);
            const auto& viewport = viewportFor(column);
            const float visibleX = (float) viewport.getViewPositionX();
            const float visibleY = (float) viewport.getViewPositionY();
            const float visibleH = (float) juce::jmax(
                0, juce::jmin(viewport.getHeight(),
                              listFor(column).getHeight()
                                  - juce::roundToInt(visibleY)));
            const auto visibleInList = juce::Rectangle<float>(
                visibleX, visibleY,
                (float) listFor(column).getWidth(), visibleH);
            juce::Path clipPath;
            clipPath.addRoundedRectangle(visibleInList,
                                         klangtheme::geometry::radiusControl);
            g.reduceClipRegion(clipPath);
        }

        const auto clip = g.getClipBounds();

        for (int i = 0; i < (int) rows.size(); ++i)
        {
            const auto bounds = rowBounds(column, i);

            if (! clip.intersects(bounds))
                continue;

            const auto& row = rows[(size_t) i];
            const bool isCurrentEntry =
                row.entry != nullptr && row.entry->id == selectedId;
            const bool isSelectedFolder =
                row.isFolder && selectedFolder != nullptr
                && row.folder == selectedFolder;
            // The white indicator bar marks only the currently selected preset
            // (root entry or the matching entry in the right column), never a
            // hovered/selected folder row. It sits flush on the left row edge
            // and does not change the text indent of the marked row.
            const bool marked = editorUsesNewTheme() && isCurrentEntry;
            const int indent = scaled(10) + row.depth * scaled(14);

            if (row.isSection)
            {
if (editorUsesNewTheme()) {
                g.setFont(sectionTitleFont());
                g.setColour(klangtheme::color::text::primaryWhite);
                g.drawText(row.sectionTitle,
                           bounds.withTrimmedLeft(indent)
                                 .withTrimmedRight(scaled(10)),
                           juce::Justification::centredLeft, true);

                // Hairline underline below the section title.
                g.setColour(klangtheme::color::border::hairline);
                g.fillRect(bounds.getX() + indent,
                           bounds.getBottom() - juce::jmax(1, scaled(2)),
                           juce::jmax(1, bounds.getWidth() - indent - scaled(10)),
                           juce::jmax(1, scaled(1)));
} else {
                g.setColour(outline);
                g.fillRect(bounds.getX() + indent,
                           bounds.getY(),
                           juce::jmax(1, bounds.getWidth() - indent * 2),
                           juce::jmax(1, scaled(1)));

                g.setFont(rowFont(true));
                g.setColour(accent);
                g.drawText(row.sectionTitle,
                           bounds.withTrimmedTop(juce::jmax(1, scaled(1)))
                                 .withTrimmedLeft(indent)
                                 .withTrimmedRight(scaled(26)),
                           juce::Justification::centredLeft, true);
}
                continue;
            }

            const bool highlighted = column == activeColumn
                                     && i == highlightFor(column);
            const bool hovered = i == hoverFor(column);

if (editorUsesNewTheme()) {
            if (marked || highlighted || hovered)
            {
                g.setColour(klangtheme::activePalette().rowHighlight);
                g.fillRect(bounds);
            }

            if (marked)
            {
                // Vertical focus hairline flush with the left edge (instead
                // of a tick). It is derived from the row height with a 2 px
                // inset top/bottom: thin accent-red line only for the focused
                // (current) row, in both themes.
                const float barW = (float) juce::jmax(2, scaled(2));
                const float barInset = (float) juce::jmax(1, scaled(2));
                const float barH = (float) juce::jmax(
                    6.0f, (float) bounds.getHeight() - 2.0f * barInset);
                const auto bar = juce::Rectangle<float>(
                    (float) bounds.getX(), (float) bounds.getY() + barInset,
                    barW, barH);
                g.setColour(klangtheme::color::accent::red);
                g.fillRoundedRectangle(bar, (float) juce::jmax(1, scaled(1)));
            }
} else {
            if (isCurrentEntry || isSelectedFolder)
            {
                // Selection is marked only by the row wash and the check
                // mark; no accent bar and no bottom separator line.
                g.setColour(polytheme::roles::rowHover());
                g.fillRect(bounds);
            }
            else if (highlighted || hovered)
            {
                // Exception to cursor-only hover: open dropdown lists keep
                // their row highlight while the pointer is over an entry.
                g.setColour(highlighted ? polytheme::roles::rowSelected()
                                        : polytheme::roles::rowStripe());
                g.fillRect(bounds);
            }
}

            if (! row.isFolder && row.entry != nullptr
                && row.entry->dividerBefore
                && row.entry->sectionTitle.isEmpty())
            {
if (editorUsesNewTheme()) {
                g.setColour(klangtheme::color::border::hairline);
} else {
                g.setColour(outline);
}
                g.fillRect(bounds.getX() + indent,
                           bounds.getY(),
                           juce::jmax(1, bounds.getWidth() - indent * 2),
                           juce::jmax(1, scaled(1)));
            }

            if (row.isFolder)
            {
                const bool containsCurrent =
                    row.folder != nullptr
                    && selectedEntryFolderKey.isNotEmpty()
                    && (selectedEntryFolderKey == row.folder->key
                        || selectedEntryFolderKey.startsWith (row.folder->key + "/"));

                g.setFont(rowFont(containsCurrent));
if (editorUsesNewTheme()) {
                g.setColour((isSelectedFolder || containsCurrent)
                                ? klangtheme::color::text::primaryWhite
                                : klangtheme::color::text::labelGray);
} else {
                g.setColour(accent);
}
                g.drawText(row.folder != nullptr ? row.folder->name
                                                 : juce::String(),
                           indent, bounds.getY(),
                           bounds.getWidth() - indent - scaled(24),
                           bounds.getHeight(),
                           juce::Justification::centredLeft, true);

                // Small ">" marks folders that open in the other column.
if (editorUsesNewTheme()) {
                drawChevron(g, { bounds.getRight() - scaled(20), bounds.getY(),
                                 scaled(10), bounds.getHeight() },
                            isSelectedFolder ? klangtheme::color::text::primaryWhite
                                             : klangtheme::color::text::labelGray);
} else {
                drawChevron(g, { bounds.getRight() - scaled(20), bounds.getY(),
                                 scaled(10), bounds.getHeight() },
                            isSelectedFolder ? accent : dimText);
}
            }
            else if (row.entry != nullptr)
            {
                auto textArea = bounds.withTrimmedLeft(indent)
                                      .withTrimmedRight(scaled(26));

                if (row.entry->description.isNotEmpty())
                {
                    // Compact two-line layout: 3 px top/bottom padding inside
                    // the 48 px row leaves two 21 px line boxes, giving the
                    // name/description pair more breathing room from the row
                    // highlight and neighbouring rows.
                    auto lines = textArea.reduced(0, juce::jmax(2, scaled(3)));
                    auto nameArea = lines.removeFromTop(
                        juce::roundToInt((float) lines.getHeight() * 0.5f));

                    g.setFont(rowFont(isCurrentEntry));
if (editorUsesNewTheme()) {
                    g.setColour(klangtheme::color::text::primaryWhite);
} else {
                    g.setColour(isCurrentEntry ? accent : text);
}
                    g.drawText(row.entry->name, nameArea,
                               juce::Justification::centredLeft, true);

                    g.setFont(descriptionFont());
if (editorUsesNewTheme()) {
                    g.setColour(klangtheme::color::text::labelGray);
} else {
                    g.setColour(isCurrentEntry ? accent.withAlpha(0.75f)
                                               : descriptionColour());
}
                    g.drawText(row.entry->description, lines,
                               juce::Justification::centredLeft, true);
                }
                else
                {
                    g.setFont(rowFont(isCurrentEntry));
if (editorUsesNewTheme()) {
                    g.setColour(klangtheme::color::text::primaryWhite);
} else {
                    g.setColour(isCurrentEntry ? accent : text);
}
                    g.drawText(row.entry->name, textArea,
                               juce::Justification::centredLeft, true);
                }

if (! editorUsesNewTheme()) {
                if (isCurrentEntry)
                {
                    // OSC rows have a description line: keep the tick in the
                    // first (name) line instead of stretching it over both.
                    const int tickHeight =
                        row.entry->description.isNotEmpty()
                            ? juce::roundToInt((float) bounds.getHeight() * 0.5f)
                            : bounds.getHeight();
                    const auto tickArea = juce::Rectangle<int>(
                        bounds.getRight() - scaled(24), bounds.getY(),
                        scaled(16), tickHeight);
                    drawTick(g, tickArea, accent);
                }
}
            }
        }
    }

    void drawChevron(juce::Graphics& g, juce::Rectangle<int> area,
                     juce::Colour colour) const
    {
        const auto centre = area.toFloat().getCentre();
        const float size = (float) scaled(3);

        juce::Path chevron;
        chevron.startNewSubPath(centre.x - size * 0.6f, centre.y - size * 1.2f);
        chevron.lineTo(centre.x + size * 0.6f, centre.y);
        chevron.lineTo(centre.x - size * 0.6f, centre.y + size * 1.2f);

        g.setColour(colour);
        g.strokePath(chevron, juce::PathStrokeType(
                                  juce::jmax(1.0f, 1.4f * uiScale),
                                  juce::PathStrokeType::curved,
                                  juce::PathStrokeType::rounded));
    }

    void drawTick(juce::Graphics& g, juce::Rectangle<int> area,
                  juce::Colour colour) const
    {
        const auto bounds = area.toFloat();
        const auto centre = bounds.getCentre();
        const float width = bounds.getWidth() * 0.62f;
        const float height = bounds.getHeight() * 0.52f;

        juce::Path tick;
        tick.startNewSubPath(centre.x - width * 0.5f, centre.y);
        tick.lineTo(centre.x - width * 0.12f, centre.y + height * 0.42f);
        tick.lineTo(centre.x + width * 0.5f, centre.y - height * 0.5f);

        g.setColour(colour);
        g.strokePath(tick, juce::PathStrokeType(
                                juce::jmax(1.2f, 1.7f * uiScale),
                                juce::PathStrokeType::curved,
                                juce::PathStrokeType::rounded));
    }

    BrowserFolderNode root;
    const BrowserFolderNode* selectedFolder = nullptr;
    int contextLeaveGeneration = 0;
    bool contextMenuActive = false;
    bool closeOnPointerLeave = false;
    std::vector<Row> leftRows;
    std::vector<Row> rightRows;
    juce::Rectangle<int> anchorRect;
    juce::Rectangle<int> panelRect;
    juce::Rectangle<int> mainRect;
    juce::Rectangle<int> subRect;
    int panelClosedWidth = 0;
    int panelExpandedWidth = 0;
    int panelMaxAllowedHeight = 0;
    bool panelOpenedAbove = false;
    float uiScale = 1.0f;
    int rowHeight = 26;
    int rowHeightOverride = 0;
    int minPanelWidthOverride = 0;
    float rowFontSizeOverride = 0.0f;
    float descriptionFontSizeOverride = 0.0f;
    int headerHeight = 26;
    int dividerX = 0;
    int selectedId = -1;
    juce::String selectedEntryFolderKey;
    bool submenuHoverActive = false;
    int hoverCollapseGeneration = 0;
    int leftHover = -1;
    int rightHover = -1;
    int leftHighlight = -1;
    int rightHighlight = -1;
    int activeColumn = 0;

    juce::Viewport leftViewport;
    juce::Viewport rightViewport;
    ColumnList leftList { *this, 0 };
    ColumnList rightList { *this, 1 };
    ExplanationTip explanationCard;
    PresetPopupScrollLookAndFeel scrollLookAndFeel;
};

} // namespace polyui
