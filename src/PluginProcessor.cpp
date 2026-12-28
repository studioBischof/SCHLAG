#include "PluginProcessor.h"

#include "McpControl.h"

#include "PluginEditor.h"
#include "SchlagData.h"
#include "SchlagParameters.h"

#include "model/GuiState.h"
#include "model/Morph.h"
#include "model/SampleLibrary.h"
#include "model/SampleRefs.h"
#include "model/RandomKit.h"
#include "model/Routing.h"
#include "model/VoiceDestinations.h"
#include "model/VoiceEngines.h"
#include "model/VoiceGroups.h"

#include "lxr_bridge.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>

namespace
{
// ENTROPIA MOD FX settings that map 1:1 to the engine (Engine-Ids siehe lxr_bridge.h).
// Every FX page parameter has an engine counterpart (fxVerbType, fxDriveBias and
// fxCompKnee had none and were removed).
struct FxEntry
{
    const char* id;
    uint16_t fxId;
    bool choice;
};

const FxEntry kFxEntries[] = {
    { "fxDelayType", LXR_FX_DELAY_TYPE, true },
    { "fxDelaySync", LXR_FX_DELAY_SYNC, true },
    { "fxDelayTime", LXR_FX_DELAY_TIME, false },
    { "fxDelayRange", LXR_FX_DELAY_RANGE, false },
    { "fxDelayTone", LXR_FX_DELAY_TONE, false },
    { "fxDelayFeedback", LXR_FX_DELAY_FEEDBACK, false },
    { "fxDelayReturn", LXR_FX_DELAY_RETURN, false },
    { "fxVerbSize", LXR_FX_VERB_SIZE, false },
    { "fxVerbDecay", LXR_FX_VERB_DECAY, false },
    { "fxVerbTone", LXR_FX_VERB_TONE, false },
    { "fxVerbVariation", LXR_FX_VERB_VARIATION, false },
    { "fxVerbReturn", LXR_FX_VERB_RETURN, false },
    { "fxRingWave", LXR_FX_RING_WAVE, true },
    { "fxRingFreq", LXR_FX_RING_FREQ, false },
    { "fxRingReturn", LXR_FX_RING_RETURN, false },
    { "fxRingLfoWave", LXR_FX_RING_LFO_WAVE, true },
    { "fxRingLfoRate", LXR_FX_RING_LFO_RATE, false },
    { "fxRingLfoDepth", LXR_FX_RING_LFO_DEPTH, false },
    { "fxRingLfoSync", LXR_FX_RING_LFO_SYNC, true },
    { "fxDriveType", LXR_FX_DRIVE_TYPE, true },
    { "fxDriveAmount", LXR_FX_DRIVE, false },
    { "fxDriveColor", LXR_FX_DRIVE_COLOR, false },
    { "fxDriveTone", LXR_FX_DRIVE_TONE, false },
    { "fxDriveLevel", LXR_FX_DRIVE_LEVEL, false },
    { "fxDriveMix", LXR_FX_DRIVE_MIX, false },
    { "fxCompRatio", LXR_FX_COMP_RATIO, true },
    { "fxCompAttack", LXR_FX_COMP_ATTACK, false },
    { "fxCompRelease", LXR_FX_COMP_RELEASE, false },
    { "fxCompThresh", LXR_FX_COMP_THRESH, false },
    { "fxCompGain", LXR_FX_COMP_GAIN, false },
    { "fxCompMix", LXR_FX_COMP_MIX, false },
    { "fxFilter", LXR_FX_FILTER, false },
    { "fxFilterReso", LXR_FX_FILTER_RESO, false },
};

// Number of 64-frame engine updates needed for a SlopeEg2 ramp (increment
// per update from slopeEg2_calcTime) to cross its full 0..1 range, matching
// the step-wise simulation behind the AEG graph.
double envelopeRampSteps (double increment) noexcept
{
    if (! (increment > 0.0))
        return 0.0;
    return std::max (1.0, std::ceil (1.0 / increment - 1.0e-9));
}

// Time since trigger (seconds) for an active SlopeEg2 envelope stage, using
// the same step model as visualcurves::aegGraph so the playhead sits on the
// drawn curve.
float envelopeDisplayTimeSeconds (const LxrEngine::EnvelopeInfo& info) noexcept
{
    constexpr double dt = (double) LxrEngine::kBlockFrames / LxrEngine::kEngineRate;
    const double attackSteps = envelopeRampSteps (info.attack);
    const double repeatCycleSteps = attackSteps + 1.0;
    double steps = 0.0;

    switch (info.state)
    {
        case 1: // EG_A (attack)
            steps = info.attack > 0.0
                        ? juce::jlimit (0.0, attackSteps, info.value / info.attack)
                        : 0.0;
            break;

        case 2: // EG_D (decay)
        {
            const double start = info.repeat > 0
                                     ? (double) info.repeat * repeatCycleSteps
                                     : attackSteps;
            const double within =
                info.decay > 0.0
                    ? std::max (0.0, (1.0 - info.value) / info.decay)
                    : 0.0;
            steps = start + std::min (within,
                                      envelopeRampSteps (info.decay) + 1.0);
            break;
        }

        case 3: // EG_REPEAT
        {
            const int repeat = juce::jlimit (0, 255, (int) info.repeat);
            const int remaining = juce::jlimit (0, repeat, (int) info.repeatCnt);
            const int done = repeat - remaining;
            const double inCycle =
                info.attack > 0.0
                    ? juce::jlimit (0.0, attackSteps,
                                    (1.0 - info.value) / info.attack)
                    : 0.0;
            steps = (double) done * repeatCycleSteps + inCycle;
            break;
        }

        default:
            steps = 0.0;
            break;
    }

    return (float) (steps * dt);
}

} // namespace

