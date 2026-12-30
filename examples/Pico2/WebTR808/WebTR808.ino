// TR-808 drum machine for a Pico 2 or Pico 2 W with the Pimoroni Pico Audio
// Pack (PCM5100A), played by the sequencer page web/tr808.html.
//
// The Pico shows up on the computer as the USB MIDI device "Pico TR-808". Open
// the page in Chrome and press start. The page holds the patterns and the tempo,
// this program calculates the sounds, see DrumMachine808.h. Any other program
// that sends MIDI works too. The Serial Monitor (115200) works at the same time,
// type h there.
//
// The pack is wired to: DATA = GP9, BCLK = GP10, LRCLK/WS = GP11, MUTE = GP22
//
// MIDI on channel 10, n is the number of the sound:
//   n  sound          note   knobs
//   0  bass drum      35 36  tune, decay, tone
//   1  snare          38 40  tune, snappy (as decay), tone
//   2  low tom        41 43  tune, decay
//   3  mid tom        45 47  tune, decay
//   4  high tom       48 50  tune, decay
//   5  low conga      64     tune, decay
//   6  mid conga      63     tune, decay
//   7  high conga     62     tune, decay
//   8  rim shot       37     tune
//   9  claves         75     tune
//   10 hand clap      39     decay
//   11 maracas        70     decay
//   12 cowbell        56     tune, decay
//   13 cymbal         49 57  decay, tone
//   14 open hi-hat    46     decay
//   15 closed hi-hat  42 44  decay
// Controllers: 7 volume, 16+n level, 32+n tune, 48+n decay, 80+n tone.
// 64 is the middle position. Velocity 127 is an accent.
//
// Twice a second the Pico sends its state on channel 16: controller 22 =
// PROTOCOL_VERSION, 20 = CPU load in percent, 21 = number of audio dropouts.

#include <Audio.h>
#include <CoreMutex.h>
#include <MIDIUSB.h>
#include <USB.h>
#include "DrumMachine808.h"

const int PIN_BCLK = 10;
const int PIN_WS = 11; // always BCLK + 1
const int PIN_DATA = 9;
const int PIN_MUTE = 22; // low = muted

// The page checks it. WebMidiSequencer uses 1, so the pages can tell the two
// programs apart.
const int PROTOCOL_VERSION = 80;

const uint8_t DRUM_CHANNEL = 9; // MIDI channel 10

// ---------------------------------------------------------------- Audio objects

class AudioSynthDrums808 : public AudioStream {
public:
  AudioSynthDrums808() : AudioStream(0, NULL) {}
  DrumMachine808 machine;
  virtual void update() {
    audio_block_t *block = allocate();
    if (!block) return;
    machine.render(block->data, AUDIO_BLOCK_SAMPLES);
    transmit(block);
    release(block);
  }
};

AudioSynthDrums808 drums;
AudioOutputI2S i2s1;
AudioConnection c1(drums, 0, i2s1, 0);
AudioConnection c2(drums, 0, i2s1, 1);

bool i2sOk = false;
uint32_t dropouts = 0;
uint32_t usbMessages = 0;

// ---------------------------------------------------------------- MIDI

int voiceOfNote(uint8_t note) {
  switch (note) {
    case 35: case 36: return DrumMachine808::BASS_DRUM;
    case 38: case 40: return DrumMachine808::SNARE;
    case 41: case 43: return DrumMachine808::LOW_TOM;
    case 45: case 47: return DrumMachine808::MID_TOM;
    case 48: case 50: return DrumMachine808::HIGH_TOM;
    case 64: return DrumMachine808::LOW_CONGA;
    case 63: return DrumMachine808::MID_CONGA;
    case 62: return DrumMachine808::HIGH_CONGA;
    case 37: return DrumMachine808::RIM_SHOT;
    case 75: return DrumMachine808::CLAVES;
    case 39: return DrumMachine808::HAND_CLAP;
    case 70: return DrumMachine808::MARACAS;
    case 56: return DrumMachine808::COWBELL;
    case 49: case 57: return DrumMachine808::CYMBAL;
    case 46: return DrumMachine808::OPEN_HAT;
    case 42: case 44: return DrumMachine808::CLOSED_HAT;
    default: return -1;
  }
}

uint32_t ledOffAt = 0;

void hit(int voice, uint8_t velocity) {
  float x = velocity / 127.0f;
  drums.machine.trigger((DrumMachine808::Voice)voice, x * sqrtf(x));
  if (voice == DrumMachine808::BASS_DRUM) { // LED flashes with the bass drum
    digitalWrite(LED_BUILTIN, HIGH);
    ledOffAt = millis() + 60;
  }
}

