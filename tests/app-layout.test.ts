import { act, createElement, Profiler, type ComponentProps } from 'react';
import { createRoot, type Root } from 'react-dom/client';
import { afterEach, beforeEach, expect, test, vi } from 'vitest';
import App from '../src/App';
import { SpcAudioEngine } from '../src/audio/engine';
import type { AramPanel } from '../src/aram/AramPanel';
import type { SpectrogramPanel } from '../src/spectrum/SpectrogramPanel';

vi.mock('../src/aram/AramPanel', () => ({ AramPanel: ({ selectedVoice, waterfallSeconds, onWaterfallSecondsChange }: ComponentProps<typeof AramPanel>) => createElement('button', { 'data-panel': 'aram', 'data-voice': selectedVoice, onClick: () => onWaterfallSecondsChange(10) }, waterfallSeconds) }));
vi.mock('../src/spectrum/SpectrogramPanel', () => ({ SpectrogramPanel: ({ settings, onSettingsChange }: ComponentProps<typeof SpectrogramPanel>) =>
  createElement('button', { 'data-panel': 'spectrum', onClick: () => onSettingsChange({ ...settings, seconds: 2 }) }, settings.seconds) }));
vi.mock('../src/library/storage', () => ({ loadSavedLibrary: async () => null }));
let container: HTMLDivElement;
let root: Root;
beforeEach(() => {
  localStorage.clear();
  Object.assign(globalThis, { IS_REACT_ACT_ENVIRONMENT: true });
  container = document.createElement('div'); document.body.append(container); root = createRoot(container);
});
afterEach(() => { act(() => root.unmount()); container.remove(); vi.restoreAllMocks(); });
const mount = async () => { await act(async () => root.render(createElement(App))); };
const button = (label: string) => [...container.querySelectorAll<HTMLButtonElement>('button')].find(node => node.textContent === label)!;

test('top-level views follow the native order and transport begins with labeled symbols', async () => {
  await mount();
  expect([...container.querySelectorAll('.view-tabs button')].map(node => node.textContent)).toEqual(['ARAM', 'Voices', 'DSP', 'Spectrogram', 'Track', 'Settings', 'About']);
  expect(container.querySelector('.topbar')?.textContent).not.toContain('Visual SPC Player');
  expect(container.querySelector('.transport > button')?.getAttribute('aria-label')).toBe('Play');
  expect(container.querySelector('.transport > button svg')).not.toBeNull();
  expect(container.querySelector('.app-footer')).not.toBeNull();
});

test('library toggle collapses, reopens and remembers pinned layout independently', async () => {
  await mount();
  const toggle = () => container.querySelector<HTMLButtonElement>('.library-toggle')!;
  expect(toggle().getAttribute('aria-expanded')).toBe('true');
  act(() => container.querySelector<HTMLButtonElement>('.library-pin')!.click());
  expect(container.querySelector('.workspace')?.classList.contains('library-pinned')).toBe(true);
  act(() => toggle().click());
  expect(toggle().getAttribute('aria-expanded')).toBe('false');
  expect(container.querySelector<HTMLElement>('.library-panel')?.hidden).toBe(true);
  act(() => toggle().click());
  expect(toggle().getAttribute('aria-expanded')).toBe('true');
  act(() => root.unmount()); root = createRoot(container);
  await mount();
  expect(container.querySelector('.workspace')?.classList.contains('library-pinned')).toBe(true);
});

test('About embeds usage, attribution and license text and offers the complete source archive', async () => {
  await mount(); act(() => button('About').click());
  expect(container.querySelector('.about-panel')?.textContent).toContain('Shay Green');
  const summaries = [...container.querySelectorAll('.about-panel details > summary')].map(node => node.textContent);
  expect(summaries).toContain('Usage');
  expect(summaries).toContain('Application license (MIT)');
  expect(summaries).toContain('Source and rebuilding');
  expect(container.querySelector<HTMLAnchorElement>('.about-panel a[download="Visual-SPC-Player-source.zip"]')?.getAttribute('href')).toBe('./Visual-SPC-Player-source.zip');
  expect(container.querySelector('.about-panel')?.textContent).toContain('Permission is hereby granted');
});

const layout = (value: string) => act(() => {
  const input = container.querySelector<HTMLSelectElement>('[aria-label="Workspace layout"]')!;
  input.value = value;
  input.dispatchEvent(new Event('change', { bubbles: true }));
});
test('Split shares the time range, keeps both plots on plot tabs and releases both on detail tabs', async () => {
  await mount();
  layout('split');
  const aram = () => container.querySelector<HTMLButtonElement>('[data-panel="aram"]')!;
  const spectrum = () => container.querySelector<HTMLButtonElement>('[data-panel="spectrum"]')!;
  act(() => aram().click());
  expect(spectrum().textContent).toBe('10');
  act(() => spectrum().click());
  expect(aram().textContent).toBe('2');
  act(() => button('Spectrogram').click());
  expect(aram()).toBeTruthy();
  act(() => button('Track').click());
  expect(aram()).toBeNull();
  expect(spectrum()).toBeNull();
  act(() => button('Spectrogram').click());
  layout('single');
  expect(aram()).toBeNull();
  expect(spectrum()).toBeTruthy();
});
test('Analysis links the selected voice across ARAM, voice rows and voice-specific DSP registers', async () => {
  await mount();
  layout('analysis');
  expect(container.querySelectorAll('.voice-inspector button[aria-pressed]')).toHaveLength(8);
  act(() => container.querySelector<HTMLButtonElement>('[aria-label="Select voice 4"]')!.click());
  expect(container.querySelector('[data-panel="aram"]')?.getAttribute('data-voice')).toBe('3');
  act(() => button('Voices').click());
  expect(container.querySelector('.voice-inspector')).toBeTruthy();
  expect(container.querySelector('tr.selected td')?.textContent).toBe('4');
  act(() => button('DSP').click());
  expect(container.querySelector('.voice-inspector')).toBeTruthy();
  const selected = [...container.querySelectorAll('.dsp-cell.selected span')].map(node => node.textContent);
  expect(selected).toEqual(Array.from({length: 10}, (_, i) => '$3' + i));
  act(() => button('ARAM').click());
  act(() => button('Show all').click());
  expect(container.querySelector('[data-panel="aram"]')?.hasAttribute('data-voice')).toBe(false);
});
test('Focus can be dismissed by keyboard or touch and restores the previous layout', async () => {
  await mount();
  layout('analysis');
  layout('focus');
  expect(container.querySelector('.voice-inspector')).toBeNull();
  act(() => window.dispatchEvent(new KeyboardEvent('keydown', { key: 'Escape' })));
  expect(container.querySelector('.voice-inspector')).toBeTruthy();
  layout('focus');
  act(() => button('Exit focus').click());
  expect(container.querySelector('.voice-inspector')).toBeTruthy();
});

test('playback clock ticks leave the workspace and library idle', async () => {
  const subscriptions = vi.spyOn(SpcAudioEngine.prototype, 'on');
  const commits = vi.fn();
  await act(async () => root.render(createElement(Profiler, { id: 'player', onRender: commits }, createElement(App))));
  const engine = subscriptions.mock.contexts[0] as SpcAudioEngine;
  const tick = (seconds: number) => act(() => engine['handleEvent']({
    type: 'state', generation: 0, audibleFrame: seconds * 32000,
    playing: true, paused: false, droppedSnapshots: 0,
  }));
  tick(1);
  commits.mockClear();
  tick(2);
  expect(container.querySelector('time')?.textContent).toBe('00:02');
  expect(commits).not.toHaveBeenCalled();
});
