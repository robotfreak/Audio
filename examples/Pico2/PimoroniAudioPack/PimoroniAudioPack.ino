// Listening test for the Pimoroni Pico Audio Pack (PCM5100A) on a Pico 2 or Pico 2 W.
//
// The pack is wired to: DATA = GP9, BCLK = GP10, LRCLK/WS = GP11, MUTE = GP22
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

const int PIN_BCLK = 10;
const int PIN_WS = 11; // always BCLK + 1
const int PIN_DATA = 9;
const int PIN_MUTE = 22; // low = muted

const float notes[] = {130.81, 155.56, 196.00, 233.08, 261.63, 233.08, 196.00, 155.56};
unsigned int step = 0;
bool i2sOk = false;

void setup() {
  pinMode(LED_BUILTIN, OUTPUT);
  digitalWrite(LED_BUILTIN, HIGH); // shows that the program started
  Serial.begin(115200);
  delay(1000);

  // begin() before AudioMemory(), so the default pins are never used
  i2sOk = i2s1.begin(PIN_BCLK, PIN_WS, PIN_DATA);
  AudioMemory(20);
  pinMode(PIN_MUTE, OUTPUT);
  digitalWrite(PIN_MUTE, HIGH);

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
  if (i2sOk && AudioProcessorUsageMax() > 0) digitalWrite(LED_BUILTIN, LOW);
  delay(200);

  if (step % 8 == 0) {
    Serial.print(i2sOk ? "I2S ok, CPU max " : "I2S FAILED, CPU max ");
    Serial.print(AudioProcessorUsageMax());
    Serial.print(" %, audio memory max ");
    Serial.println(AudioMemoryUsageMax());
  }
}