SchlagAudioProcessor::SchlagAudioProcessor()
    : AudioProcessor (BusesProperties()
          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)
          .withOutput ("Drum 1", juce::AudioChannelSet::mono(), false)
          .withOutput ("Drum 2", juce::AudioChannelSet::mono(), false)
          .withOutput ("Drum 3", juce::AudioChannelSet::mono(), false)
          .withOutput ("Snare", juce::AudioChannelSet::mono(), false)
          .withOutput ("Cymbal", juce::AudioChannelSet::mono(), false)
          .withOutput ("Hihat", juce::AudioChannelSet::mono(), false)),
      apvts (*this, &undoManager, "PARAMETERS", schlag::createParameterLayout())
{
    constexpr int kTotalFx = 64;

    for (const auto& p : mockParams())
    {
        const juce::String id = "p" + juce::String (p.index);
        auto* ptr = apvts.getRawParameterValue (id);
        if (ptr == nullptr)
            continue;
        // Raw values: choices store the choice index, offset ints store value - offset.
        const int offset = (p.kind == 1) ? p.offset : 0;
        lxrParams.push_back ({ ptr, (uint16_t) p.index, offset, &p,
                               schlag::roleOwnerSlotOfParam (p.index) });
    }

    // The voice mixer faders are the kit's per-voice volume parameters
    // (p88..p93) and reach the engine through lxrParams above.

    masterVolumePtr = apvts.getRawParameterValue ("masterVolume");
    masterTunePtr = apvts.getRawParameterValue ("masterTune");
    morphPtr = apvts.getRawParameterValue ("morph");
    fxOnPtr = apvts.getRawParameterValue ("fxOn");
    seqOnPtr = apvts.getRawParameterValue ("seqOn");
    seqSyncPtr = apvts.getRawParameterValue ("seqSync");
    noteLockPtr = apvts.getRawParameterValue ("noteLock");
    morphKitBPtr = apvts.getRawParameterValue ("morphKitB");
    for (int i = 0; i < 6; ++i)
        voiceMorphPtrs[(size_t) i] = apvts.getRawParameterValue ("voiceMorph" + juce::String (i + 1));
    sentVoiceMorphRaw.fill (-1);
    for (int slot = 0; slot < 6; ++slot)
    {
        auto& runtime = voiceEngineRuntime[(size_t) slot];
        runtime.engine = apvts.getRawParameterValue (schlag::voiceEngineParamId (slot));
        for (int role = 0; role < 7; ++role)
        {
            auto& r = runtime.roles[(size_t) role];
            r.wave = apvts.getRawParameterValue (schlag::voiceRoleWaveId (slot, role));
            r.intValue = apvts.getRawParameterValue (schlag::voiceRoleIntId (slot, role));
            if (role == 6)
                r.mode = apvts.getRawParameterValue (schlag::voiceRoleModeId (slot));
        }
    }
    sentVoiceEngines.fill (-1);
    presetManager.onMorphTargetChanged = [this] { updatePresetMorphTargetFromState(); };
    updatePresetMorphTargetFromState();
    midiStartNotePtr = apvts.getRawParameterValue ("midiStartNote");
    midiPadKeyLayoutPtr = apvts.getRawParameterValue ("midiPadKeyLayout");
    midiOutPtr = apvts.getRawParameterValue ("midiOut");
    for (int i = 0; i < 6; ++i)
        voiceOutPtrs[(size_t) i] = apvts.getRawParameterValue ("voiceOut" + juce::String (i + 1));

    for (const auto& e : kFxEntries)
    {
        if (auto* ptr = apvts.getRawParameterValue (e.id))
            fxPtrs.push_back ({ ptr, e.fxId, e.choice });
    }

    // 18 send parameters: bus 0 Delay, 1 Ring, 2 Verb x voice 0..5 -> LXR_FX_SEND + bus * 6 + voice.
    {
        const char* busIds[3] = { "sendDelay", "sendRing", "sendVerb" };
        for (int bus = 0; bus < 3; ++bus)
            for (int voice = 0; voice < 6; ++voice)
                if (auto* ptr = apvts.getRawParameterValue (juce::String (busIds[bus]) + juce::String (voice + 1)))
                    fxPtrs.push_back ({ ptr, (uint16_t) (LXR_FX_SEND + bus * 6 + voice), false });
    }

    sentFx.fill (std::numeric_limits<float>::quiet_NaN());
    resetSentState();

    // The resampler maps host time n to engine time n*step - 1 sample; report
    // that one-sample delay so the host can compensate it.
    setLatencySamples (1);

    // Remembered Settings-page values (theme lives with the editor).
    // Headless test binaries disable this so they stay independent of the
    // user's Documents/SCHLAG/ui/gui-state.json.
   #if ! defined (SCHLAG_DISABLE_SAVED_UI_SETTINGS)
    schlag::loadSavedSettings (apvts);
   #endif

    // Start a fresh instance with the Init Kit pattern already in the
    // sequencer. Host state restores replace the pattern slots and kit map.
    if (const auto locations = presetManager.getPatternLocationsForPreset (0);
        ! locations.empty()
        && presetManager.loadProjectPatterns (locations.front().project, patternModel))
    {
        patternModel.clearHistory();
    }

    apvts.addParameterListener ("morphKitA", this);

    mcp = std::make_unique<SchlagMcp> (*this);
   #if ! defined (SCHLAG_DISABLE_SAVED_UI_SETTINGS)
    if (schlag::loadGuiStateInt ("mcpEnabled", 0) != 0)
        mcp->setEnabled (true);
   #endif
}

SchlagAudioProcessor::~SchlagAudioProcessor()
{
    cancelPendingUpdate();
    apvts.removeParameterListener ("morphKitA", this);
    mcp.reset();
}

bool SchlagAudioProcessor::setMcpEnabled (bool enabled)
{
    return mcp != nullptr && mcp->setEnabled (enabled);
}

bool SchlagAudioProcessor::isMcpRunning() const
{
    return mcp != nullptr && mcp->isEnabled();
}

juce::String SchlagAudioProcessor::getMcpStatusText() const
{
    return mcp != nullptr ? mcp->getStatusText() : juce::String();
}

juce::String SchlagAudioProcessor::getMcpUrl() const
{
    return mcp != nullptr ? mcp->getUrl() : juce::String();
}

void SchlagAudioProcessor::injectMcpMidiMessage (const juce::MidiMessage& message,
                                                 int sampleOffset)
{
    const juce::ScopedLock lock (mcpMidiLock);
    mcpPendingMidi.addEvent (message, juce::jmax (0, sampleOffset));
}

bool SchlagAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    if (layouts.getMainInputChannelSet() != juce::AudioChannelSet::disabled())
        return false;

    // Main stereo output (Ch1/2, always active) plus six optional mono
    // output buses, one per voice channel (Ch3..Ch8), that the host can
    // enable as additional multi-out chains. Any subset may be active;
    // inactive buses fold their voices back into the main stereo mix.
    const auto& outs = layouts.outputBuses;
    if (outs.size() != 7)
        return false;
    if (outs[0] != juce::AudioChannelSet::stereo())
        return false;
    for (int bus = 1; bus < 7; ++bus)
        if (outs[bus] != juce::AudioChannelSet::mono()
            && ! outs[bus].isDisabled())
            return false;
    return true;
}

void SchlagAudioProcessor::resetSentState()
{
    sentParams.fill (-1);
    sentFx.fill (std::numeric_limits<float>::quiet_NaN());
    sentFxMode = -1;
    sentBpm = -1;
    sentMutes = -1;
    sentRecord = -1;
    sentNoteLock = -1;
    sentMasterTune = 999;
    sentVoiceMorphRaw.fill (-1);
    sentVoiceEngines.fill (-1);
    sentSoloMask = -1;
}

void SchlagAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    currentSampleRate.store (sampleRate > 0.0 ? sampleRate : 48000.0, std::memory_order_release);
    currentBlockSize.store (samplesPerBlock, std::memory_order_release);

    const bool engineLoaded = engine.init();
    uploadSamplesToEngine();
    engine.setDirectMask (0);
    engine.resetMidiOut();
    pendingMidiOutCount = 0;
    lastMidiOutputEnabled = false;
    resampler.setHostRate (currentSampleRate.load (std::memory_order_acquire));
    resampler.onBlockRendered = [this] { captureScopeBlock(); };
    scopeSource.store (-1, std::memory_order_release);
    scopeWritePos.store (0, std::memory_order_release);
    scopeValidSamples.store (0, std::memory_order_release);
    scopeRevision.fetch_add (1, std::memory_order_acq_rel);
    for (int v = 0; v < 6; ++v)
    {
        aegDisplayTime[(size_t) v].store (-1.0f, std::memory_order_relaxed);
        aegDisplayLevel[(size_t) v].store (0.0f, std::memory_order_relaxed);
        voiceSpectrumWritePos[(size_t) v].store (0, std::memory_order_release);
        voiceSpectrumPeak[(size_t) v].store (0.0f, std::memory_order_relaxed);
        for (auto& sample : voiceSpectrumRing[(size_t) v])
            sample.store (0.0f, std::memory_order_relaxed);
    }
    voiceSpectrumRevision.store (0, std::memory_order_release);
    safetyStage.prepare (currentSampleRate.load (std::memory_order_acquire));
    clock = SeqClock();
    lastRawHostPpq = 0.0;
    hostSplitOffsetBeats = 0.0;
    lastHostBlockSamples = 0;
    haveLastHostPpq = false;

    // Voice level now comes from the kit's Volume parameters (p88..p93, the
    // VOICE MIXER faders); the firmware's fader gain stays at unity.
    for (uint8_t i = 0; i < 6; ++i)
        engine.setFader (i, 1.0f);

    // Drain the metering hook and start with dark voice-mixer LEDs.
    uint8_t drained[6] = {};
    engine.readVoiceLevels (drained);
    for (auto& lv : voiceLevels)
        lv.store (0.0f, std::memory_order_relaxed);
    outputLevel.store (0.0f, std::memory_order_relaxed);

    engineReady.store (false, std::memory_order_release);
    resetSentState();
    patternModel.markAllDirty();

    volumeSmoothed.reset (currentSampleRate.load (std::memory_order_acquire), 0.01);
    const float vol = masterVolumePtr != nullptr ? masterVolumePtr->load() / 100.0f : 0.8f;
    volumeSmoothed.setCurrentAndTargetValue (vol);

    internalBeat = 0.0;
    internalWasPlaying = false;
    recorded = false;
    engineReady.store (engineLoaded, std::memory_order_release);
}

