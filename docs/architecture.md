# Architecture

The application keeps decoding, audio timing, and mutable emulator state off the React thread.

    local SPC file
          |
          v
    React library and transport
          | transferable ArrayBuffer
          v
    AudioWorklet + standalone WebAssembly
          | 32 kHz stereo PCM
          v
    16-tap windowed-sinc resampler -> device output
          |
          +-> copied ARAM, activity, DSP, and voice snapshots
                         |
                         v
                  WebGL 2 / Canvas renderer

The AudioWorklet is the sole owner of the active emulator. Loading prepares a staging instance and commits it after a short fade boundary, so the main thread never reads live emulator storage. Playback state is published through versioned, acknowledged messages. The worklet reuses a bounded pool of transferable snapshot buffers. The engine copies each accepted snapshot into UI-owned storage and immediately returns the transferable, so React never retains a buffer that the worklet can detach.

When the Spectrogram plot is visible, including in Split, a separate bounded PCM pool sends native 32 kHz samples through a direct MessageChannel to a dedicated FFT worker. The worker selects a fixed-memory WebAssembly SIMD or scalar module. Both use KISS FFT, separate left/right Hann transforms, coherent-gain calibration, mean stereo power, and `(Left - Right) / 2` power. Results use transferable credits and are borrowed only during synchronous listeners. No FFT runs in the audio callback or on the React thread. Inactive or hidden views disable the PCM tap and terminate analysis; stale activation epochs cannot restart it.

The spectrogram GPU cache stores linear powers in 32-bit floating-point textures. Frequency projection and causal temporal filtering update only new or invalidated rows. Presentation follows the audio clock at the selected cadence, performs time sampling, then converts power to dBFS and colours. Ring identities, generation checks, and explicit gaps prevent interpolation across missing data or future audio. Graphics storage is bounded; the spectrum path permits up to 384 MiB including its working buffers. Canvas fallback preserves numeric filtering semantics at the device's available rendering rate.

## WebAssembly boundary

`native/web_api.h` defines the stable C ABI. It exposes initialization, prepare/commit, rendering, copied ARAM, drained activity, copied DSP/voice state, frame count, generation, and disposal. The Emscripten target uses fixed 64 MiB memory and has no filesystem or networking dependency.

The state packet is 288 bytes:

- bytes 0-23: ABI version, length, generation, sequence, validity flags, and reserved header fields
- bytes 24-31: native rendered frame count as a little-endian double
- bytes 32-159: all 128 DSP registers
- bytes 160-287: eight 16-byte voice records

## ARAM semantics

The ARAM view contains 65,536 emulator-visible bytes. The final 64 addresses may display the SPC700 IPL ROM overlay when that overlay is active. The copy API cannot mutate emulator state.

The measurement selector offers Activity, Data, and Change density. Activity and Data each have an independent byte/bit choice. Data also has an XOR control. Map presents byte representations at `x = a & 255`, `y = a >> 8`, producing a 256 × 256 image.

Bit representations use a 1,024 × 512 image, including Activity and XOR. Each byte has a 4 × 2 tile at `tileX = (a & 255) * 4`, `tileY = (a >> 8) * 2`. The top row contains bits 7, 6, 5, 4 and the bottom row contains bits 3, 2, 1, 0. Activity remains an address-level measurement and repeats the same access kind across all eight bit positions.

Activity counters cover one bit per ARAM address for reads, writes, and execution since the previous capture. The worklet copies ARAM and drains activity synchronously, without rendering audio between those operations. Each bitmap describes access during the interval ending at its paired ARAM capture; it does not record the value returned by every individual access. Map can retain activity for the selected persistence duration, including overlays on byte and bit maps. Plain Waterfall Activity ORs access kinds over address buckets and time bands. Overlapping channels blend without changing emulation.

**Show bytes underneath** and **Show bits underneath** use background colors at 35% brightness and activity colors at 92% opacity, flattened into opaque pixels. Map retains all access flags from coalesced audio callbacks in the displayed interval and uses its ending ARAM state, with persistence bypassed. Waterfall ORs access kinds over the whole time band and uses the latest byte means or per-bit occupancy fractions in that band. Both Activity representations preserve the same access coverage; selecting a background does not discard intermediate accesses. Palette changes, pause, and zoom rebuild from the stored intervals. Inspection uses the same reduction as the pixels. The shared background setting keeps the portable field name `activityByteBackground`; `activityUnit` selects which background it displays and defaults to `byte` when absent from older settings files.

The ARAM plots and voice/DSP readouts subscribe to presented snapshots through `VisualStream.publish()`. The transport updates its time label directly when the displayed second changes. The live readouts can update without rerendering the app or library. Captures follow the selected 30 Hz, 60 Hz, or display cadence. Visual options such as palette, zoom, and time span operate on existing captures. Selecting or leaving DSP voice activity changes which access details the core collects.

## Memory history and Waterfall

