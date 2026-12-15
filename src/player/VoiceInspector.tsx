import { useLayoutEffect, useRef, type CSSProperties } from 'react';
import { voiceColors } from '../aram/palettes';
import { setLiveText, subscribeLiveState, type LiveStateProps } from './liveState';

type Props = LiveStateProps & {
  selectedVoice: number | null;
  onSelect(voice: number | null): void;
  onTrace?(): void;
  onLocate(address: number): void;
};

const hex = (value: number, width: number) => '$' + value.toString(16).toUpperCase().padStart(width, '0');

export function VoiceInspector({ stream, generation, onError, selectedVoice, onSelect, onTrace, onLocate }: Props) {
  const root = useRef<HTMLElement>(null);
  const location = useRef<number | null>(null);
  const locate = useRef<HTMLButtonElement>(null);
  useLayoutEffect(() => {
    const rows = Array.from(root.current!.querySelectorAll('.inspector-voices button'), row => ({
      meter: row.querySelector<HTMLElement>('.meter i')!,
      source: row.querySelector<HTMLElement>('.voice-source')!,
    }));
    const fields = root.current!.querySelectorAll('dd');
    let nextMeter = 0, nextText = 0;
    let pending: number | undefined;
    const unsubscribe = subscribeLiveState({ stream, generation, onError }, state => {
      const now = performance.now();
      const updateText = () => {
        pending = undefined;
        nextText = performance.now() + 100;
        rows.forEach(({ source }, index) => {
          const voice = state?.voices[index];
          setLiveText(source, voice ? hex(voice.sourceNumber, 2) : '—');
        });
        const selected = selectedVoice === null ? null : state?.voices[selectedVoice];
        location.current = selected?.brrAddress ?? null;
        if (locate.current) locate.current.disabled = !selected;
        const values = selected ? [
          hex(selected.sourceNumber, 2), hex(selected.brrAddress, 4),
          hex(selected.pitch, 4), hex(selected.envelope, 3),
        ] : ['—', '—', '—', '—'];
        fields.forEach((field, index) => setLiveText(field, values[index]));
      };
      const updateMeters = () => rows.forEach(({ meter }, index) => {
        const voice = state?.voices[index];
        const level = Math.min(1, (voice?.envelope ?? 0) / 0x7ff);
        meter.style.width = level * 100 + '%';
      });
      // Keep the final snapshot visible when playback stops between UI updates.
      window.clearTimeout(pending);
      if (!state || now >= nextMeter) {
        updateMeters();
        if (state) nextMeter = now + 1000 / 60;
      }
      if (!state || now >= nextText) {
        updateText();
        if (!state) nextText = 0;
      } else {
        pending = window.setTimeout(() => { updateMeters(); updateText(); }, nextText - now);
      }
    });
    return () => { unsubscribe(); window.clearTimeout(pending); };
  }, [stream, generation, onError, selectedVoice]);

  return <aside className="voice-inspector" aria-label="Voice inspector" ref={root}>
    <div className="inspector-heading">
      <h2>DSP voices</h2>
      <button onClick={() => onSelect(null)} disabled={selectedVoice === null}>Show all</button>
    </div>
    <div className="inspector-voices" aria-label="Envelope levels and source numbers">
      {voiceColors.map((color, index) => (
        <button key={index} aria-label={`Select voice ${index + 1}`} aria-pressed={selectedVoice === index}
          style={{ '--voice': `rgb(${color.slice(0, 3).join(' ')})` } as CSSProperties}
          title={`Voice ${index + 1} · Envelope and source`}
          onClick={() => onSelect(selectedVoice === index ? null : index)}>
          <span>V{index + 1}</span><span className="meter"><i /></span><span className="voice-source">—</span>
        </button>
      ))}
    </div>
    <div className="inspector-selection">
      <strong>{selectedVoice === null ? 'All voices' : `Voice ${selectedVoice + 1}`}</strong>
      {selectedVoice === null ? <span>Envelope levels · 32 kHz</span> :
        <dl>{['Source', 'BRR', 'Pitch', 'Envelope'].map(name => <div key={name}><dt>{name}</dt><dd>—</dd></div>)}</dl>}
      {selectedVoice !== null && <button className="locate-brr" ref={locate} onClick={() => {
        if (location.current !== null) onLocate(location.current);
      }}>Locate BRR</button>}
      {onTrace && <button onClick={onTrace}>Trace in ARAM</button>}
    </div>
  </aside>;
}
