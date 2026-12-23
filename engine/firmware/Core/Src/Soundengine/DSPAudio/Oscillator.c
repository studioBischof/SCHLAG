/*
 * Oscillator.c
 *
 *  Created on: 02.04.2012
 *
 * Copyright (C) 2012-2026 Erica Synths
 * SPDX-License-Identifier: GPL-3.0-only
 *
 * This file is part of the LXR firmware. It is licensed under the GNU General
 * Public License version 3, with the additional permission and terms in
 * NOTICE.md. See LICENSE and NOTICE.md in the root of the repository.
 */


#include <string.h>
#include "Soundengine/DSPAudio/Oscillator.h"
#include "Soundengine/DSPAudio/random.h"
#include "Soundengine/DSPAudio/Samples.h"
#include "Soundengine/DSPAudio/SampleMemory.h"
#include "Soundengine/MIDI/MidiParser.h"
#include "Soundengine/MIDI/MidiNoteNumbers.h"
#include "Soundengine/Sequencer/sequencer.h"

static __inline uint32_t freq2PhaseIncr(const float f) //4096
{
	return (((TABLESIZE*f)/REAL_FS))*1048576 ; // 1048576 <-> (<<20)
}
//TODO die phaseInc berechnung kann man doch sicher per LUT machen!
//-----------------------------------------------------------
static __inline uint8_t fast_log2 (const uint32_t val)
{
	return 31-__CLZ(val);
}
//-----------------------------------------------------------
static __inline int freqToMidiNote(const float f)
{
	return (12*fast_log2((uint32_t)(f/440.f)))+70;
}
//-----------------------------------------------------------
static __inline uint8_t freqToTableIndex(const float f)
{
	return freqToMidiNote(f)/12;
}
//-----------------------------------------------------------

//-----------------------------------------------------------
static __inline uint32_t freq2PhaseIncr1024(const float f)
{
	return (((1024*f)/REAL_FS))*4194304 ; //(<<22)
}
//-----------------------------------------------------------
static __inline uint32_t freq2PhaseIncr32767(const float f)
{
	return (((1024*f)/REAL_FS))*131072 ; //(<<17)
}
//-----------------------------------------------------------
void osc_resetSamplePlayback(OscInfo* osc)
{
	// Called by each voice trigger path after phase reset. Without this, a
	// one-shot sample that reached its end stays silent on the next trigger and
	// long samples resume from their previous offset.
	osc->samplePosition = 0u;
	osc->sampleFraction = 0u;
	osc->sampleActive = 1u;
}
//-----------------------------------------------------------
uint8_t osc_getMaxWaveform(void)
{
	const uint8_t numSamples = sampleMemory_getNumSamples();
	if(numSamples == 0u)
	{
		return (uint8_t)PWM;
	}
	const uint16_t maxWave = (uint16_t)OSC_SAMPLE_START + (uint16_t)numSamples - 1u;
	return (maxWave > 255u) ? (uint8_t)255u : (uint8_t)maxWave;
}
//-----------------------------------------------------------
IN_ITCM_RAM void calcSineBlock(OscInfo* osc, int16_t* buf, const uint8_t size ,const float gain)
{
	//tablesize 4096 => 0b111111111111 -> 12 bits
	uint8_t i;
	for(i=0;i<size;i++)
	{
		const uint32_t oscPhase = osc->phase;
		int16_t oscOut;

		const uint32_t index =  oscPhase;
		uint32_t  itg	= index>>20; // 12 msb as itg index

		#if INTERPOLATE_OSC
			oscOut = sine_table[itg++];

			//const float frac = (index&0x7ffff)*0.0000019073486328125f;  // 1/0x7ffff = 0.0000019073486328125f
			//oscOut += frac*(sine_table[itg] - oscOut);
			//a + t * (b - a);
			uint32_t frac = index&0xFFFFF;
			oscOut = oscOut + (int16_t)(((int64_t)(sine_table[itg] - oscOut) * frac)   >>20);
		#else
			oscOut = sine_table[itg];
		#endif

		osc->phase = oscPhase + osc->phaseInc;

		buf[i] = oscOut * gain;
	}
}
//-----------------------------------------------------------
int16_t calcSine(OscInfo* osc)
{
	const uint32_t oscPhase = osc->phase;
	int16_t oscOut;

	const uint32_t index =  oscPhase;
	uint32_t  itg	= index>>20;

#if INTERPOLATE_OSC
	oscOut = sine_table[itg++];
	//float frac	= (index&0x7ffff)*0.0000019073486328125f;
	//oscOut += frac*(sine_table[itg] - oscOut);
	uint32_t frac = index&0xFFFFF;
	oscOut = oscOut + (int16_t)(((int64_t)(sine_table[itg] - oscOut) * frac)   >>20);
#else
	oscOut = sine_table[itg];
#endif

	osc->phase = oscPhase + osc->phaseInc;
	osc->output = oscOut;
	return oscOut;
}

