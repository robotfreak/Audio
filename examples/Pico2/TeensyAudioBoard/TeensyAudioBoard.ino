// Listening test for the Teensy Audio Adaptor Board (SGTL5000) on a Pico 2 or 2 W.
//
// Board signal   Pico 2          Pad on Rev D (Teensy 4.x)   Pad on Rev C (Teensy 3.x)
// MCLK           GP15 (pin 20)   23                          11
// BCLK           GP20 (pin 26)   21                          9
// LRCLK          GP21 (pin 27)   20                          23
// DIN            GP22 (pin 29)   7                           22
// SDA            GP4  (pin 6)    18                          18
// SCL            GP5  (pin 7)    19                          19
// 3.3V           3V3  (pin 36)   3.3V                        3.3V
// GND            GND  (pin 38)   GND                         GND
//
// Keep the wires short, MCLK runs at 11.3 MHz. Never connect 5 V.
//
// The headphone jack is for headphones only. Its ground is a driven output of the
// chip, not GND. Connect speakers and amplifiers to the line out pads (L, R, GND).
// No sound? Try the TeensyAudioBoardCheck example.
//
// The includes and the block between the GUItool comments are an unmodified
// export from the Audio System Design Tool (gui/index.html).
//
// LED: blinks with the notes = fine, blinks very fast = the board does not answer
// correctly on I2C, stays on = the I2S output did not start.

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

AudioControlSGTL5000     sgtl5000_1;     //xy=1544,334
// GUItool: end automatically generated code

const float notes[] = {130.81, 155.56, 196.00, 233.08, 261.63, 233.08, 196.00, 155.56};
unsigned int step = 0;

void setup() {
  pinMode(LED_BUILTIN, OUTPUT);
  digitalWrite(LED_BUILTIN, HIGH); // shows that the program started
  Serial.begin(115200);
  delay(1000);

  AudioMemory(20); // starts I2S and MCLK on the default pins, needed before enable()

  if (!sgtl5000_1.enable()) {
    while (true) {
      Serial.println("SGTL5000 does not answer, check SDA, SCL, MCLK, 3.3V and GND");
      digitalWrite(LED_BUILTIN, HIGH);
      delay(50);
      digitalWrite(LED_BUILTIN, LOW);
      delay(50);
    }
  }
  sgtl5000_1.volume(0.5); // headphones only, line out has a fixed level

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
  digitalWrite(LED_BUILTIN, HIGH);
  delay(300);
  envelope1.noteOff();
  // LED blinks with the notes while audio runs, and stays on if it does not
  if (AudioProcessorUsageMax() > 0) digitalWrite(LED_BUILTIN, LOW);
  delay(200);

  if (step % 8 == 0) {
    Serial.print("CPU max ");
    Serial.print(AudioProcessorUsageMax());
    Serial.print(" %, audio memory max ");
    Serial.println(AudioMemoryUsageMax());
  }
}