void controlChange(uint8_t control, uint8_t value) {
  float x = value >= 64 ? 0.5f + (value - 64) / 126.0f : value / 128.0f; // 64 is 0.5
  DrumMachine808::Knob knob;
  if (control == 7) { drums.machine.setVolume(value / 127.0f); return; }
  else if (control >= 16 && control < 32) { knob = DrumMachine808::LEVEL; x = value / 127.0f; }
  else if (control >= 32 && control < 48) knob = DrumMachine808::TUNE;
  else if (control >= 48 && control < 64) knob = DrumMachine808::DECAY;
  else if (control >= 80 && control < 96) knob = DrumMachine808::TONE;
  else return;
  drums.machine.set((DrumMachine808::Voice)(control & 15), knob, x);
}

// The USB interrupt must not run at the same time, so both functions lock USB
bool readUsbPacket(uint8_t packet[4]) {
  CoreMutex lock(&USB.mutex);
  return lock && MidiUSB.readPacket(packet);
}

void sendUsbControl(uint8_t control, uint8_t value) {
  const uint8_t packet[4] = {0x0B, 0xBF, control, value}; // channel 16
  CoreMutex lock(&USB.mutex);
  if (lock) MidiUSB.writePacket(packet); // dropped when nobody reads
}

void runUsbMidi() {
  uint8_t packet[4];
  while (readUsbPacket(packet)) {
    usbMessages++;
    if (packet[1] == (0x90 | DRUM_CHANNEL) && packet[3] > 0) {
      int voice = voiceOfNote(packet[2]);
      if (voice >= 0) hit(voice, packet[3]);
    } else if (packet[1] == (0xB0 | DRUM_CHANNEL)) {
      controlChange(packet[2], packet[3]);
    }
  }

  static uint32_t lastReport = 0;
  if (MidiUSB.connected() && millis() - lastReport >= 500) {
    lastReport = millis();
    sendUsbControl(22, PROTOCOL_VERSION);
    sendUsbControl(20, constrain((int)AudioProcessorUsage(), 0, 127));
    sendUsbControl(21, min(dropouts, (uint32_t)127));
  }
}

// ---------------------------------------------------------------- Serial Monitor

void printStatus() {
  Serial.printf("%s, USB MIDI %s, CPU %.1f %% (max %.1f %%), messages %lu, dropouts %lu\n",
    i2sOk ? "I2S ok" : "I2S FAILED", MidiUSB.connected() ? "connected" : "not connected",
    AudioProcessorUsage(), AudioProcessorUsageMax(),
    (unsigned long)usbMessages, (unsigned long)dropouts);
}

int testVoice = -1; // plays all sounds one after the other, without the page
uint32_t testNextAt = 0;

void runCommands() {
  if (testVoice >= 0 && (int32_t)(millis() - testNextAt) >= 0) {
    hit(testVoice++, 110);
    testNextAt = millis() + 500;
    if (testVoice == DrumMachine808::NUM_VOICES) testVoice = -1;
  }
  if (!Serial.available()) return;
  switch (Serial.read()) {
    case 't':
      testVoice = 0;
      testNextAt = millis();
      break;
    case 'a': // the highest CPU load
      for (int v = 0; v < DrumMachine808::NUM_VOICES; v++) hit(v, 127);
      break;
    case 's': printStatus(); break;
    case 'r':
      AudioProcessorUsageMaxReset();
      dropouts = 0;
      break;
    case 'h': case '?':
      Serial.println("t = play all sounds   a = all at once   s = status   r = reset CPU max and dropouts");
      break;
  }
}

// ---------------------------------------------------------------- Arduino

void setup() {
  pinMode(LED_BUILTIN, OUTPUT);
  digitalWrite(LED_BUILTIN, HIGH); // shows that the program started
  Serial.begin(115200);

  // begin() before AudioMemory(), so the default pins are never used
  i2sOk = i2s1.begin(PIN_BCLK, PIN_WS, PIN_DATA);
  AudioMemory(8);
  pinMode(PIN_MUTE, OUTPUT);
  digitalWrite(PIN_MUTE, HIGH);

  // Last, so the page can only send when everything is ready. The USB
  // connection restarts here, also for the Serial Monitor.
  USB.setProduct("Pico TR-808");
  MidiUSB.setName("Pico TR-808");
  MidiUSB.begin();

  delay(500);
  AudioOutputI2S::i2s.getUnderflow(); // forget the empty buffers of the start
  AudioProcessorUsageMaxReset();
  digitalWrite(LED_BUILTIN, LOW);
}

void loop() {
  runUsbMidi();
  runCommands();

  if (ledOffAt && (int32_t)(millis() - ledOffAt) >= 0) {
    digitalWrite(LED_BUILTIN, LOW);
    ledOffAt = 0;
  }
  if (AudioOutputI2S::i2s.getUnderflow()) dropouts++;
}
