/* public domain
 * vim: set ts=4:
 */

// The objects that exist in src/ and run on the Pico 2 (RP2350). The tool offers
// only these. The definitions and help texts of the other Teensy objects stay in
// index.html, so after porting an object, adding its name here is enough.
RED.pico2 = (function() {
	var supported = [
		"AudioOutputI2S",

		"AudioAmplifier",
		"AudioMixer4",

		"AudioPlayMemory",
		"AudioPlayQueue",

		"AudioSynthWavetable",
		"AudioSynthSimpleDrum",
		"AudioSynthKarplusStrong",
		"AudioSynthWaveformSine",
		"AudioSynthWaveformSineHires",
		"AudioSynthWaveformSineModulated",
		"AudioSynthWaveform",
		"AudioSynthWaveformModulated",
		"AudioSynthWaveformPWM",
		"AudioSynthToneSweep",
		"AudioSynthWaveformDc",
		"AudioSynthNoiseWhite",
		"AudioSynthNoisePink",

		"AudioEffectFade",
		"AudioEffectChorus",
		"AudioEffectFlange",
		"AudioEffectReverb",
		"AudioEffectFreeverb",
		"AudioEffectFreeverbStereo",
		"AudioEffectEnvelope",
		"AudioEffectMultiply",
		"AudioEffectRectifier",
		"AudioEffectDelay",
		"AudioEffectBitcrusher",
		"AudioEffectMidSide",
		"AudioEffectWaveshaper",
		"AudioEffectGranular",
		"AudioEffectDigitalCombine",
		"AudioEffectWaveFolder",

		"AudioFilterBiquad",
		"AudioFilterFIR",
		"AudioFilterStateVariable",
		"AudioFilterLadder",

		"AudioAnalyzePeak",
		"AudioAnalyzeRMS",
		"AudioAnalyzeFFT256",
		"AudioAnalyzeFFT1024",
		"AudioAnalyzeToneDetect",
		"AudioAnalyzeNoteFrequency",
		"AudioAnalyzePrint"
	];
	// Teensy objects that index.html describes but the Pico 2 port does not have
	var unsupported = [];

	function isSupported(type) {
		return supported.indexOf(type) != -1;
	}

	function escapeHtml(text) {
		return $("<div/>").text(text).html();
	}

	// tells the user which objects an import or a saved design has lost
	function notifySkipped(types) {
		var msg = "<strong>Not available on the Pico 2, left out:</strong><ul>";
		types.forEach(function(type) { msg += "<li>" + escapeHtml(type) + "</li>"; });
		msg += "</ul>";
		if (types.some(function(type) { return /^AudioOutput/.test(type); })) {
			msg += "Use AudioOutputI2S for the sound output.";
		}
		RED.notify(msg, "warning", false, 15000);
	}

	return {
		isSupported: isSupported,
		unsupported: unsupported,
		notifySkipped: notifySkipped
	};
})();
