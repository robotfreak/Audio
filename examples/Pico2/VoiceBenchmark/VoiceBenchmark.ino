// Measures how many synthesizer voices a Pico 2 can play at the same time.
//
// Made for the Pimoroni Pico Audio Pack, for other I2S DACs change the pins.
// Open the Serial Monitor (115200). The test takes about a minute and adds one
// voice after the other until the CPU is nearly full. It then prints a summary
// again every 10 seconds, so it does not matter when you open the monitor.
//
// You hear a quiet chord that gets fuller with every voice. After the test it
// keeps playing with the recommended number of voices.

#include <Audio.h>

const int PIN_BCLK = 10;
const int PIN_WS = 11; // always BCLK + 1
const int PIN_DATA = 9;
const int PIN_MUTE = 22; // low = muted

const int MAX_VOICES = 64;
const float SAFE_LOAD = 80.0f; // percent, leaves room for effects and your code
const float STOP_LOAD = 90.0f; // never fill the CPU, or this sketch stops too

enum VoiceType { SIMPLE, STANDARD, LADDER, NUM_TYPES };
const char *const typeNames[NUM_TYPES] = {
  "simple   (1 osc, envelope)",
  "standard (2 osc, state variable filter, envelope)",
  "ladder   (2 osc, ladder filter, envelope)",
};

// Objects without a connection do not use the CPU
struct Voice {
  AudioSynthWaveform osc1, osc2;
  AudioMixer4 mixer;
  AudioFilterStateVariable svf;
  AudioFilterLadder ladder;
  AudioEffectEnvelope envelope;
  AudioConnection c1, c2, c3, c4, out;
};

Voice voices[MAX_VOICES];
AudioMixer4 groupMixer[MAX_VOICES / 4];
AudioMixer4 sectionMixer[MAX_VOICES / 16];
AudioMixer4 mainMixer;
AudioEffectDelay delay1;
AudioEffectFreeverbStereo reverb;
AudioOutputI2S i2s1;

AudioConnection groupOut[MAX_VOICES / 4];
AudioConnection sectionOut[MAX_VOICES / 16];
AudioConnection left(mainMixer, 0, i2s1, 0);
AudioConnection right(mainMixer, 0, i2s1, 1);
AudioConnection delayIn, reverbIn;

struct Result {
  int safeVoices = 0;     // most voices below SAFE_LOAD
  int testedVoices = 0;
  float baseLoad = 0;     // mixers and output, no voices
  float lastLoad = 0;     // with testedVoices
  bool dropouts = false;
};
Result results[NUM_TYPES];
float delayLoad, reverbLoad;
bool i2sOk = false;

void connectVoice(int i, VoiceType type) {
  static const uint8_t notes[] = {48, 55, 60, 64, 67, 71, 72, 76};
  Voice &v = voices[i];
  float f = 440.0f * powf(2.0f, (notes[i % 8] - 69) / 12.0f);
  f *= 1.0f + 0.002f * (i / 8); // voices with the same note are detuned

  v.osc1.begin(0.5, f, WAVEFORM_BANDLIMIT_SAWTOOTH);
  v.osc2.begin(0.5, f * 1.006f, WAVEFORM_BANDLIMIT_SAWTOOTH);
  v.mixer.gain(0, 0.5);
  v.mixer.gain(1, 0.5);
  v.svf.frequency(1500);
  v.svf.resonance(1.4);
  v.ladder.frequency(1500);
  v.ladder.resonance(0.4);
  v.envelope.attack(20);
  v.envelope.sustain(0.7);

  if (type == SIMPLE) {
    v.c1.connect(v.osc1, 0, v.envelope, 0);
  } else {
    AudioStream &filter = (type == LADDER) ? (AudioStream &)v.ladder : (AudioStream &)v.svf;
    v.c1.connect(v.osc1, 0, v.mixer, 0);
    v.c2.connect(v.osc2, 0, v.mixer, 1);
    v.c3.connect(v.mixer, 0, filter, 0);
    v.c4.connect(filter, 0, v.envelope, 0);
  }
  v.out.connect(v.envelope, 0, groupMixer[i / 4], i % 4);
  v.envelope.noteOn(); // held, so the voice works all the time
}

void disconnectVoice(int i) {
  Voice &v = voices[i];
  v.out.disconnect();
  v.c4.disconnect();
  v.c3.disconnect();
  v.c2.disconnect();
  v.c1.disconnect();
}

// The highest load of one audio block. The average does not matter: one block
// that takes too long is already a click.
float measureLoad() {
  delay(60); // let the new voice start
  AudioProcessorUsageMaxReset();
  delay(200);
  return AudioProcessorUsageMax();
}

