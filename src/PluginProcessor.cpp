#include "PluginProcessor.h"

#include "PluginEditor.h"
#include "SchlagData.h"
#include "SchlagParameters.h"

#include "lxr_bridge.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>

namespace
{
// ENTROPIA MOD FX settings that map 1:1 to the engine (Engine-Ids siehe lxr_bridge.h).
// Nicht angebunden (kein Engine-Gegenstück, Backlog): fxVerbType, fxDriveBias, fxCompKnee.
struct FxEntry
{
    const char* id;
    uint16_t fxId;
    bool choice;
};

const FxEntry kFxEntries[] = {
    { "fxDelayType", LXR_FX_DELAY_TYPE, true },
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
};

constexpr int kDrumMapFirstNote = 36;
} // namespace

SchlagAudioProcessor::SchlagAudioProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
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
        lxrParams.push_back ({ ptr, (uint16_t) p.index, offset });
    }

    // The voice mixer faders are the kit's per-voice volume parameters
    // (p88..p93) and reach the engine through lxrParams above.

    masterVolumePtr = apvts.getRawParameterValue ("masterVolume");
    masterTunePtr = apvts.getRawParameterValue ("masterTune");
    morphPtr = apvts.getRawParameterValue ("morph");
    fxOnPtr = apvts.getRawParameterValue ("fxOn");
    seqOnPtr = apvts.getRawParameterValue ("seqOn");
    morphOnPtr = apvts.getRawParameterValue ("morphOn");

    for (const auto& e : kFxEntries)
    {
        if (auto* ptr = apvts.getRawParameterValue (e.id))
            fxPtrs.push_back ({ ptr, e.fxId, e.choice });
    }

    sentFx.fill (std::numeric_limits<float>::quiet_NaN());
    resetSentState();
}

SchlagAudioProcessor::~SchlagAudioProcessor() = default;

bool SchlagAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    if (layouts.getMainInputChannelSet() != juce::AudioChannelSet::disabled())
        return false;
    return layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

void SchlagAudioProcessor::resetSentState()
{
    sentParams.fill (-1);
    sentFx.fill (std::numeric_limits<float>::quiet_NaN());
    sentFxMode = -1;
    sentBpm = -1;
    sentMutes = -1;
    sentRecord = -1;
}

void SchlagAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    currentSampleRate = sampleRate > 0.0 ? sampleRate : 48000.0;
    currentBlockSize = samplesPerBlock;

    engine.init();
    resampler.setHostRate (currentSampleRate);
    clock = SeqClock();

    // Voice level now comes from the kit's Volume parameters (p88..p93, the
    // VOICE MIXER faders); the firmware's fader gain stays at unity.
    for (uint8_t i = 0; i < 6; ++i)
        engine.setFader (i, 1.0f);

    // Drain the metering hook and start with dark voice-mixer LEDs.
    uint8_t drained[6] = {};
    engine.readVoiceLevels (drained);
    for (auto& lv : voiceLevels)
        lv.store (0.0f, std::memory_order_relaxed);

    engineReady = true;
    resetSentState();
    patternModel.markAllDirty();

    volumeSmoothed.reset (currentSampleRate, 0.01);
    const float vol = masterVolumePtr != nullptr ? masterVolumePtr->load() / 100.0f : 0.8f;
    volumeSmoothed.setCurrentAndTargetValue (vol);

    internalBeat = 0.0;
    internalWasPlaying = false;
    recorded = false;
}

