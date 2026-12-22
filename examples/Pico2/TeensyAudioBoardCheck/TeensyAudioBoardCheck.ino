// Fault finder for the Teensy Audio Adaptor Board (SGTL5000) on a Pico 2 or 2 W.
// Wiring as in the TeensyAudioBoard example.
//
// First tests the I2C connection. If it is not perfect, the LED flickers and only
// this test repeats. Otherwise it repeats three phases:
//   LED on, 4 s:        noise from the open microphone input. It is made on the board,
//                       so it does not need the data wire (DIN).
//   LED blinking, 4 s:  440 Hz tone from the Pico, needs BCLK, LRCLK and DIN.
//   LED off, 4 s:       silence from the Pico. A tone here does not come from the sketch.
// If the LED flickers very fast, the audio updates have stopped or the board does
// not answer on I2C. The Serial Monitor tells which.
//
// The Serial Monitor shows the pin and chip checks once per round.
// Do not put headphones on before you know how loud it is.

#include <Audio.h>
#include <Wire.h>

class CheckedSGTL5000 : public AudioControlSGTL5000 {
public:
  unsigned int get(unsigned int reg) { return read(reg); }
  bool set(unsigned int reg, unsigned int val) { return write(reg, val); }
};

AudioSynthWaveformSine sine1;
AudioOutputI2S i2s1;
AudioConnection patchCord1(sine1, 0, i2s1, 0);
AudioConnection patchCord2(sine1, 0, i2s1, 1);
CheckedSGTL5000 codec;

// Counts audio updates, to see that they keep running and did not only start once.
class UpdateCounter : public AudioStream {
public:
  UpdateCounter() : AudioStream(0, NULL) { active = true; }
  void update() { count = count + 1; }
  volatile uint32_t count = 0;
};
UpdateCounter counter;

const unsigned int SSS_CTRL = 0x000A;

// Counts level changes on a pin for 20 ms. This reads the Pico's own pad, so it
// finds a missing signal or a short, but not a broken wire.
void checkPin(const char *name, int pin) {
  uint32_t changes = 0;
  bool last = gpio_get(pin);
  uint32_t start = micros();
  while (micros() - start < 20000) {
    bool now = gpio_get(pin);
    if (now != last) changes++;
    last = now;
  }
  Serial.printf("  %-6s GP%-2d %s\n", name, pin, changes > 100 ? "ok" : "NO SIGNAL");
}

void checkReg(const char *name, unsigned int reg, unsigned int expected) {
  unsigned int value = codec.get(reg);
  Serial.printf("  %-14s %04X %s\n", name, value, value == expected ? "ok" : "WRONG");
}

void flicker(const char *message) {
  Serial.println(message);
  for (int i = 0; i < 20; i++) {
    digitalWrite(LED_BUILTIN, i & 1);
    delay(50);
  }
}

void report() {
  Serial.println("\n--- Teensy Audio Board check ---");
  checkPin("MCLK", 15);
  checkPin("BCLK", 20);
  checkPin("LRCLK", 21);
  checkPin("DIN", 22);
  Serial.printf("  chip ID %04X (expected A0xx)\n", codec.get(0x0000));
  checkReg("DIG_POWER", 0x0002, 0x0073);
  checkReg("CLK_CTRL", 0x0004, 0x0004);
  checkReg("I2S_CTRL", 0x0006, 0x0030);
  checkReg("SSS_CTRL", SSS_CTRL, 0x0010);
  checkReg("DAC_VOL", 0x0010, 0x3C3C);
  checkReg("ANA_POWER", 0x0030, 0x40FF);
  Serial.printf("  ANA_CTRL %04X, HP volume %04X\n", codec.get(0x0024), codec.get(0x0022));
  unsigned int status = codec.get(0x0036);
  Serial.printf("  headphone short circuit: %s\n", (status & 0x0300) ? "YES, use line out" : "no");
  uint32_t before = counter.count;
  delay(100);
  Serial.printf("  audio updates in 100 ms: %lu (expected 34)\n", (unsigned long)(counter.count - before));
  Serial.printf("  I2S underflow: %s\n", i2s1.i2s.getOverUnderflow() ? "yes" : "no");
  Serial.printf("  audio CPU max %.2f %%\n", AudioProcessorUsageMax());
}