void SchlagAudioProcessor::releaseResources()
{
    if (engineReady.load (std::memory_order_acquire))
        clock.stop (engine);
    resampler.onBlockRendered = nullptr;
    engineReady.store (false, std::memory_order_release);
}

void SchlagAudioProcessor::setRecording (bool on)
{
    recordingRequested.store (on, std::memory_order_release);
    patternModel.record.store (on, std::memory_order_release);
}

void SchlagAudioProcessor::setTrackMuted (int track, bool muted)
{
    if (track < 0 || track >= schlag::kNumTracks)
        return;
    const uint8_t bit = (uint8_t) (1u << track);
    if (muted)
        patternModel.mutes.fetch_or (bit, std::memory_order_acq_rel);
    else
        patternModel.mutes.fetch_and ((uint8_t) ~bit, std::memory_order_acq_rel);
}

bool SchlagAudioProcessor::isTrackMuted (int track) const
{
    if (track < 0 || track >= schlag::kNumTracks)
        return false;
    return (patternModel.mutes.load() & (1u << track)) != 0;
}

void SchlagAudioProcessor::triggerVoice (int voice, uint8_t velocity)
{
    if (voice < 0 || voice >= 7)
        return;
    pendingTriggers.fetch_or ((uint8_t) (1u << voice), std::memory_order_acq_rel);
}

void SchlagAudioProcessor::syncParameters()
{
    if (! engineReady.load (std::memory_order_acquire))
        return;

    const int masterTune = masterTunePtr != nullptr
                               ? (int) std::lround ((double) masterTunePtr->load())
                               : 0;
    if (sentMasterTune != masterTune)
    {
        sentMasterTune = masterTune;
        engine.setMasterTune (masterTune);
    }

    // Per-slot voice engines: send changed assignments before parameters and
    // resend every slot parameter after an engine rebuild.
    bool voiceEngineChanged = false;
    std::array<int, 6> activeEngines {};
    for (int slot = 0; slot < 6; ++slot)
    {
        const auto& runtime = voiceEngineRuntime[(size_t) slot];
        const int engineId = runtime.engine != nullptr
                                 ? std::clamp ((int) std::lround ((double) runtime.engine->load()),
                                               0, schlag::kNumVoiceEngines - 1)
                                 : schlag::stockVoiceEngine (slot);
        activeEngines[(size_t) slot] = engineId;
        if (sentVoiceEngines[(size_t) slot] != engineId)
        {
            sentVoiceEngines[(size_t) slot] = engineId;
            engine.setVoiceEngine ((uint8_t) slot, (uint8_t) engineId);
            voiceEngineChanged = true;
        }
    }
    if (voiceEngineChanged)
    {
        sentParams.fill (-1);
        sentVoiceMorphRaw.fill (-1);
    }

    const int morphPercent = morphPtr != nullptr ? (int) std::lround ((double) morphPtr->load()) : 0;

    // Per-voice morph amount: voiceMorphN (0..100 %) sets the engine baseline
    // (0..127 raw); step locks on the voice-morph destinations temporarily
    // override it inside the engine, so read the effective value back.
    // Voice morph always targets embedded Kit B; morphVoiceN only filters the
    // "I feel lucky" dice, never morphing itself.
    schlag::MorphContext ctx;
    ctx.voiceMask = 0x3f;
    const int global255 = schlag::morphAmount255 (morphPercent);
    ctx.globalAmount = (uint8_t) global255;
    if (morphKitBPtr != nullptr)
        ctx.kitB = schlag::embeddedPresetKitData ((int) std::lround ((double) morphKitBPtr->load()));
    for (int i = 0; i < 6; ++i)
    {
        const int depthPercent = voiceMorphPtrs[(size_t) i] != nullptr
                                     ? std::clamp ((int) std::lround ((double) voiceMorphPtrs[(size_t) i]->load()), 0, 100)
                                     : 0;
        const int16_t raw127 = (int16_t) std::clamp ((depthPercent * 127 + 50) / 100, 0, 127);
        if (sentVoiceMorphRaw[(size_t) i] != raw127)
        {
            sentVoiceMorphRaw[(size_t) i] = raw127;
            engine.setVoiceMorphBase ((uint8_t) i, (uint8_t) raw127);
        }
        const int effectiveRaw = std::clamp ((int) engine.voiceMorph ((uint8_t) i), 0, 127);
        ctx.voiceAmount[(size_t) i] =
            (uint8_t) std::clamp ((effectiveRaw * 255 + 63) / 127, 0, 255);
        ctx.targetPreset[(size_t) i] = 0;
    }

    for (const auto& p : lxrParams)
    {
        // Stock role parameters are only sent for stock engines; non-stock
        // engines take their seven role values from the alternate parameters.
        if (p.roleSlot >= 0
            && activeEngines[(size_t) p.roleSlot] != schlag::stockVoiceEngine (p.roleSlot))
            continue;
        const float raw = p.value->load();
        const int base = std::clamp ((int) std::lround ((double) raw) + p.offset, 0, 127);
        int v = base;
        if (p.def != nullptr && schlag::isLegacyOutputParam (p.def->index))
            v = schlag::legacyOutputStereo;
        else if (p.def != nullptr)
            v = schlag::morphContextValue (base, *p.def, ctx);
        if (sentParams[p.index] != (int16_t) v)
        {
            sentParams[p.index] = (int16_t) v;
            engine.setParam (p.index, (uint8_t) v);
        }
    }

    for (int slot = 0; slot < 6; ++slot)
    {
        const int engineId = activeEngines[(size_t) slot];
        if (engineId == schlag::stockVoiceEngine (slot))
            continue;
        const auto& runtime = voiceEngineRuntime[(size_t) slot];
        for (int role = 0; role < 7; ++role)
        {
            const auto kind = schlag::voiceRoleKind (engineId, role);
            if (kind == schlag::VoiceRoleKind::None)
                continue;
            const auto& r = runtime.roles[(size_t) role];
            std::atomic<float>* value = nullptr;
            int maxValue = 127;
            if (kind == schlag::VoiceRoleKind::Wave)
            {
                value = r.wave;
                maxValue = 253;
            }
            else if (kind == schlag::VoiceRoleKind::Mode)
            {
                value = r.mode;
                maxValue = 1;
            }
            else
            {
                value = r.intValue;
            }
            if (value == nullptr)
                continue;
            const int raw = std::clamp ((int) std::lround ((double) value->load()), 0, maxValue);
            const uint16_t engineIndex =
                (uint16_t) schlag::slotRoleParamIndex (slot, role);
            if (sentParams[engineIndex] != (int16_t) raw)
            {
                sentParams[engineIndex] = (int16_t) raw;
                engine.setParam (engineIndex, (uint8_t) raw);
            }
        }
    }

    // Voice mixer solo: any active solo silences every non-soloed voice via
    // the engine's per-voice fader (which also removes it from FX sends and
    // direct outputs), while the kit Volume parameters stay untouched.
    const int soloMask = (int) voiceSoloMask.load (std::memory_order_acquire);
    if (soloMask != sentSoloMask)
    {
        sentSoloMask = soloMask;
        for (int i = 0; i < 6; ++i)
        {
            const bool audible = soloMask == 0 || (soloMask & (1 << i)) != 0;
            engine.setFader ((uint8_t) i, audible ? 1.0f : 0.0f);
        }
    }

    for (const auto& f : fxPtrs)
    {
        const float raw = f.value->load();
        const float v = f.choice ? raw : raw / 127.0f;
        if (! (sentFx[f.fxId] == v)) // NaN-safe comparison
        {
            sentFx[f.fxId] = v;
            engine.fxSet (f.fxId, v);
        }
    }

    const int entropia = (fxOnPtr != nullptr && fxOnPtr->load() > 0.5f) ? 1 : 0;
    if (sentFxMode != entropia)
    {
        sentFxMode = entropia;
        engine.fxSetMode (entropia != 0);
    }
}