void SchlagAudioProcessor::releaseResources()
{
    if (engineReady)
        clock.stop (engine);
    engineReady = false;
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
    auto mask = patternModel.mutes.load();
    if (muted)
        mask |= (uint8_t) (1u << track);
    else
        mask &= (uint8_t) ~(1u << track);
    patternModel.mutes.store (mask);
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
    if (!engineReady)
        return;

    for (const auto& p : lxrParams)
    {
        const float raw = p.value->load();
        int v = (int) std::lround ((double) raw) + p.offset;
        v = std::clamp (v, 0, 127);
        if (sentParams[p.index] != (int16_t) v)
        {
            sentParams[p.index] = (int16_t) v;
            engine.setParam (p.index, (uint8_t) v);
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
    if (!engineReady)
        return;

    const int bpmInt = (int) std::lround (std::clamp (bpm, 1.0, 999.0));
    if (sentBpm != bpmInt)
    {
        sentBpm = bpmInt;
        engine.setBpm ((uint16_t) bpmInt);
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
                    engine.seqReadPattern ((uint8_t) nr, p.data(), p.size());
                }
            }
        }
        else
        {
            patternModel.markDirtyBits (dirty);
        }
    }

    const uint8_t request = patternModel.takeRequest();
    if (request != schlag::PatternModel::kNoSelect)
        engine.seqSetPattern ((uint8_t) (request % schlag::kNumPatterns));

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
    if (!engineReady)
        return;
    const int tune = masterTunePtr != nullptr ? (int) std::lround ((double) masterTunePtr->load()) : 0;
    const int played = std::clamp ((int) note + tune, 0, 127);
    engine.noteOn (voice, (uint8_t) played, velocity);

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

    if (channel == 1)
    {
        // Notes 36..42 (C1-F#1) trigger Drum 1, Drum 2, Drum 3, Snare, Cymbal, CL/OP HiHat at kit pitch.
        if (note >= kDrumMapFirstNote && note < kDrumMapFirstNote + 7)
            trigger ((uint8_t) (note - kDrumMapFirstNote), 60, vel);
    }
    else if (channel >= 2 && channel <= 8)
    {
        trigger ((uint8_t) (channel - 2), (uint8_t) note, vel);
    }
}

