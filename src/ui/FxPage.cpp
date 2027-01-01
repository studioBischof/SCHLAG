#include "FxPage.h"
#include "SchlagEditorComponent.h"
#include "SchlagTexts.h"
#include "model/VoiceEngines.h"

using namespace juce;
using namespace klangtheme;
using namespace polyui;
using namespace schlagui;

namespace
{
bool isActivateKey(const juce::KeyPress& key)
{
    return key.getKeyCode() == juce::KeyPress::returnKey
           || key.getKeyCode() == juce::KeyPress::spaceKey;
}
} // namespace

String SendMatrixComponent::paramId(int bus, int voice)
{
    static const char* busIds[3] = { "sendDelay", "sendRing", "sendVerb" };
    return String (busIds[bus]) + String (voice + 1);
}

SendMatrixComponent::SendMatrixComponent(AudioProcessorValueTreeState& apvtsIn)
    : apvts(apvtsIn)
{
    for (int bus = 0; bus < 3; ++bus)
    {
        for (int voice = 0; voice < 6; ++voice)
        {
            const int idx = bus * 6 + voice;
            const auto id = paramId(bus, voice);
            rawValues[(size_t) idx] = apvts.getRawParameterValue(id);
            parameters[(size_t) idx] = apvts.getParameter(id);
            if (auto* p = parameters[(size_t) idx])
            {
                attachments.push_back(std::make_unique<ParameterAttachment>(
                    *p,
                    [this] (float)
                    {
                        repaint();
                    },
                    nullptr));
                attachments.back()->sendInitialUpdate();
            }
        }
    }
    // Clickable matrix surface: pointing hand, no drag-direction cursor.
    interaction::declare(*this, interaction::Cursor::Hand,
                         interaction::Hover::None);
    setTitle("FX send matrix");
    setDescription("Per-voice send levels for delay, ring and reverb buses");
    schlag::tooltips::apply (*this, "sendMatrix");
}

void SendMatrixComponent::resetKeyboardSelection()
{
    if (activeBus < 0 || activeBus >= 3 || activeVoice < 0 || activeVoice >= 6)
    {
        activeBus = 0;
        activeVoice = 0;
        repaint();
    }
}

void SendMatrixComponent::clearKeyboardSelection()
{
    if (activeBus >= 0 || activeVoice >= 0)
    {
        activeBus = -1;
        activeVoice = -1;
        repaint();
    }
}

bool SendMatrixComponent::activateWithKey(const juce::KeyPress& key)
{
    if (! isActivateKey(key))
        return false;
    resetKeyboardSelection();
    auto* param = parameters[(size_t) (activeBus * 6 + activeVoice)];
    if (param == nullptr)
        return false;
    const int current = valueAt(activeBus, activeVoice);
    const int next = current >= 127 ? 0 : jmin(127, current + 32);
    param->beginChangeGesture();
    param->setValueNotifyingHost(param->convertTo0to1((float) next));
    param->endChangeGesture();
    repaint();
    return true;
}

bool SendMatrixComponent::arrowStep(const juce::KeyPress& key)
{
    resetKeyboardSelection();
    const int code = key.getKeyCode();
    if (code == juce::KeyPress::leftKey || code == juce::KeyPress::rightKey)
    {
        const int delta = code == juce::KeyPress::rightKey ? 1 : -1;
        activeVoice = ((activeVoice + delta) % 6 + 6) % 6;
        repaint();
        return true;
    }
    if (code == juce::KeyPress::upKey || code == juce::KeyPress::downKey)
    {
        const int delta = code == juce::KeyPress::downKey ? 1 : -1;
        activeBus = ((activeBus + delta) % 3 + 3) % 3;
        repaint();
        return true;
    }
    return false;
}

std::unique_ptr<juce::AccessibilityHandler>
SendMatrixComponent::createAccessibilityHandler()
{
    static const char* busNames[3] = { "Delay", "Ring", "Reverb" };
    return polyui::makeActionAccessibility(
        *this, juce::AccessibilityRole::slider,
        [this] { activateWithKey(juce::KeyPress(juce::KeyPress::returnKey)); },
        [] { return juce::String("FX send matrix"); },
        [] { return juce::String("Per-voice send levels for delay, ring and reverb buses"); },
        [this] {
            const int bus = jlimit(0, 2, activeBus);
            const int voice = jlimit(0, 5, activeVoice);
            return juce::String(busNames[bus]) + " voice " + juce::String(voice + 1)
                   + ": " + juce::String(valueAt(bus, voice));
        },
        false);
}

