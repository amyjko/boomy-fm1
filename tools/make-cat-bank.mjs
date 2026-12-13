// SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception
// Builds assets/boomy-cats.bank: Boom-y's eight cat sounds as an FM1 sample bank, in the same
// format sdk/Samples.js writes (512-byte header, eight SEA5 slots at 32 kHz, CRC-32).
// Usage: node tools/make-cat-bank.mjs   (macOS: decodes with afconvert; needs build/web/simulator.wasm
// for the instrument's own SEA5 encoder, from tools/build-simulator.sh)
import { execFileSync } from 'node:child_process';
import { mkdtempSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import { crc32 } from 'node:zlib';
import { Sim } from './sim.mjs';
import { CATS } from './cats.mjs';

const root = join(import.meta.dirname, '..');
const RATE = 32000, HEADER = 512, SLOTS = 8, DISK_SLOTS = 16, CHUNK_FRAMES = 320, CHUNK_BYTES = 228;
const CAPACITY = 446464;

function readWav(path) {
	const buffer = readFileSync(path);
	for (let at = 12; at < buffer.length; ) {
		const id = buffer.toString('ascii', at, at + 4);
		const size = buffer.readUInt32LE(at + 4);
		if (id === 'data') return new Int16Array(buffer.buffer.slice(buffer.byteOffset + at + 8, buffer.byteOffset + at + 8 + size));
		at += 8 + size + (size % 2);
	}
	throw new Error(`No audio in ${path}`);
}

const sim = new Sim();
const temp = mkdtempSync(join(tmpdir(), 'cats-'));
const entries = CATS.map((cat) => {
	const wav = join(temp, `${cat.id}.wav`);
	execFileSync('afconvert', ['-f', 'WAVE', '-d', `LEI16@${RATE}`, '-c', '1', join(root, 'assets', 'cats', `${cat.id}.m4a`), wav]);
	const pcm = readWav(wav);
	const data = sim.encode(pcm);
	if (data.length !== Math.ceil(pcm.length / CHUNK_FRAMES) * CHUNK_BYTES) throw new Error(`Unexpected SEA5 size for ${cat.id}`);
	console.log(`${cat.name.padEnd(11)} ${(pcm.length / RATE).toFixed(2)} s  ${(data.length / 1024).toFixed(1)} KiB`);
	return { name: cat.name, frames: pcm.length, data };
});
rmSync(temp, { recursive: true, force: true });

const size = HEADER + entries.reduce((n, e) => n + e.data.length, 0);
if (size > CAPACITY) throw new Error(`The cats need ${size} bytes; the bank holds ${CAPACITY}`);
const bank = new Uint8Array(size);
const view = new DataView(bank.buffer);
view.setUint32(0, 0x53314d46, true); // "FM1S"
view.setUint32(4, 1, true);
view.setUint32(8, size, true);
view.setUint32(20, RATE, true);
let offset = HEADER;
entries.forEach((e, i) => {
	const at = 32 + i * 28;
	view.setUint32(at, offset, true);
	view.setUint32(at + 4, e.frames, true);
	view.setUint32(at + 8, e.data.length, true);
	bank.set(Buffer.from(e.name.slice(0, 15), 'ascii'), at + 12);
	bank.set(e.data, offset);
	offset += e.data.length;
});
for (let i = SLOTS; i < DISK_SLOTS; i++) view.setUint32(32 + i * 28, offset, true);
// CRC covers the header with the CRC and commit words (bytes 12–19) as zeros, then everything after.
let crc = crc32(bank.subarray(0, 12));
crc = crc32(new Uint8Array(8), crc);
crc = crc32(bank.subarray(20), crc);
view.setUint32(12, crc, true);

// Check it the way the instrument does before writing it out.
sim.boot(1).loadBank(bank);
writeFileSync(join(root, 'assets', 'boomy-cats.bank'), bank);
console.log(`Wrote assets/boomy-cats.bank: ${size} bytes, ${(((CAPACITY - size) / CHUNK_BYTES) * CHUNK_FRAMES / RATE).toFixed(1)} s free`);