//-----------------------------------------------------------
IN_ITCM_RAM void calcFmSineBlock(OscInfo* osc, int16_t* modBuffer, int16_t* buf, uint8_t size,const float gain)
{
	uint8_t i;
	for(i=0;i<size;i++)
	{
		const uint32_t oscPhase = osc->phase;
		int16_t oscOut ;

		const uint32_t index =  oscPhase + (((uint32_t)(modBuffer[i]*osc->fmMod))<<17);
		uint32_t  itg	= index>>20;

	#if INTERPOLATE_FM_OSC
		oscOut = sine_table[itg++];
		//const float frac	= (index&0x7ffff)*0.0000019073486328125f;
		//oscOut += frac*(sine_table[itg] - oscOut);
		uint32_t frac = index&0xFFFFF;
		oscOut = oscOut + (int16_t)(((int64_t)(sine_table[itg] - oscOut) * frac)   >>20);
	#else
		oscOut = sine_table[itg];
	#endif

		osc->phase = oscPhase + osc->phaseInc;
		buf[i] =  oscOut * gain;
	}
}
//-----------------------------------------------------------
int16_t calcFmSine(OscInfo* osc, OscInfo* modOsc)
{
	const uint32_t oscPhase 	= osc->phase;
	int16_t oscOut ;

	const uint32_t index =  oscPhase + (((uint32_t)(modOsc->output*osc->fmMod))<<17);
	uint32_t  itg	= index>>20;

#if INTERPOLATE_FM_OSC
	oscOut = sine_table[itg++];
	//const float frac	= (index&0x7ffff)*0.0000019073486328125f;
	//oscOut += frac*(sine_table[itg] - oscOut);
	uint32_t frac = index&0xFFFFF;
	oscOut = oscOut + (int16_t)(((int64_t)(sine_table[itg] - oscOut) * frac)   >>20);
#else
	oscOut = sine_table[itg];
#endif

	osc->phase = oscPhase + osc->phaseInc;
	osc->output = oscOut;
	return oscOut;
};
//---------------------------------------------------------------
IN_ITCM_RAM void calcFmBlock(OscInfo* osc, const int16_t table[][1024], int16_t* modBuffer, int16_t* buf, uint8_t size ,const float gain)
{
	uint8_t i;
	for(i=0;i<size;i++)
	{
		const uint32_t oscPhase = osc->phase;
		int16_t oscOut ;
		const uint32_t index =  oscPhase + (((uint32_t)(modBuffer[i]*osc->fmMod))<<19);

		uint32_t  itg	= index>>22; //10 bit index, 22 bit fractional part

	#if INTERPOLATE_FM_OSC
		oscOut = table[osc->tableOffset][itg++];
		//const float frac	= (index&0x003FFFFF)*2.38418579101562e-07f;
		//oscOut += frac*(table[osc->tableOffset][itg] - oscOut);
		uint32_t frac = index & 0x3FFFFF;
		oscOut = oscOut + (int16_t)(((int64_t)(table[osc->tableOffset][itg] - oscOut) * frac)   >>22);

	#else
		oscOut = table[overtoneIndex][itg];
	#endif

		osc->phase = oscPhase + osc->phaseInc;
		osc->output = oscOut;
		buf[i] = oscOut * gain;
	}
}
//-----------------------------------------------------------
void calcPwmFmBlock(OscInfo* osc, int16_t* modBuffer, int16_t* buf, uint8_t size ,const float gain, const float pwm)
{
	uint8_t i;
	for(i=0;i<size;i++)
	{
		const uint32_t oscPhase = osc->phase;
		int16_t oscOut ;
		const uint32_t index =  oscPhase + (((uint32_t)(modBuffer[i]*osc->fmMod))<<19);
		const uint32_t index2 = index + pwm * (UINT32_MAX/2);

		 uint32_t  itg	 = index>>22;
		 uint32_t  itg2 = index2>>22;

	#if INTERPOLATE_FM_OSC
		oscOut = sawTable[osc->tableOffset][itg++];
		//const float frac	= (index&0x003FFFFF)*2.38418579101562e-07f;
		//oscOut += frac*(sawTable[osc->tableOffset][itg] - oscOut);
		uint32_t frac = index & 0x3FFFFF;
		oscOut = oscOut + (int16_t)(((int64_t)(sawTable[osc->tableOffset][itg] - oscOut) * frac)   >>22);

		int16_t osc2Out = sawTable[osc->tableOffset][itg2++];// * -1;
		//const float frac	= (index&0x003FFFFF)*2.38418579101562e-07f;
		frac = index2 & 0x3FFFFF;
		//osc2Out += frac*(sawTable[osc->tableOffset][itg2] * -1 - osc2Out);
		osc2Out = osc2Out + (int16_t)(((int64_t)(sawTable[osc->tableOffset][itg2] - osc2Out) * frac)   >>22);

		oscOut =  __QSUB16(oscOut,osc2Out);


	#else
		oscOut = sawTable[overtoneIndex][itg];
	#endif

		osc->phase = oscPhase + osc->phaseInc;
		osc->output = oscOut;
		buf[i] = oscOut * gain;
	}
}
//-----------------------------------------------------------
int16_t calcFm(OscInfo* osc, OscInfo* modOsc, const int16_t table[][1024])
{

	const uint32_t oscPhase = osc->phase;
	int16_t oscOut ;

	const uint32_t index =  oscPhase + (((uint32_t)(modOsc->output*osc->fmMod))<<19);

	uint32_t  itg	= index>>22;

#if INTERPOLATE_FM_OSC
	oscOut = table[osc->tableOffset][itg++];
	//const float frac	= (index&0x003FFFFF)*2.38418579101562e-07f;
	//oscOut += frac*(table[osc->tableOffset][itg] - oscOut);
	uint32_t frac = index & 0x3FFFFF;
	oscOut = oscOut + (int16_t)(((int64_t)(table[osc->tableOffset][itg] - oscOut) * frac)   >>22);
#else
	oscOut = table[overtoneIndex][itg];
#endif

	osc->phase = oscPhase + osc->phaseInc;
	osc->output = oscOut;
	return oscOut;
}
//-----------------------------------------------------------
IN_ITCM_RAM void calcNextOscSampleFmBlock(OscInfo* osc, int16_t* modBuffer, int16_t* buf, uint8_t size ,const float gain, const float pwm)
{
	switch(osc->waveform)
		{
		case SINE:
			calcFmSineBlock(osc,modBuffer,buf,size,gain);
			break;

		case SAW:
			calcFmBlock(osc,sawTable,modBuffer,buf,size,gain);
			break;

		case TRI:
			calcFmBlock(osc, triTable, modBuffer,buf,size,gain);
			break;

		case REC:
			calcFmBlock(osc, recTable, modBuffer,buf,size,gain);
			break;

		case NOISE:
			//TODO FM noise - needed since its tuned digi noise!
			calcNoiseBlock(osc,buf,size,gain);
			break;

		case PWM:
			calcPwmFmBlock(osc,modBuffer,buf,size,gain, pwm);//calcSampleOscFmBlock(osc,modBuffer,buf,size,gain);
			break;

		default:
			calcUserSampleOscFmBlock(osc,modBuffer,buf,size,gain);
			break;

		}
}
//-----------------------------------------------------------
/*
int16_t calcNextOscSampleFm(OscInfo* osc,OscInfo* modOsc)
{
	switch(osc->waveform)
	{
	case SINE:
		return calcFmSine(osc,modOsc);
		break;

	case SAW:
		return calcFm(osc,modOsc,sawTable);
		break;

	case TRI:
		return calcFm(osc,modOsc, triTable);
		break;

	case REC:
		return calcFm(osc,modOsc,recTable);
		break;

	case NOISE:
		return calcNoise(osc);
		break;

	case PWM:
		return calcSampleOscFm(osc,modOsc);
		break;

	default:

		return 0;
		break;

	}
	return 0;
}
*/
//-----------------------------------------------------------
IN_ITCM_RAM void calcNoiseBlock(OscInfo* osc, int16_t* buf, const uint8_t size ,const float gain)
{
	int i;
	for(i=0;i<size;i++)
	{
		const uint32_t lastPhase = osc->phase;
		osc->phase += osc->phaseInc;

		if(lastPhase > osc->phase)
		{
			//overflow happened -> phaseWrapped
			osc->output = GetRngValue(); //normal pitched white noise
		}

		buf[i] = osc->output * gain;
	}
}
//-----------------------------------------------------------
int16_t calcNoise(OscInfo* osc)
{
	osc->phase += osc->phaseInc;

	//check overflow flag, ( if osc->phase == osc->phaseInc a reset occured ==> retrigger, too
	APSR_Type apsr;
	apsr.w = __get_APSR();
	if(apsr.b.V ||  (osc->phase == osc->phaseInc))
	{
		//overflow happened -> phaseWrapped

		uint16_t rnd = GetRngValue();
		if( rnd > 0x00ff)
		{
			if( rnd > 0x000f)
			{
				osc->output = 32767;
			}
			else
			{
				osc->output = -32768;
			}

		}
	}
	else
	{
			osc->output = 0;
	}
	return osc->output;
}
//-----------------------------------------------------------
IN_ITCM_RAM void calcNextOscSampleBlock(OscInfo* osc, int16_t* buf, const uint8_t size, const float gain, const float pwm)
{
	switch(osc->waveform)
		{
		case SINE:
			calcSineBlock(osc,buf,size, gain);
			break;

		case SAW:
			calcWavetableOscBlock(osc,sawTable,buf,size, gain);
			break;

		case TRI:
			calcWavetableOscBlock(osc,triTable,buf,size, gain);
			break;

		case REC:
			calcWavetableOscBlock(osc,recTable,buf,size, gain);
			break;

		case NOISE:
			calcNoiseBlock(osc,buf,size, gain);
			break;

		case PWM:
			calcPwmBlock(osc,buf,size, gain, pwm);
			break;

		default://sample playback
			calcUserSampleOscBlock(osc,buf,size, gain);
			break;
		}
}
//-----------------------------------------------------------
/*
int16_t calcNextOscSample(OscInfo* osc)
{
	switch(osc->waveform)
	{
	case SINE:
		return calcSine(osc);
		break;

	case SAW:
		return calcWavetableOsc(osc,sawTable);
		break;

	case TRI:
		return calcWavetableOsc(osc,triTable);
		break;

	case REC:
		return calcWavetableOsc(osc,recTable);
		break;

	case NOISE:
		return calcNoise(osc);
		break;

	case CRASH:
		return calcSampleOsc(osc);
		break;

	default:

		return 0;
		break;

	}
	return 0;
};
*/
//---------------------------------------------------------------
IN_ITCM_RAM void calcWavetableOscBlock(OscInfo* osc, const int16_t table[][1024], int16_t* buf, const uint8_t size ,const float gain)
{
	uint8_t i;
	for(i=0;i<size;i++)
	{
		const uint32_t oscPhase = osc->phase;
			int16_t oscOut ;
			uint32_t  itg	= oscPhase>>22;
		#if INTERPOLATE_OSC
			//todo use ldm instead of ldr to load multiple values from memory
			oscOut = table[osc->tableOffset][itg++];
			//const float frac = (itg&0x003FFFFF)*2.38418579101562e-07f; //2.38... => 1.f/0x3fffff
			//oscOut += frac*(table[osc->tableOffset][itg] - oscOut);
			uint32_t frac = oscPhase & 0x3FFFFF;
			oscOut = oscOut + (int16_t)(((int64_t)(table[osc->tableOffset][itg] - oscOut) * frac)   >>22);
		#else
			oscOut = table[osc->tableOffset][itg];
		#endif

			osc->phase = oscPhase + osc->phaseInc;
			buf[i] = oscOut * gain;
	}
}