int SendMatrixComponent::valueAt(int bus, int voice) const
{
    auto* raw = rawValues[(size_t) (bus * 6 + voice)];
    if (raw == nullptr)
        return 0;
    return jlimit(0, 127, roundToInt(raw->load()));
}

// 3 buses x 6 voices send matrix, interactive: click / drag sets the per-voice
// send level (0..127) of the delay / ring / reverb bus.
void SendMatrixComponent::paint(Graphics& g)
{
    const auto engines = schlag::voiceEnginesFromApvts (apvts);
    static const char* busLabels[3] = { "DLY", "RNG", "REV" };

    const int w = getWidth();
    const int labelW = 30;
    const int cellW = (w - labelW) / 6;

    g.setFont(Font(klangfont::options(9.0f, Font::bold)));
    g.setColour(color::text::mutedGray);
    for (int v = 0; v < 6; ++v)
        g.drawText(schlag::voiceEngineSendLabel (v, engines[(size_t) v]),
                   labelW + v * cellW, 0, cellW, 14,
                   Justification::centred, false);

    const int rowH = 56;
    for (int row = 0; row < 3; ++row)
    {
        const int rowY = 16 + row * rowH;

        g.setFont(Font(klangfont::options(9.0f, Font::bold)));
        g.setColour(color::text::labelGray);
        g.drawText(busLabels[row], 0, rowY, labelW - 4, rowH,
                   Justification::centredLeft, false);

        for (int v = 0; v < 6; ++v)
        {
            const int x = labelW + v * cellW + 3;
            const int trackW = cellW - 6;
            const int trackY = rowY + rowH / 2;

            g.setColour(color::border::hairline);
            g.fillRoundedRectangle((float) x, (float) trackY - 1.0f,
                                   (float) trackW, 2.0f, 1.0f);
            const float fillW = (float) trackW * (float) valueAt(row, v) / 127.0f;
            const bool active = fillW > 0.5f;
            if (active)
            {
                g.setColour(color::indicator::ink);
                g.fillRoundedRectangle((float) x, (float) trackY - 1.0f,
                                       fillW, 2.0f, 1.0f);
            }
            // The vertical handle is always visible: dimmed/greyed out at 0 so
            // every cell reads as a control, full ink once a send is dialled in.
            g.setColour(active ? color::indicator::ink
                               : color::text::mutedGray.withAlpha(0.65f));
            g.fillRoundedRectangle(active ? (float) x + fillW - 1.5f : (float) x,
                                   (float) trackY - 4.0f, 3.0f, 8.0f, 1.0f);

            if (row == activeBus && v == activeVoice)
            {
                g.setFont(Font(klangfont::options(8.5f, Font::bold)));
                g.setColour(color::indicator::ink);
                g.drawText(String(valueAt(row, v)), x - 3, trackY - 22,
                           trackW + 6, 14, Justification::centred, false);
            }
        }
    }
}

bool SendMatrixComponent::cellAt(const MouseEvent& e, int& bus, int& voice) const
{
    const int w = getWidth();
    const int labelW = 30;
    const int cellW = (w - labelW) / 6;
    const int rowH = 56;
    const int x = roundToInt(e.position.x);
    const int y = roundToInt(e.position.y);
    if (x < labelW || y < 16 || cellW <= 0)
        return false;
    bus = (y - 16) / rowH;
    voice = (x - labelW) / cellW;
    return bus >= 0 && bus < 3 && voice >= 0 && voice < 6;
}

void SendMatrixComponent::applyDrag(const MouseEvent& e)
{
    if (activeBus < 0 || activeBus >= 3 || activeVoice < 0 || activeVoice >= 6)
        return;
    auto* param = parameters[(size_t) (activeBus * 6 + activeVoice)];
    if (param == nullptr)
        return;

    const int w = getWidth();
    const int labelW = 30;
    const int cellW = (w - labelW) / 6;
    const int trackX = labelW + activeVoice * cellW + 3;
    const int trackW = cellW - 6;
    if (trackW <= 0)
        return;
    const float rel = ((float) e.position.x - (float) trackX) / (float) trackW;
    const int value = jlimit(0, 127, roundToInt(rel * 127.0f));
    param->setValueNotifyingHost(param->convertTo0to1((float) value));
    repaint();
}

