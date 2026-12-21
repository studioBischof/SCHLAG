// SCHLAGRender - headless render / smoke / snapshot harness (console app).
//
// Modes:
//   SCHLAGRender --engine
//       Engine-only smoke: every trigger voice 0..6 renders a non-silent peak.
//   SCHLAGRender --smoke <out.wav | -> [midiNote]
//       Plays one MIDI note (default 36 = Drum 1) through the real processor
//       at 48 kHz / 512 samples and prints peak / RMS.
//   SCHLAGRender --seq <out.wav | -> [bpm]
//       Programs a simple four-on-the-floor plus hi-hat pattern, starts the
//       internal transport and renders two bars; checks that the sequencer
//       fired triggers.
//   SCHLAGRender --state
//       getStateInformation -> setStateInformation roundtrip (parameters +
//       patterns) between two processor instances.
//   SCHLAGRender --snapshot <prefix>
//       Renders the editor snapshots (Dark + Cream) like the mockup does.
//   SCHLAGRender --logo <out.png> [scale]
//       Renders the vectorised SCHLAG logo on the template canvas (261 x 129).

#include "PluginProcessor.h"
#include "SchlagData.h"
#include "engine/LxrEngine.h"
#include "ui/BrowserPopup.h"
#include "ui/SchlagEditorComponent.h"
#include "ui/SchlagLogo.h"
#include "ui/Snapshot.h"

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_graphics/juce_graphics.h>

#include <cmath>
#include <cstring>
#include <iostream>
#include <memory>
#include <string_view>
#include <vector>

