# vst-tools

Native C++ **Node-API (N-API)** toolkit for **Node.js** and **Electron** to discover and inspect VST3 plugins, render offline audio previews, open native editor windows (`HWND` / `NSView`), and bridge real-time audio into **Web Audio** (`AudioContext` / `AudioWorklet`).

## Installation

```bash
npm install vst-tools
```

On install, `vst-tools` automatically:

1. Downloads a prebuilt `.node` binary for your OS/architecture via `prebuild-install` (built by GitHub Actions CI with the Steinberg VST3 SDK), or
2. Falls back to compiling locally with `cmake-js` (which auto-fetches the Steinberg VST3 SDK via CMake `FetchContent`).

## Plain Node.js Usage (No Electron Required)

Plugin discovery, parameter inspection/control, and offline `Float32Array` audio preview rendering work directly in Node.js without Electron:

```ts
import { VstHost } from "vst-tools"

const host = new VstHost()
const plugins = await host.scanPlugins()
console.log(plugins)

const handle = await host.createInstance(plugins[0].id, {
    sampleRate: 48000,
    maxBlockSize: 512
})

const params = host.getParameters(handle)
host.setParameter(handle, params[0].id, 0.75)

const preview = await host.renderPreview(handle, [new Float32Array(4800), new Float32Array(4800)], { sampleRate: 48000, peakBuckets: 64 })
host.destroyInstance(handle)
```

## Electron Usage (Native Editor Window + Web Audio)

Native plugin GUIs (`openEditor`) and real-time Web Audio (`AudioWorklet`) require an Electron desktop window context:

### Main Process

```ts
import { BrowserWindow } from "electron"
import { VstHost, attachAudioBridgePort } from "vst-tools/main"

const host = new VstHost()
// Attach native plugin editor to an Electron BrowserWindow
host.openEditor(handle, mainWindow.getNativeWindowHandle())
```

### Renderer Process (Web Audio)

```ts
import { VstWebAudioNode } from "vst-tools/renderer"

const ctx = new AudioContext({ sampleRate: 48000 })
const vstNode = await VstWebAudioNode.create(ctx, bridgePort, {
    workletModuleUrl: "./worklet-processor.js",
    channels: 2,
    blockSize: 512
})
sourceNode.connect(vstNode.node).connect(ctx.destination)
```

See [docs/architecture-and-platforms.md](docs/architecture-and-platforms.md) for threading, sample rate matching, latency trade-offs, crash boundaries, and Windows/macOS platform notes.