void SendMatrixComponent::mouseDown(const MouseEvent& e)
{
    int bus = -1, voice = -1;
    if (! cellAt(e, bus, voice))
        return;
    endGesture();
    activeBus = bus;
    activeVoice = voice;
    if (auto* param = parameters[(size_t) (bus * 6 + voice)])
        param->beginChangeGesture();
    applyDrag(e);
    repaint();
}

void SendMatrixComponent::mouseDrag(const MouseEvent& e)
{
    applyDrag(e);
}

void SendMatrixComponent::mouseUp(const MouseEvent&)
{
    endGesture();
    repaint();
}

void SendMatrixComponent::mouseDoubleClick(const MouseEvent& e)
{
    int bus = -1, voice = -1;
    if (! cellAt(e, bus, voice))
        return;
    auto* param = parameters[(size_t) (bus * 6 + voice)];
    if (param == nullptr)
        return;
    if (activeBus == bus && activeVoice == voice)
    {
        param->setValueNotifyingHost(param->getDefaultValue());
    }
    else
    {
        param->beginChangeGesture();
        param->setValueNotifyingHost(param->getDefaultValue());
        param->endChangeGesture();
    }
    repaint();
}

void SendMatrixComponent::endGesture()
{
    if (activeBus < 0 || activeBus >= 3 || activeVoice < 0 || activeVoice >= 6)
        return;
    if (auto* param = parameters[(size_t) (activeBus * 6 + activeVoice)])
        param->endChangeGesture();
    activeBus = -1;
    activeVoice = -1;
}