void SchlagAudioProcessor::syncSequencer (double bpm)
{
    if (! engineReady.load (std::memory_order_acquire))
        return;

    const int bpmInt = (int) std::lround (std::clamp (bpm, 1.0, 999.0));
    if (sentBpm != bpmInt)
    {
        sentBpm = bpmInt;
        engine.setBpm ((uint16_t) bpmInt);
    }

    const int noteLock = (noteLockPtr != nullptr && noteLockPtr->load() > 0.5f) ? 1 : 0;
    if (sentNoteLock != noteLock)
    {
        sentNoteLock = noteLock;
        patternModel.markAllDirty();
    }

    // takeDirty() clears the bits immediately; if the editor currently holds the
    // pattern lock, put them back and retry on the next block.
    const uint64_t dirty = patternModel.takeDirty();
    if (dirty != 0)
    {
        std::unique_lock<std::mutex> lock (patternModel.getMutex(), std::try_to_lock);
        if (lock.owns_lock())
        {
            for (int nr = 0; nr < schlag::kNumPatterns; ++nr)
            {
                if ((dirty & ((uint64_t) 1 << nr)) != 0)
                {
                    const auto& p = patternModel.pattern (nr);
                    if (noteLock != 0)
                    {
                        // Note Lock: every step plays at the loaded kit's pitch.
                        schlag::PatternBytes copy = p;
                        schlag::lockNotes (copy);
                        if (! engine.seqReadPattern ((uint8_t) nr, copy.data(), copy.size()))
                            patternModel.markDirty (nr);
                    }
                    else
                    {
                        if (! engine.seqReadPattern ((uint8_t) nr, p.data(), p.size()))
                            patternModel.markDirty (nr);
                    }
                }
            }
        }
        else
        {
            patternModel.markDirtyBits (dirty);
        }
    }

    bool immediate = false;
    const uint8_t request = patternModel.takeRequestWithMode (immediate);
    if (request != schlag::PatternModel::kNoSelect)
    {
        if (immediate)
            engine.seqSetPatternImmediate ((uint8_t) (request % schlag::kNumPatterns));
        else
            engine.seqSetPattern ((uint8_t) (request % schlag::kNumPatterns));
    }

    const int mutes = (int) patternModel.mutes.load (std::memory_order_acquire);
    if (sentMutes != mutes)
    {
        sentMutes = mutes;
        engine.seqSetMutes ((uint8_t) mutes);
    }

    const int record = patternModel.record.load (std::memory_order_acquire) ? 1 : 0;
    if (sentRecord != record)
    {
        sentRecord = record;
        engine.seqSetRecord (record != 0);
    }
}

void SchlagAudioProcessor::trigger (uint8_t voice, uint8_t note, uint8_t velocity)
{
    if (! engineReady.load (std::memory_order_acquire))
        return;
    engine.noteOn (voice, note, velocity);

    if (clock.isRunning() && patternModel.record.load (std::memory_order_acquire))
    {
        engine.seqRecord (voice, velocity, note);
        recorded = true;
    }
}

void SchlagAudioProcessor::handleMidiMessage (const juce::MidiMessage& message)
{
    if (!message.isNoteOn())
        return;

    const int channel = message.getChannel(); // 1-based
    const int note = message.getNoteNumber();
    const uint8_t vel = (uint8_t) std::clamp ((int) message.getVelocity(), 1, 127);
    auto publishFollowVoice = [this] (int engineVoice)
    {
        // UI voice pages 0..5: Hi-Hat open (engine voice 6) maps to Hi-Hat.
        midiFollowVoice.store (engineVoice >= 5 ? 5 : std::max (0, engineVoice),
                               std::memory_order_release);
    };

    if (channel == 1)
    {
        if (midiSoloEnabled.load (std::memory_order_acquire))
        {
            const int soloVoice = std::clamp (midiSoloVoice.load (std::memory_order_acquire), 0, 6);
            publishFollowVoice (soloVoice);
            trigger ((uint8_t) soloVoice, (uint8_t) note, vel);
            return;
        }

        // Channel 1 pads trigger the seven voices (DR1, DR2, DR3, SNR, CYM, CL HH, OP HH)
        // at kit pitch starting at the chosen start note C1..C4 (36/48/60/72). The layout
        // either maps 7 chromatic keys or only the white keys C D E F G A B.
        const int startChoice = midiStartNotePtr != nullptr
                                    ? juce::jlimit (0, 3, (int) std::lround (midiStartNotePtr->load()))
                                    : 0;
        const int startNote = 36 + 12 * startChoice;
        const bool whiteOnly = midiPadKeyLayoutPtr != nullptr && midiPadKeyLayoutPtr->load() > 0.5f;
        int voice = -1;
        const int off = note - startNote;
        if (! whiteOnly)
        {
            if (off >= 0 && off < 7)
                voice = off;
        }
        else
        {
            switch (off)
            {
                case 0:  voice = 0; break;
                case 2:  voice = 1; break;
                case 4:  voice = 2; break;
                case 5:  voice = 3; break;
                case 7:  voice = 4; break;
                case 9:  voice = 5; break;
                case 11: voice = 6; break;
                default: break;
            }
        }
        if (voice >= 0)
        {
            publishFollowVoice (voice);
            trigger ((uint8_t) voice, 60, vel);
        }
    }
    else if (channel >= 2 && channel <= 8)
    {
        publishFollowVoice (channel - 2);
        trigger ((uint8_t) (channel - 2), (uint8_t) note, vel);
    }
}

void SchlagAudioProcessor::publishSequencer()
{
    if (! engineReady.load (std::memory_order_acquire))
        return;

    std::array<uint8_t, schlag::kNumTracks> steps {};
    for (int t = 0; t < schlag::kNumTracks; ++t)
        steps[(size_t) t] = engine.seqStepIndex ((uint8_t) t);

    const uint8_t activePattern = engine.seqActivePattern();
    patternModel.publish (activePattern, engine.seqPendingPattern(),
                          clock.isRunning(), steps);
    patternModel.addFired (engine.takeTriggered());

    if (recorded)
    {
        std::unique_lock<std::mutex> lock (patternModel.getMutex(), std::try_to_lock);
        if (lock.owns_lock())
        {
            const uint8_t active = engine.seqActivePattern() % schlag::kNumPatterns;
            const uint8_t pending = engine.seqPendingPattern() % schlag::kNumPatterns;
            engine.seqWritePattern (active, patternModel.pattern (active).data());
            if (pending != active)
                engine.seqWritePattern (pending, patternModel.pattern (pending).data());
            recorded = false;
        }
    }
}

void SchlagAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages)
{
    juce::ScopedNoDenormals noDenormals;
    const int numSamples = buffer.getNumSamples();

    for (int ch = getTotalNumInputChannels(); ch < getTotalNumOutputChannels(); ++ch)
        buffer.clear (ch, 0, numSamples);

    if (! engineReady.load (std::memory_order_acquire) || numSamples <= 0)
    {
        buffer.clear();
        return;
    }

    // Merge MIDI injected through the MCP tools (note_on/note_off/all_notes_off).
    {
        const juce::ScopedTryLock lock (mcpMidiLock);

        if (lock.isLocked() && ! mcpPendingMidi.isEmpty())
        {
            for (const auto metadata : mcpPendingMidi)
                midiMessages.addEvent (metadata.getMessage(),
                                       juce::jlimit (0, numSamples - 1,
                                                     metadata.samplePosition));

            mcpPendingMidi.clear();
        }
    }

    if (forceSync.exchange (false, std::memory_order_acq_rel))
        resetSentState();

    // Settings sample import rescans the library on the message thread; push
    // the new sample pool into this engine instance before rendering.
    if (schlag::SampleLibrary::instance().generation() != sentSampleGeneration)
        uploadSamplesToEngine();

    // ---- transport / tempo
    double bpm = 120.0;
    bool hostPlaying = false;
    bool hostHasPpq = false;
    double hostBeat = 0.0;
    if (auto* ph = getPlayHead())
    {
        if (auto pos = ph->getPosition())
        {
            hostPlaying = pos->getIsPlaying();
            if (auto b = pos->getBpm())
                bpm = juce::jlimit (20.0, 300.0, *b);
            if (auto ppq = pos->getPpqPosition())
            {
                hostBeat = *ppq;
                hostHasPpq = true;
            }
        }
    }

    const double sampleRate = currentSampleRate.load (std::memory_order_acquire);
    double transportBeat = hostBeat;
    if (hostPlaying && hostHasPpq)
    {
        // CLAP can split one host block at parameter events while reporting
        // the same block-start PPQ to every part; carry the accumulated time
        // forward so the sequencer and FX clock do not restart on the second
        // part.
        if (haveLastHostPpq && std::abs (hostBeat - lastRawHostPpq) < 1.0e-9)
            hostSplitOffsetBeats += (double) lastHostBlockSamples * bpm / 60.0
                                    / juce::jmax (1.0, sampleRate);
        else
            hostSplitOffsetBeats = 0.0;
        transportBeat = hostBeat + hostSplitOffsetBeats;
        lastRawHostPpq = hostBeat;
        lastHostBlockSamples = numSamples;
        haveLastHostPpq = true;
    }
    else
    {
        hostSplitOffsetBeats = 0.0;
        lastHostBlockSamples = numSamples;
        haveLastHostPpq = false;
    }

    syncParameters();
    syncSequencer (bpm);

    const uint8_t pads = pendingTriggers.exchange (0, std::memory_order_acq_rel);
    for (int v = 0; v < 7; ++v)
        if ((pads & (1u << v)) != 0)
            trigger ((uint8_t) v, 60, 100);

    const bool seqEnabled = seqOnPtr != nullptr && seqOnPtr->load() > 0.5f;
    const bool midiOutputEnabled = midiOutPtr != nullptr && midiOutPtr->load() > 0.5f;
    const bool midiOutputWasEnabled = lastMidiOutputEnabled;
    lastMidiOutputEnabled = midiOutputEnabled;
    pendingMidiOutCount = 0;
    const bool seqSync = seqSyncPtr != nullptr && seqSyncPtr->load (std::memory_order_relaxed) > 0.5f;
    const bool hostTransport = seqSync && hostPlaying;
    const bool hostClock = hostTransport && hostHasPpq;
    const bool hostFallbackClock = hostTransport && ! hostHasPpq;
    const bool internalWant = internalPlaying.load (std::memory_order_acquire)
                              && ! hostTransport;
    const bool freeRunningClock = internalWant || hostFallbackClock;
    if (freeRunningClock && ! internalWasPlaying)
        internalBeat = 0.0;
    internalWasPlaying = freeRunningClock;

    const double beatsPerSample = bpm / 60.0 / sampleRate;
    double seqBeat = 0.0;
    bool hasSeqBeat = false;
    if (seqEnabled)
    {
        if (hostClock)
        {
            seqBeat = transportBeat;
            hasSeqBeat = true;
        }
        else if (freeRunningClock)
        {
            seqBeat = internalBeat;
            hasSeqBeat = true;
        }
    }

    const double fxBeat = hostClock ? transportBeat
                                    : (freeRunningClock ? internalBeat : -1.0);
    engine.fxClock (fxBeat, (float) bpm);

    if (hasSeqBeat)
        clock.beginBlock (engine, seqBeat);
    else
        clock.stop (engine);

    // ---- audio + MIDI
    const float targetVolume = masterVolumePtr != nullptr ? masterVolumePtr->load() / 100.0f : 0.8f;
    volumeSmoothed.setTargetValue (targetVolume);

    // Multi-Out: main stereo bus 0 (Ch1/2) plus six optional mono buses
    // 1..6 (Ch3..Ch8). A voice switched to Ch3..Ch8 in the Settings page
    // leaves the stereo mix and is written to its mono output bus. If that
    // bus is not enabled in the host, the voice falls back into the main
    // stereo mix so nothing is lost.
    struct OutputBus
    {
        float* left = nullptr;
        float* right = nullptr;
        bool active = false;
    };
    std::array<OutputBus, 7> outputBuses {};
    for (int busIndex = 0; busIndex < 7; ++busIndex)
    {
        auto* bus = getBus (false, busIndex);
        if (bus == nullptr || ! bus->isEnabled())
            continue;
        auto busBuffer = getBusBuffer (buffer, false, busIndex);
        if (busIndex == 0)
        {
            if (busBuffer.getNumChannels() >= 2)
            {
                outputBuses[0].left = busBuffer.getWritePointer (0);
                outputBuses[0].right = busBuffer.getWritePointer (1);
                outputBuses[0].active = true;
            }
        }
        else if (busBuffer.getNumChannels() >= 1)
        {
            outputBuses[(size_t) busIndex].left = busBuffer.getWritePointer (0);
            outputBuses[(size_t) busIndex].active = true;
        }
    }

    uint8_t directMask = 0;
    for (int v = 0; v < 6; ++v)
    {
        if (voiceOutPtrs[(size_t) v] != nullptr
            && voiceOutPtrs[(size_t) v]->load() > 0.5f
            && outputBuses[(size_t) (1 + v)].active)
            directMask |= (uint8_t) (1u << v);
    }
    engine.setDirectMask (directMask);

    float blockPeak = 0.0f;

    auto midiIt = midiMessages.begin();
    const auto midiEnd = midiMessages.end();
    juce::MidiMessageMetadata nextMidi;
    bool hasMidi = midiIt != midiEnd;
    if (hasMidi)
        nextMidi = *midiIt;

    for (int i = 0; i < numSamples; ++i)
    {
        while (hasMidi && nextMidi.samplePosition <= i)
        {
            handleMidiMessage (nextMidi.getMessage());
            ++midiIt;
            if (midiIt != midiEnd)
                nextMidi = *midiIt;
            else
                hasMidi = false;
        }

        if (hasSeqBeat)
            clock.advanceTo (engine, seqBeat + (double) i * beatsPerSample,
                             [] (LxrEngine&, int64_t) {});

        // Collect MIDI notes produced by the firmware sequencer during this
        // sample, keeping their offset for host MIDI output.
        uint8_t midiStatus = 0, midiData1 = 0, midiData2 = 0;
        while (engine.popMidiOut (midiStatus, midiData1, midiData2) != 0)
        {
            if (midiOutputEnabled
                && pendingMidiOutCount < (int) pendingMidiOut.size())
            {
                pendingMidiOut[(size_t) pendingMidiOutCount++] =
                    { midiStatus, midiData1, midiData2, i };
            }
        }

        const float gain = volumeSmoothed.getNextValue();
        const auto f = resampler.next (engine, directMask);
        float outL = (f[0] + f[2]) * gain;
        float outR = (f[1] + f[3]) * gain;
        outL = safetyStage.subsonicGuard (0, outL);
        outR = safetyStage.subsonicGuard (1, outR);
        safetyStage.softCeilingStereo (outL, outR);
        if (outputBuses[0].left != nullptr)
            outputBuses[0].left[i] = outL;
        if (outputBuses[0].right != nullptr)
            outputBuses[0].right[i] = outR;
        float samplePeak = std::max (std::abs (outL), std::abs (outR));

        for (int v = 0; v < 6; ++v)
        {
            if (! outputBuses[(size_t) (1 + v)].active)
                continue;
            float direct = ((directMask & (1u << v)) != 0)
                               ? f[(size_t) (4 + v)] * gain
                               : 0.0f;
            direct = safetyStage.subsonicGuard (2 + v, direct);
            direct = safetyStage.softCeilingMono (direct);
            outputBuses[(size_t) (1 + v)].left[i] = direct;
            samplePeak = std::max (samplePeak, std::abs (direct));
        }
        blockPeak = std::max (blockPeak, samplePeak);
    }

    while (hasMidi)
    {
        handleMidiMessage (nextMidi.getMessage());
        ++midiIt;
        if (midiIt != midiEnd)
            nextMidi = *midiIt;
        else
            hasMidi = false;
    }

    // Publish sequencer notes as host MIDI output. Input events were consumed
    // above and must not pass through as output.
    midiMessages.clear();
    if (midiOutputEnabled)
    {
        for (int m = 0; m < pendingMidiOutCount; ++m)
        {
            const auto& ev = pendingMidiOut[(size_t) m];
            const int channel = (ev.status & 0x0F) + 1;
            const uint8_t type = ev.status & 0xF0;
            if (type == 0x90 && ev.data2 > 0)
                midiMessages.addEvent (
                    juce::MidiMessage::noteOn (channel, (int) ev.data1,
                                               (juce::uint8) ev.data2),
                    ev.samplePosition);
            else if (type == 0x90 || type == 0x80)
                midiMessages.addEvent (
                    juce::MidiMessage::noteOff (channel, (int) ev.data1),
                    ev.samplePosition);
        }
    }
    else if (midiOutputWasEnabled)
    {
        // Turning MIDI output off must not leave hanging notes in the host.
        for (int channel = 1; channel <= 16; ++channel)
            midiMessages.addEvent (juce::MidiMessage::allNotesOff (channel), 0);
    }

    if (hasSeqBeat)
    {
        clock.endBlock (seqBeat + (double) numSamples * beatsPerSample);
        if (! hostClock)
            internalBeat += (double) numSamples * beatsPerSample;
    }

    publishSequencer();

    // Voice-mixer LEDs: peak per mixer voice over the engine blocks rendered in this host
    // block, then a time-based peak hold (~0.25 s release) so the editor's 20 Hz polling
    // cannot miss very short hits (e.g. DR3 with its short decay).
    uint8_t levels[6] = {};
    engine.readVoiceLevels (levels);
    const float release = std::exp (-(float) numSamples
                                    / (float) (currentSampleRate.load (std::memory_order_acquire) * 0.25));
    for (int i = 0; i < 6; ++i)
    {
        const float blockLevel = (float) levels[i] * (1.0f / 127.0f);
        const float held = std::max (blockLevel, voiceLevels[(size_t) i].load (std::memory_order_relaxed) * release);
        voiceLevels[(size_t) i].store (held, std::memory_order_relaxed);
    }

    // Header meter: master output peak after volume, with the same time-based release.
    const float heldOutput = std::max (blockPeak, outputLevel.load (std::memory_order_relaxed) * release);
    outputLevel.store (heldOutput, std::memory_order_relaxed);
}

