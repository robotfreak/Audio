/* Audio Library for Teensy 3.X
 * Copyright (c) 2018, Paul Stoffregen, paul@pjrc.com
 *
 * Development of this audio library was funded by PJRC.COM, LLC by sales of
 * Teensy and Audio Adaptor boards.  Please support PJRC's efforts to develop
 * open source software by purchasing Teensy or other PJRC products.
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice, development funding notice, and this permission
 * notice shall be included in all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
 * THE SOFTWARE.
 */

// A fixed point implementation of Freeverb by Jezar at Dreampoint
//  http://blog.bjornroche.com/2012/06/freeverb-original-public-domain-code-by.html
//  https://music.columbia.edu/pipermail/music-dsp/2001-October/045433.html

// Arduino builds the Pico with -Os by default. With -O2 the synth objects need
// 15 to 40 % fewer instructions, so use it here whatever the Tools menu says.
#pragma GCC optimize ("O2")

#include <Arduino.h>
#include "effect_freeverb.h"
#include "utility/dspinst.h"

AudioEffectFreeverb::AudioEffectFreeverb() : AudioStream(1, inputQueueArray)
{
	memset(comb1buf, 0, sizeof(comb1buf));
	memset(comb2buf, 0, sizeof(comb2buf));
	memset(comb3buf, 0, sizeof(comb3buf));
	memset(comb4buf, 0, sizeof(comb4buf));
	memset(comb5buf, 0, sizeof(comb5buf));
	memset(comb6buf, 0, sizeof(comb6buf));
	memset(comb7buf, 0, sizeof(comb7buf));
	memset(comb8buf, 0, sizeof(comb8buf));
	comb1index = 0;
	comb2index = 0;
	comb3index = 0;
	comb4index = 0;
	comb5index = 0;
	comb6index = 0;
	comb7index = 0;
	comb8index = 0;
	comb1filter = 0;
	comb2filter = 0;
	comb3filter = 0;
	comb4filter = 0;
	comb5filter = 0;
	comb6filter = 0;
	comb7filter = 0;
	comb8filter = 0;
	combdamp1 = 6553;
	combdamp2 = 26215;
	combfeeback = 27524;
	memset(allpass1buf, 0, sizeof(allpass1buf));
	memset(allpass2buf, 0, sizeof(allpass2buf));
	memset(allpass3buf, 0, sizeof(allpass3buf));
	memset(allpass4buf, 0, sizeof(allpass4buf));
	allpass1index = 0;
	allpass2index = 0;
	allpass3index = 0;
	allpass4index = 0;
}


// The effects run one filter over the whole block, then the next one, instead
// of all filters for each sample. The result is the same to the bit, but the
// filter state stays in CPU registers. That needs much less time on a Pico.

// Same result as sat16(), for rshift 1 to 31 known at compile time
#define SAT16(n, rshift) \
	signed_saturate_rshift((n) + (int32_t)((uint32_t)((n) >> 31) >> (32 - (rshift))), 16, (rshift))

static void scaleInput(const int16_t *in, int16_t *out)
{
	for (int i=0; i < AUDIO_BLOCK_SAMPLES; i++) {
		// TODO: scale numerical range depending on roomsize & damping
		int32_t n = in[i] * 8738;
		out[i] = SAT16(n, 17); // for numerical headroom
	}
}

// Low pass feedback comb filter, adds its output to sum
static void comb(const int16_t *in, int32_t *sum, int16_t *buf, uint32_t length,
	uint16_t &index, int16_t &filter, int32_t damp1, int32_t damp2, int32_t feedback)
{
	const int16_t *end = in + AUDIO_BLOCK_SAMPLES;
	int16_t *p = buf + index;
	int16_t *bufend = buf + length;
	int32_t state = filter;

	do {
		int32_t bufout = *p;
		*sum++ += bufout;
		int32_t n = bufout * damp2 + state * damp1;
		state = SAT16(n, 15);
		n = state * feedback;
		n = *in++ + SAT16(n, 15);
		*p++ = signed_saturate_rshift(n, 16, 0);
		if (p >= bufend) p = buf;
	} while (in < end);
	filter = state;
	index = p - buf;
}

static void scaleSum(const int32_t *sum, int16_t *out)
{
	for (int i=0; i < AUDIO_BLOCK_SAMPLES; i++) {
		int32_t n = sum[i] * 31457;
		out[i] = SAT16(n, 17);
	}
}

