// SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception
// End-to-end checks of the Boom-y page in the browser simulator, with screenshots in build/shots/.
// Usage: tools/build-simulator.sh && node tools/boomy-test.mjs
import { mkdirSync, readFileSync } from 'node:fs';
import { join } from 'node:path';
import assert from 'node:assert/strict';
import { BUTTONS, Sim, WHITE_KEYS } from './sim.mjs';

const root = join(import.meta.dirname, '..');
const shots = join(root, 'build', 'shots');
mkdirSync(shots, { recursive: true });
const bank = new Uint8Array(readFileSync(join(root, 'assets', 'boomy-cats.bank')));
const SAMPLER = 5, TRACK = 7;

function cats(sim) {
	const s = sim.state(), at = 8 + TRACK * 20;
	const steps = new DataView(s.buffer, s.byteOffset + at + 12, 8).getBigUint64(0, true);
	return { type: s[at], volume: s[at + 2], playing: !!s[at + 6], steps, length: s[209 + TRACK], tempo: s[at + 10] | (s[at + 11] << 8) };
}
const knobs = (sim) => {
	const at = sim.x.sim_knobs(), m = sim.memory;
	const read = (o) => String.fromCharCode(...m.slice(at + o, at + o + 16)).replace(/\0.*$/s, '');
	return [0, 1, 2, 3].map((c) => `${read(c * 32)}=${read(c * 32 + 16)}`);
};
let passed = 0;
function check(name, fn) {
	fn();
	passed++;
	console.log(`ok - ${name}`);
}

const sim = new Sim().boot(1).loadBank(bank);
sim.advance(600);
sim.screenshot(join(shots, '1-ready.png'));

check('starts on a new cat song with the sampler on track 8', () => {
	const c = cats(sim);
	assert.equal(c.type, SAMPLER);
	assert.equal(c.tempo, 100);
	assert.equal(c.length, 32);
	assert.equal(c.steps, 0n);
	assert.deepEqual(knobs(sim), ['Pitch=0', 'Speed=100', 'Bars=2', 'Vol=100']);
});

check('every key makes a sound', () => {
	for (let key = 0; key < 27; key++) assert.ok(sim.play(key, 120) > 0.01, `key ${key} is silent`);
});

check('a held key lights its cat', () => {
	sim.key(WHITE_KEYS[4], true);
	sim.advance(80);
	sim.screenshot(join(shots, '2-key-held.png'));
	sim.key(WHITE_KEYS[4], false);
	sim.advance(400);
});

check('every key and the buttons Boom-y uses stay lit; the rest are dark', () => {
	const lit = [...sim.state().slice(168, 168 + BUTTONS.length)].map((on, i) => (on ? BUTTONS[i] : '')).filter(Boolean);
	assert.deepEqual(lit.sort(), ['GLO', 'HOME', 'PLAY', 'REC', 'SAVE']);
	assert.ok(sim.state().slice(168 + BUTTONS.length, 168 + BUTTONS.length + 27).every((on) => on), 'every key is lit');
});

check('the pitch, speed, loop and volume knobs work and stay in range', () => {
	sim.turn(2, 3);
	sim.turn(3, 10);
	sim.turn(4, 1);
	sim.turn(5, -20);
	assert.deepEqual(knobs(sim), ['Pitch=+3', 'Speed=110', 'Bars=4', 'Vol=80']);
	sim.turn(2, 40);
	sim.turn(3, 100);
	assert.deepEqual(knobs(sim).slice(0, 2), ['Pitch=+12', 'Speed=180']);
	sim.turn(2, -40);
	sim.turn(3, -100);
	sim.turn(3, -100);
	assert.deepEqual(knobs(sim).slice(0, 2), ['Pitch=-12', 'Speed=60']);
	sim.turn(2, 12);
	sim.turn(3, 40);
	sim.turn(4, -1);
	sim.turn(5, 20);
	assert.deepEqual(knobs(sim), ['Pitch=0', 'Speed=100', 'Bars=2', 'Vol=100']);
});

check('REC counts in, records cats into the loop, and REC stops recording', () => {
	sim.tap('REC');
	sim.advance(300);
	assert.ok(cats(sim).playing, 'REC should start the loop');
	sim.screenshot(join(shots, '3-count-in.png'));
	sim.advance(2400 - 300); // One bar at 100 BPM.
	sim.screenshot(join(shots, '4-recording.png'));
	for (const key of [0, 2, 4, 6]) {
		sim.play(WHITE_KEYS[key], 150);
		sim.advance(400);
	}
	sim.tap('REC');
	sim.advance(200);
	assert.ok(cats(sim).steps > 0n, 'the take should be in the loop');
	assert.ok(cats(sim).playing);
	sim.screenshot(join(shots, '5-playing.png'));
});

