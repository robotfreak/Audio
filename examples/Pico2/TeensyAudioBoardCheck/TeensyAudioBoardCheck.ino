// Fault finder for the Teensy Audio Adaptor Board (SGTL5000) on a Pico 2 or 2 W.
// Wiring as in the TeensyAudioBoard example.
//
// Repeats two phases:
//   LED on, 4 s:        noise from the open microphone input. It is made on the board,
//                       so it does not need the data wire (DIN).
//   LED blinking, 4 s:  440 Hz tone from the Pico, needs BCLK, LRCLK and DIN.
//
// The Serial Monitor shows the pin and chip checks once per round.
// The volume is high. Do not put headphones on before you know how loud it is.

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
  Serial.printf("  audio CPU max %.2f %%\n", AudioProcessorUsageMax());
}

void setup() {
  pinMode(LED_BUILTIN, OUTPUT);
  digitalWrite(LED_BUILTIN, HIGH);
  Serial.begin(115200);
  delay(1000);

  AudioMemory(10);
  while (!codec.enable()) {
    Serial.println("SGTL5000 does not answer, check SDA, SCL, MCLK, 3.3V and GND");
    for (int i = 0; i < 10; i++) {
      digitalWrite(LED_BUILTIN, i & 1);
      delay(50);
    }
  }
  codec.volume(0.8);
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
}
