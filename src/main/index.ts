import type { EditorBounds, NativeBackendInfo, NativeVstAddon, PreviewOptions, PreviewResult, VstInitOptions, VstInstanceHandle, VstParameterInfo, VstPluginDescriptor } from "../types"

export { attachAudioBridgePort } from "./ipc"
export type { MainMessagePort } from "./ipc"

/** Minimal JS fallback used only when the compiled `.node` addon is absent. */
class JsFallbackAddon implements NativeVstAddon {
    private nextHandle = 1
    private gainByHandle = new Map<VstInstanceHandle, number>()

    getBackendInfo(): NativeBackendInfo {
        return {
            backend: "mock-js",
            version: "0.1.0",
            mock: true,
            platform: process.platform,
            arch: process.arch
        }
    }

    async scanPlugins(): Promise<VstPluginDescriptor[]> {
        return []
    }

    async createInstance(): Promise<VstInstanceHandle> {
        const handle = this.nextHandle++
        this.gainByHandle.set(handle, 0.5)
        return handle
    }

    destroyInstance(handle: VstInstanceHandle): void {
        this.gainByHandle.delete(handle)
    }

    getParameters(handle: VstInstanceHandle): VstParameterInfo[] {
        const value = this.gainByHandle.get(handle) ?? 0.5
        return [{ id: 0, name: "Gain", units: "dB", defaultValue: 0.5, value, stepCount: 0, readOnly: false }]
    }

    setParameter(handle: VstInstanceHandle, _paramId: number, value: number): void {
        this.gainByHandle.set(handle, Math.max(0, Math.min(1, value)))
    }

    async renderPreview(handle: VstInstanceHandle, inputs: Float32Array[], options: PreviewOptions): Promise<PreviewResult> {
        const outputs = inputs.map((ch) => new Float32Array(ch.length))
        this.processBlock(handle, inputs, outputs)
        const stride = Math.max(1, Math.floor((outputs[0]?.length ?? 0) / Math.max(1, options.peakBuckets ?? 64)))
        const peaks = outputs.map((ch) => {
            const p: number[] = []
            for (let i = 0; i < ch.length; i += stride) {
                let max = 0
                for (let j = i; j < Math.min(ch.length, i + stride); j++) max = Math.max(max, Math.abs(ch[j]))
                p.push(max)
            }
            return p
        })
        return { channels: outputs, sampleRate: options.sampleRate, frameCount: outputs[0]?.length ?? 0, peaks }
    }

    openEditor(): EditorBounds {
        return { width: 480, height: 320, visible: true }
    }
    resizeEditor(_h: VstInstanceHandle, width: number, height: number): EditorBounds {
        return { width, height, visible: true }
    }
    setEditorVisible(_h: VstInstanceHandle, visible: boolean): EditorBounds {
        return { width: 480, height: 320, visible }
    }
    closeEditor(): void {}

    processBlock(handle: VstInstanceHandle, inputs: Float32Array[], outputs: Float32Array[]): void {
        const gain = (this.gainByHandle.get(handle) ?? 0.5) * 2.0
        for (let c = 0; c < outputs.length; c++) {
            const src = inputs[c] ?? inputs[0]
            if (!src) {
                outputs[c].fill(0)
                continue
            }
            for (let i = 0; i < Math.min(src.length, outputs[c].length); i++) outputs[c][i] = src[i] * gain
        }
    }
}

export function loadNativeAddon(allowJsFallback = true): NativeVstAddon {
    try {
        // eslint-disable-next-line @typescript-eslint/no-var-requires
        return require("bindings")("electron_vst_bridge") as NativeVstAddon
    } catch (err) {
        if (!allowJsFallback) throw err
        return new JsFallbackAddon()
    }
}

/** High-level Node.js / Electron Main-process VST3 host wrapper. */
export class VstHost {
    private readonly addon: NativeVstAddon

    constructor(allowJsFallback = true) {
        this.addon = loadNativeAddon(allowJsFallback)
    }

    getBackendInfo = (): NativeBackendInfo => this.addon.getBackendInfo()
    scanPlugins = (dirs?: string[]): Promise<VstPluginDescriptor[]> => this.addon.scanPlugins(dirs)
    createInstance = (pluginId: string, options: VstInitOptions): Promise<VstInstanceHandle> => this.addon.createInstance(pluginId, options)
    destroyInstance = (handle: VstInstanceHandle): void => this.addon.destroyInstance(handle)
    getParameters = (handle: VstInstanceHandle): VstParameterInfo[] => this.addon.getParameters(handle)
    setParameter = (handle: VstInstanceHandle, paramId: number, value: number): void => this.addon.setParameter(handle, paramId, value)
    renderPreview = (handle: VstInstanceHandle, inputs: Float32Array[], options: PreviewOptions): Promise<PreviewResult> => this.addon.renderPreview(handle, inputs, options)
    openEditor = (handle: VstInstanceHandle, parentWindowHandle: Buffer): EditorBounds => this.addon.openEditor(handle, parentWindowHandle)
    resizeEditor = (handle: VstInstanceHandle, width: number, height: number): EditorBounds => this.addon.resizeEditor(handle, width, height)
    setEditorVisible = (handle: VstInstanceHandle, visible: boolean): EditorBounds => this.addon.setEditorVisible(handle, visible)
    closeEditor = (handle: VstInstanceHandle): void => this.addon.closeEditor(handle)
    processBlock = (handle: VstInstanceHandle, inputs: Float32Array[], outputs: Float32Array[]): void => this.addon.processBlock(handle, inputs, outputs)
}