// ---------------------------------------------------------------------------
// State: XML with a version field, the APVTS tree and the 64 patterns (base64)
// ---------------------------------------------------------------------------

void SchlagAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto root = std::make_unique<juce::XmlElement> ("SCHLAG");
    root->setAttribute ("version", 1);
    root->setAttribute ("activePattern", (int) patternModel.activePattern());
    root->setAttribute ("mutes", (int) patternModel.mutes.load (std::memory_order_acquire));

    // copyState() flushes pending parameter values into the tree first.
    auto paramsTree = apvts.copyState();
    schlag::samplerefs::updateSampleRefsProperty (paramsTree, true);
    if (auto paramsXml = paramsTree.createXml())
        root->addChildElement (paramsXml.release());

    // Copy the pattern bytes under the model lock, but encode/write XML outside it.
    juce::MemoryBlock blob ((size_t) schlag::kNumPatterns * (size_t) schlag::kPatternBytes);
    {
        std::lock_guard<std::mutex> lock (patternModel.getMutex());
        auto* dst = (uint8_t*) blob.getData();
        for (int nr = 0; nr < schlag::kNumPatterns; ++nr)
            std::memcpy (dst + (size_t) nr * schlag::kPatternBytes,
                         patternModel.pattern (nr).data(), schlag::kPatternBytes);
    }
    auto* patterns = root->createNewChildElement ("PATTERNS");
    patterns->addTextElement (blob.toBase64Encoding().toStdString());

    {
        // Kit-follow mapping for the 64 pattern slots (","-separated preset
        // indices, -1 = none); the embedded kit indices are stable.
        const auto kits = patternModel.getPatternKitPresets();
        juce::StringArray values;
        for (int nr = 0; nr < schlag::kNumPatterns; ++nr)
            values.add (juce::String (kits[(size_t) nr]));
        auto* kitNode = root->createNewChildElement ("PATTERN_KITS");
        kitNode->addTextElement (values.joinIntoString (",").toStdString());
    }

    copyXmlToBinary (*root, destData);
}

void SchlagAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto root = getXmlFromBinary (data, sizeInBytes);
    if (root == nullptr || ! root->hasTagName ("SCHLAG"))
        return;

    // Reject unknown state versions rather than silently misreading them.
    if (root->hasAttribute ("version") && root->getIntAttribute ("version", 1) != 1)
        return;

    // Validate/decode all payloads before touching the live state.
    juce::MemoryBlock patternsBlob;
    bool hasPatterns = false;
    int patternCount = 0;
    if (auto* patternsXml = root->getChildByName ("PATTERNS"))
    {
        if (! patternsBlob.fromBase64Encoding (patternsXml->getAllSubText().toStdString()))
            return;
        const size_t total = patternsBlob.getSize();
        if (total == 0 || (total % (size_t) schlag::kPatternBytes) != 0)
            return;
        patternCount = (int) std::min<size_t> ((size_t) schlag::kNumPatterns,
                                               total / (size_t) schlag::kPatternBytes);
        hasPatterns = true;
    }

    std::array<int, schlag::kNumPatterns> restoredKits {};
    restoredKits.fill (-1);
    bool hasKits = false;
    if (auto* kitsXml = root->getChildByName ("PATTERN_KITS"))
    {
        const auto text = kitsXml->getAllSubText().trim();
        juce::StringArray values;
        values.addTokens (text, ",", "");
        for (int nr = 0; nr < schlag::kNumPatterns && nr < values.size(); ++nr)
            restoredKits[(size_t) nr] = std::max (-1, values[nr].getIntValue());
        hasKits = true;
    }

    if (auto* paramsXml = root->getChildByName ("PARAMETERS"))
        if (auto tree = juce::ValueTree::fromXml (*paramsXml); tree.isValid())
        {
            // Name-based sample references: resolve against Documents/SCHLAG/samples.
            const bool hasEngines = schlag::stateHasVoiceEngineChoices (tree);
            schlag::samplerefs::resolveSampleRefsInStateTree (tree);
            // Replacing the state changes morphKitA too; that must not load the
            // Kit A preset over the restored parameter values.
            loadingState.store (true, std::memory_order_release);
            apvts.replaceState (tree);
            if (! hasEngines)
                schlag::resetVoiceEngineChoicesToStock (apvts);
            schlag::sanitizeDestinationsForAllEngines (apvts);
            // Retired per-voice output routes (including Stereo 2) -> Stereo 1.
            schlag::normalizeLegacyOutputs (apvts);
            loadingState.store (false, std::memory_order_release);
            updatePresetMorphTargetFromState();
        }

    if (hasPatterns)
    {
        {
            std::lock_guard<std::mutex> lock (patternModel.getMutex());
            const auto* src = (const uint8_t*) patternsBlob.getData();
            for (int nr = 0; nr < patternCount; ++nr)
                std::memcpy (patternModel.pattern (nr).data(),
                             src + (size_t) nr * (size_t) schlag::kPatternBytes,
                             (size_t) schlag::kPatternBytes);
        }
        patternModel.markAllDirty();
        patternModel.clearHistory();
        patternModel.setLoadedProject (-1);
    }
    if (hasKits)
        patternModel.setPatternKitPresets (restoredKits);

    if (root->hasAttribute ("mutes"))
    {
        const int mutes = root->getIntAttribute ("mutes", 0);
        if (mutes >= 0 && mutes <= 0x7f)
            patternModel.mutes.store ((uint8_t) mutes, std::memory_order_release);
    }

    if (root->hasAttribute ("activePattern"))
        patternModel.requestPattern (root->getIntAttribute ("activePattern", 0), true);

    forceSync.store (true, std::memory_order_release);
}

