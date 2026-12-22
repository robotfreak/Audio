// Polyphonic synthesizer with a 16 step sequencer, for a Pico 2 or Pico 2 W
// with the Pimoroni Pico Audio Pack (PCM5100A).
//
// The pack is wired to: DATA = GP9, BCLK = GP10, LRCLK/WS = GP11, MUTE = GP22
//
// It plays by itself: drums, a bass with a filter sweep, chords and an
// arpeggio with echo. Chords and arpeggio share 6 voices, each with 2 oscillators,
// a filter and an envelope. No buttons or knobs are needed. The Serial Monitor
// (115200) controls it, type h for the list of commands.
//
// To make your own song, edit the tables below "Song". For more voices raise
// NUM_VOICES. The Serial Monitor shows the CPU load and reports dropouts.

#include <Audio.h>

const int PIN_BCLK = 10;
const int PIN_WS = 11; // always BCLK + 1
const int PIN_DATA = 9;
const int PIN_MUTE = 22; // low = muted

// ---------------------------------------------------------------- Song

const int STEPS = 16; // sixteenth notes in a bar
const int BARS = 4;   // the bars repeat, one chord for each

// MIDI note numbers, lowest note first
const uint8_t chords[BARS][4] = {
  {57, 60, 64, 67}, // Am7
  {53, 57, 60, 64}, // Fmaj7
  {55, 60, 64, 67}, // C/G
  {55, 59, 62, 67}, // G
};
const uint8_t bassRoots[BARS] = {33, 29, 36, 31};

// x = hit, . = rest
const char kickSteps[]  = "x...x...x...x.x.";
const char snareSteps[] = "....x.......x...";
const char hihatSteps[] = "..x...x...x...xx";

const int8_t REST = -1;
// semitones above the bass root
const int8_t bassSteps[STEPS] = {
  0, REST, 0, REST, 12, REST, 0, REST, 0, REST, 7, REST, 12, REST, 10, 7};
// which note of the chord, 4 to 7 = one octave higher
const int8_t arpSteps[STEPS] = {
  0, 2, 4, REST, 3, 5, REST, 2, 4, 6, REST, 5, 3, REST, 2, 1};

// ---------------------------------------------------------------- Sound

const int NUM_VOICES = 6; // up to 16, see groupMixer

struct Voice {
  AudioSynthWaveform osc1, osc2;
  AudioMixer4 mixer;
  AudioFilterStateVariable filter;
  AudioEffectEnvelope envelope;
  AudioConnection c1{osc1, 0, mixer, 0};
  AudioConnection c2{osc2, 0, mixer, 1};
  AudioConnection c3{mixer, 0, filter, 0};
  AudioConnection c4{filter, 0, envelope, 0};

  uint32_t startedAt = 0; // step counter, to find the oldest voice
  uint32_t endsAt = 0;
  bool held = false;
};

Voice voices[NUM_VOICES];
AudioMixer4 groupMixer[4];
AudioMixer4 polyMixer;

AudioSynthWaveform bassOsc;
AudioSynthWaveformDc bassSweep; // moves the bass filter
AudioFilterStateVariable bassFilter;
AudioEffectEnvelope bassEnvelope;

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
AudioConnection m2(bassEnvelope, 0, mainMixer, 1);
AudioConnection m3(drumMixer, 0, mainMixer, 2);
AudioConnection m4(reverb, 0, mainMixer, 3);
AudioConnection m5(mainMixer, 0, leftMixer, 0);
AudioConnection m6(delay1, 0, leftMixer, 1);
AudioConnection m7(mainMixer, 0, rightMixer, 0);
AudioConnection m8(delay1, 1, rightMixer, 1);
AudioConnection m9(leftMixer, 0, i2s1, 0);
AudioConnection m10(rightMixer, 0, i2s1, 1);

AudioConnection voiceOut[NUM_VOICES];

float noteToFrequency(int note) {
  return 440.0f * powf(2.0f, (note - 69) / 12.0f);
}

// ---------------------------------------------------------------- Sequencer

int bpm = 110;
float cutoff = 1800.0f;
bool playing = true;
bool trackOn[4] = {true, true, true, true};
const char *const trackNames[4] = {"drums", "bass", "chords", "arpeggio"};
enum { DRUMS, BASS, CHORDS, ARP };

