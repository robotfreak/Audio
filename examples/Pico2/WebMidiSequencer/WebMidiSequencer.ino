// Synthesizer for the sequencer page web/sequencer.html, for a Pico 2 or Pico 2 W
// with the Pimoroni Pico Audio Pack (PCM5100A).
//
// The Pico shows up on the computer as a USB MIDI device. Open the page in
// Chrome, press the connect button and then play. The page holds the song and
// the tempo, this program makes the sound. Any other program that sends MIDI
// works too. The Serial Monitor (115200) works at the same time, type h there.
//
// The pack is wired to: DATA = GP9, BCLK = GP10, LRCLK/WS = GP11, MUTE = GP22
//
// A MIDI keyboard on GP1 (Serial1, through an optocoupler) can play along with
// the melody sound. Its clock is ignored, the tempo comes from the page.
//
// MIDI channels on USB:
//   1 = chords, 2 = bass (one note at a time), 3 = melody
//   10 = drums: 36 kick, 38 snare, 42 closed hi-hat, 46 open hi-hat
// Controllers on each of these channels:
//   7 volume, 74 filter, 71 resonance, 73 attack, 75 decay, 79 sustain,
//   72 release, 1 modulation (opens the filter), 64 sustain pedal
// Controllers for everything, on any channel: 91 reverb, 94 echo
//
// Twice a second the Pico sends its state on channel 16: controller 22 =
// PROTOCOL_VERSION, 20 = CPU load in percent, 21 = number of audio dropouts.

#include <Audio.h>
#include <CoreMutex.h>
#include <MIDIUSB.h>
#include <USB.h>
#include "MidiInput.h"

const int PIN_BCLK = 10;
const int PIN_WS = 11; // always BCLK + 1
const int PIN_DATA = 9;
const int PIN_MUTE = 22; // low = muted
const int PIN_MIDI_RX = 1; // Serial1

const int PROTOCOL_VERSION = 1; // the page checks it

// ---------------------------------------------------------------- Parts

enum Part : uint8_t { CHORDS, BASS, MELODY, DRUMS, KEYBOARD, NUM_PARTS, NO_PART };

struct Sound {
  float volume;     // 0 to 1
  float cutoff;     // Hz
  float resonance;  // 0.7 to 5
  float attack, decay, release; // milliseconds
  float sustain;    // 0 to 1
};

Sound sounds[NUM_PARTS] = {
  {0.8, 1800, 1.4, 60, 400, 250, 0.6},
  {0.8, 180, 2.0, 3, 120, 60, 0.7},
  {0.8, 1800, 1.4, 3, 150, 150, 0.4},
  {0.8, 0, 0, 0, 0, 0, 0}, // drums only use the volume
};
float modulation[NUM_PARTS]; // 0 to 1, opens the filter by up to 2 octaves
float pitchBend[NUM_PARTS];  // semitones
bool pedalDown[NUM_PARTS];

// ---------------------------------------------------------------- Audio objects

const int NUM_VOICES = 8; // up to 16, see groupMixer

// Chords, melody and keyboard share these voices
struct Voice {
  AudioSynthWaveform osc1, osc2;
  AudioMixer4 mixer;
  AudioFilterStateVariable filter;
  AudioEffectEnvelope envelope;
  AudioConnection c1{osc1, 0, mixer, 0};
  AudioConnection c2{osc2, 0, mixer, 1};
  AudioConnection c3{mixer, 0, filter, 0};
  AudioConnection c4{filter, 0, envelope, 0};

  Part part = CHORDS;
  uint8_t note = 0;
  uint8_t velocity = 0;
  bool held = false;
  bool keyDown = false;   // false while only the sustain pedal holds the note
  uint32_t startedAt = 0; // note counter, to find the oldest voice
};

Voice voices[NUM_VOICES];
AudioMixer4 groupMixer[4];
AudioMixer4 polyMixer;

