// SCHLAGRender - headless render / smoke / snapshot harness (console app).
//
// Modes:
//   SCHLAGRender --engine
//       Engine-only smoke: every trigger voice 0..6 renders a non-silent peak.
//   SCHLAGRender --skipbench
//       Benchmark of SeqClock::start()'s silent fast-forward at various host
//       locate positions (timeline beats), compared against audio block time.
//   SCHLAGRender --smoke <out.wav | -> [midiNote]
//       Plays one MIDI note (default 36 = Drum 1) through the real processor
//       at 48 kHz / 512 samples and prints peak / RMS.
//   SCHLAGRender --seq <out.wav | -> [bpm]
//       Programs a simple four-on-the-floor plus hi-hat pattern, starts the
//       internal transport and renders two bars; checks that the sequencer
//       fired triggers.
//   SCHLAGRender --multiinstance
//       Multi-instance isolation: two engines/processors in one process have
//       separate DLL copies, globals, sound and parameters.
//   SCHLAGRender --seqedit
//       Sequencer full expansion: full mod-target lock list, editable detail
//       fields, track length, pattern undo/redo, pattern set load undo,
//       kit-follow mapping, REC capture, voice Copy/Paste buttons/tooltips,
//       Save/Save As PresetNameDialog with description and the master
//       sample-rate knob minimum (1, still audible).
//   SCHLAGRender --state
//       getStateInformation -> setStateInformation roundtrip (parameters +
//       patterns) between two processor instances.
//   SCHLAGRender --fx
//       FX sends: 18 send parameters (defaults), delay tail with sendDelay3=127
//       vs. no send, and the interactive send matrix click in the FX page.
//   SCHLAGRender --resize
//       Plugin editor window: start size, resize limits, fixed aspect ratio,
//       proportional content transform at 0.75x / 1.5x / 2.0x.
//   SCHLAGRender --morph
//       Morph page model: embedded kit choices, A->B interpolation changes the
//       rendered sound, save-morph bakes into a user preset, Kit A loads a kit.
//   SCHLAGRender --voiceclip
//       Copy/paste voice: same-kind rule, group transfer, undo.
//   SCHLAGRender --midiinput
//       MIDI input mapping: channel 1 pad start note C1..C4 and white/black pad
//       key layout (note -> voice), plus unchanged channels 2..8.
//   SCHLAGRender --morphdisplay
//       Voice page morph preview: controls show morphed values without
//       touching APVTS base values (knob, choice, labeled toggle, voice solo).
//   SCHLAGRender --snapshot <prefix>
//       Renders the editor snapshots (Dark + Cream) like the mockup does.
//   SCHLAGRender --logo <out.png> [scale]
//       Renders the vectorised SCHLAG logo on the template canvas (261 x 129).

#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "McpControl.h"
#include "SchlagData.h"
#include "SchlagParameters.h"
#include "AudioSafetyLimits.h"
#include "model/LockTargets.h"
#include "model/Morph.h"
#include "model/PresetManager.h"
#include "model/SampleLibrary.h"
#include "model/SampleRefs.h"
#include "model/VoiceDestinations.h"
#include "model/VoiceEngines.h"
#include "model/VoiceGroups.h"
#include "model/VisualCurves.h"
#include "engine/LxrEngine.h"
#include "ui/BrowserPopup.h"
#include "ui/PresetDialog.h"
#include "ui/SchlagEditorComponent.h"
#include "ui/SchlagLogo.h"
#include "ui/Snapshot.h"

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_graphics/juce_graphics.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <functional>
#include <iostream>
#include <limits>
#include <memory>
#include <set>
#include <string>
#include <string_view>
#include <typeinfo>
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

template <typename T, typename Pred>
T* findComponentIf (juce::Component& root, Pred&& pred)
{
    for (auto* child : root.getChildren())
    {
        if (auto* t = dynamic_cast<T*> (child))
            if (pred (t))
                return t;
        if (auto* nested = findComponentIf<T> (*child, pred))
            return nested;
    }
    return nullptr;
}

// ---------------------------------------------------------------------------
// SeqClock::start() large-locate skip benchmark: measures how long the silent
// O(steps) fast-forward inside the first block after a host locate takes.
int runSkipBench()
{
    LxrEngine engine;
    if (! engine.init())
    {
        std::cerr << "skipbench: engine init failed\n";
        return 2;
    }

    constexpr double kBlock64Ms = 64.0 / 48.0;     // 64 samples @ 48 kHz in ms
    constexpr double kBlock512Ms = 512.0 / 48.0;   // 512 samples @ 48 kHz in ms
    std::cout << "skipbench: 64-sample block=" << kBlock64Ms
              << " ms, 512-sample block=" << kBlock512Ms << " ms\n";

    const int beats[] = { 0, 16, 64, 256, 1000, 4000, 12000 };
    SeqClock clock;
    for (const int beat : beats)
    {
        const uint32_t steps = (uint32_t) (((int64_t) beat * 96 + 23) / 24);
        int reps = 10;
        if (steps < 100) reps = 2000;
        else if (steps < 500) reps = 1000;
        else if (steps < 2000) reps = 300;
        else if (steps < 6000) reps = 100;
        else if (steps < 20000) reps = 30;
        else reps = 10;

        // Warm up caches/DLL and page in the engine code paths.
        clock.start (engine, (double) beat);
        clock.stop (engine);

        double totalMs = 0.0;
        double worstMs = 0.0;
        for (int r = 0; r < reps; ++r)
        {
            engine.seqStop();
            const auto t0 = std::chrono::steady_clock::now();
            clock.start (engine, (double) beat);
            const auto t1 = std::chrono::steady_clock::now();
            clock.stop (engine);
            const double ms = std::chrono::duration<double, std::milli> (t1 - t0).count();
            totalMs += ms;
            worstMs = std::max (worstMs, ms);
        }
        const double avgMs = totalMs / (double) reps;
        const double usPerStep = steps > 0 ? avgMs * 1000.0 / (double) steps : 0.0;
        std::cout << "skipbench: beat=" << beat
                  << " steps=" << steps
                  << " avg=" << (avgMs * 1000.0) << " us"
                  << " (" << avgMs << " ms, " << (avgMs / kBlock512Ms * 100.0)
                  << "% of 512-block, " << (avgMs / kBlock64Ms * 100.0)
                  << "% of 64-block)"
                  << " worst=" << (worstMs * 1000.0) << " us"
                  << " perStep=" << usPerStep << " us\n";
    }
    std::cout << "skipbench: OK\n";
    return 0;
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
// Voice-page graphs: AEG/filter curve math + live pre/post/LFO scope capture
// + the editor's curve/scope wiring.
int runGraphsTest()
{
    int failures = 0;
    auto check = [&failures] (bool ok, const char* what)
    {
        std::cout << "graphs: " << (ok ? "ok   " : "FAIL ") << what << "\n";
        if (! ok)
            ++failures;
    };

    // ---- AEG curve math
    {
        const auto base = schlag::visualcurves::aegCurve (0, 42, 70, 0, 128);
        bool finite = base.values.size() == 128 && base.durationSeconds >= 0.02
                      && base.durationSeconds <= 6.0;
        float minV = 1.0f, maxV = 0.0f;
        for (float v : base.values)
        {
            finite = finite && std::isfinite (v);
            minV = std::min (minV, v);
            maxV = std::max (maxV, v);
        }
        check (finite && minV >= 0.0f && maxV <= 1.0f && maxV > 0.5f,
               "AEG curve valid, finite, 0..1");

        const auto slowAttack = schlag::visualcurves::aegCurve (90, 42, 70, 0, 128);
        const auto fastDecay = schlag::visualcurves::aegCurve (0, 5, 70, 0, 128);
        const auto otherSlope = schlag::visualcurves::aegCurve (0, 42, 10, 0, 128);
        const auto repeated = schlag::visualcurves::aegCurve (40, 42, 70, 3, 128);
        auto maxDiff = [] (const std::vector<float>& a, const std::vector<float>& b)
        {
            float d = 0.0f;
            for (size_t i = 0; i < std::min (a.size(), b.size()); ++i)
                d = std::max (d, std::abs (a[i] - b[i]));
            return d;
        };
        check (maxDiff (base.values, slowAttack.values) > 0.05f,
               "AEG attack changes the curve");
        check (maxDiff (base.values, fastDecay.values) > 0.05f,
               "AEG decay changes the curve");
        check (maxDiff (base.values, otherSlope.values) > 0.02f,
               "AEG slope changes the curve");
        check (maxDiff (base.values, repeated.values) > 0.05f,
               "AEG repeat changes the curve");

        // Log-time display used by the editor: Attack 0 must jump from the
        // trigger origin to full scale within the first block (not start
        // halfway up), and Snare/Cymbal Repeat cycles must show several
        // repeated attack ramps before the final decay.
        const auto attackZero = schlag::visualcurves::aegCurve (0, 42, 70, 0,
                                                                256, 30.0, 0.001);
        check (! attackZero.values.empty() && attackZero.values[0] < 0.05f
               && attackZero.values[1] > 0.9f,
               "Attack 0 starts at 0 and reaches full scale immediately");
        const auto repeatLog = schlag::visualcurves::aegCurve (0, 10, 10, 3,
                                                               256, 30.0, 0.001);
        int rises = 0;
        bool low = true;
        for (float v : repeatLog.values)
        {
            if (low && v > 0.7f)
            {
                ++rises;
                low = false;
            }
            else if (! low && v < 0.2f)
            {
                low = true;
            }
        }
        check (rises >= 3, "AEG repeat cycles are visible before the final decay");

        const auto repeatGraph = schlag::visualcurves::aegGraph (20, 42, 70, 10,
                                                                 256, 30.0, 0.001);
        bool sorted = repeatGraph.points.size() > 256;
        for (size_t i = 1; i < repeatGraph.points.size() && sorted; ++i)
            sorted = repeatGraph.points[i].x >= repeatGraph.points[i - 1].x - 1.0e-5f;
        check (sorted, "AEG repeat graph adds cycle samples on a sorted log axis");

        const float xStart = schlag::visualcurves::aegLogX (0.0);
        const float xShort = schlag::visualcurves::aegLogX (0.001);
        const float xMid = schlag::visualcurves::aegLogX (0.1);
        const float xEnd = schlag::visualcurves::aegLogX (30.0);
        check (std::abs (xStart) < 1.0e-6f && xShort > 0.0f
               && xShort < xMid && xMid < xEnd
               && std::abs (xEnd - 1.0f) < 1.0e-4f,
               "AEG log-time playhead axis matches the drawn curve");
    }

    // ---- Filter magnitude math
    {
        using namespace schlag::visualcurves;
        const float lpLow = filterMagnitude (0, 64, 0, 50.0);
        const float lpHigh = filterMagnitude (0, 64, 0, 10000.0);
        check (std::isfinite (lpLow) && std::isfinite (lpHigh) && lpLow > lpHigh * 2.0f,
               "filter LP curve attenuates high frequencies");
        const float hpLow = filterMagnitude (1, 64, 0, 50.0);
        const float hpHigh = filterMagnitude (1, 64, 0, 10000.0);
        check (std::isfinite (hpLow) && std::isfinite (hpHigh) && hpHigh > hpLow * 2.0f,
               "filter HP curve attenuates low frequencies");
        const float bpMid = filterMagnitude (2, 80, 0, 1000.0);
        const float bpLow = filterMagnitude (2, 80, 0, 40.0);
        const float bpHigh = filterMagnitude (2, 80, 0, 16000.0);
        check (std::isfinite (bpMid) && bpMid > bpLow && bpMid > bpHigh,
               "filter BP curve peaks around the cutoff");
        check (std::abs (filterMagnitude (7, 64, 64, 1000.0) - 1.0f) < 1.0e-5f,
               "filter off curve is flat unity");
        const float noDrive = filterMagnitude (0, 64, 0, 1000.0, 0);
        const float highDrive = filterMagnitude (0, 64, 0, 1000.0, 127);
        check (highDrive > noDrive * 8.0f,
               "filter drive rises the drawn response");
        check (std::abs (filterMagnitude (7, 64, 0, 1000.0, 127) - 1.0f) < 1.0e-5f,
               "filter off ignores drive");
        bool allFinite = true;
        for (int type = 0; type < 8; ++type)
            for (double hz : { 20.0, 100.0, 1000.0, 5000.0, 20000.0 })
            {
                const float m = filterMagnitude (type, 96, 100, hz);
                allFinite = allFinite && std::isfinite (m) && m >= 0.0f;
            }
        check (allFinite, "filter curves finite for all types and frequencies");
    }

    // ---- Live scope capture: POST / PRE / LFO
    {
        auto processor = std::make_unique<SchlagAudioProcessor>();
        // A fast LFO so the default very slow setting actually moves within
        // the short test capture.
        if (auto* lfoFreq = processor->getAPVTS().getParameter ("p115"))
            lfoFreq->setValueNotifyingHost (lfoFreq->convertTo0to1 (100.0f));
        processor->setPlayConfigDetails (0, 2, kSampleRate, kBlockSize);
        processor->prepareToPlay (kSampleRate, kBlockSize);
        juce::AudioBuffer<float> buffer (2, kBlockSize);
        juce::MidiBuffer midi;
        auto runBlocks = [&] (int blocks, int note, uint8_t vel)
        {
            for (int b = 0; b < blocks; ++b)
            {
                midi.clear();
                buffer.clear();
                if (b == 0)
                    midi.addEvent (juce::MidiMessage::noteOn (2, note, vel), 0); // ch2 -> voice 0
                processor->processBlock (buffer, midi);
            }
        };
        auto readScope = [&] (std::vector<float>& out, int maxSamples)
        {
            out.assign ((size_t) maxSamples, 0.0f);
            const int n = processor->readScopeSamples (out.data(), (int) out.size());
            out.resize ((size_t) std::max (0, n));
            float peak = 0.0f;
            bool finite = true;
            for (float v : out)
            {
                finite = finite && std::isfinite (v);
                peak = std::max (peak, std::abs (v));
            }
            return std::make_pair (peak, finite);
        };

        auto logLimit = [&] (const char* what, std::vector<float> out)
        {
            const auto silent = readScope (out, 512);
            std::cout << "graphs: scope " << what << " samples=" << out.size()
                      << " peak=" << silent.first << "\n";
            return silent;
        };
        processor->setScopeSelection (0, 0); // PRE before any note
        for (int b = 0; b < 6; ++b)
        {
            midi.clear();
            buffer.clear();
            processor->processBlock (buffer, midi);
        }
        std::vector<float> silentPreSamples;
        const auto silentPre = logLimit ("PRE idle", silentPreSamples);
        check (silentPre.second && silentPre.first < 1.0e-3f,
               "scope PRE is silent before a MIDI note (amp-EG gated)");

        // POST on voice 0 (Drum 1, channel 2)
        processor->setScopeSelection (0, 1);
        runBlocks (2, 36, 100);
        std::vector<float> postSamples;
        const auto post = readScope (postSamples, 512);
        std::cout << "graphs: scope POST samples=" << postSamples.size()
                  << " peak=" << post.first << "\n";
        check (postSamples.size() > 64 && post.second && post.first > 0.001f,
               "scope POST captures the selected voice");
        check (processor->getScopeSource() == 1 * 6 + 0
               && std::abs (processor->getScopeSampleRate() - 44140.0) < 1e-6,
               "scope POST source tag and sample rate");

        // PRE on the same voice (fresh note)
        processor->setScopeSelection (0, 0);
        runBlocks (2, 36, 100);
        std::vector<float> preSamples;
        const auto pre = readScope (preSamples, 512);
        std::cout << "graphs: scope PRE samples=" << preSamples.size()
                  << " peak=" << pre.first << "\n";
        check (preSamples.size() > 64 && pre.second && pre.first > 0.001f,
               "scope PRE captures the pre-filter oscillator");
        check (processor->getScopeSource() == 0 * 6 + 0,
               "scope PRE source tag");

        // LFO mode
        processor->setScopeSelection (0, 2);
        runBlocks (20, 36, 100);
        std::vector<float> lfoSamples;
        const auto lfo = readScope (lfoSamples, 2048);
        std::cout << "graphs: scope LFO samples=" << lfoSamples.size()
                  << " peak=" << lfo.first << "\n";
        check (lfoSamples.size() > 8 && lfo.second && lfo.first > 0.05f,
               "scope LFO captures the current LFO output");
        check (processor->getScopeSource() == 2 * 6 + 0
               && std::abs (processor->getScopeSampleRate() - (44140.0 / 64.0)) < 1e-6,
               "scope LFO source tag and block-rate sample rate");
    }

    // ---- Live graph animation sources: AEG playhead + voice spectrum ring
    {
        auto processor = std::make_unique<SchlagAudioProcessor>();
        if (auto* decay = processor->getAPVTS().getParameter ("p50"))
            decay->setValueNotifyingHost (decay->convertTo0to1 (126.0f));
        processor->setPlayConfigDetails (0, 2, kSampleRate, kBlockSize);
        processor->prepareToPlay (kSampleRate, kBlockSize);
        juce::AudioBuffer<float> buffer (2, kBlockSize);
        juce::MidiBuffer midi;

        float idleTime = 0.0f, idleLevel = 0.0f;
        check (! processor->getVoiceAegDisplay (0, idleTime, idleLevel),
               "AEG display stays idle before a trigger");
        for (int b = 0; b < 2; ++b)
        {
            midi.clear();
            buffer.clear();
            processor->processBlock (buffer, midi);
        }
        check (! processor->getVoiceAegDisplay (0, idleTime, idleLevel),
               "AEG display stays idle on silent blocks");
        check (processor->getVoiceSpectrumRevision() > 0,
               "audio thread publishes the voice spectrum ring revision");

        midi.clear();
        buffer.clear();
        midi.addEvent (juce::MidiMessage::noteOn (2, 36, (juce::uint8) 100), 0);
        processor->processBlock (buffer, midi);
        float t1 = 0.0f, l1 = 0.0f;
        const bool active1 = processor->getVoiceAegDisplay (0, t1, l1);
        midi.clear();
        buffer.clear();
        processor->processBlock (buffer, midi);
        float t2 = 0.0f, l2 = 0.0f;
        const bool active2 = processor->getVoiceAegDisplay (0, t2, l2);
        check (active1 && active2 && t1 >= 0.0f && t2 > t1
               && l1 >= 0.0f && l1 <= 1.0f && l2 >= 0.0f && l2 <= 1.0f,
               "AEG display publishes a live playhead that advances");

        std::vector<float> samples (2048, 0.0f);
        const int count = processor->readVoiceSpectrumSamples (
            0, samples.data(), (int) samples.size());
        float peak = 0.0f;
        for (float v : samples)
            peak = std::max (peak, std::abs (v));
        check (count == (int) samples.size() && peak > 1.0e-3f,
               "voice spectrum ring captures the post-voice signal");
        check (processor->getVoiceSpectrumPeak (0) > 1.0e-3f,
               "voice spectrum block peak feeds the fast idle path");
        check (std::abs (processor->getVoiceSpectrumSampleRate() - 44140.0) < 1e-6,
               "voice spectrum sample rate matches the engine rate");
    }

    // ---- Editor wiring: scope section + curves exist and follow selection/mode
    {
        auto proc = std::make_unique<SchlagAudioProcessor>();
        proc->setPlayConfigDetails (0, 2, kSampleRate, kBlockSize);
        proc->prepareToPlay (kSampleRate, kBlockSize);
        SchlagEditorComponent editor (proc->getAPVTS(), 0, proc.get());
        editor.setSize (editor.getWidth(), editor.getHeight());
        editor.setVoice (1);
        auto* scope = findComponentIf<schlagui::ScopeSection> (
            editor, [] (schlagui::ScopeSection*) { return true; });
        auto* aegPlot = findComponentIf<schlagui::CurvePlot> (
            editor, [] (schlagui::CurvePlot*) { return true; });
        check (scope != nullptr, "SCOPE section present on the voice page");
        check (aegPlot != nullptr, "curve plot present on the voice page");
        if (scope != nullptr)
        {
            auto* modeSwitch = findComponentIf<schlagui::ScopeModeSwitch> (
                *scope, [] (schlagui::ScopeModeSwitch*) { return true; });
            check (modeSwitch != nullptr, "scope mode switch present");
            if (modeSwitch != nullptr)
            {
                const juce::Point<float> at ((float) modeSwitch->getWidth() * 0.85f, 6.0f);
                const juce::MouseEvent ev (juce::Desktop::getInstance().getMainMouseSource(),
                                           at, juce::ModifierKeys(), 0.0f, 0.0f, 0.0f, 0.0f,
                                           0.0f, modeSwitch, modeSwitch,
                                           juce::Time::getCurrentTime(), at,
                                           juce::Time::getCurrentTime(), 1, false);
                modeSwitch->mouseDown (ev);
                check (scope->getMode() == 1,
                       "clicking the scope mode line cycles PRE -> POST");
                modeSwitch->mouseDown (ev);
                check (scope->getMode() == 2,
                       "clicking the scope mode line cycles POST -> LFO");
            }
            scope->setMode (2);
            juce::AudioBuffer<float> buffer (2, kBlockSize);
            juce::MidiBuffer midi;
            for (int b = 0; b < 6; ++b)
            {
                midi.clear();
                buffer.clear();
                proc->processBlock (buffer, midi);
            }
            check (proc->getScopeSource() == 2 * 6 + 1,
                   "scope mode/voice selection reaches the processor");
            editor.setVoice (4);
            for (int b = 0; b < 6; ++b)
            {
                midi.clear();
                buffer.clear();
                proc->processBlock (buffer, midi);
            }
            check (proc->getScopeSource() == 2 * 6 + 4,
                   "scope follows voice tab switches");
        }
    }

    // ---- Graph animation wiring: Settings ANIMATIONS modes, hover icons,
    // live AEG playhead and filter spectrum
    {
        auto proc = std::make_unique<SchlagAudioProcessor>();
        if (auto* decay = proc->getAPVTS().getParameter ("p50"))
            decay->setValueNotifyingHost (decay->convertTo0to1 (126.0f));
        proc->setPlayConfigDetails (0, 2, kSampleRate, kBlockSize);
        proc->prepareToPlay (kSampleRate, kBlockSize);
        SchlagEditorComponent editor (proc->getAPVTS(), 0, proc.get());
        editor.setSize (editor.getWidth(), editor.getHeight());
        editor.setVoice (0);

        std::vector<schlagui::CurvePlot*> plots;
        std::function<void (juce::Component&)> collectPlots =
            [&] (juce::Component& parent)
        {
            for (auto* child : parent.getChildren())
            {
                if (auto* plot = dynamic_cast<schlagui::CurvePlot*> (child))
                    plots.push_back (plot);
                collectPlots (*child);
            }
        };
        collectPlots (editor);

        schlagui::CurvePlot* aeg = nullptr;
        schlagui::CurvePlot* filter = nullptr;
        for (auto* plot : plots)
            if (plot->isSpectrumGraph())
                filter = plot;
            else
                aeg = plot;
        check (aeg != nullptr && filter != nullptr,
               "voice page has AEG and filter curve plots");
        check (aeg != nullptr && filter != nullptr
               && ! aeg->isAnimationEnabled() && ! filter->isAnimationEnabled()
               && aeg->isIconModeEnabled() && filter->isIconModeEnabled(),
               "graph animations default to Icon mode with animations off");

        auto* settings = findComponentIf<SettingsPage> (
            editor, [] (SettingsPage*) { return true; });
        check (settings != nullptr, "Settings page present");
        auto findButton = [&] (const juce::String& text) -> polyui::MacroSixPushButton*
        {
            if (settings == nullptr)
                return nullptr;
            return findComponentIf<polyui::MacroSixPushButton> (
                *settings,
                [text] (polyui::MacroSixPushButton* b)
                {
                    return b->getButtonText() == text;
                });
        };
        auto* animOn = findButton ("On");
        auto* animOff = findButton ("Off");
        auto* animIcon = findButton ("Icon");
        check (animOn != nullptr && animOff != nullptr && animIcon != nullptr,
               "Settings ANIMATIONS Off/On/Icon buttons present");

        if (animOn != nullptr)
            animOn->onClick();
        check (aeg != nullptr && filter != nullptr
               && aeg->isAnimationEnabled() && filter->isAnimationEnabled()
               && ! aeg->isIconModeEnabled() && ! filter->isIconModeEnabled(),
               "Settings ANIMATIONS On enables both graphs and hides hover icons");

        juce::AudioBuffer<float> buffer (2, kBlockSize);
        juce::MidiBuffer midi;
        midi.addEvent (juce::MidiMessage::noteOn (2, 36, (juce::uint8) 100), 0);
        buffer.clear();
        proc->processBlock (buffer, midi);
        midi.clear();
        buffer.clear();
        proc->processBlock (buffer, midi);
        editor.refreshGraphAnimations();
        check (aeg != nullptr && filter != nullptr
               && aeg->hasLivePlayhead() && filter->hasLiveSpectrum(),
               "enabled animations feed the AEG playhead and filter spectrum");

        if (animOff != nullptr)
            animOff->onClick();
        check (aeg != nullptr && filter != nullptr
               && ! aeg->isAnimationEnabled() && ! filter->isAnimationEnabled()
               && ! aeg->hasLivePlayhead() && ! filter->hasLiveSpectrum(),
               "Settings ANIMATIONS Off hides and clears both graphs");

        if (animIcon != nullptr)
            animIcon->onClick();
        check (aeg != nullptr && filter != nullptr
               && aeg->isIconModeEnabled() && filter->isIconModeEnabled()
               && ! aeg->isAnimationEnabled() && ! filter->isAnimationEnabled(),
               "Settings ANIMATIONS Icon restores per-graph hover icons");

        if (filter != nullptr)
        {
            const auto plotBounds = filter->getLocalBounds().toFloat();
            const juce::Point<float> overIcon (
                plotBounds.getRight() - 6.0f - 19.0f + 9.5f,
                plotBounds.getY() + 6.0f + 9.5f);
            const juce::MouseEvent iconClick (
                juce::Desktop::getInstance().getMainMouseSource(),
                overIcon, juce::ModifierKeys(), 0.0f, 0.0f, 0.0f, 0.0f,
                0.0f, filter, filter, juce::Time::getCurrentTime(), overIcon,
                juce::Time::getCurrentTime(), 1, false);
            filter->mouseEnter (iconClick);
            filter->mouseUp (iconClick);
            check (filter->isAnimationEnabled()
                   && aeg != nullptr && ! aeg->isAnimationEnabled(),
                   "hover icon toggles only its own graph animation");
        }
    }

    // ---- Regression: envelope/filter curves must still update while the
    // SCOPE is in LFO mode (the former background-pause gate froze them).
    {
        auto proc = std::make_unique<SchlagAudioProcessor>();
        proc->setPlayConfigDetails (0, 2, kSampleRate, kBlockSize);
        proc->prepareToPlay (kSampleRate, kBlockSize);
        SchlagEditorComponent editor (proc->getAPVTS(), 0, proc.get());
        editor.setSize (editor.getWidth(), editor.getHeight());
        editor.setVoice (0);

        auto* scope = findComponentIf<schlagui::ScopeSection> (
            editor, [] (schlagui::ScopeSection*) { return true; });
        if (scope != nullptr)
        {
            scope->setVisible (true);
            scope->setMode (2);
        }
        check (scope != nullptr && scope->isLfoModeActive(),
               "SCOPE LFO mode is active for the curve-freeze regression");

        std::vector<schlagui::CurvePlot*> plots;
        std::function<void (juce::Component&)> collectPlots =
            [&] (juce::Component& parent)
        {
            for (auto* child : parent.getChildren())
            {
                if (auto* plot = dynamic_cast<schlagui::CurvePlot*> (child))
                    plots.push_back (plot);
                collectPlots (*child);
            }
        };
        collectPlots (editor);
        schlagui::CurvePlot* aeg = nullptr;
        schlagui::CurvePlot* filter = nullptr;
        for (auto* plot : plots)
            if (plot->isSpectrumGraph())
                filter = plot;
            else
                aeg = plot;
        check (aeg != nullptr && filter != nullptr,
               "AEG and filter plots found for the LFO-freeze regression");

        auto imagesDiffer = [] (const juce::Image& a, const juce::Image& b)
        {
            if (a.getWidth() != b.getWidth() || a.getHeight() != b.getHeight())
                return true;
            for (int y = 0; y < a.getHeight(); ++y)
                for (int x = 0; x < a.getWidth(); ++x)
                    if (a.getPixelAt (x, y) != b.getPixelAt (x, y))
                        return true;
            return false;
        };

        const auto aegBefore = aeg != nullptr
                                   ? aeg->createComponentSnapshot (aeg->getLocalBounds())
                                   : juce::Image();
        const auto filterBefore = filter != nullptr
                                      ? filter->createComponentSnapshot (filter->getLocalBounds())
                                      : juce::Image();
        if (auto* attack = proc->getAPVTS().getParameter ("p49"))
            attack->setValueNotifyingHost (attack->convertTo0to1 (90.0f));
        if (auto* cutoff = proc->getAPVTS().getParameter ("p37"))
            cutoff->setValueNotifyingHost (cutoff->convertTo0to1 (24.0f));
        editor.refreshGraphAnimations();
        const auto aegAfter = aeg != nullptr
                                  ? aeg->createComponentSnapshot (aeg->getLocalBounds())
                                  : juce::Image();
        const auto filterAfter = filter != nullptr
                                     ? filter->createComponentSnapshot (filter->getLocalBounds())
                                     : juce::Image();
        check (aeg != nullptr && imagesDiffer (aegBefore, aegAfter),
               "AEG curve follows envelope edits while SCOPE is in LFO mode");
        check (filter != nullptr && imagesDiffer (filterBefore, filterAfter),
               "filter curve follows filter edits while SCOPE is in LFO mode");
    }

    // ---- Coarse knob: value range stays -60..+67 (MIDI note 0..127 around
    // note 60) but zero sits exactly at the centre of the rotary travel.
    {
        auto proc = std::make_unique<SchlagAudioProcessor>();
        SchlagEditorComponent editor (proc->getAPVTS(), 0, proc.get());
        editor.setSize (editor.getWidth(), editor.getHeight());
        editor.setVoice (0);
        auto* knob = findComponentIf<polyui::MacroSixKnob> (
            editor, [] (polyui::MacroSixKnob* k)
            {
                return k->getParameterId() == "p8";
            });
        auto* slider = knob != nullptr
                           ? findComponentIf<polytheme::MacroSixSlider> (
                                 *knob, [] (polytheme::MacroSixSlider*) { return true; })
                           : nullptr;
        auto* driveKnob = findComponentIf<polyui::MacroSixKnob> (
            editor, [] (polyui::MacroSixKnob* k)
            {
                return k->getParameterId() == "p128";
            });
        auto* driveSlider = driveKnob != nullptr
                                ? findComponentIf<polytheme::MacroSixSlider> (
                                      *driveKnob,
                                      [] (polytheme::MacroSixSlider*) { return true; })
                                : nullptr;
        auto* p128Param = proc->getAPVTS().getParameter ("p128");
        const float p128Default = p128Param != nullptr
                                      ? p128Param->convertFrom0to1 (p128Param->getDefaultValue())
                                      : -1.0f;
        const bool rangeOk = slider != nullptr
                             && std::abs (slider->getMinimum() - (-60.0)) < 0.01
                             && std::abs (slider->getMaximum() - 67.0) < 0.01;
        const bool centreOk = slider != nullptr
                              && std::abs (slider->valueToProportionOfLength (0.0) - 0.5) < 0.001
                              && std::abs (slider->valueToProportionOfLength (-60.0) - 0.0) < 0.001
                              && std::abs (slider->valueToProportionOfLength (67.0) - 1.0) < 0.001
                              && std::abs (slider->valueToProportionOfLength (-30.0) - 0.25) < 0.001
                              && std::abs (slider->valueToProportionOfLength (33.5) - 0.75) < 0.001
                              && std::abs (slider->proportionOfLengthToValue (0.5) - 0.0) < 0.01
                              && std::abs (slider->proportionOfLengthToValue (0.0) - (-60.0)) < 0.01
                              && std::abs (slider->proportionOfLengthToValue (1.0) - 67.0) < 0.01;
        check (rangeOk, "Coarse keeps the -60..+67 value range");
        check (centreOk, "Coarse knob draws/drags zero at the centre of its travel");
        check (slider != nullptr && slider->isDoubleClickReturnEnabled()
                   && std::abs (slider->getDoubleClickReturnValue()) < 0.001,
               "Coarse double-click default is 0");
        check (driveSlider != nullptr && driveSlider->isDoubleClickReturnEnabled()
                   && std::abs (driveSlider->getDoubleClickReturnValue()) < 0.001
                   && std::abs (p128Default) < 0.001,
               "Filter Drive default and double-click return value are 0");
    }

    std::cout << "graphs: " << (failures == 0 ? "OK" : "FAILED") << "\n";
    return failures == 0 ? 0 : 2;
}

// ---------------------------------------------------------------------------
// Multi-instance isolation: every LxrEngine loads its own private DLL copy,
// so two engines/processors in one process must not share sound or state.
int runMultiInstance()
{
    int failures = 0;
    auto check = [&failures] (bool ok, const char* what)
    {
        std::cout << "multiinstance: " << (ok ? "ok   " : "FAIL ") << what << "\n";
        if (! ok)
            ++failures;
    };

    {
        LxrEngine a;
        LxrEngine b;
        a.init();
        b.init();
        check (a.getParam (8) == b.getParam (8), "two engines start with the same init kit");
        a.noteOn (0, 60, 127);
        std::array<float, LxrEngine::kBlockFrames> al {}, ar {}, al2 {}, ar2 {};
        std::array<float, LxrEngine::kBlockFrames> bl {}, br {}, bl2 {}, br2 {};
        float peakA = 0.0f;
        float peakB = 0.0f;
        for (int block = 0; block < 20; ++block)
        {
            a.render (al.data(), ar.data(), al2.data(), ar2.data());
            b.render (bl.data(), br.data(), bl2.data(), br2.data());
            for (size_t i = 0; i < al.size(); ++i)
            {
                peakA = std::max (peakA, std::abs (al[i]));
                peakB = std::max (peakB, std::abs (bl[i]));
            }
        }
        check (peakA > 0.05f, "first engine plays its triggered voice");
        check (peakB == 0.0f, "second engine stays silent (separate globals)");

        const uint8_t beforeB = b.getParam (8);
        const uint8_t beforeA = a.getParam (8);
        a.setParam (8, (uint8_t) ((beforeA + 12) % 128));
        check (a.getParam (8) != beforeA && b.getParam (8) == beforeB,
               "parameter change stays in the first engine");
    }

    {
        auto p1 = std::make_unique<SchlagAudioProcessor>();
        auto p2 = std::make_unique<SchlagAudioProcessor>();
        p1->setPlayConfigDetails (0, 2, kSampleRate, kBlockSize);
        p2->setPlayConfigDetails (0, 2, kSampleRate, kBlockSize);
        p1->prepareToPlay (kSampleRate, kBlockSize);
        p2->prepareToPlay (kSampleRate, kBlockSize);
        juce::AudioBuffer<float> buf1 (2, kBlockSize), buf2 (2, kBlockSize);
        juce::MidiBuffer m1, m2;
        float peak1 = 0.0f;
        float peak2 = 0.0f;
        for (int block = 0; block < 20; ++block)
        {
            m1.clear();
            m2.clear();
            if (block == 0)
                m1.addEvent (juce::MidiMessage::noteOn (1, 36, (juce::uint8) 100), 0);
            buf1.clear();
            buf2.clear();
            p1->processBlock (buf1, m1);
            p2->processBlock (buf2, m2);
            peak1 = std::max (peak1, buf1.getMagnitude (0, 0, kBlockSize));
            peak2 = std::max (peak2, buf2.getMagnitude (0, 0, kBlockSize));
        }
        check (peak1 > 0.01f, "first processor renders its triggered note");
        check (peak2 == 0.0f, "second processor is silent (no shared engine)");
    }

    std::cout << "multiinstance: " << (failures == 0 ? "OK" : "FAILED") << "\n";
    return failures == 0 ? 0 : 2;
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
        schlag::clearPattern (pat);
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
    // Kit A selection loads kit 2; the p8/p50 values below are set after it
    // and must survive the state roundtrip (restore must not reload Kit A).
    setParamNormalized ("morphKitA", 2);
    setParamNormalized ("morphKitB", 4);
    setParamNormalized ("p8", 47);    // Drum 1 Coarse (raw 0..67 + 60)
    setParamNormalized ("p50", 90);   // Drum 1 Decay
    setParamNormalized ("masterVolume", 55);
    setParamNormalized ("fxDelayReturn", 100);
    setParamNormalized ("fxDelaySync", 7);
    setParamNormalized ("fxFilter", 20);
    setParamNormalized ("fxFilterReso", 44);
    setParamNormalized ("fxVerbDecay", 33);
    setParamNormalized ("sendDelay1", 111);
    setParamNormalized ("sendVerb6", 77);
    setParamNormalized ("midiStartNote", 2);
    setParamNormalized ("midiPadKeyLayout", 1);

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
    a->getPatternModel()->setPatternKitPreset (7, 42);
    a->setTrackMuted (5, true);

    juce::MemoryBlock state;
    a->getStateInformation (state);

    auto b = std::make_unique<SchlagAudioProcessor>();
    b->setStateInformation (state.getData(), (int) state.getSize());

    int mismatches = 0;
    for (const char* id : { "p8", "p50", "masterVolume", "fxDelayReturn", "fxDelaySync",
                            "fxFilter", "fxFilterReso", "fxVerbDecay",
                            "sendDelay1", "sendVerb6", "morphKitA", "morphKitB",
                            "midiStartNote", "midiPadKeyLayout" })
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
    if (a->getPatternModel()->patternKitPreset (7) != b->getPatternModel()->patternKitPreset (7))
    {
        std::cout << "kit map mismatch: nr 7\n";
        ++mismatches;
    }
    if (a->getPatternModel()->mutes.load() != b->getPatternModel()->mutes.load()
        || ! b->isTrackMuted (5))
    {
        std::cout << "mute state mismatch\n";
        ++mismatches;
    }

    std::cout << "state bytes=" << state.getSize() << " mismatches=" << mismatches << "\n";
    return mismatches == 0 ? 0 : 2;
}

// ---------------------------------------------------------------------------
// Sequencer full expansion (ROADMAP C) + small UI fixes.
int runSeqEditTest()
{
    int failures = 0;
    auto check = [&failures] (bool ok, const char* what)
    {
        std::cout << "seqedit: " << (ok ? "ok   " : "FAIL ") << what << "\n";
        if (! ok)
            ++failures;
    };

    // ---- parameters: full lock list, kit follow / note lock, p114 >= 1
    {
        auto processor = std::make_unique<SchlagAudioProcessor>();
        auto& st = processor->getAPVTS();
        auto* lock1 = dynamic_cast<juce::AudioParameterChoice*> (st.getParameter ("lock1Dest"));
        auto* lock2 = dynamic_cast<juce::AudioParameterChoice*> (st.getParameter ("lock2Dest"));
        check (lock1 != nullptr && lock2 != nullptr
               && lock1->choices.size() == schlag::kLockTargetCount
               && lock2->choices.size() == schlag::kLockTargetCount,
               "Lock 1/2 use the full firmware mod-target list");
        check (lock1 != nullptr && lock1->choices[0] == "Off"
               && lock1->choices[2] == "D1 Coarse",
               "lock choices start Off, D1 Coarse");
        check (schlag::lockTargetParamForChoice (0) == -1,
               "Off maps to dest -1");
        check (schlag::lockTargetParamForChoice (2) == 8
               && schlag::lockTargetParamForChoice (3) == 9,
               "D1 Coarse/Fine map to params 8/9");
        bool anyHigh = false;
        for (const auto& target : schlag::kLockTargets)
            if (target.param >= 128)
                anyHigh = true;
        check (anyHigh, "lock list includes extended (>127) params");

        auto* kitFollow = dynamic_cast<juce::AudioParameterChoice*> (st.getParameter ("kitFollow"));
        auto* noteLock = dynamic_cast<juce::AudioParameterChoice*> (st.getParameter ("noteLock"));
        check (kitFollow != nullptr && kitFollow->choices.size() == 2
               && kitFollow->choices[0] == "OFF" && kitFollow->choices[1] == "ON"
               && kitFollow->getIndex() == 1,
               "kitFollow OFF/ON default ON");
        check (noteLock != nullptr && noteLock->choices.size() == 2
               && noteLock->choices[0] == "OFF" && noteLock->choices[1] == "ON"
               && noteLock->getIndex() == 0,
               "noteLock OFF/ON default OFF (note pitch works)");

        check (processor->getTailLengthSeconds() == SchlagAudioProcessor::kTailLengthSeconds
               && processor->getTailLengthSeconds() > 0.0,
               "real tail length is reported to the host");
        check (processor->getLatencySamples() == 1,
               "resampler one-sample latency is reported to the host");

        auto* p114 = dynamic_cast<juce::AudioParameterInt*> (st.getParameter ("p114"));
        check (p114 != nullptr, "p114 master sample rate parameter exists");
        if (p114 != nullptr)
        {
            check (p114->getNormalisableRange().start >= 1.0f,
                   "p114 range starts at 1");
            check (std::abs (p114->convertFrom0to1 (0.0f) - 1.0f) < 0.001f,
                   "p114 left end is 1");
            p114->setValueNotifyingHost (p114->convertTo0to1 (0.0f));
            st.copyState();
            const float raw = st.getRawParameterValue ("p114")->load();
            check (std::abs (raw - 1.0f) < 0.01f, "p114 clamps 0 to 1");
        }
    }

    // ---- pattern detail fields, length, undo/redo
    auto processor = std::make_unique<SchlagAudioProcessor>();
    auto* model = processor->getPatternModel();

    // Fresh instances start with the Init Kit factory pattern in the
    // sequencer (INIT project, slot 0); other slots stay empty.
    check (model->loadedProject() == 9
           && ! schlag::isEmpty (model->pattern (0))
           && schlag::isEmpty (model->pattern (1)),
           "fresh instance starts with the Init Kit pattern in the sequencer");
    {
        const auto initLocations =
            processor->getPresetManager()->getPatternLocationsForPreset (0);
        check (! initLocations.empty()
               && initLocations.front().project == 9
               && initLocations.front().slot == 0,
               "Init Kit maps to its INIT factory pattern");
    }
    {
        std::lock_guard<std::mutex> lock (model->getMutex());
        auto& pat = model->pattern (0);
        schlag::toggleStep (pat, 0, 0);
        schlag::StepData d = schlag::getStep (pat, 0, 0);
        d.velocity = 91;
        d.prob = 37;
        d.note = 66;
        d.flam = 4;
        d.shift = -5;
        d.dest[0] = schlag::lockTargetParamForChoice (2);
        d.dest[1] = 128;
        d.value[0] = 88;
        d.value[1] = 45;
        schlag::setStep (pat, 0, 0, d);
        schlag::setTrackLength (pat, 0, 37);
    }
    model->markDirty (0);
    {
        std::lock_guard<std::mutex> lock (model->getMutex());
        const auto d = schlag::getStep (model->pattern (0), 0, 0);
        check (d.velocity == 91 && d.prob == 37 && d.note == 66
               && d.flam == 4 && d.shift == -5
               && d.dest[0] == 8 && d.dest[1] == 128 && d.value[0] == 88
               && d.value[1] == 45,
               "detail fields (velocity/prob/note/ratchet/shift/lock) roundtrip");
        check (schlag::trackLength (model->pattern (0), 0) == 37,
               "track length 37 stored");
    }

    model->clearHistory();
    check (! model->canUndo() && ! model->canRedo(), "fresh history empty");
    model->beginEdit (0);
    {
        std::lock_guard<std::mutex> lock (model->getMutex());
        auto& pat = model->pattern (0);
        schlag::StepData d = schlag::getStep (pat, 0, 0);
        d.prob = 11;
        schlag::setStep (pat, 0, 0, d);
        schlag::setTrackLength (pat, 0, 12);
    }
    model->markDirty (0);
    check (model->undo(), "pattern undo succeeds");
    {
        std::lock_guard<std::mutex> lock (model->getMutex());
        check (schlag::getStep (model->pattern (0), 0, 0).prob == 37
               && schlag::trackLength (model->pattern (0), 0) == 37,
               "undo restores prob and track length");
    }
    check (model->redo(), "pattern redo succeeds");
    {
        std::lock_guard<std::mutex> lock (model->getMutex());
        check (schlag::getStep (model->pattern (0), 0, 0).prob == 11
               && schlag::trackLength (model->pattern (0), 0) == 12,
               "redo re-applies prob and track length");
    }

    // ---- pattern set load -> kit-follow mapping + undo/redo + kit load
    {
        const auto tempFolder = juce::File::getSpecialLocation (juce::File::tempDirectory)
                                    .getChildFile ("schlag_seqedit_test");
        tempFolder.deleteRecursively();
        schlag::PresetManager pm (tempFolder);

        model->clearHistory();
        schlag::PatternBytes old0;
        {
            std::lock_guard<std::mutex> lock (model->getMutex());
            old0 = model->pattern (0);
        }
        const int oldKit0 = model->patternKitPreset (0);
        const int brownie = pm.findPresetIndexByName ("Brownie");
        check (brownie >= 0, "findPresetIndexByName Brownie");
        check (pm.findPresetIndexByName ("BROWNIE") == brownie,
               "findPresetIndexByName is case-insensitive");
        check (pm.findPresetIndexByName ("No Such Kit") == -1,
               "findPresetIndexByName unknown -> -1");

        check (pm.loadProjectPatterns (0, *model), "load project pattern set 0");
        const int kit0 = model->patternKitPreset (0);
        check (kit0 == brownie && kit0 >= 0, "project 0 slot 0 maps to Brownie kit");
        check (model->patternKitPreset (1) == pm.findPresetIndexByName ("Brownie2"),
               "project 0 slot 1 maps to Brownie2 kit");

        auto& st = processor->getAPVTS();
        if (auto* p = st.getParameter ("p50"))
            p->setValueNotifyingHost (p->convertTo0to1 (5.0f));
        st.copyState();
        const float beforeP50 = st.getRawParameterValue ("p50")->load();
        check (pm.loadPatternKit (0, *model, st), "loadPatternKit slot 0");
        const float afterP50 = st.getRawParameterValue ("p50")->load();
        check (std::abs (afterP50 - beforeP50) > 0.5f,
               "kit follow loaded the mapped kit (p50 changed)");

        check (model->undo(), "undo pattern set load");
        {
            std::lock_guard<std::mutex> lock (model->getMutex());
            check (model->pattern (0) == old0, "undo restores previous pattern 0");
            check (! schlag::isEmpty (model->pattern (0)), "restored pattern has the marker step");
        }
        check (model->patternKitPreset (0) == oldKit0, "undo restores previous kit map");
        check (model->redo(), "redo pattern set load");
        check (model->patternKitPreset (0) == kit0, "redo restores kit map");
        {
            std::lock_guard<std::mutex> lock (model->getMutex());
            check (! schlag::isEmpty (model->pattern (0)), "project 0 pattern 0 non-empty");
        }
        tempFolder.deleteRecursively();
    }

    // ---- Kit Follow only applies from the main preset dropdown: loading or
    // switching patterns in SEQ (and headless pattern changes) never loads a
    // kit on its own.
    {
        auto proc = std::make_unique<SchlagAudioProcessor>();
        auto& st = proc->getAPVTS();
        auto* pm = proc->getPresetManager();
        auto* model = proc->getPatternModel();
        const int brownie = pm->findPresetIndexByName ("Brownie");
        check (brownie >= 0, "kit follow gating: Brownie preset present");

        auto setP50 = [&st] (float value)
        {
            if (auto* p = st.getParameter ("p50"))
                p->setValueNotifyingHost (p->convertTo0to1 (value));
        };
        auto p50 = [&st] () { return st.getRawParameterValue ("p50")->load(); };

        proc->setPlayConfigDetails (0, 2, kSampleRate, kBlockSize);
        proc->prepareToPlay (kSampleRate, kBlockSize);
        juce::AudioBuffer<float> buffer (2, kBlockSize);
        juce::MidiBuffer midi;
        auto blockAndPump = [&] ()
        {
            midi.clear();
            buffer.clear();
            proc->processBlock (buffer, midi);
            proc->flushPendingAsyncUpdates();
        };

        setP50 (5.0f);
        blockAndPump();
        model->setPatternKitPreset (5, brownie);
        proc->selectPattern (5);
        blockAndPump();
        check (std::abs (p50() - 5.0f) < 0.01f,
               "switching patterns does not load a kit (headless)");

        model->setPatternKitPreset (6, brownie);
        proc->selectPattern (6);
        blockAndPump();
        check (std::abs (p50() - 5.0f) < 0.01f,
               "another pattern switch keeps the current kit");

        // State restore must keep the saved kit (no kit-follow override).
        setP50 (7.0f);
        juce::MemoryBlock state;
        proc->getStateInformation (state);
        auto restore = std::make_unique<SchlagAudioProcessor>();
        restore->setPlayConfigDetails (0, 2, kSampleRate, kBlockSize);
        restore->prepareToPlay (kSampleRate, kBlockSize);
        juce::AudioBuffer<float> restoreBuffer (2, kBlockSize);
        juce::MidiBuffer restoreMidi;
        restore->processBlock (restoreBuffer, restoreMidi);
        restore->setStateInformation (state.getData(), (int) state.getSize());
        restoreBuffer.clear();
        restoreMidi.clear();
        restore->processBlock (restoreBuffer, restoreMidi);
        restore->flushPendingAsyncUpdates();
        check (std::abs (restore->getAPVTS().getRawParameterValue ("p50")->load() - 7.0f) < 0.01f,
               "state restore keeps the saved kit");
    }

    // ---- REC captures a played MIDI note into the active pattern
    {
        auto recProcessor = std::make_unique<SchlagAudioProcessor>();
        recProcessor->setPlayConfigDetails (0, 2, kSampleRate, kBlockSize);
        recProcessor->prepareToPlay (kSampleRate, kBlockSize);
        recProcessor->selectPattern (0);
        recProcessor->setRecording (true);
        recProcessor->setTransportPlaying (true);

        juce::AudioBuffer<float> buffer (2, kBlockSize);
        juce::MidiBuffer midi;
        for (int b = 0; b < 3; ++b)
        {
            midi.clear();
            buffer.clear();
            if (b == 1)
                midi.addEvent (juce::MidiMessage::noteOn (2, 60, (juce::uint8) 100), 0);
            recProcessor->processBlock (buffer, midi);
        }
        bool recordedNote = false;
        {
            std::lock_guard<std::mutex> lock (recProcessor->getPatternModel()->getMutex());
            const auto& pat = recProcessor->getPatternModel()->pattern (0);
            for (int s = 0; s < 64; ++s)
                if (schlag::stepOn (pat, 0, s))
                    recordedNote = true;
        }
        check (recordedNote, "REC captures a MIDI note into pattern 0");
        recProcessor->setRecording (false);
    }

    // ---- step velocity controls the loudness of that step in playback
    {
        auto renderStepPeak = [] (int velocity) -> float
        {
            auto p = std::make_unique<SchlagAudioProcessor>();
            p->setPlayConfigDetails (0, 2, kSampleRate, kBlockSize);
            p->prepareToPlay (kSampleRate, kBlockSize);
            {
                auto* m = p->getPatternModel();
                std::lock_guard<std::mutex> lock (m->getMutex());
                auto& pat = m->pattern (0);
                schlag::clearPattern (pat);
                schlag::toggleStep (pat, 0, 0);
                schlag::StepData d = schlag::getStep (pat, 0, 0);
                d.velocity = (uint8_t) velocity;
                schlag::setStep (pat, 0, 0, d);
                m->markDirty (0);
            }
            p->selectPattern (0);
            p->setTransportPlaying (true);
            juce::AudioBuffer<float> buffer (2, kBlockSize);
            juce::MidiBuffer midi;
            float peak = 0.0f;
            // Two bars at 120 bpm: the first kick on step 0 has decayed well
            // before the second bar, so the maximum is the step's own peak.
            for (int b = 0; b < 200; ++b)
            {
                midi.clear();
                buffer.clear();
                p->processBlock (buffer, midi);
                peak = std::max (peak, buffer.getMagnitude (0, 0, kBlockSize));
            }
            return peak;
        };
        const float lowPeak = renderStepPeak (24);
        const float highPeak = renderStepPeak (127);
        std::cout << "seqedit: velocity 24 peak=" << lowPeak
                  << " velocity 127 peak=" << highPeak << "\n";
        check (lowPeak > 0.0005f && highPeak > lowPeak * 2.0f,
               "step velocity changes the rendered loudness");
    }

    // ---- loading a preset pattern set shows its steps in the SEQ page
    {
        auto seqProcessor = std::make_unique<SchlagAudioProcessor>();
        schlag::PresetManager pm;
        auto* m = seqProcessor->getPatternModel();
        check (pm.loadProjectPatterns (0, *m), "load project 0 for SEQ display");
        PatternPage page (seqProcessor->getAPVTS(), seqProcessor.get());
        page.setSize (720, 560);
        page.patternSetLoaded();
        const auto image = page.createComponentSnapshot (
            juce::Rectangle<int> (0, 0, 720, 560));
        auto pixel = [&image] (int x, int y)
        {
            return image.getPixelAt (x, y).getARGB();
        };
        // Track 0 step 0 is active in project 0 slot 0 (project 1 has other
        // steps); the cell is drawn with the accent ink, while track 1 step 0
        // stays empty and darker.
        const int activeX = 112 + 4;
        const int activeY = 52 + 36 + 12;
        const int emptyY = 52 + 36 + 24 + 12;
        const int activePixel = pixel (activeX, activeY);
        const int emptyPixel = pixel (activeX, emptyY);
        std::cout << "seqedit: project 0 slot 0 step0 pixel=" << activePixel
                  << " empty cell=" << emptyPixel << "\n";
        check (activePixel != emptyPixel,
               "loaded pattern set renders its active steps in SEQ");
    }

    // ---- built-in ELABS/ENTROPIA pattern sets + preset -> pattern auto display
    {
        auto presetProc = std::make_unique<SchlagAudioProcessor>();
        SchlagEditorComponent component (presetProc->getAPVTS(), 0, presetProc.get());
        component.setSize (component.getWidth(), component.getHeight());
        auto* combo = findComponentIf<polyui::PresetComboBox> (
            component, [] (polyui::PresetComboBox*) { return true; });
        polyui::BrowserPopup* browser = nullptr;
        if (combo != nullptr && combo->onShowPopup != nullptr)
        {
            combo->onShowPopup();
            browser = findComponentIf<polyui::BrowserPopup> (
                component, [] (polyui::BrowserPopup*) { return true; });
        }
        auto* model = presetProc->getPatternModel();
        auto* pm = presetProc->getPresetManager();
        check (browser != nullptr && browser->onEntryChosen != nullptr,
               "preset browser available for preset->pattern test");
        check (schlag::PresetManager::getProjectCount() == 10
               && schlag::PresetManager::getProjectName (7) == "ELABS"
               && schlag::PresetManager::getProjectNonEmptyPatterns (7) == 6
               && schlag::PresetManager::getProjectName (8) == "ENTROPIA"
               && schlag::PresetManager::getProjectNonEmptyPatterns (8) == 1
               && schlag::PresetManager::getProjectName (9) == "INIT"
               && schlag::PresetManager::getProjectNonEmptyPatterns (9) == 1,
               "built-in ELABS (6), ENTROPIA (1) and INIT (1) pattern sets present");
        if (browser != nullptr && browser->onEntryChosen != nullptr)
        {
            const auto& presets = pm->getPresets();
            check ((int) presets.size() > 7 && presets[1].name == "TEKKNO"
                   && presets[2].name == "BOOM808" && presets[7].name == "NTRPBT1",
                   "preset list starts with the ELABS kits (TEKKNO, BOOM808, ..., NTRPBT1)");

            browser->onEntryChosen (1); // TEKKNO -> ELABS slot 0
            check (model->loadedProject() == 7, "preset TEKKNO loads the ELABS pattern set");
            check (model->takeRequest() == 0, "preset TEKKNO shows ELABS pattern 0");
            {
                std::lock_guard<std::mutex> lock (model->getMutex());
                check (! schlag::isEmpty (model->pattern (0)), "ELABS pattern 0 non-empty");
                schlag::toggleStep (model->pattern (0), 6, 63); // marker edit
            }
            const float tekknoP50 = presetProc->getAPVTS().getRawParameterValue ("p50")->load();
            check (std::abs (tekknoP50 - 42.0f) < 0.5f, "TEKKNO kit loaded (p50=42)");

            browser->onEntryChosen (2); // BOOM808 -> same set, ELABS slot 1 (no reload)
            check (model->loadedProject() == 7, "BOOM808 keeps the loaded ELABS set");
            check (model->takeRequest() == 1, "BOOM808 shows ELABS pattern 1");
            {
                std::lock_guard<std::mutex> lock (model->getMutex());
                check (schlag::stepOn (model->pattern (0), 6, 63),
                       "switching within ELABS keeps edits in pattern 0");
            }

            browser->onEntryChosen (7); // NTRPBT1 -> ENTROPIA slot 0
            check (model->loadedProject() == 8, "preset NTRPBT1 loads the ENTROPIA pattern set");
            check (model->takeRequest() == 0, "preset NTRPBT1 shows ENTROPIA pattern 0");
            check (! schlag::isEmpty (model->pattern (0)), "ENTROPIA pattern 0 non-empty");

            check (model->undo(), "undo preset->pattern project switch");
            check (model->loadedProject() == 7, "undo restores ELABS project");
            check (schlag::stepOn (model->pattern (0), 6, 63),
                   "undo restores ELABS edits");
            check (model->redo(), "redo preset->pattern project switch");
            check (model->loadedProject() == 8, "redo restores ENTROPIA project");

            // A kit used by several patterns (Badonka: FACTORY 3/4/5) gets a
            // selector button that cycles through all of them.
            int badonkaIndex = -1;
            for (int i = 0; i < (int) presets.size(); ++i)
                if (presets[(size_t) i].name.equalsIgnoreCase ("Badonka"))
                {
                    badonkaIndex = i;
                    break;
                }
            check (badonkaIndex >= 0, "Badonka preset present");
            if (badonkaIndex >= 0)
            {
                const auto locations = pm->getPatternLocationsForPreset (badonkaIndex);
                check (locations.size() == 3, "Badonka maps to 3 patterns");
                browser->onEntryChosen (badonkaIndex);
                check (model->loadedProject() == locations[0].project
                       && model->takeRequest() == locations[0].slot,
                       "Badonka shows its first pattern (FACTORY 3 slot 4)");
                auto* selector = findComponentIf<polyui::MacroSixPushButton> (
                    component, [] (polyui::MacroSixPushButton* b)
                               { return b->getButtonText().contains ("(1/3)"); });
                check (selector != nullptr && selector->onClick != nullptr,
                       "multi-pattern preset shows the pattern selector (1/3)");
                if (selector != nullptr && selector->onClick != nullptr)
                {
                    selector->onClick();
                    check (model->loadedProject() == locations[1].project
                           && model->takeRequest() == locations[1].slot
                           && selector->getButtonText().contains ("(2/3)"),
                           "selector cycles to Badonka pattern 2 (FACTORY 4 slot 2)");
                    selector->onClick();
                    check (model->loadedProject() == locations[2].project
                           && model->takeRequest() == locations[2].slot
                           && selector->getButtonText().contains ("(3/3)"),
                           "selector cycles to Badonka pattern 3 (FACTORY 5 slot 13)");
                    selector->onClick();
                    check (model->loadedProject() == locations[0].project
                           && model->takeRequest() == locations[0].slot
                           && selector->getButtonText().contains ("(1/3)"),
                           "selector wraps back to Badonka pattern 1");
                }
            }
        }
    }

    // ---- preset switch while playing switches the running pattern immediately
    {
        auto runProc = std::make_unique<SchlagAudioProcessor>();
        runProc->setPlayConfigDetails (0, 2, kSampleRate, kBlockSize);
        runProc->prepareToPlay (kSampleRate, kBlockSize);
        SchlagEditorComponent component (runProc->getAPVTS(), 0, runProc.get());
        component.setSize (component.getWidth(), component.getHeight());
        auto* combo = findComponentIf<polyui::PresetComboBox> (
            component, [] (polyui::PresetComboBox*) { return true; });
        polyui::BrowserPopup* browser = nullptr;
        if (combo != nullptr && combo->onShowPopup != nullptr)
        {
            combo->onShowPopup();
            browser = findComponentIf<polyui::BrowserPopup> (
                component, [] (polyui::BrowserPopup*) { return true; });
        }
        auto* model = runProc->getPatternModel();
        check (browser != nullptr && browser->onEntryChosen != nullptr,
               "preset browser available for live preset switch test");
        if (browser != nullptr && browser->onEntryChosen != nullptr)
        {
            juce::AudioBuffer<float> buffer (2, kBlockSize);
            juce::MidiBuffer midi;
            auto pump = [&] (int blocks)
            {
                for (int b = 0; b < blocks; ++b)
                {
                    midi.clear();
                    buffer.clear();
                    runProc->processBlock (buffer, midi);
                }
            };
            browser->onEntryChosen (1); // TEKKNO -> ELABS slot 0
            runProc->setTransportPlaying (true);
            pump (30);
            check (model->isRunning() && model->activePattern() == 0,
                   "playing ELABS pattern 0 before the live preset switch");

            browser->onEntryChosen (2); // BOOM808 -> ELABS slot 1
            pump (1);
            check (model->isRunning() && model->activePattern() == 1,
                   "live preset switch activates ELABS pattern 1 immediately");

            const int brownie = runProc->getPresetManager()->findPresetIndexByName ("Brownie");
            browser->onEntryChosen (brownie); // project 0 slot 0
            pump (1);
            check (model->loadedProject() == 0 && model->isRunning()
                   && model->activePattern() == 0,
                   "live preset switch to another project activates its slot immediately");

            model->requestPattern (5, true);
            pump (1);
            check (model->activePattern() == 5,
                   "immediate pattern request switches the running engine");
        }
    }

    // ---- loaded preset pattern set plays audibly
    {
        auto playProc = std::make_unique<SchlagAudioProcessor>();
        playProc->setPlayConfigDetails (0, 2, kSampleRate, kBlockSize);
        playProc->prepareToPlay (kSampleRate, kBlockSize);
        playProc->getPresetManager()->rescan();
        check (playProc->getPresetManager()->loadProjectPatterns (0, *playProc->getPatternModel()),
               "load project 0 into processor for playback");
        playProc->selectPattern (0);
        playProc->setTransportPlaying (true);
        juce::AudioBuffer<float> buffer (2, kBlockSize);
        juce::MidiBuffer midi;
        float peak = 0.0f;
        int triggered = 0;
        for (int b = 0; b < 190; ++b)
        {
            midi.clear();
            buffer.clear();
            playProc->processBlock (buffer, midi);
            peak = std::max (peak, buffer.getMagnitude (0, 0, kBlockSize));
            if (playProc->getPatternModel()->firedTriggers() != 0)
                ++triggered;
        }
        std::cout << "seqedit: preset pattern 0 playback peak=" << peak
                  << " triggeredBlocks=" << triggered << "\n";
        check (peak > 0.005f && triggered > 0,
               "preset pattern set 0 plays audibly");
    }

    // ---- choosing a preset in the header browser loads its associated
    // pattern set and shows it in SEQ (normal preset dropdown, no Pattern Sets
    // folder needed).
    {
        auto uiProcessor = std::make_unique<SchlagAudioProcessor>();
        SchlagEditorComponent component (uiProcessor->getAPVTS(), 0, uiProcessor.get());
        component.setSize (component.getWidth(), component.getHeight());
        auto* combo = findComponentIf<polyui::PresetComboBox> (
            component, [] (polyui::PresetComboBox*) { return true; });
        check (combo != nullptr && combo->onShowPopup != nullptr,
               "header preset combo opens the preset browser");
        polyui::BrowserPopup* browser = nullptr;
        if (combo != nullptr && combo->onShowPopup != nullptr)
        {
            combo->onShowPopup();
            browser = findComponentIf<polyui::BrowserPopup> (
                component, [] (polyui::BrowserPopup*) { return true; });
        }
        check (browser != nullptr && browser->onEntryChosen != nullptr,
               "preset browser has an entry callback");
        const int brownieIndex = uiProcessor->getPresetManager()->findPresetIndexByName ("Brownie");
        if (browser != nullptr && browser->onEntryChosen != nullptr && brownieIndex >= 0)
        {
            browser->onEntryChosen (brownieIndex);
            browser->setVisible (false);
        }
        check (brownieIndex >= 0 && combo != nullptr
               && combo->getSelectedId() == brownieIndex + 1,
               "selecting the preset updates the header preset dropdown");
        component.setPage (2);
        const auto image = component.createComponentSnapshot (component.getLocalBounds());
        const int x = designtokens::edgeMargin + 112 + 4;
        const int activeY = schlagui::kBodyTop + 52 + 36 + 12;
        const int emptyY = schlagui::kBodyTop + 52 + 36 + 24 + 12;
        const int activePixel = image.getPixelAt (x, activeY).getARGB();
        const int emptyPixel = image.getPixelAt (x, emptyY).getARGB();
        std::cout << "seqedit: preset-associated pattern active=" << activePixel
                  << " empty=" << emptyPixel << "\n";
        check (activePixel != emptyPixel,
               "preset selection loads its associated pattern and renders active steps in SEQ");
    }

    // ---- KIT FOLLOW gates preset -> pattern association from the main
    // preset dropdown; OFF loads only the kit and leaves the pattern alone.
    {
        auto gateProc = std::make_unique<SchlagAudioProcessor>();
        SchlagEditorComponent gateEditor (gateProc->getAPVTS(), 0, gateProc.get());
        gateEditor.setSize (gateEditor.getWidth(), gateEditor.getHeight());
        auto* gateCombo = findComponentIf<polyui::PresetComboBox> (
            gateEditor, [] (polyui::PresetComboBox*) { return true; });
        auto* gateModel = gateProc->getPatternModel();
        auto* gatePm = gateProc->getPresetManager();
        auto* kitFollow = dynamic_cast<juce::AudioParameterChoice*> (
            gateProc->getAPVTS().getParameter ("kitFollow"));
        const int brownie = gatePm->findPresetIndexByName ("Brownie");
        const int brownie2 = gatePm->findPresetIndexByName ("Brownie2");
        check (gateCombo != nullptr && gateCombo->onShowPopup != nullptr
               && kitFollow != nullptr && brownie >= 0 && brownie2 >= 0,
               "kit follow gating controls available");
        if (gateCombo != nullptr && gateCombo->onShowPopup != nullptr
            && kitFollow != nullptr && brownie >= 0 && brownie2 >= 0)
        {
            gateCombo->onShowPopup();
            auto* gateBrowser = findComponentIf<polyui::BrowserPopup> (
                gateEditor, [] (polyui::BrowserPopup*) { return true; });
            if (gateBrowser != nullptr && gateBrowser->onEntryChosen != nullptr)
            {
                kitFollow->setValueNotifyingHost (kitFollow->convertTo0to1 (0.0f));
                if (auto* p = gateProc->getAPVTS().getParameter ("p50"))
                    p->setValueNotifyingHost (p->convertTo0to1 (5.0f));
                while (gateModel->takeRequest() != schlag::PatternModel::kNoSelect) {}
                gateBrowser->onEntryChosen (brownie);
                gateBrowser->close();
                const float p50AfterOff =
                    gateProc->getAPVTS().getRawParameterValue ("p50")->load();
                check (std::abs (p50AfterOff - 5.0f) > 0.5f,
                       "KIT FOLLOW OFF loads the preset kit from the main dropdown");
                check (gateModel->takeRequest() == schlag::PatternModel::kNoSelect,
                       "KIT FOLLOW OFF keeps the current pattern from the main dropdown");
                gateCombo->onShowPopup();
                gateBrowser = findComponentIf<polyui::BrowserPopup> (
                    gateEditor, [] (polyui::BrowserPopup*) { return true; });
                if (gateBrowser != nullptr && gateBrowser->onEntryChosen != nullptr)
                {
                    kitFollow->setValueNotifyingHost (kitFollow->convertTo0to1 (1.0f));
                    gateBrowser->onEntryChosen (brownie2);
                    gateBrowser->close();
                    check (gateModel->takeRequest() == 1,
                           "KIT FOLLOW ON loads the associated pattern from the main dropdown");
                }
            }
        }
    }

    // ---- Save As uses the KLANG PresetNameDialog (name + description + folder)
    {
        struct TempPresetController : public SchlagController
        {
            explicit TempPresetController (juce::File folder) : manager (folder) {}
            schlag::PresetManager* getPresetManager() override { return &manager; }
            schlag::PresetManager manager;
        };

        const auto tempFolder = juce::File::getSpecialLocation (juce::File::tempDirectory)
                                    .getChildFile ("schlag_dialog_test");
        tempFolder.deleteRecursively();
        TempPresetController tempController (tempFolder);
        auto dialogProcessor = std::make_unique<SchlagAudioProcessor>();
        SchlagEditorComponent component (dialogProcessor->getAPVTS(), 0, &tempController);
        component.setSize (component.getWidth(), component.getHeight());
        component.setPage (0);

        auto* saveAsBtn = findComponentIf<polyui::MacroSixPushButton> (
            component, [] (polyui::MacroSixPushButton* b) { return b->getButtonText() == "Save As"; });
        check (saveAsBtn != nullptr && saveAsBtn->onClick != nullptr, "Save As button present");
        polyui::PresetNameDialog* dialog = nullptr;
        if (saveAsBtn != nullptr && saveAsBtn->onClick != nullptr)
        {
            saveAsBtn->onClick();
            dialog = findComponentIf<polyui::PresetNameDialog> (
                component, [] (polyui::PresetNameDialog*) { return true; });
        }
        check (dialog != nullptr && dialog->isVisible()
               && dialog->onAccept != nullptr,
               "Save As opens the KLANG PresetNameDialog");
        if (dialog != nullptr && dialog->onAccept != nullptr)
        {
            polyui::PresetNameDialog::State state;
            state.nameText = "Dialog Test";
            state.descriptionText = "Dialog description";
            state.folderKey = "";
            dialog->restoreState (state);
            const auto restored = dialog->getState();
            check (restored.nameText == "Dialog Test"
                   && restored.descriptionText == "Dialog description",
                   "dialog keeps name and description fields");
            dialog->onAccept ("Dialog Test", "", "Dialog description");
        }
        check (dialog != nullptr && ! dialog->isVisible(), "dialog hides after accepting");
        const auto& tempList = tempController.manager.getPresets();
        int dialogPreset = -1;
        for (int i = 0; i < (int) tempList.size(); ++i)
            if (tempList[(size_t) i].kind == schlag::PresetInfo::Kind::UserPreset
                && tempList[(size_t) i].name == "Dialog Test")
                dialogPreset = i;
        check (dialogPreset >= 0
               && tempList[(size_t) dialogPreset].description == "Dialog description",
               "dialog accepts a named preset with description");
        check (tempFolder.getChildFile ("Dialog Test.xml").existsAsFile(),
               "dialog wrote the preset XML to the user folder");

        // Save (on the now selected user preset) edits the description in place.
        auto* saveBtn = findComponentIf<polyui::MacroSixPushButton> (
            component, [] (polyui::MacroSixPushButton* b) { return b->getButtonText() == "Save"; });
        check (saveBtn != nullptr && saveBtn->onClick != nullptr, "Save button present");
        if (saveBtn != nullptr && saveBtn->onClick != nullptr)
        {
            saveBtn->onClick();
            dialog = findComponentIf<polyui::PresetNameDialog> (
                component, [] (polyui::PresetNameDialog*) { return true; });
            check (dialog != nullptr && dialog->isVisible()
                   && dialog->getState().descriptionText == "Dialog description",
                   "Save dialog shows the stored description");
            if (dialog != nullptr && dialog->onAccept != nullptr)
                dialog->onAccept ("", "", "Updated via Save");
            const auto& updatedList = tempController.manager.getPresets();
            int updatedIndex = -1;
            for (int i = 0; i < (int) updatedList.size(); ++i)
                if (updatedList[(size_t) i].kind == schlag::PresetInfo::Kind::UserPreset
                    && updatedList[(size_t) i].name == "Dialog Test")
                    updatedIndex = i;
            check (updatedIndex >= 0
                   && updatedList[(size_t) updatedIndex].description == "Updated via Save",
                   "Save dialog updates the description in place");
        }

        // Save on an embedded factory preset opens the in-place dialog
        // (no Save As folder/name fields) and stores an override under
        // .factory_overrides; the preset stays in its factory folder and no
        // user preset entry is created.
        auto* combo = findComponentIf<polyui::PresetComboBox> (
            component, [] (polyui::PresetComboBox*) { return true; });
        const int tekknoIndex = tempController.manager.findPresetIndexByName ("TEKKNO");
        polyui::BrowserPopup* browser = nullptr;
        if (combo != nullptr && combo->onShowPopup != nullptr)
        {
            combo->onShowPopup();
            browser = findComponentIf<polyui::BrowserPopup> (
                component, [] (polyui::BrowserPopup*) { return true; });
        }
        if (browser != nullptr && browser->onEntryChosen != nullptr && tekknoIndex >= 0)
        {
            browser->onEntryChosen (tekknoIndex);
            browser->setVisible (false);
        }
        check (tekknoIndex >= 0 && combo != nullptr
               && combo->getSelectedId() == tekknoIndex + 1,
               "factory preset TEKKNO selected in the header dropdown");
        int userCountBeforeFactorySave = 0;
        const int factoryListSizeBefore =
            (int) tempController.manager.getPresets().size();
        for (const auto& info : tempController.manager.getPresets())
            if (info.kind == schlag::PresetInfo::Kind::UserPreset)
                ++userCountBeforeFactorySave;
        if (auto* p = dialogProcessor->getAPVTS().getParameter ("p50"))
            p->setValueNotifyingHost (p->convertTo0to1 (61.0f));
        if (saveBtn != nullptr && saveBtn->onClick != nullptr)
        {
            saveBtn->onClick();
            dialog = findComponentIf<polyui::PresetNameDialog> (
                component, [] (polyui::PresetNameDialog*) { return true; });
            check (dialog != nullptr && dialog->isVisible()
                   && dialog->onAccept != nullptr,
                   "Save on factory preset opens the PresetNameDialog");
            if (dialog != nullptr && dialog->onAccept != nullptr)
            {
                const auto dialogState = dialog->getState();
                check (dialogState.folderKey.isEmpty()
                       && dialogState.nameText.isEmpty(),
                       "Save on factory preset opens in-place mode (no Save As name/folder)");
                dialog->onAccept ("", "", "Factory UI override");
            }
        }
        {
            const auto& factoryListAfter = tempController.manager.getPresets();
            int userCountAfter = 0;
            int factoryAfterIndex = -1;
            for (int i = 0; i < (int) factoryListAfter.size(); ++i)
            {
                if (factoryListAfter[(size_t) i].kind
                    == schlag::PresetInfo::Kind::UserPreset)
                    ++userCountAfter;
                if (factoryListAfter[(size_t) i].kind != schlag::PresetInfo::Kind::UserPreset
                    && factoryListAfter[(size_t) i].name == "TEKKNO")
                    factoryAfterIndex = i;
            }
            check (userCountAfter == userCountBeforeFactorySave
                       && (int) factoryListAfter.size() == factoryListSizeBefore,
                   "factory Save creates no user preset entry");
            check (factoryAfterIndex >= 0
                       && factoryListAfter[(size_t) factoryAfterIndex].hasOverride
                       && factoryListAfter[(size_t) factoryAfterIndex].description
                              == "Factory UI override"
                       && factoryListAfter[(size_t) factoryAfterIndex].folder == "ELABS",
                   "factory Save keeps the preset in ELABS with override and description");
            const auto overrideFile = tempFolder.getChildFile (".factory_overrides")
                                          .getChildFile ("kit-0.xml");
            check (overrideFile.existsAsFile(),
                   "factory Save wrote .factory_overrides/kit-0.xml");
            if (factoryAfterIndex >= 0
                && tempController.manager.loadPreset (factoryAfterIndex,
                                                      dialogProcessor->getAPVTS()))
            {
                const auto* p50 =
                    dialogProcessor->getAPVTS().getRawParameterValue ("p50");
                check (p50 != nullptr && std::abs (p50->load() - 61.0f) < 0.5f,
                       "factory override stores the current APVTS sound");
            }
        }
        tempFolder.deleteRecursively();
    }

    // ---- editing VELOCITY in the SEQ detail lane writes the step velocity
    {
        auto dragProcessor = std::make_unique<SchlagAudioProcessor>();
        auto* dragModel = dragProcessor->getPatternModel();
        {
            std::lock_guard<std::mutex> lock (dragModel->getMutex());
            auto& pat = dragModel->pattern (0);
            schlag::clearPattern (pat);
            schlag::toggleStep (pat, 0, 0);
            schlag::StepData d = schlag::getStep (pat, 0, 0);
            d.velocity = 127;
            schlag::setStep (pat, 0, 0, d);
        }
        PatternPage page (dragProcessor->getAPVTS(), dragProcessor.get());
        page.setSize (720, 560);
        page.patternSetLoaded();
        const auto source = juce::Desktop::getInstance().getMainMouseSource();
        const auto now = juce::Time::getCurrentTime();
        const float cellW = 828.0f / 64.0f;
        const juce::Point<float> at (112.0f + 0.5f * cellW, 268.0f + 168.0f - 12.0f);
        const juce::MouseEvent down (source, at, juce::ModifierKeys(), 1.0f,
                                     0.0f, 0.0f, 0.0f, 0.0f, &page, &page,
                                     now, at, now, 1, false);
        page.mouseDown (down);
        page.mouseUp (down);
        int velocityAfter = -1;
        {
            std::lock_guard<std::mutex> lock (dragModel->getMutex());
            velocityAfter = (int) schlag::getStep (dragModel->pattern (0), 0, 0).velocity;
        }
        std::cout << "seqedit: velocity lane drag after=" << velocityAfter << "\n";
        check (velocityAfter >= 1 && velocityAfter < 20,
               "VELOCITY detail drag lowers that step's velocity");
    }

    // ---- VELOCITY painting starts on an inactive step and fills all crossed steps
    {
        auto paintProcessor = std::make_unique<SchlagAudioProcessor>();
        auto* paintModel = paintProcessor->getPatternModel();
        {
            std::lock_guard<std::mutex> lock (paintModel->getMutex());
            auto& pat = paintModel->pattern (0);
            schlag::clearPattern (pat);
            schlag::toggleStep (pat, 0, 2); // active steps 2 and 4; 1,3,5 inactive
            schlag::toggleStep (pat, 0, 4);
        }
        PatternPage page (paintProcessor->getAPVTS(), paintProcessor.get());
        page.setSize (720, 560);
        page.patternSetLoaded();
        const auto source = juce::Desktop::getInstance().getMainMouseSource();
        const auto now = juce::Time::getCurrentTime();
        // All tracks have length <= 32 here, so 32 steps fill the grid width.
        const float cellW = 828.0f / 32.0f;
        const float y = 268.0f + 168.0f - 8.0f - 0.35f * 152.0f; // ~35% velocity
        const juce::Point<float> start (112.0f + 1.5f * cellW, y);
        const juce::Point<float> end (112.0f + 5.5f * cellW, y);
        const juce::MouseEvent down (source, start, juce::ModifierKeys(), 1.0f,
                                     0.0f, 0.0f, 0.0f, 0.0f, &page, &page,
                                     now, start, now, 1, false);
        const juce::MouseEvent drag (source, end, juce::ModifierKeys(), 1.0f,
                                     0.0f, 0.0f, 0.0f, 0.0f, &page, &page,
                                     now, start, now, 1, true);
        page.mouseDown (down);
        page.mouseDrag (drag);
        page.mouseUp (drag);
        std::array<int, 6> paintVel {};
        {
            std::lock_guard<std::mutex> lock (paintModel->getMutex());
            for (int s = 1; s <= 5; ++s)
                paintVel[(size_t) s] = (int) schlag::getStep (paintModel->pattern (0), 0, s).velocity;
        }
        std::cout << "seqedit: paint velocities 1..5 ="
                  << paintVel[1] << "," << paintVel[2] << "," << paintVel[3] << ","
                  << paintVel[4] << "," << paintVel[5] << "\n";
        check (paintVel[1] > 20 && paintVel[1] < 70
               && paintVel[1] == paintVel[2] && paintVel[2] == paintVel[3]
               && paintVel[3] == paintVel[4] && paintVel[4] == paintVel[5],
               "VELOCITY drag started on an inactive step paints every crossed step");
        check (paintModel->undo(), "paint gesture is one undo step");
        {
            std::lock_guard<std::mutex> lock (paintModel->getMutex());
            check ((int) schlag::getStep (paintModel->pattern (0), 0, 1).velocity == 127
                   && (int) schlag::getStep (paintModel->pattern (0), 0, 2).velocity == 127,
                   "one undo restores all painted velocities");
        }
    }

    // ---- 32 steps fill the full width; grid expands to 64 only past 32
    {
        auto zoomProcessor = std::make_unique<SchlagAudioProcessor>();
        auto* zoomModel = zoomProcessor->getPatternModel();
        {
            std::lock_guard<std::mutex> lock (zoomModel->getMutex());
            auto& pat = zoomModel->pattern (0);
            for (int t = 0; t < schlag::kNumTracks; ++t)
                schlag::setTrackLength (pat, t, 32);
        }
        PatternPage page (zoomProcessor->getAPVTS(), zoomProcessor.get());
        page.setSize (720, 560);
        page.patternSetLoaded();
        const auto source = juce::Desktop::getInstance().getMainMouseSource();
        const auto now = juce::Time::getCurrentTime();
        const float cellW32 = 828.0f / 32.0f;
        const juce::Point<float> at (112.0f + 10.5f * cellW32, 88.0f + 12.0f);
        const juce::MouseEvent click (source, at, juce::ModifierKeys(), 1.0f,
                                      0.0f, 0.0f, 0.0f, 0.0f, &page, &page,
                                      now, at, now, 1, false);
        page.mouseDown (click);
        page.mouseUp (click);
        {
            std::lock_guard<std::mutex> lock (zoomModel->getMutex());
            check (schlag::stepOn (zoomModel->pattern (0), 0, 10),
                   "<=32 steps: 32 columns fill the width (click at step 10)");
            schlag::setTrackLength (zoomModel->pattern (0), 0, 33);
        }
        page.patternSetLoaded(); // refresh cached with length 33 -> 64 columns
        page.mouseDown (click);
        page.mouseUp (click);
        {
            std::lock_guard<std::mutex> lock (zoomModel->getMutex());
            check (schlag::stepOn (zoomModel->pattern (0), 0, 21)
                   && schlag::stepOn (zoomModel->pattern (0), 0, 10),
                   ">32 steps: grid expands to 64 columns (same x hits step 21)");
        }
    }

    // ---- double click on the length box resets to the preset's original length
    {
        auto lenProcessor = std::make_unique<SchlagAudioProcessor>();
        auto* lenModel = lenProcessor->getPatternModel();
        const auto& pm = *lenProcessor->getPresetManager();
        check (pm.loadProjectPatterns (0, *lenModel), "load project for length reset");
        const int originalLength = pm.getProjectTrackLength (0, 0, 0);
        {
            std::lock_guard<std::mutex> lock (lenModel->getMutex());
            schlag::setTrackLength (lenModel->pattern (0), 0, 37);
        }
        PatternPage page (lenProcessor->getAPVTS(), lenProcessor.get());
        page.setSize (720, 560);
        page.patternSetLoaded();
        const auto source = juce::Desktop::getInstance().getMainMouseSource();
        const auto now = juce::Time::getCurrentTime();
        const juce::Point<float> at (87.0f, 98.0f + 12.0f);
        const juce::MouseEvent dbl (source, at, juce::ModifierKeys(), 1.0f,
                                    0.0f, 0.0f, 0.0f, 0.0f, &page, &page,
                                    now, at, now, 2, false);
        page.mouseDown (dbl);
        page.mouseUp (dbl);
        int afterReset = 0;
        {
            std::lock_guard<std::mutex> lock (lenModel->getMutex());
            afterReset = (int) schlag::trackLength (lenModel->pattern (0), 0);
        }
        std::cout << "seqedit: length double-click reset=" << afterReset
                  << " preset=" << originalLength << "\n";
        check (originalLength > 0 && afterReset == originalLength,
               "double click resets track length to the preset default");
        check (lenModel->undo(), "length double-click is undoable");
        {
            std::lock_guard<std::mutex> lock (lenModel->getMutex());
            check ((int) schlag::trackLength (lenModel->pattern (0), 0) == 37,
                   "undo restores the edited track length");
        }
    }

    // ---- drags started in the gap left of the grid or from an inactive
    // right block paint/invert the touched active steps.
    {
        auto invertProcessor = std::make_unique<SchlagAudioProcessor>();
        auto* invertModel = invertProcessor->getPatternModel();
        PatternPage page (invertProcessor->getAPVTS(), invertProcessor.get());
        page.setSize (720, 560);
        const auto source = juce::Desktop::getInstance().getMainMouseSource();
        const auto now = juce::Time::getCurrentTime();
        const float cellW = 828.0f / 32.0f;
        const float rowY = 88.0f + 12.0f;
        auto dragTo = [&] (float startX, float endX)
        {
            const juce::Point<float> start (startX, rowY);
            const juce::Point<float> end (endX, rowY);
            const juce::MouseEvent down (source, start, juce::ModifierKeys(), 1.0f,
                                         0.0f, 0.0f, 0.0f, 0.0f, &page, &page,
                                         now, start, now, 1, false);
            const juce::MouseEvent drag (source, end, juce::ModifierKeys(), 1.0f,
                                         0.0f, 0.0f, 0.0f, 0.0f, &page, &page,
                                         now, start, now, 1, true);
            page.mouseDown (down);
            page.mouseDrag (drag);
            page.mouseUp (drag);
        };
        auto patternOn = [&] (int track, int step)
        {
            std::lock_guard<std::mutex> lock (invertModel->getMutex());
            return schlag::stepOn (invertModel->pattern (0), track, step);
        };
        auto clearForDrag = [&] (std::initializer_list<int> onSteps)
        {
            std::lock_guard<std::mutex> lock (invertModel->getMutex());
            auto& pat = invertModel->pattern (0);
            schlag::clearPattern (pat);
            for (int t = 0; t < schlag::kNumTracks; ++t)
                schlag::setTrackLength (pat, t, 16);
            for (int s : onSteps)
                schlag::toggleStep (pat, 0, s);
        };
        // Empty lane from left gap -> steps 0..3 become active.
        clearForDrag ({});
        page.patternSetLoaded();
        dragTo (104.0f, 112.0f + 3.5f * cellW);
        check (patternOn (0, 0) && patternOn (0, 1) && patternOn (0, 2)
                   && patternOn (0, 3) && ! patternOn (0, 4),
               "left-gap drag paints empty lane steps from the edge");
        // Existing steps are inverted by the left-gap drag.
        clearForDrag ({ 1, 2 });
        page.patternSetLoaded();
        dragTo (104.0f, 112.0f + 3.5f * cellW);
        check (patternOn (0, 0) && ! patternOn (0, 1) && ! patternOn (0, 2)
                   && patternOn (0, 3) && ! patternOn (0, 4),
               "left-gap drag inverts existing steps 0..3");
        // From an inactive right block (step 20, length 16) drag left into lane.
        clearForDrag ({ 14 });
        page.patternSetLoaded();
        dragTo (112.0f + 20.5f * cellW, 112.0f + 12.5f * cellW);
        bool rightInverted = patternOn (0, 12) && patternOn (0, 13)
                             && ! patternOn (0, 14) && patternOn (0, 15)
                             && ! patternOn (0, 11);
        check (rightInverted,
               "right inactive-block drag inverts active steps 12..15");
    }

    // ---- per-track lengths: a shorter lane wraps on its own and must not
    // shorten the other lanes (engine step indices + rendered playback).
    {
        auto laneProcessor = std::make_unique<SchlagAudioProcessor>();
        laneProcessor->setPlayConfigDetails (0, 2, kSampleRate, kBlockSize);
        laneProcessor->prepareToPlay (kSampleRate, kBlockSize);
        if (auto* seqOn = laneProcessor->getAPVTS().getParameter ("seqOn"))
            seqOn->setValueNotifyingHost (seqOn->convertTo0to1 (1.0f));
        auto* laneModel = laneProcessor->getPatternModel();
        {
            std::lock_guard<std::mutex> lock (laneModel->getMutex());
            auto& pat = laneModel->pattern (0);
            schlag::clearPattern (pat);
            for (int t = 0; t < schlag::kNumTracks; ++t)
                schlag::setTrackLength (pat, t, 16);
            schlag::setTrackLength (pat, 0, 8);
            for (int s = 0; s < 16; ++s)
            {
                if (s % 4 == 0)
                    schlag::toggleStep (pat, 0, s);
                schlag::toggleStep (pat, 1, s);
            }
        }
        laneModel->markDirty (0);
        laneProcessor->selectPattern (0);
        laneProcessor->setTransportPlaying (true);
        juce::AudioBuffer<float> buffer (2, kBlockSize);
        juce::MidiBuffer midi;
        int maxStep0 = 0;
        int maxStep1 = 0;
        int last0 = -1;
        int last1 = -1;
        bool independentWrap = false;
        bool rangesOk = true;
        for (int b = 0; b < 420; ++b)
        {
            midi.clear();
            buffer.clear();
            laneProcessor->processBlock (buffer, midi);
            const int s0 = (int) laneModel->stepIndex (0);
            const int s1 = (int) laneModel->stepIndex (1);
            if (s0 < 0 || s0 > 7 || s1 < 0 || s1 > 15)
                rangesOk = false;
            maxStep0 = juce::jmax (maxStep0, s0);
            maxStep1 = juce::jmax (maxStep1, s1);
            if (last0 == 7 && s0 == 0 && last1 >= 0 && last1 != 7 && s1 != last1)
                independentWrap = true;
            last0 = s0;
            last1 = s1;
        }
        std::cout << "seqedit: lane lengths maxStep0=" << maxStep0
                  << " maxStep1=" << maxStep1 << " independent=" << independentWrap << "\n";
        check (rangesOk && maxStep0 <= 7 && maxStep1 > 7,
               "short lane 0 stays within 8 steps while lane 1 reaches steps beyond 8");
        check (independentWrap,
               "short lane wraps independently without resetting the other lane");
    }

    // ---- NOTE lane edits the step note and turns NOTE LOCK off
    {
        auto noteProcessor = std::make_unique<SchlagAudioProcessor>();
        auto* noteModel = noteProcessor->getPatternModel();
        {
            std::lock_guard<std::mutex> lock (noteModel->getMutex());
            auto& pat = noteModel->pattern (0);
            schlag::clearPattern (pat);
            schlag::toggleStep (pat, 0, 0);
            schlag::StepData d = schlag::getStep (pat, 0, 0);
            d.note = 60;
            schlag::setStep (pat, 0, 0, d);
        }
        if (auto* p = noteProcessor->getAPVTS().getParameter ("noteLock"))
            p->setValueNotifyingHost (p->convertTo0to1 (1.0f)); // force ON
        PatternPage page (noteProcessor->getAPVTS(), noteProcessor.get());
        page.setSize (720, 560);
        page.patternSetLoaded();
        auto* noteTab = findComponentIf<polyui::MacroSixPushButton> (
            page, [] (polyui::MacroSixPushButton* b) { return b->getButtonText() == "NOTE"; });
        check (noteTab != nullptr && noteTab->onClick != nullptr, "NOTE detail tab present");
        if (noteTab != nullptr && noteTab->onClick != nullptr)
        {
            noteTab->onClick();
            const auto source = juce::Desktop::getInstance().getMainMouseSource();
            const auto now = juce::Time::getCurrentTime();
            const float cellW = 828.0f / 32.0f;
            const float topY = 268.0f + 168.0f - 8.0f - 0.9f * 152.0f; // high note
            const juce::Point<float> at (112.0f + 0.5f * cellW, topY);
            const juce::MouseEvent down (source, at, juce::ModifierKeys(), 1.0f,
                                         0.0f, 0.0f, 0.0f, 0.0f, &page, &page,
                                         now, at, now, 1, false);
            page.mouseDown (down);
            page.mouseUp (down);
            int noteAfter = 0;
            {
                std::lock_guard<std::mutex> lock (noteModel->getMutex());
                noteAfter = (int) schlag::getStep (noteModel->pattern (0), 0, 0).note;
            }
            const float lock = noteProcessor->getAPVTS().getRawParameterValue ("noteLock")->load();
            std::cout << "seqedit: NOTE lane edit note=" << noteAfter
                      << " noteLock=" << lock << "\n";
            check (noteAfter > 100, "NOTE lane drag changes the step note");
            check (lock < 0.5f, "NOTE lane edit turns NOTE LOCK off");
        }
    }

    // ---- VELOCITY edit while the sequencer is playing reaches the engine
    {
        auto liveProc = std::make_unique<SchlagAudioProcessor>();
        liveProc->setPlayConfigDetails (0, 2, kSampleRate, kBlockSize);
        liveProc->prepareToPlay (kSampleRate, kBlockSize);
        auto* liveModel = liveProc->getPatternModel();
        {
            std::lock_guard<std::mutex> lock (liveModel->getMutex());
            auto& pat = liveModel->pattern (0);
            schlag::clearPattern (pat);
            schlag::toggleStep (pat, 0, 0);
            schlag::setTrackLength (pat, 0, 1); // step 0 repeats every 16th
            schlag::StepData d = schlag::getStep (pat, 0, 0);
            d.velocity = 127;
            schlag::setStep (pat, 0, 0, d);
            liveModel->markDirty (0);
        }
        liveProc->selectPattern (0);
        liveProc->setTransportPlaying (true);
        juce::AudioBuffer<float> buffer (2, kBlockSize);
        juce::MidiBuffer midi;
        auto peakFor = [&] (int blocks)
        {
            float peak = 0.0f;
            for (int b = 0; b < blocks; ++b)
            {
                midi.clear();
                buffer.clear();
                liveProc->processBlock (buffer, midi);
                peak = std::max (peak, buffer.getMagnitude (0, 0, kBlockSize));
            }
            return peak;
        };
        const float before = peakFor (24);
        PatternPage page (liveProc->getAPVTS(), liveProc.get());
        page.setSize (720, 560);
        page.patternSetLoaded();
        const auto source = juce::Desktop::getInstance().getMainMouseSource();
        const auto now = juce::Time::getCurrentTime();
        const float cellW = 828.0f / 64.0f;
        const juce::Point<float> at (112.0f + 0.5f * cellW, 268.0f + 168.0f - 12.0f);
        const juce::MouseEvent down (source, at, juce::ModifierKeys(), 1.0f,
                                     0.0f, 0.0f, 0.0f, 0.0f, &page, &page,
                                     now, at, now, 1, false);
        page.mouseDown (down);
        page.mouseUp (down);
        const float editedVelocity = (float) schlag::getStep (liveModel->pattern (0), 0, 0).velocity;
        peakFor (40); // let the previous loud steps decay
        const float after = peakFor (24);
        std::cout << "seqedit: live velocity edit after=" << editedVelocity
                  << " beforePeak=" << before << " afterPeak=" << after << "\n";
        check (before > 0.01f && after > 0.0005f && after < before * 0.5f,
               "velocity edit during playback changes the sound immediately");
    }

    // ---- master sample rate at 1 is still audible
    {
        auto srProcessor = std::make_unique<SchlagAudioProcessor>();
        auto& st = srProcessor->getAPVTS();
        if (auto* p = st.getParameter ("p114"))
            p->setValueNotifyingHost (0.0f); // normalized minimum = 1
        srProcessor->setPlayConfigDetails (0, 2, kSampleRate, kBlockSize);
        srProcessor->prepareToPlay (kSampleRate, kBlockSize);
        juce::AudioBuffer<float> buffer (2, kBlockSize);
        juce::MidiBuffer midi;
        float peak = 0.0f;
        for (int b = 0; b < 20; ++b)
        {
            midi.clear();
            buffer.clear();
            if (b == 0)
                midi.addEvent (juce::MidiMessage::noteOn (1, 36, (juce::uint8) 100), 0);
            srProcessor->processBlock (buffer, midi);
            peak = std::max (peak, buffer.getMagnitude (0, 0, kBlockSize));
        }
        std::cout << "seqedit: p114=1 peak=" << peak << "\n";
        check (peak > 0.001f, "master sample rate left end (1) still produces sound");
    }

    // ---- voice Copy/Paste buttons + tooltips (UI change)
    {
        auto uiProcessor = std::make_unique<SchlagAudioProcessor>();
        SchlagEditorComponent component (uiProcessor->getAPVTS(), 0, uiProcessor.get());
        component.setSize (component.getWidth(), component.getHeight());
        auto* copyBtn = findComponentIf<polyui::MacroSixPushButton> (
            component, [] (polyui::MacroSixPushButton* b)
                       { return b->getButtonText() == "Copy Voice"; });
        auto* pasteBtn = findComponentIf<polyui::MacroSixPushButton> (
            component, [] (polyui::MacroSixPushButton* b)
                       { return b->getButtonText() == "Paste Voice"; });
        check (copyBtn != nullptr && pasteBtn != nullptr,
               "voice buttons read Copy Voice / Paste Voice");
        check (copyBtn != nullptr && copyBtn->getTooltip().isEmpty()
               && copyBtn->getProperties()["tooltipKey"].toString() == "copyVoice"
               && pasteBtn != nullptr && pasteBtn->getTooltip().isEmpty()
               && pasteBtn->getProperties()["tooltipKey"].toString() == "pasteVoice",
               "Copy/Paste tooltips are keyed and empty by default (no native tooltip text).");
    }

    // ---- LFO Sync is an Off/On switch; Freq selects the division when on
    {
        auto lfoProcessor = std::make_unique<SchlagAudioProcessor>();
        SchlagEditorComponent component (lfoProcessor->getAPVTS(), 0, lfoProcessor.get());
        component.setSize (component.getWidth(), component.getHeight());
        auto* syncToggle = findComponentIf<LfoSyncToggle> (
            component, [] (LfoSyncToggle*) { return true; });
        auto* freqKnob = findComponentIf<polyui::MacroSixKnob> (
            component, [] (polyui::MacroSixKnob* k)
                       { return k->getParameterId() == "p115"; });
        auto* divisionKnob = findComponentIf<polyui::MacroSixKnob> (
            component, [] (polyui::MacroSixKnob* k)
                       { return k->getParameterId() == "p179"; });
        check (syncToggle != nullptr && freqKnob != nullptr && divisionKnob != nullptr,
               "LFO Sync switch and division knob exist");
        std::function<bool (juce::Component&, const juce::String&)> hasLabelText;
        hasLabelText = [&hasLabelText] (juce::Component& root, const juce::String& wanted)
        {
            if (auto* label = dynamic_cast<juce::Label*> (&root))
                if (label->getText().equalsIgnoreCase (wanted))
                    return true;
            for (auto* child : root.getChildren())
                if (child != nullptr && hasLabelText (*child, wanted))
                    return true;
            return false;
        };
        if (syncToggle != nullptr && freqKnob != nullptr && divisionKnob != nullptr)
        {
            check (! syncToggle->isSyncOn() && freqKnob->isVisible()
                   && ! divisionKnob->isVisible()
                   && hasLabelText (*freqKnob, "FREQ"),
                   "LFO Sync starts Off and shows the free Freq knob");
            const auto source = juce::Desktop::getInstance().getMainMouseSource();
            const auto now = juce::Time::getCurrentTime();
            const juce::Point<float> pos ((float) syncToggle->getWidth() * 0.5f, 32.0f);
            const juce::MouseEvent click (source, pos, juce::ModifierKeys(), 1.0f,
                                          0.0f, 0.0f, 0.0f, 0.0f, syncToggle, syncToggle,
                                          now, pos, now, 1, false);
            syncToggle->mouseDown (click);
            auto* syncRaw = lfoProcessor->getAPVTS().getRawParameterValue ("p179");
            const int syncIndex = syncRaw != nullptr
                                      ? (int) std::lround ((double) syncRaw->load())
                                      : -1;
            check (syncToggle->isSyncOn() && syncIndex == 6
                   && ! freqKnob->isVisible() && divisionKnob->isVisible()
                   && divisionKnob->getValueText() == "1/4"
                   && hasLabelText (*divisionKnob, "BEATS")
                   && ! hasLabelText (*divisionKnob, "FREQ"),
                   "LFO Sync turns on with 1/4 and swaps FREQ to a BEATS division knob");
            syncToggle->mouseDown (click);
            const int offIndex = syncRaw != nullptr
                                     ? (int) std::lround ((double) syncRaw->load())
                                     : -1;
            check (! syncToggle->isSyncOn() && offIndex == 0
                   && freqKnob->isVisible() && ! divisionKnob->isVisible(),
                   "LFO Sync turns off again and restores the free Freq knob");
        }
    }

    // ---- SEQ COPY/PASTE buttons operate on the selected pattern slot
    {
        auto copyProc = std::make_unique<SchlagAudioProcessor>();
        auto* copyModel = copyProc->getPatternModel();
        {
            std::lock_guard<std::mutex> lock (copyModel->getMutex());
            auto& p0 = copyModel->pattern (0);
            schlag::clearPattern (p0);
            schlag::toggleStep (p0, 0, 0);
            auto d = schlag::getStep (p0, 0, 0);
            d.velocity = 88;
            schlag::setStep (p0, 0, 0, d);
        }
        PatternPage page (copyProc->getAPVTS(), copyProc.get());
        page.setSize (720, 560);
        page.patternSetLoaded();
        auto* copyBtn = findComponentIf<polyui::MacroSixPushButton> (
            page, [] (polyui::MacroSixPushButton* b) { return b->getButtonText() == "COPY"; });
        auto* pasteBtn = findComponentIf<polyui::MacroSixPushButton> (
            page, [] (polyui::MacroSixPushButton* b) { return b->getButtonText() == "PASTE"; });
        check (copyBtn != nullptr && copyBtn->onClick != nullptr
               && pasteBtn != nullptr && pasteBtn->onClick != nullptr,
               "SEQ has pattern COPY/PASTE buttons at the pattern row");
        if (copyBtn != nullptr && pasteBtn != nullptr)
        {
            check (! pasteBtn->isEnabled(), "PASTE is disabled before COPY");
            copyBtn->onClick();
            check (pasteBtn->isEnabled(), "COPY enables PASTE");
            auto* patternCombo = findComponentIf<juce::ComboBox> (
                page, [] (juce::ComboBox* c) { return c->getNumItems() == schlag::kNumPatterns; });
            check (patternCombo != nullptr, "pattern selector found");
            if (patternCombo != nullptr)
                patternCombo->setSelectedId (2, juce::sendNotificationSync); // PATTERN 02
            pasteBtn->onClick();
            {
                std::lock_guard<std::mutex> lock (copyModel->getMutex());
                check (schlag::stepOn (copyModel->pattern (1), 0, 0)
                       && schlag::getStep (copyModel->pattern (1), 0, 0).velocity == 88,
                       "PASTE copies the pattern into the selected slot");
            }
            check (page.undoEdit(), "pattern paste is undoable");
            {
                std::lock_guard<std::mutex> lock (copyModel->getMutex());
                check (! schlag::stepOn (copyModel->pattern (1), 0, 0),
                       "undo removes the pasted pattern");
            }
        }
    }

    // ---- SEQ pattern dropdown switches the pattern the engine plays
    {
        auto dropProc = std::make_unique<SchlagAudioProcessor>();
        auto* dropModel = dropProc->getPatternModel();
        auto* dropPm = dropProc->getPresetManager();
        dropProc->setPlayConfigDetails (0, 2, kSampleRate, kBlockSize);
        dropProc->prepareToPlay (kSampleRate, kBlockSize);
        check (dropPm->loadProjectPatterns (0, *dropModel),
               "pattern set loaded for dropdown switch test");
        PatternPage page (dropProc->getAPVTS(), dropProc.get());
        page.setSize (720, 560);
        page.patternSetLoaded();
        juce::AudioBuffer<float> buffer (2, kBlockSize);
        juce::MidiBuffer midi;
        auto pump = [&]
        {
            midi.clear();
            buffer.clear();
            dropProc->processBlock (buffer, midi);
        };
        pump();
        auto* patternCombo = findComponentIf<juce::ComboBox> (
            page, [] (juce::ComboBox* c)
                  { return c->getNumItems() == schlag::kNumPatterns; });
        check (patternCombo != nullptr, "pattern dropdown exists for switch test");
        if (patternCombo != nullptr)
        {
            patternCombo->setSelectedId (2, juce::sendNotificationSync); // Pattern 02 (slot 1)
            check (patternCombo->getSelectedId() == 2,
                   "pattern dropdown keeps the chosen pattern displayed");
            pump();
            pump();
            std::cout << "seqedit: dropdown switch activePattern="
                      << (int) dropModel->activePattern()
                      << " pending=" << (int) dropModel->pendingPattern() << "\n";
            check (dropModel->activePattern() == 1,
                   "pattern dropdown selection switches the engine's active pattern");
        }
        page.patternSetLoaded();
    }

    // ---- SEQ Load/Save buttons: Load opens the pattern browser, SAVE opens
    // the user pattern set dialog; loading a Pattern Set never changes the kit.
    {
        auto seqProcessor = std::make_unique<SchlagAudioProcessor>();
        SchlagEditorComponent component (seqProcessor->getAPVTS(), 0, seqProcessor.get());
        component.setSize (component.getWidth(), component.getHeight());
        component.setPage (2);
        auto* loadPattern = findComponentIf<polyui::MacroSixPushButton> (
            component, [] (polyui::MacroSixPushButton* b)
                       { return b->getButtonText() == "LOAD"; });
        auto* savePattern = findComponentIf<polyui::MacroSixPushButton> (
            component, [] (polyui::MacroSixPushButton* b)
                       { return b->getButtonText() == "SAVE"; });
        check (loadPattern != nullptr && savePattern != nullptr,
               "SEQ has LOAD and SAVE pattern buttons");
        if (savePattern != nullptr && savePattern->onClick != nullptr)
        {
            savePattern->onClick();
            auto* dialog = findComponentIf<polyui::PresetNameDialog> (
                component, [] (polyui::PresetNameDialog*) { return true; });
            check (dialog != nullptr && dialog->isVisible(),
                   "SAVE opens the user pattern set dialog");
            if (dialog != nullptr && dialog->onCancel != nullptr)
                dialog->onCancel();
        }
        auto* seqCombo = findComponentIf<polyui::PresetComboBox> (
            component, [] (polyui::PresetComboBox*) { return true; });
        const float p50Before = seqProcessor->getAPVTS().getRawParameterValue ("p50")->load();
        const int selectedBefore = seqCombo != nullptr ? seqCombo->getSelectedId() : -1;
        if (loadPattern != nullptr && loadPattern->onClick != nullptr)
        {
            loadPattern->onClick();
            auto* browser = findComponentIf<polyui::BrowserPopup> (
                component, [] (polyui::BrowserPopup*) { return true; });
            check (browser != nullptr && browser->isVisible()
                   && browser->leftHeaderTitle == "LOAD PATTERN",
                   "LOAD opens the preset browser in pattern mode");
            if (browser != nullptr && browser->onEntryChosen != nullptr)
            {
                auto* pm = seqProcessor->getPresetManager();
                auto* model = seqProcessor->getPatternModel();
                // Pattern Sets are offered in the LOAD PATTERN browser and
                // load a complete user/built-in set (project 0 here).
                browser->onEntryChosen (1000); // kPatternSetIdBase + project 0
                check (model->loadedProject() == 0,
                       "choosing a Pattern Set in LOAD PATTERN loads that set");
                const float p50AfterSet =
                    seqProcessor->getAPVTS().getRawParameterValue ("p50")->load();
                const int selectedAfterSet = seqCombo != nullptr ? seqCombo->getSelectedId() : -1;
                check (std::abs (p50AfterSet - p50Before) < 0.01f && selectedAfterSet == selectedBefore,
                       "loading a Pattern Set in SEQ leaves the current kit untouched");
            }
            if (browser != nullptr)
                browser->close();
            // Reopen LOAD PATTERN so the browser is in pattern mode again for
            // the preset-with-associated-pattern choice.
            loadPattern->onClick();
            auto* browser2 = findComponentIf<polyui::BrowserPopup> (
                component, [] (polyui::BrowserPopup*) { return true; });
            if (browser2 != nullptr && browser2->onEntryChosen != nullptr)
            {
                auto* pm = seqProcessor->getPresetManager();
                auto* model = seqProcessor->getPatternModel();
                const int badonka = pm->findPresetIndexByName ("Badonka");
                const auto locations = pm->getPatternLocationsForPreset (badonka);
                browser2->onEntryChosen (badonka);
                check (! locations.empty()
                       && model->loadedProject() == locations.front().project,
                       "choosing a preset in LOAD PATTERN loads its pattern set");
                check (std::abs (seqProcessor->getAPVTS().getRawParameterValue ("p50")->load() - p50Before) < 0.01f,
                       "choosing a preset in LOAD PATTERN also leaves the kit untouched");
            }
            if (browser2 != nullptr)
                browser2->close();
        }
    }

    // ---- Loading a pattern from another preset via SEQ LOAD never changes
    // the kit (APVTS and engine), even with PRESETS CHANGE KITS ON. Only the
    // main preset dropdown may swap the pattern together with the kit.
    {
        auto proc = std::make_unique<SchlagAudioProcessor>();
        proc->setPlayConfigDetails (0, 2, kSampleRate, kBlockSize);
        proc->prepareToPlay (kSampleRate, kBlockSize);
        auto& st = proc->getAPVTS();
        auto* pm = proc->getPresetManager();
        auto* model = proc->getPatternModel();
        SchlagEditorComponent component (st, 0, proc.get());
        component.setSize (component.getWidth(), component.getHeight());
        component.setPage (2);
        if (auto* kf = dynamic_cast<juce::AudioParameterChoice*> (st.getParameter ("kitFollow")))
            kf->setValueNotifyingHost (kf->convertTo0to1 (1.0f)); // ON
        const int kitPreset = pm->findPresetIndexByName ("Brownie");
        const int otherPreset = pm->findPresetIndexByName ("Badonka");
        const auto otherLocations = pm->getPatternLocationsForPreset (otherPreset);
        auto* combo = findComponentIf<polyui::PresetComboBox> (
            component, [] (polyui::PresetComboBox*) { return true; });
        if (combo != nullptr && combo->onShowPopup != nullptr && kitPreset >= 0)
        {
            combo->onShowPopup();
            auto* browser = findComponentIf<polyui::BrowserPopup> (
                component, [] (polyui::BrowserPopup*) { return true; });
            if (browser != nullptr && browser->onEntryChosen != nullptr)
            {
                browser->onEntryChosen (kitPreset);
                browser->setVisible (false);
            }
        }
        juce::AudioBuffer<float> buffer (2, kBlockSize);
        juce::MidiBuffer midi;
        midi.clear();
        buffer.clear();
        proc->processBlock (buffer, midi);
        const float p50Before = st.getRawParameterValue ("p50")->load();
        const float morphKitABefore = st.getRawParameterValue ("morphKitA")->load();
        const int selectedPresetBefore = combo != nullptr ? combo->getSelectedId() : -1;
        const uint8_t engineP50Before = proc->getEngine().getParam (50);

        auto* loadPattern = findComponentIf<polyui::MacroSixPushButton> (
            component, [] (polyui::MacroSixPushButton* b)
                       { return b->getButtonText() == "LOAD"; });
        if (loadPattern != nullptr && loadPattern->onClick != nullptr)
        {
            loadPattern->onClick();
            auto* browser = findComponentIf<polyui::BrowserPopup> (
                component, [] (polyui::BrowserPopup*) { return true; });
            if (browser != nullptr && browser->onEntryChosen != nullptr && otherPreset >= 0)
            {
                // BrowserPopup::activateEntry() closes first and then calls
                // onEntryChosen; mirror that real order.
                browser->close();
                browser->onEntryChosen (otherPreset);
            }
        }
        midi.clear();
        buffer.clear();
        proc->processBlock (buffer, midi);
        const float p50After = st.getRawParameterValue ("p50")->load();
        const float morphKitAAfter = st.getRawParameterValue ("morphKitA")->load();
        const uint8_t engineP50After = proc->getEngine().getParam (50);
        const int selectedPresetAfter = combo != nullptr ? combo->getSelectedId() : -1;
        const bool loadedOtherPattern = ! otherLocations.empty()
                                        && model->loadedProject() == otherLocations.front().project;
        std::cout << "seqedit: SEQ pattern load kit check p50=" << p50Before << "->"
                  << p50After << " engine=" << (int) engineP50Before << "->"
                  << (int) engineP50After << " kitA=" << morphKitABefore << "->"
                  << morphKitAAfter << " preset=" << selectedPresetBefore << "->"
                  << selectedPresetAfter << " locations=" << (int) otherLocations.size() << "\n";
        check (! otherLocations.empty()
               && selectedPresetAfter == selectedPresetBefore
               && std::abs (p50After - p50Before) < 0.01f
               && engineP50After == engineP50Before
               && std::abs (morphKitAAfter - morphKitABefore) < 0.01f,
               "SEQ LOAD of a pattern from another preset keeps kit and Kit A unchanged");
        check (loadedOtherPattern,
               "SEQ LOAD in pattern mode still loads the chosen pattern set");
    }

    // ---- Sequencer MIDI output switch publishes outgoing sequencer notes
    {
        auto runPattern = [&] (bool midiOutOn, int& noteOns, int& noteOffs,
                               int& firstNote, int& firstVelocity)
        {
            auto proc = std::make_unique<SchlagAudioProcessor>();
            proc->setPlayConfigDetails (0, 2, kSampleRate, kBlockSize);
            proc->prepareToPlay (kSampleRate, kBlockSize);
            auto& st = proc->getAPVTS();
            if (auto* p = st.getParameter ("midiOut"))
                p->setValueNotifyingHost (p->convertTo0to1 (midiOutOn ? 1.0f : 0.0f));
            {
                auto* m = proc->getPatternModel();
                std::lock_guard<std::mutex> lock (m->getMutex());
                auto& pat = m->pattern (0);
                schlag::clearPattern (pat);
                schlag::toggleStep (pat, 0, 0);
                schlag::StepData d0 = schlag::getStep (pat, 0, 0);
                d0.velocity = 97;
                d0.note = 60;
                schlag::setStep (pat, 0, 0, d0);
                schlag::toggleStep (pat, 0, 4);
                schlag::StepData d1 = schlag::getStep (pat, 0, 4);
                d1.velocity = 64;
                d1.note = 62;
                schlag::setStep (pat, 0, 4, d1);
                m->markDirty (0);
            }
            proc->selectPattern (0);
            proc->setTransportPlaying (true);
            juce::AudioBuffer<float> buffer (2, kBlockSize);
            juce::MidiBuffer midi;
            noteOns = noteOffs = 0;
            firstNote = -1;
            firstVelocity = -1;
            for (int b = 0; b < 140; ++b)
            {
                midi.clear();
                buffer.clear();
                proc->processBlock (buffer, midi);
                for (const auto metadata : midi)
                {
                    const auto msg = metadata.getMessage();
                    if (msg.isNoteOn())
                    {
                        ++noteOns;
                        if (firstNote < 0)
                        {
                            firstNote = msg.getNoteNumber();
                            firstVelocity = (int) msg.getVelocity();
                        }
                    }
                    else if (msg.isNoteOff())
                        ++noteOffs;
                }
            }
        };

        int onNoteOns = 0, onNoteOffs = 0, firstNote = -1, firstVelocity = -1;
        runPattern (true, onNoteOns, onNoteOffs, firstNote, firstVelocity);
        std::cout << "seqedit: MIDI out noteOns=" << onNoteOns
                  << " noteOffs=" << onNoteOffs
                  << " firstNote=" << firstNote
                  << " firstVelocity=" << firstVelocity << "\n";
        check (onNoteOns >= 2 && onNoteOffs >= 1
               && (firstNote == 60 || firstNote == 62)
               && (firstVelocity == 97 || firstVelocity == 64),
               "MIDI output switch sends sequencer notes with step note/velocity");

        int offNoteOns = 0, offNoteOffs = 0, offFirstNote = -1, offFirstVelocity = -1;
        runPattern (false, offNoteOns, offNoteOffs, offFirstNote, offFirstVelocity);
        check (offNoteOns == 0 && offNoteOffs == 0,
               "MIDI output switched off sends no notes");
    }

    // ---- Master TUNE transposes sequenced notes (audio and MIDI output)
    // while playing, without altering the stored step note.
    {
        auto renderSeq = [&] (int masterTune, int& midiNoteOut, int& storedNoteOut)
            -> std::vector<float>
        {
            auto proc = std::make_unique<SchlagAudioProcessor>();
            proc->setPlayConfigDetails (0, 2, kSampleRate, kBlockSize);
            proc->prepareToPlay (kSampleRate, kBlockSize);
            auto& st = proc->getAPVTS();
            if (auto* mt = st.getParameter ("masterTune"))
                mt->setValueNotifyingHost (mt->convertTo0to1 ((float) masterTune));
            if (auto* mo = st.getParameter ("midiOut"))
                mo->setValueNotifyingHost (mo->convertTo0to1 (1.0f));
            auto* m = proc->getPatternModel();
            {
                std::lock_guard<std::mutex> lock (m->getMutex());
                auto& pat = m->pattern (0);
                schlag::clearPattern (pat);
                schlag::toggleStep (pat, 0, 0);
                schlag::StepData d = schlag::getStep (pat, 0, 0);
                d.velocity = 100;
                d.note = 60;
                schlag::setStep (pat, 0, 0, d);
                m->markDirty (0);
            }
            proc->selectPattern (0);
            proc->setTransportPlaying (true);
            juce::AudioBuffer<float> buffer (2, kBlockSize);
            juce::MidiBuffer midi;
            std::vector<float> mono;
            midiNoteOut = -1;
            for (int b = 0; b < 32; ++b)
            {
                midi.clear();
                buffer.clear();
                proc->processBlock (buffer, midi);
                for (const auto metadata : midi)
                {
                    const auto msg = metadata.getMessage();
                    if (midiNoteOut < 0 && msg.isNoteOn())
                        midiNoteOut = msg.getNoteNumber();
                }
                for (int i = 0; i < kBlockSize; ++i)
                    mono.push_back (0.5f * (buffer.getSample (0, i) + buffer.getSample (1, i)));
            }
            std::lock_guard<std::mutex> lock (m->getMutex());
            storedNoteOut = schlag::getStep (m->pattern (0), 0, 0).note;
            return mono;
        };
        int note0 = -1, note12 = -1, stored0 = -1, stored12 = -1;
        const auto a0 = renderSeq (0, note0, stored0);
        const auto a12 = renderSeq (12, note12, stored12);
        double rms0 = 0.0, rms12 = 0.0, maxDiff = 0.0;
        for (size_t i = 0; i < std::min (a0.size(), a12.size()); ++i)
        {
            rms0 += (double) a0[i] * a0[i];
            rms12 += (double) a12[i] * a12[i];
            maxDiff = std::max (maxDiff, (double) std::abs (a0[i] - a12[i]));
        }
        rms0 = std::sqrt (rms0 / (double) std::max<size_t> (1, a0.size()));
        rms12 = std::sqrt (rms12 / (double) std::max<size_t> (1, a12.size()));
        std::cout << "seqedit: masterTune seq midiNote=" << note0 << "->" << note12
                  << " storedNote=" << stored0 << "/" << stored12
                  << " rms=" << rms0 << "/" << rms12 << " maxDiff=" << maxDiff << "\n";
        check (note0 == 60 && note12 == 72,
               "Master Tune transposes sequencer MIDI output notes (+12)");
        check (stored0 == 60 && stored12 == 60,
               "Master Tune leaves stored sequencer step notes unchanged");
        check (rms0 > 0.001 && rms12 > 0.001 && maxDiff > 0.001,
               "Master Tune changes sequenced audio while the sequence plays");
    }

    // ---- SEQ pattern row alignment, SYNC button and DAW transport sync
    {
        auto syncProc = std::make_unique<SchlagAudioProcessor>();
        syncProc->setPlayConfigDetails (0, 2, kSampleRate, kBlockSize);
        syncProc->prepareToPlay (kSampleRate, kBlockSize);
        auto& st = syncProc->getAPVTS();
        auto* syncChoice = dynamic_cast<juce::AudioParameterChoice*> (
            st.getParameter ("seqSync"));
        check (syncChoice != nullptr && syncChoice->choices.size() == 2
               && syncChoice->choices[0] == "OFF" && syncChoice->choices[1] == "ON"
               && syncChoice->getIndex() == 1,
               "seqSync choices OFF/ON, default ON");

        PatternPage page (st, syncProc.get());
        page.setSize (720, 560);
        auto* patternCombo = findComponentIf<juce::ComboBox> (
            page, [] (juce::ComboBox* c)
                  { return c->getNumItems() == schlag::kNumPatterns; });
        auto* playBtn = findComponentIf<polyui::MacroSixPushButton> (
            page, [] (polyui::MacroSixPushButton* b)
                  { return b->getButtonText() == "PLAY"; });
        auto* recBtn = findComponentIf<polyui::MacroSixPushButton> (
            page, [] (polyui::MacroSixPushButton* b)
                  { return b->getButtonText() == "REC"; });
        auto* syncBtn = findComponentIf<polyui::MacroSixPushButton> (
            page, [] (polyui::MacroSixPushButton* b)
                  { return b->getButtonText() == "SYNC"; });
        check (patternCombo != nullptr && patternCombo->getX() == 0,
               "pattern dropdown row starts at the left page edge");
        check (playBtn != nullptr && recBtn != nullptr && syncBtn != nullptr,
               "PLAY, REC and SYNC buttons present");
        if (playBtn != nullptr && recBtn != nullptr && syncBtn != nullptr)
            check (playBtn->getX() < recBtn->getX()
                   && recBtn->getX() < syncBtn->getX(),
                   "SYNC button sits after PLAY and REC");
        if (syncBtn != nullptr)
        {
            check (syncBtn->getToggleState(), "SYNC button default is ON");
            if (syncBtn->onClick != nullptr)
            {
                syncBtn->onClick();
                check (syncChoice != nullptr && syncChoice->getIndex() == 0
                       && ! syncBtn->getToggleState(),
                       "SYNC button toggles host sync OFF");
                syncBtn->onClick();
                check (syncChoice != nullptr && syncChoice->getIndex() == 1
                       && syncBtn->getToggleState(),
                       "SYNC button toggles host sync ON");
            }
        }

        struct FakePlayHead : juce::AudioPlayHead
        {
            bool playing = false;
            double ppq = 0.0;
            juce::Optional<PositionInfo> getPosition() const override
            {
                PositionInfo info;
                info.setIsPlaying (playing);
                info.setBpm (120.0);
                info.setPpqPosition (ppq);
                return info;
            }
        } head;
        syncProc->setPlayHead (&head);
        juce::AudioBuffer<float> buffer (2, kBlockSize);
        juce::MidiBuffer midi;
        auto pump = [&]
        {
            midi.clear();
            buffer.clear();
            syncProc->processBlock (buffer, midi);
        };
        head.playing = true;
        head.ppq = 0.0;
        syncProc->setTransportPlaying (false);
        pump();
        check (syncProc->getPatternModel()->isRunning(),
               "DAW playing with SYNC ON (default) starts/follows the host timeline");
        if (syncChoice != nullptr)
        {
            syncChoice->setValueNotifyingHost (syncChoice->convertTo0to1 (0.0f));
            head.ppq += 1.0;
            pump();
            check (! syncProc->getPatternModel()->isRunning(),
                   "switching SYNC OFF stops following the host timeline");
            syncChoice->setValueNotifyingHost (syncChoice->convertTo0to1 (1.0f));
            head.ppq += 1.0;
            pump();
            check (syncProc->getPatternModel()->isRunning(),
                   "switching SYNC ON follows the host timeline again");
            syncChoice->setValueNotifyingHost (syncChoice->convertTo0to1 (0.0f));
            pump();
            check (! syncProc->getPatternModel()->isRunning(),
                   "DAW playing with SYNC OFF does not auto-start the sequencer");
        }
        syncProc->setTransportPlaying (true);
        pump();
        check (syncProc->getPatternModel()->isRunning(),
               "internal PLAY runs with SYNC OFF while the DAW is playing");
        syncProc->setTransportPlaying (false);
        pump();
        syncProc->setPlayHead (nullptr);
        syncProc->releaseResources();
    }

    std::cout << "seqedit: " << (failures == 0 ? "OK" : "FAILED") << "\n";
    return failures == 0 ? 0 : 2;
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

    // Header output-level meter: idle 0, a triggered note raises the master
    // output peak (after volume), and it releases over the following half second.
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

        processBlocks (8);
        const float idle = processor->getOutputLevel();

        midi.addEvent (juce::MidiMessage::noteOn (1, 36, (juce::uint8) 100), 0);
        buffer.clear();
        processor->processBlock (buffer, midi);
        midi.clear();
        const float atHit = processor->getOutputLevel();

        processBlocks (4);
        const float after50 = processor->getOutputLevel();

        processBlocks (43);
        const float after550 = processor->getOutputLevel();

        std::cout << "meter header output: idle=" << idle << " atHit=" << atHit
                  << " after50ms=" << after50 << " after550ms=" << after550 << "\n";
        if (idle > 0.0001f || atHit < 0.02f || after50 < 0.02f
            || ! std::isfinite (atHit) || after550 >= after50)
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

    int factoryCount = 0, libraryCount = 0, initCount = 0, userCount = 0;
    for (const auto& info : list)
    {
        if (info.kind == schlag::PresetInfo::Kind::InitKit) ++initCount;
        else if (info.kind == schlag::PresetInfo::Kind::FactoryKit) ++factoryCount;
        else if (info.kind == schlag::PresetInfo::Kind::LibraryKit) ++libraryCount;
        else if (info.kind == schlag::PresetInfo::Kind::UserPreset) ++userCount;
    }
    int lxr02Factory = 0, lxr01Factory = 0, trPatchesFactory = 0;
    for (const auto& info : list)
    {
        if (info.kind != schlag::PresetInfo::Kind::LibraryKit)
            continue;
        if (info.bank == "LXR02") ++lxr02Factory;
        if (info.bank == "LXR01") ++lxr01Factory;
        if (info.bank == "TR-Patches") ++trPatchesFactory;
    }
    std::cout << "presets: total=" << list.size() << " init=" << initCount
              << " elabs=" << factoryCount << " library=" << libraryCount
              << " (LXR02=" << lxr02Factory << ", LXR01=" << lxr01Factory
              << ", TR-Patches=" << trPatchesFactory
              << ") user=" << userCount << "\n";
    check (schlagpreset::kKitCount == 124
               && schlagpreset::kTrPatchesKitCount == 9,
           "embedded kit count is 124 (115 factory/library + 9 TR-Patches)");
    check (initCount == 1 && factoryCount == 11 && libraryCount == 113
           && userCount == 0, "preset counts on an empty user folder");
    check (lxr02Factory == 75 && lxr01Factory == 29 && trPatchesFactory == 9,
           "factory bank names LXR02/LXR01/TR-Patches");
    bool userBanksNotEmbedded = true;
    for (int i = 0; i < schlagpreset::kKitCount; ++i)
    {
        const juce::String bank (schlagpreset::kKitBank[i]);
        if (bank == "USER" || bank == "HRTL DLC" || bank == "UNTZKITS")
            userBanksNotEmbedded = false;
    }
    check (userBanksNotEmbedded, "USER / HRTL DLC / UNTZKITS are not embedded");
    {
        // User-folder presets (including folders with those bank names) are
        // listed only because their XML files exist in the user folder.
        const int saved = manager.saveUserPreset ("User Folder Test",
                                                  processor->getAPVTS(), {}, "USER");
        const int savedIndex = manager.findPresetIndexByName ("User Folder Test");
        check (saved >= 0 && savedIndex >= 0
               && manager.getPresets()[(size_t) savedIndex].kind
                      == schlag::PresetInfo::Kind::UserPreset
               && manager.getPresets()[(size_t) savedIndex].folderKey == "USER",
               "USER folder preset loads from user folder only");
        tempFolder.getChildFile ("USER").deleteRecursively();
        manager.rescan();
    }

    auto readP = [&processor] (const juce::String& id)
    {
        return processor->getAPVTS().getRawParameterValue (id)->load();
    };

    // Embedded ELABS/library kits must not reference LXR user samples: wave
    // values above 5 are not playable there and fall back to Sine (0). The
    // TR-Patches bank is the exception: its waves use the 16 embedded
    // TR-Patches samples (library indices 9..24 -> wave values 15..30).
    {
        static constexpr int waveIndices[] = { 1, 2, 3, 4, 6, 7, 20, 21, 22, 23, 24, 25, 26 };
        bool clean = true;
        for (int k = 0; k < schlagpreset::kTrPatchesKitStart; ++k)
            for (int idx : waveIndices)
                if (schlagpreset::kKitData[(size_t) k * (size_t) schlagpreset::kKitSize
                                           + (size_t) idx] > 5)
                    clean = false;
        check (clean, "ELABS/library embedded kits contain no user-sample oscillator waveforms");

        const int trStart = schlagpreset::kTrPatchesKitStart;
        const int trEnd = trStart + schlagpreset::kTrPatchesKitCount;
        bool trUsesSamples = true;
        bool trWavesInRange = true;
        for (int k = trStart; k < trEnd; ++k)
        {
            bool usesSample = false;
            for (int idx : waveIndices)
            {
                const int wave = (int) schlagpreset::kKitData[
                    (size_t) k * (size_t) schlagpreset::kKitSize + (size_t) idx];
                if (wave > 5)
                {
                    if (wave < schlag::SampleLibrary::kStockWaves
                        || wave > schlag::SampleLibrary::kStockWaves + 24)
                        trWavesInRange = false;
                    usesSample = true;
                }
            }
            if (! usesSample)
                trUsesSamples = false;
        }
        check (trUsesSamples && trWavesInRange,
               "TR-Patches kits use the embedded TR-Patches sample wave range");

        const int acid = manager.findPresetIndexByName ("Acid");
        check (acid >= 0 && manager.loadPreset (acid, processor->getAPVTS()),
               "load library kit Acid");
        check (std::abs (readP ("p2")) < 0.5f && std::abs (readP ("p4")) < 0.5f
               && std::abs (readP ("p21")) < 0.5f,
               "Acid user-sample waves fall back to Sine");

        // TR-Patches factory bank: raw patch wave values 6..21 were remapped
        // by +9 to samples 9..24 (wave values 15..30). The 707 patch uses
        // 01-TR-707 Kick (wave 15) on Drum 1 and 16-TR-707 Hat Open (wave 30)
        // on the Hi-Hat.
        const int tr707 = manager.findPresetIndexByName ("707_BF");
        check (tr707 >= 0 && manager.loadPreset (tr707, processor->getAPVTS()),
               "load TR-Patches factory preset 707_BF");
        check (std::abs (readP ("p1") - 15.0f) < 0.5f
                   && std::abs (readP ("p7") - 30.0f) < 0.5f,
               "TR-Patches sample waves point at embedded TR samples");
        const int tr909 = manager.findPresetIndexByName ("909_BF");
        check (tr909 >= 0 && manager.loadPreset (tr909, processor->getAPVTS()),
               "load TR-Patches factory preset 909_BF");
        check (std::abs (readP ("p4") - 18.0f) < 0.5f
                   && std::abs (readP ("p6") - 19.0f) < 0.5f,
               "TR-Patches 909_BF maps TR-909 Snare/Clap samples");
        check (manager.findPresetIndexByName ("808_BF") >= 0
                   && manager.findPresetIndexByName ("808_4_BF") >= 0
                   && manager.findPresetIndexByName ("Tech_BF") >= 0,
               "TR-Patches factory bank contains the 808/9x/707/Tech patches");
    }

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
    const float libP50 = readP ("p50"); // first embedded library kit (LXR02 Badonka): 23
    std::cout << "presets: p50 init=" << initP50 << " tekkno=" << tekknoP50
              << " library=" << libP50 << " (p8 init=" << initP8 << " tekkno=" << tekknoP8 << ")\n";
    check (std::abs (libP50 - 23.0f) < 0.5f, "library kit p50 = 23");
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
    // Save As folder + description round-trip (KLANG-style preset XML).
    {
        const int descIndex = manager.saveUserPreset ("Described Test", processor->getAPVTS(),
                                                      "Warm sub bass", "Drums/Live");
        check (descIndex >= 0, "save user preset with description/folder");
        const auto& descList = manager.getPresets();
        check (descIndex < (int) descList.size()
               && descList[(size_t) descIndex].description == "Warm sub bass"
               && descList[(size_t) descIndex].folderKey == "Drums/Live",
               "description and folderKey survive rescan");
        const auto descFile = tempFolder.getChildFile ("Drums").getChildFile ("Live")
                                  .getChildFile ("Described Test.xml");
        check (descFile.existsAsFile(), "Save As subfolder file written");
        auto xml = juce::XmlDocument::parse (descFile);
        check (xml != nullptr && xml->getStringAttribute ("description") == "Warm sub bass",
               "description stored in preset XML");
        const int updated = manager.saveUserPresetToFile (descFile, "Described Test",
                                                         processor->getAPVTS(),
                                                         "Updated description");
        check (updated >= 0
               && manager.getPresets()[(size_t) updated].description == "Updated description",
               "Save updates description in place");
        check (manager.getPresets()[(size_t) updated].folderKey == "Drums/Live",
               "Save keeps the preset folder");
    }
    // Factory preset overrides: Save on an embedded preset stores an XML under
    // .factory_overrides (hidden, not a user preset); the preset stays in its
    // factory folder/name, a fresh manager loads the override, loadPresetVoice
    // uses the override values, and resetFactoryPreset restores the embedded
    // kit. User Save/Save As stays unchanged.
    {
        const auto overrideFolder =
            juce::File::getSpecialLocation (juce::File::tempDirectory)
                .getChildFile ("schlag_factory_override_test");
        overrideFolder.deleteRecursively();
        auto overrideProc = std::make_unique<SchlagAudioProcessor>();
        auto readOverrideP = [&overrideProc] (const juce::String& id)
        {
            return overrideProc->getAPVTS().getRawParameterValue (id)->load();
        };
        schlag::PresetManager overrideManager (overrideFolder);
        const int initialCount = (int) overrideManager.getPresets().size();
        int initialUserCount = 0;
        bool initialAnyOverride = false;
        for (const auto& info : overrideManager.getPresets())
        {
            if (info.kind == schlag::PresetInfo::Kind::UserPreset)
                ++initialUserCount;
            if (info.hasOverride)
                initialAnyOverride = true;
        }
        check (initialUserCount == 0 && ! initialAnyOverride,
               "factory override test starts without overrides/user presets");

        const int tekknoIdx = overrideManager.findPresetIndexByName ("TEKKNO");
        check (tekknoIdx >= 0
                   && overrideManager.loadPreset (tekknoIdx, overrideProc->getAPVTS()),
               "factory override: load TEKKNO");
        const float factoryP50 = readOverrideP ("p50");
        if (auto* p50 = overrideProc->getAPVTS().getParameter ("p50"))
            p50->setValueNotifyingHost (p50->convertTo0to1 (77.0f));
        const float tweakedP50 = readOverrideP ("p50");
        const int savedOverride = overrideManager.saveFactoryPresetOverride (
            tekknoIdx, overrideProc->getAPVTS(), "Factory tweak");
        const auto tekknoOverrideFile = overrideFolder
                                            .getChildFile (".factory_overrides")
                                            .getChildFile ("kit-0.xml");
        check (savedOverride >= 0 && tekknoOverrideFile.existsAsFile(),
               "factory override writes .factory_overrides/kit-0.xml");
        {
            const auto& after = overrideManager.getPresets();
            int userCount = 0;
            for (const auto& info : after)
                if (info.kind == schlag::PresetInfo::Kind::UserPreset)
                    ++userCount;
            check ((int) after.size() == initialCount && userCount == 0,
                   "factory override creates no user preset entry");
            check (savedOverride >= 0 && savedOverride < (int) after.size()
                       && after[(size_t) savedOverride].kind
                              == schlag::PresetInfo::Kind::FactoryKit
                       && after[(size_t) savedOverride].kitIndex == 0
                       && after[(size_t) savedOverride].name == "TEKKNO"
                       && after[(size_t) savedOverride].folder == "ELABS"
                       && after[(size_t) savedOverride].hasOverride
                       && after[(size_t) savedOverride].description == "Factory tweak",
                   "factory override keeps ELABS/TEKKNO and sets hasOverride/description");
        }
        {
            auto xml = juce::XmlDocument::parse (tekknoOverrideFile);
            check (xml != nullptr && xml->hasTagName ("SCHLAGPRESET")
                       && xml->getStringAttribute ("name") == "TEKKNO"
                       && xml->getStringAttribute ("description") == "Factory tweak"
                       && xml->getChildByName ("PARAMETERS") != nullptr,
                   "factory override XML carries factory name, description and parameters");
        }
        {
            schlag::PresetManager freshManager (overrideFolder);
            const int freshTekkno = freshManager.findPresetIndexByName ("TEKKNO");
            int freshUserCount = 0;
            bool overrideListedAsUser = false;
            for (const auto& info : freshManager.getPresets())
                if (info.kind == schlag::PresetInfo::Kind::UserPreset)
                {
                    ++freshUserCount;
                    if (info.file.getFullPathName().containsIgnoreCase (
                            ".factory_overrides"))
                        overrideListedAsUser = true;
                }
            check (freshUserCount == 0 && ! overrideListedAsUser,
                   "override XML is not listed as a user preset");
            check (freshTekkno >= 0
                       && freshManager.getPresets()[(size_t) freshTekkno].hasOverride
                       && freshManager.getPresets()[(size_t) freshTekkno].description
                              == "Factory tweak",
                   "fresh manager reports factory override");
            check (freshTekkno >= 0
                       && freshManager.loadPreset (freshTekkno,
                                                   overrideProc->getAPVTS())
                       && std::abs (readOverrideP ("p50") - tweakedP50) < 0.5f,
                   "fresh manager loads the override value (not the factory value)");
            if (freshTekkno >= 0)
            {
                check (freshManager.loadPreset (0, overrideProc->getAPVTS()),
                       "reload init before override single-voice test");
                check (freshManager.loadPresetVoice (freshTekkno, 0,
                                                     overrideProc->getAPVTS())
                           && std::abs (readOverrideP ("p50") - tweakedP50) < 0.5f,
                       "loadPresetVoice uses the factory override values");
            }
            if (freshTekkno >= 0)
            {
                check (freshManager.resetFactoryPreset (freshTekkno),
                       "resetFactoryPreset returns true for a factory preset");
                check (! tekknoOverrideFile.existsAsFile(),
                       "resetFactoryPreset deletes the override XML");
                const int resetTekkno = freshManager.findPresetIndexByName ("TEKKNO");
                check (resetTekkno >= 0
                           && ! freshManager.getPresets()[(size_t) resetTekkno].hasOverride,
                       "hasOverride clears after Reset to Factory");
                check (resetTekkno >= 0
                           && freshManager.loadPreset (resetTekkno,
                                                       overrideProc->getAPVTS())
                           && std::abs (readOverrideP ("p50") - factoryP50) < 0.5f,
                       "Reset to Factory restores the embedded value");
            }

            // TR-Patches kit override round-trips parameter + sample wave.
            const int tr707 = freshManager.findPresetIndexByName ("707_BF");
            check (tr707 >= 0
                       && freshManager.loadPreset (tr707, overrideProc->getAPVTS()),
                   "factory override: load TR-Patches 707_BF");
            const float trWave1 = readOverrideP ("p1");
            const float trFactoryP50 = readOverrideP ("p50");
            const int trKitIndex =
                tr707 >= 0 ? freshManager.getPresets()[(size_t) tr707].kitIndex : -1;
            if (auto* p50 = overrideProc->getAPVTS().getParameter ("p50"))
                p50->setValueNotifyingHost (p50->convertTo0to1 (66.0f));
            const int trSaved = tr707 >= 0
                                    ? freshManager.saveFactoryPresetOverride (
                                          tr707, overrideProc->getAPVTS(), "TR tweak")
                                    : -1;
            const auto trOverrideFile =
                overrideFolder.getChildFile (".factory_overrides")
                    .getChildFile ("kit-" + juce::String (trKitIndex) + ".xml");
            check (trSaved >= 0 && trKitIndex >= 0 && trOverrideFile.existsAsFile(),
                   "TR-Patches override uses kit-<kitIndex>.xml");
            {
                schlag::PresetManager trFresh (overrideFolder);
                const int trReload = trFresh.findPresetIndexByName ("707_BF");
                check (trReload >= 0
                           && trFresh.loadPreset (trReload, overrideProc->getAPVTS())
                           && std::abs (readOverrideP ("p50") - 66.0f) < 0.5f
                           && std::abs (readOverrideP ("p1") - trWave1) < 0.5f,
                       "TR-Patches override round-trips p50 and sample wave");
                check (trReload >= 0 && trFresh.resetFactoryPreset (trReload)
                           && ! trOverrideFile.existsAsFile()
                           && trFresh.loadPreset (
                               trFresh.findPresetIndexByName ("707_BF"),
                               overrideProc->getAPVTS())
                           && std::abs (readOverrideP ("p50") - trFactoryP50) < 0.5f,
                       "TR-Patches Reset to Factory restores the embedded kit");
            }

            // Init Kit override uses init-kit.xml.
            if (auto* p50 = overrideProc->getAPVTS().getParameter ("p50"))
                p50->setValueNotifyingHost (p50->convertTo0to1 (33.0f));
            const int initSaved = freshManager.saveFactoryPresetOverride (
                0, overrideProc->getAPVTS(), "Init tweak");
            const auto initOverrideFile = overrideFolder
                                              .getChildFile (".factory_overrides")
                                              .getChildFile ("init-kit.xml");
            check (initSaved == 0 && initOverrideFile.existsAsFile(),
                   "Init Kit override writes .factory_overrides/init-kit.xml");
            check (freshManager.resetFactoryPreset (0)
                       && ! initOverrideFile.existsAsFile(),
                   "Init Kit Reset to Factory removes init-kit.xml");

            // User presets reject the factory override APIs and keep the
            // normal user Save path.
            const int userIdx = freshManager.saveUserPreset (
                "User Unchanged", overrideProc->getAPVTS(), "User desc");
            check (userIdx >= 0
                       && freshManager.saveFactoryPresetOverride (
                              userIdx, overrideProc->getAPVTS())
                              == -1
                       && ! freshManager.resetFactoryPreset (userIdx),
                   "factory override APIs reject user presets");
        }
        overrideFolder.deleteRecursively();
    }

    // Regression: a user preset saved while Kit A != Init is restored without
    // the morphKitA listener loading an embedded kit over its parameters.
    {
        check (manager.loadPreset (initIndex, processor->getAPVTS()), "reload init before morphKitA test");
        if (auto* morphA = processor->getAPVTS().getParameter ("morphKitA"))
            morphA->setValueNotifyingHost (morphA->convertTo0to1 (2.0f));
        if (auto* p50 = processor->getAPVTS().getParameter ("p50"))
            p50->setValueNotifyingHost (p50->convertTo0to1 (91.0f));
        const float savedMorphP50 = readP ("p50");
        const int morphUser = manager.saveUserPreset ("Morph State Test",
                                                      processor->getAPVTS());
        check (morphUser >= 0, "save user preset with Kit A selected");
        if (auto* morphA = processor->getAPVTS().getParameter ("morphKitA"))
            morphA->setValueNotifyingHost (morphA->convertTo0to1 (0.0f));
        check (manager.loadPreset (morphUser, processor->getAPVTS()),
               "load user preset with saved Kit A");
        check (std::abs (readP ("p50") - savedMorphP50) < 1e-3f,
               "user preset keeps its parameters when saved morphKitA differs");
    }

    // Load one voice from a preset, rename and import presets/folders.
    {
        check (manager.loadPreset (tekknoIndex, processor->getAPVTS()),
               "load TEKKNO before single-voice test");
        const float tekknoP56 = readP ("p56");
        check (manager.loadPreset (initIndex, processor->getAPVTS()),
               "reload init before single-voice test");
        const float initP56 = readP ("p56");
        check (manager.loadPresetVoice (tekknoIndex, 0, processor->getAPVTS()),
               "load Drum 1 voice from TEKKNO");
        check (std::abs (readP ("p50") - tekknoP50) < 0.5f,
               "loadPresetVoice applies Drum 1 p50");
        check (std::abs (readP ("p56") - initP56) < 0.5f,
               "loadPresetVoice leaves Snare p56 untouched");
        if (std::abs (tekknoP56 - initP56) < 0.5f)
            std::cout << "presets: note TEKKNO p56 equals init p56\n";

        const auto& nowList = manager.getPresets();
        int roundTrip = -1;
        for (int i = 0; i < (int) nowList.size(); ++i)
            if (nowList[(size_t) i].kind == schlag::PresetInfo::Kind::UserPreset
                && nowList[(size_t) i].name == "Round Trip Test")
                roundTrip = i;
        check (roundTrip >= 0, "Round Trip Test preset present");
        check (manager.loadPreset (initIndex, processor->getAPVTS()),
               "reload init before user single-voice load");
        const float initSnare56 = readP ("p56");
        if (roundTrip >= 0)
        {
            check (manager.loadPresetVoice (roundTrip, 0, processor->getAPVTS()),
                   "load Drum 1 voice from user preset");
            check (std::abs (readP ("p50") - savedP50) < 1e-3f,
                   "user loadPresetVoice restores Drum 1 p50");
            check (std::abs (readP ("p56") - initSnare56) < 0.5f,
                   "user loadPresetVoice leaves Snare untouched");

            const auto oldFile = nowList[(size_t) roundTrip].file;
            const int renamed = manager.renameUserPreset (oldFile, "Renamed Test");
            check (renamed >= 0, "renameUserPreset returns index");
            check (! oldFile.existsAsFile(), "rename removes old file");
            if (renamed >= 0)
            {
                const auto& renamedInfo = manager.getPresets()[(size_t) renamed];
                check (renamedInfo.kind == schlag::PresetInfo::Kind::UserPreset
                       && renamedInfo.name == "Renamed Test"
                       && renamedInfo.file.getFileName() == "Renamed Test.xml",
                       "renamed preset name and file updated");
            }
        }

        const auto describedFile = tempFolder.getChildFile ("Drums")
                                       .getChildFile ("Live")
                                       .getChildFile ("Described Test.xml");
        const auto sourceFile = juce::File::getSpecialLocation (juce::File::tempDirectory)
                                    .getChildFile ("schlag_import_single.xml");
        sourceFile.deleteFile();
        if (describedFile.existsAsFile() && describedFile.copyFileTo (sourceFile))
        {
            const int imported = manager.importPresetFile (sourceFile, "Imported/Single");
            check (imported >= 0, "importPresetFile returns index");
            check (tempFolder.getChildFile ("Imported").getChildFile ("Single")
                       .getChildFile ("Described Test.xml").existsAsFile(),
                   "imported preset in destination folder");
            sourceFile.deleteFile();
        }
        const auto sourceFolder = juce::File::getSpecialLocation (juce::File::tempDirectory)
                                      .getChildFile ("schlag_import_folder_src");
        sourceFolder.deleteRecursively();
        const auto nested = sourceFolder.getChildFile ("Nested");
        nested.createDirectory();
        if (describedFile.existsAsFile()
            && describedFile.copyFileTo (nested.getChildFile ("Described Test.xml")))
        {
            const int importedCount = manager.importPresetFolder (sourceFolder, "Packed");
            check (importedCount == 1, "importPresetFolder imports nested preset");
            check (tempFolder.getChildFile ("Packed").getChildFile ("Nested")
                       .getChildFile ("Described Test.xml").existsAsFile(),
                   "importPresetFolder preserves relative subfolder");
        }
        sourceFolder.deleteRecursively();

        // ---- LXR .SND kit import (LXR-02 255-byte and LXR-01 229-byte files)
        auto writeSnd = [] (const juce::File& target, const juce::String& name,
                            const std::array<uint8_t, 247>& kit, int byteCount)
        {
            target.getParentDirectory().createDirectory();
            juce::MemoryBlock block ((size_t) byteCount, 0);
            auto* p = static_cast<uint8_t*> (block.getData());
            const auto rawName = name.paddedRight (' ', 8).substring (0, 8);
            for (int i = 0; i < 8; ++i)
                p[i] = (uint8_t) rawName[i];
            const int dataBytes = juce::jmin (byteCount - 8, 247);
            std::memcpy (p + 8, kit.data(), (size_t) juce::jmax (0, dataBytes));
            target.deleteFile();
            target.replaceWithData (block.getData(), block.getSize());
        };
        std::array<uint8_t, 247> kitData {};
        std::memcpy (kitData.data(), schlagpreset::kInitKit, kitData.size());
        kitData[50] = 91;
        const auto sndSource = juce::File::getSpecialLocation (juce::File::tempDirectory)
                                   .getChildFile ("schlag_import_kit_test.SND");
        writeSnd (sndSource, "LxrTest", kitData, 255);
        {
            const int importedSnd = manager.importPresetFile (sndSource, "Imported/Snd",
                                                              &processor->getAPVTS());
            check (importedSnd >= 0, "importPresetFile imports an LXR .SND kit");
            const auto importedFile = tempFolder.getChildFile ("Imported").getChildFile ("Snd")
                                           .getChildFile ("LxrTest.xml");
            check (importedFile.existsAsFile(), "imported kit written as SCHLAG XML preset");
            if (importedFile.existsAsFile())
            {
                auto xml = juce::XmlDocument::parse (importedFile);
                check (xml != nullptr && xml->getStringAttribute ("name") == "LxrTest",
                       "imported LXR kit keeps its embedded kit name");
            }
            if (importedSnd >= 0
                && manager.loadPreset (importedSnd, processor->getAPVTS()))
                check (std::abs (readP ("p50") - 91.0f) < 0.5f,
                       "loaded imported LXR kit carries the kit parameter values");
        }
        // LXR-01 variant (229 bytes) is accepted and zero-padded.
        writeSnd (sndSource, "LxrOld", kitData, 229);
        check (manager.importPresetFile (sndSource, "Imported/SndOld", &processor->getAPVTS()) >= 0,
               "importPresetFile accepts 229-byte LXR-01 .SND files");
        sndSource.deleteFile();

        // Folder import: recursive .SND, dedupes duplicate kit data and skips INIT/EMPTY.
        const auto sndFolder = juce::File::getSpecialLocation (juce::File::tempDirectory)
                                   .getChildFile ("schlag_import_snd_folder");
        sndFolder.deleteRecursively();
        const auto sndSub = sndFolder.getChildFile ("Pack").getChildFile ("Sub");
        sndSub.createDirectory();
        writeSnd (sndSub.getChildFile ("01-KitOne.SND"), "KitOne", kitData, 255);
        writeSnd (sndSub.getChildFile ("02-KitCopy.SND"), "KitCopy", kitData, 255);
        std::array<uint8_t, 247> initKitData {};
        std::memcpy (initKitData.data(), schlagpreset::kInitKit, initKitData.size());
        writeSnd (sndSub.getChildFile ("03-INITKIT.SND"), "Initkit", initKitData, 255);
        const int sndFolderCount = manager.importPresetFolder (sndFolder, "SndFolder",
                                                               &processor->getAPVTS());
        check (sndFolderCount == 1, "folder import counts unique non-INIT .SND kits");
        check (tempFolder.getChildFile ("SndFolder").getChildFile ("Pack")
                   .getChildFile ("Sub").getChildFile ("KitOne.xml").existsAsFile(),
               "folder import preserves .SND relative subfolder");
        sndFolder.deleteRecursively();

        // LXR project folder: .PAT files become a user pattern set (.pattern_sets),
        // kits stay matched by the adjacent NN-*.SND name.
        const auto patSource = juce::File::getSpecialLocation (juce::File::tempDirectory)
                                   .getChildFile ("schlag_import_pat_folder");
        patSource.deleteRecursively();
        const auto patProject = patSource.getChildFile ("Pack").getChildFile ("PROJ00");
        patProject.createDirectory();
        writeSnd (patProject.getChildFile ("00-KitOne.SND"), "KitOne", kitData, 255);
        schlag::PatternBytes pat = schlag::emptyPattern();
        schlag::toggleStep (pat, 0, 0);
        patProject.getChildFile ("00-X.PAT").replaceWithData (pat.data(), pat.size());
        const int projectImportCount = manager.importPresetFolder (patSource, "PatFolder",
                                                                   &processor->getAPVTS());
        check (projectImportCount == 2,
               "folder import brings in kit preset + pattern project");
        check (manager.projectCount() == 11,
               "imported LXR project is registered as pattern set");
        if (manager.projectCount() == 11)
        {
            check (manager.projectName (10).containsIgnoreCase ("PROJ00")
                   && manager.projectNonEmptyPatterns (10) == 1
                   && manager.projectKitName (10, 0) == "KitOne",
                   "imported project name, pattern count and kit link");
            auto* patModel = processor->getPatternModel();
            const int kitPreset = manager.findPresetIndexByName ("KitOne");
            const auto kitLocations = manager.getPatternLocationsForPreset (kitPreset);
            check (manager.loadProjectPatterns (10, *patModel)
                   && patModel->loadedProject() == 10
                   && patModel->patternKitPreset (0) == kitPreset
                   && schlag::stepOn (patModel->pattern (0), 0, 0)
                   && ! kitLocations.empty()
                   && kitLocations.front().project == 10
                   && kitLocations.front().slot == 0,
                   "imported project loads its pattern and kit mapping");
        }
        patSource.deleteRecursively();
    }

    // ---- LXR-01 / Catalyst SD-card import (kits + LXR-01 pattern sets)
    {
        const auto lxrSource = tempFolder.getChildFile ("lxr01_source");
        const auto lxrUserFolder = tempFolder.getChildFile ("lxr01_user");
        lxrSource.deleteRecursively();
        lxrUserFolder.deleteRecursively();
        lxrSource.createDirectory();

        auto writeSnd = [] (const juce::File& target, const juce::String& name,
                            const std::array<uint8_t, 247>& kit, int byteCount)
        {
            target.getParentDirectory().createDirectory();
            juce::MemoryBlock block ((size_t) byteCount, 0);
            auto* p = static_cast<uint8_t*> (block.getData());
            const auto rawName = name.paddedRight (' ', 8).substring (0, 8);
            for (int i = 0; i < 8; ++i)
                p[i] = (uint8_t) rawName[i];
            const int dataBytes = juce::jmin (byteCount - 8, 247);
            std::memcpy (p + 8, kit.data(), (size_t) juce::jmax (0, dataBytes));
            target.deleteFile();
            target.replaceWithData (block.getData(), block.getSize());
        };

        std::array<uint8_t, 247> kitData {};
        std::memcpy (kitData.data(), schlagpreset::kInitKit, kitData.size());
        kitData[50] = 77;
        writeSnd (lxrSource.getChildFile ("P100.SND"), "KitOne", kitData, 229);

        // LXR-01 .PAT pattern set: 8 patterns x 7 tracks x 128 steps
        // (16 main steps x 8 sub steps), 7 bytes per step, plus main-step
        // masks, chain info, shuffle and per-pattern/track length+rotation.
        constexpr int kPatSetSize = 50369;
        std::vector<uint8_t> patBytes ((size_t) kPatSetSize, 0);
        std::memcpy (patBytes.data(), "LXR01PAT", 8);
        const size_t patStepBase = 8;
        const size_t patMainBase = 8 + 50176;
        const size_t patLenBase = 8 + 50176 + 112 + 16 + 1;
        auto patStepAt = [&] (int track, int mainStep, int subStep)
        {
            return patStepBase + ((size_t) track * 8 + 0) * 128 * 7
                   + (size_t) (mainStep * 8 + subStep) * 7;
        };
        auto setPatStep = [&] (int track, int mainStep, int subStep, uint8_t volActive,
                               uint8_t prob, uint8_t note, uint8_t p1n, uint8_t p1v,
                               uint8_t p2n, uint8_t p2v)
        {
            const size_t at = patStepAt (track, mainStep, subStep);
            patBytes[at + 0] = volActive;
            patBytes[at + 1] = prob;
            patBytes[at + 2] = note;
            patBytes[at + 3] = p1n;
            patBytes[at + 4] = p1v;
            patBytes[at + 5] = p2n;
            patBytes[at + 6] = p2v;
        };
        auto setPatMain = [&] (int track, uint16_t mask)
        {
            const size_t at = patMainBase + (size_t) track * 2;
            patBytes[at] = (uint8_t) (mask & 0xff);
            patBytes[at + 1] = (uint8_t) (mask >> 8);
        };
        // Track 0, main step 2: one hit, default note 63, lock raw 2 -> param 1.
        setPatStep (0, 2, 0, (uint8_t) (0x80 | 90), 127, 63, 2, 77, 0xff, 0);
        setPatMain (0, (uint16_t) (1u << 2));
        // Track 1, main step 3: two active sub steps -> flam x2, length 8.
        setPatStep (1, 3, 0, (uint8_t) (0x80 | 80), 64, 67, 0xff, 0, 0xff, 0);
        setPatStep (1, 3, 2, (uint8_t) (0x80 | 80), 64, 67, 0xff, 0, 0xff, 0);
        setPatMain (1, (uint16_t) (1u << 3));
        patBytes[patLenBase + 1] = 8;
        // Track 2, main step 3 with length 4 + rotation 1 -> target step 2;
        // first active sub step is 3 -> shift +3.
        setPatStep (2, 3, 3, (uint8_t) (0x80 | 70), 127, 60, 0xff, 0, 0xff, 0);
        setPatMain (2, (uint16_t) (1u << 3));
        patBytes[patLenBase + 2] = (uint8_t) ((1u << 4) | 4u);
        // Track 3, main step 5: Catalyst-only lock 235 is dropped; CC2-style
        // lock 129 maps to param 129.
        setPatStep (3, 5, 0, (uint8_t) (0x80 | 100), 127, 63, 235, 79, 129, 42);
        setPatMain (3, (uint16_t) (1u << 5));
        lxrSource.getChildFile ("P100.PAT")
            .replaceWithData (patBytes.data(), patBytes.size());

        // Catalyst v5 .ALL/.PRF: embedded kit (Orgty, p50 = 91) + pattern 5.
        constexpr int kAllSize = 51514;
        constexpr int kPrfSize = 51515;
        std::vector<uint8_t> allBytes ((size_t) kAllSize, 0);
        std::memcpy (allBytes.data(), "Orgty   ", 8);
        allBytes[8] = 5;
        allBytes[73 + 50] = 91;
        // Drum 2 Osc Wave points at an unavailable user sample (wave 66 =
        // sample 61, beyond the 25 embedded Catalyst + TR-Patches samples).
        allBytes[73 + 2] = 66;
        const size_t allStepAt = 1097 + ((size_t) 6 * 8 + 5) * 128 * 7;
        allBytes[allStepAt] = (uint8_t) (0x80 | 100);
        allBytes[allStepAt + 1] = 127;
        allBytes[allStepAt + 2] = 63;
        allBytes[allStepAt + 3] = 0xff;
        allBytes[allStepAt + 5] = 0xff;
        const size_t allMainAt = 51273 + ((size_t) 5 * 7 + 6) * 2;
        allBytes[allMainAt] = 0x01;
        lxrSource.getChildFile ("P100.ALL")
            .replaceWithData (allBytes.data(), allBytes.size());

        std::vector<uint8_t> prfBytes ((size_t) kPrfSize, 0);
        std::memcpy (prfBytes.data(), "Orgty   ", 8);
        prfBytes[8] = 5;
        prfBytes[74 + 50] = 91;
        const size_t prfStepAt = 1098 + ((size_t) 6 * 8 + 5) * 128 * 7;
        prfBytes[prfStepAt] = (uint8_t) (0x80 | 100);
        prfBytes[prfStepAt + 1] = 127;
        prfBytes[prfStepAt + 2] = 63;
        prfBytes[prfStepAt + 3] = 0xff;
        prfBytes[prfStepAt + 5] = 0xff;
        const size_t prfMainAt = 51274 + ((size_t) 5 * 7 + 6) * 2;
        prfBytes[prfMainAt] = 0x01;
        lxrSource.getChildFile ("P100.PRF")
            .replaceWithData (prfBytes.data(), prfBytes.size());

        schlag::PresetManager lxrManager (lxrUserFolder);
        auto lxrProcessor = std::make_unique<SchlagAudioProcessor>();
        const int lxrImported = lxrManager.importLxr01Folder (
            lxrSource, "LXR01", &lxrProcessor->getAPVTS());
        // 2 kits (KitOne + Orgty) + 2 pattern sets (P100 PAT, P100 ALL);
        // the duplicate .PRF pattern set and repeated Orgty kit are skipped.
        check (lxrImported == 4, "LXR-01 import counts kits + pattern sets");
        check (lxrManager.projectCount() == 12, "LXR-01 import registers 2 pattern sets");

        int projAll = -1, projPat = -1;
        for (int p = 10; p < lxrManager.projectCount(); ++p)
        {
            const auto name = lxrManager.projectName (p);
            if (name.containsIgnoreCase ("P100 ALL"))
                projAll = p;
            if (name.containsIgnoreCase ("P100 PAT"))
                projPat = p;
        }
        check (projAll >= 0 && projPat >= 0, "LXR-01 pattern set names");
        const int kitOneIndex = lxrManager.findPresetIndexByName ("KitOne");
        const int orgtyIndex = lxrManager.findPresetIndexByName ("Orgty");
        check (kitOneIndex >= 0 && orgtyIndex >= 0, "LXR-01 kits imported as presets");
        if (orgtyIndex >= 0)
        {
            check (lxrManager.loadPreset (orgtyIndex, lxrProcessor->getAPVTS()),
                   "load imported Catalyst .ALL kit");
            const auto* p50 = lxrProcessor->getAPVTS().getRawParameterValue ("p50");
            check (p50 != nullptr && std::abs (p50->load() - 91.0f) < 0.5f,
                   ".ALL embedded kit parameter p50 applied");
            const auto description = lxrManager.getPresets()[(size_t) orgtyIndex].description;
            check (description.containsIgnoreCase ("user-sample")
                   && description.contains ("Drum 2 Osc Wave"),
                   "imported kit with user-sample waveform gets a warning description");
            const auto* p2 = lxrProcessor->getAPVTS().getRawParameterValue ("p2");
            check (p2 != nullptr && std::abs (p2->load()) < 0.5f,
                   "unsupported user-sample waveform falls back to Sine");
        }
        if (kitOneIndex >= 0)
        {
            check (lxrManager.loadPreset (kitOneIndex, lxrProcessor->getAPVTS()),
                   "load imported LXR-01 .SND kit");
            const auto* p50 = lxrProcessor->getAPVTS().getRawParameterValue ("p50");
            check (p50 != nullptr && std::abs (p50->load() - 77.0f) < 0.5f,
                   "LXR-01 .SND kit parameter p50 applied");
        }
        if (projPat >= 0 && kitOneIndex >= 0)
        {
            check (lxrManager.projectKitName (projPat, 0) == "KitOne",
                   "P100.PAT kit link from sibling P100.SND");
            const auto locations = lxrManager.getPatternLocationsForPreset (kitOneIndex);
            check (! locations.empty() && locations.front().project == projPat
                   && locations.front().slot == 0,
                   "P100.PAT maps to imported KitOne preset");
            auto* model = lxrProcessor->getPatternModel();
            check (lxrManager.loadProjectPatterns (projPat, *model),
                   "load imported P100.PAT pattern set");
            if (model != nullptr && model->loadedProject() == projPat)
            {
                const auto& p0 = model->pattern (0);
                const auto d0 = schlag::getStep (p0, 0, 2);
                check (schlag::stepOn (p0, 0, 2) && ! schlag::stepOn (p0, 0, 0)
                       && d0.velocity == 90 && d0.prob == 100 && d0.note == 60
                       && d0.dest[0] == 1 && d0.value[0] == 77 && d0.dest[1] == -1,
                       "LXR-01 step conversion: note default, prob and lock");
                check (schlag::trackLength (p0, 0) == 16
                       && schlag::trackLength (p0, 1) == 8,
                       "LXR-01 default and shortened track length");
                const auto d1 = schlag::getStep (p0, 1, 3);
                check (d1.velocity == 80 && d1.prob == 50 && d1.note == 64
                       && d1.flam == 1 && d1.shift == 0,
                       "LXR-01 sub steps become flam and probability scale");
                const auto d2 = schlag::getStep (p0, 2, 2);
                check (schlag::stepOn (p0, 2, 2) && ! schlag::stepOn (p0, 2, 3)
                       && d2.velocity == 70 && d2.note == 57 && d2.flam == 0
                       && d2.shift == 3 && schlag::trackLength (p0, 2) == 4,
                       "LXR-01 sub-step offset, rotation and length");
                const auto d3 = schlag::getStep (p0, 3, 5);
                // Catalyst voice-morph lock 235 maps to SCHLAG's engine slot 226
                // (PAR_UNUSED_6); regular CC2 param 129 stays 129.
                check (schlag::stepOn (p0, 3, 5) && d3.dest[0] == 226
                       && d3.value[0] == 79
                       && d3.dest[1] == 129 && d3.value[1] == 42,
                       "LXR-01 lock destination mapping and CC2 mapping (voice morph -> 221..226)");
            }
        }
        if (projAll >= 0)
        {
            check (lxrManager.projectKitName (projAll, 5) == "Orgty",
                   "P100.ALL kit link from embedded kit");
            auto* model = lxrProcessor->getPatternModel();
            check (lxrManager.loadProjectPatterns (projAll, *model)
                   && model->loadedProject() == projAll
                   && schlag::stepOn (model->pattern (5), 6, 0)
                   && ! schlag::stepOn (model->pattern (5), 0, 0),
                   "P100.ALL embedded pattern set loads");
        }
        const int lxrAgain = lxrManager.importLxr01Folder (
            lxrSource, "LXR01", &lxrProcessor->getAPVTS());
        check (lxrAgain == 0 && lxrManager.projectCount() == 12,
               "re-importing the same LXR-01 folder skips known kits and pattern sets");
    }

    // ---- Pattern set save: current 64 slots + kit map become a User
    // Patterns entry under .pattern_sets, loadable and overwritable.
    {
        const auto saveFolder = tempFolder.getChildFile ("pattern_save_user");
        saveFolder.deleteRecursively();
        schlag::PresetManager saveManager (saveFolder);
        auto saveProc = std::make_unique<SchlagAudioProcessor>();
        auto* saveModel = saveProc->getPatternModel();
        const int brownie = saveManager.findPresetIndexByName ("Brownie");
        {
            std::lock_guard<std::mutex> lock (saveModel->getMutex());
            auto& pat = saveModel->pattern (0);
            schlag::toggleStep (pat, 0, 2);
            auto d = schlag::getStep (pat, 0, 2);
            d.velocity = 77;
            schlag::setStep (pat, 0, 2, d);
        }
        saveModel->setPatternKitPreset (0, brownie);
        const int savedProject = saveManager.saveUserPatternSet ("My Patterns", *saveModel);
        check (savedProject >= schlag::PresetManager::getProjectCount()
               && saveManager.projectName (savedProject) == "My Patterns"
               && saveManager.projectNonEmptyPatterns (savedProject) == 1,
               "saveUserPatternSet registers a User Patterns entry");
        auto verifyProc = std::make_unique<SchlagAudioProcessor>();
        auto* verifyModel = verifyProc->getPatternModel();
        check (saveManager.loadProjectPatterns (savedProject, *verifyModel)
               && verifyModel->loadedProject() == savedProject
               && schlag::stepOn (verifyModel->pattern (0), 0, 2)
               && schlag::getStep (verifyModel->pattern (0), 0, 2).velocity == 77
               && verifyModel->patternKitPreset (0) == brownie,
               "saved pattern set round-trips patterns and kit mapping");
        {
            std::lock_guard<std::mutex> lock (saveModel->getMutex());
            schlag::toggleStep (saveModel->pattern (0), 1, 3);
        }
        const int overwritten = saveManager.saveUserPatternSet ("My Patterns", *saveModel);
        check (overwritten == savedProject, "saving the same pattern set name overwrites it");
        auto emptyModel = std::make_unique<schlag::PatternModel>();
        check (saveManager.saveUserPatternSet ("Empty", *emptyModel) == -1,
               "saving an empty pattern set is rejected");
        saveFolder.deleteRecursively();
    }
    tempFolder.deleteRecursively();

    // Pattern sets: load project 0 into the model, compare with the binary blob.
    auto* model = processor->getPatternModel();
    check (schlag::PresetManager::getProjectCount() == 10, "project count");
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
int runPresetBrowserTest(const juce::String& shotPath = {})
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
    if (open && shotPath.isNotEmpty())
    {
        auto saveShot = [&component] (const juce::File& file)
        {
            const auto image = component.createComponentSnapshot (component.getLocalBounds());
            file.deleteFile();
            if (auto stream = file.createOutputStream())
                juce::PNGImageFormat().writeImageToStream (image, *stream);
        };
        auto visibleLists = [browser]() -> std::vector<juce::Component*>
        {
            std::vector<juce::Component*> lists;
            for (auto* child : browser->getChildren())
                if (auto* vp = dynamic_cast<juce::Viewport*> (child))
                    if (vp->isVisible() && vp->getViewedComponent() != nullptr)
                        lists.push_back (vp->getViewedComponent());
            std::sort (lists.begin(), lists.end(), [] (juce::Component* a, juce::Component* b)
            {
                return a->getScreenX() < b->getScreenX();
            });
            return lists;
        };
        auto clickList = [] (juce::Component* list, float y)
        {
            const juce::Point<float> pos (20.0f, y);
            const juce::MouseEvent ev (juce::Desktop::getInstance().getMainMouseSource(),
                                       pos, juce::ModifierKeys(), 0.0f, 0.0f, 0.0f, 0.0f,
                                       0.0f, list, list, juce::Time::getCurrentTime(), pos,
                                       juce::Time::getCurrentTime(), 1, false);
            list->mouseDown (ev);
        };
        const juce::File shot (shotPath);
        saveShot (shot);
        auto lists = visibleLists();
        if (! lists.empty())
        {
            clickList (lists[0], 3.5f * 26.0f); // My Presets folder row
            saveShot (shot.getSiblingFile (shot.getFileNameWithoutExtension() + "_2.png"));
        }
        lists = visibleLists();
        if (lists.size() >= 2)
        {
            clickList (lists[1], 1.5f * 26.0f); // LXR-01 subfolder row
            saveShot (shot.getSiblingFile (shot.getFileNameWithoutExtension() + "_3.png"));
        }
    }
    if (open)
        browser->close();
    std::cout << "preset browser: comboItems=" << items << " klangBrowserPopup=" << (open ? "visible" : "missing")
              << " defaultTheme=" << (defaultIsMidDark ? "Mid-Dark" : "wrong") << "\n";

    // Prev/next follow the full preset-browser order across folders and wrap
    // at the very ends (no looping inside one folder).
    bool folderStepOk = true;
    {
        auto stepProc = std::make_unique<SchlagAudioProcessor>();
        SchlagEditorComponent stepEditor (stepProc->getAPVTS(), 0, stepProc.get());
        stepEditor.setSize (stepEditor.getWidth(), stepEditor.getHeight());
        auto* stepCombo = findComponentIf<polyui::PresetComboBox> (
            stepEditor, [] (polyui::PresetComboBox*) { return true; });
        auto* prevBtn = findComponentIf<polyui::MacroSixPushButton> (
            stepEditor, [] (polyui::MacroSixPushButton* b)
                        { return b->getButtonText() == "<" && b->getX() >= 360; });
        auto* nextBtn = findComponentIf<polyui::MacroSixPushButton> (
            stepEditor, [] (polyui::MacroSixPushButton* b)
                        { return b->getButtonText() == ">" && b->getX() >= 360; });
        auto* pm = stepProc->getPresetManager();
        const auto& presets = pm->getPresets();
        std::vector<int> factoryBank;
        for (int i = 0; i < (int) presets.size(); ++i)
            if (presets[(size_t) i].folder == "User Presets"
                && presets[(size_t) i].bank == "LXR01")
                factoryBank.push_back (i);
        std::sort (factoryBank.begin(), factoryBank.end(), [&presets] (int a, int b)
        {
            const int cmp = presets[(size_t) a].name.compareIgnoreCase (presets[(size_t) b].name);
            return cmp != 0 ? cmp < 0 : presets[(size_t) a].name < presets[(size_t) b].name;
        });
        const bool controlsPresent = stepCombo != nullptr && prevBtn != nullptr
                                     && nextBtn != nullptr && stepCombo->onShowPopup != nullptr
                                     && prevBtn->onClick != nullptr && nextBtn->onClick != nullptr;
        if (! controlsPresent || factoryBank.size() < 3)
        {
            std::cout << "preset browser: prev/next controls or LXR01 bank missing\n";
            folderStepOk = false;
        }
        else
        {
            stepCombo->onShowPopup();
            auto* stepBrowser = findComponentIf<polyui::BrowserPopup> (
                stepEditor, [] (polyui::BrowserPopup*) { return true; });
            if (stepBrowser != nullptr && stepBrowser->onEntryChosen != nullptr)
            {
                stepBrowser->onEntryChosen (factoryBank.front());
                stepBrowser->close();
            }
            if (stepCombo->getSelectedId() != factoryBank.front() + 1)
            {
                std::cout << "preset browser: failed to choose first LXR01 preset\n";
                folderStepOk = false;
            }
            prevBtn->onClick();
            const int prevId = stepCombo->getSelectedId() - 1;
            const bool prevOk = prevId >= 0 && prevId < (int) presets.size()
                                && presets[(size_t) prevId].folder == "ELABS";
            if (! prevOk)
            {
                std::cout << "preset browser: prev did not jump into the previous folder\n";
                folderStepOk = false;
            }
            nextBtn->onClick();
            if (stepCombo->getSelectedId() != factoryBank.front() + 1)
            {
                std::cout << "preset browser: next did not return into LXR01\n";
                folderStepOk = false;
            }
            nextBtn->onClick();
            if (stepCombo->getSelectedId() != factoryBank[1] + 1)
            {
                std::cout << "preset browser: next order inside the LXR01 folder is wrong\n";
                folderStepOk = false;
            }
            if (stepBrowser != nullptr && stepBrowser->onEntryChosen != nullptr)
                stepBrowser->onEntryChosen (factoryBank.back());
            nextBtn->onClick();
            const int afterEndId = stepCombo->getSelectedId() - 1;
            const bool crossNextOk = afterEndId >= 0 && afterEndId < (int) presets.size()
                                     && presets[(size_t) afterEndId].folder == "User Presets"
                                     && presets[(size_t) afterEndId].bank == "LXR02";
            if (! crossNextOk)
            {
                std::cout << "preset browser: next at LXR01 end did not enter LXR02\n";
                folderStepOk = false;
            }
            if (stepBrowser != nullptr && stepBrowser->onEntryChosen != nullptr)
                stepBrowser->onEntryChosen (0); // Init Kit at the root
            nextBtn->onClick();
            const int afterInitId = stepCombo->getSelectedId() - 1;
            const bool initNextOk = afterInitId >= 0 && afterInitId < (int) presets.size()
                                    && presets[(size_t) afterInitId].folder == "ELABS";
            if (! initNextOk)
            {
                std::cout << "preset browser: next at Init Kit did not enter ELABS\n";
                folderStepOk = false;
            }
        }
    }

    // Hovering folders in the preset browser while a preset's sequence is
    // playing (e.g. Mars -> LXR01 Factory) must stay responsive.
    bool hoverOk = true;
    {
        auto liveProc = std::make_unique<SchlagAudioProcessor>();
        liveProc->setPlayConfigDetails (0, 2, 48000.0, 512);
        liveProc->prepareToPlay (48000.0, 512);
        auto* livePm = liveProc->getPresetManager();
        auto* liveModel = liveProc->getPatternModel();
        const int mars = livePm->findPresetIndexByName ("Mars");
        if (mars >= 0)
        {
            const auto locs = livePm->getPatternLocationsForPreset (mars);
            if (! locs.empty())
                livePm->loadProjectPatterns (locs.front().project, *liveModel);
            liveProc->selectPattern (0);
            liveProc->setTransportPlaying (true);
        }
        juce::AudioBuffer<float> liveBuffer (2, 512);
        juce::MidiBuffer liveMidi;
        auto pumpBlocks = [&] (int count)
        {
            for (int b = 0; b < count; ++b)
            {
                liveMidi.clear();
                liveBuffer.clear();
                liveProc->processBlock (liveBuffer, liveMidi);
            }
        };
        pumpBlocks (8);
        SchlagEditorComponent liveEditor (liveProc->getAPVTS(), 0, liveProc.get());
        liveEditor.setSize (liveEditor.getWidth(), liveEditor.getHeight());
        auto* liveCombo = findComponentIf<polyui::PresetComboBox> (
            liveEditor, [] (polyui::PresetComboBox*) { return true; });
        if (liveCombo != nullptr && liveCombo->onShowPopup != nullptr)
        {
            liveCombo->onShowPopup();
            auto* liveBrowser = findComponentIf<polyui::BrowserPopup> (
                liveEditor, [] (polyui::BrowserPopup*) { return true; });
            if (liveBrowser != nullptr && liveBrowser->onEntryChosen != nullptr && mars >= 0)
            {
                liveBrowser->onEntryChosen (mars);
                liveBrowser->close();
            }
            pumpBlocks (8);
            if (liveCombo->onShowPopup != nullptr)
                liveCombo->onShowPopup();
            liveBrowser = findComponentIf<polyui::BrowserPopup> (
                liveEditor, [] (polyui::BrowserPopup*) { return true; });
            if (liveBrowser != nullptr)
            {
                auto visibleLists = [&]()
                {
                    std::vector<juce::Component*> lists;
                    for (auto* child : liveBrowser->getChildren())
                        if (auto* vp = dynamic_cast<juce::Viewport*> (child))
                            if (vp->isVisible() && vp->getViewedComponent() != nullptr)
                                lists.push_back (vp->getViewedComponent());
                    std::sort (lists.begin(), lists.end(), [] (juce::Component* a, juce::Component* b)
                    {
                        return a->getScreenX() < b->getScreenX();
                    });
                    return lists;
                };
                auto moveList = [] (juce::Component* list, float y)
                {
                    const juce::Point<float> pos (20.0f, y);
                    const auto now = juce::Time::getCurrentTime();
                    const juce::MouseEvent ev (
                        juce::Desktop::getInstance().getMainMouseSource(), pos,
                        juce::ModifierKeys(), 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
                        list, list, now, pos, now, 1, false);
                    static_cast<juce::Component*> (list)->mouseMove (ev);
                };
                auto rootLists = visibleLists();
                if (! rootLists.empty())
                {
                    // Hover root folders in order: ELABS then LXR01 Factory
                    // (row indices depend on the sorted folder list).
                    for (int row = 0; row < 4; ++row)
                    {
                        auto lists = visibleLists();
                        if (! lists.empty())
                            moveList (lists[0], ((float) row + 0.5f) * 26.0f);
                        pumpBlocks (1);
                    }
                }
                liveBrowser->close();
            }
        }
        liveProc->setTransportPlaying (false);
        liveProc->releaseResources();
    }
    if (! hoverOk)
        folderStepOk = false;

    const bool ok = items >= 1 + schlagpreset::kKitCount && open && defaultIsMidDark && folderStepOk;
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

    std::vector<polyui::MacroSixSectionFrame*> frames;
    auto collectFrames = [&frames] (juce::Component& c, auto&& self) -> void
    {
        for (auto* child : c.getChildren())
        {
            if (auto* f = dynamic_cast<polyui::MacroSixSectionFrame*> (child))
                frames.push_back (f);
            self (*child, self);
        }
    };
    collectFrames (component, collectFrames);
    if (frames.empty())
    {
        std::cout << "hihat: title frame not found\n";
        return 2;
    }

    auto clickAt = [frame = dynamic_cast<ClickableSectionFrame*> (frames.front())]
                   (float x)
    {
        if (frame == nullptr)
            return;
        const juce::Point<float> pos (x, 12.0f);
        juce::MouseEvent ev (juce::Desktop::getInstance().getMainMouseSource(), pos,
                             juce::ModifierKeys(), 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
                             frame, frame, juce::Time::getCurrentTime(), pos,
                             juce::Time::getCurrentTime(), 1, false);
        frame->mouseDown (ev);
    };

    // 1.1.1 layout: the voice page opens with the untitled combined card
    // (OSC / FM / MOD / CLICK sub-blocks) spanning the two left columns
    // (464 px). Hi-Hat has 4 OSC + 6 FM + 3 MOD + 3 CLICK controls in it and
    // no AEG curve; AEG remains its own 224 px card with 4 knobs + curve.
    // The old CL/OP title toggle is gone.
    auto countCurves = [] (juce::Component& frame)
    {
        int curves = 0;
        for (auto* child : frame.getChildren())
            if (dynamic_cast<schlagui::CurvePlot*> (child) != nullptr)
                ++curves;
        return curves;
    };
    polyui::MacroSixSectionFrame* toneFrame = frames.front();
    auto* toneCard = dynamic_cast<ToneSectionFrame*> (toneFrame);
    polyui::MacroSixSectionFrame* aegFrame = nullptr;
    for (auto* f : frames)
        if (countCurves (*f) == 1 && aegFrame == nullptr)
            aegFrame = f;

    const int toneWidth = toneFrame->getWidth();
    const int toneChildren = toneFrame->getNumChildComponents();
    const int toneCurves = countCurves (*toneFrame);
    clickAt ((float) toneWidth * 0.5f);
    const int afterClick = toneFrame->getNumChildComponents();
    std::cout << "hihat: toneWidth=" << toneWidth << " toneChildren=" << toneChildren
              << " toneCurves=" << toneCurves << " afterTitleClick=" << afterClick
              << " aegWidth=" << (aegFrame != nullptr ? aegFrame->getWidth() : -1)
              << " aegChildren=" << (aegFrame != nullptr ? aegFrame->getNumChildComponents() : -1)
              << "\n";
    const int expectedWidth = 2 * designtokens::columnWidth
                              + designtokens::columnGap;
    const bool ok = toneCard != nullptr && toneWidth == expectedWidth
                    && toneChildren == 16 && toneCurves == 0
                    && afterClick == toneChildren && aegFrame != nullptr
                    && aegFrame->getWidth() == designtokens::columnWidth
                    && aegFrame->getNumChildComponents() == 5;
    std::cout << "hihat: " << (ok ? "OK" : "FAILED") << "\n";
    return ok ? 0 : 2;
}

// ---------------------------------------------------------------------------
// FX sends: APVTS parameters, audible delay send tail and interactive matrix.
int runFxTest()
{
    int failures = 0;
    auto check = [&failures] (bool ok, const char* what)
    {
        std::cout << "fx: " << (ok ? "ok   " : "FAIL ") << what << "\n";
        if (! ok)
            ++failures;
    };

    const char* busIds[3] = { "sendDelay", "sendRing", "sendVerb" };

    // 1) All 18 send parameters exist with range 0..127 and default 0.
    {
        auto processor = std::make_unique<SchlagAudioProcessor>();
        int found = 0, defaultsOk = 0, rangeOk = 0;
        for (int bus = 0; bus < 3; ++bus)
            for (int v = 0; v < 6; ++v)
            {
                const juce::String id = juce::String (busIds[bus]) + juce::String (v + 1);
                auto* raw = processor->getAPVTS().getRawParameterValue (id);
                auto* param = processor->getAPVTS().getParameter (id);
                if (raw == nullptr || param == nullptr)
                {
                    std::cout << "fx: missing parameter " << id << "\n";
                    continue;
                }
                ++found;
                if (std::abs (raw->load()) < 1e-4f)
                    ++defaultsOk;
                else
                    std::cout << "fx: non-zero default " << id << "=" << raw->load() << "\n";
                const auto range = param->getNormalisableRange();
                if (std::abs (range.start - 0.0f) < 1e-4f && std::abs (range.end - 127.0f) < 1e-4f)
                    ++rangeOk;
            }
        std::cout << "fx: send params found=" << found << " defaultsZero=" << defaultsOk
                  << " range0..127=" << rangeOk << "\n";
        check (found == 18 && defaultsOk == 18 && rangeOk == 18, "18 send parameters, default 0, range 0..127");

        // Ring mod default: the carrier LFO is off, so the default is a
        // static classic ring modulator instead of a slow pitch sweep.
        auto* ringDepth = processor->getAPVTS().getRawParameterValue ("fxRingLfoDepth");
        const float ringDepthDefault = ringDepth != nullptr ? ringDepth->load() : -1.0f;
        std::cout << "fx: ring LFO depth default=" << ringDepthDefault << "\n";
        check (ringDepth != nullptr && std::abs (ringDepthDefault) < 1e-4f,
               "ring LFO depth defaults to 0 (static ring mod)");

        // Master filter + delay sync parameters (header/FX page controls).
        auto* filterRaw = processor->getAPVTS().getRawParameterValue ("fxFilter");
        auto* filterResoRaw = processor->getAPVTS().getRawParameterValue ("fxFilterReso");
        const float filterDefault = filterRaw != nullptr ? filterRaw->load() : -1.0f;
        const float filterResoDefault = filterResoRaw != nullptr ? filterResoRaw->load() : -1.0f;
        const auto* delaySync =
            dynamic_cast<juce::AudioParameterChoice*> (processor->getAPVTS().getParameter ("fxDelaySync"));
        std::cout << "fx: fxFilter default=" << filterDefault
                  << " fxFilterReso default=" << filterResoDefault
                  << " fxDelaySync choices="
                  << (delaySync != nullptr ? delaySync->choices.size() : -1)
                  << " index=" << (delaySync != nullptr ? delaySync->getIndex() : -1) << "\n";
        check (filterRaw != nullptr && std::abs (filterDefault - 64.0f) < 0.01f
               && filterResoRaw != nullptr && std::abs (filterResoDefault) < 0.01f,
               "fxFilter defaults to 64 (open) and fxFilterReso to 0");
        check (delaySync != nullptr && delaySync->choices.size() == 11
               && delaySync->getIndex() == 0 && delaySync->choices[7] == "1/4",
               "fxDelaySync has 11 choices (OFF + 10 bar fractions), default OFF");

        // Removed dead FX controls (no engine counterpart): must be gone from the APVTS.
        for (const char* id : { "fxVerbType", "fxDriveBias", "fxCompKnee" })
        {
            const bool absent = processor->getAPVTS().getParameter (id) == nullptr
                                && processor->getAPVTS().getRawParameterValue (id) == nullptr;
            std::cout << "fx: removed param " << id << "=" << (absent ? "absent" : "PRESENT") << "\n";
            check (absent, "dead FX parameter removed from APVTS");
        }
    }

    // 2) Delay send tail: scenario A (no sends) vs. B (sendDelay3=127).
    struct TailResult
    {
        double tailPeak = 0.0;
        double totalPeak = 0.0;
        bool finite = true;
    };
    auto renderTail = [&] (int sendDelay3) -> TailResult
    {
        auto processor = std::make_unique<SchlagAudioProcessor>();
        auto setP = [&processor] (const juce::String& id, int value)
        {
            if (auto* p = processor->getAPVTS().getParameter (id))
                p->setValueNotifyingHost (p->convertTo0to1 ((float) value));
        };
        for (int bus = 0; bus < 3; ++bus)
            for (int v = 0; v < 6; ++v)
                setP (juce::String (busIds[bus]) + juce::String (v + 1), 0);
        if (auto* p = processor->getAPVTS().getParameter ("fxOn"))
            p->setValueNotifyingHost (1.0f);
        // Engine quirk: Delay_setDelayTime scales the time by range (timeCv = time * range),
        // and range=0 maps to the shortest delay (0.6 ms). Full range + full time gives the
        // longest delay (~0.74 s at the engine rate), so the echoes land in the 0.6 s+ window.
        setP ("fxDelayRange", 127);
        setP ("fxDelayTime", 127);
        setP ("fxDelayFeedback", 110);
        setP ("fxDelayReturn", 127);
        if (sendDelay3 > 0)
            setP ("sendDelay3", sendDelay3);

        processor->setPlayConfigDetails (0, 2, kSampleRate, kBlockSize);
        processor->prepareToPlay (kSampleRate, kBlockSize);

        juce::AudioBuffer<float> buffer (2, kBlockSize);
        juce::MidiBuffer midi;
        const int blocks = (int) std::lround (kSampleRate * 2.5 / kBlockSize);
        const long long tailStart = (long long) std::lround (kSampleRate * 0.6);

        TailResult result;
        long long samplePos = 0;
        for (int b = 0; b < blocks; ++b)
        {
            midi.clear();
            if (b == 0)
                midi.addEvent (juce::MidiMessage::noteOn (1, 38, (juce::uint8) 100), 0);
            buffer.clear();
            processor->processBlock (buffer, midi);

            for (int i = 0; i < kBlockSize; ++i)
            {
                for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
                {
                    const float s = buffer.getSample (ch, i);
                    if (! std::isfinite (s))
                        result.finite = false;
                    const double a = std::abs ((double) s);
                    result.totalPeak = std::max (result.totalPeak, a);
                    if (samplePos + i >= tailStart)
                        result.tailPeak = std::max (result.tailPeak, a);
                }
            }
            samplePos += kBlockSize;
        }
        return result;
    };

    const TailResult a = renderTail (0);
    const TailResult b = renderTail (127);
    std::cout << "fx tail A (no send): totalPeak=" << a.totalPeak << " tailPeak=" << a.tailPeak << "\n";
    std::cout << "fx tail B (sendDelay3=127): totalPeak=" << b.totalPeak << " tailPeak=" << b.tailPeak << "\n";
    check (a.finite && b.finite, "tail output finite");
    check (b.totalPeak > 0.001, "scenario B audible");
    check (b.tailPeak > 0.002 && b.tailPeak > 5.0 * a.tailPeak + 0.001,
           "scenario B delay tail clearly above scenario A");
    check (a.tailPeak <= 0.001, "scenario A tail near zero");

    // 2b) Master filter changes the rendered output; Delay sync uses bar fractions.
    {
        auto renderPeak = [&] (auto&& configure) -> double
        {
            auto processor = std::make_unique<SchlagAudioProcessor>();
            auto setP = [&processor] (const juce::String& id, int value)
            {
                if (auto* p = processor->getAPVTS().getParameter (id))
                    p->setValueNotifyingHost (p->convertTo0to1 ((float) value));
            };
            setP ("fxOn", 1);
            configure (setP);
            processor->setPlayConfigDetails (0, 2, kSampleRate, kBlockSize);
            processor->prepareToPlay (kSampleRate, kBlockSize);
            juce::AudioBuffer<float> buffer (2, kBlockSize);
            juce::MidiBuffer midi;
            double peak = 0.0;
            const int blocks = (int) std::lround (kSampleRate * 1.0 / kBlockSize);
            for (int b = 0; b < blocks; ++b)
            {
                midi.clear();
                if (b == 0)
                    midi.addEvent (juce::MidiMessage::noteOn (1, 36, (juce::uint8) 115), 0);
                buffer.clear();
                processor->processBlock (buffer, midi);
                peak = std::max (peak, (double) buffer.getMagnitude (0, 0, kBlockSize));
            }
            return peak;
        };

        const double filterOpen = renderPeak ([] (auto& setP) { setP ("fxFilter", 64); });
        const double filterLow = renderPeak ([] (auto& setP) { setP ("fxFilter", 0); setP ("fxFilterReso", 110); });
        const double filterHigh = renderPeak ([] (auto& setP) { setP ("fxFilter", 127); setP ("fxFilterReso", 110); });
        std::cout << "fx filter peaks: open=" << filterOpen << " lp=" << filterLow
                  << " hp=" << filterHigh << "\n";
        check (filterOpen > 0.001 && filterLow > 0.0 && filterHigh > 0.0
               && (std::abs (filterLow - filterOpen) > 0.02 * filterOpen
                   || std::abs (filterHigh - filterOpen) > 0.02 * filterOpen),
               "master filter changes the rendered sound");

        // 2c) Sweeping/across-centre resetting the master filter must not
        // click: no filter-state reset and no jump between LP/HP or dry.
        {
            auto processor = std::make_unique<SchlagAudioProcessor>();
            auto setP = [&] (const juce::String& id, float value)
            {
                if (auto* p = processor->getAPVTS().getParameter (id))
                    p->setValueNotifyingHost (p->convertTo0to1 (value));
            };
            setP ("fxOn", 1.0f);
            setP ("p50", 127.0f); // long Drum 1 decay keeps the tail alive
            setP ("fxFilter", 64.0f);
            processor->setPlayConfigDetails (0, 2, kSampleRate, kBlockSize);
            processor->prepareToPlay (kSampleRate, kBlockSize);
            juce::AudioBuffer<float> buffer (2, kBlockSize);
            juce::MidiBuffer midi;
            processor->triggerVoice (0, 110);
            const std::vector<float> sweep = {
                64.0f, 0.0f, 30.0f, 55.0f, 62.0f, 63.0f, 64.0f, 65.0f,
                66.0f, 70.0f, 90.0f, 127.0f, 127.0f, 90.0f, 70.0f, 66.0f,
                64.0f, 63.0f, 55.0f, 30.0f, 0.0f, 64.0f, 127.0f, 64.0f,
                0.0f, 127.0f, 64.0f, 64.0f, 64.0f, 64.0f, 64.0f, 64.0f
            };
            double peak = 0.0, maxDelta = 0.0;
            float prev = 0.0f;
            bool finite = true;
            for (int b = 0; b < 48; ++b)
            {
                if (b < (int) sweep.size())
                    setP ("fxFilter", sweep[(size_t) b]);
                midi.clear();
                buffer.clear();
                processor->processBlock (buffer, midi);
                const float* ch = buffer.getReadPointer (0);
                for (int i = 0; i < kBlockSize; ++i)
                {
                    const float s = ch[i];
                    if (! std::isfinite (s))
                        finite = false;
                    if (b >= 1) // skip the transient of the note onset
                    {
                        peak = std::max (peak, (double) std::abs (s));
                        maxDelta = std::max (maxDelta, (double) std::abs (s - prev));
                    }
                    prev = s;
                }
            }
            const double ratio = peak > 1e-9 ? maxDelta / peak : 1.0;
            std::cout << "fx filter sweep: peak=" << peak << " maxDelta=" << maxDelta
                      << " ratio=" << ratio << "\n";
            check (finite && peak > 0.01 && ratio < 0.25,
                   "master filter sweep across centre / LP-HP switch is click-free");
        }

        auto renderDelayWindow = [&] (int syncIndex, double startSec, double endSec) -> double
        {
            auto processor = std::make_unique<SchlagAudioProcessor>();
            auto setP = [&processor] (const juce::String& id, int value)
            {
                if (auto* p = processor->getAPVTS().getParameter (id))
                    p->setValueNotifyingHost (p->convertTo0to1 ((float) value));
            };
            for (int bus = 0; bus < 3; ++bus)
                for (int v = 0; v < 6; ++v)
                    setP (juce::String (bus == 0 ? "sendDelay" : bus == 1 ? "sendRing" : "sendVerb")
                              + juce::String (v + 1), 0);
            setP ("fxOn", 1);
            setP ("fxDelayType", 0);
            setP ("fxDelaySync", syncIndex);
            setP ("fxDelayFeedback", 0);
            setP ("fxDelayReturn", 127);
            setP ("fxDelayTone", 120);
            setP ("sendDelay1", 127);
            setP ("p50", 0); // short Drum 1 decay so the echo is isolated
            setP ("masterVolume", 100);
            processor->setPlayConfigDetails (0, 2, kSampleRate, kBlockSize);
            processor->prepareToPlay (kSampleRate, kBlockSize);
            juce::AudioBuffer<float> buffer (2, kBlockSize);
            juce::MidiBuffer midi;
            const int blocks = (int) std::lround (kSampleRate * 1.0 / kBlockSize);
            double peak = 0.0;
            long long samplePos = 0;
            const long long from = (long long) std::lround (kSampleRate * startSec);
            const long long to = (long long) std::lround (kSampleRate * endSec);
            for (int b = 0; b < blocks; ++b)
            {
                midi.clear();
                if (b == 0)
                    midi.addEvent (juce::MidiMessage::noteOn (1, 36, (juce::uint8) 115), 0);
                buffer.clear();
                processor->processBlock (buffer, midi);
                for (int i = 0; i < kBlockSize; ++i)
                {
                    const long long pos = samplePos + i;
                    if (pos >= from && pos < to)
                        peak = std::max (peak, (double) buffer.getMagnitude (0, i, 1));
                }
                samplePos += kBlockSize;
            }
            return peak;
        };

        const double earlyEighth = renderDelayWindow (4, 0.20, 0.30); // 1/8 bar at 120 bpm = 0.25 s
        const double lateEighth = renderDelayWindow (4, 0.45, 0.55);
        const double earlyQuarter = renderDelayWindow (7, 0.20, 0.30); // 1/4 bar at 120 bpm = 0.50 s
        const double lateQuarter = renderDelayWindow (7, 0.45, 0.55);
        std::cout << "fx delay sync windows: 1/8 early=" << earlyEighth << " late=" << lateEighth
                  << " 1/4 early=" << earlyQuarter << " late=" << lateQuarter << "\n";
        check (earlyEighth > 3.0 * lateEighth + 0.0005
               && lateQuarter > 3.0 * earlyQuarter + 0.0005,
               "delay sync places the echo at the selected bar fraction");
    }

    // 3) UI interaction: clicking the DLY/D1 cell at ~75% of the track width
    // sets sendDelay1 to about 95.
    {
        auto processor = std::make_unique<SchlagAudioProcessor>();
        SchlagEditorComponent component (processor->getAPVTS(), 0, processor.get());
        component.setSize (component.getWidth(), component.getHeight());
        component.setPage (1);

        SendMatrixComponent* matrix = nullptr;
        auto findMatrix = [&matrix] (juce::Component& c, auto&& self) -> void
        {
            for (auto* child : c.getChildren())
            {
                if (auto* m = dynamic_cast<SendMatrixComponent*> (child))
                {
                    matrix = m;
                    return;
                }
                self (*child, self);
            }
        };
        findMatrix (component, findMatrix);
        if (matrix == nullptr)
        {
            check (false, "send matrix component found on FX page");
        }
        else
        {
            const int labelW = 30;
            const int cellW = (matrix->getWidth() - labelW) / 6;
            const int trackX = labelW + 0 * cellW + 3;
            const int trackW = cellW - 6;
            const int rowY = 16 + 0 * 56;
            const juce::Point<float> pos ((float) trackX + 0.75f * (float) trackW,
                                          (float) (rowY + 28));
            auto makeEvent = [matrix, &pos] ()
            {
                const auto now = juce::Time::getCurrentTime();
                return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), pos,
                                         juce::ModifierKeys(), 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
                                         matrix, matrix, now, pos, now, 1, false);
            };
            auto down = makeEvent();
            matrix->mouseDown (down);
            auto up = makeEvent();
            matrix->mouseUp (up);

            auto* raw = processor->getAPVTS().getRawParameterValue ("sendDelay1");
            const float value = raw != nullptr ? raw->load() : -1.0f;
            std::cout << "fx ui click: matrix=" << matrix->getWidth() << "x" << matrix->getHeight()
                      << " pos=(" << pos.x << "," << pos.y << ")"
                      << " sendDelay1=" << value << " (expected ~95)\n";
            check (value > 50.0f && std::abs (value - 95.0f) <= 1.5f,
                   "send matrix click sets sendDelay1 (~95)");
        }
    }

    // 4) Header Master Filter knob (between SMP RATE and MASTER), FX page
    // filter card, and the Delay / Ring LFO Sync toggle + Beats knobs.
    {
        auto processor = std::make_unique<SchlagAudioProcessor>();
        SchlagEditorComponent component (processor->getAPVTS(), 0, processor.get());
        component.setSize (component.getWidth(), component.getHeight());
        component.setPage (1);

        int tuneX = -1, sampleRateX = -1, morphX = -1, filterX = -1, masterX = -1;
        for (auto* child : component.getChildren())
            if (auto* knob = dynamic_cast<polyui::MacroSixKnob*> (child))
            {
                if (knob->getParameterId() == "masterTune")
                    tuneX = knob->getX();
                else if (knob->getParameterId() == "p114")
                    sampleRateX = knob->getX();
                else if (knob->getParameterId() == "morph")
                    morphX = knob->getX();
                else if (knob->getParameterId() == "fxFilter")
                    filterX = knob->getX();
                else if (knob->getParameterId() == "masterVolume")
                    masterX = knob->getX();
            }
        check (tuneX >= 0 && sampleRateX > tuneX && morphX > sampleRateX
               && filterX > morphX && masterX > filterX,
               "header shows TUNE, SMP RATE, MORPH, FILTER, MASTER in order");

        auto countKnobs = [&] (const juce::String& id)
        {
            int count = 0;
            std::function<void (juce::Component&)> walk = [&] (juce::Component& root)
            {
                for (auto* child : root.getChildren())
                {
                    if (auto* knob = dynamic_cast<polyui::MacroSixKnob*> (child))
                        if (knob->getParameterId() == id)
                            ++count;
                    walk (*child);
                }
            };
            walk (component);
            return count;
        };
        std::cout << "fx ui: fxFilter knobs=" << countKnobs ("fxFilter")
                  << " fxFilterReso knobs=" << countKnobs ("fxFilterReso") << "\n";
        check (countKnobs ("fxFilter") == 2 && countKnobs ("fxFilterReso") == 1,
               "master filter is editable in the header and in the FX MASTER INSERTS card");

        auto findKnob = [&] (const juce::String& id) -> polyui::MacroSixKnob*
        {
            return findComponentIf<polyui::MacroSixKnob> (
                component, [&id] (polyui::MacroSixKnob* k) { return k->getParameterId() == id; });
        };
        if (auto* filterKnob = findKnob ("fxFilter"))
        {
            if (auto* filterParam = processor->getAPVTS().getParameter ("fxFilter"))
            {
                auto displayAt = [&] (int raw)
                {
                    filterParam->setValueNotifyingHost (filterParam->convertTo0to1 ((float) raw));
                    return filterKnob->getValueText();
                };
                const auto dDefault = displayAt (64);
                const auto dLow = displayAt (0);
                const auto dHigh = displayAt (127);
                const auto hostLow = filterParam->getText (
                    filterParam->convertTo0to1 (0.0f), 0);
                const auto hostHigh = filterParam->getText (
                    filterParam->convertTo0to1 (127.0f), 0);
                displayAt (64);
                std::cout << "fx ui: fxFilter display default=" << dDefault.toStdString()
                          << " low=" << dLow.toStdString()
                          << " high=" << dHigh.toStdString()
                          << " host=" << hostLow.toStdString() << "/"
                          << hostHigh.toStdString() << "\n";
                check (dDefault == "0" && dLow == "-63" && dHigh == "+63"
                       && hostLow == "-63" && hostHigh == "+63",
                       "master filter displays -63..0..+63 (default 0)");
            }
        }
        auto* delayToggle = findComponentIf<LfoSyncToggle> (
            component, [] (LfoSyncToggle* t) { return t->getParameterId() == "fxDelaySync"; });
        auto* ringToggle = findComponentIf<LfoSyncToggle> (
            component, [] (LfoSyncToggle* t) { return t->getParameterId() == "fxRingLfoSync"; });
        auto* delayTime = findKnob ("fxDelayTime");
        auto* delayBeats = findKnob ("fxDelaySync");
        auto* delayRange = findKnob ("fxDelayRange");
        auto* ringRate = findKnob ("fxRingLfoRate");
        auto* ringBeats = findKnob ("fxRingLfoSync");
        std::cout << "fx ui: delayToggle=" << (delayToggle != nullptr)
                  << " ringToggle=" << (ringToggle != nullptr)
                  << " delayBeats=" << (delayBeats != nullptr)
                  << " ringBeats=" << (ringBeats != nullptr) << "\n";
        check (delayToggle != nullptr && ringToggle != nullptr
               && delayTime != nullptr && delayBeats != nullptr
               && delayRange != nullptr && ringRate != nullptr && ringBeats != nullptr,
               "FX Delay/Ring sync toggles and Beats knobs exist");
        if (delayToggle != nullptr && ringToggle != nullptr && delayTime != nullptr
            && delayBeats != nullptr && delayRange != nullptr && ringRate != nullptr
            && ringBeats != nullptr)
        {
            check (delayTime->isVisible() && ! delayBeats->isVisible()
                   && ringRate->isVisible() && ! ringBeats->isVisible()
                   && delayRange->isEnabled(),
                   "FX sync starts Off: Time / LFO Rate visible, Beats hidden, Range live");

            auto clickToggle = [&] (LfoSyncToggle* t)
            {
                const auto source = juce::Desktop::getInstance().getMainMouseSource();
                const auto now = juce::Time::getCurrentTime();
                const juce::Point<float> pos ((float) t->getWidth() * 0.5f, 32.0f);
                const juce::MouseEvent click (source, pos, juce::ModifierKeys(), 1.0f,
                                              0.0f, 0.0f, 0.0f, 0.0f, t, t, now, pos, now,
                                              1, false);
                t->mouseDown (click);
            };
            clickToggle (delayToggle);
            auto* delayRaw = processor->getAPVTS().getRawParameterValue ("fxDelaySync");
            const int delayIndex = delayRaw != nullptr ? (int) std::lround ((double) delayRaw->load()) : -1;
            std::cout << "fx ui: delay sync after click index=" << delayIndex
                      << " timeVisible=" << delayTime->isVisible()
                      << " beatsVisible=" << delayBeats->isVisible()
                      << " rangeEnabled=" << delayRange->isEnabled()
                      << " beatsText=" << delayBeats->getValueText().toStdString() << "\n";
            check (delayIndex > 0 && ! delayTime->isVisible() && delayBeats->isVisible()
                   && ! delayRange->isEnabled()
                   && delayBeats->getValueText() == "3/16",
                   "Delay Sync swaps Time to the Beats knob and dims Range");

            clickToggle (ringToggle);
            auto* ringRaw = processor->getAPVTS().getRawParameterValue ("fxRingLfoSync");
            const int ringIndex = ringRaw != nullptr ? (int) std::lround ((double) ringRaw->load()) : -1;
            std::cout << "fx ui: ring sync after click index=" << ringIndex
                      << " rateVisible=" << ringRate->isVisible()
                      << " beatsVisible=" << ringBeats->isVisible()
                      << " beatsText=" << ringBeats->getValueText().toStdString() << "\n";
            check (ringIndex > 0 && ! ringRate->isVisible() && ringBeats->isVisible()
                   && ringBeats->getValueText() == "1/4 .",
                   "Ring Mod Sync swaps LFO Rate to the Beats knob");

            clickToggle (delayToggle);
            clickToggle (ringToggle);
            check (! delayToggle->isSyncOn() && ! ringToggle->isSyncOn()
                   && delayTime->isVisible() && ! delayBeats->isVisible()
                   && ringRate->isVisible() && ! ringBeats->isVisible()
                   && delayRange->isEnabled(),
                   "FX Sync turns off again and restores Time / LFO Rate / Range");
        }
    }

    std::cout << "fx: " << (failures == 0 ? "OK" : "FAILED") << "\n";
    return failures == 0 ? 0 : 2;
}

// ---------------------------------------------------------------------------
// Plugin editor window: resizable with fixed aspect ratio, content scaled.
int runResizeTest()
{
    int failures = 0;
    auto check = [&failures] (bool ok, const char* what)
    {
        std::cout << "resize: " << (ok ? "ok   " : "FAIL ") << what << "\n";
        if (! ok)
            ++failures;
    };

    auto processor = std::make_unique<SchlagAudioProcessor>();
    std::unique_ptr<juce::AudioProcessorEditor> editor (processor->createEditor());
    check (editor != nullptr, "editor created");
    if (editor == nullptr)
    {
        std::cout << "resize: FAILED\n";
        return 2;
    }

    std::cout << "resize: start=" << editor->getWidth() << "x" << editor->getHeight() << "\n";
    check (editor->getWidth() == schlagui::kEditorW && editor->getHeight() == schlagui::kEditorH,
           "start size matches the 4-column design size");

    auto* constrainer = editor->getConstrainer();
    check (constrainer != nullptr, "constrainer present");
    if (constrainer != nullptr)
    {
        const double ratio = constrainer->getFixedAspectRatio();
        const double expected = (double) schlagui::kEditorW / (double) schlagui::kEditorH;
        std::cout << "resize: aspect=" << ratio << " expected=" << expected
                  << " min=" << constrainer->getMinimumWidth() << "x" << constrainer->getMinimumHeight()
                  << " max=" << constrainer->getMaximumWidth() << "x" << constrainer->getMaximumHeight() << "\n";
        check (std::abs (ratio - expected) <= 1e-6, "fixed aspect ratio matches the design size");
    check (constrainer->getMinimumWidth() == schlagui::kEditorW * 3 / 4
           && constrainer->getMinimumHeight() == schlagui::kEditorH * 3 / 4,
           "minimum size is 0.75x the design size");
    check (constrainer->getMaximumWidth() == schlagui::kEditorW * 2
           && constrainer->getMaximumHeight() == schlagui::kEditorH * 2,
           "maximum size is 2x the design size");
    }

    SchlagEditorComponent* content = nullptr;
    for (auto* child : editor->getChildren())
        if (auto* c = dynamic_cast<SchlagEditorComponent*> (child))
        {
            content = c;
            break;
        }
    check (content != nullptr, "SchlagEditorComponent child found");
    if (content == nullptr)
    {
        std::cout << "resize: FAILED\n";
        return 2;
    }

    auto checkScale = [&] (int w, int h, float expectedScale, const char* what)
    {
        editor->setSize (w, h);
        const auto t = content->getTransform();
        const float sx = t.mat00; // affine scale components (no rotation/skew here)
        const float sy = t.mat11;
        std::cout << "resize: " << what << " editor=" << editor->getWidth() << "x" << editor->getHeight()
                  << " content=" << content->getWidth() << "x" << content->getHeight()
                  << " scale=" << sx << "," << sy << " (expected " << expectedScale << ")\n";
        check (content->getWidth() == schlagui::kEditorW && content->getHeight() == schlagui::kEditorH,
               "content keeps the design size");
        check (std::abs (sx - expectedScale) <= 1e-4f && std::abs (sy - expectedScale) <= 1e-4f,
               what);
    };
    checkScale (schlagui::kEditorW * 3 / 4, schlagui::kEditorH * 3 / 4, 0.75f,
                "scale 0.75x");
    checkScale (schlagui::kEditorW * 3 / 2, schlagui::kEditorH * 3 / 2, 1.5f,
                "scale 1.5x");
    checkScale (schlagui::kEditorW * 2, schlagui::kEditorH * 2, 2.0f,
                "scale 2.0x");

    if (constrainer != nullptr)
    {
        juce::Rectangle<int> b (0, 0, 1000, 500);
        constrainer->checkBounds (b, editor->getBounds(), juce::Rectangle<int> (0, 0, 4000, 4000),
                                  false, false, false, false);
        const double ratio = (b.getHeight() > 0) ? (double) b.getWidth() / (double) b.getHeight() : 0.0;
        const double expected = (double) schlagui::kEditorW / (double) schlagui::kEditorH;
        std::cout << "resize: constrainer 1000x500 -> " << b.getWidth() << "x" << b.getHeight()
                  << " ratio=" << ratio << " expected=" << expected << "\n";
        check (std::abs (ratio - expected) <= 0.01, "constrainer keeps aspect ratio");
    }

    std::cout << "resize: " << (failures == 0 ? "OK" : "FAILED") << "\n";
    return failures == 0 ? 0 : 2;
}

// ---------------------------------------------------------------------------
// Morph: embedded kit choices, real A->B interpolation of the engine
// parameters, save-morph baking into a user preset, kit A loading.
int runMorphTest()
{
    int failures = 0;
    auto check = [&failures] (bool ok, const char* what)
    {
        std::cout << "morph: " << (ok ? "ok   " : "FAIL ") << what << "\n";
        if (! ok)
            ++failures;
    };

    const auto tempFolder = juce::File::getSpecialLocation (juce::File::tempDirectory)
                                .getChildFile ("schlag_morph_test");
    tempFolder.deleteRecursively();
    schlag::PresetManager pm (tempFolder);

    auto setChoice = [] (juce::AudioProcessorValueTreeState& st, const char* id, int index)
    {
        if (auto* c = dynamic_cast<juce::AudioParameterChoice*> (st.getParameter (id)))
            c->setValueNotifyingHost (c->convertTo0to1 ((float) index));
    };
    auto setInt = [] (juce::AudioProcessorValueTreeState& st, const char* id, int value)
    {
        if (auto* p = st.getParameter (id))
            p->setValueNotifyingHost (p->convertTo0to1 ((float) value));
    };
    auto rawOf = [] (juce::AudioProcessorValueTreeState& st, const char* id) -> float
    {
        auto* raw = st.getRawParameterValue (id);
        return raw != nullptr ? raw->load() : std::numeric_limits<float>::quiet_NaN();
    };

    // a) morphKitA/B are (1 + kKitCount)-entry choices (Init Kit + embedded
    // factory kits) matching PresetManager::getPresets().
    {
        auto processor = std::make_unique<SchlagAudioProcessor>();
        auto& st = processor->getAPVTS();
        auto* kitA = dynamic_cast<juce::AudioParameterChoice*> (st.getParameter ("morphKitA"));
        auto* kitB = dynamic_cast<juce::AudioParameterChoice*> (st.getParameter ("morphKitB"));
        const auto& presets = pm.getPresets();
        const int embeddedChoices = 1 + schlagpreset::kKitCount;
        bool match = kitA != nullptr && kitB != nullptr
                     && (int) kitA->choices.size() == embeddedChoices
                     && (int) kitB->choices.size() == embeddedChoices
                     && (int) presets.size() >= embeddedChoices;
        if (match)
        {
            match = kitA->choices[0] == "Init Kit" && kitB->choices[0] == "Init Kit";
            for (int i = 0; i < embeddedChoices && match; ++i)
                if (kitA->choices[i] != presets[(size_t) i].name
                    || kitB->choices[i] != presets[(size_t) i].name)
                    match = false;
        }
        std::cout << "morph: kitA choices=" << (kitA != nullptr ? kitA->choices.size() : -1)
                  << " kitB choices=" << (kitB != nullptr ? kitB->choices.size() : -1)
                  << " first=" << (kitA != nullptr && kitA->choices.size() > 0
                                       ? kitA->choices[0].toStdString() : std::string ("-"))
                  << " defaults=" << (kitA != nullptr ? kitA->getIndex() : -1) << "/"
                  << (kitB != nullptr ? kitB->getIndex() : -1) << "\n";
        check (match, "morphKitA/B choices = Init Kit + embedded factory kits (same order as PresetManager)");
        check (kitA != nullptr && kitB != nullptr && kitA->getIndex() == 0 && kitB->getIndex() == 1,
               "morphKit defaults A=0 (Init Kit), B=1");

        int voiceChoicesOk = 0;
        for (int i = 1; i <= 6; ++i)
        {
            const auto id = juce::String ("morphVoice") + juce::String (i);
            auto* choice = dynamic_cast<juce::AudioParameterChoice*> (st.getParameter (id));
            if (choice != nullptr && choice->choices.size() == 2
                && choice->choices[0] == "OFF" && choice->choices[1] == "ON"
                && choice->getIndex() == 0)
                ++voiceChoicesOk;
            else
                std::cout << "morph: morphVoice param problem " << id << "\n";
        }
        std::cout << "morph: morphVoice1..6 OFF/ON default OFF ok=" << voiceChoicesOk << "/6\n";
        check (voiceChoicesOk == 6, "morphVoice1..6 choices OFF/ON, default OFF");

        bool defaultsZero = std::abs (rawOf (st, "morph")) < 1e-3f;
        for (int i = 1; i <= 6; ++i)
            if (std::abs (rawOf (st, ("voiceMorph" + juce::String (i)).toRawUTF8())) > 1e-3f)
                defaultsZero = false;
        check (defaultsZero, "Master morph and voiceMorph1..6 default 0");
    }

    // b) New morph setup: Master (`morph`) + per-voice amounts (`voiceMorphN`)
    // and Kit B. morphVoiceN only filters the RANDOM dice and never morphing.
    struct MorphRender
    {
        std::vector<float> samples;
        double rms = 0.0;
        bool finite = true;
    };
    auto renderMorphWith = [&] (int globalPercent, const std::array<int, 6>& voicePercents,
                                int kitBIndex, int midiNote = 36,
                                bool snareNoiseOff = false,
                                uint8_t randomSelectionMask = 0x3f) -> MorphRender
    {
        auto processor = std::make_unique<SchlagAudioProcessor>();
        auto& st = processor->getAPVTS();
        pm.loadPreset (0, st); // Init Kit as base
        setChoice (st, "morphKitB", kitBIndex);
        setInt (st, "morph", globalPercent);
        for (int i = 0; i < 6; ++i)
        {
            setInt (st, ("voiceMorph" + juce::String (i + 1)).toRawUTF8(),
                    (int) voicePercents[(size_t) i]);
            setChoice (st, ("morphVoice" + juce::String (i + 1)).toRawUTF8(),
                       (randomSelectionMask & (1u << i)) != 0 ? 1 : 0);
        }
        // The engine's noise RNG is a process-global xorshift that lxr_init does
        // not reset, so Snare noise differs between two renders even with identical
        // parameters. For the buffer-identity check, turn Snare noise off (p28=0).
        if (snareNoiseOff)
            setInt (st, "p28", 0);

        processor->setPlayConfigDetails (0, 2, kSampleRate, kBlockSize);
        processor->prepareToPlay (kSampleRate, kBlockSize);

        juce::AudioBuffer<float> buffer (2, kBlockSize);
        juce::MidiBuffer midi;
        MorphRender out;
        const int blocks = (int) std::lround (kSampleRate / kBlockSize);
        out.samples.reserve ((size_t) blocks * (size_t) kBlockSize);
        double sumSq = 0.0;
        for (int b = 0; b < blocks; ++b)
        {
            midi.clear();
            if (b == 0)
                midi.addEvent (juce::MidiMessage::noteOn (1, midiNote, (juce::uint8) 100), 0);
            buffer.clear();
            processor->processBlock (buffer, midi);
            for (int i = 0; i < kBlockSize; ++i)
            {
                const float l = buffer.getSample (0, i);
                const float r = buffer.getSample (1, i);
                if (! std::isfinite (l) || ! std::isfinite (r))
                    out.finite = false;
                const float m = 0.5f * (l + r);
                out.samples.push_back (m);
                sumSq += (double) m * (double) m;
            }
        }
        out.rms = std::sqrt (sumSq / (double) std::max<size_t> (1, out.samples.size()));
        return out;
    };
    auto renderMorph = [&] (int morphPercent, int kitBIndex,
                            int midiNote = 36,
                            uint8_t voiceMask = 0x3f,
                            bool snareNoiseOff = false) -> MorphRender
    {
        // Master-driven case: master and all voice knobs follow the same
        // value. Partial masks select only those voiceMorphN amounts with
        // master left at 0 (e.g. a single voice morphed alone).
        std::array<int, 6> amounts {};
        int global = morphPercent;
        if (voiceMask == 0x01)
        {
            global = 0;
            amounts[0] = morphPercent;
        }
        else
        {
            amounts.fill (morphPercent);
        }
        return renderMorphWith (global, amounts, kitBIndex, midiNote,
                                snareNoiseOff, voiceMask);
    };
    auto diffStats = [] (const MorphRender& x, const MorphRender& y, double& rmsDiff, double& maxDiff)
    {
        rmsDiff = 0.0;
        maxDiff = 0.0;
        const size_t n = std::min (x.samples.size(), y.samples.size());
        if (n == 0)
            return;
        double sumSq = 0.0;
        for (size_t i = 0; i < n; ++i)
        {
            const double d = (double) x.samples[i] - (double) y.samples[i];
            sumSq += d * d;
            maxDiff = std::max (maxDiff, std::abs (d));
        }
        rmsDiff = std::sqrt (sumSq / (double) n);
    };

    const MorphRender m0 = renderMorph (0, 1);
    const MorphRender m100 = renderMorph (100, 1);
    double rmsDiff0100 = 0.0, maxDiff0100 = 0.0;
    diffStats (m0, m100, rmsDiff0100, maxDiff0100);
    std::cout << "morph: render morph=0 rms=" << m0.rms << " morph=100 rms=" << m100.rms
              << " diffRms=" << rmsDiff0100 << " diffMax=" << maxDiff0100 << "\n";
    check (m0.finite && m100.finite, "morph output finite");
    check (m0.rms > 0.001 && m100.rms > 0.001, "morph output audible");
    check (rmsDiff0100 > 0.002, "morph 0 -> 100 changes the sound measurably");

    // b2) Selective morph: only voice 1 (Drum 1) selected.
    {
        const MorphRender d0 = renderMorph (0, 1, 36, 0x01);
        const MorphRender d100 = renderMorph (100, 1, 36, 0x01);
        double rmsDiff = 0.0, maxDiff = 0.0;
        diffStats (d0, d100, rmsDiff, maxDiff);
        std::cout << "morph: voice1-only note 36 (Drum 1): diffRms=" << rmsDiff
                  << " diffMax=" << maxDiff << "\n";
        check (d0.finite && d100.finite, "voice1-only Drum 1 output finite");
        check (rmsDiff > 0.001, "voice1-only: morph 0 -> 100 changes Drum 1");

        const MorphRender s0 = renderMorph (0, 1, 39, 0x01, true);
        const MorphRender s100 = renderMorph (100, 1, 39, 0x01, true);
        double rmsSnare = 0.0, maxSnare = 0.0;
        diffStats (s0, s100, rmsSnare, maxSnare);
        std::cout << "morph: voice1-only note 39 (Snare, noise off): diffRms=" << rmsSnare
                  << " diffMax=" << maxSnare << "\n";
        check (s0.finite && s100.finite && maxSnare < 1e-6,
               "voice1-only: Snare unchanged by morph (and p114 not morphed)");

        const MorphRender a0 = renderMorph (0, 1, 39, 0x3f, true);
        const MorphRender a100 = renderMorph (100, 1, 39, 0x3f, true);
        double rmsAll = 0.0, maxAll = 0.0;
        diffStats (a0, a100, rmsAll, maxAll);
        std::cout << "morph: all voices ON note 39 (Snare, noise off): diffRms=" << rmsAll
                  << " diffMax=" << maxAll << "\n";
        check (rmsAll > 0.001, "all voices ON: morph changes Snare");

        // All six switches OFF behave like all ON.
        const MorphRender off0 = renderMorph (0, 1, 36, 0x00);
        const MorphRender off100 = renderMorph (100, 1, 36, 0x00);
        const MorphRender all100 = renderMorph (100, 1, 36, 0x3f);
        double rmsOff = 0.0, maxOff = 0.0, rmsSame = 0.0, maxSame = 0.0;
        diffStats (off0, off100, rmsOff, maxOff);
        diffStats (off100, all100, rmsSame, maxSame);
        std::cout << "morph: all voices OFF note 36: diffRms=" << rmsOff << " diffMax=" << maxOff
                  << "; vs all ON at morph=100 diffRms=" << rmsSame << " diffMax=" << maxSame << "\n";
        check (rmsOff > 0.001, "all voices OFF: morph 0 -> 100 changes Drum 1");
        check (maxSame < 1e-6, "all voices OFF behaves like all ON (morph=100)");

        const MorphRender offSn0 = renderMorph (0, 1, 39, 0x00, true);
        const MorphRender offSn100 = renderMorph (100, 1, 39, 0x00, true);
        double rmsOffSn = 0.0, maxOffSn = 0.0;
        diffStats (offSn0, offSn100, rmsOffSn, maxOffSn);
        std::cout << "morph: all voices OFF note 39 (Snare, noise off): diffRms=" << rmsOffSn
                  << " diffMax=" << maxOffSn << "\n";
        check (rmsOffSn > 0.001, "all voices OFF: morph 0 -> 100 changes Snare");
    }

    // c) saveMorphPreset bakes the morphed values, resets morph to 0, saves a
    // user preset that a fresh processor can load.
    {
        auto processor = std::make_unique<SchlagAudioProcessor>();
        auto& st = processor->getAPVTS();
        pm.loadPreset (0, st);
        setChoice (st, "morphKitB", 1);
        setInt (st, "morph", 100);
        for (int i = 1; i <= 6; ++i)
            setInt (st, ("voiceMorph" + juce::String (i)).toRawUTF8(), 100);

        const int savedIndex = pm.saveMorphPreset ("Morph Test", st);
        check (savedIndex >= 0, "saveMorphPreset returns index");
        const bool fileOk = savedIndex >= 0 && savedIndex < (int) pm.getPresets().size()
                            && pm.getPresets()[(size_t) savedIndex].file.existsAsFile();
        check (fileOk, "saved morph preset file exists");
        check (std::abs (rawOf (st, "morph")) < 1e-3f, "morph reset to 0 after save");
        bool voiceAmountsReset = true;
        for (int i = 1; i <= 6; ++i)
            if (std::abs (rawOf (st, ("voiceMorph" + juce::String (i)).toRawUTF8())) > 1e-3f)
                voiceAmountsReset = false;
        check (voiceAmountsReset, "voiceMorph1..6 reset to 0 after save");

        const uint8_t* kitB = schlag::embeddedPresetKitData (1);
        const uint8_t* kitA = schlag::embeddedPresetKitData (0);
        auto findDef = [] (int index) -> const MockParamDef*
        {
            for (const auto& d : mockParams())
                if (d.index == index)
                    return &d;
            return nullptr;
        };
        auto expectedStored = [&] (int index) -> float
        {
            const auto* def = findDef (index);
            if (def == nullptr)
                return std::numeric_limits<float>::quiet_NaN();
            const int offset = def->kind == 1 ? def->offset : 0;
            const int base = kitA != nullptr ? (int) kitA[index] : 0;
            const int v = schlag::morphedEngineValue (base, *def, kitB, 100);
            return (float) (v - offset);
        };

        bool bakedOk = true;
        for (int index : { 8, 50, 88 })
        {
            const float expected = expectedStored (index);
            const float actual = rawOf (st, ("p" + juce::String (index)).toRawUTF8());
            std::cout << "morph: baked p" << index << "=" << actual << " expected=" << expected << "\n";
            if (std::abs (actual - expected) > 0.01f)
                bakedOk = false;
        }
        check (bakedOk, "saveMorphPreset bakes morphed p values into APVTS");

        auto loaded = std::make_unique<SchlagAudioProcessor>();
        check (pm.loadPreset (savedIndex, loaded->getAPVTS()), "load saved morph preset");
        bool roundTripOk = true;
        for (int index : { 8, 50, 88 })
        {
            const float expected = expectedStored (index);
            const float actual = rawOf (loaded->getAPVTS(), ("p" + juce::String (index)).toRawUTF8());
            if (std::abs (actual - expected) > 0.01f)
                roundTripOk = false;
        }
        check (roundTripOk, "saved morph preset restores the baked p values");
        check (std::abs (rawOf (loaded->getAPVTS(), "morph")) < 1e-3f, "saved morph preset has morph=0");
    }

    // c2) Save with only one voice morph amount: only Drum 1 parameters are
    // baked, Drum 2 stays at its base values.
    {
        auto processor = std::make_unique<SchlagAudioProcessor>();
        auto& st = processor->getAPVTS();
        pm.loadPreset (0, st);
        setChoice (st, "morphKitB", 1);
        setInt (st, "morph", 0);
        for (int i = 1; i <= 6; ++i)
            setInt (st, ("voiceMorph" + juce::String (i)).toRawUTF8(), i == 1 ? 100 : 0);

        const float baseP8 = rawOf (st, "p8");
        const float baseP50 = rawOf (st, "p50");
        const float baseP10 = rawOf (st, "p10");
        const float baseP52 = rawOf (st, "p52");

        const int savedIndex = pm.saveMorphPreset ("Morph Voice1 Test", st);
        check (savedIndex >= 0, "saveMorphPreset (voice1 only) returns index");
        const float bakedP8 = rawOf (st, "p8");
        const float bakedP50 = rawOf (st, "p50");
        const float bakedP10 = rawOf (st, "p10");
        const float bakedP52 = rawOf (st, "p52");
        std::cout << "morph: voice1-only save p8=" << bakedP8 << " (base " << baseP8 << ")"
                  << " p50=" << bakedP50 << " (base " << baseP50 << ")"
                  << " p10=" << bakedP10 << " (base " << baseP10 << ")"
                  << " p52=" << bakedP52 << " (base " << baseP52 << ")\n";
        check (std::abs (bakedP50 - baseP50) > 0.01f,
               "voice1-only save bakes selected Drum 1 parameter");
        check (std::abs (bakedP10 - baseP10) < 0.01f && std::abs (bakedP52 - baseP52) < 0.01f,
               "voice1-only save leaves unselected Drum 2 parameters at base");
        check (std::abs (rawOf (st, "morph")) < 1e-3f, "voice1-only save resets morph to 0");
    }

    // c3) The RANDOM voice switches (all OFF) do not affect morphing/saving.
    {
        auto processor = std::make_unique<SchlagAudioProcessor>();
        auto& st = processor->getAPVTS();
        pm.loadPreset (0, st);
        setChoice (st, "morphKitB", 1);
        setInt (st, "morph", 100);
        for (int i = 1; i <= 6; ++i)
        {
            setInt (st, ("voiceMorph" + juce::String (i)).toRawUTF8(), 100);
            setChoice (st, ("morphVoice" + juce::String (i)).toRawUTF8(), 0);
        }

        const uint8_t* kitB = schlag::embeddedPresetKitData (1);
        const uint8_t* kitA = schlag::embeddedPresetKitData (0);
        int changedByVoice[6] = {};
        for (const auto& d : mockParams())
        {
            const int base = std::clamp (kitA != nullptr ? (int) kitA[d.index] : 0,
                                         d.minValue, d.maxValue);
            const int expected = schlag::morphedEngineValue (base, d, kitB, 100);
            if (expected != base)
            {
                const int voice = schlag::voiceOfParam (d.index);
                if (voice >= 0 && voice < 6)
                    ++changedByVoice[voice];
            }
        }
        const int savedIndex = pm.saveMorphPreset ("Morph AllOff Test", st);
        check (savedIndex >= 0, "saveMorphPreset (all OFF) returns index");
        bool allMatchAllOn = true;
        for (const auto& d : mockParams())
        {
            const int offset = d.kind == 1 ? d.offset : 0;
            const int base = std::clamp (kitA != nullptr ? (int) kitA[d.index] : 0,
                                         d.minValue, d.maxValue);
            const int expectedEngine = schlag::morphedEngineValue (base, d, kitB, 100);
            const float expectedStored = (float) (expectedEngine - offset);
            const float actual = rawOf (st, ("p" + juce::String (d.index)).toRawUTF8());
            if (std::abs (actual - expectedStored) > 0.01f)
                allMatchAllOn = false;
        }
        std::cout << "morph: all OFF save changedByVoice=" << changedByVoice[0] << ","
                  << changedByVoice[1] << "," << changedByVoice[2] << ","
                  << changedByVoice[3] << "," << changedByVoice[4] << ","
                  << changedByVoice[5] << "\n";
        check (allMatchAllOn, "RANDOM voices OFF save bakes same values as all ON");
        check (changedByVoice[0] > 0 && changedByVoice[1] > 0,
               "RANDOM voices OFF save includes Drum 1 and Drum 2");
        check (std::abs (rawOf (st, "morph")) < 1e-3f, "RANDOM voices OFF save resets morph to 0");
    }

    // d) morphKitA selection loads the chosen kit into the APVTS; state restore
    // must not trigger that load over the restored p values.
    {
        auto processor = std::make_unique<SchlagAudioProcessor>();
        auto& st = processor->getAPVTS();
        setInt (st, "p50", 5);
        setInt (st, "p88", 7);
        setChoice (st, "morphKitA", 2);

        auto reference = std::make_unique<SchlagAudioProcessor>();
        check (pm.loadPreset (2, reference->getAPVTS()), "reference kit 2 loaded");
        bool kitLoaded = true;
        for (int index : { 8, 50, 88 })
        {
            const float a = rawOf (st, ("p" + juce::String (index)).toRawUTF8());
            const float b = rawOf (reference->getAPVTS(), ("p" + juce::String (index)).toRawUTF8());
            if (std::abs (a - b) > 0.01f)
                kitLoaded = false;
        }
        std::cout << "morph: kitA=2 p50=" << rawOf (st, "p50") << " p88=" << rawOf (st, "p88")
                  << " (reference p50=" << rawOf (reference->getAPVTS(), "p50")
                  << " p88=" << rawOf (reference->getAPVTS(), "p88") << ")\n";
        check (kitLoaded, "morphKitA selection loads that kit preset");

        setInt (st, "p50", 55);
        setInt (st, "p8", 47);
        juce::MemoryBlock state;
        processor->getStateInformation (state);
        auto restored = std::make_unique<SchlagAudioProcessor>();
        restored->setStateInformation (state.getData(), (int) state.getSize());
        auto& sr = restored->getAPVTS();
        std::cout << "morph: state restore p50=" << rawOf (sr, "p50") << " p8=" << rawOf (sr, "p8")
                  << " morphKitA=" << rawOf (sr, "morphKitA") << "\n";
        check (std::abs (rawOf (sr, "p50") - 55.0f) < 0.01f
               && std::abs (rawOf (sr, "p8") - 47.0f) < 0.01f,
               "state restore keeps p values (no Kit A reload)");
        check (std::abs (rawOf (sr, "morphKitA") - 2.0f) < 0.01f, "state restore keeps morphKitA");
    }

    // e) a main preset change loads the preset into Kit A and resets the
    // whole morph engine (morph amount 0, Kit A selector follows the preset).
    {
        auto processor = std::make_unique<SchlagAudioProcessor>();
        auto& st = processor->getAPVTS();
        SchlagEditorComponent editor (st, 0, processor.get());
        editor.setSize (editor.getWidth(), editor.getHeight());
        setInt (st, "morph", 100);
        setChoice (st, "morphKitA", 0);
        auto* combo = findComponentIf<polyui::PresetComboBox> (
            editor, [] (polyui::PresetComboBox*) { return true; });
        check (combo != nullptr && combo->onShowPopup != nullptr,
               "morph preset-switch: header preset combo present");
        if (combo != nullptr && combo->onShowPopup != nullptr)
        {
            combo->onShowPopup();
            auto* browser = findComponentIf<polyui::BrowserPopup> (
                editor, [] (polyui::BrowserPopup*) { return true; });
            check (browser != nullptr && browser->onEntryChosen != nullptr,
                   "morph preset-switch: preset browser opens");
            if (browser != nullptr && browser->onEntryChosen != nullptr)
            {
                browser->onEntryChosen (2);
                browser->setVisible (false);
            }
        }
        std::cout << "morph: preset switch morphKitA=" << rawOf (st, "morphKitA")
                  << " morph=" << rawOf (st, "morph") << "\n";
        check (std::abs (rawOf (st, "morphKitA") - 2.0f) < 0.01f,
               "main preset change selects that preset as Kit A");
        check (std::abs (rawOf (st, "morph")) < 1e-3f,
               "main preset change resets the morph amount to 0");
    }

    tempFolder.deleteRecursively();

    std::cout << "morph: " << (failures == 0 ? "OK" : "FAILED") << "\n";
    return failures == 0 ? 0 : 2;
}

// ---------------------------------------------------------------------------
// Voice copy/paste: normalized sound parameter groups, same-kind rule, undo.
int runVoiceClipTest()
{
    int failures = 0;
    auto check = [&failures] (bool ok, const char* what)
    {
        std::cout << "voiceclip: " << (ok ? "ok   " : "FAIL ") << what << "\n";
        if (! ok)
            ++failures;
    };

    auto processor = std::make_unique<SchlagAudioProcessor>();
    auto& st = processor->getAPVTS();
    auto setInt = [&st] (const char* id, int value)
    {
        if (auto* p = st.getParameter (id))
            p->setValueNotifyingHost (p->convertTo0to1 ((float) value));
    };
    auto normOf = [&st] (int index) -> float
    {
        auto* p = st.getParameter ("p" + juce::String (index));
        return p != nullptr ? p->getValue() : std::numeric_limits<float>::quiet_NaN();
    };

    // Group sizes and order (LXR-02 param table).
    const auto& g0 = schlag::voiceGroupParams (0);
    const auto& g1 = schlag::voiceGroupParams (1);
    const auto& g2 = schlag::voiceGroupParams (2);
    const auto& g3 = schlag::voiceGroupParams (3);
    const auto& g4 = schlag::voiceGroupParams (4);
    const auto& g5 = schlag::voiceGroupParams (5);
    std::cout << "voiceclip: groups=" << g0.size() << "," << g1.size() << "," << g2.size()
              << "," << g3.size() << "," << g4.size() << "," << g5.size() << "\n";
    check (g0.size() == 37 && g1.size() == 37 && g2.size() == 37
           && g3.size() == 36 && g4.size() == 37 && g5.size() == 37,
           "voice group sizes (37,37,37,36,37,37)");
    check (schlag::sameVoiceKind (0, 2) && ! schlag::sameVoiceKind (0, 3)
           && ! schlag::sameVoiceKind (3, 4) && ! schlag::sameVoiceKind (4, 5)
           && schlag::sameVoiceKind (4, 4),
           "sameVoiceKind rules");

    // Distinct Drum 1 values.
    if (auto* p1 = st.getParameter ("p1"))
        p1->setValueNotifyingHost (p1->convertTo0to1 (3.0f)); // choice index 3
    setInt ("p8", -20);
    setInt ("p50", 77);
    setInt ("p88", 90);
    // Distinct Snare values that must stay untouched.
    setInt ("p4", 2);
    setInt ("p40", 33);

    std::vector<float> drum1Values;
    for (int index : g0)
        drum1Values.push_back (normOf (index));
    std::vector<float> drum2Before;
    for (int index : g1)
        drum2Before.push_back (normOf (index));
    std::vector<float> snareBefore;
    for (int index : g3)
        snareBefore.push_back (normOf (index));

    processor->copyVoice (0);
    check (processor->canPasteVoice (1) && processor->canPasteVoice (2),
           "canPasteVoice true for same-kind drum voices");
    check (! processor->canPasteVoice (3) && ! processor->canPasteVoice (4)
           && ! processor->canPasteVoice (5),
           "canPasteVoice false for snare/cymbal/hihat");
    check (! processor->pasteVoice (3), "pasteVoice(3) refused");
    bool snareUntouched = true;
    for (size_t i = 0; i < g3.size(); ++i)
        if (std::abs (normOf (g3[i]) - snareBefore[i]) > 1e-6f)
            snareUntouched = false;
    check (snareUntouched, "snare values unchanged after refused paste");

    check (processor->pasteVoice (1), "pasteVoice(1) succeeds");
    bool drum2Matches = true;
    float maxDelta = 0.0f;
    for (size_t i = 0; i < g1.size(); ++i)
    {
        const float delta = std::abs (normOf (g1[i]) - drum1Values[i]);
        maxDelta = std::max (maxDelta, delta);
        if (delta > 1e-4f)
            drum2Matches = false;
    }
    std::cout << "voiceclip: drum2 vs drum1 maxDelta=" << maxDelta << " (p1=" << normOf (2)
              << " p8=" << normOf (10) << " p50=" << normOf (52) << " p88=" << normOf (89) << ")\n";
    check (drum2Matches, "Drum 2 group equals Drum 1 group by ordinal");

    processor->undo();
    bool undoOk = true;
    float undoTolerance = 0.0f;
    for (size_t i = 0; i < g1.size(); ++i)
    {
        const float delta = std::abs (normOf (g1[i]) - drum2Before[i]);
        undoTolerance = std::max (undoTolerance, delta);
        if (delta > 1e-4f)
            undoOk = false;
    }
    std::cout << "voiceclip: undo maxDelta=" << undoTolerance << "\n";
    check (undoOk, "undo restores Drum 2 values");

    std::cout << "voiceclip: " << (failures == 0 ? "OK" : "FAILED") << "\n";
    return failures == 0 ? 0 : 2;
}

// ---------------------------------------------------------------------------
// MIDI input mapping: channel 1 pads start note C1..C4 and pad key layout.
int runMidiInputTest()
{
    int failures = 0;
    auto check = [&failures] (bool ok, const char* what)
    {
        std::cout << "midiinput: " << (ok ? "ok   " : "FAIL ") << what << "\n";
        if (! ok)
            ++failures;
    };

    // Parameters.
    {
        auto processor = std::make_unique<SchlagAudioProcessor>();
        auto& st = processor->getAPVTS();
        auto* start = dynamic_cast<juce::AudioParameterChoice*> (st.getParameter ("midiStartNote"));
        auto* layout = dynamic_cast<juce::AudioParameterChoice*> (st.getParameter ("midiPadKeyLayout"));
        const bool startOk = start != nullptr && start->choices.size() == 4
                             && start->choices[0] == "C1" && start->choices[1] == "C2"
                             && start->choices[2] == "C3" && start->choices[3] == "C4"
                             && start->getIndex() == 0;
        const bool layoutOk = layout != nullptr && layout->choices.size() == 2
                              && layout->choices[0] == "White + Black"
                              && layout->choices[1] == "White only"
                              && layout->getIndex() == 0;
        std::cout << "midiinput: start choices=" << (start != nullptr ? start->choices.size() : -1)
                  << " default=" << (start != nullptr ? start->getIndex() : -1)
                  << " layout choices=" << (layout != nullptr ? layout->choices.size() : -1)
                  << " default=" << (layout != nullptr ? layout->getIndex() : -1) << "\n";
        check (startOk, "midiStartNote C1..C4 default C1");
        check (layoutOk, "midiPadKeyLayout White + Black / White only, default White + Black");
    }

    // Trigger one MIDI note through processBlock (1 block with note + 19 blocks
    // without) and return the peak meter level of all six mixer voices.
    // startChoice: 0..3 (C1..C4), layoutChoice: 0 white+black, 1 white notes only.
    auto peaksForNote = [&] (int channel, int note, int startChoice, int layoutChoice,
                             bool midiSolo = false, int soloVoice = 0)
    {
        auto processor = std::make_unique<SchlagAudioProcessor>();
        auto& st = processor->getAPVTS();
        auto setChoice = [&st] (const char* id, int index)
        {
            if (auto* c = dynamic_cast<juce::AudioParameterChoice*> (st.getParameter (id)))
                c->setValueNotifyingHost (c->convertTo0to1 ((float) index));
        };
        setChoice ("midiStartNote", startChoice);
        setChoice ("midiPadKeyLayout", layoutChoice);
        processor->setMidiSolo (midiSolo);
        processor->setMidiSoloVoice (soloVoice);

        processor->setPlayConfigDetails (0, 2, kSampleRate, kBlockSize);
        processor->prepareToPlay (kSampleRate, kBlockSize);

        std::array<float, 6> peak {};
        juce::AudioBuffer<float> buffer (2, kBlockSize);
        juce::MidiBuffer midi;
        for (int b = 0; b < 20; ++b)
        {
            midi.clear();
            if (b == 0)
                midi.addEvent (juce::MidiMessage::noteOn (channel, note, (juce::uint8) 100), 0);
            buffer.clear();
            processor->processBlock (buffer, midi);
            for (int v = 0; v < 6; ++v)
                peak[(size_t) v] = std::max (peak[(size_t) v], processor->getVoiceLevel (v));
        }
        return peak;
    };

    // expectedVoice: engine trigger voice 0..6 (6 = open hihat, metered on mixer
    // voice 5), or -1 for no voice.
    auto expectVoice = [&] (const char* what, int channel, int note,
                            int startChoice, int layoutChoice, int expectedVoice)
    {
        const auto peak = peaksForNote (channel, note, startChoice, layoutChoice);
        const int meterVoice = expectedVoice == 6 ? 5 : expectedVoice;
        float wanted = 0.0f, otherMax = 0.0f, overall = 0.0f;
        for (int v = 0; v < 6; ++v)
        {
            overall = std::max (overall, peak[(size_t) v]);
            if (v == meterVoice)
                wanted = peak[(size_t) v];
            else
                otherMax = std::max (otherMax, peak[(size_t) v]);
        }
        const bool ok = expectedVoice >= 0 ? (wanted > 0.02f && otherMax <= 0.005f)
                                           : (overall <= 0.005f);
        std::cout << "midiinput: " << what << " ch=" << channel << " note=" << note
                  << " start=" << startChoice << " layout=" << layoutChoice
                  << " expectedVoice=" << expectedVoice
                  << " level=" << wanted << " maxOther=" << otherMax
                  << (ok ? " ok" : " FAIL") << "\n";
        check (ok, what);
    };

    // Default C1 + White + Black: notes 36..42 -> voices 0..6, 43 -> none.
    expectVoice ("C1 white+black note 36 -> voice 0", 1, 36, 0, 0, 0);
    expectVoice ("C1 white+black note 42 -> voice 6", 1, 42, 0, 0, 6);
    expectVoice ("C1 white+black note 43 -> no voice", 1, 43, 0, 0, -1);

    // Start note C2 / C3 / C4 with White + Black.
    expectVoice ("C2 white+black note 36 -> no voice", 1, 36, 1, 0, -1);
    expectVoice ("C2 white+black note 48 -> voice 0", 1, 48, 1, 0, 0);
    expectVoice ("C3 white+black note 60 -> voice 0", 1, 60, 2, 0, 0);
    expectVoice ("C4 white+black note 72 -> voice 0", 1, 72, 3, 0, 0);

    // White Notes Only from C1: white keys -> voices 0..6, black keys -> none.
    const int whiteC1[7] = { 36, 38, 40, 41, 43, 45, 47 };
    for (int v = 0; v < 7; ++v)
    {
        const std::string label = "C1 white notes: note " + std::to_string (whiteC1[v])
                                  + " -> voice " + std::to_string (v);
        expectVoice (label.c_str(), 1, whiteC1[v], 0, 1, v);
    }
    for (int note : { 37, 39, 42, 44, 46 })
    {
        const std::string label = "C1 white notes: black note " + std::to_string (note)
                                  + " -> no voice";
        expectVoice (label.c_str(), 1, note, 0, 1, -1);
    }

    // White Notes Only from C2.
    const int whiteC2[7] = { 48, 50, 52, 53, 55, 57, 59 };
    for (int v = 0; v < 7; ++v)
    {
        const std::string label = "C2 white notes: note " + std::to_string (whiteC2[v])
                                  + " -> voice " + std::to_string (v);
        expectVoice (label.c_str(), 1, whiteC2[v], 1, 1, v);
    }
    expectVoice ("C2 white notes: black note 49 -> no voice", 1, 49, 1, 1, -1);

    // Channels 2..8 stay chromatic per voice: channel 3 = voice 1, any note.
    expectVoice ("ch3 note 60 -> voice 1 (C4 white notes)", 3, 60, 3, 1, 1);

    // ---- MIDI Solo: channel 1 keyboard plays the selected engine voice with
    // keyboard pitch/velocity; channels 2..8 keep their direct voice mapping.
    auto expectSoloVoice = [&] (const char* what, int channel, int note,
                                int soloVoice, int expectedEngineVoice)
    {
        const auto peak = peaksForNote (channel, note, 0, 0, true, soloVoice);
        const int meterVoice = expectedEngineVoice == 6 ? 5 : expectedEngineVoice;
        float wanted = 0.0f, otherMax = 0.0f;
        for (int v = 0; v < 6; ++v)
        {
            if (v == meterVoice)
                wanted = peak[(size_t) v];
            else
                otherMax = std::max (otherMax, peak[(size_t) v]);
        }
        const bool ok = wanted > 0.02f && otherMax <= 0.005f;
        std::cout << "midiinput: " << what << " ch=" << channel << " note=" << note
                  << " soloVoice=" << soloVoice << " level=" << wanted
                  << " maxOther=" << otherMax << (ok ? " ok" : " FAIL") << "\n";
        check (ok, what);
    };
    expectSoloVoice ("MIDI Solo ch1 note 60 -> selected voice 2", 1, 60, 2, 2);
    expectSoloVoice ("MIDI Solo ch1 note 43 (no pad) -> selected voice 0", 1, 43, 0, 0);
    expectSoloVoice ("MIDI Solo ch1 note 42 -> selected open HiHat (engine 6)",
                     1, 42, 6, 6);
    expectSoloVoice ("MIDI Solo leaves ch3 chromatic -> voice 1", 3, 60, 2, 1);

    // Keyboard pitch and velocity affect the soloed voice.
    auto renderSolo = [&] (int note, uint8_t velocity, int soloVoice,
                           int masterTune = 0)
    {
        auto processor = std::make_unique<SchlagAudioProcessor>();
        if (auto* mt = processor->getAPVTS().getParameter ("masterTune"))
            mt->setValueNotifyingHost (mt->convertTo0to1 ((float) masterTune));
        processor->setMidiSolo (true);
        processor->setMidiSoloVoice (soloVoice);
        processor->setPlayConfigDetails (0, 2, kSampleRate, kBlockSize);
        processor->prepareToPlay (kSampleRate, kBlockSize);
        juce::AudioBuffer<float> buffer (2, kBlockSize);
        juce::MidiBuffer midi;
        std::vector<float> mono;
        const int blocks = 48; // ~0.5 s
        mono.reserve ((size_t) blocks * (size_t) kBlockSize);
        for (int b = 0; b < blocks; ++b)
        {
            midi.clear();
            buffer.clear();
            if (b == 0)
                midi.addEvent (juce::MidiMessage::noteOn (1, note, velocity), 0);
            processor->processBlock (buffer, midi);
            for (int i = 0; i < kBlockSize; ++i)
                mono.push_back (0.5f * (buffer.getSample (0, i) + buffer.getSample (1, i)));
        }
        return mono;
    };
    auto rmsOf = [] (const std::vector<float>& x)
    {
        double sum = 0.0;
        for (float v : x)
            sum += (double) v * (double) v;
        return std::sqrt (sum / (double) std::max<size_t> (1, x.size()));
    };
    const auto pitchLow = renderSolo (36, 100, 0);
    const auto pitchHigh = renderSolo (48, 100, 0);
    double maxPitchDiff = 0.0;
    for (size_t i = 0; i < std::min (pitchLow.size(), pitchHigh.size()); ++i)
        maxPitchDiff = std::max (maxPitchDiff,
                                 (double) std::abs (pitchLow[i] - pitchHigh[i]));
    std::cout << "midiinput: MIDI Solo pitch note36/48 maxDiff=" << maxPitchDiff << "\n";
    check (rmsOf (pitchLow) > 0.001 && maxPitchDiff > 0.01,
           "MIDI Solo keyboard pitch changes the selected voice");

    const auto velLow = renderSolo (48, 30, 0);
    const auto velHigh = renderSolo (48, 127, 0);
    const double rmsLow = rmsOf (velLow), rmsHigh = rmsOf (velHigh);
    std::cout << "midiinput: MIDI Solo velocity 30/127 rms=" << rmsLow << "/" << rmsHigh << "\n";
    check (rmsHigh > rmsLow * 1.5 && rmsLow > 0.0002,
           "MIDI Solo keyboard velocity changes the selected voice loudness");

    const auto tuneZero = renderSolo (48, 100, 0, 0);
    const auto tuneUp = renderSolo (48, 100, 0, 12);
    double maxTuneDiff = 0.0;
    for (size_t i = 0; i < std::min (tuneZero.size(), tuneUp.size()); ++i)
        maxTuneDiff = std::max (maxTuneDiff,
                                (double) std::abs (tuneZero[i] - tuneUp[i]));
    std::cout << "midiinput: MIDI Solo masterTune 0/12 maxDiff=" << maxTuneDiff << "\n";
    check (rmsOf (tuneZero) > 0.001 && maxTuneDiff > 0.01,
           "Master Tune transposes live MIDI notes");

    // Editor integration: MIDI SOLO button toggles + red highlight follows voice.
    {
        auto proc = std::make_unique<SchlagAudioProcessor>();
        SchlagEditorComponent editor (proc->getAPVTS(), 0, proc.get());
        editor.setSize (editor.getWidth(), editor.getHeight());
        auto* midiButton = findComponentIf<polyui::MacroSixPushButton> (
            editor, [] (polyui::MacroSixPushButton* b)
            { return b->getButtonText() == "SOLO KEYS"; });
        check (midiButton != nullptr, "SOLO KEYS button present");
        auto* hihatTab = findComponentIf<VoiceTabButton> (
            editor, [] (VoiceTabButton* b)
            { return b->getButtonText() == "HIHAT"; });
        auto* fxTab = findComponentIf<polyui::MacroSixPushButton> (
            editor, [] (polyui::MacroSixPushButton* b)
            { return b->getButtonText() == "FX"; });
        check (midiButton != nullptr && hihatTab != nullptr && fxTab != nullptr
               && midiButton->getX() > hihatTab->getX()
               && midiButton->getX() < fxTab->getX(),
               "SOLO KEYS sits after HIHAT and before FX");
        auto* drum3Tab = findComponentIf<VoiceTabButton> (
            editor, [] (VoiceTabButton* b)
            { return b->getButtonText() == "DRUM 3"; });
        check (drum3Tab != nullptr, "DRUM 3 voice tab present");
        editor.setVoice (2);
        if (midiButton != nullptr && midiButton->onClick != nullptr)
            midiButton->onClick();
        check (editor.isMidiSoloActive() && proc->isMidiSoloActive(),
               "MIDI SOLO button activates processor MIDI Solo");
        check (midiButton != nullptr && midiButton->getToggleState(),
               "MIDI SOLO button shows active toggle state (red dot)");
        check (drum3Tab != nullptr && drum3Tab->isMidiSoloHighlighted(),
               "selected voice tab is highlighted while MIDI Solo is active");
        editor.setVoice (4);
        auto* drum3TabAfter = findComponentIf<VoiceTabButton> (
            editor, [] (VoiceTabButton* b)
            { return b->getButtonText() == "DRUM 3"; });
        auto* cymbalTab = findComponentIf<VoiceTabButton> (
            editor, [] (VoiceTabButton* b)
            { return b->getButtonText() == "CYMBAL"; });
        check (drum3TabAfter != nullptr && ! drum3TabAfter->isMidiSoloHighlighted()
               && cymbalTab != nullptr && cymbalTab->isMidiSoloHighlighted(),
               "MIDI Solo highlight follows the selected voice tab");
        if (midiButton != nullptr && midiButton->onClick != nullptr)
            midiButton->onClick();
        check (! editor.isMidiSoloActive() && ! proc->isMidiSoloActive(),
               "MIDI SOLO button deactivates MIDI Solo");
        check (cymbalTab != nullptr && ! cymbalTab->isMidiSoloHighlighted(),
               "voice tab highlight clears when MIDI Solo turns off");
    }

    // Editor integration: Settings toggle "Voice View follows MIDI+CTRL"
    // switches to the matching voice on MIDI input and external parameter
    // changes, and stays put when switched off.
    {
        auto proc = std::make_unique<SchlagAudioProcessor>();
        proc->setPlayConfigDetails (0, 2, kSampleRate, kBlockSize);
        proc->prepareToPlay (kSampleRate, kBlockSize);
        SchlagEditorComponent editor (proc->getAPVTS(), 0, proc.get());
        editor.setSize (editor.getWidth(), editor.getHeight());

        auto* followButton = findComponentIf<polyui::MacroSixPushButton> (
            editor, [] (polyui::MacroSixPushButton* b)
            { return b->getButtonText() == "Voice View follows MIDI+CTRL"; });
        check (followButton != nullptr, "Settings voice-view follow button present");
        check (! editor.isVoiceViewFollowing(),
               "voice-view follow defaults to off");

        if (followButton != nullptr && followButton->onClick != nullptr)
            followButton->onClick();
        check (editor.isVoiceViewFollowing() && followButton != nullptr
               && followButton->getToggleState(),
               "clicking the follow button enables voice-view follow");

        editor.setVoice (0);
        editor.setPage (4);
        juce::AudioBuffer<float> buffer (2, kBlockSize);
        juce::MidiBuffer midi;
        midi.addEvent (juce::MidiMessage::noteOn (3, 60, (juce::uint8) 100), 0);
        buffer.clear();
        proc->processBlock (buffer, midi);
        editor.pollInputFollow();
        check (editor.getCurrentPage() == 0 && editor.getCurrentVoice() == 1,
               "MIDI input follows to the matching voice view");

        editor.pollInputFollow();
        if (auto* param = proc->getAPVTS().getParameter ("p53"))
            param->setValueNotifyingHost (param->convertTo0to1 (64.0f));
        editor.pollInputFollow();
        check (editor.getCurrentVoice() == 2,
               "external controller parameter change follows to its voice");

        if (followButton != nullptr && followButton->onClick != nullptr)
            followButton->onClick();
        check (! editor.isVoiceViewFollowing(),
               "clicking the follow button again disables it");
        midi.clear();
        midi.addEvent (juce::MidiMessage::noteOn (6, 60, (juce::uint8) 100), 0);
        buffer.clear();
        proc->processBlock (buffer, midi);
        editor.pollInputFollow();
        check (editor.getCurrentVoice() == 2,
               "disabled follow ignores incoming MIDI input");
    }

    std::cout << "midiinput: " << (failures == 0 ? "OK" : "FAILED") << "\n";
    return failures == 0 ? 0 : 2;
}

// ---------------------------------------------------------------------------
// Morph preview in the voice page: controls display morphed values while
// a morph amount is > 0, without changing any APVTS base value.
int runMorphDisplayTest()
{
    int failures = 0;
    auto check = [&failures] (bool ok, const char* what)
    {
        std::cout << "morphdisplay: " << (ok ? "ok   " : "FAIL ") << what << "\n";
        if (! ok)
            ++failures;
    };

    const auto tempFolder = juce::File::getSpecialLocation (juce::File::tempDirectory)
                                .getChildFile ("schlag_morph_display_test");
    tempFolder.deleteRecursively();
    schlag::PresetManager pm (tempFolder);

    auto processor = std::make_unique<SchlagAudioProcessor>();
    auto& st = processor->getAPVTS();
    pm.loadPreset (0, st); // Init Kit base

    auto setChoice = [&st] (const char* id, int index)
    {
        if (auto* c = dynamic_cast<juce::AudioParameterChoice*> (st.getParameter (id)))
            c->setValueNotifyingHost (c->convertTo0to1 ((float) index));
    };
    auto setInt = [&st] (const char* id, int value)
    {
        if (auto* p = st.getParameter (id))
            p->setValueNotifyingHost (p->convertTo0to1 ((float) value));
    };
    auto rawOf = [&st] (const char* id) -> float
    {
        auto* raw = st.getRawParameterValue (id);
        return raw != nullptr ? raw->load() : std::numeric_limits<float>::quiet_NaN();
    };
    auto findDef = [] (int index) -> const MockParamDef*
    {
        for (const auto& d : mockParams())
            if (d.index == index)
                return &d;
        return nullptr;
    };

    // Morph setup: Kit B = first kit; Master = 0 and only voiceMorph1
    // (Drum 1) = 100 %. The RANDOM voice switches are all OFF and must not
    // affect the morph preview (they only filter the dice).
    setChoice ("morphKitB", 1);
    for (int i = 1; i <= 6; ++i)
    {
        setChoice (("morphVoice" + juce::String (i)).toRawUTF8(), 0);
        setInt (("voiceMorph" + juce::String (i)).toRawUTF8(), i == 1 ? 100 : 0);
    }
    setInt ("morph", 0);

    SchlagEditorComponent component (st, 0, processor.get());
    component.setSize (component.getWidth(), component.getHeight());
    component.setVoice (0);
    component.refreshMorphPreview();

    auto findKnob = [&] (const juce::String& paramId) -> polyui::MacroSixKnob*
    {
        return findComponentIf<polyui::MacroSixKnob> (
            component, [&paramId] (polyui::MacroSixKnob* knob)
                       { return knob->getParameterId() == paramId; });
    };
    auto sliderValueOf = [] (juce::Component* comp) -> double
    {
        if (comp == nullptr)
            return std::numeric_limits<double>::quiet_NaN();
        auto* slider = findComponentIf<juce::Slider> (*comp, [] (juce::Slider*) { return true; });
        return slider != nullptr ? slider->getValue()
                                 : std::numeric_limits<double>::quiet_NaN();
    };
    auto findLabeled = [&] (const juce::String& paramId) -> LabeledToggle*
    {
        return findComponentIf<LabeledToggle> (
            component, [&paramId] (LabeledToggle* lt)
                       { return lt->getParameterId() == paramId; });
    };
    auto findChoice = [&] (const juce::String& paramId) -> polyui::MacroSixChoice*
    {
        return findComponentIf<polyui::MacroSixChoice> (
            component, [&paramId] (polyui::MacroSixChoice* choice)
            {
                auto* box = dynamic_cast<polyui::ModelComboBox*> (&choice->comboBox());
                return box != nullptr && box->parameterId == paramId;
            });
    };

    // 1) Drum 1 Decay (p50): morphed display, APVTS base untouched.
    {
        auto* fmWave = findChoice ("p20");
        check (fmWave != nullptr
                   && fmWave->previousStepButton().isVisible()
                   && fmWave->nextStepButton().isVisible(),
               "FM Wave has < / > step buttons");
        auto* oscWave = findChoice ("p1");
        auto* combo = oscWave != nullptr
                          ? dynamic_cast<juce::ComboBox*> (&oscWave->comboBox())
                          : nullptr;
        check (combo != nullptr
                   && combo->getItemText (schlag::SampleLibrary::kStockWaves) == "cut",
               "Osc Wave dropdown shows the sample name without slot/order prefix");
        const int sampleCount = schlag::SampleLibrary::instance().count();
        check (combo != nullptr && sampleCount > 0
                   && combo->isItemEnabled (combo->getItemId (
                          schlag::SampleLibrary::kStockWaves + sampleCount - 1))
                   && ! combo->isItemEnabled (combo->getItemId (
                          schlag::SampleLibrary::kStockWaves + sampleCount)),
               "Osc Wave keyboard/wheel skips empty sample slots");
        if (combo != nullptr && sampleCount > 0)
        {
            const int lastSampleIndex = schlag::SampleLibrary::kStockWaves + sampleCount - 1;
            combo->setSelectedItemIndex (0, juce::dontSendNotification);
            const bool upHandled = combo->keyPressed (juce::KeyPress (juce::KeyPress::upKey));
            check (upHandled && combo->getSelectedItemIndex() == lastSampleIndex,
                   "Osc Wave arrow up wraps to the last real sample");
            check ((int) std::lround (rawOf ("p1")) == lastSampleIndex,
                   "Osc Wave keyboard change updates the parameter");
            const bool downHandled = combo->keyPressed (juce::KeyPress (juce::KeyPress::downKey));
            check (downHandled && combo->getSelectedItemIndex() == 0
                       && (int) std::lround (rawOf ("p1")) == 0,
                   "Osc Wave arrow down wraps from the last sample to the first wave");
            check (! combo->keyPressed (juce::KeyPress (juce::KeyPress::spaceKey)),
                   "Osc Wave dropdown does not consume Space (reaches the DAW)");
        }
    }
    {
        polyui::PresetComboBox standalone;
        int changes = 0;
        standalone.onChange = [&changes] { ++changes; };
        standalone.addItem ("A", 1);
        standalone.addItem ("B", 2);
        standalone.addItem ("C", 3);
        standalone.setSelectedId (1, juce::dontSendNotification);
        const bool downOk = standalone.keyPressed (juce::KeyPress (juce::KeyPress::downKey));
        const int afterDown = standalone.getSelectedId();
        const bool upOk = standalone.keyPressed (juce::KeyPress (juce::KeyPress::upKey));
        const int afterUp = standalone.getSelectedId();
        check (downOk && upOk && afterDown == 2 && afterUp == 1 && changes == 2,
               "shared PresetComboBox arrow keys step and notify onChange");
        const bool wrapOk = standalone.keyPressed (juce::KeyPress (juce::KeyPress::upKey));
        check (wrapOk && standalone.getSelectedId() == 3 && changes == 3,
               "shared PresetComboBox arrow keys wrap around");
        const bool spaceHandled = standalone.keyPressed (
            juce::KeyPress (juce::KeyPress::spaceKey));
        check (! spaceHandled,
               "shared PresetComboBox does not consume Space (reaches the DAW)");
    }
    // The keyboard step test above edits Osc Wave while the morph preview is
    // active; manual edits commit the morph to Kit A by design. Restore the
    // Init Kit and morph setup before checking the morphed displays below.
    pm.loadPreset (0, st);
    setChoice ("morphKitB", 1);
    for (int i = 1; i <= 6; ++i)
    {
        setChoice (("morphVoice" + juce::String (i)).toRawUTF8(), 0);
        setInt (("voiceMorph" + juce::String (i)).toRawUTF8(), i == 1 ? 100 : 0);
    }
    setInt ("morph", 0);
    component.refreshMorphPreview();

    const uint8_t* kitB = schlag::embeddedPresetKitData (1);
    const int base50 = (int) std::lround ((double) rawOf ("p50"));
    const int expected50 = schlag::morphedEngineValue (base50, *findDef (50), kitB, 100, 0x01);
    {
        auto* knob = findKnob ("p50");
        const double displayed = sliderValueOf (knob);
        std::cout << "morphdisplay: p50 (Drum 1 Decay) base=" << base50
                  << " displayed=" << displayed << " expected=" << expected50
                  << " apvts=" << rawOf ("p50") << "\n";
        check (knob != nullptr, "p50 knob found on Drum 1 page");
        check (base50 == 21 && expected50 != base50, "p50 base 21, morph target differs");
        check (std::abs (displayed - (double) expected50) < 0.01,
               "p50 knob shows the morphed value");
        check (std::abs (rawOf ("p50") - (float) base50) < 0.01f,
               "p50 APVTS base value unchanged");
    }

    // 2) Snare Decay (p56): voice 3 not selected -> base value stays visible.
    component.setVoice (3);
    component.refreshMorphPreview();
    {
        auto* knob = findKnob ("p56");
        const double displayed = sliderValueOf (knob);
        const int base56 = (int) std::lround ((double) rawOf ("p56"));
        std::cout << "morphdisplay: p56 (Snare Decay) base=" << base56
                  << " displayed=" << displayed << "\n";
        check (knob != nullptr, "p56 knob found on Snare page");
        check (std::abs (displayed - (double) base56) < 0.01,
               "p56 keeps base value (voice 3 not selected for morph)");
        check (std::abs (rawOf ("p56") - (float) base56) < 0.01f,
               "p56 APVTS base value unchanged");
    }

    // 3) Back on Drum 1: voiceMorph1=0 shows the base value again.
    component.setVoice (0);
    setInt ("voiceMorph1", 0);
    component.refreshMorphPreview();
    {
        const double displayed = sliderValueOf (findKnob ("p50"));
        std::cout << "morphdisplay: voiceMorph1=0 p50 displayed=" << displayed << "\n";
        check (std::abs (displayed - (double) base50) < 0.01,
               "voiceMorph1=0 restores p50 base display (21)");
    }
    setInt ("voiceMorph1", 100);
    component.refreshMorphPreview();

    // 4) Choice control (p203 Drum 1 Click Wave, 14 choices: base 0 -> 5).
    {
        auto* choice = findChoice ("p203");
        auto* combo = choice != nullptr
                          ? dynamic_cast<juce::ComboBox*> (&choice->comboBox())
                          : nullptr;
        const int base203 = (int) std::lround ((double) rawOf ("p203"));
        const int expected203 = schlag::morphedEngineValue (base203, *findDef (203), kitB, 100, 0x01);
        // Sorted combo items keep the parameter index as item ID (index + 1).
        const int displayed = combo != nullptr ? combo->getSelectedId() - 1 : -999;
        std::cout << "morphdisplay: p203 choice base=" << base203
                  << " displayedParam=" << displayed << " expected=" << expected203 << "\n";
        check (combo != nullptr && combo->getNumItems() == 14,
               "p203 MacroSixChoice found on Drum 1 page");
        check (combo != nullptr
               && combo->getItemText (0).compareIgnoreCase (combo->getItemText (13)) < 0,
               "p203 choice items are sorted alphabetically");
        check (expected203 != base203 && displayed == expected203,
               "p203 combo shows the morphed choice index");
        check (std::abs (rawOf ("p203") - (float) base203) < 0.01f,
               "p203 APVTS base value unchanged");

        setInt ("voiceMorph1", 0);
        component.refreshMorphPreview();
        const int backParam = combo != nullptr ? combo->getSelectedId() - 1 : -999;
        std::cout << "morphdisplay: voiceMorph1=0 p203 displayedParam=" << backParam << "\n";
        check (backParam == base203, "voiceMorph1=0 restores p203 base choice");
        setInt ("voiceMorph1", 100);
        component.refreshMorphPreview();
    }

    // 5) LabeledToggle (2-choice): p137 Velo>Vol (base 0 -> 1) overlay override.
    {
        auto* labeled = findLabeled ("p137");
        const int base137 = (int) std::lround ((double) rawOf ("p137"));
        const int expected137 = schlag::morphedEngineValue (base137, *findDef (137), kitB, 100, 0x01);
        const int display = labeled != nullptr ? labeled->getDisplayIndex() : -999;
        std::cout << "morphdisplay: p137 labeled toggle base=" << base137
                  << " displayIndex=" << display << " expected=" << expected137 << "\n";
        check (labeled != nullptr, "p137 LabeledToggle found on Drum 1 page");
        check (expected137 != base137 && display == expected137,
               "p137 LabeledToggle overlay shows the morphed choice");
        check (std::abs (rawOf ("p137") - (float) base137) < 0.01f,
               "p137 APVTS base value unchanged");

        setInt ("voiceMorph1", 0);
        component.refreshMorphPreview();
        const int backDisplay = labeled != nullptr ? labeled->getDisplayIndex() : -999;
        std::cout << "morphdisplay: voiceMorph1=0 p137 displayIndex=" << backDisplay << "\n";
        check (backDisplay == -1, "voiceMorph1=0 clears the LabeledToggle override");
    }

    // 6) Morph page: Master moves all voiceMorph amounts together; the RANDOM
    // card's voice switches are independent OFF/ON toggles; target buttons
    // above the voice knobs are gone.
    {
        auto* morphPage = findComponentIf<MorphPage> (
            component, [] (MorphPage*) { return true; });
        check (morphPage != nullptr, "Morph page found");
        if (morphPage != nullptr)
        {
            auto findMorphKnob = [&] (const juce::String& id) -> polyui::MacroSixKnob*
            {
                return findComponentIf<polyui::MacroSixKnob> (
                    *morphPage, [&id] (polyui::MacroSixKnob* k)
                               { return k->getParameterId() == id; });
            };
            auto* master = findMorphKnob ("morph");
            auto* voice1 = findMorphKnob ("voiceMorph1");
            auto* voice6 = findMorphKnob ("voiceMorph6");
            check (master != nullptr && voice1 != nullptr && voice6 != nullptr,
                   "Master and voice morph knobs present");
            if (master != nullptr && voice1 != nullptr)
                check (master->getX() < voice1->getX(),
                       "Master knob sits left of the voice knobs");

            auto* save = findComponentIf<polyui::MacroSixPushButton> (
                *morphPage, [] (polyui::MacroSixPushButton* b)
                            { return b->getButtonText().equalsIgnoreCase ("Save Morph to Kit A"); });
            check (save != nullptr, "Save Morph to Kit A button present");
            if (save != nullptr && master != nullptr)
                check (save->getY() > master->getY(),
                       "Save Morph to Kit A sits below Master");

            auto* targetButton = findComponentIf<polyui::MacroSixPushButton> (
                *morphPage, [] (polyui::MacroSixPushButton* b)
                            { return b->getButtonText() == "PRESET"
                                     || b->getButtonText() == "KIT B"; });
            check (targetButton == nullptr,
                   "voice morph target buttons KIT B/PRESET are removed");

            for (int i = 1; i <= 6; ++i)
                setInt (("voiceMorph" + juce::String (i)).toRawUTF8(), 0);
            if (master != nullptr && master->onUserValueChange != nullptr)
                master->onUserValueChange (0.0, 42.0);
            bool all42 = true;
            for (int i = 1; i <= 6; ++i)
                if (std::abs (rawOf (("voiceMorph" + juce::String (i)).toRawUTF8()) - 42.0f) > 0.01f)
                    all42 = false;
            check (all42, "Master knob moves all voiceMorph knobs together (42)");

            setInt ("voiceMorph2", 7);
            if (master != nullptr && master->onUserValueChange != nullptr)
                master->onUserValueChange (42.0, 55.0);
            bool all55 = true;
            for (int i = 1; i <= 6; ++i)
                if (std::abs (rawOf (("voiceMorph" + juce::String (i)).toRawUTF8()) - 55.0f) > 0.01f)
                    all55 = false;
            check (all55, "Master knob overrides individual voice deviations (55)");

            for (int i = 1; i <= 6; ++i)
                setChoice (("morphVoice" + juce::String (i)).toRawUTF8(), 1);
            auto* dr2 = findComponentIf<polyui::MacroSixPushButton> (
                *morphPage, [] (polyui::MacroSixPushButton* b)
                            { return b->getButtonText() == "DR2"; });
            check (dr2 != nullptr, "RANDOM DR2 selection button present");
            if (dr2 != nullptr && dr2->onClick != nullptr)
            {
                dr2->onClick();
                bool onlyDr2Off = rawOf ("morphVoice2") < 0.5f;
                for (int i = 1; i <= 6; ++i)
                    if (i != 2 && rawOf (("morphVoice" + juce::String (i)).toRawUTF8()) < 0.5f)
                        onlyDr2Off = false;
                check (onlyDr2Off, "RANDOM DR2 click toggles only DR2 OFF");
                dr2->onClick();
                check (rawOf ("morphVoice2") > 0.5f,
                       "RANDOM DR2 second click toggles DR2 back ON");
            }

            // Click-and-drag paints the same target state across the row:
            // starting on an OFF button turns crossed buttons ON, starting on
            // an ON button turns them OFF.
            auto* dr1 = findComponentIf<polyui::MacroSixPushButton> (
                *morphPage, [] (polyui::MacroSixPushButton* b)
                            { return b->getButtonText() == "DR1"; });
            auto* dr3 = findComponentIf<polyui::MacroSixPushButton> (
                *morphPage, [] (polyui::MacroSixPushButton* b)
                            { return b->getButtonText() == "DR3"; });
            check (dr1 != nullptr && dr2 != nullptr && dr3 != nullptr,
                   "RANDOM DR1..DR3 buttons present for drag paint");
            if (dr1 != nullptr && dr2 != nullptr && dr3 != nullptr)
            {
                const auto source = juce::Desktop::getInstance().getMainMouseSource();
                const auto now = juce::Time::getCurrentTime();
                auto localToDr1 = [&] (juce::Component* target)
                {
                    return target->getBounds().toFloat().getCentre()
                           - dr1->getPosition().toFloat();
                };
                auto makeEvent = [&] (juce::Point<float> pos)
                {
                    return juce::MouseEvent (source, pos, juce::ModifierKeys(),
                                             0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
                                             dr1, dr1, now, pos, now, 1, false);
                };

                auto* dr1Comp = static_cast<juce::Component*> (dr1);
                auto* dr2Comp = static_cast<juce::Component*> (dr2);
                auto* dr3Comp = static_cast<juce::Component*> (dr3);
                for (int i = 1; i <= 6; ++i)
                    setChoice (("morphVoice" + juce::String (i)).toRawUTF8(), 0);
                dr1Comp->mouseDown (makeEvent (dr1->getLocalBounds().toFloat().getCentre()));
                dr1Comp->mouseDrag (makeEvent (localToDr1 (dr2Comp)));
                dr1Comp->mouseDrag (makeEvent (localToDr1 (dr3Comp)));
                dr1Comp->mouseUp (makeEvent (localToDr1 (dr3Comp)));
                bool paintOnOk = rawOf ("morphVoice1") > 0.5f
                                 && rawOf ("morphVoice2") > 0.5f
                                 && rawOf ("morphVoice3") > 0.5f
                                 && rawOf ("morphVoice4") < 0.5f
                                 && rawOf ("morphVoice5") < 0.5f
                                 && rawOf ("morphVoice6") < 0.5f;
                check (paintOnOk, "RANDOM drag from OFF paints DR1..DR3 ON");

                for (int i = 1; i <= 6; ++i)
                    setChoice (("morphVoice" + juce::String (i)).toRawUTF8(), 1);
                dr1Comp->mouseDown (makeEvent (dr1->getLocalBounds().toFloat().getCentre()));
                dr1Comp->mouseDrag (makeEvent (localToDr1 (dr2Comp)));
                dr1Comp->mouseDrag (makeEvent (localToDr1 (dr3Comp)));
                dr1Comp->mouseUp (makeEvent (localToDr1 (dr3Comp)));
                bool paintOffOk = rawOf ("morphVoice1") < 0.5f
                                  && rawOf ("morphVoice2") < 0.5f
                                  && rawOf ("morphVoice3") < 0.5f
                                  && rawOf ("morphVoice4") > 0.5f
                                  && rawOf ("morphVoice5") > 0.5f
                                  && rawOf ("morphVoice6") > 0.5f;
                check (paintOffOk, "RANDOM drag from ON paints DR1..DR3 OFF");
            }
        }
    }

    // ---- keyboard operation on the preset menu (shared combo + browser)
    {
        auto* presetCombo = findComponentIf<polyui::PresetComboBox> (
            component, [] (polyui::PresetComboBox*) { return true; });
        check (presetCombo != nullptr, "preset combo found for keyboard test");
        if (presetCombo != nullptr && presetCombo->getNumItems() > 1)
        {
            const int beforeId = presetCombo->getSelectedId();
            const bool downHandled = presetCombo->keyPressed (
                juce::KeyPress (juce::KeyPress::downKey));
            check (downHandled && presetCombo->getSelectedId() != beforeId,
                   "preset dropdown arrow keys step to the next preset");
            const int steppedId = presetCombo->getSelectedId();
            const bool upHandled = presetCombo->keyPressed (
                juce::KeyPress (juce::KeyPress::upKey));
            check (upHandled && presetCombo->getSelectedId() == beforeId
                       && steppedId != beforeId,
                   "preset dropdown up arrow returns to the previous preset");
        }
        if (presetCombo != nullptr && presetCombo->onShowPopup != nullptr)
        {
            presetCombo->onShowPopup();
            auto* browser = findComponentIf<polyui::BrowserPopup> (
                component, [] (polyui::BrowserPopup*) { return true; });
            check (browser != nullptr && browser->isVisible()
                       && browser->keyPressed (juce::KeyPress (juce::KeyPress::downKey))
                       && browser->keyPressed (juce::KeyPress (juce::KeyPress::upKey)),
                   "open preset browser handles arrow keys");
            if (browser != nullptr)
                browser->close();
        }
    }

    tempFolder.deleteRecursively();
    std::cout << "morphdisplay: " << (failures == 0 ? "OK" : "FAILED") << "\n";
    return failures == 0 ? 0 : 2;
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
    else if (scenario == "processor-fx-sends")
    {
        auto setP = [&processor] (const char* id, int value)
        {
            if (auto* p = processor->getAPVTS().getParameter (id))
                p->setValueNotifyingHost (p->convertTo0to1 ((float) value));
        };
        if (auto* p = processor->getAPVTS().getParameter ("fxOn"))
            p->setValueNotifyingHost (1.0f);
        setP ("sendDelay1", 127);
        setP ("sendDelay3", 127);
        setP ("sendVerb1", 127);
        setP ("sendRing2", 127);
        setP ("fxDelayTime", 127);
        setP ("fxDelayRange", 127);
        setP ("fxDelayFeedback", 127);
        setP ("fxDelayReturn", 127);
        setP ("fxVerbReturn", 127);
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
// Audio safety: deterministic extreme-parameter stress matrix mirroring the
// KLANG audio-safety gate. Limits come from tools/audio-safety-limits.json via
// the generated AudioSafetyLimits.h header.
// Usage: SCHLAGRender --check-audio-safety [quick]
// ---------------------------------------------------------------------------
struct AudioSafetyMetrics
{
    juce::String label;
    double peak = 0.0;
    double maxRms100 = 0.0;
    double maxDc = 0.0;
    double firstChunkDc = 0.0;
    double maxSlew = 0.0;
    double subRms = 0.0;
    double ultraRms = 0.0;
    double tailRms = 0.0;
    long nonFinite = 0;
    long samples = 0;
};

AudioSafetyMetrics analyzeAudioSafetyBuffer (const juce::AudioBuffer<float>& buf, double sr)
{
    AudioSafetyMetrics m;
    const int n = buf.getNumSamples();
    const int chans = buf.getNumChannels();
    constexpr double kPi = 3.14159265358979323846;
    const int win = juce::jmax (1, (int) std::llround (sr * 0.1));
    const double ultraCut = juce::jmin (20000.0, sr * 0.45);
    const double aSub = 1.0 - std::exp (-2.0 * kPi * 20.0 / juce::jmax (1.0, sr));
    const double aUltra = 1.0 - std::exp (-2.0 * kPi * ultraCut / juce::jmax (1.0, sr));
    double subSq = 0.0, ultraSq = 0.0;
    long subCount = 0, ultraCount = 0;

    for (int ch = 0; ch < chans; ++ch)
    {
        const float* x = buf.getReadPointer (ch);
        double prev = 0.0;
        double subState = 0.0;
        double ultraLp = 0.0;

        for (int i = 0; i < n; ++i)
        {
            const double raw = (double) x[i];
            if (! std::isfinite (raw))
            {
                ++m.nonFinite;
                continue;
            }
            ++m.samples;
            const double a = std::abs (raw);
            m.peak = juce::jmax (m.peak, a);
            if (i > 0)
                m.maxSlew = juce::jmax (m.maxSlew, std::abs (raw - prev));
            prev = raw;

            subState += aSub * (raw - subState);
            ultraLp += aUltra * (raw - ultraLp);
            const double high = raw - ultraLp;
            if (i >= win)
            {
                subSq += subState * subState;
                ++subCount;
                ultraSq += high * high;
                ++ultraCount;
            }
        }

        int chunk = 0;
        for (int start = 0; start + win <= n; start += win, ++chunk)
        {
            double sumSq = 0.0, sum = 0.0;
            int count = 0;
            for (int i = start; i < start + win; ++i)
            {
                const double raw = (double) x[i];
                if (! std::isfinite (raw))
                    continue;
                sumSq += raw * raw;
                sum += raw;
                ++count;
            }
            if (count > 0)
            {
                m.maxRms100 = juce::jmax (m.maxRms100, std::sqrt (sumSq / (double) count));
                const double dc = std::abs (sum / (double) count);
                if (chunk == 0)
                    m.firstChunkDc = juce::jmax (m.firstChunkDc, dc);
                else
                    m.maxDc = juce::jmax (m.maxDc, dc);
            }
        }

        double tailSq = 0.0;
        int tailCount = 0;
        const int tailStart = juce::jmax (0, n - win);
        for (int i = tailStart; i < n; ++i)
        {
            const double raw = (double) x[i];
            if (! std::isfinite (raw))
                continue;
            tailSq += raw * raw;
            ++tailCount;
        }
        if (tailCount > 0)
            m.tailRms = juce::jmax (m.tailRms, std::sqrt (tailSq / (double) tailCount));
    }

    m.subRms = subCount > 0 ? std::sqrt (subSq / (double) subCount) : 0.0;
    m.ultraRms = ultraCount > 0 ? std::sqrt (ultraSq / (double) ultraCount) : 0.0;
    return m;
}

int runAudioSafetyTest (bool quickMode)
{
    using namespace schlag_safety;

    auto setN = [] (SchlagAudioProcessor& p, const juce::String& id, float v)
    {
        if (auto* param = p.getAPVTS().getParameter (id))
            param->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, v));
    };

    static const char* kFxIds[] = {
        "fxDelayType", "fxDelaySync", "fxDelayTime", "fxDelayRange", "fxDelayTone",
        "fxDelayFeedback", "fxDelayReturn", "fxVerbSize", "fxVerbDecay",
        "fxVerbTone", "fxVerbVariation", "fxVerbReturn", "fxRingWave",
        "fxRingFreq", "fxRingReturn", "fxRingLfoRate", "fxRingLfoDepth",
        "fxRingLfoWave", "fxRingLfoSync", "fxDriveType", "fxDriveAmount",
        "fxDriveColor", "fxDriveTone", "fxDriveLevel", "fxDriveMix",
        "fxCompRatio", "fxCompAttack", "fxCompRelease", "fxCompThresh",
        "fxCompGain", "fxCompMix", "fxFilter", "fxFilterReso"
    };
    const char* busIds[3] = { "sendDelay", "sendRing", "sendVerb" };

    auto setFxGroup = [&] (SchlagAudioProcessor& p, float fxValue, float sendValue)
    {
        for (const char* id : kFxIds)
            setN (p, id, fxValue);
        for (int bus = 0; bus < 3; ++bus)
            for (int voice = 0; voice < 6; ++voice)
                setN (p, juce::String (busIds[bus]) + juce::String (voice + 1), sendValue);
        setN (p, "fxOn", fxValue > 0.5f ? 1.0f : 0.0f);
    };

    auto configureExtremeAll = [&] (SchlagAudioProcessor& p, bool fxHot,
                                    bool filterLow, bool sampleRateMin)
    {
        // Put every engine parameter at its legal maximum. The hidden legacy
        // LXR FX parameters (p234..p245) are not exposed by the SCHLAG FX page
        // (which uses the ENTROPIA MOD FX); keep them at their neutral default
        // so they do not switch the unused classic FX bus on.
        for (const auto& def : mockParams())
            if (def.index < 234 || def.index > 245)
                setN (p, "p" + juce::String (def.index), 1.0f);
        setN (p, "morph", 0.0f);
        setN (p, "masterVolume", 1.0f);
        setN (p, "masterTune", sampleRateMin ? 0.0f : 1.0f);
        if (filterLow)
            for (int idx : { 37, 38, 39, 40, 41, 42 })
                setN (p, "p" + juce::String (idx), 0.0f);
        if (sampleRateMin)
            setN (p, "p114", 0.0f);
        setFxGroup (p, fxHot ? 1.0f : 0.0f, fxHot ? 1.0f : 0.0f);
    };

    auto sweepParameters = [&] (SchlagAudioProcessor& p, double t, bool fxSweep)
    {
        constexpr double twoPi = 6.283185307179586;
        const float u1 = (float) (0.5 + 0.5 * std::sin (twoPi * 0.37 * t));
        const float u2 = (float) (0.5 + 0.5 * std::sin (twoPi * 0.91 * t + 1.3));
        for (const auto& def : mockParams())
        {
            if (def.index >= 234 && def.index <= 245)
                continue;
            float v = ((def.index % 2) == 0) ? u1 : u2;
            if (def.index == 114)
                v = std::sin (twoPi * 0.5 * t) >= 0.0 ? 1.0f : 0.0f;
            setN (p, "p" + juce::String (def.index), v);
        }
        setN (p, "morph", 0.0f);
        setN (p, "masterVolume", 0.75f + 0.25f * u1);
        setN (p, "masterTune", u2);
        if (fxSweep)
        {
            for (const char* id : kFxIds)
                setN (p, id, u1);
            for (int bus = 0; bus < 3; ++bus)
                for (int voice = 0; voice < 6; ++voice)
                    setN (p, juce::String (busIds[bus]) + juce::String (voice + 1), u2);
            setN (p, "fxOn", 1.0f);
        }
        else
            setN (p, "fxOn", 0.0f);
    };

    auto runCase = [&] (const juce::String& label, double sr, int blockSize,
                        double seconds, bool idle, int retriggerBlocks,
                        const std::function<void (SchlagAudioProcessor&)>& setup,
                        const std::function<void (SchlagAudioProcessor&, double)>& update)
        -> AudioSafetyMetrics
    {
        auto processor = std::make_unique<SchlagAudioProcessor>();
        setup (*processor);
        processor->setPlayConfigDetails (0, 2, sr, blockSize);
        processor->prepareToPlay (sr, blockSize);

        const int blocks = (int) std::ceil (seconds * sr / (double) blockSize);
        juce::AudioBuffer<float> full (2, blocks * blockSize);
        juce::AudioBuffer<float> buffer (2, blockSize);
        juce::MidiBuffer midi;

        if (! idle)
            for (int v = 0; v < 7; ++v)
                processor->triggerVoice (v, 127);

        for (int b = 0; b < blocks; ++b)
        {
            const double t = (double) b * (double) blockSize / sr;
            if (update)
                update (*processor, t);
            if (! idle && retriggerBlocks > 0 && b > 0 && (b % retriggerBlocks) == 0)
                for (int v = 0; v < 7; ++v)
                    processor->triggerVoice (v, 127);

            buffer.clear();
            midi.clear();
            processor->processBlock (buffer, midi);
            for (int ch = 0; ch < 2; ++ch)
                full.copyFrom (ch, b * blockSize, buffer, ch, 0, blockSize);
        }

        auto m = analyzeAudioSafetyBuffer (full, sr);
        m.label = label;
        return m;
    };

    struct Result
    {
        AudioSafetyMetrics metrics;
        bool idle = false;
        bool sustained = false;
    };

    std::vector<Result> results;
    auto add = [&] (const juce::String& label, double sr, int blockSize,
                    double seconds, bool idle, int retriggerBlocks, bool sustained,
                    const std::function<void (SchlagAudioProcessor&)>& setup,
                    const std::function<void (SchlagAudioProcessor&, double)>& update = {})
    {
        results.push_back ({ runCase (label, sr, blockSize, seconds, idle,
                                      retriggerBlocks, setup, update),
                             idle, sustained });
    };

    // A: all engine parameters at legal maximum, FX off.
    add ("A all-max voice path (48k)", 48000.0, 512, 0.6, false, 16, false,
         [&] (SchlagAudioProcessor& p) { configureExtremeAll (p, false, false, false); });
    // B: low filter cutoff + max resonance/drive + hot FX sends/returns.
    add ("B extreme low filter + hot FX (48k)", 48000.0, 512, 1.0, false, 12, false,
         [&] (SchlagAudioProcessor& p) { configureExtremeAll (p, true, true, false); });
    // C: long hot-FX stress with repeated triggers (sustained output check).
    add ("C hot FX long tail (48k)", 48000.0, 512, 1.5, false, 8, true,
         [&] (SchlagAudioProcessor& p) { configureExtremeAll (p, true, false, false); });
    // D: master sample-rate parameter at its minimum legal value.
    add ("D p114 minimum + hot FX (48k)", 48000.0, 512, 0.8, false, 12, false,
         [&] (SchlagAudioProcessor& p) { configureExtremeAll (p, true, true, true); });

    if (! quickMode)
    {
        for (double sr : { 44100.0, 96000.0 })
        {
            const juce::String label = "E sr=" + juce::String ((int) sr) + " all-max + hot FX";
            add (label, sr, 512, 0.6, false, 12, false,
                 [&] (SchlagAudioProcessor& p) { configureExtremeAll (p, true, true, false); });
        }
        for (int bs : { 64, 1024 })
        {
            const juce::String label = "F block=" + juce::String (bs) + " all-max + hot FX";
            add (label, 48000.0, bs, 0.5, false, 8, false,
                 [&] (SchlagAudioProcessor& p) { configureExtremeAll (p, true, true, false); });
        }
        add ("G sweep voices/filter", 48000.0, 512, 2.0, false, 4, false,
             [] (SchlagAudioProcessor& p) { juce::ignoreUnused (p); },
             [&] (SchlagAudioProcessor& p, double t) { sweepParameters (p, t, false); });
        add ("H sweep voices/FX/sends", 48000.0, 512, 2.0, false, 4, false,
             [] (SchlagAudioProcessor& p) { juce::ignoreUnused (p); },
             [&] (SchlagAudioProcessor& p, double t) { sweepParameters (p, t, true); });
    }
    else
    {
        add ("G sweep voices/FX (quick)", 48000.0, 512, 1.0, false, 4, false,
             [] (SchlagAudioProcessor& p) { juce::ignoreUnused (p); },
             [&] (SchlagAudioProcessor& p, double t) { sweepParameters (p, t, true); });
    }

    // I: idle processor with hot FX must stay silent.
    add ("I idle hot FX (48k)", 48000.0, 512, 0.5, true, 0, false,
         [&] (SchlagAudioProcessor& p) { configureExtremeAll (p, true, true, false); });

    int violations = 0;
    int printed = 0;
    double worstPeak = 0.0, worstRms = 0.0, worstDc = 0.0, worstSlew = 0.0;
    double worstSub = 0.0, worstUltra = 0.0, worstTail = 0.0, worstFirstDc = 0.0;
    long totalNonFinite = 0;

    for (const auto& r : results)
    {
        const auto& m = r.metrics;
        std::vector<juce::String> bad;
        if (m.nonFinite > 0)
            bad.push_back ("nonFinite=" + juce::String (m.nonFinite));
        if (r.idle)
        {
            if (m.peak > idlePeak)
                bad.push_back ("idlePeak=" + juce::String (m.peak, 8));
        }
        else
        {
            if (m.peak > maxPeak)
                bad.push_back ("peak=" + juce::String (m.peak, 4) + " > " + juce::String (maxPeak, 2));
            if (m.maxRms100 > maxRms100)
                bad.push_back ("rms100=" + juce::String (m.maxRms100, 4) + " > " + juce::String (maxRms100, 2));
            if (m.maxDc > maxDc)
                bad.push_back ("dc=" + juce::String (m.maxDc, 4) + " > " + juce::String (maxDc, 2));
            if (m.maxSlew > maxSlew)
                bad.push_back ("slew=" + juce::String (m.maxSlew, 4) + " > " + juce::String (maxSlew, 2));
            if (m.subRms > maxSubRms)
                bad.push_back ("subRms=" + juce::String (m.subRms, 5) + " > " + juce::String (maxSubRms, 3));
            if (m.ultraRms > maxUltraRms)
                bad.push_back ("ultraRms=" + juce::String (m.ultraRms, 5) + " > " + juce::String (maxUltraRms, 3));
            if (r.sustained && m.tailRms < sustainedTailMinRms)
                bad.push_back ("tailRms=" + juce::String (m.tailRms, 5) + " < " + juce::String (sustainedTailMinRms, 3));
        }

        worstPeak = juce::jmax (worstPeak, m.peak);
        worstRms = juce::jmax (worstRms, m.maxRms100);
        worstDc = juce::jmax (worstDc, m.maxDc);
        worstSlew = juce::jmax (worstSlew, m.maxSlew);
        worstSub = juce::jmax (worstSub, m.subRms);
        worstUltra = juce::jmax (worstUltra, m.ultraRms);
        worstTail = juce::jmax (worstTail, m.tailRms);
        worstFirstDc = juce::jmax (worstFirstDc, m.firstChunkDc);
        totalNonFinite += m.nonFinite;

        std::cout << "audio-safety: " << (bad.empty() ? "ok   " : "FAIL ")
                  << m.label << " peak=" << juce::String (m.peak, 5)
                  << " rms100=" << juce::String (m.maxRms100, 5)
                  << " dc=" << juce::String (m.maxDc, 5)
                  << " slew=" << juce::String (m.maxSlew, 4)
                  << " sub=" << juce::String (m.subRms, 5)
                  << " ultra=" << juce::String (m.ultraRms, 5)
                  << " tail=" << juce::String (m.tailRms, 5)
                  << " nonFinite=" << m.nonFinite << "\n";
        if (! bad.empty())
        {
            ++violations;
            if (printed < 40)
            {
                juce::String line = "  " + m.label + ": ";
                for (size_t i = 0; i < bad.size(); ++i)
                    line += (i > 0 ? ", " : "") + bad[i];
                std::cout << line << "\n";
                ++printed;
            }
        }
    }

    std::cout << "audio-safety: cases=" << (int) results.size()
              << " quick=" << (quickMode ? "yes" : "no")
              << " worstPeak=" << juce::String (worstPeak, 5)
              << " worstRms100=" << juce::String (worstRms, 5)
              << " worstDc=" << juce::String (worstDc, 5)
              << " worstSlew=" << juce::String (worstSlew, 4)
              << " worstSub=" << juce::String (worstSub, 5)
              << " worstUltra=" << juce::String (worstUltra, 5)
              << " worstTail=" << juce::String (worstTail, 5)
              << " worstFirstChunkDc=" << juce::String (worstFirstDc, 5)
              << " nonFinite=" << totalNonFinite << "\n";

    if (violations == 0)
    {
        std::cout << "audio-safety check OK\n";
        return 0;
    }
    std::cout << "audio-safety check FAILED: " << violations << " case(s)\n";
    return 1;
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

int runImportLxr01 (const juce::String& sourcePath, const juce::String& folderKey)
{
    const juce::File source (sourcePath);
    if (! source.isDirectory())
    {
        std::cout << "import-lxr01: source folder not found: " << sourcePath << "\n";
        return 2;
    }
    auto processor = std::make_unique<SchlagAudioProcessor>();
    schlag::PresetManager manager;
    const auto beforePresets = manager.getPresets().size();
    const int beforeProjects = manager.projectCount();
    const int imported = manager.importLxr01Folder (source, folderKey, &processor->getAPVTS());
    std::cout << "import-lxr01: source=" << source.getFullPathName()
              << " destination=" << (folderKey.isEmpty() ? juce::String ("Presets") : folderKey)
              << " imported=" << imported
              << " presets=" << beforePresets << "->" << manager.getPresets().size()
              << " projects=" << beforeProjects << "->" << manager.projectCount() << "\n";
    for (int p = beforeProjects; p < manager.projectCount(); ++p)
        std::cout << "  pattern set: " << manager.projectName (p)
                  << " (" << manager.projectNonEmptyPatterns (p) << " patterns)\n";
    return 0;
}
} // namespace

// Catalyst Edition features: embedded user samples + engine sample playback,
// own morph targets, per-voice morph amounts.
static int runCatalystTest()
{
    bool ok = true;
    auto check = [&ok] (bool cond, const char* what)
    {
        if (! cond)
        {
            std::cout << "catalyst FAIL: " << what << "\n";
            ok = false;
        }
        else
        {
            std::cout << "catalyst ok: " << what << "\n";
        }
    };

    auto& library = schlag::SampleLibrary::instance();
    check (library.count() >= 25,
           "SampleLibrary has the 9 Catalyst + 16 TR-Patches embedded samples");
    {
        const auto snapshot = library.current();
        for (int i = 0; i < 25 && snapshot != nullptr
                        && i < (int) snapshot->size(); ++i)
            check (! (*snapshot)[(size_t) i].pcm.empty(),
                   "embedded sample decodes to PCM");
        const auto names = library.waveChoiceNames();
        check (names.size() == schlag::SampleLibrary::kStockWaves
                                   + schlag::SampleLibrary::kMaxSamples,
               "wave choice list has stock waves plus sample slots");
        check (names[schlag::SampleLibrary::kStockWaves] == "cut"
                   && names[schlag::SampleLibrary::kStockWaves + 1] == "unohit"
                   && names[schlag::SampleLibrary::kStockWaves + 8] == "sproing",
               "sample dropdown labels omit slot prefix and leading order number");
        check (names[schlag::SampleLibrary::kStockWaves + 9] == "TR-707 Kick"
                   && names[schlag::SampleLibrary::kStockWaves + 24] == "TR-707 Hat Open",
               "TR-Patches samples follow the Catalyst samples in the wave list");
        check (library.findIndexByName ("01-TR-707 Kick.wav") == 9
                   && library.findIndexByName ("TR-707 Hat Open") == 24,
               "TR-Patches sample references resolve by filename and display name");
        check (library.sampleDisplayName (0) == "cut",
               "sampleDisplayName returns just the sample name");
        check (library.sampleDisplayName (9) == "TR-707 Kick",
               "TR-Patches sampleDisplayName strips the order number");
        check (schlag::SampleLibrary::displayLabelForName ("12-kick") == "kick"
                   && schlag::SampleLibrary::displayLabelForName ("kick") == "kick"
                   && schlag::SampleLibrary::displayLabelForName ("00-") == "00-",
               "display label strips only a leading number plus hyphen");
        check (snapshot != nullptr && ! snapshot->empty()
                   && (*snapshot)[0].sampleRate == 44100u,
               "embedded sample keeps its source sample rate");

        // Folder/bank grouping: Catalyst (0..8), TR-Patches (9..24),
        // then user samples in Imported Samples; flat indices stay unchanged.
        check (library.folderForIndex (0) == "Catalyst"
                   && library.folderForIndex (8) == "Catalyst"
                   && library.folderForIndex (9) == "TR-Patches"
                   && library.folderForIndex (24) == "TR-Patches",
               "embedded samples map to Catalyst / TR-Patches folders");
        const auto folders = library.sampleFolders();
        bool catalystFolderOk = folders.size() >= 2
                                && folders[0].name == "Catalyst"
                                && folders[0].indices.size() == 9;
        bool trFolderOk = folders.size() >= 2
                          && folders[1].name == "TR-Patches"
                          && folders[1].indices.size() == 16;
        for (int i = 0; i < 9 && catalystFolderOk; ++i)
            catalystFolderOk = folders[0].indices[(size_t) i] == i;
        for (int i = 0; i < 16 && trFolderOk; ++i)
            trFolderOk = folders[1].indices[(size_t) i] == 9 + i;
        check (catalystFolderOk && trFolderOk,
               "sampleFolders groups the 25 embedded samples by folder in flat order");
        check (folders.size() < 3 || folders[2].name == "Imported Samples",
               "user samples are grouped under Imported Samples");
        bool noDuplicateIndices = true;
        std::vector<int> seen;
        for (const auto& folder : folders)
            for (int index : folder.indices)
                seen.push_back (index);
        std::sort (seen.begin(), seen.end());
        for (int i = 0; i < (int) seen.size(); ++i)
            if (seen[(size_t) i] != i)
                noDuplicateIndices = false;
        check (noDuplicateIndices,
               "sample folder grouping lists every flat sample index exactly once");
    }

    // Slot overflow bookkeeping (248-slot limit) using a temporary override
    // folder so the real Documents/SCHLAG/samples folder is never modified.
    {
        const auto overDir = juce::File::getSpecialLocation (
                                 juce::File::tempDirectory)
                                 .getChildFile ("schlag_sample_overflow_test");
        overDir.deleteRecursively();
        overDir.createDirectory();
        auto writeTinyWav = [] (const juce::File& file)
        {
            uint8_t h[46] = {};
            auto put16 = [&h] (int at, uint16_t v)
            {
                h[at] = (uint8_t) (v & 0xffu);
                h[at + 1] = (uint8_t) ((v >> 8) & 0xffu);
            };
            auto put32 = [&h] (int at, uint32_t v)
            {
                h[at] = (uint8_t) (v & 0xffu);
                h[at + 1] = (uint8_t) ((v >> 8) & 0xffu);
                h[at + 2] = (uint8_t) ((v >> 16) & 0xffu);
                h[at + 3] = (uint8_t) ((v >> 24) & 0xffu);
            };
            std::memcpy (h, "RIFF", 4);
            put32 (4, 38);
            std::memcpy (h + 8, "WAVE", 4);
            std::memcpy (h + 12, "fmt ", 4);
            put32 (16, 16);
            put16 (20, 1);
            put16 (22, 1);
            put32 (24, 44100);
            put32 (28, 88200);
            put16 (32, 2);
            put16 (34, 16);
            std::memcpy (h + 36, "data", 4);
            put32 (40, 2);
            put16 (44, 0);
            juce::FileOutputStream out (file);
            if (out.openedOk())
                out.write (h, sizeof (h));
        };
        const int totalUserWavs = 230;
        for (int i = 0; i < totalUserWavs; ++i)
        {
            const auto name = juce::String (i).paddedLeft ('0', 3) + "-user.wav";
            writeTinyWav (overDir.getChildFile (name));
        }

        library.setUserSamplesDirOverride (overDir);
        library.rescan();
        const int expectedSkipped = totalUserWavs
                                    - (schlag::SampleLibrary::kMaxSamples - 25);
        check (library.count() == schlag::SampleLibrary::kMaxSamples,
               "sample library stops at the 248-slot limit");
        check (library.freeSlots() == 0 && library.occupiedSlots() == 248,
               "occupied/free slot getters report a full library");
        check (library.overflowCount() == expectedSkipped,
               "rescan counts WAV files skipped because no sample slot is left");
        const auto warning = library.overflowWarningText();
        check (warning.contains ("248")
                   && warning.contains ("25")
                   && warning.contains (juce::String (expectedSkipped))
                   && warning.contains (overDir.getFullPathName())
                   && warning.contains ("SCAN SAMPLE FOLDER"),
               "overflow warning text names the 248 limit, occupied/free slots, skipped files and folder path");
        const auto folders = library.sampleFolders();
        check (folders.size() == 3 && folders[2].name == "Imported Samples"
                   && (int) folders[2].indices.size() == 223,
               "overflowing user samples fill the Imported Samples folder up to 223 slots");
        check (library.folderForIndex (25) == "Imported Samples",
               "first user sample keeps flat index 25 in Imported Samples");

        library.setUserSamplesDirOverride (juce::File());
        library.rescan();
        overDir.deleteRecursively();
        check (library.overflowCount() == 0,
               "restored user sample folder clears the overflow counter");
    }

    // Sample oscillator pitch: coarse/fine centre plays the sample at its
    // original speed; +12 semitones doubles it, -12 halves it.
    {
        auto measureMs = [&library] (int coarseUi, int fineUi) -> double
        {
            auto proc = std::make_unique<SchlagAudioProcessor>();
            proc->setPlayConfigDetails (0, 2, 48000.0, 256);
            proc->prepareToPlay (48000.0, 256);
            auto& st = proc->getAPVTS();
            auto setI = [&st] (const char* id, float v)
            {
                if (auto* p = st.getParameter (id))
                    p->setValueNotifyingHost (p->convertTo0to1 (v));
            };
            setI ("p1", 6.0f);            // sample 0 (cut)
            setI ("p8", (float) coarseUi); // coarse (UI offset)
            setI ("p9", (float) fineUi);   // fine (UI offset)
            setI ("p37", 127.0f);          // open filter
            setI ("p43", 0.0f);
            setI ("p49", 0.0f);            // instant attack
            setI ("p50", 127.0f);          // long amp decay (do not cut the sample)
            setI ("p74", 0.0f);            // no pitch envelope
            setI ("p82", 0.0f);            // no FM
            setI ("p88", 127.0f);
            setI ("p114", 127.0f);
            setI ("p197", 0.0f);           // no transient/click layer
            proc->triggerVoice (0, 110);

            juce::AudioBuffer<float> buffer (2, 256);
            juce::MidiBuffer midi;
            std::vector<float> blockPeaks;
            float peak = 0.0f;
            for (int b = 0; b < 500; ++b)
            {
                buffer.clear();
                proc->processBlock (buffer, midi);
                float bp = 0.0f;
                for (int ch = 0; ch < 2; ++ch)
                    for (int i = 0; i < buffer.getNumSamples(); ++i)
                        bp = juce::jmax (bp, std::abs (buffer.getSample (ch, i)));
                peak = juce::jmax (peak, bp);
                blockPeaks.push_back (bp);
            }
            const float threshold = juce::jmax (1.0e-5f, peak * 0.01f);
            int last = 0;
            for (int b = 0; b < (int) blockPeaks.size(); ++b)
                if (blockPeaks[(size_t) b] > threshold)
                    last = b;
            proc->releaseResources();
            return (double) (last + 1) * 256.0 / 48000.0 * 1000.0;
        };
        const double centerMs = measureMs (0, 0);
        const double upMs = measureMs (12, 0);
        const double downMs = measureMs (-12, 0);
        std::cout << "catalyst: sample duration center=" << centerMs
                  << " ms, +12=" << upMs << " ms, -12=" << downMs << " ms\n";
        check (centerMs > 65.0 && centerMs < 105.0,
               "sample at coarse/fine centre plays at original speed");
        check (upMs > centerMs * 0.38 && upMs < centerMs * 0.65,
               "coarse +12 semitones doubles sample speed");
        check (downMs > centerMs * 1.7 && downMs < centerMs * 2.3,
               "coarse -12 semitones halves sample speed");
    }

    // Engine playback of a user-sample oscillator wave (p1 = 6 = sample 0).
    {
        auto processor = std::make_unique<SchlagAudioProcessor>();
        processor->setPlayConfigDetails (0, 2, 48000.0, 512);
        processor->prepareToPlay (48000.0, 512);
        check (processor->getEngine().sampleCount() >= 25,
               "engine sample pool received the library");
        if (auto* p = processor->getAPVTS().getParameter ("p1"))
            p->setValueNotifyingHost (p->convertTo0to1 (6.0f));
        processor->triggerVoice (0, 110);
        juce::AudioBuffer<float> buffer (2, 512);
        juce::MidiBuffer midi;
        double peak = 0.0;
        for (int b = 0; b < 8; ++b)
        {
            buffer.clear();
            processor->processBlock (buffer, midi);
            for (int ch = 0; ch < 2; ++ch)
                for (int i = 0; i < buffer.getNumSamples(); ++i)
                    peak = juce::jmax (peak, std::abs ((double) buffer.getSample (ch, i)));
        }
        check (peak > 0.001, "user-sample oscillator wave produces audio");
        processor->releaseResources();
    }

    // Own morph target + per-voice morph targeting/amount logic.
    {
        MockParamDef defP37 {};
        for (const auto& p : mockParams())
            if (p.index == 37)
                defP37 = p;
        std::array<uint8_t, schlag::kMorphTargetSize> target {};
        target[37] = 120;

        auto morphProc = std::make_unique<SchlagAudioProcessor>();
        auto& apvts = morphProc->getAPVTS();
        apvts.state.setProperty ("morphTarget", schlag::encodeMorphTarget (target.data()), nullptr);

        auto setParam = [&apvts] (const juce::String& id, float v)
        {
            if (auto* p = apvts.getParameter (id))
                p->setValueNotifyingHost (p->convertTo0to1 (v));
        };
        setParam ("morph", 0.0f);
        setParam ("morphKitB", 1.0f);
        setParam ("p37", 20.0f);
        for (int v = 1; v <= 6; ++v)
            setParam ("voiceMorph" + juce::String (v), 0.0f);
        setParam ("voiceMorph1", 100.0f);
        auto ctx = schlag::morphContextFromApvts (apvts);
        std::array<uint8_t, schlag::kMorphTargetSize> decoded {};
        check (schlag::presetMorphTarget (apvts.state, decoded)
               && decoded[37] == 120, "morph target round-trips through the state");
        const uint8_t* kitB = schlag::embeddedPresetKitData (1);
        const int targetKitB = kitB != nullptr ? (int) kitB[37] : 0;
        const int expectedFull = schlag::morphedEngineValue (20, defP37, kitB, 100);
        const int full = schlag::morphContextValue (20, defP37, ctx);
        check (full == expectedFull && full != 120,
               "voice morph always targets embedded Kit B (not the preset target)");
        setParam ("voiceMorph1", 0.0f); // voice 0 (Drum 1, p37) no longer morphs
        auto ctx2 = schlag::morphContextFromApvts (apvts);
        const int v0 = schlag::morphContextValue (20, defP37, ctx2);
        check (v0 == 20, "voiceMorph 0 % keeps that voice at the base value");
        setParam ("voiceMorph1", 50.0f); // per-voice amount interpolates partially
        auto ctx3 = schlag::morphContextFromApvts (apvts);
        const int half = schlag::morphContextValue (20, defP37, ctx3);
        std::cout << "catalyst: p37 base=20 kitB=" << targetKitB
                  << " expectedFull=" << expectedFull << " half=" << half << "\n";
        check (targetKitB != 20 && half != 20 && half != expectedFull
               && ((half > 20 && half < expectedFull) || (half < 20 && half > expectedFull)),
               "per-voice morph amount interpolates partially");
    }

    // Sample references are stored by filename (not list index), missing
    // samples are queued for the overlay, and Settings exposes Scan Sample Folder.
    {
        schlag::samplerefs::clearMissingSamples();
        const auto refFolder = juce::File::getSpecialLocation (
                                   juce::File::tempDirectory)
                                   .getChildFile ("schlag_sample_refs_test");
        refFolder.deleteRecursively();
        refFolder.createDirectory();

        auto refProc = std::make_unique<SchlagAudioProcessor>();
        auto& refState = refProc->getAPVTS();
        auto* p1 = dynamic_cast<juce::AudioParameterChoice*> (
            refState.getParameter ("p1"));
        check (p1 != nullptr, "p1 choice parameter present");
        if (p1 != nullptr)
        {
            p1->setValueNotifyingHost (p1->convertTo0to1 (6.0f)); // 00-cut.wav
            schlag::PresetManager refPm (refFolder);
            const auto refFile = refFolder.getChildFile ("SampleRef.xml");
            check (refPm.saveUserPresetToFile (refFile, "SampleRef", refState) >= 0,
                   "user preset with sample reference saves");
            auto xml = juce::XmlDocument::parse (refFile);
            auto* paramsXml = xml != nullptr ? xml->getChildByName ("PARAMETERS")
                                             : nullptr;
            check (paramsXml != nullptr
                   && paramsXml->hasAttribute ("sampleRefs"),
                   "saved preset stores sampleRefs metadata");
            p1->setValueNotifyingHost (p1->convertTo0to1 (0.0f)); // Sine
            const int refIndex = refPm.findPresetIndexByName ("SampleRef");
            check (refIndex >= 0 && refPm.loadPreset (refIndex, refState),
                   "saved preset with sample reference loads");
            check (p1->getIndex() == 6,
                   "sample reference resolves by filename to the library index");

            // Host state uses the same filename metadata.
            juce::MemoryBlock stateBlock;
            refProc->getStateInformation (stateBlock);
            p1->setValueNotifyingHost (p1->convertTo0to1 (0.0f));
            refProc->setStateInformation (stateBlock.getData(),
                                          (int) stateBlock.getSize());
            check (p1->getIndex() == 6,
                   "host state restores sample reference by filename");
        }

        // Name beats a stale/wrong numeric index in the tree.
        auto namedTree = refState.copyState();
        auto namedChild = schlag::samplerefs::findParamChild (namedTree, "p1");
        check (namedChild.isValid(), "p1 tree child present");
        namedChild.setProperty ("value", 253, nullptr);
        namedTree.setProperty ("sampleRefs",
                               schlag::samplerefs::encodeSampleRefs (
                                   { { "p1", "01-unohit.wav" } }),
                               nullptr);
        schlag::samplerefs::resolveSampleRefsInStateTree (namedTree);
        check ((int) std::lround ((double) namedChild.getProperty ("value"))
               == 7,
               "filename reference overrides stale list index (01-unohit -> 7)");

        schlag::samplerefs::clearMissingSamples();
        auto missingTree = refState.copyState();
        auto missingChild = schlag::samplerefs::findParamChild (missingTree, "p1");
        missingChild.setProperty ("value", 6, nullptr);
        missingTree.setProperty ("sampleRefs",
                                 schlag::samplerefs::encodeSampleRefs (
                                     { { "p1", "not-installed.wav" } }),
                                 nullptr);
        const auto missing =
            schlag::samplerefs::resolveSampleRefsInStateTree (missingTree);
        bool queued = false;
        for (const auto& item : schlag::samplerefs::takeMissingSamples())
            if (item.paramId == "p1" && item.fileName == "not-installed.wav")
                queued = true;
        check (missing.size() == 1 && queued,
               "missing sample is reported to the overlay queue");
        check ((int) std::lround ((double) missingChild.getProperty ("value"))
               == 0,
               "missing sample leaves the oscillator on stock Sine");

        SchlagEditorComponent scanEditor (refState, 0, refProc.get());
        scanEditor.setSize (scanEditor.getWidth(), scanEditor.getHeight());
        auto* scanButton = findComponentIf<polyui::MacroSixPushButton> (
            scanEditor, [] (polyui::MacroSixPushButton* b)
                       { return b->getButtonText() == "SCAN SAMPLE FOLDER"; });
        auto* oldImportButton = findComponentIf<polyui::MacroSixPushButton> (
            scanEditor, [] (polyui::MacroSixPushButton* b)
                        { return b->getButtonText() == "IMPORT SAMPLES"; });
        check (scanButton != nullptr && oldImportButton == nullptr,
               "Settings uses SCAN SAMPLE FOLDER instead of IMPORT SAMPLES");
        check (schlag::SampleLibrary::userSamplesDir().isDirectory(),
               "user sample folder is created automatically");
        refFolder.deleteRecursively();
        schlag::samplerefs::clearMissingSamples();
    }

    // Real Catalyst SD-card import (only when the local analysis dump exists):
    // own morph target block + P003.ALL voice-morph locks survive.
    {
        const juce::File source (
            "C:/Users/bjoern/AppData/Local/Temp/lxr01_catalyst_import_src");
        if (source.isDirectory())
        {
            const auto out = juce::File::getSpecialLocation (
                                 juce::File::tempDirectory)
                                 .getChildFile ("schlag_catalyst_test_import");
            out.deleteRecursively();
            out.createDirectory();
            auto proc = std::make_unique<SchlagAudioProcessor>();
            schlag::PresetManager pm (out);
            const int imported = pm.importLxr01Folder (source, "LXR-01",
                                                       &proc->getAPVTS());
            check (imported > 0, "Catalyst SD folder imports into a temp preset folder");

            const int orgty = pm.findPresetIndexByName ("Orgty");
            check (orgty >= 0, "Orgty kit imported");
            if (orgty >= 0 && pm.loadPreset (orgty, proc->getAPVTS()))
            {
                std::array<uint8_t, schlag::kMorphTargetSize> target {};
                check (schlag::presetMorphTarget (proc->getAPVTS().state, target),
                       "Orgty carries its own Catalyst morph target block");
                const auto* rawP37 = proc->getAPVTS().getRawParameterValue ("p37");
                const int base37 = rawP37 != nullptr
                                       ? (int) std::lround ((double) rawP37->load())
                                       : -1;
                int differing = 0;
                for (int i = 1; i <= 220; ++i)
                {
                    const auto* raw = proc->getAPVTS().getRawParameterValue (
                        "p" + juce::String (i));
                    if (raw == nullptr)
                        continue;
                    if (std::abs ((int) std::lround ((double) raw->load())
                                  - (int) target[(size_t) i])
                        > 2)
                        ++differing;
                }
                check (differing > 50 && base37 >= 0,
                       "Orgty morph target differs from the kit parameters");
            }

            // P003.ALL: HiHat (track 5) voice-morph locks mapped to 226.
            auto* model = proc->getPatternModel();
            bool foundLock = false;
            for (int project = 0; project < pm.projectCount() && ! foundLock; ++project)
            {
                if (! pm.projectName (project).containsIgnoreCase ("P003"))
                    continue;
                if (! pm.loadProjectPatterns (project, *model))
                    continue;
                for (int slot = 0; slot < 64 && ! foundLock; ++slot)
                    for (int track = 0; track < 7 && ! foundLock; ++track)
                        for (int step = 0; step < 64 && ! foundLock; ++step)
                        {
                            const auto d = schlag::getStep (model->pattern (slot),
                                                            track, step);
                            if (d.dest[0] == 226 || d.dest[1] == 226
                                || d.dest[0] == 225 || d.dest[1] == 225)
                                foundLock = true;
                        }
            }
            check (foundLock, "P003.ALL HiHat voice-morph lock is preserved (mapped to slot 226)");
            out.deleteRecursively();
        }
    }

    std::cout << "catalyst: " << (ok ? "OK" : "FAILED") << "\n";
    return ok ? 0 : 1;
}

// Per-slot voice engines: assign drum/snare/cymbal/hi-hat to any slot,
// multiple hi-hats in one kit, engine defaults, role mapping, presets.
int runVoiceEngineTest()
{
    int failures = 0;
    auto check = [&failures] (bool ok, const char* what)
    {
        std::cout << "engines: " << (ok ? "ok   " : "FAIL ") << what << "\n";
        if (! ok)
            ++failures;
    };

    auto tempFolder = juce::File::getSpecialLocation (juce::File::tempDirectory)
                          .getChildFile ("schlag_engines_test");
    tempFolder.deleteRecursively();
    schlag::PresetManager pm (tempFolder);

    auto proc = std::make_unique<SchlagAudioProcessor>();
    proc->setPlayConfigDetails (0, 2, kSampleRate, kBlockSize);
    proc->prepareToPlay (kSampleRate, kBlockSize);
    auto& st = proc->getAPVTS();

    {
        bool enginesOk = true;
        for (int slot = 0; slot < 6; ++slot)
        {
            auto* p = dynamic_cast<juce::AudioParameterChoice*> (
                st.getParameter (schlag::voiceEngineParamId (slot)));
            if (p == nullptr || p->choices.size() != 4
                || p->getIndex() != schlag::stockVoiceEngine (slot))
                enginesOk = false;
        }
        check (enginesOk, "voiceEngine1..6 choices Drum/Snare/Cymbal/Hi-Hat, stock defaults");
        check (schlag::roleOwnerSlotOfParam (20) == 0
               && schlag::roleOwnerSlotOfParam (69) == 4
               && schlag::slotRoleParamIndex (3, 0) == 223,
               "engine role table matches the firmware slot_rolePar layout");
    }

    SchlagEditorComponent editor (st, 0, proc.get());
    editor.setSize (editor.getWidth(), editor.getHeight());

    editor.setVoiceEngine (0, schlag::voiceEngineHiHat);
    {
        const int e = schlag::voiceEngineForSlot (st, 0);
        check (e == schlag::voiceEngineHiHat,
               "editor setVoiceEngine changes slot 1 to hi-hat");
        auto* decay = st.getParameter ("p50");
        check (decay != nullptr
               && std::abs (decay->convertFrom0to1 (decay->getValue()) - 5.0f) < 0.51f,
               "changing the engine resets the slot to the new engine defaults");
        const auto* role5 = st.getRawParameterValue (
            schlag::voiceRoleIntId (0, 5));
        check (role5 != nullptr && std::abs (role5->load() - 56.0f) < 0.51f,
               "hi-hat role defaults are written to the alternate role params");
        auto* roleWave = dynamic_cast<juce::AudioParameterChoice*> (
            st.getParameter (schlag::voiceRoleWaveId (0, 1)));
        check (roleWave != nullptr && roleWave->choices.size() >= 6,
               "alternate role wave parameter exists");
    }

    if (auto* p = st.getParameter (schlag::voiceRoleIntId (0, 5)))
        p->setValueNotifyingHost (p->convertTo0to1 (42.0f));
    if (auto* p = dynamic_cast<juce::AudioParameterChoice*> (
            st.getParameter (schlag::voiceRoleWaveId (0, 1))))
        p->setValueNotifyingHost (p->convertTo0to1 (1.0f));

    auto processBlocks = [&] (int channel, int note, int blocks)
    {
        juce::AudioBuffer<float> buffer (2, kBlockSize);
        juce::MidiBuffer midi;
        float peak = 0.0f;
        for (int b = 0; b < blocks; ++b)
        {
            buffer.clear();
            midi.clear();
            if (b == 0)
                midi.addEvent (juce::MidiMessage::noteOn (channel, note,
                                                          (juce::uint8) 110), 0);
            proc->processBlock (buffer, midi);
            peak = std::max (peak, buffer.getMagnitude (0, kBlockSize));
        }
        return peak;
    };

    const float hatPeak = processBlocks (2, 60, 24);
    {
        auto& eng = proc->getEngine();
        check (eng.getVoiceEngine (0) == 3,
               "engine receives the slot 1 hi-hat assignment");
        check (eng.getParam ((uint16_t) schlag::slotRoleParamIndex (0, 5)) == 42
               && eng.getParam ((uint16_t) schlag::slotRoleParamIndex (0, 1)) == 1,
               "alternate role params map onto the engine role parameters");
        check (hatPeak > 0.002f, "a hi-hat engine assigned to slot 1 is audible");
    }

    // Multiple hi-hats in one kit.
    editor.setVoiceEngine (1, schlag::voiceEngineHiHat);
    processBlocks (3, 60, 24);
    check (proc->getEngine().getVoiceEngine (1) == 3
           && proc->getEngine().getVoiceEngine (0) == 3,
           "a kit can contain multiple hi-hat voices");

    // User preset round-trip keeps engine assignment and alternate roles.
    const int savedIdx = pm.saveUserPreset ("HiHat Engine Test", st);
    check (savedIdx >= 0, "user preset with custom engine saved");
    check (pm.loadPreset (0, st), "embedded Init Kit reload succeeds");
    check (schlag::voiceEngineForSlot (st, 0) == schlag::voiceEngineDrum,
           "embedded kits reset custom engines to the stock engine");
    pm.rescan();
    int reloadIdx = -1;
    for (int i = 0; i < (int) pm.getPresets().size(); ++i)
        if (pm.getPresets()[(size_t) i].name == "HiHat Engine Test")
            reloadIdx = i;
    check (reloadIdx >= 0 && pm.loadPreset (reloadIdx, st),
           "user preset with custom engines reloads");
    check (schlag::voiceEngineForSlot (st, 0) == schlag::voiceEngineHiHat
           && schlag::voiceEngineForSlot (st, 1) == schlag::voiceEngineHiHat,
           "preset keeps per-slot engine assignments");
    {
        const auto* role5 = st.getRawParameterValue (
            schlag::voiceRoleIntId (0, 5));
        check (role5 != nullptr && std::abs (role5->load() - 42.0f) < 0.51f,
               "preset keeps alternate engine role values");
    }

    // Host state round-trip keeps the engine assignment and alternate roles.
    {
        juce::MemoryBlock state;
        proc->getStateInformation (state);
        auto proc2 = std::make_unique<SchlagAudioProcessor>();
        proc2->setPlayConfigDetails (0, 2, kSampleRate, kBlockSize);
        proc2->prepareToPlay (kSampleRate, kBlockSize);
        proc2->setStateInformation (state.getData(), (int) state.getSize());
        auto& st2 = proc2->getAPVTS();
        check (schlag::voiceEngineForSlot (st2, 0) == schlag::voiceEngineHiHat
               && schlag::voiceEngineForSlot (st2, 1) == schlag::voiceEngineHiHat,
               "host state keeps per-slot engine assignments");
        juce::AudioBuffer<float> b2 (2, kBlockSize);
        juce::MidiBuffer m2;
        b2.clear();
        m2.clear();
        m2.addEvent (juce::MidiMessage::noteOn (2, 60, (juce::uint8) 110), 0);
        proc2->processBlock (b2, m2);
        auto& eng2 = proc2->getEngine();
        check (eng2.getVoiceEngine (0) == 3 && eng2.getVoiceEngine (1) == 3
               && eng2.getParam ((uint16_t) schlag::slotRoleParamIndex (0, 5)) == 42,
               "restored state drives the engine with the saved engines and roles");
        const float peak2 = b2.getMagnitude (0, kBlockSize);
        check (peak2 > 0.002f, "restored custom-engine slot is audible");
    }

    // Load Voice from a user preset carries that slot's engine and roles.
    {
        editor.setVoiceEngine (0, schlag::voiceEngineDrum);
        check (schlag::voiceEngineForSlot (st, 0) == schlag::voiceEngineDrum,
               "slot 1 switched back to drum before Load Voice");
        check (pm.loadPresetVoice (reloadIdx, 0, st),
               "Load Voice from a user preset succeeds");
        check (schlag::voiceEngineForSlot (st, 0) == schlag::voiceEngineHiHat,
               "Load Voice restores the preset slot's engine assignment");
        const auto* role5 = st.getRawParameterValue (schlag::voiceRoleIntId (0, 5));
        check (role5 != nullptr && std::abs (role5->load() - 42.0f) < 0.51f,
               "Load Voice restores the alternate engine roles");
    }

    // Engine-aware voice labels in LFO/Velo destinations, lock targets, FX
    // sends, sequencer lanes and the Morph page.
    {
        auto p = std::make_unique<SchlagAudioProcessor>();
        auto& s = p->getAPVTS();
        const auto stockEngines = schlag::voiceEnginesFromApvts (s);
        check (schlag::voiceEngineTrackCaption (0, stockEngines) == "DRUM1"
               && schlag::voiceEngineTrackCaption (6, stockEngines) == "OP HH",
               "stock sequencer lane captions unchanged");

        const MockParamDef* destDef = nullptr;
        for (const auto& d : mockParams())
            if (d.index == 149)
                destDef = &d;
        const int fmAmtChoice = schlag::modTargetChoiceForParam (0, 82);
        const int waveChoice = schlag::modTargetChoiceForParam (0, 20);
        int cSlot = -1, cParam = -1;
        check (fmAmtChoice >= 0 && waveChoice >= 0
               && schlag::modTargetChoiceInfo (fmAmtChoice, cSlot, cParam)
               && cSlot == 0 && cParam == 82,
               "mod target choice indices map back to slot role parameters");
        check (schlag::destinationChoiceDisplayLabel (fmAmtChoice, destDef,
                                                      stockEngines) == "FMAmt",
               "destination label uses the stock drum role label");
        auto snareOn0 = stockEngines;
        snareOn0[0] = schlag::voiceEngineSnare;
        check (schlag::destinationChoiceDisplayLabel (fmAmtChoice, destDef,
                                                      snareOn0) == "N.Mix",
               "destination label follows a reassigned snare engine");
        const auto snareEntries = schlag::voiceDestinationEntries (
            0, schlag::voiceEngineSnare, false);
        bool hasNoiseMix = false, hasNoiseFreq = false, hasFmAmt = false;
        for (const auto& e : snareEntries)
        {
            if (e.label == "Noise Mix")
                hasNoiseMix = true;
            if (e.label == "Noise Frq")
                hasNoiseFreq = true;
            if (e.label == "FM Amt")
                hasFmAmt = true;
        }
        check (hasNoiseMix && hasNoiseFreq && ! hasFmAmt,
               "snare engine destination menu lists noise targets, not FM");

        // The two formerly missing engine role targets are available in
        // engine mode without disturbing the hardware index range.
        check (schlag::kModTargetChoiceCount == 231
               && destDef != nullptr && destDef->maxValue == 230
               && destDef->choices.size() == 231,
               "mod target list keeps hardware indices 0..228 and appends two engine roles");
        auto mixed = stockEngines;
        mixed[3] = schlag::voiceEngineDrum;
        mixed[5] = schlag::voiceEngineDrum;
        const int slot4Role0 = schlag::slotRoleParamIndex (3, 0);
        const int slot6Role6 = schlag::slotRoleParamIndex (5, 6);
        check (schlag::modTargetChoiceForParam (3, slot4Role0)
                   == schlag::kSlot4Role0Choice
               && schlag::modTargetChoiceForParam (5, slot6Role6)
                      == schlag::kSlot6Role6Choice,
               "new engine-role mod targets map to distinct appended choices");
        auto slot4Entries = schlag::voiceDestinationEntries (
            3, schlag::voiceEngineDrum, false);
        auto slot6Entries = schlag::voiceDestinationEntries (
            5, schlag::voiceEngineDrum, false);
        bool slot4HasFmWave = false, slot6HasFmMode = false;
        for (const auto& e : slot4Entries)
            if (e.param == slot4Role0 && e.label == "FM Wave")
                slot4HasFmWave = true;
        for (const auto& e : slot6Entries)
            if (e.param == slot6Role6 && e.label == "FM Mode")
                slot6HasFmMode = true;
        check (slot4HasFmWave && slot6HasFmMode,
               "drum engine exposes FM Wave (slot 4) and FM Mode (slot 6) as targets");
        check (schlag::destinationChoiceDisplayLabel (
                   schlag::kSlot4Role0Choice, destDef, mixed) == "FMWav"
               && schlag::destinationChoiceDisplayLabel (
                      schlag::kSlot4Role0Choice, destDef, stockEngines) == "Unused",
               "slot 4 FM Wave label follows the engine and is hidden for stock snare");
        auto stockLock = schlag::lockChoiceForVoiceParam (3, slot4Role0);
        auto stockLock6 = schlag::lockChoiceForVoiceParam (5, slot6Role6);
        check (stockLock == schlag::kSlot4Role0LockChoice
               && stockLock6 == schlag::kSlot6Role6LockChoice
               && schlag::lockTargetParamForChoice (stockLock)
                      == schlag::kSlot4Role0LockPseudo
               && schlag::lockTargetParamForChoice (stockLock6)
                      == schlag::kSlot6Role6LockPseudo,
               "engine-only role locks use dedicated pattern pseudo ids");
        check (schlag::lockTargetDisplayLabel (stockLock, mixed)
                   == "V4 Drum FM Wave"
               && schlag::lockTargetDisplayLabel (stockLock6, mixed)
                      == "V6 Drum FM Mode",
               "lock labels expose the engine-only role names");
        {
            // Persistence of choices 229/230 and pseudo lock ids through the
            // engine pattern read/write translation.
            auto procP = std::make_unique<SchlagAudioProcessor>();
            procP->setPlayConfigDetails (0, 2, kSampleRate, kBlockSize);
            procP->prepareToPlay (kSampleRate, kBlockSize);
            schlag::PatternModel patModel;
            schlag::PatternBytes pat = patModel.pattern (0);
            auto put = [&pat] (int track, int step, int d0, int d1)
            {
                auto s = schlag::getStep (pat, track, step);
                s.dest[0] = (int16_t) d0;
                s.dest[1] = (int16_t) d1;
                s.value[0] = 64;
                s.value[1] = 65;
                schlag::setStep (pat, track, step, s);
            };
            put (3, 0, schlag::kSlot4Role0LockPseudo, schlag::kSlot6Role6LockPseudo);
            put (3, 1, 223, 224); // legacy morph pseudo ids D3/Snare
            procP->getEngine().seqReadPattern (0, pat.data(), pat.size());
            schlag::PatternBytes out {};
            procP->getEngine().seqWritePattern (0, out.data());
            const auto r0 = schlag::getStep (out, 3, 0);
            const auto r1 = schlag::getStep (out, 3, 1);
            check (r0.dest[0] == schlag::kSlot4Role0LockPseudo
                   && r0.dest[1] == schlag::kSlot6Role6LockPseudo
                   && r1.dest[0] == 223 && r1.dest[1] == 224,
                   "engine pattern roundtrip keeps engine-role and morph lock ids");
        }

        const int lockFmAmt = schlag::lockChoiceForVoiceParam (0, 82);
        check (lockFmAmt >= 0
               && schlag::lockTargetDisplayLabel (lockFmAmt, stockEngines)
                      == "D1 FM Amt"
               && schlag::lockTargetDisplayLabel (lockFmAmt, snareOn0)
                      == "V1 Snare Noise Mix",
               "lock target labels follow the slot's engine");

        check (juce::String (schlag::voiceEngineSendLabel (0, schlag::voiceEngineHiHat))
                   == "HH"
               && juce::String (schlag::voiceEngineSendLabel (5, schlag::voiceEngineSnare))
                      == "SN",
               "FX sends labels follow reassigned engines");
        auto lanes = stockEngines;
        lanes[0] = schlag::voiceEngineHiHat;
        lanes[5] = schlag::voiceEngineSnare;
        check (schlag::voiceEngineTrackCaption (0, lanes) == "HIHAT"
               && schlag::voiceEngineTrackCaption (5, lanes) == "SNARE"
               && schlag::voiceEngineTrackCaption (6, lanes) == "SNR 2",
               "sequencer lanes follow reassigned engines");
        check (juce::String (schlag::voiceEngineMorphLabel (0, schlag::voiceEngineHiHat))
                   == "HAT",
               "morph label follows the reassigned engine");

        // Cross-voice destinations: an inactive role target turns off, a
        // still-valid role target stays and is relabelled.
        SchlagEditorComponent ed (s, 0, p.get());
        ed.setSize (ed.getWidth(), ed.getHeight());
        if (auto* p168 = dynamic_cast<juce::AudioParameterChoice*> (
                s.getParameter ("p168")))
            p168->setValueNotifyingHost (p168->convertTo0to1 ((float) fmAmtChoice));
        if (auto* p169 = dynamic_cast<juce::AudioParameterChoice*> (
                s.getParameter ("p169")))
            p169->setValueNotifyingHost (p169->convertTo0to1 ((float) waveChoice));
        ed.setVoice (1); // show slot 2 LFO Dest control (p168)
        ed.setVoiceEngine (0, schlag::voiceEngineSnare);
        check (std::abs (s.getRawParameterValue ("p168")->load()
                         - (float) fmAmtChoice) < 0.01f
               && std::abs (s.getRawParameterValue ("p169")->load()) < 0.01f,
               "engine change clears invalid destinations and keeps valid roles");
        bool sawNoiseLabel = false;
        std::function<void (juce::Component&)> findNoise =
            [&] (juce::Component& c)
        {
            if (auto* choice = dynamic_cast<polyui::MacroSixChoice*> (&c))
                if (auto* box = dynamic_cast<juce::ComboBox*> (&choice->comboBox()))
                    if (box->getText() == "N.Mix")
                        sawNoiseLabel = true;
            for (auto* child : c.getChildren())
                findNoise (*child);
        };
        findNoise (ed);
        check (sawNoiseLabel,
               "LFO destination dropdown shows the reassigned engine's target name");

        // Morph page labels update live when an engine changes.
        bool sawHatButton = false;
        std::function<void (juce::Component&)> findHat =
            [&] (juce::Component& c)
        {
            if (auto* b = dynamic_cast<juce::Button*> (&c))
                if (b->getButtonText() == "HAT")
                    sawHatButton = true;
            for (auto* child : c.getChildren())
                findHat (*child);
        };
        ed.setVoiceEngine (1, schlag::voiceEngineHiHat);
        findHat (ed);
        check (sawHatButton, "Morph RANDOM voice toggles follow the engine assignment");
    }

    // Voice Mixer solo buttons: one per channel under the mixer card, multiple
    // solos allowed, non-soloed voices silent on the engine faders.
    {
        auto soloProc = std::make_unique<SchlagAudioProcessor>();
        SchlagEditorComponent soloEd (soloProc->getAPVTS(), 0, soloProc.get());
        soloEd.setSize (soloEd.getWidth(), soloEd.getHeight());
        std::vector<polyui::MacroSixPushButton*> soloButtons;
        std::function<void (juce::Component&)> findSolo =
            [&] (juce::Component& c)
        {
            if (auto* b = dynamic_cast<polyui::MacroSixPushButton*> (&c))
                if (b->getButtonText() == "S")
                    soloButtons.push_back (b);
            for (auto* child : c.getChildren())
                findSolo (*child);
        };
        findSolo (soloEd);
        check (soloButtons.size() == 6, "six Voice Mixer S buttons present");
        if (soloButtons.size() == 6)
        {
            soloEd.clickMixerSolo (0, false);
            check (soloProc->isVoiceSolo (0) && ! soloProc->isVoiceSolo (3)
                   && soloButtons[0]->getToggleState()
                   && ! soloButtons[3]->getToggleState(),
                   "normal solo click selects only that voice");
            soloEd.clickMixerSolo (3, false);
            check (! soloProc->isVoiceSolo (0) && soloProc->isVoiceSolo (3)
                   && ! soloButtons[0]->getToggleState()
                   && soloButtons[3]->getToggleState(),
                   "normal solo click switches to another voice");
            soloEd.clickMixerSolo (1, true);
            check (soloProc->isVoiceSolo (3) && soloProc->isVoiceSolo (1)
                   && ! soloProc->isVoiceSolo (0)
                   && soloButtons[1]->getToggleState()
                   && soloButtons[3]->getToggleState(),
                   "Shift-click adds a second solo voice");
            soloEd.clickMixerSolo (3, true);
            check (! soloProc->isVoiceSolo (3) && soloProc->isVoiceSolo (1),
                   "Shift-click removes one solo voice again");
            soloEd.clickMixerSolo (1, false);
            check (! soloProc->isVoiceSolo (1)
                   && ! soloButtons[1]->getToggleState(),
                   "normal click on the sole solo switches it off");
            soloEd.clickMixerSolo (2, false);
            soloEd.clickMixerSolo (2, false);
            check (! soloProc->isVoiceSolo (2), "all solos off again");
        }

        auto renderPeak = [] (int soloVoiceA, int soloVoiceB, int triggerVoice)
        {
            auto p = std::make_unique<SchlagAudioProcessor>();
            p->setPlayConfigDetails (0, 2, kSampleRate, kBlockSize);
            p->prepareToPlay (kSampleRate, kBlockSize);
            if (soloVoiceA >= 0)
                p->setVoiceSolo (soloVoiceA, true);
            if (soloVoiceB >= 0)
                p->setVoiceSolo (soloVoiceB, true);
            juce::AudioBuffer<float> b (2, kBlockSize);
            juce::MidiBuffer m;
            // Let fader smoothing settle before the note.
            for (int blk = 0; blk < 16; ++blk)
            {
                b.clear();
                m.clear();
                p->processBlock (b, m);
            }
            float peak = 0.0f;
            for (int blk = 0; blk < 24; ++blk)
            {
                b.clear();
                m.clear();
                if (blk == 0)
                    m.addEvent (juce::MidiMessage::noteOn (2 + triggerVoice, 60,
                                                           (juce::uint8) 110), 0);
                p->processBlock (b, m);
                peak = std::max (peak, b.getMagnitude (0, 0, kBlockSize));
            }
            return peak;
        };
        const float refPeak = renderPeak (-1, -1, 0);
        const float soloOwnPeak = renderPeak (0, -1, 0);
        const float soloOtherPeak = renderPeak (0, -1, 1);
        const float multiSoloPeak = renderPeak (0, 2, 2);
        check (refPeak > 0.01f && soloOwnPeak > 0.01f,
               "a soloed voice remains audible");
        check (soloOtherPeak < 0.001f,
               "a non-soloed voice is silent while another voice is soloed");
        check (multiSoloPeak > 0.01f,
               "multiple soloed voices are all audible");
    }

    tempFolder.deleteRecursively();
    std::cout << "engines: " << (failures == 0 ? "OK" : "FAILED") << "\n";
    return failures == 0 ? 0 : 2;
}

// ---------------------------------------------------------------------------
// Keyboard focus / accessibility audit (mirrors KLANGRender --audit-interaction)
int auditInteractionDump (const juce::var& dump, std::set<juce::String>& seenTypes)
{
    int errors = 0;
    auto fail = [&errors] (const juce::String& text)
    {
        std::cout << "  - Interaktion: " << text << "\n";
        ++errors;
    };

    auto* root = dump.getDynamicObject();
    auto* items = root != nullptr ? root->getProperty("components").getArray()
                                  : nullptr;
    if (items == nullptr)
    {
        fail ("Dump ohne components");
        return 1;
    }

    int declaredCount = 0;
    int standardCount = 0;
    int handCount = 0;

    for (const auto& value : *items)
    {
        auto* obj = value.getDynamicObject();
        if (obj == nullptr)
            continue;

        const bool visible = (bool) obj->getProperty("visible");
        const bool standard = (bool) obj->getProperty("standard");
        const bool declared = (bool) obj->getProperty("declared");
        const auto type = obj->getProperty("type").toString();
        const auto kind = obj->getProperty("kind").toString();
        const auto cursor = obj->getProperty("cursor").toString();
        const auto hover = obj->getProperty("hover").toString();

        if (declared)
            ++declaredCount;
        if (standard)
            ++standardCount;
        if (cursor == "hand")
            ++handCount;

        if (! visible)
            continue;

        seenTypes.insert (type);

        if (declared)
        {
            if (cursor != "arrow" && cursor != "hand")
                fail (type + ": ungueltiger Cursor '" + cursor + "'");
            if (hover != "none" && hover != "drag" && hover != "underline"
                && hover != "list")
                fail (type + ": ungueltiger Hover '" + hover + "'");
            if (hover == "drag" && cursor != "arrow")
                fail (type + ": Drag-Control ohne Standard-Pfeil ('" + cursor + "')");
        }

        if (kind == "button" || kind == "combo")
        {
            if (cursor != "hand")
                fail (type + ": Button/Dropdown ohne Hand-Cursor ('" + cursor + "')");
        }
        else if (kind == "slider")
        {
            if (cursor != "arrow")
                fail (type + ": Slider ohne Standard-Pfeil ('" + cursor + "')");
        }

        if (cursor == "hand" && hover == "drag")
            fail (type + ": Hand + Drag widersprechen sich");

        const auto title = obj->getProperty("a11yTitle").toString();
        const auto description = obj->getProperty("a11yDescription").toString();
        const bool press = (bool) obj->getProperty("a11yPress");
        const bool hasValue = (bool) obj->getProperty("a11yHasValue");

        const auto requireLabels = [&] (bool needPress, bool needValue,
                                        bool needDescription)
        {
            if (title.isEmpty())
                fail (type + ": fehlender Accessibility-Titel");
            if (needDescription && description.isEmpty())
                fail (type + ": fehlende Accessibility-Beschreibung");
            if (needPress && ! press)
                fail (type + ": keine Accessibility-Press-Aktion");
            if (needValue && ! hasValue)
                fail (type + ": kein Accessibility-Wert");
        };

        if (type.contains ("MacroSixKnob"))
            requireLabels (false, true, true);
        else if (type.contains ("MacroSixChoice")
                 || type.contains ("MacroSixToggle")
                 || type.contains ("EnvelopeShapeButton"))
            requireLabels (true, true, true);
        else if (type.contains ("MacroSixLinkLabel"))
            requireLabels (true, false, true);
        else if (type.contains ("LfoSyncToggle")
                 || type.contains ("PowerToggle")
                 || type.contains ("ClickableSectionFrame")
                 || type.contains ("SendMatrixComponent")
                 || type.contains ("CurvePlot")
                 || type.contains ("ScopeModeSwitch")
                 || type.contains ("ScopeWaveform")
                 || type.contains ("PatternPage"))
            requireLabels (true, true, true);
        else if (type.contains ("LabeledToggle"))
        {
            if (title.isEmpty())
                fail (type + ": fehlender Accessibility-Titel");
            if (description.isEmpty())
                fail (type + ": fehlende Accessibility-Beschreibung");
            if (press)
            {
                if (! hasValue)
                    fail (type + ": Single-Toggle ohne Accessibility-Wert");
            }
        }
        else if (type.contains ("LuckyDiceButton")
                 || type.contains ("SettingOnButton")
                 || type.contains ("VoiceTabButton")
                 || type.contains ("RandomVoiceButton"))
            requireLabels (true, false, true);
        else if (type.contains ("MacroSixPushButton"))
            requireLabels (true, false, false);
    }

    std::cout << "Interaktion: " << declaredCount << " deklariert, "
              << standardCount << " Standard, " << handCount << " Hand.\n";
    return errors;
}

int runInteractionAudit (const juce::String& dumpPath = {})
{
    int errors = 0;
    auto fail = [&errors] (const juce::String& text)
    {
        std::cout << "  - Fokus: " << text << "\n";
        ++errors;
    };

    auto processor = std::make_unique<SchlagAudioProcessor>();
    auto editor = std::make_unique<SchlagEditorComponent> (
        processor->getAPVTS(), polytheme::themeMidDark, processor.get());
    editor->setSize (editor->getWidth(), editor->getHeight());
    editor->setVisible (true);

    auto pressKey = [&editor] (int keyCode)
    {
        return editor->keyPressed (juce::KeyPress (keyCode));
    };
    auto pressShiftTab = [&editor]
    {
        return editor->keyPressed (juce::KeyPress (
            juce::KeyPress::tabKey, juce::ModifierKeys::shiftModifier, 0));
    };
    auto isDescendant = [] (const juce::Component* child,
                            const juce::Component* root)
    {
        for (const auto* c = child; c != nullptr; c = c->getParentComponent())
            if (c == root)
                return true;
        return false;
    };
    auto isEffectivelyVisible = [] (const juce::Component* component)
    {
        for (const auto* c = component; c != nullptr; c = c->getParentComponent())
            if (! c->isVisible())
                return false;
        return component != nullptr;
    };
    auto a11yTitle = [] (juce::Component* target)
    {
        if (target == nullptr)
            return juce::String();
        auto handler = target->createAccessibilityHandler();
        return handler != nullptr ? handler->getTitle() : juce::String();
    };
    auto checkA11yLabel = [&fail] (juce::Component* target,
                                   const juce::String& scope)
    {
        if (target == nullptr)
            return;
        auto handler = target->createAccessibilityHandler();
        if (handler == nullptr)
        {
            fail (scope + ": Control ohne Accessibility-Handler");
            return;
        }
        if (handler->getTitle().isEmpty()
            && handler->getDescription().isEmpty())
            fail (scope + ": Control ohne Accessibility-Label ("
                  + juce::String (typeid (*target).name()) + ")");
    };
    auto rawValue = [&processor] (const char* id)
    {
        const auto* raw = processor->getAPVTS().getRawParameterValue (id);
        return raw != nullptr ? raw->load() : -1.0f;
    };
    auto setChoice = [&processor] (const char* id, int index)
    {
        if (auto* p = dynamic_cast<juce::AudioParameterChoice*> (
                processor->getAPVTS().getParameter (id)))
            p->setValueNotifyingHost (p->convertTo0to1 ((float) index));
    };

    // 1) Interaction / accessibility dump per page.
    std::set<juce::String> seenTypes;
    for (int page = 0; page < 5; ++page)
    {
        editor->setPage (page);
        const auto dump = editor->dumpInteraction();
        if (dumpPath.isNotEmpty() && page == 0)
        {
            const auto file =
                juce::File::isAbsolutePath (dumpPath)
                    ? juce::File (dumpPath)
                    : juce::File::getCurrentWorkingDirectory().getChildFile (dumpPath);
            file.deleteFile();
            file.replaceWithText (juce::JSON::toString (dump, true));
            std::cout << "interaction -> " << file.getFullPathName() << "\n";
        }
        errors += auditInteractionDump (dump, seenTypes);
    }
    for (const auto* requiredType : {
             "MacroSixKnob", "MacroSixChoice", "MacroSixToggle",
             "MacroSixPushButton", "VoiceTabButton", "CurvePlot",
             "ScopeModeSwitch", "ScopeWaveform", "LabeledToggle",
             "PowerToggle", "SendMatrixComponent", "LfoSyncToggle",
             "PatternPage", "LuckyDiceButton", "RandomVoiceButton",
             "MacroSixLinkLabel" })
    {
        bool found = false;
        for (const auto& type : seenTypes)
            if (type.contains (requiredType))
                found = true;
        if (! found)
            fail (juce::String ("nicht deklariert/gefunden: ") + requiredType);
    }
    if (errors == 0)
        std::cout << "Interaktions-Audit OK.\n";

    // 2) Tab order per page, visual order, a11y labels.
    std::vector<juce::Component*> page0Targets;
    for (int page = 0; page < 5; ++page)
    {
        editor->setPage (page);
        editor->clearTabFocusForTest();

        std::vector<juce::Component*> targets;
        bool sawMatrix = false, sawSync = false, sawPattern = false;
        bool sawDice = false, sawRandomVoice = false, sawLink = false;
        bool sawLabeledToggle = false, sawCurve = false, sawScopeMode = false;
        bool sawScopeWave = false, sawVoiceTab = false;

        for (int i = 0; i < 2000; ++i)
        {
            if (! pressKey (juce::KeyPress::tabKey))
            {
                fail ("Tab auf Seite " + juce::String (page) + " nicht behandelt");
                break;
            }
            auto* target = editor->getTabFocusTargetForTest();
            if (target == nullptr)
            {
                fail ("Tab auf Seite " + juce::String (page) + " ohne Fokusziel");
                break;
            }
            if (! isDescendant (target, editor.get()))
                fail ("Fokusziel ausserhalb des Editors");
            if (! isEffectivelyVisible (target))
                fail ("Fokusziel nicht sichtbar");
            if (! editor->isTabFocusVisibleForTest())
                fail ("Fokusring nicht sichtbar");
            checkA11yLabel (target, "Seite " + juce::String (page));

            if (! targets.empty() && target == targets.front())
                break;
            if (std::find (targets.begin(), targets.end(), target) != targets.end())
            {
                fail ("Tab-Reihenfolge wiederholt ein Ziel vor dem Durchlauf");
                break;
            }
            targets.push_back (target);

            sawMatrix = sawMatrix || dynamic_cast<SendMatrixComponent*> (target) != nullptr;
            sawSync = sawSync || dynamic_cast<LfoSyncToggle*> (target) != nullptr;
            sawPattern = sawPattern || dynamic_cast<PatternPage*> (target) != nullptr;
            if (auto handler = target->createAccessibilityHandler())
            {
                sawDice = sawDice || handler->getTitle() == "I feel lucky";
                sawRandomVoice =
                    sawRandomVoice
                    || handler->getDescription() == "Include voice in randomize selection";
            }
            sawLink = sawLink || dynamic_cast<polyui::MacroSixLinkLabel*> (target) != nullptr;
            sawLabeledToggle =
                sawLabeledToggle || dynamic_cast<LabeledToggle*> (target) != nullptr;
            sawCurve = sawCurve || dynamic_cast<schlagui::CurvePlot*> (target) != nullptr;
            sawScopeMode =
                sawScopeMode || dynamic_cast<schlagui::ScopeModeSwitch*> (target) != nullptr;
            sawScopeWave =
                sawScopeWave || dynamic_cast<schlagui::ScopeWaveform*> (target) != nullptr;
            sawVoiceTab = sawVoiceTab || dynamic_cast<VoiceTabButton*> (target) != nullptr;
        }

        if (targets.size() < 5)
            fail ("zu wenige Tab-Ziele auf Seite " + juce::String (page)
                  + " (" + juce::String ((int) targets.size()) + ")");
        if (! targets.empty() && a11yTitle (targets.front()) != "Undo")
            fail ("Tab-Reihenfolge beginnt nicht mit Undo auf Seite "
                  + juce::String (page) + " (gefunden: "
                  + a11yTitle (targets.front()) + ")");

        if (page == 0)
        {
            page0Targets = targets;
            if (! sawLabeledToggle) fail ("LabeledToggle fehlt in der Tab-Reihenfolge");
            if (! sawCurve) fail ("CurvePlot fehlt in der Tab-Reihenfolge");
            if (! sawScopeMode) fail ("ScopeModeSwitch fehlt in der Tab-Reihenfolge");
            if (! sawScopeWave) fail ("ScopeWaveform fehlt in der Tab-Reihenfolge");
            if (! sawVoiceTab) fail ("VoiceTabButton fehlt in der Tab-Reihenfolge");

            // Shift+Tab wraps backwards to the last target.
            editor->clearTabFocusForTest();
            pressKey (juce::KeyPress::tabKey);
            const bool reverseHandled = pressShiftTab();
            auto* reverseTarget = editor->getTabFocusTargetForTest();
            if (! reverseHandled || reverseTarget == nullptr
                || (! page0Targets.empty() && reverseTarget != page0Targets.back()))
                fail ("Shift+Tab springt nicht zum letzten Ziel");
        }
        else if (page == 1)
        {
            if (! sawMatrix) fail ("SendMatrixComponent fehlt in der Tab-Reihenfolge");
            if (! sawSync) fail ("LfoSyncToggle fehlt in der Tab-Reihenfolge");
        }
        else if (page == 2)
        {
            if (! sawPattern) fail ("PatternPage fehlt in der Tab-Reihenfolge");
        }
        else if (page == 3)
        {
            if (! sawDice) fail ("LuckyDiceButton fehlt in der Tab-Reihenfolge");
            if (! sawRandomVoice)
                fail ("RandomVoiceButton fehlt in der Tab-Reihenfolge");
        }
        else if (page == 4)
        {
            if (! sawLink) fail ("MacroSixLinkLabel fehlt in der Tab-Reihenfolge");
        }
    }

    // 3) Activation: Enter/Space and arrow keys on custom controls.
    editor->setPage (0);
    editor->clearTabFocusForTest();
    bool pageTabActivated = false;
    for (int i = 0; i < 2000; ++i)
    {
        pressKey (juce::KeyPress::tabKey);
        auto* target = editor->getTabFocusTargetForTest();
        if (auto* button = dynamic_cast<juce::Button*> (target))
        {
            if (button->getButtonText() == "FX")
            {
                const bool handled = pressKey (juce::KeyPress::returnKey);
                // juce::Button::triggerClick posts an async command message;
                // pump the dispatch loop briefly (stopped by a 40 ms timer).
                juce::Timer::callAfterDelay (40, []
                {
                    if (auto* mm = juce::MessageManager::getInstanceWithoutCreating())
                        mm->stopDispatchLoop();
                });
                if (auto* mm = juce::MessageManager::getInstanceWithoutCreating())
                    mm->runDispatchLoop();
                pageTabActivated = handled && editor->getCurrentPage() == 1;
                break;
            }
        }
    }
    if (! pageTabActivated)
        fail ("Enter auf FX-Tab wechselt die Seite nicht");
    editor->setPage (0);

    // LfoSyncToggle on the FX page toggles its parameter.
    editor->setPage (1);
    editor->clearTabFocusForTest();
    bool syncFocused = false;
    for (int i = 0; i < 500; ++i)
    {
        pressKey (juce::KeyPress::tabKey);
        auto* target = editor->getTabFocusTargetForTest();
        if (dynamic_cast<LfoSyncToggle*> (target) != nullptr)
        {
            syncFocused = true;
            const float before = rawValue ("fxDelaySync");
            if (! pressKey (juce::KeyPress::returnKey))
                fail ("Enter auf LfoSyncToggle nicht behandelt");
            if (std::abs (rawValue ("fxDelaySync") - before) < 0.001f)
                fail ("LfoSyncToggle toggle aendert den Parameter nicht");
            setChoice ("fxDelaySync", before > 0.5f ? 1 : 0);
            break;
        }
    }
    if (! syncFocused)
        fail ("LfoSyncToggle nicht per Tab erreichbar");

    // CurvePlot: Enter is accepted (animation toggle in Icon mode).
    editor->setPage (0);
    editor->clearTabFocusForTest();
    bool curveFocused = false;
    for (int i = 0; i < 1000; ++i)
    {
        pressKey (juce::KeyPress::tabKey);
        if (dynamic_cast<schlagui::CurvePlot*> (editor->getTabFocusTargetForTest()) != nullptr)
        {
            curveFocused = true;
            if (! pressKey (juce::KeyPress::returnKey))
                fail ("Enter auf CurvePlot nicht behandelt");
            break;
        }
    }
    if (! curveFocused)
        fail ("CurvePlot nicht per Tab erreichbar");

    // ScopeWaveform cycles PRE/POST/LFO.
    editor->clearTabFocusForTest();
    bool scopeFocused = false;
    auto* scopeSection = findComponentIf<schlagui::ScopeSection> (
        *editor, [] (schlagui::ScopeSection*) { return true; });
    for (int i = 0; i < 1000; ++i)
    {
        pressKey (juce::KeyPress::tabKey);
        if (dynamic_cast<schlagui::ScopeWaveform*> (editor->getTabFocusTargetForTest())
            != nullptr)
        {
            scopeFocused = true;
            const int before = scopeSection != nullptr ? scopeSection->getMode() : -1;
            if (! pressKey (juce::KeyPress::returnKey))
                fail ("Enter auf ScopeWaveform nicht behandelt");
            if (scopeSection != nullptr && scopeSection->getMode() == before)
                fail ("ScopeWaveform Enter zykliert den Modus nicht");
            if (scopeSection != nullptr)
                scopeSection->setMode (before);
            break;
        }
    }
    if (! scopeFocused)
        fail ("ScopeWaveform nicht per Tab erreichbar");

    // PatternPage grid: arrows move, Enter toggles a step (twice = restored).
    editor->setPage (2);
    editor->clearTabFocusForTest();
    bool patternFocused = false;
    for (int i = 0; i < 500; ++i)
    {
        pressKey (juce::KeyPress::tabKey);
        if (dynamic_cast<PatternPage*> (editor->getTabFocusTargetForTest()) != nullptr)
        {
            patternFocused = true;
            if (! pressKey (juce::KeyPress::rightKey))
                fail ("Rechts-Pfeil auf PatternPage nicht behandelt");
            if (! pressKey (juce::KeyPress::downKey))
                fail ("Runter-Pfeil auf PatternPage nicht behandelt");
            if (! pressKey (juce::KeyPress::returnKey))
                fail ("Enter auf PatternPage nicht behandelt");
            pressKey (juce::KeyPress::returnKey);
            break;
        }
    }
    if (! patternFocused)
        fail ("PatternPage nicht per Tab erreichbar");

    // Escape clears the focus ring.
    pressKey (juce::KeyPress::tabKey);
    if (! pressKey (juce::KeyPress::escapeKey))
        fail ("Esc im Fokusring nicht behandelt");
    if (editor->isTabFocusVisibleForTest()
        || editor->getTabFocusTargetForTest() != nullptr)
        fail ("Esc loescht den Fokusring nicht");

    // 4) Dialogs and overlays trap Tab.
    editor->closeOverlaysForTest();
    if (! editor->openPresetDialogForTest())
        fail ("Preset-Dialog oeffnet nicht");
    else
    {
        auto* dialogRoot = editor->getTabFocusRootForTest();
        if (dialogRoot == nullptr || dialogRoot == editor.get())
            fail ("Preset-Dialog: falscher Fokus-Root");
        else
        {
            std::vector<juce::Component*> dialogTargets;
            bool sawEditor = false;
            bool sawButton = false;
            for (int i = 0; i < 40; ++i)
            {
                pressKey (juce::KeyPress::tabKey);
                auto* target = editor->getTabFocusTargetForTest();
                if (target == nullptr)
                {
                    fail ("Preset-Dialog: kein Fokusziel");
                    break;
                }
                if (! isDescendant (target, dialogRoot))
                    fail ("Preset-Dialog: Fokus verlaesst den Dialog");
                checkA11yLabel (target, "Preset-Dialog");
                sawEditor = sawEditor
                            || dynamic_cast<juce::TextEditor*> (target) != nullptr;
                sawButton = sawButton
                            || dynamic_cast<juce::Button*> (target) != nullptr;
                if (! dialogTargets.empty() && target == dialogTargets.front())
                    break;
                dialogTargets.push_back (target);
            }
            if (! sawEditor) fail ("Preset-Dialog: Name-Feld nicht in Tab-Reihenfolge");
            if (! sawButton) fail ("Preset-Dialog: Buttons nicht in Tab-Reihenfolge");
            if (dialogTargets.size() < 2)
                fail ("Preset-Dialog: zu wenige Tab-Ziele");
            // Existing dialog Escape still cancels when sent to the dialog.
            dialogRoot->keyPressed (juce::KeyPress (juce::KeyPress::escapeKey));
            if (dialogRoot->isVisible())
                fail ("Preset-Dialog: Esc schliesst den Dialog nicht");
        }
    }
    editor->closeOverlaysForTest();

    if (! editor->openMissingSampleOverlayForTest())
        fail ("Missing-Samples-Overlay oeffnet nicht");
    else
    {
        auto* overlayRoot = editor->getTabFocusRootForTest();
        if (overlayRoot == nullptr || overlayRoot == editor.get())
            fail ("Missing-Samples-Overlay: falscher Fokus-Root");
        else
        {
            std::vector<juce::Component*> overlayTargets;
            for (int i = 0; i < 20; ++i)
            {
                pressKey (juce::KeyPress::tabKey);
                auto* target = editor->getTabFocusTargetForTest();
                if (target == nullptr)
                {
                    fail ("Missing-Samples-Overlay: kein Fokusziel");
                    break;
                }
                if (! isDescendant (target, overlayRoot))
                    fail ("Missing-Samples-Overlay: Fokus verlaesst das Overlay");
                checkA11yLabel (target, "Missing-Samples-Overlay");
                if (! overlayTargets.empty() && target == overlayTargets.front())
                    break;
                overlayTargets.push_back (target);
            }
            if (overlayTargets.empty())
                fail ("Missing-Samples-Overlay: keine Tab-Ziele");
        }
    }
    editor->closeOverlaysForTest();

    // Open preset browser owns the keyboard (arrow/Enter/Esc) and traps Tab.
    if (! editor->openPresetBrowserForTest())
        fail ("Preset-Browser oeffnet nicht");
    else
    {
        editor->clearTabFocusForTest();
        if (! pressKey (juce::KeyPress::tabKey))
            fail ("Tab im offenen Preset-Browser nicht abgefangen");
        if (editor->getTabFocusTargetForTest() != nullptr)
            fail ("Fokusring wandert hinter offenen Preset-Browser");

        auto* browser = findComponentIf<polyui::BrowserPopup> (
            *editor, [] (polyui::BrowserPopup*) { return true; });
        if (browser == nullptr)
            fail ("Preset-Browser-Komponente nicht gefunden");
        else
        {
            const bool down = browser->keyPressed (
                juce::KeyPress (juce::KeyPress::downKey));
            const bool up = browser->keyPressed (
                juce::KeyPress (juce::KeyPress::upKey));
            if (! down || ! up)
                fail ("Preset-Browser: Pfeiltasten nicht mehr behandelt");
            const bool esc = browser->keyPressed (
                juce::KeyPress (juce::KeyPress::escapeKey));
            if (! esc)
                fail ("Preset-Browser: Esc nicht mehr behandelt");
        }
    }
    editor->closeOverlaysForTest();

    std::cout << "Fokus/A11y: " << page0Targets.size()
              << " Hauptziele, 5 Seiten, Dialoge/Overlays getestet, "
              << (errors == 0 ? "OK." : "FEHLER.") << "\n";
    return errors;
}

int runMcpTest()
{
    bool ok = true;
    const auto check = [&ok] (bool condition, const char* label)
    {
        if (! condition)
        {
            ok = false;
            std::cout << "FAIL " << label << "\n";
        }
    };

    auto proc = std::make_unique<SchlagAudioProcessor>();
    SchlagMcp mcp (*proc);

    auto call = [&mcp] (const char* name, const char* json)
    {
        return mcp.handleToolForTests (name, juce::JSON::parse (json));
    };

    auto r = call ("get_info", "{}");
    check (! r.isError && r.structured["product"].toString() == "SCHLAG",
           "schlag get_info");

    r = call ("list_parameters", "{\"filter\":\"p88\"}");
    const auto* params = r.structured["parameters"].getArray();
    check (! r.isError && params != nullptr && params->size() >= 1,
           "schlag list_parameters filter");

    r = call ("set_parameter", "{\"id\":\"p88\",\"value\":90}");
    check (! r.isError && (bool) r.structured["ok"]
               && std::abs (proc->getAPVTS().getRawParameterValue ("p88")->load()
                            - 90.0f) < 1.0f,
           "schlag set_parameter p88");

    r = call ("set_parameters",
              "{\"parameters\":{\"masterVolume\":75,\"p50\":110}}");
    check (! r.isError && (bool) r.structured["ok"]
               && std::abs (proc->getAPVTS().getRawParameterValue ("masterVolume")->load()
                            - 75.0f) < 1.0f,
           "schlag set_parameters batch");

    r = call ("list_presets", "{}");
    const auto* presets = r.structured["presets"].getArray();
    // Init Kit + embedded factory/library kits; user presets in
    // Documents/SCHLAG are optional and must not be required for the check.
    check (! r.isError && presets != nullptr
               && (int) presets->size() == (int) r.structured["count"]
               && (int) r.structured["count"] >= 1 + (int) schlagpreset::kKitCount,
           "schlag list_presets");

    r = call ("load_preset", "{\"name\":\"Init Kit\"}");
    check (! r.isError && (bool) r.structured["loaded"],
           "schlag load_preset Init Kit");

    r = call ("list_pattern_projects", "{}");
    check (! r.isError && r.structured["projects"].getArray() != nullptr
               && (int) r.structured["count"] > 0,
           "schlag list_pattern_projects");

    r = call ("get_pattern", "{\"index\":0}");
    check (! r.isError && r.structured["tracks"].getArray() != nullptr
               && r.structured["tracks"].getArray()->size() == 7,
           "schlag get_pattern");

    r = call ("set_pattern_step",
              "{\"pattern\":5,\"track\":0,\"step\":8,\"on\":true,"
              "\"velocity\":111,\"note\":48,\"prob\":85,\"flam\":2,"
              "\"shift\":1,\"dest1\":37,\"value1\":64}");
    check (! r.isError && (bool) r.structured["changed"]
               && (bool) r.structured["stepData"]["on"]
               && (int) r.structured["stepData"]["velocity"] == 111
               && (int) r.structured["stepData"]["note"] == 48
               && (int) r.structured["stepData"]["prob"] == 85
               && r.structured["stepData"]["dest"].getArray() != nullptr
               && r.structured["stepData"]["dest"].getArray()->size() == 2
               && (int) r.structured["stepData"]["dest"].getArray()
                      ->getReference (0)
                      == 37,
           "schlag set_pattern_step");

    r = call ("get_pattern", "{\"index\":5}");
    if (! r.isError && r.structured["tracks"].getArray() != nullptr
        && r.structured["tracks"].getArray()->size() == 7)
    {
        const auto& track0 =
            (*r.structured["tracks"].getArray()) [0];
        const auto& step8 = (*track0["steps"].getArray()) [8];
        check ((bool) step8["on"]
                   && (int) step8["velocity"] == 111
                   && (int) step8["note"] == 48,
               "schlag set_pattern_step persisted in get_pattern");
    }
    else
    {
        check (false, "schlag get_pattern after step edit");
    }

    r = call ("set_pattern_track",
              "{\"pattern\":5,\"track\":2,\"length\":12,"
              "\"euclid\":{\"length\":12,\"steps\":5,\"rotation\":1}}");
    check (! r.isError && (bool) r.structured["changed"]
               && (int) r.structured["length"] == 12
               && r.structured["onSteps"].getArray() != nullptr
               && r.structured["onSteps"].getArray()->size() == 5,
           "schlag set_pattern_track euclid");

    r = call ("set_pattern",
              "{\"pattern\":5,\"action\":\"transpose\",\"semitones\":12}");
    check (! r.isError && r.structured["summary"].isObject(),
           "schlag set_pattern transpose");

    r = call ("set_pattern", "{\"pattern\":5,\"action\":\"shuffle\",\"value\":20}");
    check (! r.isError
               && (int) r.structured["summary"]["shuffle"] == 20,
           "schlag set_pattern shuffle");

    r = call ("set_active_pattern", "{\"index\":3,\"immediate\":true}");
    check (! r.isError && (int) r.structured["requested"] == 3,
           "schlag set_active_pattern");

    r = call ("get_mutes", "{}");
    check (! r.isError && r.structured["tracks"].getArray() != nullptr
               && r.structured["tracks"].getArray()->size() == 7,
           "schlag get_mutes");

    r = call ("set_track_mute", "{\"track\":4,\"muted\":true}");
    check (! r.isError && (bool) r.structured["muted"]
               && proc->isTrackMuted (4),
           "schlag set_track_mute");

    r = call ("set_transport_playing", "{\"playing\":true}");
    check (! r.isError && proc->isTransportPlaying(),
           "schlag set_transport_playing");

    r = call ("set_recording", "{\"on\":true}");
    check (! r.isError && proc->isRecording(),
           "schlag set_recording");

    r = call ("trigger_voice", "{\"voice\":2,\"velocity\":99}");
    check (! r.isError && (bool) r.structured["triggered"]
               && (int) r.structured["voice"] == 2,
           "schlag trigger_voice");

    r = call ("note_on", "{\"note\":36,\"velocity\":100}");
    check (! r.isError && (bool) r.structured["sent"],
           "schlag note_on");

    r = call ("note_off", "{\"note\":36}");
    check (! r.isError && (bool) r.structured["sent"],
           "schlag note_off");

    r = call ("all_notes_off", "{}");
    check (! r.isError && (bool) r.structured["ok"],
           "schlag all_notes_off");

    std::cout << "schlag mcp check " << (ok ? "OK" : "FAILED") << "\n";
    return ok ? 0 : 1;
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI juceInit;

    const juce::String mode = argc > 1 ? juce::String (argv[1]) : juce::String ("--engine");

    if (mode == "--engine")
        return runEngineSmoke();

    if (mode == "--skipbench")
        return runSkipBench();

    if (mode == "--graphs")
        return runGraphsTest();

    if (mode == "--check-mcp")
        return runMcpTest();

    if (mode == "--smoke")
    {
        const juce::String out = argc > 2 ? juce::String (argv[2]) : juce::String ("-");
        const int note = argc > 3 ? std::atoi (argv[3]) : 36;
        return runSmoke (out, note);
    }

    if (mode == "--multiinstance")
        return runMultiInstance();

    if (mode == "--seq")
    {
        const juce::String out = argc > 2 ? juce::String (argv[2]) : juce::String ("-");
        const double bpm = argc > 3 ? std::atof (argv[3]) : 120.0;
        return runSeq (out, bpm);
    }

    if (mode == "--state")
        return runStateTest();

    if (mode == "--seqedit")
        return runSeqEditTest();

    if (mode == "--meter")
        return runMeter();

    if (mode == "--hihat")
        return runHiHatTest();

    if (mode == "--fx")
        return runFxTest();

    if (mode == "--resize")
        return runResizeTest();

    if (mode == "--morph")
        return runMorphTest();

    if (mode == "--voiceclip")
        return runVoiceClipTest();

    if (mode == "--midiinput")
        return runMidiInputTest();

    if (mode == "--engines")
        return runVoiceEngineTest();

    if (mode == "--enginesnap")
    {
        const juce::String out = argc > 2 ? juce::String (argv[2])
                                          : juce::String ("enginesnap.png");
        const int slot = argc > 3 ? std::atoi (argv[3]) : 0;
        const int engine = argc > 4 ? std::atoi (argv[4]) : 3;
        auto proc = std::make_unique<SchlagAudioProcessor>();
        SchlagEditorComponent editor (proc->getAPVTS(), 0, proc.get());
        editor.setSize (editor.getWidth(), editor.getHeight());
        editor.setVoiceEngine (slot, engine);
        editor.setVoice (slot);
        const auto image = editor.createComponentSnapshot (editor.getLocalBounds());
        juce::File (out).deleteFile();
        if (auto stream = juce::File (out).createOutputStream())
            juce::PNGImageFormat().writeImageToStream (image, *stream);
        return 0;
    }

    if (mode == "--seq64snap")
    {
        // Preview the 4-bar (64-column) sequencer grid.
        const juce::String out = argc > 2 ? juce::String (argv[2])
                                          : juce::String ("seq64.png");
        const int theme = argc > 3 ? std::atoi (argv[3]) : polytheme::themeMidDark;
        auto proc = std::make_unique<SchlagAudioProcessor>();
        if (auto* model = proc->getPatternModel())
        {
            std::lock_guard<std::mutex> lock (model->getMutex());
            auto& pat = model->pattern (0);
            for (int t = 0; t < schlag::kNumTracks; ++t)
                schlag::setTrackLength (pat, t, 64);
        }
        SchlagEditorComponent editor (proc->getAPVTS(), 0, proc.get());
        editor.setSize (editor.getWidth(), editor.getHeight());
        editor.setTheme (theme);
        editor.setPage (2);
        const auto image = editor.createComponentSnapshot (editor.getLocalBounds());
        juce::File (out).deleteFile();
        if (auto stream = juce::File (out).createOutputStream())
            juce::PNGImageFormat().writeImageToStream (image, *stream);
        return 0;
    }

    if (mode == "--enginesnapshot")
    {
        // Snapshots with mixed per-slot engines for LFO destinations, FX
        // sends, SEQ lanes/locks and the Morph page.
        const juce::String prefix = argc > 2 ? juce::String (argv[2])
                                             : juce::String ("enginesnap");
        auto proc = std::make_unique<SchlagAudioProcessor>();
        auto& st = proc->getAPVTS();
        SchlagEditorComponent editor (st, 0, proc.get());
        editor.setSize (editor.getWidth(), editor.getHeight());
        editor.setTheme (polytheme::themeMidDark);
        editor.setVoiceEngine (0, schlag::voiceEngineHiHat);
        editor.setVoiceEngine (1, schlag::voiceEngineSnare);
        editor.setVoiceEngine (2, schlag::voiceEngineCymbal);
        editor.setVoiceEngine (3, schlag::voiceEngineDrum);
        editor.setVoiceEngine (4, schlag::voiceEngineCymbal);
        editor.setVoiceEngine (5, schlag::voiceEngineSnare);
        const int noiseMix = schlag::modTargetChoiceForParam (
            1, schlag::slotRoleParamIndex (1, 4));
        if (auto* p = dynamic_cast<juce::AudioParameterChoice*> (
                st.getParameter ("p168")))
            p->setValueNotifyingHost (p->convertTo0to1 ((float) noiseMix));
        editor.setVoice (1);
        auto save = [&editor] (const juce::String& out)
        {
            const auto image = editor.createComponentSnapshot (
                editor.getLocalBounds());
            juce::File (out).deleteFile();
            if (auto stream = juce::File (out).createOutputStream())
                juce::PNGImageFormat().writeImageToStream (image, *stream);
        };
        save (prefix + "_voice.png");
        editor.setPage (1);
        save (prefix + "_fx.png");
        editor.setPage (2);
        save (prefix + "_seq.png");
        editor.setPage (3);
        save (prefix + "_morph.png");
        return 0;
    }

    if (mode == "--morphdisplay")
        return runMorphDisplayTest();

    if (mode == "--presets")
        return runPresetsTest();

    if (mode == "--catalyst")
        return runCatalystTest();

    if (mode == "--presetbrowser")
        return runPresetBrowserTest (argc > 2 ? juce::String (argv[2]) : juce::String());

    if (mode == "--audit-interaction")
        return runInteractionAudit (argc > 2 ? juce::String (argv[2]) : juce::String()) == 0
                   ? 0
                   : 1;

    if (mode == "--import-lxr01")
    {
        if (argc < 3)
        {
            std::cout << "usage: SCHLAGRender --import-lxr01 <sourceFolder> [destinationSubfolder]\n";
            return 1;
        }
        return runImportLxr01 (juce::String (argv[2]),
                               argc > 3 ? juce::String (argv[3]) : juce::String());
    }

    if (mode == "--idle")
    {
        const juce::String scenario = argc > 2 ? juce::String (argv[2]) : juce::String ("processor");
        return runIdle (scenario);
    }

    if (mode == "--check-audio-safety")
    {
        const bool quick = argc > 2 && juce::String (argv[2]) == "quick";
        return runAudioSafetyTest (quick);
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