The presentation queue keeps original snapshot payloads intact and creates a separate 24,576-byte access union when combining queued samples. All Activity presentations use this union with the ending ARAM capture to cover the complete displayed interval. Before each stream publication, `MemoryHistory` copies the complete 90,400-byte snapshot and its access union into owned storage. A chronological queue retains every presented state for the maximum 10-second window and the sample at or before its cutoff, preserving the oldest visible XOR baseline. Each record uses 114,976 base payload bytes, allocated lazily. DSP voice activity can add variable-length trace data. At 240 captures per second, this is approximately 275 MB. Expired storage is recycled, with up to two spare buffers retained for cadence jitter; excess buffers are released when the capture rate falls. Each record has a monotonic ID, generation, request ID, native frame count, audible frame count, and predecessor ID. Reset releases payload storage but does not reuse IDs. Consumers retain IDs and resolve records again after eviction.

Waterfall uses audible frames at 32,000 Hz for time. The interval between consecutive continuous samples is `(previous,current]`. A request change, discarded queue data, or an interval longer than 250 ms breaks continuity. Repeated audible timestamps do not add rows; an increasing audible timestamp can add a row even when the native frame count repeats. Failed replacement loads preserve current playback history; successful loads and restarts reset it.

The plot uses integer, half-open address windows. For `C` address buckets, bucket `x` covers `[start + floor(x*span/C), start + floor((x+1)*span/C))`. Buckets partition the visible range exactly. Bits gives each bucket eight horizontal logical pixels, ordered bit 7 through bit 0; other measurements use one pixel per bucket. Zoom stops at one byte per bucket, giving one pixel per bit in Bits. Every vertical pixel represents one time band in all measurements. DPR changes only the displayed canvas resolution. Resizing manual zoom or switching measurements preserves the center and bytes per bucket, while Fit continues to cover all 65,536 addresses.

| Measurement | Address reduction | Time-band reduction |
| --- | --- | --- |
| Activity | OR read/write/execute kinds | OR kinds |
| Activity with bytes underneath | Interval access kinds ORed within the bucket, plus mean ending byte values | OR kinds and latest sampled byte values |
| Activity Bit | OR read/write/execute kinds, repeated over eight horizontal bit positions | OR kinds |
| Activity with bits underneath | Interval access kinds ORed within the bucket, plus ending set fraction for each bit position | OR kinds and latest sampled bit fractions |
| Byte values | Arithmetic mean | Latest sampled value |
| Bits | Fraction set for each bit, ordered 7 through 0 horizontally within each bucket | Latest sampled value |
| Data Byte with XOR | Mean of raw XOR masks (0–255), plus an any-change flag | OR masks at each address across the band before address reduction |
| Data Bit with XOR | Changed fraction for each bit position | OR masks at each address across the band before address reduction |
| Change density | Fraction of covered bytes that differ from the previous capture | Fraction of bytes observed changing at least once in the time band |
| Activity by voice | Union of DSP voice and echo masks in the address bucket | Union across the time band |

During voice tracing, the DSP records a nine-bit source mask per accessed address. Eight bits identify BRR readers and the ninth identifies shared echo accesses. The core drains touched 64-byte pages at capture time. Presentation coalesces source masks with bitwise OR before converting them to colors. The inspector reports SRCN from the capture at the end of the interval.

XOR requires a continuous retained predecessor. Map uses `current[a] ^ previous[a]`, rendered as a byte value or eight changed-bit indicators. Waterfall ORs all available consecutive XOR masks per address within a band before spatial averaging; this retains observed changes that reverse within that band. Changes that reverse between captures cannot be observed. Missing coverage and unavailable baselines use the gap color rather than a valid zero value.

`WaterfallRenderer` keeps a plot-sized surface. WebGL 2 stores numeric rows in a texture ring. The Canvas path shifts completed bands and updates the affected rows. Geometry and measurement changes rebuild from the newest data first in bounded chunks. The processing budget adjusts to the measured display rate without clearing the plot. A single band can exceed the budget. Reduced numeric rows use a 16 MiB LRU cache, keyed by the byte or bit calculation as well as record ID. XOR bands combine raw masks before reduction; evicted predecessors cannot be recovered from cached results. Inspection overlays do not repaint the history canvas.

## Audio

The core renders native 32,000 Hz stereo PCM. A stateful 16-tap, 512-phase windowed-sinc converter produces the browser device rate. At exactly 32,000 Hz, audio passes through directly. Pause and restart transitions use short gain ramps to avoid discontinuities.

## Library and privacy

A selected directory is enumerated recursively when the File System Access API is available. File handles remain lazy until a track is selected, scans report progress and can be canceled, and the library offers folder navigation plus paging for large collections. Other browsers use the standard directory input fallback. Only case-insensitive `.spc` entries enter the library, with stable session/path identifiers and natural path sorting. The service worker verifies and caches one complete content-addressed release; it never adds selected music to its cache.
