Raspberry Pi Pico 2 (RP2350) port
=================================

This fork runs on the Raspberry Pi Pico 2 with the
[arduino-pico](https://github.com/earlephilhower/arduino-pico) core. The Pico
code is in `src/` and is based on
[pico-audio](https://github.com/ghostintranslation/pico-audio). The files in the
top folder are the original Teensy sources. Arduino ignores them because `src/`
exists, so use PaulStoffregen/Audio on a Teensy.

* Board: Pico 2 or another RP2350 board, ARM cores only. The RP2040 will not work.
* Default I2S pins: BCLK = GP20, LRCLK/WS = GP21, data = GP22. For other pins call
  `i2s1.begin(bclk, bclk + 1, data)` in `setup()`.
* Exports from the Audio System Design Tool (`gui/index.html`) compile unchanged if
  they only use supported objects. `AudioMemory()` starts the output.
* Supported: all synth, effect, filter, mixer and analyze objects except
  `AudioEffectDelayExternal`, plus `AudioPlayMemory`, `AudioPlayQueue` and
  `AudioOutputI2S`.
* Not supported yet: audio input, recording, SD and serial flash playback, codec
  control (SGTL5000 and others), and all other outputs.
* Start with `examples/Pico2/DesignToolSynth`, or `examples/Pico2/PimoroniAudioPack` for
  the Pimoroni Pico Audio Pack, which uses other pins. The other folders in `examples/` are
  the original Teensy examples.
* The design tool in `gui/index.html` is adapted to the Pico 2. Open it in a browser, it needs
  no server. It only offers supported objects. Teensy designs can be imported, objects the
  Pico 2 does not have are left out with a message. The help of the `i2s` object lists the
  pins. After porting another object, add its name to `gui/red/pico2.js`.
* `examples/Pico2/StepSequencerSynth` is a self-playing synthesizer with a 16 step sequencer.
  `examples/Pico2/VoiceBenchmark` measures how many voices fit on your board. Both use the
  pins of the Pico Audio Pack.
* `StepSequencerSynth` also plays notes from a MIDI keyboard on GP1 (Serial1) and follows its
  MIDI clock. MIDI needs an optocoupler. With a 6N138: MIDI pin 4 through 220 ohm to pin 2, MIDI
  pin 5 to pin 3, a 1N4148 across them (cathode to pin 2), pin 8 to 5 V (VBUS), pin 5 to GND,
  pin 7 through 10k to GND, pin 6 to GP1 with a 1k pull-up to 3.3 V. Never pull GP1 up to 5 V.
  A 6N137 is wired the same way, except that pin 7 (enable) goes to pin 8 and not to GND, and
  it needs 100 nF between pins 8 and 5, close to the chip. An H11L1 only needs 3.3 V, but has
  other pins.

Web MIDI sequencer: `examples/Pico2/WebMidiSequencer` makes the Pico a USB MIDI synthesizer, with a sequencer page
for Chrome. Upload the sketch, then open `web/sequencer.html` from its folder in Chrome. No
board options need to change, and the Serial Monitor keeps working. Pico Audio Pack pins.

TR-808: `examples/Pico2/WebTR808` makes the Pico a TR-808 drum machine. It calculates all 16
sounds, with the knobs of the original and some more. The step sequencer is the page
`web/tr808.html`, open it in Chrome. It also loads pattern files of the SID808 web sequencer.
Same pins and setup as the Web MIDI sequencer.

Teensy Audio Library
====================

16 bit, 44.1 kHz streaming audio library for Teensy 3.x and Teensy 4.x, featuring:

* Polyphonic Playback
* Recording
* Synthesis
* Analysis
* Effects
* Filtering
* Mixing
* Multiple Simultaneous Inputs & Outputs
* Flexible signal routing between library objects
* Automatic Streaming while your Arduino sketch runs

Main Audio Library Page
-----------------------

http://www.pjrc.com/teensy/td_libs_Audio.html


Audio System Design Tool
------------------------

Use this graphical tool to design your audio project.  Easily browse the library's many features, connect objects, export to Arduino code, and quickly access details for the functions each object provides for you to control it from your Arduino sketch!

http://www.pjrc.com/teensy/gui/index.html


Supported Hardware
------------------

[Audio Adaptor Board](http://www.pjrc.com/store/teensy3_audio.html) for 16 bit stereo input and output.

![Inputs](/gui/img/audioshield_inputs.jpg)      ![Outputs](/gui/img/audioshield_outputs.jpg)

Dual [Audio Adaptor Boards](http://www.pjrc.com/store/teensy3_audio.html) for quad channel 16 bit input and output.

![](/gui/img/audioshield_quad_out.jpg)

[Teensy 3.6](http://www.pjrc.com/store/teensy36.html), [Teensy 3.5](http://www.pjrc.com/store/teensy35.html), [Teensy 3.2](http://www.pjrc.com/store/teensy32.html), or [Teensy 3.1](http://www.pjrc.com/store/teensy31.html) 12 bit DAC Output (Mono)

![DAC Output](/gui/img/dacpin.jpg)

[Teensy 3.6](http://www.pjrc.com/store/teensy36.html), [Teensy 3.5](http://www.pjrc.com/store/teensy35.html), [Teensy 3.2](http://www.pjrc.com/store/teensy32.html), [Teensy 3.1](http://www.pjrc.com/store/teensy31.html) or [Teensy 3.0](http://www.pjrc.com/store/teensy3.html) ADC Input (Mono)

![ADC Input](/gui/img/adccircuit.png)

[Teensy 3.6](http://www.pjrc.com/store/teensy36.html), [Teensy 3.5](http://www.pjrc.com/store/teensy35.html), or [Teensy 3.2](http://www.pjrc.com/store/teensy32.html) ADC Input (Stereo)

![ADC Input](/gui/img/adccircuit2.png)

[Teensy 3.6](http://www.pjrc.com/store/teensy36.html) or [Teensy 3.5](http://www.pjrc.com/store/teensy35.html) 12 bit DAC Output (Stereo)

![DAC Output](/gui/img/dacpins.png)

[Teensy 3.6](http://www.pjrc.com/store/teensy36.html), [Teensy 3.5](http://www.pjrc.com/store/teensy35.html), [Teensy 3.2](http://www.pjrc.com/store/teensy32.html), [Teensy 3.1](http://www.pjrc.com/store/teensy31.html) or [Teensy 3.0](http://www.pjrc.com/store/teensy3.html) PWM Output (Mono)

![PWM Output](/gui/img/pwmdualcircuit.jpg)

USB Audio: Bi-Directional Stereo Streaming to a PC

![Inputs](/gui/img/usbtype_audio_in.png)      ![Outputs](/gui/img/usbtype_audio_out.png)