//---------------------------------------------------------------
int16_t calcWavetableOsc(OscInfo* osc,  const int16_t table[][1024])
{
	const uint32_t oscPhase = osc->phase;
	int16_t oscOut ;

	uint32_t  itg	= oscPhase>>22;

#if INTERPOLATE_OSC
	//todo use ldm instead of ldr to laod multiple values from memory
	oscOut = table[osc->tableOffset][itg++];
	//const float frac = (itg&0x003FFFFF)*2.38418579101562e-07f; //2.38... => 1.f/0x3fffff
	//oscOut += frac*(table[osc->tableOffset][itg] - oscOut);
	uint32_t frac = oscPhase & 0x3FFFFF;
	oscOut = oscOut + (int16_t)(((int64_t)(table[osc->tableOffset][itg] - oscOut) * frac)   >>22);
#else
	oscOut = table[osc->tableOffset][itg];
#endif

	osc->phase = oscPhase + osc->phaseInc;
	osc->output = oscOut;
	return oscOut;

};

//------------------------------------------------------------------
/*
void calcSampleOscFmBlock(OscInfo* osc,int16_t* modBuffer, int16_t* buf, uint8_t size ,const float gain)
{
	uint8_t i;
	for(i=0;i<size;i++)
	{
		const uint32_t oscPhase 	= osc->phase;
		int16_t oscOut ;

		const uint32_t index =  oscPhase + (((uint32_t)(modBuffer[i]*osc->fmMod))<<14);
		uint32_t  itg	= index>>17;

	#if INTERPOLATE_FM_OSC
		oscOut = crashSample[itg++];
		const float frac	= (index&20000)*0.00000762939453125f;//=> * 1/0x20000
		oscOut += frac*(crashSample[itg] - oscOut);
	#else
		oscOut = crashSample[itg];
	#endif

		oscOut = (oscOut - 127)*256;

		osc->phase = oscPhase + osc->phaseInc;
		osc->output = oscOut;
		buf[i] = oscOut * gain;
	}
}
*/
//------------------------------------------------------------------
/*
int16_t calcSampleOscFm(OscInfo* osc, OscInfo* modOsc)
{

	const uint32_t oscPhase 	= osc->phase;
	int16_t oscOut ;

	const uint32_t index =  oscPhase + (((uint32_t)(modOsc->output*osc->fmMod))<<14);
	uint32_t  itg	= index>>17;

#if INTERPOLATE_FM_OSC
	oscOut = crashSample[itg++];
	const float frac	= (index&20000)*0.00000762939453125f;//=> * 1/0x20000
	oscOut += frac*(crashSample[itg] - oscOut);
#else
	oscOut = crashSample[itg];
#endif

	oscOut = (oscOut - 127)*256;

	osc->phase = oscPhase + osc->phaseInc;
	osc->output = oscOut;
	return oscOut;
};
*/
//------------------------------------------------------------------
/* Fixed-point scale/clamp for the up-to-32-bit phase-modulation offset
   computed in calcUserSampleOscFmBlock(). osc_calcUserSampleFreq() uses
   freq2PhaseIncr32767(), so an imported sample advances with a 17-bit
   fractional read position. Scaling mod*fmMod by 2^14 gives imported samples
   the same modulation index as the wavetable FM paths (mod*fmMod/8 frames).
   The product clamp keeps product*SCALE inside int32_t. */
