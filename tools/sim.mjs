// SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception
// Drives build/web/simulator.wasm from Node: presses buttons and keys, turns knobs,
// advances time, loads a sample bank and saves the LCD as a PNG. Used by tests and screenshots.
import { readFileSync, writeFileSync } from 'node:fs';
import { deflateSync } from 'node:zlib';
import { join } from 'node:path';

export const BUTTONS = ['OCT_DOWN', 'OCT_UP', 'FX', 'SCL', 'ENV', 'LFO', 'EDIT', 'GLO', 'HOME', 'SAVE', 'ARP', 'SEQ', 'PLAY', 'REC'];
export const WHITE_KEYS = [0, 2, 4, 6, 7, 9, 11, 12, 14, 16, 18, 19, 21, 23, 24, 26];
const SAMPLE_OFFSET = 69632;

export class Sim {
	constructor(wasm = join(import.meta.dirname, '..', 'build', 'web', 'simulator.wasm')) {
		const instance = new WebAssembly.Instance(new WebAssembly.Module(readFileSync(wasm)), {});
		this.x = instance.exports;
		this.x._initialize();
		this.frames = this.x.sim_block_frames();
	}
	get memory() {
		return new Uint8Array(this.x.memory.buffer);
	}
	/** Clears storage (bit 0) and starts the instrument; bit 1 shows the startup logo. */
	boot(flags = 1) {
		this.x.sim_boot(flags);
		return this;
	}
	/** Advances the audio clock, which also runs the control and screen polls. */
	advance(ms) {
		const blocks = Math.ceil((ms * 44100) / 1000 / this.frames);
		let peak = 0;
		for (let i = 0; i < blocks; i++) {
			const out = new Float32Array(this.x.memory.buffer, this.x.sim_render(), this.frames * 2);
			for (const s of out) peak = Math.max(peak, Math.abs(s));
		}
		return peak;
	}
	button(name, down) {
		this.x.sim_control(0, BUTTONS.indexOf(name), down ? 1 : 0);
		return this;
	}
	tap(name, holdMs = 50) {
		this.button(name, true);
		this.advance(holdMs);
		this.button(name, false);
		this.advance(50);
		return this;
	}
	hold(name, ms = 900) {
		return this.tap(name, ms);
	}
	key(index, down) {
		this.x.sim_control(1, index, down ? 1 : 0);
		return this;
	}
	/** Plays a key and returns the loudest output sample while it sounds. */
	play(index, ms = 200) {
		this.key(index, true);
		const peak = this.advance(ms);
		this.key(index, false);
		this.advance(30);
		return peak;
	}
	turn(encoder, detents) {
		this.x.sim_control(2, encoder, detents);
		this.advance(40);
		return this;
	}
	/** Writes a sample bank (as made by tools/make-cat-bank.mjs) into the simulated Flash. */
	loadBank(bytes) {
		this.memory.set(bytes, this.x.sim_flash() + SAMPLE_OFFSET);
		const r = this.x.sim_sample_bank(bytes.length);
		if (r) throw new Error('The simulator rejected the sample bank');
		return this;
	}
	/** Encodes 32 kHz mono PCM with the instrument's own SEA5 encoder. */
	encode(pcm) {
		const at = this.x.sim_sample_alloc(pcm.length);
		if (!at) throw new Error('Sample too long');
		new Int16Array(this.x.memory.buffer, at, pcm.length).set(pcm);
		const out = this.x.sim_sample_encode();
		if (!out) throw new Error('Encoding failed');
		return this.memory.slice(out, out + this.x.sim_sample_bytes());
	}
	state() {
		return this.memory.slice(this.x.sim_state(), this.x.sim_state() + 225);
	}
	pixels() {
		return new Uint16Array(this.x.memory.buffer, this.x.sim_pixels(), 240 * 240).slice();
	}
	/** The LCD as text-free RGB565 → PNG, scaled up for easier viewing. */
	screenshot(path, scale = 2) {
		const src = this.pixels();
		const size = 240 * scale;
		const raw = Buffer.alloc((size * 3 + 1) * size);
		for (let y = 0; y < size; y++) {
			raw[y * (size * 3 + 1)] = 0;
			for (let x = 0; x < size; x++) {
				const p = src[Math.floor(y / scale) * 240 + Math.floor(x / scale)];
				const o = y * (size * 3 + 1) + 1 + x * 3;
				raw[o] = ((p >> 11) & 31) * 255 / 31;
				raw[o + 1] = ((p >> 5) & 63) * 255 / 63;
				raw[o + 2] = (p & 31) * 255 / 31;
			}
		}
		writeFileSync(path, png(size, size, raw));
	}
}

function png(width, height, raw) {
	const crcTable = Array.from({ length: 256 }, (_, n) => {
		let c = n;
		for (let k = 0; k < 8; k++) c = c & 1 ? 0xedb88320 ^ (c >>> 1) : c >>> 1;
		return c >>> 0;
	});
	const crc = (buf) => {
		let c = 0xffffffff;
		for (const b of buf) c = crcTable[(c ^ b) & 255] ^ (c >>> 8);
		return (c ^ 0xffffffff) >>> 0;
	};
	const chunk = (type, data) => {
		const len = Buffer.alloc(4);
		len.writeUInt32BE(data.length);
		const body = Buffer.concat([Buffer.from(type, 'ascii'), data]);
		const sum = Buffer.alloc(4);
		sum.writeUInt32BE(crc(body));
		return Buffer.concat([len, body, sum]);
	};
	const header = Buffer.alloc(13);
	header.writeUInt32BE(width, 0);
	header.writeUInt32BE(height, 4);
	header[8] = 8;
	header[9] = 2;
	return Buffer.concat([
		Buffer.from([137, 80, 78, 71, 13, 10, 26, 10]),
		chunk('IHDR', header),
		chunk('IDAT', deflateSync(raw)),
		chunk('IEND', Buffer.alloc(0))
	]);
}