AudioSynthWaveform bassOsc;
AudioSynthWaveformDc bassSweep; // moves the bass filter
AudioFilterStateVariable bassFilter;
AudioEffectEnvelope bassEnvelope;
AudioMixer4 bassMixer; // for the velocity

AudioSynthSimpleDrum kick, snareBody;
AudioSynthNoiseWhite noise;
AudioFilterStateVariable hihatFilter;
AudioEffectEnvelope snareEnvelope, hihatEnvelope;
AudioMixer4 drumMixer;

AudioMixer4 delayInput; // poly voices + feedback
AudioEffectDelay delay1; // output 0 = left, 1 = right
AudioMixer4 reverbInput;
AudioEffectFreeverb reverb; // the stereo version needs twice the CPU
AudioMixer4 mainMixer; // poly, bass, drums, reverb
AudioMixer4 leftMixer, rightMixer;
AudioOutputI2S i2s1;

AudioConnection g0(groupMixer[0], 0, polyMixer, 0);
AudioConnection g1(groupMixer[1], 0, polyMixer, 1);
AudioConnection g2(groupMixer[2], 0, polyMixer, 2);
AudioConnection g3(groupMixer[3], 0, polyMixer, 3);

AudioConnection b1(bassOsc, 0, bassFilter, 0);
AudioConnection b2(bassSweep, 0, bassFilter, 1);
AudioConnection b3(bassFilter, 0, bassEnvelope, 0);
AudioConnection b4(bassEnvelope, 0, bassMixer, 0);

AudioConnection d1(noise, 0, snareEnvelope, 0);
AudioConnection d2(noise, 0, hihatFilter, 0);
AudioConnection d3(hihatFilter, 2, hihatEnvelope, 0); // 2 = high pass
AudioConnection d4(kick, 0, drumMixer, 0);
AudioConnection d5(snareBody, 0, drumMixer, 1);
AudioConnection d6(snareEnvelope, 0, drumMixer, 2);
AudioConnection d7(hihatEnvelope, 0, drumMixer, 3);

AudioConnection e1(polyMixer, 0, delayInput, 0);
AudioConnection e2(delay1, 0, delayInput, 1);
AudioConnection e3(delayInput, 0, delay1, 0);
AudioConnection e4(polyMixer, 0, reverbInput, 0);
AudioConnection e5(delay1, 0, reverbInput, 1);
AudioConnection e6(drumMixer, 0, reverbInput, 2);
AudioConnection e7(reverbInput, 0, reverb, 0);

AudioConnection m1(polyMixer, 0, mainMixer, 0);
AudioConnection m2(bassMixer, 0, mainMixer, 1);
AudioConnection m3(drumMixer, 0, mainMixer, 2);
AudioConnection m4(reverb, 0, mainMixer, 3);
AudioConnection m5(mainMixer, 0, leftMixer, 0);
AudioConnection m6(delay1, 0, leftMixer, 1);
AudioConnection m7(mainMixer, 0, rightMixer, 0);
AudioConnection m8(delay1, 1, rightMixer, 1);
AudioConnection m9(leftMixer, 0, i2s1, 0);
AudioConnection m10(rightMixer, 0, i2s1, 1);

AudioConnection voiceOut[NUM_VOICES];

bool i2sOk = false;
uint32_t dropouts = 0;

// The keyboard plays with the sound of the melody
Sound &soundOf(Part part) {
  return sounds[part == KEYBOARD ? MELODY : part];
}

Part partOfChannel(uint8_t channel) { // 0 = MIDI channel 1
  switch (channel) {
    case 0: return CHORDS;
    case 1: return BASS;
    case 2: return MELODY;
    case 9: return DRUMS;
    default: return NO_PART;
  }
}

float noteToFrequency(float note) {
  return 440.0f * powf(2.0f, (note - 69) / 12.0f);
}

// ---------------------------------------------------------------- Voices