uint32_t stepCount = 0; // steps since the start
uint32_t nextStepAt = 0; // micros()
uint32_t bassEndsAt = 0;
bool i2sOk = false;
bool droppedAudio = false;

uint32_t stepMicros() {
  return 15000000UL / bpm; // 4 steps in a beat
}

// The echo follows the tempo: 3 steps on the left, 2 steps on the right
void updateDelayTime() {
  delay1.delay(0, stepMicros() * 3 / 1000.0f);
  delay1.delay(1, stepMicros() * 2 / 1000.0f);
}

// A silent voice if there is one, else the oldest. Voices that were already
// released are taken before voices that are still held.
Voice &findVoice() {
  Voice *best = nullptr;
  for (Voice &v : voices) {
    if (!v.envelope.isActive()) return v;
    if (!best || (best->held && !v.held)
        || (best->held == v.held && v.startedAt < best->startedAt)) {
      best = &v;
    }
  }
  return *best;
}

Voice &playNote(int note, int lengthInSteps) {
  Voice &v = findVoice();
  float f = noteToFrequency(note);
  v.osc1.frequency(f);
  v.osc2.frequency(f * 1.006f); // slightly detuned
  v.startedAt = stepCount;
  v.endsAt = stepCount + lengthInSteps;
  v.held = true;
  return v;
}

void playChordNote(int note) {
  Voice &v = playNote(note, STEPS - 1);
  v.envelope.attack(60);
  v.envelope.decay(400);
  v.envelope.sustain(0.6);
  v.envelope.release(250);
  v.envelope.noteOn();
}

void playArpNote(int note) {
  Voice &v = playNote(note, 1);
  v.envelope.attack(3);
  v.envelope.decay(150);
  v.envelope.sustain(0.4);
  v.envelope.release(150);
  v.envelope.noteOn();
}

void playBass(int note) {
  bassOsc.frequency(noteToFrequency(note));
  bassSweep.amplitude(1.0f); // open the filter, then close it again
  bassSweep.amplitude(0.0f, 180);
  bassEnvelope.noteOn();
  bassEndsAt = stepCount + 1;
}

void releaseFinishedNotes(bool all) {
  for (Voice &v : voices) {
    if (v.held && (all || stepCount >= v.endsAt)) {
      v.envelope.noteOff();
      v.held = false;
    }
  }
  if (all || stepCount >= bassEndsAt) bassEnvelope.noteOff();
}

void playStep() {
  int step = stepCount % STEPS;
  int bar = (stepCount / STEPS) % BARS;

  releaseFinishedNotes(false);

  if (trackOn[DRUMS]) {
    if (kickSteps[step] == 'x') kick.noteOn();
    if (snareSteps[step] == 'x') {
      snareBody.noteOn();
      snareEnvelope.noteOn();
    }
    if (hihatSteps[step] == 'x') hihatEnvelope.noteOn();
  }
  if (trackOn[BASS] && bassSteps[step] != REST) {
    playBass(bassRoots[bar] + bassSteps[step]);
  }
  if (trackOn[CHORDS] && step == 0) {
    for (uint8_t note : chords[bar]) playChordNote(note);
  }
  if (trackOn[ARP] && arpSteps[step] != REST) {
    int i = arpSteps[step];
    playArpNote(chords[bar][i % 4] + 12 + 12 * (i / 4));
  }

  digitalWrite(LED_BUILTIN, step % 4 == 0); // LED flashes on the beat
  stepCount++;
}

void runSequencer() {
  if (!playing) return;
  uint32_t now = micros();
  if ((int32_t)(now - nextStepAt) < 0) return;
  nextStepAt += stepMicros(); // not now + ..., so the tempo does not drift
  if ((int32_t)(now - nextStepAt) >= 0) nextStepAt = now + stepMicros();
  playStep();
}

// A slow sweep of the filter in all voices
void runFilterSweep() {
  static uint32_t last = 0;
  if (millis() - last < 5) return;
  last = millis();
  float lfo = sinf(last * (2.0f * PI / 9000.0f)); // 9 seconds
  float f = cutoff * powf(2.0f, lfo);
  for (Voice &v : voices) v.filter.frequency(f);
}

// ---------------------------------------------------------------- Serial Monitor

