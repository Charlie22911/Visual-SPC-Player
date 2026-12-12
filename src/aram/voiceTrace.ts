import { ACTIVITY_BYTES, ARAM_BYTES } from '../audio/protocol';

// Each sparse page starts with its index, followed by one 9-bit mask per byte.
const pageSize = 64;
const pageWords = pageSize + 1;
export const voiceTraceCapacity = 1024 * pageWords;

export function voiceMaskAt(trace: Uint16Array | undefined, address: number): number {
  if (!trace) return 0;
  const page = address >>> 6;
  let low = 0, high = trace.length / pageWords;
  while (low < high) {
    const middle = (low + high) >>> 1;
    if (trace[middle * pageWords] < page) low = middle + 1;
    else high = middle;
  }
  const start = low * pageWords;
  return trace[start] === page ? trace[start + 1 + (address & 63)] : 0;
}

export function mergeVoiceTraces(traces: readonly (Uint16Array | undefined)[]): Uint16Array<ArrayBuffer> | undefined {
  const pages = new Map<number, Uint16Array>();
  for (const trace of traces) if (trace) {
    for (let start = 0; start < trace.length; start += pageWords) {
      const page = trace[start], masks = pages.get(page);
      const incoming = trace.subarray(start + 1, start + pageWords);
      if (masks) for (let i = 0; i < pageSize; ++i) masks[i] |= incoming[i];
      else pages.set(page, incoming.slice());
    }
  }
  if (!pages.size) return undefined;
  const merged = new Uint16Array(pages.size * pageWords);
  let offset = 0;
  for (const page of [...pages.keys()].sort((a, b) => a - b)) {
    merged[offset] = page;
    merged.set(pages.get(page)!, offset + 1);
    offset += pageWords;
  }
  return merged;
}

export function expandVoiceTrace(trace: Uint16Array | undefined, masks: Uint16Array) {
  masks.fill(0);
  if (!trace) return;
  for (let start = 0; start < trace.length; start += pageWords) {
    masks.set(trace.subarray(start + 1, start + pageWords), trace[start] * pageSize);
  }
}

export function describeVoiceAccess(kind: number, endingState?: Uint8Array) {
  const sources = kind >>> 3;
  const names = Array.from({ length: 8 }, (_, i) => sources & (1 << i) ? String(i + 1) : '').filter(Boolean);
  const sourceBase = ARAM_BYTES + ACTIVITY_BYTES + 160;
  const srcn = endingState && names.length ? 'Ending SRCN ' + names.map(name =>
    `V${name}:$${(endingState[sourceBase + (Number(name) - 1) * 16 + 8] ?? 0).toString(16).toUpperCase().padStart(2, '0')}`).join(' ') : '';
  return [names.length ? `DSP voices ${names.join(', ')}` : '', sources & 256 ? 'Shared echo' : '',
    !sources && kind & 7 ? 'Other access' : '', srcn].filter(Boolean).join(' · ') || 'No access';
}