static void allpass(int16_t *data, int16_t *buf, uint32_t length, uint16_t &index)
{
	const int16_t *end = data + AUDIO_BLOCK_SAMPLES;
	int16_t *p = buf + index;
	int16_t *bufend = buf + length;

	do {
		int32_t in = *data;
		int32_t bufout = *p;
		*p++ = in + (bufout >> 1);
		int32_t n = bufout - in;
		*data++ = SAT16(n, 1);
		if (p >= bufend) p = buf;
	} while (data < end);
	index = p - buf;
}

static void scaleOutput(int16_t *data)
{
	for (int i=0; i < AUDIO_BLOCK_SAMPLES; i++) {
		int32_t n = data[i] * 30;
		data[i] = signed_saturate_rshift(n, 16, 0);
	}
}

#define COMB(n, side) comb(input, sum, comb##n##buf##side, sizeof(comb##n##buf##side)/sizeof(int16_t), \
	comb##n##index##side, comb##n##filter##side, combdamp1, combdamp2, combfeeback)
#define ALLPASS(data, n, side) allpass(data, allpass##n##buf##side, \
	sizeof(allpass##n##buf##side)/sizeof(int16_t), allpass##n##index##side)

// TODO: move this to one of the data files, use in output_adat.cpp, output_tdm.cpp, etc
static const audio_block_t zeroblock = {
0, 0, 0, {
0, 0, 0, 0,
#if AUDIO_BLOCK_SAMPLES > 4
0, 0, 0, 0,
#endif
#if AUDIO_BLOCK_SAMPLES > 8
0, 0, 0, 0, 0, 0, 0, 0,
#endif
#if AUDIO_BLOCK_SAMPLES > 16
0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
#endif
#if AUDIO_BLOCK_SAMPLES > 32
0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
#endif
#if AUDIO_BLOCK_SAMPLES > 48
0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
#endif
#if AUDIO_BLOCK_SAMPLES > 64
0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
#endif
#if AUDIO_BLOCK_SAMPLES > 80
0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
#endif
#if AUDIO_BLOCK_SAMPLES > 96
0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
#endif
#if AUDIO_BLOCK_SAMPLES > 112
0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
#endif
} };

void AudioEffectFreeverb::update()
{
#if defined(__ARM_ARCH_7EM__)
	const audio_block_t *block;
	audio_block_t *outblock;
	int16_t input[AUDIO_BLOCK_SAMPLES];
	int32_t sum[AUDIO_BLOCK_SAMPLES];

	outblock = allocate();
	if (!outblock) {
		audio_block_t *tmp = receiveReadOnly(0);
		if (tmp) release(tmp);
		return;
	}
	block = receiveReadOnly(0);
	if (!block) block = &zeroblock;

	scaleInput(block->data, input);
	memset(sum, 0, sizeof(sum));
	COMB(1, );
	COMB(2, );
	COMB(3, );
	COMB(4, );
	COMB(5, );
	COMB(6, );
	COMB(7, );
	COMB(8, );
	scaleSum(sum, outblock->data);
	ALLPASS(outblock->data, 1, );
	ALLPASS(outblock->data, 2, );
	ALLPASS(outblock->data, 3, );
	ALLPASS(outblock->data, 4, );
	scaleOutput(outblock->data);
	transmit(outblock);
	release(outblock);
	if (block != &zeroblock) release((audio_block_t *)block);

#elif defined(KINETISL)
	audio_block_t *block;
	block = receiveReadOnly(0);
	if (block) release(block);
#endif
}


AudioEffectFreeverbStereo::AudioEffectFreeverbStereo() : AudioStream(1, inputQueueArray)
{
	memset(comb1bufL, 0, sizeof(comb1bufL));
	memset(comb2bufL, 0, sizeof(comb2bufL));
	memset(comb3bufL, 0, sizeof(comb3bufL));
	memset(comb4bufL, 0, sizeof(comb4bufL));
	memset(comb5bufL, 0, sizeof(comb5bufL));
	memset(comb6bufL, 0, sizeof(comb6bufL));
	memset(comb7bufL, 0, sizeof(comb7bufL));
	memset(comb8bufL, 0, sizeof(comb8bufL));
	comb1indexL = 0;
	comb2indexL = 0;
	comb3indexL = 0;
	comb4indexL = 0;
	comb5indexL = 0;
	comb6indexL = 0;
	comb7indexL = 0;
	comb8indexL = 0;
	comb1filterL = 0;
	comb2filterL = 0;
	comb3filterL = 0;
	comb4filterL = 0;
	comb5filterL = 0;
	comb6filterL = 0;
	comb7filterL = 0;
	comb8filterL = 0;
	memset(comb1bufR, 0, sizeof(comb1bufR));
	memset(comb2bufR, 0, sizeof(comb2bufR));
	memset(comb3bufR, 0, sizeof(comb3bufR));
	memset(comb4bufR, 0, sizeof(comb4bufR));
	memset(comb5bufR, 0, sizeof(comb5bufR));
	memset(comb6bufR, 0, sizeof(comb6bufR));
	memset(comb7bufR, 0, sizeof(comb7bufR));
	memset(comb8bufR, 0, sizeof(comb8bufR));
	comb1indexR = 0;
	comb2indexR = 0;
	comb3indexR = 0;
	comb4indexR = 0;
	comb5indexR = 0;
	comb6indexR = 0;
	comb7indexR = 0;
	comb8indexR = 0;
	comb1filterR = 0;
	comb2filterR = 0;
	comb3filterR = 0;
	comb4filterR = 0;
	comb5filterR = 0;
	comb6filterR = 0;
	comb7filterR = 0;
	comb8filterR = 0;
	combdamp1 = 6553;
	combdamp2 = 26215;
	combfeeback = 27524;
	memset(allpass1bufL, 0, sizeof(allpass1bufL));
	memset(allpass2bufL, 0, sizeof(allpass2bufL));
	memset(allpass3bufL, 0, sizeof(allpass3bufL));
	memset(allpass4bufL, 0, sizeof(allpass4bufL));
	allpass1indexL = 0;
	allpass2indexL = 0;
	allpass3indexL = 0;
	allpass4indexL = 0;
	memset(allpass1bufR, 0, sizeof(allpass1bufR));
	memset(allpass2bufR, 0, sizeof(allpass2bufR));
	memset(allpass3bufR, 0, sizeof(allpass3bufR));
	memset(allpass4bufR, 0, sizeof(allpass4bufR));
	allpass1indexR = 0;
	allpass2indexR = 0;
	allpass3indexR = 0;
	allpass4indexR = 0;
}

void AudioEffectFreeverbStereo::update()
{
#if defined(__ARM_ARCH_7EM__)
	const audio_block_t *block;
	audio_block_t *outblockL;
	audio_block_t *outblockR;
	int16_t input[AUDIO_BLOCK_SAMPLES];
	int32_t sum[AUDIO_BLOCK_SAMPLES];

	block = receiveReadOnly(0);
	outblockL = allocate();
	outblockR = allocate();
	if (!outblockL || !outblockR) {
		if (outblockL) release(outblockL);
		if (outblockR) release(outblockR);
		if (block) release((audio_block_t *)block);
		return;
	}
	if (!block) block = &zeroblock;

	scaleInput(block->data, input);
	memset(sum, 0, sizeof(sum));
	COMB(1, L);
	COMB(2, L);
	COMB(3, L);
	COMB(4, L);
	COMB(5, L);
	COMB(6, L);
	COMB(7, L);
	COMB(8, L);
	scaleSum(sum, outblockL->data);
	ALLPASS(outblockL->data, 1, L);
	ALLPASS(outblockL->data, 2, L);
	ALLPASS(outblockL->data, 3, L);
	ALLPASS(outblockL->data, 4, L);
	scaleOutput(outblockL->data);
	memset(sum, 0, sizeof(sum));
	COMB(1, R);
	COMB(2, R);
	COMB(3, R);
	COMB(4, R);
	COMB(5, R);
	COMB(6, R);
	COMB(7, R);
	COMB(8, R);
	scaleSum(sum, outblockR->data);
	ALLPASS(outblockR->data, 1, R);
	ALLPASS(outblockR->data, 2, R);
	ALLPASS(outblockR->data, 3, R);
	ALLPASS(outblockR->data, 4, R);
	scaleOutput(outblockR->data);
	transmit(outblockL, 0);
	transmit(outblockR, 1);
	release(outblockL);
	release(outblockR);
	if (block != &zeroblock) release((audio_block_t *)block);

#elif defined(KINETISL)
	audio_block_t *block;
	block = receiveReadOnly(0);
	if (block) release(block);
#endif
}



