#pragma GCC optimize ("O2") // Arduino uses -Os, that is slower
#include "DrumMachine808.h"

static const float TWO_PI_F = 6.28318531f;

// The knob position 0 to 1 becomes low to high, with the same ratio for each step
static float exponential(float x, float low, float high) {
  return low * powf(high / low, x);
}

// Half an octave down or up
static float tuning(float x) {
  return powf(2.0f, x - 0.5f);
}

// ---------------------------------------------------------------- Parts

void DrumMachine808::Resonator::tune(float hertz, float decaySeconds) {
  float w = TWO_PI_F * hertz / RATE;
  float r = expf(-1.0f / (decaySeconds * RATE));
  a = r * cosf(w);
  b = r * sinf(w);
}

void DrumMachine808::Filter::tune(float hertz, float q) {
  g = tanf(0.5f * TWO_PI_F * hertz / RATE);
  k = 1.0f / q;
  a1 = 1.0f / (1.0f + g * (g + k));
}

void DrumMachine808::Envelope::time(float seconds) {
  factor = expf(-1.0f / (seconds * RATE));
}

float DrumMachine808::Square::next() {
  phase += step;
  if (phase >= 1.0f) phase -= 1.0f;
  float x = phase < 0.5f ? 1.0f : -1.0f;
  // round the corners next to the two edges (PolyBLEP)
  float t = phase < 0.5f ? phase : phase - 0.5f; // since the last edge
  float corner = 0;
  if (t < step) {
    t = t / step - 1.0f;
    corner = -t * t;
  } else if (t > 0.5f - step) {
    t = (t - 0.5f) / step + 1.0f;
    corner = -t * t;
  }
  return x + (phase < 0.5f ? corner : -corner);
}

// ---------------------------------------------------------------- Setup

DrumMachine808::DrumMachine808() {
  for (int v = 0; v < NUM_VOICES; v++) {
    pending[v] = 0;
    active[v] = false;
    gain[v] = 0;
    for (int k = 0; k < NUM_KNOBS; k++) knobs[v][k] = 0.5f;
    knobs[v][LEVEL] = 0.8f;
  }

  // frequency, decay, pitch bend and room noise
  static const float table[6][4] = {
    { 90, 0.110f, 0.22f, 0.10f}, // toms
    {135, 0.080f, 0.20f, 0.09f},
    {185, 0.065f, 0.18f, 0.08f},
    {190, 0.080f, 0.04f, 0}, // congas
    {280, 0.045f, 0.04f, 0},
    {410, 0.036f, 0.04f, 0},
  };
  for (int i = 0; i < 6; i++) {
    Drum &d = drums[i];
    d.hertz = table[i][0];
    d.seconds = table[i][1];
    d.bendDepth = table[i][2];
    d.noiseLevel = table[i][3];
    d.bend.time(0.030f);
  }

  bassSweep.time(0.005f);
  bassClick.time(0.0008f);
  snareFilter.tune(2200, 0.8f);
  rimFilter.tune(500, 0.7f);
  clapBurst.time(0.0035f);
  clapFilter.tune(1050, 1.6f);
  maracasFilter.tune(6000, 0.8f);
  cowbellHit.time(0.010f);
  cowbellFilter.tune(900, 0.9f);

  static const float metalHertz[6] = {205.3f, 304.4f, 369.6f, 522.7f, 540.0f, 800.0f};
  for (int i = 0; i < 6; i++) metalOsc[i].tune(metalHertz[i]);
  metalLow.tune(3440, 2.5f);
  metalHigh.tune(7100, 2.0f);
  cymbalHit.time(0.030f);
  cymbalFilter.tune(7000, 0.8f);
  openFilter.tune(8000, 0.9f);
  closedFilter.tune(8000, 0.9f);
}

