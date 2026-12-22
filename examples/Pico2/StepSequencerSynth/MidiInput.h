// Reads MIDI messages from a serial port, one byte at a time.
//
// Handles running status (keyboards leave out repeated status bytes) and clock
// bytes in the middle of a message. System exclusive data is skipped, except
// MIDI Machine Control play and stop. They are reported as MIDI_START and
// MIDI_STOP, because some keyboards send them instead.
#pragma once
#include <stdint.h>

enum : uint8_t {
  MIDI_CLOCK = 0xF8, // 24 for each beat
  MIDI_START = 0xFA,
  MIDI_CONTINUE = 0xFB,
  MIDI_STOP = 0xFC,
};

struct MidiMessage {
  uint8_t type;    // 0x80 to 0xE0 without the channel, or one of the above
  uint8_t channel; // 0 to 15
  uint8_t data1, data2;
};

class MidiParser {
public:
  // Returns true when this byte completes a message
  bool parse(uint8_t b, MidiMessage &message) {
    if (b >= 0xF8) { // may come at any time, does not end the current message
      message = {b, 0, 0, 0};
      return b == MIDI_CLOCK || b == MIDI_START || b == MIDI_CONTINUE || b == MIDI_STOP;
    }
    if (b >= 0xF0) { // system message
      bool complete = (b == 0xF7 && status == 0xF0 && machineControl(message));
      status = b;
      count = 0;
      return complete;
    }
    if (b >= 0x80) {
      status = b;
      count = 0;
      return false;
    }
    if (status == 0xF0) { // system exclusive: keep the start, skip the rest
      if (count < sizeof(data)) data[count] = b;
      if (count < 255) count++;
      return false;
    }
    if (status == 0 || status > 0xF0) return false; // nothing that we use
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
  uint8_t data[4];

  // F0 7F device 06 command F7
  bool machineControl(MidiMessage &message) {
    if (count != 4 || data[0] != 0x7F || data[2] != 0x06) return false;
    if (data[3] == 1) message = {MIDI_STOP, 0, 0, 0};
    else if (data[3] == 2 || data[3] == 3) message = {MIDI_START, 0, 0, 0};
    else return false;
    return true;
  }
};