void updatePitch(Voice &v) {
  float f = noteToFrequency(v.note + pitchBend[v.part]);
  v.osc1.frequency(f);
  v.osc2.frequency(f * 1.006f); // slightly detuned
}

void updateLevel(Voice &v) {
  float level = 0.5f * soundOf(v.part).volume * (0.25f + v.velocity / 127.0f);
  v.mixer.gain(0, level);
  v.mixer.gain(1, level);
}

void updateFilter(Voice &v) {
  Sound &s = soundOf(v.part);
  v.filter.frequency(min(s.cutoff * powf(2.0f, 2.0f * modulation[v.part]), 10000.0f));
  v.filter.resonance(s.resonance);
}

// Lower means this voice is taken first
int voicePriority(const Voice &v) {
  if (!v.held) return 0;              // already fading out
  return v.part == KEYBOARD ? 2 : 1;  // take notes of the page before the keyboard
}

// A silent voice if there is one, else the oldest of the least important ones
Voice &findVoice() {
  Voice *best = nullptr;
  for (Voice &v : voices) {
    if (!v.held && !v.envelope.isActive()) return v;
    if (!best || voicePriority(v) < voicePriority(*best)
        || (voicePriority(v) == voicePriority(*best)
            && (int32_t)(v.startedAt - best->startedAt) < 0)) {
      best = &v;
    }
  }
  return *best;
}

void releaseVoice(Voice &v) {
  v.envelope.noteOff();
  v.held = false;
}

void voiceOn(Part part, uint8_t note, uint8_t velocity) {
  static uint32_t noteCount = 0;
  // the same key again while the pedal holds the first note
  for (Voice &v : voices) {
    if (v.held && v.part == part && v.note == note) releaseVoice(v);
  }
  Voice &v = findVoice();
  v.part = part;
  v.note = note;
  v.velocity = velocity;
  v.startedAt = noteCount++;
  v.held = v.keyDown = true;
  updatePitch(v);
  updateLevel(v);
  updateFilter(v);
  Sound &s = soundOf(part);
  v.envelope.attack(s.attack);
  v.envelope.decay(s.decay);
  v.envelope.sustain(s.sustain);
  v.envelope.release(s.release);
  v.envelope.noteOn();
}

void voiceOff(Part part, uint8_t note) {
  for (Voice &v : voices) {
    if (!v.held || !v.keyDown || v.part != part || v.note != note) continue;
    v.keyDown = false;
    if (!pedalDown[part]) releaseVoice(v);
  }
}

void setPedal(Part part, bool down) {
  pedalDown[part] = down;
  if (down) return;
  for (Voice &v : voices) {
    if (v.held && v.part == part && !v.keyDown) releaseVoice(v);
  }
}

// ---------------------------------------------------------------- Bass

int bassNote = -1; // the note that sounds, or -1

void updateBass() {
  Sound &s = sounds[BASS];
  if (bassNote >= 0) bassOsc.frequency(noteToFrequency(bassNote + pitchBend[BASS]));
  bassFilter.frequency(min(s.cutoff * powf(2.0f, 2.0f * modulation[BASS]), 1500.0f));
  bassFilter.resonance(s.resonance);
}

void bassOn(uint8_t note, uint8_t velocity) {
  Sound &s = sounds[BASS];
  bassNote = note;
  updateBass();
  bassMixer.gain(0, 0.25f + velocity / 127.0f);
  bassSweep.amplitude(1.0f); // open the filter, then close it again
  bassSweep.amplitude(0.0f, max(s.decay * 1.5f, 10.0f));
  bassEnvelope.attack(s.attack);
  bassEnvelope.decay(s.decay);
  bassEnvelope.sustain(s.sustain);
  bassEnvelope.release(s.release);
  bassEnvelope.noteOn();
}

void bassOff(int note) {
  if (note != bassNote) return; // a later note took over
  bassEnvelope.noteOff();
  bassNote = -1;
}

// ---------------------------------------------------------------- Drums

