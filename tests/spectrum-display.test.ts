import { describe,it,expect } from 'vitest';
import { spectrumColor, spectrumColumns, spectrumFrequency, spectrumTaps, spectrumTimeRow } from '../src/spectrum/displayMath';
import { defaultSpectrumSettings as defaults } from '../src/spectrum/settings';
describe('numeric spectrum presentation',()=>{
 it('maps the Mel axis from DC to Nyquist and uses that scale for frequency columns',()=>{
  expect(spectrumFrequency(0,'mel')).toBe(0);
  expect(spectrumFrequency(1,'mel')).toBeCloseTo(16000);
  const middle=spectrumFrequency(.5,'mel');
  expect(middle).toBeCloseTo(Math.sqrt(700*16700)-700);
  expect(middle).toBeGreaterThan(spectrumFrequency(.5,'log'));
  expect(middle).toBeLessThan(spectrumFrequency(.5,'linear'));
  const settings={...defaults,frequencyScale:'mel' as const,sampling:'nearest' as const};
  expect(spectrumColumns(settings,3)[1].low).toBe(Math.round(middle*settings.fftSize/32000));
 });
 it('uses positive frequency weights, including near-bin boundaries',()=>{
  const columns=spectrumColumns({...defaults,frequencyScale:'linear'},1025);
  for(const c of columns) { expect(c.lowWeight).toBeGreaterThanOrEqual(0); expect(c.highWeight).toBeGreaterThanOrEqual(0); expect(c.lowWeight+c.highWeight).toBeCloseTo(1,6); }
 });
 it('never filters across missing analysis rows or segments',()=>{
  const rows=[{nativeFrame:2048,sequence:1,segment:1,slot:0},{nativeFrame:2304,sequence:2,segment:1,slot:1},{nativeFrame:2816,sequence:4,segment:1,slot:2}];
  const smoothing={...defaults,temporal:true};
  expect(spectrumTaps(rows,2,smoothing).map(t=>t.slot)).toEqual([2]);
  expect(spectrumTaps(rows,1,smoothing).length).toBe(2);
 });
 it('gates future rows and uses the same causal support for smooth endpoints',()=>{
  const rows=[{nativeFrame:2048,sequence:1,segment:1,slot:0},{nativeFrame:2304,sequence:2,segment:1,slot:1}];
  expect(spectrumTimeRow(rows,2000,0,100,defaults)).toBeNull();
  const held=spectrumTimeRow(rows,2200,0,100,defaults)!;
  expect(held.phase).toBe(0); expect(held.slot).toBe(0);
  const blend=spectrumTimeRow(rows,2800,1,100,{...defaults,seconds:2})!;
  expect(blend.phase).toBeGreaterThan(0); expect(blend.next).toBe(1);
 });
 it('matches native palette endpoints and difference grayscale',()=>{
  expect(spectrumColor(0,'green')).toEqual([0,0,0,255]);
  expect(spectrumColor(255,'green')).toEqual([255,255,235,255]);
  expect(spectrumColor(123,'grayscale')).toEqual([123,123,123,255]);
 });
});
