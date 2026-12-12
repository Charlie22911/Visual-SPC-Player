import { expect, test, vi } from 'vitest';
import { SpectrumRenderer } from '../src/spectrum/SpectrumRenderer';
import { defaultSpectrumSettings } from '../src/spectrum/settings';

function renderCanvas() {
  let pixels: Uint8ClampedArray | undefined;
  const context = {
    createImageData: (width: number, height: number) => ({ data: new Uint8ClampedArray(width * height * 4) }),
    putImageData: (image: ImageData) => { pixels = image.data.slice(); },
  };
  const canvas = { getContext: vi.fn(() => context) } as unknown as HTMLCanvasElement;
  return { renderer: new SpectrumRenderer(canvas, 'canvas'), pixels: () => pixels };
}

test.each(['nearest', 'smooth', 'area'] as const)('Canvas reuses stable %s rows and redraws new data and changes', sampling => {
  const cached = renderCanvas(), full = renderCanvas();
  const settings = { ...defaultSpectrumSettings, fftSize: 1024 as const, hopSize: 128 as const,
    seconds: 2 as const, temporal: false, sampling };
  // Area uses two analysis rows per output pixel. Smooth interpolates between rows.
  const height = sampling === 'area' ? 250 : 500;
  const tick = 64000 / height;
  const configure = (patch: Partial<typeof settings> = {}) => {
    cached.renderer.configure({ ...settings, ...patch, reuseRows: true }, 12, height);
    full.renderer.configure({ ...settings, ...patch, reuseRows: false }, 12, height);
  };
  const append = (sequence: number, generation = 1) => {
    const values = new Float32Array(1026).fill(sequence * .0005);
    const frame = { epoch: 1, generation, sequence, segment: 1, nativeFrame: sequence * 128 + 64, bins: 513, values };
    for (const { renderer } of [cached, full]) { renderer.upload(frame); renderer.update(Infinity); }
  };
  const compare = (time: number, generation = 1, expectReuse = false) => {
    time = Math.floor(time / tick) * tick;
    const log = vi.spyOn(Math, 'log10');
    try {
      cached.renderer.draw(time, generation);
      const cachedCalls = log.mock.calls.length;
      log.mockClear();
      full.renderer.draw(time, generation);
      expect(cached.pixels()).toEqual(full.pixels());
      if (expectReuse) expect(cachedCalls).toBeLessThan(log.mock.calls.length / 4);
    } finally { log.mockRestore(); }
  };

  configure();
  for (let i = 1; i <= 50; ++i) append(i);
  compare(50 * 128);
  append(51);
  compare(52 * 128, 1, true);
  // Late data, a missing analysis interval, and a subsequent row.
  compare(55 * 128);
  append(55);
  append(56);
  compare(56 * 128, 1, true);
  compare(56 * 128, 1, true);
  configure({ palette: 'heat', floorDb: -55 });
  compare(56 * 128);
  compare(54 * 128);
  append(1, 2);
  compare(256, 2);
});