void DrumMachine808::updateKnobs() {
  // so that all sounds are about as loud as each other
  static const float loudness[NUM_VOICES] = {
    0.80f, 0.55f, 0.62f, 0.60f, 0.58f, 0.52f, 0.50f, 0.48f,
    0.50f, 0.38f, 1.20f, 0.42f, 0.45f, 1.10f, 0.95f, 0.95f};
  for (int v = 0; v < NUM_VOICES; v++) {
    gain[v] = 1.4f * loudness[v] * knobs[v][LEVEL] * knobs[v][LEVEL];
  }

  bassHertz = 52 * tuning(knobs[BASS_DRUM][TUNE]);
  bassSeconds = exponential(knobs[BASS_DRUM][DECAY], 0.05f, 0.9f);
  bassClickCutoff = 1 - expf(-TWO_PI_F * exponential(knobs[BASS_DRUM][TONE], 150, 8000) / RATE);

  float t = tuning(knobs[SNARE][TUNE]);
  snareLow.tune(238 * t, 0.045f);
  snareHigh.tune(476 * t, 0.028f);
  snareMix = knobs[SNARE][TONE];
  float snappy = knobs[SNARE][DECAY];
  snareNoiseLevel = 1.1f * snappy;
  snareNoise.time(exponential(snappy, 0.035f, 0.110f));

  for (int i = 0; i < 6; i++) {
    drums[i].tunedHertz = drums[i].hertz * tuning(knobs[LOW_TOM + i][TUNE]);
    drums[i].tunedSeconds = drums[i].seconds * exponential(knobs[LOW_TOM + i][DECAY], 0.4f, 2.5f);
    drums[i].noise.time(drums[i].tunedSeconds * 1.3f);
  }

  t = tuning(knobs[RIM_SHOT][TUNE]);
  rimLow.tune(455 * t, 0.006f);
  rimHigh.tune(1667 * t, 0.005f);
  clavesBody.tune(2500 * tuning(knobs[CLAVES][TUNE]), 0.012f);

  clapTail.time(exponential(knobs[HAND_CLAP][DECAY], 0.025f, 0.180f));
  maracasFall.time(exponential(knobs[MARACAS][DECAY], 0.003f, 0.030f));

  t = tuning(knobs[COWBELL][TUNE]);
  cowbellOsc[0].tune(540 * t);
  cowbellOsc[1].tune(800 * t);
  cowbellRing.time(exponential(knobs[COWBELL][DECAY], 0.040f, 0.300f));

  cymbalLow.time(exponential(knobs[CYMBAL][DECAY], 0.15f, 1.2f));
  cymbalHigh.time(exponential(knobs[CYMBAL][DECAY], 0.10f, 0.6f));
  cymbalMix = knobs[CYMBAL][TONE];

  closedHat.time(exponential(knobs[CLOSED_HAT][DECAY], 0.008f, 0.045f));
  Envelope open;
  open.time(exponential(knobs[OPEN_HAT][DECAY], 0.060f, 0.350f));
  // do not bring an open hi-hat back that the closed one just cut off
  if (openHat.factor == openFactor) openHat.factor = open.factor;
  openFactor = open.factor;
}

// ---------------------------------------------------------------- Hits

void DrumMachine808::start(Voice voice, float level) {
  active[voice] = true;
  switch (voice) {
    case BASS_DRUM:
      bassBody.kick(level);
      bassSweep.level = 1;
      bassClick.level = level;
      break;
    case SNARE:
      snareLow.kick(level);
      snareHigh.kick(level);
      snareNoise.level = level;
      break;
    case RIM_SHOT:
      rimLow.kick(level);
      rimHigh.kick(level);
      break;
    case CLAVES:
      clavesBody.kick(level);
      break;
    case HAND_CLAP: // three short bursts, then the room
      clapBurst.level = level;
      clapLevel = level;
      clapBursts = 3;
      clapCountdown = 441; // 10 ms
      clapTail.level = 0;
      break;
    case MARACAS:
      maracasLevel = level;
      maracasRise = 660; // 15 ms
      maracasFall.level = 0;
      break;
    case COWBELL:
      cowbellHit.level = cowbellRing.level = level;
      break;
    case CYMBAL:
      cymbalLow.level = cymbalHit.level = cymbalHigh.level = level;
      break;
    case OPEN_HAT:
      openHat.level = level;
      openHat.factor = openFactor;
      break;
    case CLOSED_HAT:
      closedHat.level = level;
      openHat.factor = 0.99f; // cuts off the open one, but without a click
      break;
    default: { // toms and congas
      Drum &d = drums[voice - LOW_TOM];
      d.body.kick(level);
      d.bend.level = 1;
      d.noise.level = level * d.noiseLevel;
    }
  }
}