#define OSC_USER_SAMPLE_FM_SCALE        16384     /* 2^14: (mod*fmMod) -> 17-bit fixed frames */
#define OSC_USER_SAMPLE_FM_PRODUCT_MAX  131071    /* |mod*fmMod| clamp so product*SCALE fits int32_t */

/* Imported-sample FM block renderer.
   Renders `size` frames of the sample selected by
   osc->waveform - OSC_SAMPLE_START, phase-modulated by modBuffer. The
   unmodulated play head advance matches calcUserSampleOscBlock(), so FM never
   changes a one-shot's length, end detection or sampleActive timing; with
   fmMod == 0 the output is bit-identical to calcUserSampleOscBlock().
   Invalid/empty slots and finished one-shots produce silence (zeros). */
void calcUserSampleOscFmBlock(OscInfo* osc,int16_t* modBuffer, int16_t* buf, uint8_t size ,const float gain)
{
	if(osc->waveform < OSC_SAMPLE_START)
	{
		memset(buf, 0, size * sizeof(int16_t));
		return;
	}

	const uint8_t sampleIndex = (uint8_t)(osc->waveform - OSC_SAMPLE_START);
	const uint8_t sampleCount = sampleMemory_getNumSamples();

	/* Guard first so a stale waveform value such as s1 after only s0 loaded
	   produces silence rather than reading past the sample table. */
	if(sampleIndex >= sampleCount)
	{
		memset(buf, 0, size * sizeof(int16_t));
		return;
	}

	SampleInfo info = sampleMemory_getSampleInfo(sampleIndex);
	const uint32_t sampleSize = info.size;
	const uint8_t looped = info.looped;
	const int16_t* sampleData = info.data;

	/* Same metadata/one-shot guard as calcUserSampleOscBlock(). */
	if(sampleSize == 0u || sampleData == NULL || !osc->sampleActive)
	{
		memset(buf, 0, size * sizeof(int16_t));
		return;
	}

	uint8_t i;
	for(i = 0; i < size; i++)
	{
		uint32_t pos = osc->samplePosition;
		int16_t oscOut;

		if(pos >= sampleSize)
		{
			if(looped)
			{
				pos %= sampleSize;
			}
			else
			{
				/* One-shot finished: identical gate behaviour to the non-FM path. */
				osc->sampleActive = 0u;
				osc->output = 0;
				buf[i] = 0;
				continue;
			}
		}

		/* Signed phase-modulation offset in 17-bit fixed frames. Multiply, never
		   left-shift, a negative value. */
		int32_t fmProduct = (int32_t)(modBuffer[i] * osc->fmMod);
		if(fmProduct > OSC_USER_SAMPLE_FM_PRODUCT_MAX)
			fmProduct = OSC_USER_SAMPLE_FM_PRODUCT_MAX;
		else if(fmProduct < -OSC_USER_SAMPLE_FM_PRODUCT_MAX)
			fmProduct = -OSC_USER_SAMPLE_FM_PRODUCT_MAX;
		const int32_t fmOffset = fmProduct * OSC_USER_SAMPLE_FM_SCALE;

		/* Split into floor(frames) + positive 17-bit fraction, then add to the
		   unmodulated head. */
		uint32_t readFrac = (osc->sampleFraction & 0x1ffffu) + ((uint32_t)fmOffset & 0x1ffffu);
		int32_t readPos = (int32_t)pos + (fmOffset >> 17) + (int32_t)(readFrac >> 17);
		readFrac &= 0x1ffffu;

		if(looped)
		{
			const int32_t size32 = (int32_t)sampleSize;
			if(readPos >= size32 || readPos < 0)
			{
				readPos %= size32;
				if(readPos < 0)
					readPos += size32;
			}
		}
		else if(readPos < 0)
		{
			readPos = 0;
			readFrac = 0u;
		}
		else if(readPos >= (int32_t)sampleSize)
		{
			readPos = (int32_t)sampleSize - 1;
			readFrac = 0u;
		}

#if INTERPOLATE_OSC
		oscOut = sampleData[readPos];
		{
			const uint32_t nextPos = (uint32_t)readPos + 1u;
			if(nextPos < sampleSize)
			{
				const float frac = readFrac * 0.00000762939453125f; /* 1/0x20000 */
				oscOut += frac * (sampleData[nextPos] - oscOut);
			}
		}
#else
		oscOut = sampleData[readPos];
#endif

		/* Unmodulated play-head advance: must match calcUserSampleOscBlock(). */
		osc->sampleFraction += osc->phaseInc;
		osc->samplePosition += (osc->sampleFraction >> 17);
		osc->sampleFraction &= 0x1ffffu;

		if(looped && osc->samplePosition >= sampleSize)
		{
			osc->samplePosition %= sampleSize;
		}

		osc->output = oscOut;
		buf[i] = oscOut * gain;
	}
}
//---------------------------------------------------------------
/* Render an imported user sample selected by osc->waveform - OSC_SAMPLE_START.
   Valid slots are 0..sampleCount-1. Any waveform outside that range, an empty
   slot or an inactive/finished one-shot fills the buffer with zeros. */
