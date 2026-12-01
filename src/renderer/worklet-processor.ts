/**
 * Renderer-side AudioWorkletProcessor with a lock-free-style SPSC ring buffer
 * for bridging Web Audio's 128-frame real-time quantum to the Electron Main
 * process's native VST3 DSP block processor via transferable Float32Arrays.
 *
 * No JSON serialization or per-sample JS IPC calls occur in the audio path.
 */

// Ambient declarations for AudioWorkletGlobalScope
declare class AudioWorkletProcessor {
    readonly port: MessagePort
    process(inputs: Float32Array[][], outputs: Float32Array[][], parameters: Record<string, Float32Array>): boolean
}
declare function registerProcessor(
    name: string,
    processorCtor: new (options?: {
        processorOptions?: {
            channels?: number
            blockSize?: number
            ringCapacity?: number
        }
    }) => AudioWorkletProcessor
): void

class Float32RingBuffer {
    private readonly buf: Float32Array
    private readonly mask: number
    private readIdx = 0
    private writeIdx = 0

    constructor(minCapacity: number) {
        let cap = 1
        while (cap < minCapacity) cap <<= 1
        this.buf = new Float32Array(cap)
        this.mask = cap - 1
    }

    availableRead(): number {
        return this.writeIdx - this.readIdx
    }

    availableWrite(): number {
        return this.buf.length - this.availableRead()
    }

    write(src: Float32Array): number {
        const n = Math.min(src.length, this.availableWrite())
        for (let i = 0; i < n; i++) {
            this.buf[(this.writeIdx + i) & this.mask] = src[i]
        }
        this.writeIdx += n
        return n
    }

    read(dst: Float32Array): number {
        const n = Math.min(dst.length, this.availableRead())
        for (let i = 0; i < n; i++) {
            dst[i] = this.buf[(this.readIdx + i) & this.mask]
        }
        if (n < dst.length) {
            dst.fill(0, n)
        }
        this.readIdx += n
        return n
    }
}

class VstBridgeWorkletProcessor extends AudioWorkletProcessor {
    private readonly channels: number
    private readonly blockSize: number
    private readonly inRings: Float32RingBuffer[]
    private readonly outRings: Float32RingBuffer[]
    private bypassed = false

    constructor(options?: {
        processorOptions?: {
            channels?: number
            blockSize?: number
            ringCapacity?: number
        }
    }) {
        super()
        const opts = options?.processorOptions ?? {}
        this.channels = Math.max(1, opts.channels ?? 2)
        this.blockSize = Math.max(128, opts.blockSize ?? 512)
        const ringCap = Math.max(this.blockSize * 4, opts.ringCapacity ?? 4096)

        this.inRings = Array.from({ length: this.channels }, () => new Float32RingBuffer(ringCap))
        this.outRings = Array.from({ length: this.channels }, () => new Float32RingBuffer(ringCap))

        this.port.onmessage = (ev: MessageEvent) => {
            const msg = ev.data
            if (msg?.channels) {
                const processed: Array<Float32Array | ArrayBuffer> = msg.channels
                for (let c = 0; c < this.channels && c < processed.length; c++) {
                    const ch = processed[c]
                    const f32 = ch instanceof Float32Array ? ch : new Float32Array(ch)
                    this.outRings[c].write(f32)
                }
            } else if (msg?.type === "set-bypass") {
                this.bypassed = Boolean(msg.bypassed)
            }
        }
    }

    process(inputs: Float32Array[][], outputs: Float32Array[][]): boolean {
        const input = inputs[0]
        const output = outputs[0]
        if (!output || output.length === 0) return true

        if (this.bypassed) {
            for (let c = 0; c < output.length; c++) {
                const src = input?.[c] ?? input?.[0]
                if (src) output[c].set(src)
                else output[c].fill(0)
            }
            return true
        }

        // 1. Push incoming 128-frame Web Audio quantum into input ring buffers
        for (let c = 0; c < this.channels; c++) {
            const src = input?.[c] ?? input?.[0]
            if (src) {
                this.inRings[c].write(src)
            }
        }

        // 2. When a full VST block is ready, transfer it as zero-copy ArrayBuffers
        if (this.inRings[0].availableRead() >= this.blockSize) {
            const buffers: ArrayBuffer[] = []
            for (let c = 0; c < this.channels; c++) {
                const block = new Float32Array(this.blockSize)
                this.inRings[c].read(block)
                buffers.push(block.buffer)
            }
            this.port.postMessage({ channels: buffers }, buffers)
        }

        // 3. Pull processed audio from output ring buffers
        const frames = output[0].length
        if (this.outRings[0].availableRead() >= frames) {
            for (let c = 0; c < output.length; c++) {
                const ring = this.outRings[c] ?? this.outRings[0]
                ring.read(output[c])
            }
        } else {
            for (let c = 0; c < output.length; c++) {
                output[c].fill(0)
            }
        }

        return true
    }
}

registerProcessor("electron-vst-bridge-processor", VstBridgeWorkletProcessor)