FxOverlay::FxOverlay(AudioProcessorValueTreeState& state,
                     std::function<void()> onCloseIn)
    : apvts(state), onClose(std::move(onCloseIn))
{
    addAndMakeVisible(panel);
    panel.setBounds(0, 0, kPageWidth, kBodyHeight);

    // Card grid: 4 columns (same 224 px / 16 px grid as the voice sections),
    // starting directly at the top like the other pages. RING MOD sits
    // top-right in column 4.
    addCard("SENDS", 0, 0);
    addCard("DELAY", 240, 0);
    addCard("REVERB", 720, 0);
    addCard("RING MOD", 480, 0, 224, 216);

    // Drive and compressor are master inserts: every voice passes through
    // them. Frame them together, now in one horizontal row (Filter, Drive,
    // Compressor) so the whole block stays compact. SENDS and MASTER INSERTS
    // are the primary (highlighted) FX sections.
    cards[0]->setPrimarySection(true);
    auto masterInserts = std::make_unique<MacroSixSectionFrame>(
        "MASTER INSERTS");
    masterInserts->setInterceptsMouseClicks(false, true);
    masterInserts->setPrimarySection(true);
    panel.addAndMakeVisible(*masterInserts);
    masterInserts->setBounds(0, 232, 704, 224);
    addCard("DRIVE", 244, 32, 216, 180, masterInserts.get())->setPrimarySection(true);
    addCard("COMPRESSOR", 476, 32, 216, 180, masterInserts.get())->setPrimarySection(true);
    ownedMasterInserts = std::move(masterInserts);

    auto addSyncToggle = [this](MacroSixSectionFrame* frame, const String& id,
                                int x, int y, int w, int h) -> LfoSyncToggle*
    {
        auto toggle = std::make_unique<LfoSyncToggle>(apvts, id, "Sync");
        auto* raw = toggle.get();
        toggle->onSyncChanged = [this](bool)
        {
            updateSyncUi();
        };
        schlag::tooltips::apply (*toggle, id);
        frame->addAndMakeVisible(*toggle);
        toggle->setBounds(x, y, w, h);
        controls.push_back(std::move(toggle));
        return raw;
    };
    auto addBeatsKnob = [this](MacroSixSectionFrame* frame, const String& id,
                               int x, int y, int w, int h,
                               const StringArray& labels) -> MacroSixKnob*
    {
        auto* knob = addKnob(frame, id, "Beats", x, y, w, h);
        if (knob != nullptr)
        {
            knob->setValueLabels(labels);
            knob->setVisible(false);
        }
        return knob;
    };

    auto* sends = card(0);
    auto* matrix = new SendMatrixComponent(apvts);
    sends->addAndMakeVisible(matrix);
    matrix->setBounds(12, 32, 200, 178);
    ownedSendMatrix.reset(matrix);

    // DELAY (no Mix: the sends do the blending, Return sets the bus level).
    // Sync turns the Time knob into the musical Beats division; Range only
    // scales the free Time and is dimmed while synced.
    addChoice(card(1), "fxDelayType", "Type", 12, 32, 124);
    delaySyncToggle = addSyncToggle(card(1), "fxDelaySync", 140, 32, 72, 46);
    delayTimeControl = addKnob(card(1), "fxDelayTime", "Time", 12, 80, 62, 64);
    delayRangeControl = addKnob(card(1), "fxDelayRange", "Range", 80, 80, 62, 64);
    addKnob(card(1), "fxDelayTone", "Tone", 148, 80, 62, 64);
    addKnobRow(card(1), { { "fxDelayFeedback", "Feedback" },
                          { "fxDelayReturn", "Return" } }, 146);
    delayBeatsControl = addBeatsKnob(card(1), "fxDelaySync", 12, 80, 62, 64,
                                     { "OFF", "1/32", "1/16", "1/12", "1/8",
                                       "1/6", "3/16", "1/4", "1/3", "3/8",
                                       "1/2" });

    // REVERB (no Type choice: the engine has no reverb type parameter)
    addKnobRow(card(2), { { "fxVerbSize", "Size" },
                          { "fxVerbDecay", "Decay" },
                          { "fxVerbTone", "Tone" } }, 54);
    addKnobRow(card(2), { { "fxVerbVariation", "Variation" },
                          { "fxVerbReturn", "Return" } }, 122);

    // RING MOD: all four knobs (Freq, Return, Rate/Beats, Depth) in one row.
    addChoice(card(3), "fxRingWave", "Wave", 12, 32, 200);
    addChoice(card(3), "fxRingLfoWave", "LFO Wave", 12, 82, 96);
    ringSyncToggle = addSyncToggle(card(3), "fxRingLfoSync", 116, 82, 96, 46);
    const int ringGap = 6;
    const int ringKnobW = (224 - 24 - 3 * ringGap) / 4;
    const int ringKnobY = 132;
    int ringX = 12;
    addKnob(card(3), "fxRingFreq", "Freq", ringX, ringKnobY, ringKnobW, 64);
    ringX += ringKnobW + ringGap;
    addKnob(card(3), "fxRingReturn", "Return", ringX, ringKnobY, ringKnobW, 64);
    ringX += ringKnobW + ringGap;
    ringLfoRateControl = addKnob(card(3), "fxRingLfoRate", "Rate",
                                 ringX, ringKnobY, ringKnobW, 64);
    ringBeatsControl = addBeatsKnob(card(3), "fxRingLfoSync", ringX, ringKnobY,
                                    ringKnobW, 64,
                                    { "OFF", "4 BARS", "2 BARS", "1 BAR",
                                      "1/2 .", "1/2", "1/4 .", "1/2 T",
                                      "1/4", "1/8 .", "1/4 T", "1/8",
                                      "1/8 T", "1/16", "1/16 T", "1/32" });
    ringX += ringKnobW + ringGap;
    addKnob(card(3), "fxRingLfoDepth", "Depth", ringX, ringKnobY, ringKnobW, 64);

    // MASTER FILTER (inside MASTER INSERTS): the first stage of the master
    // chain in lxr_entropia.c, before drive and compressor. Compact card to
    // the left of Drive and Compressor.
    auto* filterCard = addCard("FILTER", 12, 32, 216, 180, ownedMasterInserts.get());
    filterCard->setPrimarySection(true);
    auto filterInfo = std::make_unique<Label>();
    filterInfo->setText("LP left of centre (low-pass, cuts highs)\n"
                        "HP right of centre (high-pass, cuts lows)",
                        dontSendNotification);
    filterInfo->setFont(Font(klangfont::options(9.5f)));
    filterInfo->setColour(Label::textColourId, color::text::labelGray);
    filterInfo->setJustificationType(Justification::centredLeft);
    filterInfo->setInterceptsMouseClicks(false, false);
    filterCard->addAndMakeVisible(*filterInfo);
    filterInfo->setBounds(10, 38, 196, 28);
    controls.push_back(std::move(filterInfo));
    addKnobRow(filterCard, { { "fxFilter", "Filter" },
                             { "fxFilterReso", "Reso" } }, 78);
    for (auto& control : controls)
        if (auto* knob = dynamic_cast<MacroSixKnob*> (control.get()))
            if (knob->getParameterId() == "fxFilter")
                knob->setZeroMarkerValue (64.0); // default = filter bypassed

    // DRIVE (inside MASTER INSERTS): Type + two knobs in row 1, three knobs
    // in row 2 so the card stays compact.
    addChoice(card(4), "fxDriveType", "Type", 12, 32, 80);
    addKnob(card(4), "fxDriveAmount", "Drive", 98, 32, 50, 56);
    addKnob(card(4), "fxDriveColor", "Color", 154, 32, 50, 56);
    addKnobRow(card(4), { { "fxDriveTone", "Tone" },
                          { "fxDriveLevel", "Level" },
                          { "fxDriveMix", "Mix" } }, 104);

    // COMPRESSOR (inside MASTER INSERTS): Ratio + two knobs in row 1, three
    // knobs in row 2.
    addChoice(card(5), "fxCompRatio", "Ratio", 12, 32, 80);
    addKnob(card(5), "fxCompAttack", "Attack", 98, 32, 50, 56);
    addKnob(card(5), "fxCompRelease", "Release", 154, 32, 50, 56);
    addKnobRow(card(5), { { "fxCompThresh", "Threshold" },
                          { "fxCompGain", "Gain" },
                          { "fxCompMix", "Mix" } }, 104);

    updateSyncUi();

    setInterceptsMouseClicks(true, true);
    setSize(kPageWidth, kBodyHeight);
}

