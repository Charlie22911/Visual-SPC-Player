import { act, createElement } from 'react';
import { createRoot, type Root } from 'react-dom/client';
import { afterEach, beforeEach, expect, test, vi } from 'vitest';
import { AramPanel } from '../src/aram/AramPanel';
import { MemoryHistory } from '../src/aram/history';
import { VisualStream } from '../src/audio/visualStream';
import { PresentationQueue } from '../src/audio/presentationQueue';
import { makeSnapshot } from './helpers/snapshots';
let container: HTMLDivElement, root: Root;
let paints: ReturnType<typeof vi.fn>;
beforeEach(() => {
  Object.assign(globalThis, { IS_REACT_ACT_ENVIRONMENT: true });
  vi.stubGlobal('ResizeObserver', class { observe() {} disconnect() {} });
  vi.spyOn(HTMLElement.prototype, 'clientWidth', 'get').mockReturnValue(512);
  vi.spyOn(HTMLElement.prototype, 'clientHeight', 'get').mockReturnValue(256);
  paints = vi.fn();
  const contexts = new WeakMap<HTMLCanvasElement, object>();
  vi.spyOn(HTMLCanvasElement.prototype, 'getContext').mockImplementation(function(this: HTMLCanvasElement) {
    if (!contexts.has(this)) contexts.set(this, { createImageData: (w: number, h: number) => ({ width: w, height: h, data: new Uint8ClampedArray(w * h * 4) }), putImageData: paints, drawImage: paints, clearRect: vi.fn(), fillRect: paints, setTransform: vi.fn(), imageSmoothingEnabled: false });
    return contexts.get(this) as CanvasRenderingContext2D;
  });
  container = document.createElement('div'); document.body.append(container); root = createRoot(container);
});
afterEach(() => { act(() => root.unmount()); container.remove(); vi.restoreAllMocks(); vi.unstubAllGlobals(); });
const setup = () => {
  const history = new MemoryHistory(10); history.reset(1); const stream = new VisualStream();
  return { mode: 'activity' as const, activityUnit: 'byte' as const, onActivityUnitChange: vi.fn(), dataUnit: 'byte' as const, dataXor: false, entropyUnit: 'byte' as const, onDataUnitChange: vi.fn(), onDataXorChange: vi.fn(), onEntropyUnitChange: vi.fn(), geometry: 'map' as const, onModeChange: vi.fn(), onGeometryChange: vi.fn(), waterfallSeconds: 5 as const, onWaterfallSecondsChange: vi.fn(), activityByteBackground: false, onActivityByteBackgroundChange: vi.fn(), history, stream, generation: 1, snapshot: null, playing: true, palette: 'grayscale' as const, activityPersistence: false, activityPersistenceMilliseconds: 100, refreshRate: 60 as const, displayHz: 60 };
};
test('activity toggle is available in both geometries and recolors a paused sample immediately', () => {
  const props = setup();
  const next = makeSnapshot(1, { ram: r => r.fill(255) }); props.history.accept(next, 0); props.stream.publish(next);
  act(() => root.render(createElement(AramPanel, props)));
  const input = container.querySelector('input[aria-label="Show bytes underneath"]') as HTMLInputElement;
  expect(input).not.toBeNull(); act(() => input.click()); expect(props.onActivityByteBackgroundChange).toHaveBeenCalledWith(true);
  act(() => root.render(createElement(AramPanel, { ...props, activityByteBackground: true, playing: false })));
  const lastImage = paints.mock.calls.filter(call => call[0]?.data?.length === 256 * 256 * 4).at(-1)![0];
  expect([...lastImage.data.subarray(0, 4)]).toEqual([89, 89, 89, 255]);
  act(() => root.render(createElement(AramPanel, { ...props, geometry: 'waterfall', activityByteBackground: true })));
  expect((container.querySelector('input[aria-label="Show bytes underneath"]') as HTMLInputElement).checked).toBe(true);
  act(() => root.render(createElement(AramPanel, { ...props, mode: 'data', dataUnit: 'byte' })));
  expect(container.querySelector('input[aria-label="Show bytes underneath"]')).toBeNull();
});
test.each(['byte', 'bit'] as const)('Map preserves all interval accesses with %s data underneath without carrying trails into the next interval', activityUnit => {
  const props = { ...setup(), activityUnit, activityPersistence: true };
  const queue = new PresentationQueue();
  queue.enqueue(makeSnapshot(1, { frame: 0, activity: r => { r[0] = 1; } }), 0);
  queue.enqueue(makeSnapshot(2, { frame: 128, ram: r => r.fill(255) }), 4);
  const next = queue.take(100)!; props.history.accept(next, 0); props.stream.publish(next);
  const color = () => [...paints.mock.calls.filter(call => call[0]?.width === (activityUnit === 'bit' ? 1024 : 256) && call[0]?.height === (activityUnit === 'bit' ? 512 : 256)).at(-1)![0].data.subarray(0, 4)];
  act(() => root.render(createElement(AramPanel, props)));
  expect(color()).toEqual([42, 168, 255, 255]);
  act(() => root.render(createElement(AramPanel, { ...props, activityByteBackground: true })));
  expect(color()).toEqual([46, 162, 242, 255]);
  // No React commit: every new publication must pair its own flags and bytes.
  for (let i = 3; i < 10; i++) {
    const sample = makeSnapshot(i, { frame: i * 128, ram: r => r.fill(i & 1 ? 255 : 0) });
    props.history.accept(sample, 0); props.stream.publish(sample);
    expect(color()).toEqual(i & 1 ? [89, 89, 89, 255] : [0, 0, 0, 255]);
  }
});
test('Waterfall inspector and paused recoloring preserve the entire displayed access interval with its ending bytes', () => {
  const props = { ...setup(), geometry: 'waterfall' as const, activityByteBackground: true, playing: false };
  props.history.accept(makeSnapshot(1, { frame: 0 }), 0);
  const next = makeSnapshot(2, { frame: 100, ram: r => r.fill(100), activity: (_, w) => w.fill(255) });
  next.combinedActivity = new Uint8Array(24576); next.combinedActivity.fill(255);
  props.history.accept(next, 0); props.stream.publish(next);
  act(() => root.render(createElement(AramPanel, props)));
  act(() => container.querySelector('.waterfall-plot')!.dispatchEvent(new MouseEvent('pointermove', { bubbles: true, clientX: 1, clientY: 0 })));
  expect(container.querySelector('.waterfall-inspector')!.textContent).toContain('Read + Write + Execute · Mean 100.00');
  act(() => root.render(createElement(AramPanel, { ...props, activityByteBackground: false })));
  act(() => container.querySelector('.waterfall-plot')!.dispatchEvent(new MouseEvent('pointermove', { bubbles: true, clientX: 1, clientY: 0 })));
  expect(container.querySelector('.waterfall-inspector')!.textContent).toContain('Read + Write + Execute');
});
test('shared toolbar offers two geometries and three measurements', () => {
  const props = setup(); act(() => root.render(createElement(AramPanel, props)));
  expect(container.querySelectorAll('[aria-label="Memory geometry"] button')).toHaveLength(2);
  expect([...container.querySelectorAll('[aria-label="Memory measurement"] option')].map(o => o.textContent)).toEqual(['Activity', 'Data', 'Change density']);
});