void drumOn(uint8_t note, uint8_t velocity) {
  float level = 0.25f + velocity / 127.0f;
  switch (note) {
    case 35: case 36:
      drumMixer.gain(0, 0.8f * level);
      kick.noteOn();
      break;
    case 38: case 40:
      drumMixer.gain(1, 0.25f * level);
      drumMixer.gain(2, 0.35f * level);
      snareBody.noteOn();
      snareEnvelope.noteOn();
      break;
    case 42: case 44: case 46: // the closed hi-hat cuts off the open one
      drumMixer.gain(3, 0.3f * level);
      hihatEnvelope.decay(note == 46 ? 350 : 45);
      hihatEnvelope.noteOn();
      break;
  }
}

// ---------------------------------------------------------------- Tempo

// The echo follows the MIDI clock: 3 sixteenth notes on the left, 2 on the
// right. At slow tempos it is twice as fast, because AudioMemory() limits its
// length.
float bpm = 110;
bool clockRunning = false;
uint32_t lastClockAt = 0; // micros()

void updateDelayTime() {
  float step = 15000.0f / bpm;
  while (step * 3 > 645) step /= 2;
  delay1.delay(0, step * 3);
  delay1.delay(1, step * 2);
}

// Measures whole beats. Small changes are ignored, they would be audible.
void clockTick(bool restart) {
  static uint32_t startedAt = 0;
  static int count = 0;
  uint32_t now = micros();
  if (restart || !clockRunning) count = 0;
  lastClockAt = now;
  clockRunning = true;
  if (restart) return;
  digitalWrite(LED_BUILTIN, count % 24 < 6); // LED flashes on the beat
  if (count == 24) {
    float measured = 60e6f / (now - startedAt);
    if (fabsf(measured - bpm) > 0.9f && measured > 20 && measured < 400) {
      bpm = measured;
      updateDelayTime();
    }
    count = 0;
  }
  if (count == 0) startedAt = now;
  count++;
}

// ---------------------------------------------------------------- MIDI

uint32_t usbMessages = 0, keyboardMessages = 0;

void setReverb(float amount) { mainMixer.gain(3, amount); }

void setEcho(float amount) {
  leftMixer.gain(1, amount);
  rightMixer.gain(1, amount);
}

// 0 to 127 becomes low to high, with the same ratio for each step
float exponential(uint8_t value, float low, float high) {
  return low * powf(high / low, value / 127.0f);
}

void allNotesOff(Part part) {
  pedalDown[part] = false;
  if (part == BASS) bassOff(bassNote);
  for (Voice &v : voices) {
    if (v.held && v.part == part) releaseVoice(v);
  }
}

void updatePart(Part part) {
  if (part == BASS) updateBass();
  for (Voice &v : voices) {
    if (&soundOf(v.part) != &soundOf(part)) continue;
    updatePitch(v);
    updateLevel(v);
    updateFilter(v);
  }
}

void controlChange(Part part, uint8_t control, uint8_t value) {
  Sound &s = soundOf(part);
  switch (control) {
    case 1: modulation[part] = value / 127.0f; break;
    case 7:
      s.volume = value / 127.0f;
      if (part == BASS) mainMixer.gain(1, 0.55f * s.volume);
      if (part == DRUMS) mainMixer.gain(2, 0.75f * s.volume);
      break;
    case 64: setPedal(part, value >= 64); return;
    case 71: s.resonance = 0.7f + 4.3f * value / 127.0f; break;
    case 72: s.release = exponential(value, 10, 3000); return; // for the next note
    case 73: s.attack = exponential(value, 1, 2000); return;
    case 74:
      s.cutoff = part == BASS ? exponential(value, 40, 1500) : exponential(value, 100, 10000);
      break;
    case 75: s.decay = exponential(value, 10, 3000); return;
    case 79: s.sustain = value / 127.0f; return;
    case 120: case 123: allNotesOff(part); return;
    default: return;
  }
  updatePart(part);
}