void FxOverlay::updateSyncUi()
{
    // LfoSyncToggle updates its own state before its callback fires; the raw
    // APVTS value can still be the previous one at that moment.
    const bool delaySynced = delaySyncToggle != nullptr ? delaySyncToggle->isSyncOn() : false;
    const bool ringSynced = ringSyncToggle != nullptr ? ringSyncToggle->isSyncOn() : false;

    if (delayTimeControl != nullptr)
        delayTimeControl->setVisible(! delaySynced);
    if (delayRangeControl != nullptr)
    {
        delayRangeControl->setEnabled(! delaySynced);
        delayRangeControl->setAlpha(delaySynced ? 0.35f : 1.0f);
    }
    if (delayBeatsControl != nullptr)
    {
        delayBeatsControl->setVisible(delaySynced);
        if (delaySynced && delayTimeControl != nullptr)
            delayBeatsControl->setBounds(delayTimeControl->getBounds());
    }

    if (ringLfoRateControl != nullptr)
        ringLfoRateControl->setVisible(! ringSynced);
    if (ringBeatsControl != nullptr)
    {
        ringBeatsControl->setVisible(ringSynced);
        if (ringSynced && ringLfoRateControl != nullptr)
            ringBeatsControl->setBounds(ringLfoRateControl->getBounds());
    }
}

void FxOverlay::paint(Graphics& g)
{
    g.fillAll(color::bg::saturnBlack);
}

void FxOverlay::refreshVoiceEngines()
{
    if (auto* matrix = dynamic_cast<SendMatrixComponent*> (ownedSendMatrix.get()))
        matrix->refreshVoiceEngines();
}

void FxOverlay::paintOverChildren(Graphics& g)
{
    if (! editorUsesNewTheme() || klangtheme::creamBase)
        return;
    const auto colour = klangtheme::midDarkBase
                            ? klangtheme::sectionHighlight::midDarkTint
                            : klangtheme::sectionHighlight::darkTint;
    const float alpha = klangtheme::midDarkBase
                            ? klangtheme::sectionHighlight::midDarkAlpha
                            : klangtheme::sectionHighlight::darkAlpha;
    auto tint = [&g, colour, alpha](juce::Component* frame)
    {
        if (frame == nullptr)
            return;
        g.setColour(colour.withAlpha(alpha));
        g.fillRoundedRectangle(frame->getBounds().toFloat(),
                               klangtheme::geometry::radiusPanel);
    };
    // Primary FX sections: SENDS and the MASTER INSERTS block.
    if (! cards.empty())
        tint(cards[0].get());
    tint(ownedMasterInserts.get());
}

MacroSixSectionFrame* FxOverlay::addCard(const String& title, int x, int y,
                                         int w, int h,
                                         Component* parent)
{
    auto frame = std::make_unique<MacroSixSectionFrame>(title);
    frame->setInterceptsMouseClicks(false, true);
    (parent != nullptr ? *parent : panel).addAndMakeVisible(*frame);
    frame->setBounds(x, y, w, h);
    auto* raw = frame.get();
    cards.push_back(std::move(frame));
    return raw;
}