test('Activity exposes a Bit representation with the matching background toggle and immediate paused tiles', () => {
  const props = { ...setup(), activityUnit: 'bit' as const, onActivityUnitChange: vi.fn(), activityByteBackground: true, playing: false };
  const next = makeSnapshot(1, { ram: r => { r.fill(1); } }); props.history.accept(next, 0); props.stream.publish(next);
  act(() => root.render(createElement(AramPanel, props)));
  const group = container.querySelector('[aria-label="Activity representation"]');
  expect(group).not.toBeNull();
  expect((container.querySelector('input[aria-label="Show bits underneath"]') as HTMLInputElement).checked).toBe(true);
  const lastImage = paints.mock.calls.filter(call => call[0]?.data?.length === 1024 * 512 * 4).at(-1)![0];
  expect([...lastImage.data.subarray((1024 + 3) * 4, (1024 + 4) * 4)]).toEqual([89, 89, 89, 255]);
  act(() => (group!.querySelector('button') as HTMLButtonElement).click());
  expect(props.onActivityUnitChange).toHaveBeenCalledWith('byte');
});

test('Map density clears the previous generation while waiting for a new sample', () => {
  const props = { ...setup(), mode: 'density' as const };
  props.history.accept(makeSnapshot(1, { frame: 10 }), 0);
  const next = makeSnapshot(2, { frame: 20, ram: r => r.fill(255) });
  props.history.accept(next, 0); props.stream.publish(next);
  act(() => root.render(createElement(AramPanel, props)));
  const lastMapImage = () => paints.mock.calls.at(-1)![0];
  expect(lastMapImage().data[(lastMapImage().width >>> 1) * 4]).toBe(255);
  props.history.reset(2); props.stream.latest = null;
  act(() => root.render(createElement(AramPanel, { ...props, generation: 2 })));
  expect(lastMapImage().data[(lastMapImage().width >>> 1) * 4]).toBe(2);
});
test.each(['map', 'waterfall'] as const)('%s paints every publication before a React commit', geometry => {
  const props = { ...setup(), geometry }; act(() => root.render(createElement(AramPanel, props)));
  for (let i = 1; i <= 4; i++) {
    const next = makeSnapshot(i, { frame: i * 32000 / 240 }); props.history.accept(next, 0);
    const before = paints.mock.calls.length; props.stream.publish(next); expect(paints.mock.calls.length).toBeGreaterThan(before);
  }
});

