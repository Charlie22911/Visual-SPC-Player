// @ts-expect-error Node builtins are used only by the test runner.
import { readFileSync } from 'node:fs';
import { afterEach, expect, test, vi } from 'vitest';
import type { SpectrumWasmExports } from '../src/spectrum/analysis.worker';
import { loadSpectrumWasm } from '../src/spectrum/analysisClient';
import { availableSpectrumHops, spectrumFftSizes } from '../src/spectrum/types';

const bytes = (file: string) => Uint8Array.from(readFileSync('public/' + file));
const core = async (file: string) => {
  const result = await WebAssembly.instantiate(bytes(file));
  const wasm = result.instance.exports as unknown as SpectrumWasmExports;
  wasm._initialize();
  return wasm;
};

test('SIMD and scalar produce identical stereo power, difference and offsets for every FFT and hop', async () => {
  const scalar = await core('spc_spectrum.wasm');
  const simd = await core('spc_spectrum_simd.wasm');
  const pcm = new Int16Array(1024);
  let seed = 1;
  for (const fft of spectrumFftSizes) for (const hop of availableSpectrumHops(fft)) {
    for (const wasm of [scalar, simd]) expect(wasm.spc_spectrum_configure(fft, hop)).toBe(0);
    // Begin off the packet boundary, then cross an entire ring and at least two hops.
    for (let frame = 0; frame < fft + 2 * hop;) {
      const count = frame ? 512 : 73;
      for (let i = 0; i < count * 2; ++i) {
        seed = (Math.imul(1664525, seed) + 1013904223) >>> 0;
        pcm[i] = seed >>> 16;
      }
      const push = (wasm: SpectrumWasmExports) => {
        new Int16Array(wasm.memory.buffer, wasm.spc_spectrum_input(), pcm.length).set(pcm);
        return wasm.spc_spectrum_push(count);
      };
      const rows = push(scalar);
      expect(push(simd)).toBe(rows);
      for (let row = 0; row < rows; ++row) expect(simd.spc_spectrum_offset(row)).toBe(scalar.spc_spectrum_offset(row));
      const bits = (wasm: SpectrumWasmExports) =>
        new Uint32Array(wasm.memory.buffer, wasm.spc_spectrum_output(), (fft + 2) * rows);
      const expected = bits(scalar);
      expect(bits(simd).every((value, i) => value === expected[i]), `FFT ${fft}, hop ${hop}, frame ${frame}`).toBe(true);
      frame += count;
    }
  }
});

afterEach(() => { vi.unstubAllGlobals(); vi.restoreAllMocks(); });

test('SIMD is preferred and a rejected SIMD module falls back to scalar', async () => {
  const fetch = vi.fn(async (url: URL) => new Response(bytes(url.pathname.split('/').at(-1)!)));
  vi.stubGlobal('fetch', fetch);
  expect((await loadSpectrumWasm()).kernel).toBe('simd');
  expect(fetch).toHaveBeenCalledTimes(1);
  fetch.mockResolvedValueOnce(new Response(new Uint8Array([0])));
  expect((await loadSpectrumWasm()).kernel).toBe('scalar');
  expect(fetch).toHaveBeenCalledTimes(3);
});

test('engines without SIMD skip the SIMD download', async () => {
  vi.spyOn(WebAssembly, 'validate').mockReturnValue(false);
  const fetch = vi.fn(async () => new Response(bytes('spc_spectrum.wasm')));
  vi.stubGlobal('fetch', fetch);
  expect((await loadSpectrumWasm()).kernel).toBe('scalar');
  expect(fetch).toHaveBeenCalledTimes(1);
  expect(fetch.mock.calls[0]).toEqual([new URL('spc_spectrum.wasm', document.baseURI)]);
});

test('a portable document missing its optional SIMD asset uses its embedded scalar module offline', async () => {
  const fetch = vi.fn();
  vi.stubGlobal('fetch', fetch);
  vi.stubGlobal('__SPC_STANDALONE_ASSETS__', {
    spectrumWasmBase64: btoa(String.fromCharCode(...bytes('spc_spectrum.wasm'))),
  });
  const module = await loadSpectrumWasm();
  expect(module.kernel).toBe('scalar');
  expect(WebAssembly.validate(module.bytes)).toBe(true);
  expect(fetch).not.toHaveBeenCalled();
});
