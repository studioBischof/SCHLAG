#include "FxPage.h"

using namespace juce;
using namespace klangtheme;
using namespace polyui;
using namespace schlagui;

// 3 buses x 6 voices send matrix, painted as a compact visual placeholder.
void SendMatrixComponent::paint(Graphics& g)
{
    static const char* voiceLabels[6] = { "D1", "D2", "D3", "SN", "CY", "HH" };
    static const char* busLabels[3] = { "DLY", "RNG", "REV" };
    static const int values[3][6] = {
        { 72, 24, 38, 18, 12, 30 },
        {  8, 34,  6, 14, 24, 10 },
        { 28, 46, 18, 38, 14, 22 },
    };

    const int w = getWidth();
    const int labelW = 30;
    const int cellW = (w - labelW) / 6;

    g.setFont(Font(klangfont::options(9.0f, Font::bold)));
    g.setColour(color::text::mutedGray);
    for (int v = 0; v < 6; ++v)
        g.drawText(voiceLabels[v],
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
            const float fillW = (float) trackW * (float) values[row][v] / 127.0f;
            if (fillW > 0.5f)
            {
                g.setColour(color::indicator::ink);
                g.fillRoundedRectangle((float) x, (float) trackY - 1.0f,
                                       fillW, 2.0f, 1.0f);
                g.fillRoundedRectangle((float) x + fillW - 1.5f,
                                       (float) trackY - 4.0f, 3.0f, 8.0f, 1.0f);
            }
        }
    }
}

FxOverlay::FxOverlay(AudioProcessorValueTreeState& state,
                     std::function<void()> onCloseIn)
    : apvts(state), onClose(std::move(onCloseIn))
{
    addAndMakeVisible(panel);
    panel.setBounds(0, 0, kPageWidth, kBodyHeight);

    titleLabel.setText("FX", dontSendNotification);
    titleLabel.setFont(Font(klangfont::options(15.0f, Font::bold)));
    titleLabel.setColour(Label::textColourId, polytheme::accent);
    titleLabel.getProperties().set("polyCaption", true);
    titleLabel.setJustificationType(Justification::centredLeft);
    panel.addAndMakeVisible(titleLabel);
    const float fxTitleW = GlyphArrangement::getStringWidth(
        Font(klangfont::options(15.0f, Font::bold)), "FX");
    titleLabel.setBounds(0, 10, roundToInt(fxTitleW) + 14, 28);

    auto addToggle = [this](const String& id, int x, int y, int w, int h)
    {
        auto t = std::make_unique<MacroSixToggle>(apvts, id, "");
        t->setLabelVisible(false);
        panel.addAndMakeVisible(*t);
        t->setBounds(x, y, w, h);
        controls.push_back(std::move(t));
    };
    addToggle("fxOn", roundToInt(fxTitleW) + 20, 10, 90, 28);

    // Card grid: 3 columns (same 224 px / 16 px grid as the voice sections)
    // + master footer, no outer page frame or extra margin.
    addCard("SENDS", 0, 48);
    addCard("DELAY", 240, 48);
    addCard("REVERB", 480, 48);
    addCard("RING MOD", 0, 272, 224, 264);

    // Drive and compressor are master inserts: every voice passes through
    // them. Frame them together to separate them from the send effects.
    auto masterInserts = std::make_unique<MacroSixSectionFrame>(
        "MASTER INSERTS");
    masterInserts->setInterceptsMouseClicks(false, true);
    panel.addAndMakeVisible(*masterInserts);
    masterInserts->setBounds(240, 272, 464, 264);
    addCard("DRIVE", 12, 32, 216, 216, masterInserts.get());
    addCard("COMPRESSOR", 236, 32, 216, 216, masterInserts.get());
    ownedMasterInserts = std::move(masterInserts);

    auto* sends = card(0);
    auto* matrix = new SendMatrixComponent();
    sends->addAndMakeVisible(matrix);
    matrix->setBounds(12, 32, 200, 178);
    ownedSendMatrix.reset(matrix);

    // DELAY (no Mix: the sends do the blending, Return sets the bus level)
    addChoice(card(1), "fxDelayType", "Type", 12, 32, 200);
    addKnobRow(card(1), { { "fxDelayTime", "Time" },
                          { "fxDelayRange", "Range" },
                          { "fxDelayTone", "Tone" } }, 80);
    addKnobRow(card(1), { { "fxDelayFeedback", "Feedback" },
                          { "fxDelayReturn", "Return" } }, 146);

    // REVERB
    addChoice(card(2), "fxVerbType", "Type", 12, 32, 200);
    addKnobRow(card(2), { { "fxVerbSize", "Size" },
                          { "fxVerbDecay", "Decay" },
                          { "fxVerbTone", "Tone" } }, 80);
    addKnobRow(card(2), { { "fxVerbVariation", "Variation" },
                          { "fxVerbReturn", "Return" } }, 146);

    // RING MOD
    addChoice(card(3), "fxRingWave", "Wave", 12, 32, 200);
    addChoice(card(3), "fxRingLfoWave", "LFO Wave", 12, 82, 96);
    addChoice(card(3), "fxRingLfoSync", "Sync", 116, 82, 96);
    addKnobRow(card(3), { { "fxRingFreq", "Freq" },
                          { "fxRingReturn", "Return" },
                          { "fxRingLfoRate", "LFO Rate" } }, 130);
    addKnobRow(card(3), { { "fxRingLfoDepth", "LFO Depth" } }, 196);

    // DRIVE (inside MASTER INSERTS)
    addChoice(card(4), "fxDriveType", "Type", 12, 32, 192);
    addKnobRow(card(4), { { "fxDriveAmount", "Drive" },
                          { "fxDriveColor", "Color" },
                          { "fxDriveTone", "Tone" } }, 80);
    addKnobRow(card(4), { { "fxDriveLevel", "Level" },
                          { "fxDriveBias", "Bias" },
                          { "fxDriveMix", "Mix" } }, 146);

    // COMPRESSOR (inside MASTER INSERTS)
    addChoice(card(5), "fxCompRatio", "Ratio", 12, 32, 192);
    addKnobRow(card(5), { { "fxCompAttack", "Attack" },
                          { "fxCompRelease", "Release" },
                          { "fxCompThresh", "Threshold" } }, 80);
    addKnobRow(card(5), { { "fxCompGain", "Gain" },
                          { "fxCompKnee", "Knee" },
                          { "fxCompMix", "Mix" } }, 146);

    setInterceptsMouseClicks(true, true);
    setSize(kPageWidth, kBodyHeight);
}

void FxOverlay::paint(Graphics& g)
{
    g.fillAll(color::bg::saturnBlack);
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
    frame->addAndMakeVisible(*c);
    c->setBounds(x, y, w, 46);
    controls.push_back(std::move(c));
}

void FxOverlay::addKnob(MacroSixSectionFrame* frame, const String& id,
                        const String& caption, int x, int y, int w, int h)
{
    auto c = std::make_unique<MacroSixKnob>(
        apvts, id, caption, MacroSixKnobStyle::Rotary);
    frame->addAndMakeVisible(*c);
    c->setBounds(x, y, w, h);
    controls.push_back(std::move(c));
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
                         const String& paramId)
{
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
    if (attachment != nullptr)
        attachment->setValueAsCompleteGesture(on ? 0.0f : 1.0f);
}
