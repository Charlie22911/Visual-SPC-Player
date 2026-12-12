import { availableSpectrumHops, spectrumFftSizes, spectrumFrequencyScales, type SpectrumSettings } from './types';
export type { SpectrumSettings } from './types';

export const defaultSpectrumSettings: SpectrumSettings = {
  renderer: 'auto', reuseRows: true,
  preset: 'balanced', fftSize: 2048, hopSize: 256, sampling: 'smooth', seconds: 5,
  frequencyScale: 'log', temporal: false, temporalMs: 25, difference: false,
  palette: 'green', floorDb: -90, ceilingDb: 0,
};
const finiteRange = (value: unknown, fallback: number, min: number, max: number) =>
  typeof value === 'number' && Number.isFinite(value) ? Math.max(min, Math.min(max, value)) : fallback;
const member = <T>(value: unknown, values: readonly T[], fallback: T): T => values.includes(value as T) ? value as T : fallback;

export function normalizeSpectrumSettings(value: unknown): SpectrumSettings {
  const d = defaultSpectrumSettings;
  const v = (value && typeof value === 'object' ? value : {}) as Partial<SpectrumSettings> & { logarithmic?: boolean };
  const fftSize = member(v.fftSize, spectrumFftSizes, d.fftSize);
  return {
    renderer: member(v.renderer, ['auto', 'webgl', 'canvas'], d.renderer),
    reuseRows: typeof v.reuseRows === 'boolean' ? v.reuseRows : d.reuseRows,
    preset: member(v.preset, ['balanced', 'transient', 'frequency', 'raw', 'custom'], d.preset),
    fftSize,
    hopSize: member(v.hopSize, availableSpectrumHops(fftSize), d.hopSize),
    sampling: member(v.sampling, ['nearest', 'smooth', 'area'], d.sampling),
    seconds: member(v.seconds, [2, 5, 10], d.seconds),
    frequencyScale: member(v.frequencyScale, spectrumFrequencyScales, v.logarithmic === false ? 'linear' : d.frequencyScale),
    temporal: typeof v.temporal === 'boolean' ? v.temporal : d.temporal,
    temporalMs: Math.round(finiteRange(v.temporalMs, d.temporalMs, 0, 200)),
    difference: typeof v.difference === 'boolean' ? v.difference : d.difference,
    palette: member(v.palette, ['green', 'heat', 'grayscale'], d.palette),
    floorDb: finiteRange(v.floorDb, d.floorDb, -120, -30),
    ceilingDb: finiteRange(v.ceilingDb, d.ceilingDb, -30, 0),
  };
}

export function applySpectrumPreset(preset: SpectrumSettings['preset'], current: SpectrumSettings): SpectrumSettings {
  if (preset === 'custom') return { ...current, preset };
  return { ...current, preset, fftSize: preset === 'transient' ? 1024 : preset === 'frequency' ? 4096 : 2048,
    hopSize: preset === 'transient' ? 64 : 256, sampling: preset === 'raw' ? 'nearest' : 'smooth',
    temporal: false, temporalMs: 25 };
}