test('switching off Waterfall cancels pending backfill and leaves its canvas untouched', () => {
  const callbacks = new Map<number, FrameRequestCallback>(); let nextId = 0;
  vi.stubGlobal('requestAnimationFrame', (callback: FrameRequestCallback) => { callbacks.set(++nextId, callback); return nextId; });
  const cancel = vi.fn((id: number) => callbacks.delete(id)); vi.stubGlobal('cancelAnimationFrame', cancel);
  const props = { ...setup(), geometry: 'waterfall' as const };
  props.history.accept(makeSnapshot(1, { frame: 0 }), 0);
  const sample = makeSnapshot(2, { frame: 7000 }); props.history.accept(sample, 0); props.stream.publish(sample);
  act(() => root.render(createElement(AramPanel, props)));
  act(() => root.render(createElement(AramPanel, { ...props, geometry: 'map' })));
  if (nextId) expect(cancel).toHaveBeenCalled();
  const rowsBefore = paints.mock.calls.filter(call => call[0]?.height === 1).length;
  props.history.accept(makeSnapshot(3, { frame: 7100 }), 0); props.stream.publish(makeSnapshot(3, { frame: 7100 }));
  expect(paints.mock.calls.filter(call => call[0]?.height === 1)).toHaveLength(rowsBefore);
  expect(callbacks.size).toBe(0);
});

test('sampling and temporal controls preserve separate Map and Waterfall settings', () => {
  const props = { ...setup(), mapSampling: 'area' as const, waterfallSampling: 'smooth' as const, waterfallTemporal: true, waterfallTemporalMs: 80, onMapSamplingChange: vi.fn(), onWaterfallSamplingChange: vi.fn(), onWaterfallTemporalChange: vi.fn(), onWaterfallTemporalMsChange: vi.fn() };
  act(() => root.render(createElement(AramPanel, props)));
  expect((container.querySelector('[aria-label="Map sampling"]') as HTMLSelectElement).value).toBe('area');
  act(() => root.render(createElement(AramPanel, { ...props, geometry: 'waterfall' })));
  expect((container.querySelector('[aria-label="Waterfall sampling"]') as HTMLSelectElement).value).toBe('smooth');
  expect((container.querySelector('[aria-label="Waterfall temporal window milliseconds"]') as HTMLInputElement).value).toBe('80');
  act(() => (container.querySelector('[aria-label="Waterfall temporal filter"]') as HTMLInputElement).click());
  expect(props.onWaterfallTemporalChange).toHaveBeenCalledWith(false);
});

test.each(['map', 'waterfall'] as const)('%s wheel zoom consumes page scrolling without a passive-listener warning', geometry => {
  act(() => root.render(createElement(AramPanel, { ...setup(), geometry })));
  const target = container.querySelector(geometry === 'map' ? '.map-stage' : '.waterfall-plot')!;
  const wheel = new WheelEvent('wheel', { bubbles: true, cancelable: true, deltaY: -10, clientX: 100 });
  act(() => target.dispatchEvent(wheel));
  expect(wheel.defaultPrevented).toBe(true);
});

