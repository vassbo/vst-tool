const test = require("node:test")
const assert = require("node:assert/strict")
const { VstHost, attachAudioBridgePort } = require("../dist")

test("VstHost scans, instantiates, updates parameters, and renders preview", async () => {
    const host = new VstHost()
    const info = host.getBackendInfo()
    assert.ok(info.backend)

    const plugins = await host.scanPlugins()
    assert.ok(Array.isArray(plugins))
    const pluginId = plugins[0]?.id ?? "test.fallback.plugin"

    const handle = await host.createInstance(pluginId, {
        sampleRate: 48000,
        maxBlockSize: 512
    })
    assert.ok(handle > 0)

    const params = host.getParameters(handle)
    assert.ok(params.length >= 1)
    host.setParameter(handle, params[0].id, 0.75)

    const input = new Float32Array(128).fill(0.25)
    const preview = await host.renderPreview(handle, [input, input], {
        sampleRate: 48000,
        peakBuckets: 8
    })
    assert.equal(preview.frameCount, 128)
    assert.equal(preview.channels.length, 2)
    assert.ok(Number.isFinite(preview.channels[0][0]))

    const bounds = host.openEditor(handle, Buffer.alloc(8))
    assert.equal(bounds.visible, true)
    host.closeEditor(handle)
    host.destroyInstance(handle)
})

test("attachAudioBridgePort processes transferable Float32Array blocks", async () => {
    const host = new VstHost()
    const plugins = await host.scanPlugins()
    const pluginId = plugins[0]?.id ?? "test.fallback.plugin"
    const handle = await host.createInstance(pluginId, {
        sampleRate: 48000,
        maxBlockSize: 512
    })

    let onMessage = null
    let received = null
    let started = false
    let closed = false

    const fakePort = {
        on(event, fn) {
            if (event === "message") onMessage = fn
        },
        postMessage(msg) {
            received = msg
        },
        start() {
            started = true
        },
        close() {
            closed = true
        }
    }

    const detach = attachAudioBridgePort(host, handle, fakePort)
    assert.equal(started, true)

    const left = new Float32Array(128).fill(0.25)
    const right = new Float32Array(128).fill(-0.25)
    onMessage({ data: { channels: [left.buffer, right.buffer] } })

    assert.ok(received && received.channels.length === 2)
    const outL = new Float32Array(received.channels[0])
    const outR = new Float32Array(received.channels[1])
    assert.equal(outL.length, 128)
    assert.equal(outR.length, 128)
    assert.ok(Number.isFinite(outL[0]) && Number.isFinite(outR[0]))

    detach()
    assert.equal(closed, true)
    host.destroyInstance(handle)
})
