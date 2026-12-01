/**
 * Renderer-process Web Audio wrapper for connecting an AudioContext
 * to a native VST instance via AudioWorkletNode + MessagePort.
 */

export interface VstWebAudioNodeOptions {
    /** URL or path to the compiled `worklet-processor.js` module. */
    workletModuleUrl: string
    /** Number of audio channels (default: 2). */
    channels?: number
    /** Native VST processing block size in frames (default: 512). */
    blockSize?: number
    /** Ring buffer capacity in frames (default: 4096). */
    ringCapacity?: number
}

export class VstWebAudioNode {
    readonly node: AudioWorkletNode

    private constructor(node: AudioWorkletNode) {
        this.node = node
    }

    static async create(context: AudioContext, bridgePort: MessagePort, options: VstWebAudioNodeOptions): Promise<VstWebAudioNode> {
        await context.audioWorklet.addModule(options.workletModuleUrl)

        const channels = options.channels ?? 2
        const node = new AudioWorkletNode(context, "electron-vst-bridge-processor", {
            numberOfInputs: 1,
            numberOfOutputs: 1,
            outputChannelCount: [channels],
            processorOptions: {
                channels,
                blockSize: options.blockSize ?? 512,
                ringCapacity: options.ringCapacity ?? 4096
            }
        })

        node.port.onmessage = (ev) => {
            if (ev.data?.channels) bridgePort.postMessage(ev.data)
        }
        bridgePort.onmessage = (ev) => {
            if (ev.data?.channels) node.port.postMessage(ev.data)
        }
        return new VstWebAudioNode(node)
    }

    setBypass(bypassed: boolean): void {
        this.node.port.postMessage({ type: "set-bypass", bypassed })
    }

    disconnect(): void {
        this.node.disconnect()
    }
}
