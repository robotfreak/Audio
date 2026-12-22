#ifndef AudioOutputI2S_h
#define AudioOutputI2S_h

#include <I2S.h>
#include "AudioStream.h"

class AudioOutputI2S : public AudioStream {
protected:
  audio_block_t *inputQueueArray[2];

public:
  static I2S i2s;
  AudioOutputI2S();
  // Optional: AudioMemory() starts the output on the default pins. Call begin()
  // to use other pins, before or after AudioMemory() but on the same core.
  // pWS must be pBCLK + 1, the PIO program needs adjacent clock pins.
  // Returns false if the pins are not usable or the I2S could not be started.
  //
  // pMCLK: master clock output for codecs like the SGTL5000, 256 x sample rate.
  // MCLK_AUTO uses MCLK_DEFAULT_PIN if the sketch has a codec control object, and
  // no pin otherwise. MCLK changes the CPU clock to 135.6 MHz (271.2 MHz if it was
  // 250 MHz or more), because the clocks must be exact divisions of it. The
  // sample rate is then 44141 Hz, 1.6 cents above 44100.
  static const int MCLK_AUTO = -1;
  static const int MCLK_NONE = -2;
  static const int MCLK_DEFAULT_PIN = 15;
  bool begin(uint pBCLK = 20, uint pWS = 21, uint pDOUT = 22, int pMCLK = MCLK_AUTO);
  static bool mclkNeeded; // set by codec control objects
  void update();

private:
  static AudioOutputI2S *instance;
  static void autostartDefault(void);
  bool started = false;
  uint startedBCLK = 0;
  uint startedDOUT = 0;
  int startedMCLK = MCLK_NONE;
  uint startedCore = 0;
};

#endif // AudioOutputI2S_h