void printStatus() {
  Serial.printf("%s, %s, %d BPM, cutoff %d Hz, CPU %.1f %% (max %.1f %%), audio memory max %d%s\n",
    i2sOk ? "I2S ok" : "I2S FAILED", playing ? "playing" : "stopped", bpm, (int)cutoff,
    AudioProcessorUsage(), AudioProcessorUsageMax(), AudioMemoryUsageMax(),
    droppedAudio ? ", AUDIO DROPOUTS" : "");
  droppedAudio = false;
}

void printHelp() {
  Serial.println("p = play/stop   + - = tempo   < > = filter   s = status");
  Serial.println("1 = drums   2 = bass   3 = chords   4 = arpeggio (on/off)");
}

void runCommands() {
  if (!Serial.available()) return;
  char c = Serial.read();
  switch (c) {
    case 'p':
      playing = !playing;
      if (playing) {
        stepCount = 0;
        nextStepAt = micros();
      } else {
        releaseFinishedNotes(true);
      }
      break;
    case '+': bpm = min(bpm + 5, 200); updateDelayTime(); break;
    case '-': bpm = max(bpm - 5, 70); updateDelayTime(); break;
    case '>': cutoff = min(cutoff * 1.25f, 6000.0f); break;
    case '<': cutoff = max(cutoff / 1.25f, 200.0f); break;
    case '1': case '2': case '3': case '4': {
      int track = c - '1';
      trackOn[track] = !trackOn[track];
      Serial.printf("%s %s\n", trackNames[track], trackOn[track] ? "on" : "off");
      return;
    }
    case 's': break;
    case 'h': case '?': printHelp(); return;
    default: return; // for example the line end from the Serial Monitor
  }
  printStatus();
}

// ---------------------------------------------------------------- Arduino

void setup() {
  pinMode(LED_BUILTIN, OUTPUT);
  digitalWrite(LED_BUILTIN, HIGH); // shows that the program started
  Serial.begin(115200);

  for (int i = 0; i < NUM_VOICES; i++) {
    Voice &v = voices[i];
    voiceOut[i].connect(v.envelope, 0, groupMixer[i / 4], i % 4);
    v.osc1.begin(0.5, 220, WAVEFORM_BANDLIMIT_SAWTOOTH);
    v.osc2.begin(0.5, 220, WAVEFORM_BANDLIMIT_SAWTOOTH);
    v.mixer.gain(0, 0.5);
    v.mixer.gain(1, 0.5);
    v.filter.resonance(1.4);
    v.envelope.hold(0);
  }
  for (AudioMixer4 &m : groupMixer) {
    for (int ch = 0; ch < 4; ch++) m.gain(ch, 0.4);
  }

  bassOsc.begin(0.6, 55, WAVEFORM_BANDLIMIT_SQUARE);
  bassFilter.frequency(180);
  bassFilter.resonance(2.0);
  bassFilter.octaveControl(3.0);
  bassEnvelope.attack(3);
  bassEnvelope.hold(0);
  bassEnvelope.decay(120);
  bassEnvelope.sustain(0.7);
  bassEnvelope.release(60);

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
  hihatEnvelope.decay(45);
  hihatEnvelope.sustain(0);
  drumMixer.gain(0, 0.8);
  drumMixer.gain(1, 0.25);
  drumMixer.gain(2, 0.35);
  drumMixer.gain(3, 0.3);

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
  mainMixer.gain(3, 0.5);
  leftMixer.gain(1, 0.4);
  rightMixer.gain(1, 0.4);

  // begin() before AudioMemory(), so the default pins are never used
  i2sOk = i2s1.begin(PIN_BCLK, PIN_WS, PIN_DATA);
  AudioMemory(260); // the delay keeps up to 222 of them at 70 BPM
  pinMode(PIN_MUTE, OUTPUT);
  digitalWrite(PIN_MUTE, HIGH);

  delay(500);
  AudioOutputI2S::i2s.getUnderflow(); // forget the empty buffers of the start
  AudioProcessorUsageMaxReset();
  nextStepAt = micros();
}

void loop() {
  runSequencer();
  runFilterSweep();
  runCommands();

  if (AudioOutputI2S::i2s.getUnderflow()) droppedAudio = true;

  static uint32_t lastStatus = 0;
  if (millis() - lastStatus >= 5000) {
    lastStatus = millis();
    printStatus();
  }
}
