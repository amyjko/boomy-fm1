// SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception
// The eight cats in the sample bank, in pad order (one per key, left to right).
// To swap a cat: change this list and app/boomy_cats.h together, then run tools/make-cat-bank.mjs.
// The other recordings in assets/cats/ are bothered, lonely, pleading and sensitive.
export const CATS = [
	{ id: 'begging', name: 'Begging' },
	{ id: 'hungry', name: 'Hungry' },
	{ id: 'wishful', name: 'Wishful' },
	{ id: 'irritated', name: 'Irritated' },
	{ id: 'protesting', name: 'Protesting' },
	{ id: 'scared', name: 'Scared' },
	{ id: 'comforted', name: 'Comforted' },
	{ id: 'purr', name: 'Purr' }
];
