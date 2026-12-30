// The 16 sounds of the Roland TR-808, calculated and not sampled.
//
// Each sound follows the way the original circuit works:
//   bass drum, snare, toms, congas, rim shot, claves: a decaying resonator that
//     gets a kick, like the bridged-T filters of the original
//   hand clap, maracas, snare rattle: filtered noise
//   cymbal and hi-hats: the sum of six square waves, filtered
//   cowbell: two square waves, 540 and 800 Hz
//
// This file does not use Arduino or the audio library, so it also compiles on a
// computer. trigger() and set() only leave a note for render(). They may be
// called while an interrupt runs render().
#pragma once
#include <math.h>
#include <stdint.h>

class DrumMachine808 {
public:
  // The page and the MIDI controllers use the same order
  enum Voice : uint8_t {
    BASS_DRUM, SNARE, LOW_TOM, MID_TOM, HIGH_TOM, LOW_CONGA, MID_CONGA, HIGH_CONGA,
    RIM_SHOT, CLAVES, HAND_CLAP, MARACAS, COWBELL, CYMBAL, OPEN_HAT, CLOSED_HAT,
    NUM_VOICES
  };

  // Not every sound has every knob, see the table in WebTR808.ino.
  // DECAY of the snare is the knob "snappy".
  enum Knob : uint8_t { LEVEL, TUNE, DECAY, TONE, NUM_KNOBS };

  DrumMachine808();

  // velocity 0 to 1, 1 is an accent
  void trigger(Voice voice, float velocity) { pending[voice] = velocity; }

  // value 0 to 1, 0.5 is the middle position
  void set(Voice voice, Knob knob, float value) {
    knobs[voice][knob] = value;
    changed = true;
  }

  void setVolume(float value) { volume = value; }

  // Fills a buffer with 16 bit samples. count must be a multiple of CHUNK.
  void render(int16_t *out, int count);

  static const int CHUNK = 16; // pitch sweeps move in steps of this many samples

private:
  static constexpr float RATE = 44100.0f;

  // A sine wave that fades out. A new kick continues from the current position,
  // so repeated hits do not click.
  struct Resonator {
    float re = 0, im = 0, a = 0, b = 0;
    void tune(float hertz, float decaySeconds);
    void kick(float level) { re = level; }
    float next() {
      float x = re * a - im * b;
      im = re * b + im * a;
      re = x;
      return im;
    }
    bool silent() const { return re * re + im * im < 1e-8f; }
    void clear() { re = im = 0; }
  };

  // State variable filter, 12 dB per octave
  struct Filter {
    float g = 0, k = 1, a1 = 0, s1 = 0, s2 = 0;
    float low = 0, band = 0, high = 0;
    void tune(float hertz, float q);
    void run(float in) {
      high = (in - (k + g) * s1 - s2) * a1;
      band = g * high + s1;
      s1 = g * high + band;
      low = g * band + s2;
      s2 = g * band + low;
    }
  };

  // Falls from the start level to zero
  struct Envelope {
    float level = 0, factor = 0;
    void time(float seconds);
    float next() { return level *= factor; }
    bool silent() const { return level < 1e-4f; }
  };

  // Square wave without most of the aliasing
  struct Square {
    float phase = 0, step = 0;
    void tune(float hertz) { step = hertz / RATE; }
    float next();
  };

  struct Drum { // toms and congas
    Resonator body;
    Envelope bend, noise;
    float hertz, seconds, bendDepth, noiseLevel;
    float tunedHertz = 0, tunedSeconds = 0;
  };

  volatile float pending[NUM_VOICES];
  volatile float knobs[NUM_VOICES][NUM_KNOBS];
  volatile float volume = 0.8f;
  volatile bool changed = true;

  float gain[NUM_VOICES];
  bool active[NUM_VOICES];

  uint32_t noiseSeed = 1;
  float noise[CHUNK];
  float metal[CHUNK]; // the six square waves

  Resonator bassBody;
  Envelope bassSweep, bassClick;
  float bassHertz = 50, bassSeconds = 0.2f, bassClickLow = 0, bassClickCutoff = 0.1f;

  Resonator snareLow, snareHigh;
  Envelope snareNoise;
  Filter snareFilter;
  float snareMix = 0.5f, snareNoiseLevel = 0.5f;

  Drum drums[6];
  float darkNoise = 0;

  Resonator rimLow, rimHigh;
  Filter rimFilter;
  Resonator clavesBody;

  Envelope clapBurst, clapTail;
  Filter clapFilter;
  int clapCountdown = 0, clapBursts = 0;
  float clapLevel = 0;

  Envelope maracasFall;
  Filter maracasFilter;
  int maracasRise = 0;
  float maracasLevel = 0, maracasNow = 0;

  Square cowbellOsc[2];
  Envelope cowbellHit, cowbellRing;
  Filter cowbellFilter;

  Square metalOsc[6];
  Filter metalLow, metalHigh; // 3440 and 7100 Hz
  Envelope cymbalLow, cymbalHit, cymbalHigh;
  Filter cymbalFilter;
  float cymbalMix = 0.5f;
  Envelope openHat, closedHat;
  Filter openFilter, closedFilter;
  float openFactor = 0;

  void updateKnobs();
  void start(Voice voice, float level);
  void renderChunk(float *mix);
};