void calcUserSampleOscBlock(OscInfo* osc, int16_t* buf, const uint8_t size ,const float gain)
{
	if(osc->waveform < OSC_SAMPLE_START)
	{
		memset(buf, 0, size * sizeof(int16_t));
		return;
	}

	const uint8_t sampleIndex = (uint8_t)(osc->waveform - OSC_SAMPLE_START);
	const uint8_t sampleCount = sampleMemory_getNumSamples();

	if(sampleIndex >= sampleCount)
	{
		memset(buf, 0, size * sizeof(int16_t));
		return;
	}

	SampleInfo info = sampleMemory_getSampleInfo(sampleIndex);
	const uint32_t sampleSize = info.size;
	const uint8_t looped = info.looped;
	const int16_t* sampleData = info.data;

	/* Metadata guard: zero-length samples, missing data and completed
	   one-shots all render silence. Looped samples never clear sampleActive. */
	if(sampleSize == 0u || sampleData == NULL || !osc->sampleActive)
	{
		memset(buf, 0, size * sizeof(int16_t));
		return;
	}

	uint8_t i;
	for(i = 0; i < size; i++)
	{
		uint32_t pos = osc->samplePosition;
		int16_t oscOut = 0;

		if(pos >= sampleSize)
		{
			if(looped)
			{
				/* Looped samples wrap at the imported frame count. */
				pos %= sampleSize;
			}
			else
			{
				/* One-shots clear the gate once the read head passes the final
				   frame, then output zeros until the next trigger reset. */
				osc->sampleActive = 0u;
				osc->output = 0;
				buf[i] = 0;
				continue;
			}
		}
		const uint32_t nextPos = pos + 1u;

#if INTERPOLATE_OSC
		oscOut = sampleData[pos];
		if(nextPos < sampleSize)
		{
			const float frac = (osc->sampleFraction & 0x1ffffu) * 0.00000762939453125f;
			oscOut += frac * (sampleData[nextPos] - oscOut);
		}
#else
		oscOut = sampleData[pos];
#endif

		osc->sampleFraction += osc->phaseInc;
		osc->samplePosition += (osc->sampleFraction >> 17);
		osc->sampleFraction &= 0x1ffffu;

		if(looped && sampleSize > 0u && osc->samplePosition >= sampleSize)
		{
			osc->samplePosition %= sampleSize;
		}

		osc->output = oscOut;
		buf[i] = oscOut * gain;
	}
}
//---------------------------------------------------------------
/*
void calcSampleOscBlock(OscInfo* osc, int16_t* buf, const uint8_t size ,const float gain)
{
	uint8_t i;
	for(i=0;i<size;i++)
	{
		const uint32_t oscPhase = osc->phase;
		int16_t oscOut ;
		uint32_t  itg	= oscPhase>>17;


	#if INTERPOLATE_OSC
		//todo use ldm instead of ldr to laod multiple values from memory
		oscOut = crashSample[itg++];
		const float frac = (oscPhase&20000)*0.00000762939453125f;//=> * 1/0x20000
		oscOut += frac*(crashSample[itg] - oscOut);
	#else
		oscOut = crashSample[itg];
	#endif
		oscOut = (oscOut - 127)*256;

		osc->phase = oscPhase + osc->phaseInc;
		buf[i] = oscOut * gain;
	}
}
*/
//-----------------------------------------------------------
IN_ITCM_RAM void calcPwmBlock(OscInfo* osc, int16_t* buf, uint8_t size ,const float gain, const float pwm)
{



	uint8_t i;
	for(i=0;i<size;i++)
	{
		const uint32_t oscPhase = osc->phase;
		const uint32_t oscPhase2 = osc->phase + pwm * (UINT32_MAX/2);
		int16_t oscOut ;
		uint32_t  itg	= oscPhase>>22;
		uint32_t  itg2	= oscPhase2>>22;


		#if INTERPOLATE_FM_OSC
			oscOut = sawTable[osc->tableOffset][itg++];
			//const float frac	= (oscPhase&0x003FFFFF)*2.38418579101562e-07f;
			//const float frac = (itg&0x003FFFFF)*2.38418579101562e-07f;
			//oscOut += frac*(sawTable[osc->tableOffset][itg] - oscOut);
			uint32_t frac = oscPhase & 0x3FFFFF;
			oscOut = oscOut + (int16_t)(((int64_t)(sawTable[osc->tableOffset][itg] - oscOut) * frac)   >>22);

			int16_t osc2Out = sawTable[osc->tableOffset][itg2++] ;//* -1;
			//const float frac	= (index&0x003FFFFF)*2.38418579101562e-07f;
			//osc2Out += frac*(sawTable[osc->tableOffset][itg2] * -1 - osc2Out);
			frac = oscPhase2 & 0x3FFFFF;
			osc2Out = osc2Out + (int16_t)(((int64_t)(sawTable[osc->tableOffset][itg2++] - osc2Out) * frac)   >>22);

			oscOut =  __QSUB16(oscOut,osc2Out);

		#else
			oscOut = sawTable[overtoneIndex][itg];
		#endif

			osc->phase = oscPhase + osc->phaseInc;
			osc->output = oscOut;
			buf[i] = oscOut * gain;
	}
}
//---------------------------------------------------------------
/*
int16_t calcSampleOsc(OscInfo* osc)
{
	const uint32_t oscPhase = osc->phase;
	int16_t oscOut ;

	uint32_t  itg	= oscPhase>>17;

#if INTERPOLATE_OSC
	//todo use ldm instead of ldr to laod multiple values from memory
	oscOut = crashSample[itg++];
	const float frac = (oscPhase&20000)*0.00000762939453125f;//=> * 1/0x20000
	oscOut += frac*(crashSample[itg] - oscOut);
#else
	oscOut = crashSample[itg];
#endif
	oscOut = (oscOut - 127)*256;

	osc->phase = oscPhase + osc->phaseInc;
	osc->output = oscOut;
	return oscOut;

};
*/
 //-----------------------------------------------------------
