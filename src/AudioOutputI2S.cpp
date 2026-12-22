#include "AudioOutputI2S.h"
#include <hardware/clocks.h>
#include <pico/stdlib.h>

// Define the static I2S instance
I2S AudioOutputI2S::i2s(OUTPUT);

AudioOutputI2S *AudioOutputI2S::instance = NULL;
bool AudioOutputI2S::mclkNeeded = false;

// The I2S library rounds both dividers down to integers. BCLK (64 x fs) and MCLK
// (256 x fs) only keep their fixed ratio if the CPU clock is just above a multiple
// of 2 * MCLK. The normal 150 MHz is not.
static bool setClockForMCLK(void) {
  const uint32_t mclkSM = 2 * 256 * AUDIO_SAMPLE_RATE;
  const uint32_t bclkSM = 2 * 64 * AUDIO_SAMPLE_RATE;
  uint32_t khz = (clock_get_hz(clk_sys) >= 250000000) ? 271200 : 135600;
  if (clock_get_hz(clk_sys) != khz * 1000 && !set_sys_clock_khz(khz, false)) return false;
  uint32_t hz = clock_get_hz(clk_sys);
  return hz / bclkSM == 4 * (hz / mclkSM);
}

AudioOutputI2S::AudioOutputI2S()
  : AudioStream(2, inputQueueArray) {
  instance = this;
  autostart = autostartDefault;
}

void AudioOutputI2S::autostartDefault(void) {
  if (instance && !instance->started) instance->begin();
}

extern void I2S_Transmitted(void);

bool AudioOutputI2S::begin(uint pBCLK, uint pWS, uint pDOUT, int pMCLK) {
  if (pMCLK == MCLK_AUTO) pMCLK = mclkNeeded ? MCLK_DEFAULT_PIN : MCLK_NONE;
  if (pWS != pBCLK + 1) {
    Serial.println("AudioOutputI2S: WS must be the pin after BCLK");
    return false;
  }
  if (started) {
    if (pBCLK == startedBCLK && pDOUT == startedDOUT && pMCLK == startedMCLK) return true;
    if (get_core_num() != startedCore) {
      Serial.println("AudioOutputI2S: call begin() and AudioMemory() on the same core");
      return false;
    }
    if (startedMCLK != MCLK_NONE && pMCLK == MCLK_NONE) {
      Serial.println("AudioOutputI2S: MCLK can not be switched off again");
      return false;
    }
    i2s.end();
    // hand the pins back, so nothing keeps driving them
    pinMode(startedBCLK, INPUT);
    pinMode(startedBCLK + 1, INPUT);
    pinMode(startedDOUT, INPUT);
    if (startedMCLK != MCLK_NONE) pinMode(startedMCLK, INPUT);
    started = false;
  }

  // Configure I2S clock, data, bit-depth and frequency
  // Sized for 6 blocks of stereo words
  // The DMA completion callback triggers audio updates
  if (!i2s.setBCLK(pBCLK) || !i2s.setDATA(pDOUT)
    || !i2s.setBitsPerSample(32) || !i2s.setFrequency(AUDIO_SAMPLE_RATE)
    || !i2s.setBuffers(6, AUDIO_BLOCK_SAMPLES * 2)) {
    Serial.println("AudioOutputI2S: invalid I2S settings");
    return false;
  }
  i2s.onTransmit(I2S_Transmitted);

  if (pMCLK != MCLK_NONE) {
    if (!setClockForMCLK() || !i2s.setMCLK(pMCLK) || !i2s.setMCLKmult(256)) {
      Serial.println("AudioOutputI2S: MCLK not possible");
      return false;
    }
  }

  if (!i2s.begin()) {
    Serial.println("AudioOutputI2S: failed to start I2S");
    return false;
  }
  started = true;
  startedBCLK = pBCLK;
  startedDOUT = pDOUT;
  startedMCLK = pMCLK;
  startedCore = get_core_num();
  update_setup();
  return true;
}

void AudioOutputI2S::update() {
  audio_block_t *inputLeftBlock = receiveReadOnly(0);
  audio_block_t *inputRightBlock = receiveReadOnly(1);
  static int32_t tmp[AUDIO_BLOCK_SAMPLES * 2];

  // Optimized sample packing: NULL checks hoisted outside the inner loop,
  // fast shift instead of 32-bit multiplication, and branchless 0-guard
  // for DAC auto-mute workarounds (e.g. PCM5100A/PCM5102).
  if (inputLeftBlock && inputRightBlock) {
    const int16_t *srcL = inputLeftBlock->data;
    const int16_t *srcR = inputRightBlock->data;
    for (int i = 0; i < AUDIO_BLOCK_SAMPLES; i++) {
      int32_t sL = srcL[i];
      int32_t sR = srcR[i];
      if (sL == 0) sL = 1;
      if (sR == 0) sR = 1;
      tmp[i * 2]     = sL << 16;
      tmp[i * 2 + 1] = sR << 16;
    }
  } else if (inputLeftBlock) {
    const int16_t *srcL = inputLeftBlock->data;
    for (int i = 0; i < AUDIO_BLOCK_SAMPLES; i++) {
      int32_t sL = srcL[i];
      if (sL == 0) sL = 1;
      tmp[i * 2]     = sL << 16;
      tmp[i * 2 + 1] = 1 << 16;
    }
  } else if (inputRightBlock) {
    const int16_t *srcR = inputRightBlock->data;
    for (int i = 0; i < AUDIO_BLOCK_SAMPLES; i++) {
      int32_t sR = srcR[i];
      if (sR == 0) sR = 1;
      tmp[i * 2]     = 1 << 16;
      tmp[i * 2 + 1] = sR << 16;
    }
  } else {
    for (int i = 0; i < AUDIO_BLOCK_SAMPLES * 2; i++) {
      tmp[i] = 1 << 16;
    }
  }
  
  i2s.write((uint8_t*)tmp, sizeof(tmp));
  
  if (inputLeftBlock) {
    release(inputLeftBlock);
  }
  if (inputRightBlock) {
    release(inputRightBlock);
  }
}
