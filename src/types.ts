/**
 * Shared TypeScript types for electron-vst-bridge.
 */

export type VstPluginFormat = "VST3" | "Mock"

export interface VstParameterInfo {
    /** Unique numeric parameter ID (VST3 ParamID). */
    id: number
    /** Human-readable parameter name. */
    name: string
    /** Optional unit label (e.g., "dB", "Hz", "%"). */
    units: string
    /** Default normalized value in [0, 1]. */
    defaultValue: number
    /** Current normalized value in [0, 1]. */
    value: number
    /** Number of discrete steps (0 = continuous). */
    stepCount: number
    /** Whether the parameter is read-only (e.g., meter). */
    readOnly: boolean
}

export interface VstPluginDescriptor {
    /** Unique plugin identifier (VST3 FUID hex string or mock ID). */
    id: string
    /** Display name of the plugin. */
    name: string
    /** Vendor / manufacturer name. */
    vendor: string
    /** Plugin version string. */
    version: string
    /** Plugin format. */
    format: VstPluginFormat
    /** Filesystem path to the `.vst3` bundle. */
    path: string
    /** Number of audio input channels. */
    inputChannels: number
    /** Number of audio output channels. */
    outputChannels: number
    /** Whether the plugin provides a native editor GUI. */
    hasEditor: boolean
    /** Optional parameter snapshot discovered during scan. */
    parameters?: VstParameterInfo[]
}

export interface VstInitOptions {
    /** Target sample rate in Hz (e.g., 44100 or 48000). */
    sampleRate: number
    /** Maximum audio block size in frames (e.g., 128, 256, 512, 1024). */
    maxBlockSize: number
    /** Number of input channels to activate. */
    inputChannels?: number
    /** Number of output channels to activate. */
    outputChannels?: number
}

export interface VstMidiEvent {
    /** Sample offset within the preview buffer or block. */
    sampleOffset: number
    /** MIDI status byte (e.g., 0x90 note on, 0x80 note off). */
    status: number
    /** MIDI data byte 1 (note / CC number). */
    data1: number
    /** MIDI data byte 2 (velocity / CC value). */
    data2: number
}

export interface PreviewOptions {
    /** Sample rate of the input buffer in Hz. */
    sampleRate: number
    /** Processing block size in frames (default: 512). */
    blockSize?: number
    /** Optional MIDI events to feed during preview rendering. */
    midiEvents?: VstMidiEvent[]
    /** Number of peak buckets to compute for waveform visualization (default: 128). */
    peakBuckets?: number
}

export interface PreviewResult {
    /** Processed audio channels (de-interleaved Float32Arrays). */
    channels: Float32Array[]
    /** Sample rate of the rendered output. */
    sampleRate: number
    /** Total frames rendered. */
    frameCount: number
    /** Downsampled peak amplitudes per channel in [0, 1] for UI previewing. */
    peaks: number[][]
}

export interface EditorBounds {
    width: number
    height: number
    visible: boolean
}

export interface NativeBackendInfo {
    backend: "vst3-sdk" | "mock-native" | "mock-js"
    version: string
    mock: boolean
    platform: NodeJS.Platform
    arch: string
}

/** Opaque numeric handle to a native plugin instance. */
export type VstInstanceHandle = number

/**
 * Low-level N-API addon contract implemented in C++ (native/src/addon.cpp)
 * and mirrored by the JS fallback when the native binary is not built.
 */
export interface NativeVstAddon {
    getBackendInfo(): NativeBackendInfo
    scanPlugins(dirs?: string[]): Promise<VstPluginDescriptor[]>
    createInstance(pluginId: string, options: VstInitOptions): Promise<VstInstanceHandle>
    destroyInstance(handle: VstInstanceHandle): void
    getParameters(handle: VstInstanceHandle): VstParameterInfo[]
    setParameter(handle: VstInstanceHandle, paramId: number, normalizedValue: number): void
    renderPreview(handle: VstInstanceHandle, inputChannels: Float32Array[], options: PreviewOptions): Promise<PreviewResult>
    openEditor(handle: VstInstanceHandle, parentWindowHandle: Buffer): EditorBounds
    resizeEditor(handle: VstInstanceHandle, width: number, height: number): EditorBounds
    setEditorVisible(handle: VstInstanceHandle, visible: boolean): EditorBounds
    closeEditor(handle: VstInstanceHandle): void
    processBlock(handle: VstInstanceHandle, inputs: Float32Array[], outputs: Float32Array[]): void
}
