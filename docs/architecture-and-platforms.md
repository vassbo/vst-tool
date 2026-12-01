# Architecture, Audio Latency & Platform Notes

## 1. Web Audio Bridge: Sample Rate, Buffer Sizing & Latency Trade-offs

Web Audio's `AudioWorkletProcessor.process()` always runs in fixed **128-frame** render quanta on Chromium's real-time audio thread.

- **Sample Rate Matching:**
    - Always create the native VST instance with `sampleRate: audioContext.sampleRate` (typically `44100` or `48000` Hz).
    - If the system audio device changes sample rate, destroy and recreate (or re-`setupProcessing`) the VST instance rather than resampling in JS.
- **Block Size & Ring Buffer Sizing:**
    - `VstWebAudioNode` accumulates 128-frame Web Audio quanta into a power-of-two ring buffer and dispatches transferable `Float32Array` blocks of `blockSize` frames (default: `512`) over `MessagePort` to the Electron Main process's `VstHost.processBlock()`.
    - **Latency Trade-off:**
        - `blockSize = 256` (~5.3 ms at 48 kHz): lower round-trip latency, higher IPC frequency (~187 msgs/sec).
        - `blockSize = 512` (~10.7 ms at 48 kHz): balanced default (~93 msgs/sec).
        - `blockSize = 1024` (~21.3 ms at 48 kHz): lowest CPU/IPC overhead, higher latency.
    - Because `MessagePort` delivery is asynchronous, total round-trip latency is roughly `2 × blockSize` plus OS/IPC scheduling jitter.

## 2. Thread & Crash Boundary Handling

- **Event Loop Isolation:** `scanPlugins`, `createInstance`, and `renderPreview` execute on `Napi::AsyncWorker` threads so slow or heavy plugins never freeze the Electron UI.
- **Third-Party Plugin Crashes:** In-process `.vst3` binaries share the Electron Main process address space. For production apps scanning arbitrary user-installed plugins, run `scanPlugins` inside an Electron `utilityProcess` (or child Node process) so a segfaulting plugin cannot crash the main application.

## 3. Platform Notes (Windows & macOS)

### Windows (`win32-x64`)

- `BrowserWindow.getNativeWindowHandle()` returns a `Buffer` containing an `HWND`.
- `native/src/editor_win.cpp` creates a Win32 `WS_EX_TOOLWINDOW` owned by that `HWND` and passes it to `IPlugView::attached(hwnd, kPlatformTypeHWND)`.
- Default VST3 scan paths: `C:\Program Files\Common Files\VST3` and `%LOCALAPPDATA%\Programs\Common\VST3`.

### macOS (`darwin-x64`, `darwin-arm64`)

- `BrowserWindow.getNativeWindowHandle()` returns a `Buffer` containing an `NSView*`.
- `native/src/editor_mac.mm` dispatches all AppKit `NSWindow`/`NSView` creation, resizing, and teardown onto `dispatch_get_main_queue()` and attaches the child window to the parent `BrowserWindow`.
- Default VST3 scan paths: `/Library/Audio/Plug-Ins/VST3` and `~/Library/Audio/Plug-Ins/VST3`.
- **Code Signing & Notarization:** Loading unsigned third-party `.vst3` bundles in a Hardened Runtime Electron app on macOS requires the `com.apple.security.cs.disable-library-validation` entitlement.
- _Note: macOS runtime windowing behavior is compiled in GitHub Actions macOS CI; interactive GUI verification requires a macOS desktop session._

### Steinberg VST3 SDK Licensing

- When building with `-DVST_BRIDGE_USE_VST3_SDK=ON`, verify your distribution complies with the Steinberg VST3 SDK license terms (dual-licensed under GPLv3 or Steinberg's proprietary VST3 license, depending on the SDK version you check out).
