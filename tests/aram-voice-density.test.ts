import { expect, test } from 'vitest';
import { voiceActivityColor, voiceActivityPalette, voiceColors } from '../src/aram/palettes';
import { reduceRow, createReducedRow } from '../src/aram/metrics';
import { composeBand, ReducedRowCache } from '../src/aram/waterfallRenderer';
import { MemoryHistory } from '../src/aram/history';
import { makeSnapshot } from './helpers/snapshots';
import type { HistoryRecord } from '../src/aram/history';
import { mergeVoiceTraces, voiceMaskAt } from '../src/aram/voiceTrace';

test('density counts changed bytes rather than magnitude or changed bits', () => {
  const previous = { payload: Uint8Array.of(0, 1, 2, 3) } as HistoryRecord;
  const current = { payload: Uint8Array.of(255, 1, 3, 3) } as HistoryRecord;
  const row = createReducedRow('density', 2);
  reduceRow(current, previous, 'density', { start: 0, span: 4 }, 2, row);
  expect(Array.from(row.values)).toEqual([.5, .5]);
  reduceRow(current, null, 'density', { start: 0, span: 4 }, 2, row);
  expect(row.valid).toBe(false);
});

test('a waterfall band counts changes that return to the original byte', () => {
  const history = new MemoryHistory(4); history.reset(1);
  history.accept(makeSnapshot(1, { frame: 0 }), 0);
  history.accept(makeSnapshot(2, { frame: 50, ram: ram => { ram[0] = 128; } }), 0);
  history.accept(makeSnapshot(3, { frame: 100 }), 0);
  const options = { mode: 'density' as const, window: { start: 0, span: 2 }, columns: 1, framesPerBand: 100 };
  expect(composeBand(history, new ReducedRowCache(), options, 0).row.values[0]).toBe(.5);
});

test('sparse capture unions preserve shared BRR reads and echo', () => {
  const a = new Uint16Array(65), b = new Uint16Array(130);
  a[0] = 2; a[1] = 1;
  b[0] = 1; b[64] = 256; b[65] = 2; b[66] = 128;
  const result = mergeVoiceTraces([a, b])!;
  expect(voiceMaskAt(result, 127)).toBe(256);
  expect(voiceMaskAt(result, 128)).toBe(129);
  expect(voiceMaskAt(result, 129)).toBe(0);
});

test('highlighting keeps other voices dimmed and leaves unassigned accesses distinguishable', () => {
  expect(voiceActivityPalette(5 << 3, 1)).toEqual(voiceColors[0]);
  const dim = voiceActivityPalette(4 << 3, 1);
  expect(dim[1]).toBeGreaterThan(voiceActivityPalette(0)[1]);
  expect(dim[1]).toBeLessThan(voiceColors[2][1]);
  expect(voiceActivityPalette(2048, 1)).toEqual(voiceActivityPalette(2048));
  expect(voiceActivityColor(4 << 3, 0, false, true, 'grayscale', 1)[1]).toBeGreaterThan(0);
});
