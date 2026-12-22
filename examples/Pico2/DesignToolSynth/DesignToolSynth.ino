// Listening test for the Pico 2 (RP2350) and an I2S DAC, e.g. a PCM5102.
//
// Default wiring:  BCLK = GP20,  LRCLK/WS = GP21,  DIN = GP22
//
// The block between the GUItool comments and the includes are an unmodified
// export from the Audio System Design Tool (gui/index.html).
//
// You should hear a slow arpeggio with a clear attack, a decay to a quieter
// sustained level, and reverb that is different on the left and the right.

#include <Audio.h>
#include <Wire.h>
#include <SPI.h>
#include <SD.h>
#include <SerialFlash.h>

// GUItool: begin automatically generated code
AudioSynthWaveform       waveform1;      //xy=494,334
AudioSynthWaveform       waveform2;      //xy=644,334
AudioMixer4              mixer1;         //xy=794,334
AudioFilterStateVariable filter1;        //xy=944,334
AudioEffectEnvelope      envelope1;      //xy=1094,334
AudioEffectFreeverbStereo freeverbs1;     //xy=1244,334
AudioOutputI2S           i2s1;           //xy=1394,334

AudioConnection          patchCord1(waveform1, 0, mixer1, 0);
AudioConnection          patchCord2(waveform2, 0, mixer1, 1);
AudioConnection          patchCord3(mixer1, 0, filter1, 0);
AudioConnection          patchCord4(filter1, 0, envelope1, 0);
AudioConnection          patchCord5(envelope1, freeverbs1);
AudioConnection          patchCord6(freeverbs1, 0, i2s1, 0);
AudioConnection          patchCord7(freeverbs1, 1, i2s1, 1);

// GUItool: end automatically generated code

const float notes[] = {130.81, 155.56, 196.00, 233.08, 261.63, 233.08, 196.00, 155.56};
unsigned int step = 0;

void setup() {
  Serial.begin(115200);
  AudioMemory(20); // also starts the I2S output on the default pins
  // For other pins: i2s1.begin(bclk, bclk + 1, data);

  waveform1.begin(0.4, notes[0], WAVEFORM_BANDLIMIT_SAWTOOTH);
  waveform2.begin(0.4, notes[0], WAVEFORM_BANDLIMIT_SAWTOOTH);
  filter1.frequency(1200);
  filter1.resonance(1.5);
  envelope1.attack(20);
  envelope1.hold(0);
  envelope1.decay(150);
  envelope1.sustain(0.4);
  envelope1.release(250);
  freeverbs1.roomsize(0.6);
  freeverbs1.damping(0.5);
}

void loop() {
  float f = notes[step++ % 8];
  waveform1.frequency(f);
  waveform2.frequency(f * 1.005); // slightly detuned
  envelope1.noteOn();
  delay(300);
  envelope1.noteOff();
  delay(200);

  if (step % 8 == 0) {
    Serial.print("CPU max ");
    Serial.print(AudioProcessorUsageMax());
    Serial.print(" %, audio memory max ");
    Serial.println(AudioMemoryUsageMax());
  }
}
