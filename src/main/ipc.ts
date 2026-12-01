import type { VstInstanceHandle } from "../types"
import type { VstHost } from "./index"

export interface MainMessagePort {
    on(event: "message", listener: (ev: { data: { channels?: Array<ArrayBuffer | ArrayBufferView> } }) => void): void
    postMessage(message: { channels: Float32Array[] }): void
    start(): void
    close(): void
}

function toFloat32Array(chunk: ArrayBuffer | ArrayBufferView): Float32Array {
    if (chunk instanceof Float32Array) return chunk
    if (ArrayBuffer.isView(chunk)) {
        return new Float32Array(chunk.buffer, chunk.byteOffset, Math.floor(chunk.byteLength / 4))
    }
    return new Float32Array(chunk)
}

/**
 * Attaches an Electron MessagePortMain to a native VST instance so incoming
 * Float32Array audio blocks from the Renderer's AudioWorkletProcessor are
 * processed by `host.processBlock` and returned immediately.
 */
export function attachAudioBridgePort(host: VstHost, handle: VstInstanceHandle, port: MainMessagePort): () => void {
    let closed = false

    port.on("message", (ev) => {
        if (closed) return
        const rawChannels = ev.data?.channels
        if (!Array.isArray(rawChannels) || rawChannels.length === 0) return

        const inputs = rawChannels.map(toFloat32Array)
        const outputs = inputs.map((ch) => new Float32Array(ch.length))

        try {
            host.processBlock(handle, inputs, outputs)
            port.postMessage({ channels: outputs })
        } catch {
            port.postMessage({ channels: outputs })
        }
    })

    port.start()

    return () => {
        closed = true
        port.close()
    }
}