test('selected partial-band inspection follows the same latest value as its pixels', () => {
  const props = { ...setup(), geometry: 'waterfall' as const, mode: 'data' as const, dataUnit: 'byte' as const };
  props.history.accept(makeSnapshot(1, { frame: 0 }), 0);
  const first = makeSnapshot(2, { frame: 100, ram: r => r.fill(50) });
  props.history.accept(first, 0); props.stream.publish(first);
  act(() => root.render(createElement(AramPanel, props)));
  const plot = container.querySelector('.waterfall-plot')!;
  act(() => plot.dispatchEvent(new MouseEvent('pointermove', { bubbles: true, clientX: 1, clientY: 0 })));
  expect(container.querySelector('.waterfall-inspector')!.textContent).toContain('Mean 50.00');
  const next = makeSnapshot(3, { frame: 200, ram: r => r.fill(200) });
  props.history.accept(next, 0); props.stream.publish(next);
  const rowImage = paints.mock.calls.filter(call => call[0]?.width === 512 && call[0]?.height === 1).at(-1)![0];
  expect([...rowImage.data.subarray(0, 4)]).toEqual([200, 200, 200, 255]);
  expect(container.querySelector('.waterfall-inspector')!.textContent).toContain('Mean 200.00');
});
test.each([1, 2])('waterfall 1:1 uses physical columns at DPR %i and restores both viewports', dpr => {
  vi.stubGlobal('devicePixelRatio', dpr);
  const props = setup(); act(() => root.render(createElement(AramPanel, props)));
  act(() => (container.querySelector('.zoom-controls button:nth-child(3)') as HTMLButtonElement).click());
  const mapTransform = container.querySelector('.map-stage canvas')!.getAttribute('style');
  act(() => root.render(createElement(AramPanel, { ...props, geometry: 'waterfall' })));
  act(() => (container.querySelector('.zoom-controls button:nth-child(3)') as HTMLButtonElement).click());
  const c = container.querySelector('.waterfall-plot canvas') as HTMLCanvasElement;
  expect(c.dataset.span).toBe(String(512 * dpr)); expect(c.width).toBe(512 * dpr);
  act(() => root.render(createElement(AramPanel, props)));
  expect(container.querySelector('.map-stage canvas')!.getAttribute('style')).toBe(mapTransform);
  act(() => root.render(createElement(AramPanel, { ...props, geometry: 'waterfall', mode: 'density', playing: false })));
  expect(c.dataset.span).toBe(String(512 * dpr));
  const before = paints.mock.calls.length;
  act(() => root.render(createElement(AramPanel, { ...props, geometry: 'waterfall', mode: 'density', playing: false, palette: 'original' })));
  expect(paints.mock.calls.length).toBeGreaterThan(before);
});

test.each([1, 2])('Bits waterfall 1:1 resolves horizontal bits at DPR %i with the full time resolution', dpr => {
  vi.stubGlobal('devicePixelRatio', dpr);
  const props = { ...setup(), geometry: 'waterfall' as const, mode: 'data' as const, dataUnit: 'bit' as const };
  props.history.accept(makeSnapshot(1, { frame: 0 }), 0);
  const next = makeSnapshot(2, { frame: 1000, ram: r => r.fill(0x81) });
  props.history.accept(next, 0); props.stream.publish(next);
  act(() => root.render(createElement(AramPanel, props)));
  act(() => (container.querySelector('.zoom-controls button:nth-child(3)') as HTMLButtonElement).click());
  const c = container.querySelector('.waterfall-plot canvas') as HTMLCanvasElement;
  expect(c.dataset.span).toBe(String(64 * dpr)); expect(c.dataset.columns).toBe(String(64 * dpr));
  expect(c.width).toBe(512 * dpr); expect(c.height).toBe(256 * dpr);
  const plot = container.querySelector('.waterfall-plot')!;
  const inspect = (x: number, y: number) => {
    act(() => plot.dispatchEvent(new MouseEvent('pointermove', { bubbles: true, clientX: x, clientY: y })));
    return container.querySelector('.waterfall-inspector')!.textContent;
  };
  const address = dpr === 1 ? '$7FE0' : '$7FC0';
  expect(inspect(0, 0)).toContain(`${address} · ${dpr === 1 ? '0.020–0.039' : '0.029–0.039'} s · Bit 7: 100.0% set`);
  expect(inspect(7 / dpr, 0)).toContain(`${address} · ${dpr === 1 ? '0.020–0.039' : '0.029–0.039'} s · Bit 0: 100.0% set`);
  expect(inspect(8 / dpr, 0)).toContain(`${dpr === 1 ? '$7FE1' : '$7FC1'} · ${dpr === 1 ? '0.020–0.039' : '0.029–0.039'} s · Bit 7: 100.0% set`);
  expect(inspect(7 / dpr, 1 / dpr)).toContain(`${address} · ${dpr === 1 ? '0.000–0.020' : '0.020–0.029'} s · Bit 0: 100.0% set`);
  act(() => root.render(createElement(AramPanel, { ...props, mode: 'data', dataUnit: 'byte' })));
  expect(c.dataset.span).toBe(String(512 * dpr)); expect(c.dataset.columns).toBe(String(512 * dpr));
  act(() => root.render(createElement(AramPanel, props)));
  expect(c.dataset.span).toBe(String(64 * dpr)); expect(c.dataset.columns).toBe(String(64 * dpr));
});