namespace
{
constexpr double kSampleRate = 48000.0;
constexpr int kBlockSize = 512;

bool writeWav (const juce::String& path, const std::vector<float>& interleaved, int numChannels, double sampleRate)
{
    if (path == "-" || path.isEmpty())
        return true;

    const juce::File outFile (juce::File::isAbsolutePath (path)
                                  ? path
                                  : juce::File::getCurrentWorkingDirectory().getChildFile (path));
    outFile.deleteFile();
    std::unique_ptr<juce::FileOutputStream> stream (outFile.createOutputStream());
    if (stream == nullptr)
        return false;

    juce::WavAudioFormat wavFormat;
    std::unique_ptr<juce::AudioFormatWriter> writer (
        wavFormat.createWriterFor (stream.get(), sampleRate, (unsigned int) numChannels, 24, {}, 0));
    if (writer == nullptr)
        return false;
    stream.release();

    const int frames = (int) (interleaved.size() / (size_t) numChannels);
    juce::AudioBuffer<float> buffer (numChannels, frames);
    for (int ch = 0; ch < numChannels; ++ch)
        for (int i = 0; i < frames; ++i)
            buffer.setSample (ch, i, interleaved[(size_t) i * (size_t) numChannels + (size_t) ch]);

    writer->writeFromAudioSampleBuffer (buffer, 0, frames);
    writer.reset();
    std::cout << "Wrote " << outFile.getFullPathName() << "\n";
    return true;
}

// ---------------------------------------------------------------------------
int runEngineSmoke()
{
    // The engine is a process-wide singleton: re-init for every voice.
    double totalPeak = 0.0;
    bool ok = true;
    for (int v = 0; v < 7; ++v)
    {
        LxrEngine engine;
        engine.init();
        engine.noteOn ((uint8_t) v, 60, 127);

        std::array<float, LxrEngine::kBlockFrames> l {}, r {}, l2 {}, r2 {};
        double peak = 0.0;
        const int blocks = (int) (LxrEngine::kEngineRate / (double) LxrEngine::kBlockFrames);
        for (int b = 0; b < blocks; ++b)
        {
            engine.render (l.data(), r.data(), l2.data(), r2.data());
            for (int i = 0; i < LxrEngine::kBlockFrames; ++i)
            {
                peak = std::max (peak, (double) std::abs (l[(size_t) i]));
                peak = std::max (peak, (double) std::abs (r[(size_t) i]));
                peak = std::max (peak, (double) std::abs (l2[(size_t) i]));
                peak = std::max (peak, (double) std::abs (r2[(size_t) i]));
            }
        }
        std::cout << "voice " << v << " peak=" << peak << "\n";
        if (! (peak > 0.001) || ! std::isfinite (peak))
            ok = false;
        totalPeak = std::max (totalPeak, peak);
    }
    std::cout << "total peak=" << totalPeak << "\n";
    std::cout << "SCHLAGRender: " << (ok ? "OK" : "FAILED") << "\n";
    return ok ? 0 : 2;
}

// ---------------------------------------------------------------------------
int runSmoke (const juce::String& outPath, int midiNote)
{
    auto processor = std::make_unique<SchlagAudioProcessor>();
    processor->setPlayConfigDetails (0, 2, kSampleRate, kBlockSize);
    processor->prepareToPlay (kSampleRate, kBlockSize);

    juce::AudioBuffer<float> buffer (2, kBlockSize);
    juce::MidiBuffer midi;
    const int blocks = (int) (kSampleRate * 2.0 / kBlockSize);

    std::vector<float> interleaved;
    interleaved.reserve ((size_t) blocks * (size_t) kBlockSize * 2);
    float peak = 0.0f;
    double rmsSum = 0.0;

    for (int b = 0; b < blocks; ++b)
    {
        midi.clear();
        if (b == 0)
            midi.addEvent (juce::MidiMessage::noteOn (1, midiNote, (juce::uint8) 100), 0);

        buffer.clear();
        processor->processBlock (buffer, midi);

        peak = std::max (peak, buffer.getMagnitude (0, 0, kBlockSize));
        rmsSum += (double) buffer.getRMSLevel (0, 0, kBlockSize);
        for (int i = 0; i < kBlockSize; ++i)
        {
            interleaved.push_back (buffer.getSample (0, i));
            interleaved.push_back (buffer.getSample (1, i));
        }
    }

    const double rms = rmsSum / (double) blocks;
    std::cout << "smoke note=" << midiNote << " peak=" << peak << " rms=" << rms << "\n";

    if (! writeWav (outPath, interleaved, 2, kSampleRate))
        return 2;

    const bool ok = peak > 0.001f && std::isfinite (peak) && std::isfinite (rms);
    return ok ? 0 : 2;
}

// ---------------------------------------------------------------------------
int runSeq (const juce::String& outPath, double bpm)
{
    auto processor = std::make_unique<SchlagAudioProcessor>();
    processor->setPlayConfigDetails (0, 2, kSampleRate, kBlockSize);
    processor->prepareToPlay (kSampleRate, kBlockSize);

    // Kick on every beat (steps 0,4,8,12), hi-hat closed on every step (track 5), snare on 2 and 4.
    {
        auto& model = *processor->getPatternModel();
        std::lock_guard<std::mutex> lock (model.getMutex());
        auto& pat = model.pattern (0);
        for (int s = 0; s < 16; ++s)
        {
            if (s % 4 == 0)
                schlag::toggleStep (pat, 0, s); // DRUM1
            schlag::toggleStep (pat, 5, s);     // CL HH
            if (s == 4 || s == 12)
                schlag::toggleStep (pat, 3, s); // SNARE
        }
        model.markDirty (0);
    }

    processor->selectPattern (0);
    processor->setTransportPlaying (true);

    const int blocksPerBeat = (int) std::lround (kSampleRate * 60.0 / bpm);
    const int blocks = (int) ((double) blocksPerBeat * 8.0); // two 4/4 bars
    juce::AudioBuffer<float> buffer (2, kBlockSize);
    juce::MidiBuffer midi;

    std::vector<float> interleaved;
    float peak = 0.0f;
    int triggeredEvents = 0;
    uint8_t seenMask = 0;

    for (int b = 0; b < blocks; ++b)
    {
        midi.clear();
        buffer.clear();
        processor->processBlock (buffer, midi);

        peak = std::max (peak, buffer.getMagnitude (0, 0, kBlockSize));
        const uint8_t fired = processor->getPatternModel()->firedTriggers();
        if (fired != 0)
        {
            ++triggeredEvents;
            seenMask |= fired;
        }

        for (int i = 0; i < kBlockSize; ++i)
        {
            interleaved.push_back (buffer.getSample (0, i));
            interleaved.push_back (buffer.getSample (1, i));
        }
    }

    std::cout << "seq bpm=" << bpm << " peak=" << peak
              << " triggeredBlocks=" << triggeredEvents
              << " triggerMask=" << (int) seenMask
              << " activePattern=" << (int) processor->getPatternModel()->activePattern() << "\n";

    if (! writeWav (outPath, interleaved, 2, kSampleRate))
        return 2;

    const bool ok = peak > 0.001f && triggeredEvents > 0
                    && (seenMask & ((1u << 0) | (1u << 3) | (1u << 5))) == ((1u << 0) | (1u << 3) | (1u << 5));
    return ok ? 0 : 2;
}

// ---------------------------------------------------------------------------
int runStateTest()
{
    auto a = std::make_unique<SchlagAudioProcessor>();

    auto setParamNormalized = [&a] (const juce::String& id, int value)
    {
        if (auto* p = a->getAPVTS().getParameter (id))
            p->setValueNotifyingHost (p->convertTo0to1 ((float) value));
    };
    setParamNormalized ("p8", 47);    // Drum 1 Coarse (raw 0..67 + 60)
    setParamNormalized ("p50", 90);   // Drum 1 Decay
    setParamNormalized ("masterVolume", 55);
    setParamNormalized ("fxDelayReturn", 100);
    setParamNormalized ("fxVerbDecay", 33);

    {
        auto& model = *a->getPatternModel();
        std::lock_guard<std::mutex> lock (model.getMutex());
        auto& pat = model.pattern (3);
        schlag::toggleStep (pat, 1, 7);
        schlag::toggleStep (pat, 2, 33);
        schlag::StepData d;
        d.velocity = 77;
        d.note = 64;
        d.prob = 80;
        d.flam = 2;
        d.shift = -3;
        schlag::setStep (pat, 4, 41, d);
        model.markDirty (3);
    }

    juce::MemoryBlock state;
    a->getStateInformation (state);

    auto b = std::make_unique<SchlagAudioProcessor>();
    b->setStateInformation (state.getData(), (int) state.getSize());

    int mismatches = 0;
    for (const char* id : { "p8", "p50", "masterVolume", "fxDelayReturn", "fxVerbDecay" })
    {
        auto* pa = a->getAPVTS().getRawParameterValue (id);
        auto* pb = b->getAPVTS().getRawParameterValue (id);
        if (pa == nullptr || pb == nullptr || std::abs (pa->load() - pb->load()) > 1e-4f)
        {
            std::cout << "param mismatch: " << id << "\n";
            ++mismatches;
        }
    }

    {
        std::lock_guard<std::mutex> lockA (a->getPatternModel()->getMutex());
        std::lock_guard<std::mutex> lockB (b->getPatternModel()->getMutex());
        if (a->getPatternModel()->pattern (3) != b->getPatternModel()->pattern (3))
        {
            std::cout << "pattern mismatch: nr 3\n";
            ++mismatches;
        }
        if (a->getPatternModel()->pattern (0) != b->getPatternModel()->pattern (0))
        {
            std::cout << "pattern mismatch: nr 0\n";
            ++mismatches;
        }
    }

    std::cout << "state bytes=" << state.getSize() << " mismatches=" << mismatches << "\n";
    return mismatches == 0 ? 0 : 2;
}

// ---------------------------------------------------------------------------
// Voice-mixer LED metering check: the engine's per-voice peak must stay 0 while
// idle and light exactly the mixer voice that is triggered by a MIDI note.
int runMeter()
{
    const int expectedVoice[7] = { 0, 1, 2, 3, 4, 5, 5 }; // MIDI notes 36..42
    int failures = 0;

    for (int note = 36; note <= 42; ++note)
    {
        auto processor = std::make_unique<SchlagAudioProcessor>();
        processor->setPlayConfigDetails (0, 2, kSampleRate, kBlockSize);
        processor->prepareToPlay (kSampleRate, kBlockSize);

        juce::AudioBuffer<float> buffer (2, kBlockSize);
        juce::MidiBuffer midi;

        auto processBlocks = [&] (int count, bool trigger, int noteNumber)
        {
            for (int b = 0; b < count; ++b)
            {
                midi.clear();
                if (trigger && b == 0)
                    midi.addEvent (juce::MidiMessage::noteOn (1, noteNumber, (juce::uint8) 100), 0);
                buffer.clear();
                processor->processBlock (buffer, midi);
            }
        };

        std::array<float, 6> peak {};
        auto accumulate = [&]
        {
            for (int i = 0; i < 6; ++i)
                peak[(size_t) i] = std::max (peak[(size_t) i], processor->getVoiceLevel (i));
        };

        // Idle: all LEDs dark.
        processBlocks (8, false, note);
        accumulate();
        float idle = 0.0f;
        for (float v : peak)
            idle = std::max (idle, v);

        // Trigger the note and watch a few blocks.
        peak.fill (0.0f);
        processBlocks (1, true, note);
        accumulate();
        processBlocks (19, false, note);
        accumulate();

        const int want = expectedVoice[note - 36];
        const float wanted = peak[(size_t) want];
        float others = 0.0f;
        for (int i = 0; i < 6; ++i)
            if (i != want)
                others = std::max (others, peak[(size_t) i]);

        std::cout << "meter note=" << note << " voice=" << want << " level=" << wanted
                  << " idle=" << idle << " otherMax=" << others << "\n";
        if (idle > 0.0f || wanted < 0.02f || others > 0.005f)
            ++failures;
    }

    // Short hit polling check (the editor polls at 20 Hz = every 50 ms): a short DR3
    // hit (note 38, default decay) must still be visible to a poll 50 ms later, then
    // fade out during the following half second.
    {
        auto processor = std::make_unique<SchlagAudioProcessor>();
        processor->setPlayConfigDetails (0, 2, kSampleRate, kBlockSize);
        processor->prepareToPlay (kSampleRate, kBlockSize);

        juce::AudioBuffer<float> buffer (2, kBlockSize);
        juce::MidiBuffer midi;

        auto processBlocks = [&] (int count)
        {
            for (int b = 0; b < count; ++b)
            {
                midi.clear();
                buffer.clear();
                processor->processBlock (buffer, midi);
            }
        };

        midi.addEvent (juce::MidiMessage::noteOn (1, 38, (juce::uint8) 100), 0);
        buffer.clear();
        processor->processBlock (buffer, midi);
        midi.clear();
        const float atHit = processor->getVoiceLevel (2);

        // ~50 ms of host blocks (4 x 512 @ 48 kHz = 42.7 ms): this is when the UI polls.
        processBlocks (4);
        const float after50 = processor->getVoiceLevel (2);

        // ~0.5 s later the held level must have decayed clearly.
        processBlocks (43);
        const float after550 = processor->getVoiceLevel (2);

        std::cout << "meter short-hit DR3: atHit=" << atHit << " after50ms=" << after50
                  << " after550ms=" << after550 << "\n";
        if (atHit < 0.02f || after50 < 0.02f || after550 >= after50)
            ++failures;
    }

    std::cout << "meter: " << (failures == 0 ? "OK" : "FAILED") << "\n";
    return failures == 0 ? 0 : 2;
}

// ---------------------------------------------------------------------------
// Preset manager: factory/library kits apply to the APVTS, user presets save
// and load, and the imported pattern sets load into the PatternModel.
int runPresetsTest()
{
    int failures = 0;
    auto check = [&failures] (bool ok, const char* what)
    {
        if (! ok)
        {
            std::cout << "presets FAIL: " << what << "\n";
            ++failures;
        }
    };

    const auto tempFolder = juce::File::getSpecialLocation (juce::File::tempDirectory)
                                .getChildFile ("schlag_preset_test");
    tempFolder.deleteRecursively();

    auto processor = std::make_unique<SchlagAudioProcessor>();
    schlag::PresetManager manager (tempFolder);
    const auto& list = manager.getPresets();

    int factoryCount = 0, libraryCount = 0, initCount = 0;
    for (const auto& info : list)
    {
        if (info.kind == schlag::PresetInfo::Kind::InitKit) ++initCount;
        else if (info.kind == schlag::PresetInfo::Kind::FactoryKit) ++factoryCount;
        else if (info.kind == schlag::PresetInfo::Kind::LibraryKit) ++libraryCount;
    }
    int lxr02Factory = 0, lxr01Factory = 0;
    for (const auto& info : list)
    {
        if (info.kind != schlag::PresetInfo::Kind::LibraryKit)
            continue;
        if (info.bank == "LXR02 Factory") ++lxr02Factory;
        if (info.bank == "LXR01 Factory") ++lxr01Factory;
    }
    std::cout << "presets: total=" << list.size() << " init=" << initCount
              << " elabs=" << factoryCount << " library=" << libraryCount
              << " (LXR02 Factory=" << lxr02Factory << ", LXR01 Factory=" << lxr01Factory << ")\n";
    check (initCount == 1 && factoryCount == 11 && libraryCount == 155, "preset counts");
    check (lxr02Factory == 85 && lxr01Factory == 29, "library bank display names");

    auto readP = [&processor] (const juce::String& id)
    {
        return processor->getAPVTS().getRawParameterValue (id)->load();
    };

    // Init Kit, then an ELABS kit, then a library kit: parameter values change.
    const int initIndex = 0;
    const int tekknoIndex = 1; // first ELABS kit
    const int libraryIndex = 1 + factoryCount;
    check (manager.loadPreset (initIndex, processor->getAPVTS()), "load init kit");
    const float initP50 = readP ("p50"); // Drum 1 Decay: Init Kit 21
    const float initP8 = readP ("p8");

    check (manager.loadPreset (tekknoIndex, processor->getAPVTS()), "load TEKKNO");
    const float tekknoP50 = readP ("p50"); // TEKKNO kit: Drum 1 Decay 42
    const float tekknoP8 = readP ("p8");   // TEKKNO kit: Coarse 31 -> raw 31 - 60 = -29
    check (std::abs (initP50 - 21.0f) < 0.5f, "init kit p50 = 21");
    check (std::abs (tekknoP50 - 42.0f) < 0.5f, "TEKKNO kit p50 = 42");
    check (std::abs (tekknoP8 - (-29.0f)) < 0.5f, "TEKKNO kit p8 offset mapping = -29");

    check (manager.loadPreset (libraryIndex, processor->getAPVTS()), "load library kit");
    const float libP50 = readP ("p50"); // first library kit (USER FM_Holz): 35
    std::cout << "presets: p50 init=" << initP50 << " tekkno=" << tekknoP50
              << " library=" << libP50 << " (p8 init=" << initP8 << " tekkno=" << tekknoP8 << ")\n";
    check (std::abs (libP50 - 35.0f) < 0.5f, "library kit p50 = 35");
    check (tekknoP50 != initP50 && libP50 != tekknoP50 && libP50 != initP50,
           "different kits give different values");

    // Save / load round-trip of a user preset (temp folder, never Documents).
    check (manager.loadPreset (initIndex, processor->getAPVTS()), "reload init kit");
    if (auto* p = processor->getAPVTS().getParameter ("p50"))
        p->setValueNotifyingHost (p->convertTo0to1 (77.0f));
    const float savedP50 = readP ("p50");
    const int userIndex = manager.saveUserPreset ("Round Trip Test", processor->getAPVTS());
    check (userIndex >= 0, "save user preset");
    check (tempFolder.getChildFile ("Round Trip Test.xml").existsAsFile(), "user preset file written");
    check (manager.loadPreset (initIndex, processor->getAPVTS()), "reload init before roundtrip");
    check ((int) std::lround ((double) readP ("p50")) != (int) std::lround ((double) savedP50),
           "init kit differs from saved preset");
    check (manager.loadPreset (userIndex, processor->getAPVTS()), "load user preset");
    check (std::abs (readP ("p50") - savedP50) < 1e-3f, "user preset restores p50");
    // a fresh manager over the same folder lists the user preset
    {
        schlag::PresetManager reloaded (tempFolder);
        bool found = false;
        for (const auto& info : reloaded.getPresets())
            if (info.kind == schlag::PresetInfo::Kind::UserPreset && info.name == "Round Trip Test")
                found = true;
        check (found, "rescan lists saved user preset");
    }
    tempFolder.deleteRecursively();

    // Pattern sets: load project 0 into the model, compare with the binary blob.
    auto* model = processor->getPatternModel();
    check (schlag::PresetManager::getProjectCount() == 7, "project count");
    int nonEmptyAfterLoad = 0;
    if (manager.loadProjectPatterns (0, *model))
    {
        std::lock_guard<std::mutex> lock (model->getMutex());
        for (int slot = 0; slot < schlag::kNumPatterns; ++slot)
            if (! schlag::isEmpty (model->pattern (slot)))
                ++nonEmptyAfterLoad;
    }
    std::cout << "presets: project0='" << schlag::PresetManager::getProjectName (0)
              << "' nonEmpty=" << nonEmptyAfterLoad << " expected="
              << schlag::PresetManager::getProjectNonEmptyPatterns (0) << "\n";
    check (nonEmptyAfterLoad == schlag::PresetManager::getProjectNonEmptyPatterns (0),
           "project 0 non-empty pattern count");

    std::cout << "presets: " << (failures == 0 ? "OK" : "FAILED") << "\n";
    return failures == 0 ? 0 : 2;
}

// ---------------------------------------------------------------------------
// Preset dropdown in plugin mode opens the same polyui::BrowserPopup the KLANG
// synthesizer uses (folder tree + entries), not a native PopupMenu.
int runPresetBrowserTest()
{
    auto processor = std::make_unique<SchlagAudioProcessor>();

    // SCHLAG's default theme slot is Mid-Dark.
    SchlagEditorComponent defaulted (processor->getAPVTS());
    const bool defaultIsMidDark = defaulted.getTheme() == polytheme::themeMidDark;
    if (! defaultIsMidDark)
        std::cout << "preset browser: default theme slot " << defaulted.getTheme()
                  << " (expected Mid-Dark)\n";

    SchlagEditorComponent component (processor->getAPVTS(), polytheme::themeMidDark, processor.get());
    component.setSize (component.getWidth(), component.getHeight());

    polyui::PresetComboBox* combo = nullptr;
    auto findCombo = [&combo] (juce::Component& c, auto&& self) -> void
    {
        for (auto* child : c.getChildren())
        {
            if (combo == nullptr)
                if (auto* cb = dynamic_cast<polyui::PresetComboBox*> (child))
                {
                    combo = cb;
                    return;
                }
            self (*child, self);
        }
    };
    findCombo (component, findCombo);
    if (combo == nullptr)
    {
        std::cout << "preset browser: combo not found\n";
        return 2;
    }

    const int items = combo->getNumItems();
    combo->showPopup(); // triggers onShowPopup -> showPresetMenu()

    polyui::BrowserPopup* browser = nullptr;
    auto findBrowser = [&browser] (juce::Component& c, auto&& self) -> void
    {
        for (auto* child : c.getChildren())
        {
            if (auto* bp = dynamic_cast<polyui::BrowserPopup*> (child))
            {
                browser = bp;
                return;
            }
            self (*child, self);
        }
    };
    findBrowser (component, findBrowser);

    const bool open = browser != nullptr && browser->isVisible();
    if (open)
        browser->close();
    std::cout << "preset browser: comboItems=" << items << " klangBrowserPopup=" << (open ? "visible" : "missing")
              << " defaultTheme=" << (defaultIsMidDark ? "Mid-Dark" : "wrong") << "\n";
    const bool ok = items >= 167 && open && defaultIsMidDark;
    std::cout << "presetbrowser: " << (ok ? "OK" : "FAILED") << "\n";
    return ok ? 0 : 2;
}

// ---------------------------------------------------------------------------
// Hi-Hat CLOSED / OPEN switch in the voice page's OSC/AEG title band: clicking
// the left or right title half must swap the section's controls.
int runHiHatTest()
{
    auto processor = std::make_unique<SchlagAudioProcessor>();
    SchlagEditorComponent component (processor->getAPVTS(), 0);
    component.setSize (component.getWidth(), component.getHeight());
    component.setVoice (5);

    ClickableSectionFrame* frame = nullptr;
    auto findFrame = [&frame] (juce::Component& c, auto&& self) -> void
    {
        for (auto* child : c.getChildren())
        {
            if (auto* f = dynamic_cast<ClickableSectionFrame*> (child))
            {
                frame = f;
                return;
            }
            self (*child, self);
        }
    };
    findFrame (component, findFrame);
    if (frame == nullptr)
    {
        std::cout << "hihat: title frame not found\n";
        return 2;
    }

    auto clickAt = [frame] (float x)
    {
        const juce::Point<float> pos (x, 12.0f);
        juce::MouseEvent ev (juce::Desktop::getInstance().getMainMouseSource(), pos,
                             juce::ModifierKeys(), 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
                             frame, frame, juce::Time::getCurrentTime(), pos,
                             juce::Time::getCurrentTime(), 1, false);
        frame->mouseDown (ev);
    };

    const float half = (float) frame->getWidth() * 0.5f;
    const float titleY = 12.0f;

    // Direct clicks on a title select that state; a click on the rule between
    // the titles toggles to the other state.
    const int closedChildren = frame->getNumChildComponents();
    clickAt (half);                              // rule between titles: toggle -> OPEN
    const int afterRuleToggle = frame->getNumChildComponents();
    clickAt (half);                              // rule again: toggle -> CLOSED
    const int afterRuleToggleBack = frame->getNumChildComponents();
    clickAt ((float) frame->getWidth() * 0.88f); // right title: OPEN
    const int afterRightTitle = frame->getNumChildComponents();
    clickAt (28.0f);                             // left title: CLOSED
    const int afterLeftTitle = frame->getNumChildComponents();

    std::cout << "hihat toggle (y=" << titleY << "): closed=" << closedChildren
              << " rule->open=" << afterRuleToggle
              << " rule->closed=" << afterRuleToggleBack
              << " rightTitle->open=" << afterRightTitle
              << " leftTitle->closed=" << afterLeftTitle << "\n";
    const bool ok = closedChildren == 7 && afterRuleToggle == 6
                    && afterRuleToggleBack == 7 && afterRightTitle == 6
                    && afterLeftTitle == 7;
    std::cout << "hihat: " << (ok ? "OK" : "FAILED") << "\n";
    return ok ? 0 : 2;
}

// ---------------------------------------------------------------------------
// Idle (no trigger) noise regression check. One scenario per process, because
// the C engine keeps its state in process-wide globals. Fails (exit 2) when the
// engine hums, ticks or outputs DC without any note being played.
int runIdle (const juce::String& scenario)
{
    auto measureEngine = [] (const char* label, LxrEngine& engine, double seconds)
    {
        std::array<float, LxrEngine::kBlockFrames> l {}, r {}, l2 {}, r2 {};
        double peak = 0.0;
        long nonzero = 0;
        const int blocks = (int) (LxrEngine::kEngineRate * seconds / (double) LxrEngine::kBlockFrames);
        for (int b = 0; b < blocks; ++b)
        {
            engine.render (l.data(), r.data(), l2.data(), r2.data());
            for (int i = 0; i < LxrEngine::kBlockFrames; ++i)
                for (float v : { l[(size_t) i], r[(size_t) i], l2[(size_t) i], r2[(size_t) i] })
                {
                    peak = std::max (peak, (double) std::abs (v));
                    if (v != 0.0f)
                        ++nonzero;
                }
        }
        std::cout << label << ": peak=" << peak << " nonzero_samples=" << nonzero << "\n";
        return peak;
    };

    if (scenario == "engine-classic" || scenario == "engine-entropia")
    {
        LxrEngine engine;
        engine.init();
        engine.fxSetMode (scenario == "engine-entropia");
        const double peak = measureEngine (scenario.toRawUTF8(), engine, 2.0);
        return peak <= 0.0001 ? 0 : 2;
    }

    auto processor = std::make_unique<SchlagAudioProcessor>();

    if (scenario == "processor-fxoff")
    {
        if (auto* p = processor->getAPVTS().getParameter ("fxOn"))
            p->setValueNotifyingHost (0.0f);
    }
    else if (scenario == "processor-seq")
    {
        auto* model = processor->getPatternModel();
        std::lock_guard<std::mutex> lock (model->getMutex());
        for (int s = 0; s < 16; s += 4)
            schlag::toggleStep (model->pattern (0), 0, s);
        model->markDirty (0);
        processor->setTransportPlaying (true);
    }

    processor->setPlayConfigDetails (0, 2, kSampleRate, kBlockSize);
    processor->prepareToPlay (kSampleRate, kBlockSize);

    juce::AudioBuffer<float> buffer (2, kBlockSize);
    juce::MidiBuffer midi;
    double peakAll = 0.0;
    const int blocksPerWindow = (int) (kSampleRate * 0.5 / kBlockSize);
    for (int w = 0; w < 4; ++w)
    {
        float peak = 0.0f;
        for (int b = 0; b < blocksPerWindow; ++b)
        {
            buffer.clear();
            processor->processBlock (buffer, midi);
            peak = std::max (peak, buffer.getMagnitude (0, 0, kBlockSize));
        }
        peakAll = std::max (peakAll, (double) peak);
        std::cout << "idle " << scenario.toRawUTF8() << " t=" << (w + 1) * 0.5 << "s peak=" << peak << "\n";
    }
    // processor-seq plays a pattern, so only the pure idle scenarios must be silent
    if (scenario == "processor-seq")
        return 0;
    return peakAll <= 0.0001 ? 0 : 2;
}

// ---------------------------------------------------------------------------
int runSnapshots (const juce::String& prefix)
{
    auto processor = std::make_unique<SchlagAudioProcessor>();
    SchlagEditorComponent component (processor->getAPVTS(), 0, processor.get());
    component.setSize (component.getWidth(), component.getHeight());
    schlagui::writeSnapshots (component, prefix);
    return 0;
}

// ---------------------------------------------------------------------------
// Vector logo preview: renders schlagui::SchlagLogo (the JUCE vector paths)
// directly on the 261 x 129 template canvas and writes a PNG.
int runLogoRender (const juce::String& outPath, float scale)
{
    if (scale <= 0.0f)
        scale = 1.0f;

    const int w = juce::roundToInt (schlagui::SchlagLogo::templateWidth * scale);
    const int h = juce::roundToInt (schlagui::SchlagLogo::templateHeight * scale);
    juce::Image image (juce::Image::ARGB, w, h, true);
    {
        juce::Graphics g (image);
        g.fillAll (juce::Colour (0xff16171b));
        g.addTransform (juce::AffineTransform::scale ((float) w / schlagui::SchlagLogo::templateWidth,
                                                      (float) h / schlagui::SchlagLogo::templateHeight));
        schlagui::SchlagLogo::draw (g, juce::Colour (0xffeef0f4), juce::Colour (0xffd93b3b));
    }

    const juce::File outFile (juce::File::isAbsolutePath (outPath)
                                  ? outPath
                                  : juce::File::getCurrentWorkingDirectory().getChildFile (outPath));
    outFile.getParentDirectory().createDirectory();
    outFile.deleteFile();
    std::unique_ptr<juce::FileOutputStream> stream (outFile.createOutputStream());
    if (stream == nullptr)
    {
        std::cerr << "logo: cannot write " << outFile.getFullPathName() << "\n";
        return 2;
    }
    juce::PNGImageFormat png;
    const bool ok = png.writeImageToStream (image, *stream);
    stream->flush();
    std::cout << "logo -> " << outFile.getFullPathName() << " (" << w << "x" << h << ")\n";
    return ok ? 0 : 2;
}
} // namespace

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI juceInit;

    const juce::String mode = argc > 1 ? juce::String (argv[1]) : juce::String ("--engine");

    if (mode == "--engine")
        return runEngineSmoke();

    if (mode == "--smoke")
    {
        const juce::String out = argc > 2 ? juce::String (argv[2]) : juce::String ("-");
        const int note = argc > 3 ? std::atoi (argv[3]) : 36;
        return runSmoke (out, note);
    }

    if (mode == "--seq")
    {
        const juce::String out = argc > 2 ? juce::String (argv[2]) : juce::String ("-");
        const double bpm = argc > 3 ? std::atof (argv[3]) : 120.0;
        return runSeq (out, bpm);
    }

    if (mode == "--state")
        return runStateTest();

    if (mode == "--meter")
        return runMeter();

    if (mode == "--hihat")
        return runHiHatTest();

    if (mode == "--presets")
        return runPresetsTest();

    if (mode == "--presetbrowser")
        return runPresetBrowserTest();

    if (mode == "--idle")
    {
        const juce::String scenario = argc > 2 ? juce::String (argv[2]) : juce::String ("processor");
        return runIdle (scenario);
    }

    if (mode == "--snapshot")
    {
        const juce::String prefix = argc > 2 ? juce::String (argv[2]) : juce::String ("schlag_snapshot");
        return runSnapshots (prefix);
    }

    if (mode == "--logo")
    {
        const juce::String out = argc > 2 ? juce::String (argv[2]) : juce::String ("schlag_logo.png");
        const float scale = argc > 3 ? (float) std::atof (argv[3]) : 1.0f;
        return runLogoRender (out, scale);
    }

    std::cerr << "unknown mode: " << mode.toStdString() << "\n";
    return 2;
}
