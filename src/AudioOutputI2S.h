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
  bool begin(uint pBCLK = 20, uint pWS = 21, uint pDOUT = 22);
  void update();

private:
  static AudioOutputI2S *instance;
  static void autostartDefault(void);
  bool started = false;
  uint startedBCLK = 0;
  uint startedDOUT = 0;
  uint startedCore = 0;
};

#endif // AudioOutputI2S_h