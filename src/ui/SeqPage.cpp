#include "SeqPage.h"

#include <algorithm>
#include <utility>

using namespace juce;
using namespace klangtheme;
using namespace polyui;
using namespace schlagui;

PatternPage::PatternPage(AudioProcessorValueTreeState& state,
                         SchlagController* controllerIn)
    : apvts(state), controller(controllerIn)
{
    onToggle = std::make_unique<MacroSixToggle>(apvts, "seqOn", "");
    onToggle->setLabelVisible(false);
    addAndMakeVisible(*onToggle);
    onToggle->setBounds(0, 4, 84, 26);

    patternLabel.setText("PATTERN 01", dontSendNotification);
    patternLabel.setFont(Font(klangfont::options(
        designtokens::typography::heading, Font::bold)));
    patternLabel.setColour(Label::textColourId, color::text::primaryWhite);
    patternLabel.setJustificationType(Justification::centredLeft);
    patternLabel.setInterceptsMouseClicks(false, false);
    addAndMakeVisible(patternLabel);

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
    setupButton(duplicateButton, "DUPLICATE x2");
    setupButton(halveButton, "HALVE /2");
    setupButton(undoButton, "UNDO");
    setupButton(redoButton, "REDO");
    setupButton(playButton, "PLAY");
    setupButton(recButton, "REC");
    setupButton(resetButton, "RESET");

    prevButton.setBounds(96, 4, 26, 26);
    patternLabel.setBounds(126, 4, 100, 26);
    nextButton.setBounds(230, 4, 26, 26);
    duplicateButton.setBounds(268, 4, 90, 26);
    halveButton.setBounds(366, 4, 78, 26);
    undoButton.setBounds(452, 4, 44, 26);
    redoButton.setBounds(502, 4, 44, 26);
    playButton.setBounds(554, 4, 62, 26);
    recButton.setBounds(622, 4, 58, 26);
    resetButton.setBounds(56, 232, 48, 18);

    prevButton.onClick = [this]
    {
        patternIndex = (patternIndex + 63) % 64;
        if (auto* model = activeModel())
        {
            model->requestPattern(patternIndex);
            refreshFromModel();
        }
        updatePatternLabel();
        prevButton.flashFor(120);
        playhead = 0;
        repaint();
    };
    nextButton.onClick = [this]
    {
        patternIndex = (patternIndex + 1) % 64;
        if (auto* model = activeModel())
        {
            model->requestPattern(patternIndex);
            refreshFromModel();
        }
        updatePatternLabel();
        nextButton.flashFor(120);
        playhead = 0;
        repaint();
    };
    auto patternAction = [this](MacroSixPushButton& button, auto&& fn)
    {
        button.onClick = [this, &button, fn = std::forward<decltype(fn)>(fn)]
        {
            if (auto* model = activeModel())
            {
                {
                    std::lock_guard<std::mutex> lock(model->getMutex());
                    auto& pat = model->pattern(patternIndex);
                    fn(pat);
                    cached = pat;
                    model->markDirty(patternIndex);
                }
                repaint();
            }
            button.flashFor(120);
        };
    };
    patternAction(duplicateButton, [](schlag::PatternBytes& p) { schlag::doublePattern(p); });
    patternAction(halveButton, [](schlag::PatternBytes& p) { schlag::halvePattern(p); });
    patternAction(resetButton, [](schlag::PatternBytes& p) { schlag::clearPattern(p); });
    undoButton.onClick = [this] { undoButton.flashFor(120); };
    redoButton.onClick = [this] { redoButton.flashFor(120); };
    playButton.onClick = [this]
    {
        playing = ! playing;
        playButton.setToggleState(playing, dontSendNotification);
        if (controller != nullptr)
            controller->setTransportPlaying(playing);
        if (playing)
            startTimerHz(12);
        else
            stopTimer();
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
    for (int i = 0; i < (int) detailTabs.size(); ++i)
    {
        if (i < 5)
            detailTabs[(size_t) i]->setBounds(0, 252 + i * 30, 104, 28);
        else if (i == 5)
            detailTabs[(size_t) i]->setBounds(112, 426, 76, 28);
        else
            detailTabs[(size_t) i]->setBounds(192, 426, 76, 28);
    }
    detailTabs[0]->setToggleState(true, dontSendNotification);

    lock1Choice = std::make_unique<MacroSixChoice>(
        apvts, "lock1Dest", "Parameter");
    addAndMakeVisible(*lock1Choice);
    lock1Choice->setBounds(276, 408, 200, 46);
    lock2Choice = std::make_unique<MacroSixChoice>(
        apvts, "lock2Dest", "Parameter");
    addChildComponent(*lock2Choice);
    lock2Choice->setBounds(276, 408, 200, 46);
    updateLockChooser();

    if (auto* model = activeModel())
    {
        // Plugin mode: mirrored from the shared PatternModel, nothing mocked.
        refreshFromModel();
        mutes.fill(false);
        solos.fill(false);
        model->mutes.store(0);
        playing = controller->isTransportPlaying();
        playButton.setToggleState(playing, dontSendNotification);
        if (playing)
            startTimerHz(12);
        recording = controller->isRecording();
        recButton.setToggleState(recording, dontSendNotification);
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

void PatternPage::paint(Graphics& g)
{
    g.fillAll(color::bg::saturnBlack);

    const float cellW = (float) gridW / 64.0f;

    // Bar headings.
    g.setFont(Font(klangfont::options(9.0f)));
    g.setColour(color::text::mutedGray);
    for (int bar = 0; bar < 4; ++bar)
        g.drawText("BAR " + String(bar + 1),
                   gridX + roundToInt(bar * 16 * cellW) + 2, 36, 60, 12,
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
        g.setColour(t == selectedTrack ? color::text::primaryWhite
                                       : (silenced ? color::text::mutedGray
                                                   : color::text::labelGray));
        g.drawText(trackNames[t], 2, y, 52, laneH,
                   Justification::centredLeft, false);

        auto drawSmallToggle = [&](int x, const String& text, bool active)
        {
            const auto r = Rectangle<int>(x, y + 4, 16, 16);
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
        drawSmallToggle(54, "S", soloed);
        drawSmallToggle(72, "M", muted);

        // Length box.
        const auto lenRect = Rectangle<int>(90, y + 4, 18, 16);
        g.setColour(color::surface::controlWell);
        g.fillRoundedRectangle(lenRect.toFloat(), 3.0f);
        g.setColour(color::border::hairline);
        g.drawRoundedRectangle(lenRect.toFloat().reduced(0.5f), 3.0f,
                               geometry::strokeHairline);
        g.setFont(Font(klangfont::options(9.0f, Font::bold)));
        g.setColour(color::text::primaryWhite);
        g.drawText(String(lengthAt(t)), lenRect,
                   Justification::centred, false);

        for (int s = 0; s < 64; ++s)
        {
            const auto cell = Rectangle<float>(
                gridX + s * cellW + 0.5f, y + 2.0f,
                cellW - 1.0f, laneH - 4.0f);
            const bool on = isOn(t, s);
            const bool inside = s < lengthAt(t);

            if (on)
            {
                const float v = (float) velocityAt(t, s) / 127.0f;
                const float alpha = silenced ? 0.30f : 0.45f + 0.55f * v;
                g.setColour(color::indicator::ink.withAlpha(alpha));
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

            if (playing && playhead == s)
            {
                g.setColour(color::text::primaryWhite);
                g.drawRoundedRectangle(cell.expanded(0.5f), 1.5f, 1.2f);
            }
        }
    }

    // Bar separators.
    g.setColour(color::border::hairline);
    for (int bar = 1; bar < 4; ++bar)
    {
        const int x = gridX + roundToInt(bar * 16 * cellW);
        g.drawVerticalLine(x, (float) lanesY, (float) (lanesY + 7 * laneH));
    }

    // Selected track name next to the detail tabs (top of the left column).
    g.setFont(Font(klangfont::options(
        designtokens::typography::heading, Font::bold)));
    g.setColour(color::text::primaryWhite);
    g.drawText(trackNames[selectedTrack], 0, 232, 54, 18,
               Justification::centredLeft, false);

    // Detail lane well.
    const auto well = Rectangle<int>(gridX, detailY, gridW, detailH).toFloat();
    g.setColour(color::surface::panel);
    g.fillRoundedRectangle(well, geometry::radiusPanel);
    g.setColour(color::border::hairline);
    g.drawRoundedRectangle(well.reduced(0.5f), geometry::radiusPanel,
                           geometry::strokeHairline);

    g.setColour(color::border::hairline);
    for (int bar = 1; bar < 4; ++bar)
    {
        const int x = gridX + roundToInt(bar * 16 * cellW);
        g.drawVerticalLine(x, (float) detailY, (float) (detailY + detailH));
    }

    const float maxBarH = (float) detailH - 16.0f;
    for (int s = 0; s < 64; ++s)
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
}

void PatternPage::mouseDown(const MouseEvent& e)
{
    const int track = trackAt(e.y);
    if (track >= 0)
    {
        if (e.x >= 54 && e.x < 70)
        {
            solos[(size_t) track] = ! solos[(size_t) track];
            updateModelMutes();
            repaint();
            return;
        }
        if (e.x >= 72 && e.x < 88)
        {
            mutes[(size_t) track] = ! mutes[(size_t) track];
            updateModelMutes();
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
            paintValue = isOn(track, step) ? 0 : 1;
            applyStep(track, step);
            repaint();
            return;
        }
    }

    if (e.x >= gridX && e.x < gridX + gridW
        && e.y >= detailY && e.y < detailY + detailH)
    {
        const int step = stepAt(e.x);
        if (detailTab == 0 && step >= 0 && isOn(selectedTrack, step))
        {
            const float v = jlimit(
                1.0f, 127.0f,
                ((float) (detailY + detailH - 8) - (float) e.y)
                    / ((float) detailH - 16.0f) * 127.0f);
            if (auto* model = activeModel())
            {
                std::lock_guard<std::mutex> lock(model->getMutex());
                auto& pat = model->pattern(patternIndex);
                schlag::StepData d = schlag::getStep(pat, selectedTrack, step);
                d.velocity = (uint8_t) jlimit(1.0f, 127.0f, v);
                schlag::setStep(pat, selectedTrack, step, d);
                cached = pat;
                model->markDirty(patternIndex);
            }
            else
            {
                velocities[(size_t) selectedTrack][(size_t) step] = (uint8_t) v;
            }
            repaint();
        }
    }
}

void PatternPage::mouseDrag(const MouseEvent& e)
{
    if (paintValue < 0)
        return;
    const int track = trackAt(e.y);
    const int step = stepAt(e.x);
    if (track >= 0 && step >= 0
        && step < lengthAt(track))
    {
        selectedTrack = track;
        applyStep(track, step);
        repaint();
    }
}

void PatternPage::mouseUp(const MouseEvent&) { paintValue = -1; }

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
    const float cellW = (float) gridW / 64.0f;
    return jlimit(0, 63, (int) ((float) (x - gridX) / cellW));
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

void PatternPage::applyStep(int track, int step)
{
    if (auto* model = activeModel())
    {
        std::lock_guard<std::mutex> lock(model->getMutex());
        auto& pat = model->pattern(patternIndex);
        bool changed = false;
        if (paintValue > 0)
        {
            if (! schlag::stepOn(pat, track, step))
            {
                schlag::toggleStep(pat, track, step);
                changed = true;
            }
            schlag::StepData d = schlag::getStep(pat, track, step);
            if (d.velocity == 0)
            {
                d.velocity = 108;
                schlag::setStep(pat, track, step, d);
                changed = true;
            }
        }
        else
        {
            if (schlag::stepOn(pat, track, step))
            {
                schlag::toggleStep(pat, track, step);
                changed = true;
            }
        }
        cached = pat;
        if (changed)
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
    patternLabel.setText("PATTERN " + String(patternIndex + 1).paddedLeft('0', 2),
                         dontSendNotification);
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
        const bool running = model->isRunning();
        playing = controller->isTransportPlaying() || running;
        playhead = running ? (int) model->stepIndex(selectedTrack) : 0;
        playButton.setToggleState(playing, dontSendNotification);
        if (! playing)
            stopTimer();
        updatePatternLabel();
        repaint();
        return;
    }

    if (! playing)
        return;
    playhead = (playhead + 1) % 64;
    repaint();
}
