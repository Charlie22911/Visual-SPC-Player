import AnalysisWorker from './analysis.worker.ts?worker&inline';
import { decodeStandaloneWasm, getStandaloneAssets } from '../standalone';
import type { SpectrumFrame, SpectrumOptions, SpectrumStats, SpectrumWorkerEvent } from './types';

async function readModule(simd: boolean) {
  const assets = getStandaloneAssets();
  if (assets) {
    const embedded = simd ? assets.spectrumSimdWasmBase64 : assets.spectrumWasmBase64;
    if (!embedded) throw new Error('Missing embedded spectrum analyser');
    return decodeStandaloneWasm(embedded);
  }
  const response = await fetch(new URL(simd ? 'spc_spectrum_simd.wasm' : 'spc_spectrum.wasm', document.baseURI));
  if (!response.ok || response.headers.get('content-type')?.includes('text/html')) throw new Error('Could not load the spectrum analyser');
  return response.arrayBuffer();
}

export async function loadSpectrumWasm() {
  // (module (func (result v128) (i8x16.splat (i32.const 0))))
  const probe = Uint8Array.of(0,97,115,109,1,0,0,0,1,5,1,96,0,1,123,3,2,1,0,10,8,1,6,0,65,0,253,15,11);
  if (WebAssembly.validate(probe)) {
    try {
      const bytes = await readModule(true);
      if (WebAssembly.validate(bytes)) return { bytes, kernel: 'simd' as const };
    } catch { /* The optional module may be unavailable on an older offline installation. */ }
  }
  return { bytes: await readModule(false), kernel: 'scalar' as const };
}

let wasmBytes: ReturnType<typeof loadSpectrumWasm> | null = null;
const loadWasm = () => wasmBytes ??= loadSpectrumWasm().catch((error) => { wasmBytes = null; throw error; });

export class SpectrumAnalysisClient {
  private worker: Worker | null = null;
  private options: SpectrumOptions | null = null;
  private counters: SpectrumStats = { kernel: null, active: false, epoch: 0, analysed: 0, dropped: 0, pcmDropped: 0, packets: 0, delivered: 0, errors: 0 };
  constructor(private connect: (epoch: number, port: MessagePort | null) => void,
    private frame: (frame: SpectrumFrame) => void, private error: (message: string) => void) {}

  configure(options: SpectrumOptions | null) {
    if (options && this.options?.fftSize === options.fftSize && this.options.hopSize === options.hopSize) return;
    if (!options && !this.options) return;
    this.options = options ? { ...options } : null;
    const epoch = ++this.counters.epoch;
    this.connect(epoch, null);
    this.worker?.terminate();
    this.worker = null;
    this.counters.active = options !== null;
    this.counters.kernel = null;
    if (options) {
      this.counters.analysed = this.counters.dropped = this.counters.pcmDropped = 0;
      this.counters.packets = this.counters.delivered = 0;
    }
    if (options) void this.start(epoch, options);
  }
  stats(): SpectrumStats { return { ...this.counters }; }
  dispose() { this.configure(null); }

  private async start(epoch: number, options: SpectrumOptions) {
    try {
      const module = await loadWasm();
      if (epoch !== this.counters.epoch || !this.options) return;
      const bytes = module.bytes.slice(0);
      const worker = new AnalysisWorker();
      const channel = new MessageChannel();
      this.worker = worker;
      worker.onerror = () => this.fail(epoch, 'The spectrum analyser stopped unexpectedly');
      worker.onmessage = (event: MessageEvent<SpectrumWorkerEvent>) => {
        const result = event.data;
        if (result.epoch !== this.counters.epoch || this.worker !== worker) return;
        if (result.type === 'error') { this.fail(epoch, result.message); return; }
        if (result.type === 'ready') { this.counters.kernel = module.kernel; return; }
        if (result.type === 'stats') {
          this.counters.analysed = result.analysed;
          this.counters.dropped = result.dropped;
          this.counters.pcmDropped = result.pcmDropped;
          this.counters.packets = result.packets;
        }
        if (result.type !== 'frame') return;
        this.counters.analysed = Math.max(this.counters.analysed, result.sequence);
        ++this.counters.delivered;
        try {
          this.frame({ epoch: result.epoch, generation: result.generation, sequence: result.sequence,
            segment: result.segment, nativeFrame: result.nativeFrame, bins: result.bins, values: new Float32Array(result.buffer) });
        } finally {
          if (this.worker === worker) worker.postMessage({ type: 'recycle', epoch, buffer: result.buffer }, [result.buffer]);
        }
      };
      worker.postMessage({ type: 'init', epoch, ...options, wasm: bytes, port: channel.port1 }, [bytes, channel.port1]);
      this.connect(epoch, channel.port2);
    } catch (error) { this.fail(epoch, error instanceof Error ? error.message : String(error)); }
  }
  private fail(epoch: number, message: string) {
    if (epoch !== this.counters.epoch) return;
    ++this.counters.errors;
    this.configure(null);
    this.error(message);
  }
}
