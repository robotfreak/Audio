/* public domain
 * vim: set ts=4:
 */

RED.storage = (function() {
	// The Teensy tool uses "audio_library_guitool". A name of its own keeps this tool
	// from overwriting a Teensy design when both run from the same place.
	var KEY = "audio_library_guitool_pico2";
	var TEENSY_KEY = "audio_library_guitool";

	function update() {
		// TOOD: use setTimeout to limit the rate of changes?
		if (localStorage) {
			var nns = RED.nodes.createCompleteNodeSet();
			localStorage.setItem(KEY, JSON.stringify(nns));
			//console.log("localStorage write");
		}
	}
	function load() {
		if (localStorage) {
			var data = localStorage.getItem(KEY) || localStorage.getItem(TEENSY_KEY);
			//console.log("localStorage read: " + data);
			if (data) RED.nodes.import(data, false);
		}
	}
	function clear() {
		// TOOD: use setTimeout to limit the rate of changes?
		if (localStorage) {
			localStorage.removeItem(KEY);
			//console.log("localStorage write");
		}
	}
	return {
		update: update,
		load: load,
		clear: clear
	}
})();
