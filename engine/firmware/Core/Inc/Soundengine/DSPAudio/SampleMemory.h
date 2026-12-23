/*
 * SampleMemory.h
 *
 * Host (plugin engine DLL) replacement for the STM32 SampleRom flash table.
 * The imported user samples live in an in-memory pool inside lxr_bridge.c
 * instead of internal flash; the oscillator API mirrors the firmware one.
 */

#ifndef SAMPLEMEMORY_H_
#define SAMPLEMEMORY_H_

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* AVR waveform menu exposes s0..s247 only. */
#define SAMPLE_MAX_COUNT 248u
/* Total int16 PCM frames kept in the static in-memory pool (4 MB). */
#define SAMPLE_MEMORY_POOL_FRAMES 2000000u

typedef struct SampleInfoStruct
{
	char name[4];          /* NUL-terminated 3.3-style short name */
	const int16_t* data;   /* pointer into the in-memory PCM pool; NULL if empty */
	uint32_t size;         /* length in int16 frames */
	uint32_t sampleRate;   /* source WAV sample rate (original-speed playback) */
	uint8_t looped;        /* 1 = wrap at size, 0 = one-shot */
} SampleInfo;

/* Number of currently loaded user samples (0..SAMPLE_MAX_COUNT). */
uint8_t sampleMemory_getNumSamples(void);
/* Metadata of one sample slot. Invalid indices return an empty entry
   (data == NULL, size == 0), so callers render silence instead of garbage. */
SampleInfo sampleMemory_getSampleInfo(uint8_t index);

#ifdef __cplusplus
}
#endif

#endif /* SAMPLEMEMORY_H_ */