void SchlagAudioProcessor::publishSequencer()
{
    if (!engineReady)
        return;

    std::array<uint8_t, schlag::kNumTracks> steps {};
    for (int t = 0; t < schlag::kNumTracks; ++t)
        steps[(size_t) t] = engine.seqStepIndex ((uint8_t) t);

    patternModel.publish (engine.seqActivePattern(), engine.seqPendingPattern(),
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

    if (!engineReady || numSamples <= 0)
    {
        buffer.clear();
        return;
    }

    if (forceSync.exchange (false, std::memory_order_acq_rel))
        resetSentState();

    // ---- transport / tempo
    double bpm = 120.0;
    bool hostPlaying = false;
    double hostBeat = 0.0;
    if (auto* ph = getPlayHead())
    {
        if (auto pos = ph->getPosition())
        {
            hostPlaying = pos->getIsPlaying();
            if (auto b = pos->getBpm())
                bpm = juce::jlimit (20.0, 300.0, *b);
            if (auto ppq = pos->getPpqPosition())
                hostBeat = *ppq;
        }
    }

    syncParameters();
    syncSequencer (bpm);

    const uint8_t pads = pendingTriggers.exchange (0, std::memory_order_acq_rel);
    for (int v = 0; v < 7; ++v)
        if ((pads & (1u << v)) != 0)
            trigger ((uint8_t) v, 60, 100);

    const bool seqEnabled = seqOnPtr != nullptr && seqOnPtr->load() > 0.5f;
    const bool internalWant = internalPlaying.load (std::memory_order_acquire) && ! hostPlaying;
    if (internalWant && ! internalWasPlaying)
        internalBeat = 0.0;
    internalWasPlaying = internalWant;

    const double beatsPerSample = bpm / 60.0 / currentSampleRate;
    double seqBeat = 0.0;
    bool hasSeqBeat = false;
    if (seqEnabled)
    {
        if (hostPlaying)
        {
            seqBeat = hostBeat;
            hasSeqBeat = true;
        }
        else if (internalWant)
        {
            seqBeat = internalBeat;
            hasSeqBeat = true;
        }
    }

    const double fxBeat = hostPlaying ? hostBeat : (internalWant ? internalBeat : -1.0);
    engine.fxClock (fxBeat, (float) bpm);

    if (hasSeqBeat)
        clock.beginBlock (engine, seqBeat);
    else
        clock.stop (engine);

    // ---- audio + MIDI
    const float targetVolume = masterVolumePtr != nullptr ? masterVolumePtr->load() / 100.0f : 0.8f;
    volumeSmoothed.setTargetValue (targetVolume);

    float* left = buffer.getWritePointer (0);
    float* right = buffer.getNumChannels() > 1 ? buffer.getWritePointer (1) : nullptr;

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

        const float gain = volumeSmoothed.getNextValue();
        const auto f = resampler.next (engine);
        left[i] = (f[0] + f[2]) * gain;
        if (right != nullptr)
            right[i] = (f[1] + f[3]) * gain;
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

    if (hasSeqBeat)
    {
        clock.endBlock (seqBeat + (double) numSamples * beatsPerSample);
        if (! hostPlaying)
            internalBeat += (double) numSamples * beatsPerSample;
    }

    publishSequencer();

    // Voice-mixer LEDs: peak per mixer voice over the engine blocks rendered in this host
    // block, then a time-based peak hold (~0.25 s release) so the editor's 20 Hz polling
    // cannot miss very short hits (e.g. DR3 with its short decay).
    uint8_t levels[6] = {};
    engine.readVoiceLevels (levels);
    const float release = std::exp (-(float) numSamples / (float) (currentSampleRate * 0.25));
    for (int i = 0; i < 6; ++i)
    {
        const float blockLevel = (float) levels[i] * (1.0f / 127.0f);
        const float held = std::max (blockLevel, voiceLevels[(size_t) i].load (std::memory_order_relaxed) * release);
        voiceLevels[(size_t) i].store (held, std::memory_order_relaxed);
    }
}

// ---------------------------------------------------------------------------
// State: XML with a version field, the APVTS tree and the 64 patterns (base64)
// ---------------------------------------------------------------------------

void SchlagAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto root = std::make_unique<juce::XmlElement> ("SCHLAG");
    root->setAttribute ("version", 1);
    root->setAttribute ("activePattern", (int) patternModel.activePattern());

    // copyState() flushes pending parameter values into the tree first.
    auto paramsTree = apvts.copyState();
    if (auto paramsXml = paramsTree.createXml())
        root->addChildElement (paramsXml.release());

    {
        std::lock_guard<std::mutex> lock (patternModel.getMutex());
        juce::MemoryBlock blob ((size_t) schlag::kNumPatterns * (size_t) schlag::kPatternBytes);
        auto* dst = (uint8_t*) blob.getData();
        for (int nr = 0; nr < schlag::kNumPatterns; ++nr)
            std::memcpy (dst + (size_t) nr * schlag::kPatternBytes,
                         patternModel.pattern (nr).data(), schlag::kPatternBytes);
        auto* patterns = root->createNewChildElement ("PATTERNS");
        patterns->addTextElement (blob.toBase64Encoding().toStdString());
    }

    copyXmlToBinary (*root, destData);
}

void SchlagAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto root = getXmlFromBinary (data, sizeInBytes);
    if (root == nullptr || ! root->hasTagName ("SCHLAG"))
        return;

    if (auto* paramsXml = root->getChildByName ("PARAMETERS"))
        if (auto tree = juce::ValueTree::fromXml (*paramsXml); tree.isValid())
            apvts.replaceState (tree);

    if (auto* patternsXml = root->getChildByName ("PATTERNS"))
    {
        juce::MemoryBlock blob;
        if (blob.fromBase64Encoding (patternsXml->getAllSubText().toStdString()))
        {
            std::lock_guard<std::mutex> lock (patternModel.getMutex());
            const size_t total = blob.getSize();
            const size_t bytesPer = (size_t) schlag::kPatternBytes;
            const int count = (int) std::min<size_t> ((size_t) schlag::kNumPatterns, total / bytesPer);
            const auto* src = (const uint8_t*) blob.getData();
            for (int nr = 0; nr < count; ++nr)
                std::memcpy (patternModel.pattern (nr).data(), src + (size_t) nr * bytesPer, bytesPer);
        }
        patternModel.markAllDirty();
    }

    if (root->hasAttribute ("activePattern"))
        patternModel.requestPattern (root->getIntAttribute ("activePattern", 0));

    forceSync.store (true, std::memory_order_release);
}

juce::AudioProcessorEditor* SchlagAudioProcessor::createEditor()
{
    return new SchlagAudioProcessorEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new SchlagAudioProcessor();
}