void SchlagAudioProcessor::setVoiceSolo (int voice, bool soloed)
{
    if (voice < 0 || voice >= 6)
        return;
    const uint8_t bit = (uint8_t) (1u << voice);
    if (soloed)
        voiceSoloMask.fetch_or (bit, std::memory_order_acq_rel);
    else
        voiceSoloMask.fetch_and ((uint8_t) ~bit, std::memory_order_acq_rel);
}

bool SchlagAudioProcessor::isVoiceSolo (int voice) const
{
    if (voice < 0 || voice >= 6)
        return false;
    return (voiceSoloMask.load (std::memory_order_acquire) & (1u << voice)) != 0;
}

void SchlagAudioProcessor::setMidiSolo (bool active)
{
    midiSoloEnabled.store (active, std::memory_order_release);
}

bool SchlagAudioProcessor::isMidiSoloActive() const
{
    return midiSoloEnabled.load (std::memory_order_acquire);
}

void SchlagAudioProcessor::setMidiSoloVoice (int engineVoice)
{
    midiSoloVoice.store (std::clamp (engineVoice, 0, 6), std::memory_order_release);
}

int SchlagAudioProcessor::takeMidiFollowVoice()
{
    return midiFollowVoice.exchange (-1, std::memory_order_acq_rel);
}

void SchlagAudioProcessor::setScopeSelection (int engineVoice, int mode)
{
    scopeSelectedVoice.store (std::clamp (engineVoice, 0, 5), std::memory_order_release);
    scopeSelectedMode.store (std::clamp (mode, 0, 2), std::memory_order_release);
}

std::uint64_t SchlagAudioProcessor::getScopeRevision() const
{
    return scopeRevision.load (std::memory_order_acquire);
}

int SchlagAudioProcessor::getScopeSource() const
{
    return scopeSource.load (std::memory_order_acquire);
}

double SchlagAudioProcessor::getScopeSampleRate() const
{
    const int mode = scopeSelectedMode.load (std::memory_order_acquire);
    return mode == 2 ? LxrEngine::kEngineRate / (double) LxrEngine::kBlockFrames
                     : LxrEngine::kEngineRate;
}

int SchlagAudioProcessor::readScopeSamples (float* dest, int maxSamples) const
{
    if (dest == nullptr || maxSamples <= 0)
        return 0;

    const int write = scopeWritePos.load (std::memory_order_acquire);
    const int valid = std::min (kScopeBufferSize,
                                scopeValidSamples.load (std::memory_order_acquire));
    const int count = std::min (maxSamples, valid);
    if (count <= 0)
        return 0;

    int start = write - count;
    if (start < 0)
        start += kScopeBufferSize;
    const int firstRun = std::min (count, kScopeBufferSize - start);
    for (int i = 0; i < firstRun; ++i)
        dest[i] = scopeRing[(size_t) (start + i)].load (std::memory_order_relaxed);
    for (int i = firstRun; i < count; ++i)
        dest[i] = scopeRing[(size_t) (i - firstRun)].load (std::memory_order_relaxed);
    return count;
}

bool SchlagAudioProcessor::getVoiceAegDisplay (int voice, float& timeSeconds,
                                               float& level) const
{
    if (voice < 0 || voice >= 6)
        return false;
    const float time = aegDisplayTime[(size_t) voice].load (std::memory_order_relaxed);
    if (! (time >= 0.0f))
        return false;
    timeSeconds = time;
    level = juce::jlimit (0.0f, 1.0f,
                          aegDisplayLevel[(size_t) voice].load (std::memory_order_relaxed));
    return true;
}

std::uint64_t SchlagAudioProcessor::getVoiceSpectrumRevision() const
{
    return voiceSpectrumRevision.load (std::memory_order_acquire);
}

float SchlagAudioProcessor::getVoiceSpectrumPeak (int voice) const
{
    if (voice < 0 || voice >= 6)
        return 0.0f;
    return voiceSpectrumPeak[(size_t) voice].load (std::memory_order_relaxed);
}

int SchlagAudioProcessor::readVoiceSpectrumSamples (int voice, float* dest,
                                                    int maxSamples) const
{
    if (voice < 0 || voice >= 6 || dest == nullptr || maxSamples <= 0)
        return 0;

    const int count = std::min (maxSamples, kVoiceSpectrumRingSize);
    const int write = voiceSpectrumWritePos[(size_t) voice].load (std::memory_order_acquire);
    int start = write - count;
    if (start < 0)
        start += kVoiceSpectrumRingSize;
    const int firstRun = std::min (count, kVoiceSpectrumRingSize - start);
    for (int i = 0; i < firstRun; ++i)
        dest[i] = voiceSpectrumRing[(size_t) voice][(size_t) (start + i)].load (
            std::memory_order_relaxed);
    for (int i = firstRun; i < count; ++i)
        dest[i] = voiceSpectrumRing[(size_t) voice][(size_t) (i - firstRun)].load (
            std::memory_order_relaxed);
    return count;
}

double SchlagAudioProcessor::getVoiceSpectrumSampleRate() const
{
    return LxrEngine::kEngineRate;
}

void SchlagAudioProcessor::captureVoiceAnimations()
{
    for (int v = 0; v < 6; ++v)
    {
        LxrEngine::EnvelopeInfo info;
        if (engine.getEnvelopeInfo ((uint8_t) v, info))
        {
            const bool active =
                info.state != 0
                && ! (info.state == 2 && info.value <= 0.0);
            const float level = juce::jlimit (
                0.0f, 1.0f, engine.getVoiceGain ((uint8_t) v));
            aegDisplayTime[(size_t) v].store (
                active ? envelopeDisplayTimeSeconds (info) : -1.0f,
                std::memory_order_relaxed);
            aegDisplayLevel[(size_t) v].store (active ? level : 0.0f,
                                               std::memory_order_relaxed);
        }
        else
        {
            aegDisplayTime[(size_t) v].store (-1.0f, std::memory_order_relaxed);
            aegDisplayLevel[(size_t) v].store (0.0f, std::memory_order_relaxed);
        }

        std::array<float, LxrEngine::kBlockFrames> block {};
        engine.getDirectBlock ((uint8_t) v, block.data());
        const int write =
            voiceSpectrumWritePos[(size_t) v].load (std::memory_order_relaxed);
        float blockPeak = 0.0f;
        for (int i = 0; i < LxrEngine::kBlockFrames; ++i)
        {
            const float sample = std::isfinite (block[(size_t) i])
                                     ? juce::jlimit (-1.5f, 1.5f, block[(size_t) i])
                                     : 0.0f;
            blockPeak = juce::jmax (blockPeak, std::abs (sample));
            voiceSpectrumRing[(size_t) v][(size_t) ((write + i)
                                                    & (kVoiceSpectrumRingSize - 1))]
                .store (sample, std::memory_order_relaxed);
        }
        voiceSpectrumPeak[(size_t) v].store (blockPeak, std::memory_order_relaxed);
        voiceSpectrumWritePos[(size_t) v].store (
            (write + LxrEngine::kBlockFrames) & (kVoiceSpectrumRingSize - 1),
            std::memory_order_release);
    }
    voiceSpectrumRevision.fetch_add (1, std::memory_order_acq_rel);
}

