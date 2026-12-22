// Minimal test without pico-audio: 440 Hz on the Pimoroni Pico Audio Pack.
#include <I2S.h>
I2S i2s(OUTPUT);
int16_t table[256];
uint32_t phase = 0;
uint32_t last = 0;
bool led = true;

void setup() {
  pinMode(LED_BUILTIN, OUTPUT);
  digitalWrite(LED_BUILTIN, HIGH); // first thing: shows that the program runs
  delay(1000);
  for (int i = 0; i < 256; i++) table[i] = 8000 * sinf(i * 2 * PI / 256);
  pinMode(22, OUTPUT);
  digitalWrite(22, HIGH); // mute off
  i2s.setBCLK(10); // LRCLK = 11
  i2s.setDATA(9);
  i2s.setBitsPerSample(32);
  if (!i2s.begin(44100)) while (true) delay(1000); // LED stays on
}

void loop() {
  int32_t s = (int32_t)table[phase >> 24] << 16;
  phase += 42852281; // 440 / 44100 * 2^32
  i2s.write32(s, s);
  if (millis() - last > 250) {
    last = millis();
    led = !led;
    digitalWrite(LED_BUILTIN, led);
  }
}