MacroSixSectionFrame* FxOverlay::card(int index)
{
    return cards[(size_t) index].get();
}

void FxOverlay::addChoice(MacroSixSectionFrame* frame, const String& id,
                          const String& caption, int x, int y, int w)
{
    auto c = std::make_unique<MacroSixChoice>(apvts, id, caption);
    c->setSortedItems(true);
    schlag::tooltips::apply (*c, id);
    frame->addAndMakeVisible(*c);
    c->setBounds(x, y, w, 46);
    controls.push_back(std::move(c));
}

MacroSixKnob* FxOverlay::addKnob(MacroSixSectionFrame* frame, const String& id,
                                 const String& caption, int x, int y, int w, int h)
{
    auto c = std::make_unique<MacroSixKnob>(
        apvts, id, caption, MacroSixKnobStyle::Rotary);
    auto* raw = c.get();
    schlag::tooltips::apply (*c, id);
    frame->addAndMakeVisible(*c);
    c->setBounds(x, y, w, h);
    controls.push_back(std::move(c));
    return raw;
}

void FxOverlay::addKnobRow(MacroSixSectionFrame* frame,
                           std::initializer_list<std::pair<const char*, const char*>> row,
                           int y)
{
    const int gap = 6;
    const int knobW = (frame->getWidth() - 24 - 2 * gap) / 3;
    const int count = (int) row.size();
    const int total = count * knobW + (count - 1) * gap;
    const int startX = count >= 3 ? 12
                                  : jmax(12, (frame->getWidth() - total) / 2);
    int i = 0;
    for (const auto& item : row)
    {
        addKnob(frame, item.first, item.second,
                startX + i * (knobW + gap), y, knobW, 64);
        ++i;
    }
}

PowerToggle::PowerToggle(AudioProcessorValueTreeState& state,
                         const String& paramIdIn)
    : apvts(state), paramId(paramIdIn)
{
    const bool fx = paramId == "fxOn";
    setTitle(fx ? "FX page power" : "SEQ page power");
    setDescription(fx ? "Enable or bypass the FX section"
                      : "Enable or bypass the sequencer");
    if (auto* p = state.getParameter(paramId))
    {
        attachment = std::make_unique<ParameterAttachment>(
            *p,
            [this](float v)
            {
                on = v > 0.5f;
                repaint();
            },
            nullptr);
        attachment->sendInitialUpdate();
    }
    setMouseCursor(MouseCursor::PointingHandCursor);
    schlag::tooltips::apply (*this, paramId);
}

void PowerToggle::paint(Graphics& g)
{
    // KLANG mod-matrix slot style: just a short vertical status bar,
    // about the height of the title text (no frame, minimal top/bottom).
    const auto r = getLocalBounds().toFloat();
    const float barWidth = 4.0f;
    const float barHeight = 12.0f;
    const auto bar = Rectangle<float>(barWidth, barHeight)
                         .withCentre(r.getCentre());
    g.setColour(on ? color::indicator::ink : color::border::dashed);
    g.fillRoundedRectangle(bar, 1.0f);
}

void PowerToggle::mouseDown(const MouseEvent&)
{
    toggle();
}

void PowerToggle::toggle()
{
    if (attachment != nullptr)
        attachment->setValueAsCompleteGesture(on ? 0.0f : 1.0f);
}

bool PowerToggle::activateWithKey(const juce::KeyPress& key)
{
    if (! isActivateKey(key) || attachment == nullptr)
        return false;
    toggle();
    return true;
}

bool PowerToggle::arrowStep(int delta)
{
    if (delta == 0 || attachment == nullptr)
        return false;
    toggle();
    return true;
}

std::unique_ptr<juce::AccessibilityHandler>
PowerToggle::createAccessibilityHandler()
{
    const bool fx = paramId == "fxOn";
    return polyui::makeActionAccessibility(
        *this, juce::AccessibilityRole::toggleButton,
        [this] { toggle(); },
        [fx] { return fx ? juce::String("FX page power")
                         : juce::String("SEQ page power"); },
        [fx] { return fx ? juce::String("Enable or bypass the FX section")
                         : juce::String("Enable or bypass the sequencer"); },
        [this] { return on ? juce::String("On") : juce::String("Off"); },
        true, [this] { return on; });
}