// The board pulls SDA and SCL up to 3.3 V, much stronger than the Pico pulls down.
// Low means that the wire is open or the board has no power.
void checkPullup(const char *name, int pin) {
  gpio_init(pin);
  gpio_set_dir(pin, GPIO_OUT);
  gpio_put(pin, 0);
  delayMicroseconds(20);
  gpio_set_dir(pin, GPIO_IN);
  gpio_disable_pulls(pin);
  gpio_pull_down(pin);
  delayMicroseconds(200);
  Serial.printf("  %-3s GP%d: %s\n", name, pin, gpio_get(pin) ? "connected" : "NOT CONNECTED or no 3.3V");
  gpio_disable_pulls(pin);
}

int goodReads(void) {
  int good = 0;
  for (int i = 0; i < 200; i++) {
    if ((codec.get(0x0000) & 0xFF00) == 0xA000) good++;
  }
  return good;
}

// The chip only answers on I2C while it gets MCLK.
bool checkI2C(void) {
  Serial.println("\n--- I2C check, good reads out of 200 ---");
  const gpio_drive_strength strength[] = {GPIO_DRIVE_STRENGTH_2MA, GPIO_DRIVE_STRENGTH_4MA,
    GPIO_DRIVE_STRENGTH_8MA, GPIO_DRIVE_STRENGTH_12MA};
  const int mA[] = {2, 4, 8, 12};
  int normal = 0;
  for (int i = 0; i < 4; i++) {
    gpio_set_drive_strength(15, strength[i]);
    delay(5);
    int good = goodReads();
    if (mA[i] == 4) normal = good;
    Serial.printf("  MCLK with %2d mA: %d\n", mA[i], good);
  }
  gpio_set_drive_strength(15, GPIO_DRIVE_STRENGTH_4MA);

  gpio_function_t function = gpio_get_function(15);
  gpio_init(15); // input, stops the clock at the pin
  delay(5);
  Serial.printf("  MCLK off:        %d (should be much lower)\n", goodReads());
  gpio_set_function(15, function);
  delay(5);
  return normal == 200;
}

void setup() {
  pinMode(LED_BUILTIN, OUTPUT);
  digitalWrite(LED_BUILTIN, HIGH);
  Serial.begin(115200);
  delay(1000);

  while (!Serial && millis() < 10000) delay(10); // time to open the Serial Monitor
  AudioMemory(10);
  while (true) {
    Serial.println("\n--- Teensy Audio Board check v3 ---");
    Wire.end();
    checkPullup("SDA", 4);
    checkPullup("SCL", 5);
    checkPin("MCLK", 15);
    Wire.begin();
    if (checkI2C() && codec.enable()) break;
    flicker("I2C is not reliable, check SDA, SCL, MCLK, 3.3V and GND");
    delay(2000);
  }
  Serial.println("I2C ok");
  codec.volume(0.6);
  codec.inputSelect(AUDIO_INPUT_MIC);
  codec.micGain(63);
  sine1.frequency(440);
}

void loop() {
  // Phase 1: ADC (microphone input) directly to the DAC
  sine1.amplitude(0);
  codec.set(SSS_CTRL, 0x0000);
  digitalWrite(LED_BUILTIN, HIGH);
  delay(4000);

  // Phase 2: I2S from the Pico to the DAC
  codec.set(SSS_CTRL, 0x0010);
  sine1.amplitude(0.5);
  for (int i = 0; i < 16; i++) {
    digitalWrite(LED_BUILTIN, i & 1);
    delay(250);
    if (i == 4) report();
  }

  // Phase 3: digital silence from the Pico
  sine1.amplitude(0);
  digitalWrite(LED_BUILTIN, LOW);
  uint32_t before = counter.count;
  delay(4000);
  if (counter.count - before < 1000) flicker("Audio updates have stopped");
}