test('Data controls show actual XOR bits while leaving representation and frame cadence independent', () => {
  const props = { ...setup(), mode: 'data' as const, dataUnit: 'bit' as const };
  props.history.accept(makeSnapshot(1, { ram: r => r.fill(0x80) }), 0);
  const next = makeSnapshot(2, { ram: r => r.fill(0x8f) }); props.history.accept(next, 0); props.stream.publish(next);
  act(() => root.render(createElement(AramPanel, props)));
  const last = () => paints.mock.calls.filter(call => call[0]?.width === 1024 && call[0]?.height === 512).at(-1)![0].data as Uint8ClampedArray;
  expect(last()[0]).toBe(255); // Bit 7 is set in RAM.
  act(() => (container.querySelector('[aria-label="XOR changes only"]') as HTMLInputElement).click());
  expect(props.onDataXorChange).toHaveBeenCalledWith(true);
  act(() => root.render(createElement(AramPanel, { ...props, dataXor: true })));
  expect(last()[0]).toBe(0); expect(last()[1024 * 4]).toBe(255); // Only low bits changed.
  act(() => (container.querySelector('[aria-label="Data representation"] button') as HTMLButtonElement).click());
  expect(props.onDataUnitChange).toHaveBeenCalledWith('byte');
});

test('Map DSP voice inspector preserves shared sample attribution', () => {
  const props = { ...setup(), activityColor: 'voice' as const };
  const trace = new Uint16Array(65);
  trace[2] = 0x105;
  const next = { ...makeSnapshot(1), voiceTrace: trace };
  props.history.accept(next, 0); props.stream.publish(next);
  act(() => root.render(createElement(AramPanel, props)));
  const plot = container.querySelector('.map-stage')!;
  act(() => plot.dispatchEvent(new MouseEvent('pointermove', { bubbles: true, clientX: 129, clientY: 0 })));
  expect(container.querySelector('.map-metric-inspector')!.textContent).toContain('DSP voices 1, 3 · Shared echo');
});

test('Map inspection reports exact bytes, interval accesses, and unavailable XOR baselines', () => {
  const props = { ...setup(), mode: 'data' as const };
  const sample = makeSnapshot(1, { ram: r => { r[1] = 0xab; }, activity: r => { r[0] = 2; } });
  props.history.accept(sample, 0); props.stream.publish(sample);
  act(() => root.render(createElement(AramPanel, props)));
  const inspect = () => act(() => container.querySelector('.map-stage')!.dispatchEvent(new MouseEvent('pointermove', { bubbles: true, clientX: 129, clientY: 0 })));
  inspect(); expect(container.querySelector('.map-metric-inspector')!.textContent).toContain('$0001 · $AB · Read');
  act(() => root.render(createElement(AramPanel, { ...props, dataXor: true })));
  inspect(); expect(container.querySelector('.map-metric-inspector')!.textContent).toContain('$0001 · Baseline unavailable · Read');
});

test('View exposes secondary options and Escape returns focus to its button', () => {
  act(() => root.render(createElement(AramPanel, setup())));
  const trigger = container.querySelector<HTMLButtonElement>('[aria-label="ARAM view options"]')!;
  expect(trigger.getAttribute('aria-expanded')).toBe('false');
  act(() => trigger.click());
  expect(trigger.getAttribute('aria-expanded')).toBe('true');
  expect(container.querySelector('[aria-label="Map sampling"]')?.closest('[hidden]')).toBeNull();
  act(() => window.dispatchEvent(new KeyboardEvent('keydown', { key: 'Escape' })));
  expect(trigger.getAttribute('aria-expanded')).toBe('false');
  expect(document.activeElement).toBe(trigger);
});

test.each(['bit', 'byte'] as const)('Locate BRR centers the full %s tile and identifies the captured address', activityUnit => {
  const props = { ...setup(), activityUnit, locator: { address: 0x5678 } };
  act(() => root.render(createElement(AramPanel, props)));
  const marker = container.querySelector<HTMLElement>('.brr-marker')!;
  expect(marker.textContent).toContain('$5678');
  expect(parseFloat(marker.style.left)).toBe(256);
  expect(parseFloat(marker.style.top)).toBe(128);
  expect(parseFloat(marker.style.width)).toBeGreaterThanOrEqual(10);
});