// ---------------------------------------------------------------- Sound

// Overdriven like the transistor stages of the original, stays below 1
static inline float drive(float x) {
  return x / (1.0f + fabsf(x));
}

void DrumMachine808::renderChunk(float *mix) {
  const int N = CHUNK;
  for (int i = 0; i < N; i++) {
    noiseSeed = noiseSeed * 1664525u + 1013904223u;
    noise[i] = (int32_t)noiseSeed * (1.0f / 2147483648.0f);
  }

  if (active[BASS_DRUM]) {
    float g = gain[BASS_DRUM];
    bassBody.tune(bassHertz * (1 + 1.5f * bassSweep.level), bassSeconds);
    for (int i = 0; i < N; i++) {
      bassSweep.next();
      bassClickLow += bassClickCutoff * (bassClick.next() - bassClickLow);
      mix[i] += g * (bassBody.next() + 0.7f * bassClickLow);
    }
    if (bassBody.silent()) { active[BASS_DRUM] = false; bassBody.clear(); bassClickLow = 0; }
  }

  if (active[SNARE]) {
    float g = gain[SNARE];
    float low = 1.2f - 0.8f * snareMix, high = 0.3f + 0.8f * snareMix;
    for (int i = 0; i < N; i++) {
      snareFilter.run(noise[i]);
      mix[i] += g * (low * snareLow.next() + high * snareHigh.next()
        + snareNoiseLevel * snareNoise.next() * snareFilter.high);
    }
    if (snareNoise.silent() && snareLow.silent()) {
      active[SNARE] = false;
      snareLow.clear();
      snareHigh.clear();
    }
  }

  for (int v = LOW_TOM; v <= HIGH_CONGA; v++) {
    if (!active[v]) continue;
    Drum &d = drums[v - LOW_TOM];
    float g = gain[v];
    d.body.tune(d.tunedHertz * (1 + d.bendDepth * d.bend.level), d.tunedSeconds);
    float dark = darkNoise;
    for (int i = 0; i < N; i++) {
      d.bend.next();
      dark += 0.12f * (noise[i] - dark);
      mix[i] += g * (d.body.next() + d.noise.next() * dark);
    }
    darkNoise = dark;
    if (d.body.silent() && d.noise.silent()) { active[v] = false; d.body.clear(); }
  }

  if (active[RIM_SHOT]) {
    float g = gain[RIM_SHOT];
    for (int i = 0; i < N; i++) {
      rimFilter.run(drive(4 * (0.6f * rimLow.next() + rimHigh.next())));
      mix[i] += g * rimFilter.high;
    }
    if (rimLow.silent() && rimHigh.silent()) { active[RIM_SHOT] = false; rimLow.clear(); rimHigh.clear(); }
  }

  if (active[CLAVES]) {
    float g = gain[CLAVES];
    for (int i = 0; i < N; i++) mix[i] += g * clavesBody.next();
    if (clavesBody.silent()) { active[CLAVES] = false; clavesBody.clear(); }
  }

  if (active[HAND_CLAP]) {
    float g = gain[HAND_CLAP];
    for (int i = 0; i < N; i++) {
      if (clapBursts && --clapCountdown == 0) {
        clapBursts--;
        clapCountdown = 441;
        if (clapBursts) clapBurst.level = clapLevel;
        else { clapBurst.level = clapLevel; clapTail.level = 0.5f * clapLevel; }
      }
      clapFilter.run(noise[i]);
      mix[i] += g * (clapBurst.next() + clapTail.next()) * clapFilter.band;
    }
    if (!clapBursts && clapTail.silent()) active[HAND_CLAP] = false;
  }

  if (active[MARACAS]) {
    float g = gain[MARACAS];
    for (int i = 0; i < N; i++) {
      float e;
      if (maracasRise) {
        maracasNow += (maracasLevel - maracasNow) / maracasRise;
        maracasRise--;
        maracasFall.level = maracasNow;
        e = maracasNow;
      } else {
        e = maracasNow = maracasFall.next();
      }
      maracasFilter.run(noise[i]);
      mix[i] += g * e * maracasFilter.high;
    }
    if (!maracasRise && maracasFall.silent()) { active[MARACAS] = false; maracasNow = 0; }
  }

  if (active[COWBELL]) {
    float g = gain[COWBELL];
    for (int i = 0; i < N; i++) {
      cowbellFilter.run(cowbellOsc[0].next() + cowbellOsc[1].next());
      mix[i] += g * (0.6f * cowbellHit.next() + 0.4f * cowbellRing.next())
        * (cowbellFilter.band + 0.25f * cowbellFilter.high);
    }
    if (cowbellRing.silent()) active[COWBELL] = false;
  }

  if (active[CYMBAL] || active[OPEN_HAT] || active[CLOSED_HAT]) {
    float cymbal = active[CYMBAL] ? gain[CYMBAL] : 0;
    float open = active[OPEN_HAT] ? gain[OPEN_HAT] : 0;
    float closed = active[CLOSED_HAT] ? gain[CLOSED_HAT] : 0;
    for (int i = 0; i < N; i++) metal[i] = 0;
    for (Square &osc : metalOsc) {
      for (int i = 0; i < N; i++) metal[i] += osc.next();
    }
    float bright = 0.3f + 1.4f * cymbalMix, body = 1.3f - 0.9f * cymbalMix;
    for (int i = 0; i < N; i++) {
      float x = 0.3f * metal[i];
      metalHigh.run(x);
      float h = metalHigh.band;
      if (cymbal) {
        metalLow.run(x);
        cymbalFilter.run(h * (0.7f * cymbalHit.next() + 0.5f * cymbalHigh.next()));
        mix[i] += cymbal * (body * 0.35f * cymbalLow.next() * metalLow.band
          + bright * cymbalFilter.high);
      }
      if (open) {
        openFilter.run(h * openHat.next());
        mix[i] += open * openFilter.high;
      }
      if (closed) {
        closedFilter.run(h * closedHat.next());
        mix[i] += closed * closedFilter.high;
      }
    }
    if (cymbalLow.silent()) active[CYMBAL] = false;
    if (openHat.silent()) active[OPEN_HAT] = false;
    if (closedHat.silent()) active[CLOSED_HAT] = false;
  }
}

// Leaves quiet sounds alone and rounds off peaks, never above 1
static inline float softLimit(float x) {
  float a = fabsf(x);
  if (a <= 0.6f) return x;
  float over = (a - 0.6f) / 0.4f;
  a = 0.6f + 0.4f * over / (1.0f + over);
  return x < 0 ? -a : a;
}

void DrumMachine808::render(int16_t *out, int count) {
  if (changed) {
    changed = false;
    updateKnobs();
  }
  for (int v = 0; v < NUM_VOICES; v++) {
    float level = pending[v];
    if (level <= 0) continue;
    pending[v] = 0;
    start((Voice)v, level);
  }
  float master = volume;
  for (int done = 0; done < count; done += CHUNK) {
    float mix[CHUNK] = {};
    renderChunk(mix);
    for (float x : mix) *out++ = (int16_t)(32767.0f * softLimit(master * x));
  }
}