void SchlagAudioProcessor::captureScopeBlock()
{
    if (! engineReady.load (std::memory_order_acquire))
        return;

    captureVoiceAnimations();

    const int voice = std::clamp (scopeSelectedVoice.load (std::memory_order_relaxed), 0, 5);
    const int mode = std::clamp (scopeSelectedMode.load (std::memory_order_relaxed), 0, 2);
    const int source = mode * 6 + voice;
    if (scopeSource.exchange (source, std::memory_order_acq_rel) != source)
    {
        scopeWritePos.store (0, std::memory_order_release);
        scopeValidSamples.store (0, std::memory_order_release);
        scopeRevision.fetch_add (1, std::memory_order_acq_rel);
    }

    if (mode == 2)
    {
        const float lfo = engine.getLfoValue ((uint8_t) voice);
        pushScopeSamples (&lfo, 1);
    }
    else
    {
        std::array<float, LxrEngine::kBlockFrames> block {};
        if (mode == 0)
        {
            engine.getPreBlock ((uint8_t) voice, block.data());
            // Gate the free-running pre-filter oscillator by the voice's amp
            // envelope so the scope is silent until a MIDI note sounds and
            // after the envelope has decayed.
            const float gain = std::clamp (engine.getVoiceGain ((uint8_t) voice), 0.0f, 2.0f);
            for (float& sample : block)
                sample *= gain;
        }
        else
        {
            engine.getDirectBlock ((uint8_t) voice, block.data());
        }
        pushScopeSamples (block.data(), (int) block.size());
    }
}

void SchlagAudioProcessor::pushScopeSamples (const float* samples, int count)
{
    if (samples == nullptr || count <= 0)
        return;
    const int mask = kScopeBufferSize - 1;
    const int write = scopeWritePos.load (std::memory_order_relaxed);
    for (int i = 0; i < count; ++i)
    {
        const float v = std::isfinite (samples[i])
                            ? std::clamp (samples[i], -1.5f, 1.5f)
                            : 0.0f;
        scopeRing[(size_t) ((write + i) & mask)].store (v, std::memory_order_relaxed);
    }
    scopeWritePos.store ((write + count) & mask, std::memory_order_release);
    const int valid = std::min (kScopeBufferSize,
                                scopeValidSamples.load (std::memory_order_relaxed) + count);
    scopeValidSamples.store (valid, std::memory_order_release);
    scopeRevision.fetch_add (1, std::memory_order_acq_rel);
}

void SchlagAudioProcessor::uploadSamplesToEngine()
{
    auto& library = schlag::SampleLibrary::instance();
    const auto snapshot = library.current();
    engine.clearSamples();
    if (snapshot != nullptr)
    {
        for (const auto& sample : *snapshot)
        {
            if (sample.pcm.empty())
                continue;
            engine.addSample (sample.engineName.toRawUTF8(), sample.pcm.data(),
                              (uint32_t) sample.pcm.size(), sample.looped,
                              sample.sampleRate);
        }
    }
    sentSampleGeneration = library.generation();
}

void SchlagAudioProcessor::updatePresetMorphTargetFromState()
{
    std::array<uint8_t, schlag::kMorphTargetSize> target {};
    if (schlag::presetMorphTarget (apvts.state, target))
        presetMorphTargetData.store (
            std::make_shared<const std::array<uint8_t, schlag::kMorphTargetSize>> (target),
            std::memory_order_release);
    else
        presetMorphTargetData.store (nullptr, std::memory_order_release);
}

void SchlagAudioProcessor::applyMorphKitA (int index)
{
    if (index < 0 || presetManager.isLoading())
        return;
    const int presetIndex = presetManager.findPresetIndexForEmbeddedKit (index);
    if (presetIndex < 0)
        return;
    if (! presetManager.loadPreset (presetIndex, apvts))
        return;
    // Loading a new Kit A starts a fresh morph: Master and voice knobs back to 0.
    schlag::resetMorphAmounts (apvts);
    // Flush the loaded kit immediately into the current undo transaction.
    apvts.copyState();
}

void SchlagAudioProcessor::handleAsyncUpdate()
{
    const int index = pendingMorphKitA.exchange (-1, std::memory_order_acq_rel);
    if (index >= 0)
        applyMorphKitA (index);
}

void SchlagAudioProcessor::parameterChanged (const juce::String& parameterID, float newValue)
{
    if (parameterID != "morphKitA"
        || loadingState.load (std::memory_order_acquire)
        || presetManager.isLoading())
        return;
    const int index = (int) std::lround ((double) newValue);
    if (index < 0)
        return;

    if (juce::MessageManager::existsAndIsCurrentThread())
    {
        applyMorphKitA (index);
    }
    else
    {
        // Host automation can change morphKitA from the audio thread. Never
        // load presets/notify host parameters from there; apply on the message
        // thread instead.
        pendingMorphKitA.store (index, std::memory_order_release);
        triggerAsyncUpdate();
    }
}

void SchlagAudioProcessor::copyVoice (int voice)
{
    if (voice < 0 || voice > 5)
        return;
    const int engine = schlag::voiceEngineForSlot (apvts, voice);
    voiceClip.sourceVoice = voice;
    voiceClip.sourceEngine = engine;
    voiceClip.familyValues.clear();
    const auto& families = schlag::commonSlotParamFamilies();
    voiceClip.familyValues.reserve (families.size());
    for (const auto& family : families)
    {
        const int index = family[(size_t) voice];
        if (auto* param = apvts.getParameter ("p" + juce::String (index)))
            voiceClip.familyValues.push_back (param->getValue());
    }
    for (int role = 0; role < 7; ++role)
        voiceClip.roleRaw[(size_t) role] =
            schlag::readVoiceRoleRaw (apvts, voice, engine, role);
}

bool SchlagAudioProcessor::canPasteVoice (int voice) const
{
    if (voice < 0 || voice > 5 || voiceClip.sourceVoice < 0)
        return false;
    if (voiceClip.familyValues.empty())
        return false;
    // Engine role parameters differ per engine, so only matching engines paste.
    return voiceClip.sourceEngine == schlag::voiceEngineForSlot (apvts, voice);
}

bool SchlagAudioProcessor::pasteVoice (int voice)
{
    if (! canPasteVoice (voice))
        return false;
    const int engine = voiceClip.sourceEngine;
    const auto& families = schlag::commonSlotParamFamilies();
    const size_t count = std::min (families.size(), voiceClip.familyValues.size());
    // Flush earlier pending parameter edits into the tree first so the paste
    // forms its own undo transaction, then flush the pasted values right away
    // (the APVTS timer would otherwise delay the undo recording by up to 100 ms).
    apvts.copyState();
    undoManager.beginNewTransaction ("Paste Voice");
    for (size_t f = 0; f < count; ++f)
    {
        if (auto* param = apvts.getParameter ("p" + juce::String (
                families[f][(size_t) voice])))
        {
            param->beginChangeGesture();
            param->setValueNotifyingHost (voiceClip.familyValues[f]);
            param->endChangeGesture();
        }
    }
    for (int role = 0; role < 7; ++role)
        schlag::writeVoiceRoleRaw (apvts, voice, engine, role,
                                   voiceClip.roleRaw[(size_t) role]);
    apvts.copyState();
    return true;
}

void SchlagAudioProcessor::randomizeKit (uint32_t seed)
{
    // Flush pending edits into their own transaction first, so the dice press
    // is exactly one undo step ("I feel lucky") and never merges with a
    // previous knob drag.
    apvts.copyState();
    undoManager.beginNewTransaction ("I feel lucky");
    schlag::randomizeVoices (apvts, seed);
    apvts.copyState();
}

juce::AudioProcessorEditor* SchlagAudioProcessor::createEditor()
{
    return new SchlagAudioProcessorEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new SchlagAudioProcessor();
}