void handleMidi(Part part, const MidiMessage &m) {
  if (m.type == 0xB0 && m.data1 == 91) { setReverb(m.data2 / 127.0f); return; }
  if (m.type == 0xB0 && m.data1 == 94) { setEcho(m.data2 / 127.0f); return; }
  if (part == NO_PART) return;
  switch (m.type) {
    case 0x90:
      if (m.data2 > 0) {
        if (part == DRUMS) drumOn(m.data1, m.data2);
        else if (part == BASS) bassOn(m.data1, m.data2);
        else voiceOn(part, m.data1, m.data2);
        break;
      }
      // fall through, velocity 0 means note off
    case 0x80:
      if (part == BASS) bassOff(m.data1);
      else if (part != DRUMS) voiceOff(part, m.data1);
      break;
    case 0xB0:
      controlChange(part, m.data1, m.data2);
      break;
    case 0xE0:
      pitchBend[part] = ((m.data2 << 7 | m.data1) - 8192) / 8192.0f * 2.0f;
      updatePart(part);
      break;
  }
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

void releaseUsbNotes() {
  allNotesOff(CHORDS);
  allNotesOff(BASS);
  allNotesOff(MELODY);
}

void runUsbMidi() {
  static bool wasConnected = false;
  bool connected = MidiUSB.connected();
  if (wasConnected && !connected) { // unplugged: no note may hang
    releaseUsbNotes();
  }
  wasConnected = connected;
  // The page went away while it played, for example because the tab was closed
  if (clockRunning && micros() - lastClockAt > 1000000) {
    clockRunning = false;
    releaseUsbNotes();
  }

  uint8_t packet[4];
  while (readUsbPacket(packet)) {
    usbMessages++;
    uint8_t kind = packet[0] & 0x0F;
    if (kind >= 0x08 && kind <= 0x0E) {
      MidiMessage m = {(uint8_t)(packet[1] & 0xF0), (uint8_t)(packet[1] & 0x0F),
                       packet[2], packet[3]};
      handleMidi(partOfChannel(m.channel), m);
    } else if (packet[1] == MIDI_CLOCK) {
      clockTick(false);
    } else if (packet[1] == MIDI_START) {
      clockTick(true);
    } else if (packet[1] == MIDI_STOP) {
      clockRunning = false;
    }
  }

  static uint32_t lastReport = 0;
  if (connected && millis() - lastReport >= 500) {
    lastReport = millis();
    sendUsbControl(22, PROTOCOL_VERSION);
    sendUsbControl(20, constrain((int)AudioProcessorUsage(), 0, 127));
    sendUsbControl(21, min(dropouts, (uint32_t)127));
  }
}

void runKeyboard() {
  static MidiParser parser;
  while (Serial1.available()) {
    MidiMessage m;
    if (!parser.parse(Serial1.read(), m) || m.type >= MIDI_CLOCK) continue;
    keyboardMessages++;
    handleMidi(KEYBOARD, m);
  }
}

// ---------------------------------------------------------------- Serial Monitor

void printStatus() {
  Serial.printf("%s, USB MIDI %s, %d BPM, CPU %.1f %% (max %.1f %%), audio memory max %d, "
    "messages: USB %lu, keyboard %lu, dropouts %lu\n",
    i2sOk ? "I2S ok" : "I2S FAILED", MidiUSB.connected() ? "connected" : "not connected",
    (int)lroundf(bpm), AudioProcessorUsage(), AudioProcessorUsageMax(), AudioMemoryUsageMax(),
    (unsigned long)usbMessages, (unsigned long)keyboardMessages, (unsigned long)dropouts);
}

// Plays one chord with a kick drum, to check the sound without the page
uint32_t testEndsAt = 0;
const uint8_t testChord[] = {57, 60, 64, 67};

void runCommands() {
  if (testEndsAt && (int32_t)(millis() - testEndsAt) >= 0) {
    for (uint8_t note : testChord) voiceOff(CHORDS, note);
    testEndsAt = 0;
  }
  if (!Serial.available()) return;
  switch (Serial.read()) {
    case 't':
      drumOn(36, 100);
      for (uint8_t note : testChord) voiceOn(CHORDS, note, 100);
      testEndsAt = millis() + 1000;
      break;
    case 's': printStatus(); break;
    case 'r':
      AudioProcessorUsageMaxReset();
      dropouts = 0;
      break;
    case 'h': case '?':
      Serial.println("t = test sound   s = status   r = reset CPU max and dropouts");
      break;
  }
}

// ---------------------------------------------------------------- Arduino

void setup() {
  pinMode(LED_BUILTIN, OUTPUT);
  digitalWrite(LED_BUILTIN, HIGH); // shows that the program started
  Serial.begin(115200);
  Serial1.setRX(PIN_MIDI_RX);
  Serial1.begin(31250);
  gpio_pull_up(PIN_MIDI_RX); // quiet when no keyboard is connected

  for (int i = 0; i < NUM_VOICES; i++) {
    Voice &v = voices[i];
    voiceOut[i].connect(v.envelope, 0, groupMixer[i / 4], i % 4);
    v.osc1.begin(0.5, 220, WAVEFORM_BANDLIMIT_SAWTOOTH);
    v.osc2.begin(0.5, 220, WAVEFORM_BANDLIMIT_SAWTOOTH);
    v.envelope.hold(0);
  }
  for (AudioMixer4 &m : groupMixer) {
    for (int ch = 0; ch < 4; ch++) m.gain(ch, 0.4);
  }

  bassOsc.begin(0.6, 55, WAVEFORM_BANDLIMIT_SQUARE);
  bassFilter.octaveControl(3.0);
  bassEnvelope.hold(0);
  updateBass();

  kick.frequency(55);
  kick.length(280);
  kick.pitchMod(0.75);
  snareBody.frequency(180);
  snareBody.length(120);
  noise.amplitude(0.7);
  snareEnvelope.attack(1);
  snareEnvelope.hold(5);
  snareEnvelope.decay(130);
  snareEnvelope.sustain(0);
  hihatFilter.frequency(7000);
  hihatEnvelope.attack(1);
  hihatEnvelope.hold(3);
  hihatEnvelope.sustain(0);

  delayInput.gain(0, 0.5);
  delayInput.gain(1, 0.45); // feedback
  updateDelayTime();
  reverbInput.gain(0, 0.4);
  reverbInput.gain(1, 0.4);
  reverbInput.gain(2, 0.08);
  reverb.roomsize(0.7);
  reverb.damping(0.5);

  mainMixer.gain(0, 0.75);
  mainMixer.gain(1, 0.45);
  mainMixer.gain(2, 0.6);
  setReverb(0.5);
  setEcho(0.4);

  // begin() before AudioMemory(), so the default pins are never used
  i2sOk = i2s1.begin(PIN_BCLK, PIN_WS, PIN_DATA);
  AudioMemory(260); // the delay keeps up to 222 of them at 70 BPM
  pinMode(PIN_MUTE, OUTPUT);
  digitalWrite(PIN_MUTE, HIGH);

  // Last, so the page can only send when everything is ready. The USB
  // connection restarts here, also for the Serial Monitor.
  USB.setProduct("Pico Synth");
  MidiUSB.setName("Pico Synth");
  MidiUSB.begin();

  delay(500);
  AudioOutputI2S::i2s.getUnderflow(); // forget the empty buffers of the start
  AudioProcessorUsageMaxReset();
}

void loop() {
  runUsbMidi();
  runKeyboard();
  runCommands();

  if (AudioOutputI2S::i2s.getUnderflow()) dropouts++;

  static uint32_t lastStatus = 0;
  if (millis() - lastStatus >= 5000) {
    lastStatus = millis();
    printStatus();
  }
}