check('holding REC undoes the take; holding again brings it back', () => {
	const before = cats(sim).steps;
	sim.hold('REC');
	assert.equal(cats(sim).steps, 0n);
	sim.screenshot(join(shots, '6-undone.png'));
	sim.hold('REC');
	assert.equal(cats(sim).steps, before);
});

check('holding PLAY erases the loop; PLAY stops and starts', () => {
	sim.hold('PLAY');
	assert.equal(cats(sim).steps, 0n);
	sim.hold('REC'); // Undo the erase.
	assert.ok(cats(sim).steps > 0n);
	if (cats(sim).playing) sim.tap('PLAY');
	assert.ok(!cats(sim).playing);
	sim.tap('PLAY');
	assert.ok(cats(sim).playing);
	sim.tap('PLAY');
	assert.ok(!cats(sim).playing);
});

check('GLO pages through help and HOME closes it', () => {
	for (let page = 1; page <= 5; page++) {
		sim.tap('GLO');
		sim.advance(100);
		sim.screenshot(join(shots, `7-help-${page}.png`));
	}
	sim.tap('GLO');
	sim.tap('GLO');
	sim.tap('HOME');
	sim.advance(100);
	assert.deepEqual(knobs(sim)[0], 'Pitch=0');
});

check('SAVE keeps the song through a restart', () => {
	const before = cats(sim).steps;
	sim.tap('SAVE');
	sim.advance(2500);
	sim.screenshot(join(shots, '8-saved.png'));
	sim.boot(0);
	sim.advance(600);
	assert.equal(cats(sim).steps, before);
	assert.equal(cats(sim).type, SAMPLER);
});

check('HOME opens the full synth, and HOME there comes back', () => {
	sim.tap('HOME');
	sim.advance(200);
	sim.screenshot(join(shots, '9-full-synth.png'));
	assert.equal(knobs(sim)[0].split('=')[0], 'LEVEL');
	sim.play(WHITE_KEYS[0]); // The stock keyboard still plays.
	sim.tap('HOME');
	sim.advance(200);
	assert.equal(knobs(sim)[0].split('=')[0], 'Pitch');
	assert.ok(cats(sim).steps > 0n, 'the cat song should still be there');
});

check('HOME, HOME gets back to the cats from a deeper synth page', () => {
	sim.tap('HOME');
	sim.advance(200);
	sim.tap('FX');
	sim.advance(200);
	assert.notEqual(knobs(sim)[0].split('=')[0], 'Pitch');
	sim.tap('HOME'); // Back to the synth's home page, as in the stock firmware.
	sim.advance(200);
	assert.equal(knobs(sim)[0].split('=')[0], 'LEVEL');
	sim.tap('HOME');
	sim.advance(200);
	assert.equal(knobs(sim)[0].split('=')[0], 'Pitch');
});

check('holding HOME on the synth home page opens presets and stays in the synth', () => {
	sim.tap('HOME');
	sim.advance(200);
	sim.hold('HOME', 1200);
	sim.advance(200);
	sim.screenshot(join(shots, '9-presets.png'));
	assert.notEqual(knobs(sim)[0].split('=')[0], 'Pitch');
	sim.tap('HOME'); // Presets → synth home.
	sim.advance(200);
	sim.tap('HOME'); // Synth home → cats.
	sim.advance(200);
	assert.equal(knobs(sim)[0].split('=')[0], 'Pitch');
});

check('a non-cat project is swapped for the saved cat song on the way back', () => {
	sim.tap('HOME');
	sim.x.sim_preset(0); // A stock factory preset.
	sim.advance(300);
	assert.notEqual(cats(sim).type, SAMPLER);
	sim.tap('HOME');
	sim.advance(300);
	assert.equal(cats(sim).type, SAMPLER);
	assert.ok(cats(sim).steps > 0n);
});

check('the startup logo', () => {
	sim.boot(2);
	sim.advance(700);
	sim.screenshot(join(shots, '0-startup.png'));
});

console.log(`${passed} checks passed; screenshots in build/shots/`);
