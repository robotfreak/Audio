// Reads MIDI messages from a serial port, one byte at a time.
//
// Handles running status (keyboards leave out repeated status bytes) and clock
// bytes in the middle of a message. System exclusive data is skipped.
#pragma once
#include <stdint.h>

struct MidiMessage {
  uint8_t type;    // 0x80 to 0xE0, without the channel
  uint8_t channel; // 0 to 15
  uint8_t data1, data2;
};

class MidiParser {
public:
  // Returns true when this byte completes a message
  bool parse(uint8_t b, MidiMessage &message) {
    if (b >= 0xF8) return false; // clock, start, stop: may come at any time
    if (b >= 0xF0) {             // system message: skip its data bytes too
      status = 0;
      return false;
    }
    if (b >= 0x80) {
      status = b;
      count = 0;
      return false;
    }
    if (status == 0) return false; // data without a status byte
    data[count++] = b;
    uint8_t type = status & 0xF0;
    uint8_t length = (type == 0xC0 || type == 0xD0) ? 1 : 2;
    if (count < length) return false;
    count = 0;
    message = {type, (uint8_t)(status & 0x0F), data[0], length == 2 ? data[1] : (uint8_t)0};
    return true;
  }

private:
  uint8_t status = 0;
  uint8_t count = 0;
  uint8_t data[2];
};
