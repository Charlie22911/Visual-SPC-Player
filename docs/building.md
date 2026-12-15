# Building and testing

For the native Windows application, use the [Windows build guide](windows.md). The instructions below cover the browser application and WebAssembly core.

## Prerequisites

- Node.js 24 or newer
- pnpm as pinned by `packageManager` in `package.json`
- CMake 3.20 or newer, Ninja, and a C/C++ compiler
- Emscripten 3.1.6 or newer, with `emcmake` on PATH
- Python 3.10 or newer for the embedded source archive
- On Windows, WSL with the native and Emscripten toolchains

The WebAssembly build uses C11 and C++17.

## Install and build

```sh
pnpm install --frozen-lockfile
pnpm build
pnpm dev
```

The build compiles the playback core (`public/spc_core.wasm`) and two versions of the spectrogram analyser (`public/spc_spectrum.wasm` and `public/spc_spectrum_simd.wasm`). It then type-checks the application and emits the static site into `dist/`. To rebuild just the WebAssembly modules and embedded project source archive, run `pnpm build:native`.

The spectrogram uses WebAssembly SIMD for windowing and stereo power calculations when the browser supports it. If SIMD is unavailable or the SIMD module fails to load or validate, the player uses the scalar analyser. Both versions are included in the offline cache and the standalone HTML file.

Use `pnpm preview` or the dependency-free `node scripts/serve-dist.mjs` to serve an existing production build. These generated directories and files are excluded from Git.

To compile the WebAssembly core directly on Linux or inside WSL:

```sh
emcmake cmake -S native -B native/build-wasm -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build native/build-wasm
```

The emulator-only source download in About contains `native/`, `scripts/build-wasm.mjs`, these instructions, provenance, and the project and component notices. Those files are sufficient to rebuild the core without the browser application sources.

## Application and core checks

```sh
pnpm test
pnpm typecheck
pnpm test:wasm
pnpm test:protocol
```

Build native tests in both configurations on Linux or inside WSL. The harness remains active when `NDEBUG` is defined.

```sh
cmake -S native -B native/build-release -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build native/build-release
ctest --test-dir native/build-release --output-on-failure

cmake -S native -B native/build-debug -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build native/build-debug
ctest --test-dir native/build-debug --output-on-failure

pnpm test:parity
```

Run the final parity command from the project folder in your Node.js environment. It compares 32,000 stereo frames against `native/build-release/spc_web_render`; on Windows it runs that executable through WSL.

## Browser checks

Build the standalone file with `pnpm build:single`, install the Playwright browser, and start the production server in a separate terminal:

```sh
pnpm exec playwright install chromium
node scripts/serve-dist.mjs
```

Then run:

```sh
pnpm test:browser
pnpm test:data-views
pnpm test:underlay-layout
pnpm test:waterfall-retention
pnpm test:waterfall
```

The harness defaults to Playwright's Chromium. To test an installed browser, set `SPC_BROWSER_CHANNEL` to a supported channel such as `msedge` or `chrome`. Set `SPC_PREVIEW_URL` to use a different server; the default is `http://127.0.0.1:4173/`.

Screenshots and performance records go into ignored `artifacts/`, or into `SPC_ARTIFACT_DIR` when set. Generated SPC fixtures are created in memory or temporary directories.

| Check | Coverage |
| --- | --- |
| `node scripts/web-parity-smoke.mjs` | Hosted and standalone spectrum, inactive worker shutdown, and fixed layout at desktop and phone sizes |
| `test:browser` | User-gesture playback, track replacement, navigation, responsive layout, HTTP errors, and offline first playback |
| `test:data-views` | Activity, Data, and Change density controls, known byte/bit pixels, voice colors, XOR, and saved settings |
| `test:underlay-layout` | Stable plot geometry and inspection with Byte/Bit backgrounds at desktop, tablet, and phone sizes |
| `test:waterfall-retention` | Live 10-second history and synthetic 240 Hz coverage at each time window |
| `test:waterfall` | Rendering variants, zoom, selected rates, eviction, standalone playback, and touch interaction |
| `test:endurance` | Ten-minute playback; override duration with `SPC_ENDURANCE_MS` |

Phone-size browser checks emulate viewport and touch input. They do not establish compatibility with physical mobile devices or measure a physical 240 Hz display.

## Prepare a release

```sh
pnpm build:release
```

This runs the full build and places `Visual-SPC-Player.html` and `SHA256SUMS` in `release/v<package-version>/`. The HTML embeds all application assets, the complete matching project source, and license texts. Run the relevant checks against that build before attaching the two files to a GitHub release. Source downloads come from the release's matching Git tag.

The build workflow under `.github/workflows/` runs application, native, WebAssembly, protocol, parity, and browser checks and retains the generated HTML as a workflow artifact. The separate **Deploy GitHub Pages** workflow publishes the hosted player when application changes reach `main`. Create GitHub releases separately from the branch build.

Before distributing `dist/` or the HTML, check that the bundle contains no `.spc`, `.wav`, or `.pcm` files.

Run `pnpm build:native` before the unit suite on a clean checkout. The GPU spectrum renderer requires WebGL 2 with floating-point color buffers. **Auto** uses the Canvas renderer when the GPU path is unavailable.
