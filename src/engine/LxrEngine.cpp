#include "LxrEngine.h"

#include "lxr_bridge.h"

static_assert (LxrEngine::kBlockFrames == LXR_BLOCK_FRAMES, "engine block size mismatch");

void LxrEngine::init() { lxr_init(); }

void LxrEngine::setParam (uint16_t idx, uint8_t value) { lxr_set_param (idx, value); }

uint8_t LxrEngine::getParam (uint16_t idx) const { return lxr_get_param (idx); }

uint8_t LxrEngine::initKitValue (uint16_t idx) { return lxr_init_kit_value (idx); }

void LxrEngine::setFader (uint8_t voice, float volume) { lxr_set_fader (voice, volume); }

void LxrEngine::noteOn (uint8_t voice, uint8_t note, uint8_t velocity)
{
    lxr_note_on (voice, note, velocity);
}

void LxrEngine::render (float* out1L, float* out1R, float* out2L, float* out2R)
{
    lxr_render (out1L, out1R, out2L, out2R);
}

void LxrEngine::readVoiceLevels (uint8_t out6[6])
{
    lxr_get_voice_levels (out6);
}

uint8_t LxrEngine::takeTriggered() { return lxr_take_triggered(); }

void LxrEngine::setBpm (uint16_t bpm) { lxr_set_bpm (bpm); }

bool LxrEngine::seqReadPattern (uint8_t nr, const uint8_t* data, size_t len)
{
    return lxr_seq_read_pattern (nr, data, len) != 0;
}

void LxrEngine::seqWritePattern (uint8_t nr, uint8_t* out) { lxr_seq_write_pattern (nr, out); }

void LxrEngine::seqStart() { lxr_seq_start(); }

void LxrEngine::seqStop() { lxr_seq_stop(); }

void LxrEngine::seqTick() { lxr_seq_tick(); }

void LxrEngine::seqSkipSteps (uint32_t steps, uint8_t tickInStep)
{
    lxr_seq_skip_steps (steps, tickInStep);
}

void LxrEngine::seqSetPattern (uint8_t nr) { lxr_seq_set_pattern (nr); }

uint8_t LxrEngine::seqActivePattern() const { return lxr_seq_active_pattern(); }

uint8_t LxrEngine::seqPendingPattern() const { return lxr_seq_pending_pattern(); }

uint8_t LxrEngine::seqStepIndex (uint8_t track) const { return lxr_seq_step_index (track); }

float LxrEngine::seqShuffle() const { return lxr_seq_shuffle(); }

void LxrEngine::seqSetMutes (uint8_t mask) { lxr_seq_set_mutes (mask); }

void LxrEngine::seqSetRecord (bool on) { lxr_seq_set_record (on ? 1 : 0); }

void LxrEngine::seqRecord (uint8_t track, uint8_t velocity, uint8_t note)
{
    lxr_seq_record (track, velocity, note);
}

void LxrEngine::seqSetSong (const uint8_t* patterns, uint8_t count, bool looped, bool enabled)
{
    lxr_seq_set_song (patterns, count, looped ? 1 : 0, enabled ? 1 : 0);
}

uint64_t LxrEngine::euklid (uint8_t length, uint8_t steps, uint8_t rotation) const
{
    return lxr_euklid (length, steps, rotation);
}

void LxrEngine::fxSetMode (bool entropia) { lxr_fx_set_mode (entropia ? 1 : 0); }

uint8_t LxrEngine::fxMode() const { return lxr_fx_mode(); }

void LxrEngine::fxSet (uint16_t id, float value) { lxr_fx_set (id, value); }

void LxrEngine::fxClock (double beat, float bpm) { lxr_fx_clock (beat, bpm); }