void osc_calcSineFreq(OscInfo* osc)
{
	osc->phaseInc = freq2PhaseIncr(osc->freq* osc->pitchMod*osc->modNodeValue);
}
//-----------------------------------------------------------
void osc_calcNoiseFreq(OscInfo* osc)
{
	osc_calcSineFreq(osc);
}
//-----------------------------------------------------------
void osc_calcWavetableFreq(OscInfo* osc)
{
	const float currentFreq = osc->freq*osc->pitchMod*osc->modNodeValue;
	osc->phaseInc = freq2PhaseIncr1024(currentFreq);

	const uint8_t overtoneIndex = freqToTableIndex(currentFreq);
	osc->tableOffset = overtoneIndex>10?10:overtoneIndex;
}
//-----------------------------------------------------------
void osc_calcSampleFreq(OscInfo* osc)
{
	const float currentFreq = osc->freq*osc->pitchMod*osc->modNodeValue;
	osc->phaseInc = freq2PhaseIncr32767(currentFreq);
}
//-----------------------------------------------------------
void osc_calcUserSampleFreq(OscInfo* osc)
{
	const float currentFreq = osc->freq*osc->pitchMod*osc->modNodeValue;
	float sampleRate = 44100.f;
	if(osc->waveform >= OSC_SAMPLE_START)
	{
		const uint8_t sampleIndex = (uint8_t)(osc->waveform - OSC_SAMPLE_START);
		SampleInfo info = sampleMemory_getSampleInfo(sampleIndex);
		if(info.size != 0u && info.data != NULL && info.sampleRate != 0u)
			sampleRate = (float)info.sampleRate;
	}

	/* Sample playback is relative to the original sample rate: at coarse/fine
	   centre (MIDI note 60) the sample plays at its original speed (one source
	   frame per engine sample); coarse/fine above or below speed it up/down. */
	const float baseFreq = MidiNoteFrequencies[60];
	if(baseFreq <= 0.f || currentFreq <= 0.f)
	{
		osc->phaseInc = 0u;
		return;
	}
	const float framesPerSample = (currentFreq / baseFreq) * (sampleRate / REAL_FS);
	const float inc = framesPerSample * 131072.f;
	osc->phaseInc = inc >= 4294967295.f ? 0xffffffffu : (uint32_t)(inc + 0.5f);
}
//-----------------------------------------------------------
 void osc_setFreq(OscInfo* osc)
 {
		switch(osc->waveform)
		{
		case SINE:
			osc_calcSineFreq(osc);
			break;

		case SAW:
			osc_calcWavetableFreq(osc);
			break;

		case TRI:
			osc_calcWavetableFreq(osc);
			break;

		case REC:
			osc_calcWavetableFreq(osc);
			break;

		case NOISE:
			osc_calcNoiseFreq(osc);
			break;


		case PWM:
			osc_calcWavetableFreq(osc);
			break;

		//samples
		default:
			osc_calcUserSampleFreq(osc);
			break;

		}
 }
 //-----------------------------------------------------------
 void osc_setBaseNote(OscInfo* osc, uint8_t baseNote)
 {

	 //get fine tune
	 const float cent = midiParser_calcDetune(osc->midiFreq&0xff);
	 //calc coarse tune
	 int16_t note =  (osc->midiFreq>>8) + (baseNote-SEQ_DEFAULT_NOTE);
	 if(note>127)note=127;
	 if(note<0)note=0;

	 osc->freq = MidiNoteFrequencies[note]*cent;
	 osc->baseNote = baseNote;
 };

 //-----------------------------------------------------------
 IN_ITCM_RAM void osc_recalcFreq(OscInfo* osc)
 {
	 //get fine tune
	 const float cent = midiParser_calcDetune(osc->midiFreq&0xff);
	 //calc coarse tune
	 int16_t note =  (osc->midiFreq>>8) + (osc->baseNote-SEQ_DEFAULT_NOTE);

	 if(note>127)note=127;
 	 if(note<0)note=0;

	 osc->freq = MidiNoteFrequencies[note]*cent;
 }
 //-----------------------------------------------------------