void testVoices(VoiceType type) {
  Result &r = results[type];
  Serial.printf("\nTesting %s\n", typeNames[type]);
  r.baseLoad = r.lastLoad = measureLoad();
  AudioOutputI2S::i2s.getUnderflow(); // forget dropouts from before
  for (int n = 1; n <= MAX_VOICES && r.lastLoad < STOP_LOAD; n++) {
    connectVoice(n - 1, type);
    r.lastLoad = measureLoad();
    r.testedVoices = n;
    if (r.lastLoad <= SAFE_LOAD) r.safeVoices = n;
    if (AudioOutputI2S::i2s.getUnderflow()) r.dropouts = true;
    digitalWrite(LED_BUILTIN, n % 2);
    if (n == 1 || n % 4 == 0) Serial.printf("%3d voices: %5.1f %%\n", n, r.lastLoad);
  }
  for (int i = 0; i < r.testedVoices; i++) disconnectVoice(i);
}

// Uses one voice as the input, so the effects do real work
void testEffects() {
  connectVoice(0, STANDARD);
  delay1.delay(0, 300);
  delayIn.connect(mainMixer, 0, delay1, 0);
  reverbIn.connect(mainMixer, 0, reverb, 0);
  delay(600);
  delay1.processorUsageMaxReset();
  reverb.processorUsageMaxReset();
  delay(500);
  delayLoad = delay1.processorUsageMax();
  reverbLoad = reverb.processorUsageMax();
  delayIn.disconnect();
  reverbIn.disconnect();
  disconnectVoice(0);
}

void printSummary() {
  Serial.printf("\n===== Result: %lu MHz, %d samples per block, I2S %s =====\n",
    (unsigned long)(F_CPU_ACTUAL / 1000000), AUDIO_BLOCK_SAMPLES, i2sOk ? "ok" : "FAILED");
  for (int t = 0; t < NUM_TYPES; t++) {
    const Result &r = results[t];
    Serial.printf("%s\n", typeNames[t]);
    Serial.printf("   %s %d voices below %.0f %% CPU, %.2f %% for each voice\n",
      r.safeVoices == MAX_VOICES ? "at least" : "up to", r.safeVoices, SAFE_LOAD, (r.lastLoad - r.baseLoad) / r.testedVoices);
    Serial.printf("   tested %d voices at %.1f %%, dropouts: %s\n",
      r.testedVoices, r.lastLoad, r.dropouts ? "YES" : "no");
  }
  Serial.printf("mixers and output %.2f %%, delay %.2f %%, stereo reverb %.2f %%\n",
    results[STANDARD].baseLoad, delayLoad, reverbLoad);
  Serial.printf("audio memory max %d blocks\n", AudioMemoryUsageMax());
  Serial.printf("now playing: %d standard voices, CPU max %.1f %%, dropouts: %s\n",
    results[STANDARD].safeVoices, AudioProcessorUsageMax(),
    AudioOutputI2S::i2s.getUnderflow() ? "YES" : "no");
}

void setup() {
  pinMode(LED_BUILTIN, OUTPUT);
  digitalWrite(LED_BUILTIN, HIGH);
  Serial.begin(115200);

  for (int i = 0; i < MAX_VOICES / 4; i++) {
    groupOut[i].connect(groupMixer[i], 0, sectionMixer[i / 4], i % 4);
    for (int ch = 0; ch < 4; ch++) groupMixer[i].gain(ch, 0.5);
  }
  for (int i = 0; i < MAX_VOICES / 16; i++) {
    sectionOut[i].connect(sectionMixer[i], 0, mainMixer, i);
    for (int ch = 0; ch < 4; ch++) sectionMixer[i].gain(ch, 0.5);
    mainMixer.gain(i, 0.25);
  }

  // begin() before AudioMemory(), so the default pins are never used
  i2sOk = i2s1.begin(PIN_BCLK, PIN_WS, PIN_DATA);
  AudioMemory(220);
  pinMode(PIN_MUTE, OUTPUT);
  digitalWrite(PIN_MUTE, HIGH);

  delay(3000); // time to open the Serial Monitor
  for (int t = 0; t < NUM_TYPES; t++) testVoices((VoiceType)t);
  testEffects();

  for (int i = 0; i < results[STANDARD].safeVoices; i++) connectVoice(i, STANDARD);
  delay(100);
  AudioProcessorUsageMaxReset();
  AudioOutputI2S::i2s.getUnderflow();
  delay(1000);
}

void loop() {
  printSummary();
  for (int i = 0; i < 10; i++) {
    digitalWrite(LED_BUILTIN, i % 2);
    delay(1000);
  }
}
