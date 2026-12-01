const backendEl = document.getElementById("backend")
const selectEl = document.getElementById("plugin-select")
const paramsEl = document.getElementById("params")
const statusEl = document.getElementById("status")
const btnRescan = document.getElementById("btn-rescan")
const btnEditor = document.getElementById("btn-editor")
const btnAudio = document.getElementById("btn-audio")
const canvas = document.getElementById("waveform")
const ctx2d = canvas.getContext("2d")

let plugins = []
let activeHandle = null
let editorOpen = false
let audioCtx = null
let oscNode = null
let workletNode = null
let analyserNode = null
let rafId = null

function setStatus(msg) {
    statusEl.textContent = msg
}

async function scan() {
    selectEl.innerHTML = '<option value="">Scanning...</option>'
    plugins = await window.vstApi.scanPlugins()
    selectEl.innerHTML = ""
    if (!plugins.length) {
        selectEl.innerHTML = '<option value="">No VST3 plugins found</option>'
        setStatus("No VST3 plugins found in standard VST3 folders.")
        return
    }
    plugins.forEach((p) => {
        const opt = document.createElement("option")
        opt.value = p.id
        opt.textContent = `${p.name} (${p.vendor})`
        selectEl.appendChild(opt)
    })
    await selectPlugin(plugins[0].id)
}

async function selectPlugin(pluginId) {
    stopWebAudio()
    if (activeHandle) {
        if (editorOpen) {
            await window.vstApi.closeEditor(activeHandle)
            editorOpen = false
            btnEditor.textContent = "Open Native Editor"
        }
        await window.vstApi.destroyInstance(activeHandle)
        activeHandle = null
    }
    if (!pluginId) return

    activeHandle = await window.vstApi.createInstance(pluginId, {
        sampleRate: 48000,
        maxBlockSize: 512
    })
    btnEditor.disabled = false
    btnAudio.disabled = false

    const params = await window.vstApi.getParameters(activeHandle)
    paramsEl.innerHTML = ""
    params.forEach((p) => {
        const label = document.createElement("label")
        label.textContent = `${p.name}: `
        const input = document.createElement("input")
        input.type = "range"
        input.dataset.paramId = String(p.id)
        input.min = "0"
        input.max = "1"
        input.step = p.stepCount === 1 ? "1" : "0.01"
        input.value = String(p.value)
        input.addEventListener("input", () => {
            window.vstApi.setParameter(activeHandle, p.id, Number(input.value))
        })
        label.appendChild(input)
        paramsEl.appendChild(label)
    })
    setStatus(`Loaded plugin (handle ${activeHandle}). Ready for native editor or Web Audio.`)
}

// Sync parameter changes made inside the native VST editor back to the app sliders
setInterval(async () => {
    if (!activeHandle || !editorOpen) return
    const params = await window.vstApi.getParameters(activeHandle)
    for (const p of params) {
        const input = paramsEl.querySelector(`input[data-param-id="${p.id}"]`)
        if (input && document.activeElement !== input) {
            input.value = String(p.value)
        }
    }
}, 150)

async function startWebAudio() {
    if (!activeHandle) return
    audioCtx = new AudioContext({ sampleRate: 48000 })
    await audioCtx.resume()
    const workletSource = await window.vstApi.getWorkletSource()
    const workletUrl = URL.createObjectURL(new Blob([workletSource], { type: "application/javascript" }))
    await audioCtx.audioWorklet.addModule(workletUrl)
    URL.revokeObjectURL(workletUrl)

    const bridgePort = await new Promise((resolve) => {
        const onMsg = (ev) => {
            if (ev.data?.type === "vst:audio-port" && ev.ports[0]) {
                window.removeEventListener("message", onMsg)
                resolve(ev.ports[0])
            }
        }
        window.addEventListener("message", onMsg)
        window.vstApi.connectAudioPort(activeHandle)
    })
    workletNode = new AudioWorkletNode(audioCtx, "electron-vst-bridge-processor", {
        numberOfInputs: 1,
        numberOfOutputs: 1,
        outputChannelCount: [2],
        processorOptions: { channels: 2, blockSize: 512, ringCapacity: 4096 }
    })
    workletNode.port.onmessage = (ev) => {
        if (ev.data?.channels) bridgePort.postMessage(ev.data)
    }
    bridgePort.onmessage = (ev) => {
        if (ev.data?.channels) workletNode.port.postMessage(ev.data)
    }

    oscNode = audioCtx.createOscillator()
    oscNode.type = "sawtooth"
    oscNode.frequency.value = 220
    const gain = audioCtx.createGain()
    gain.gain.value = 0.15

    analyserNode = audioCtx.createAnalyser()
    analyserNode.fftSize = 1024

    oscNode.connect(gain).connect(workletNode).connect(analyserNode).connect(audioCtx.destination)
    oscNode.start()
    btnAudio.textContent = "Stop Test Tone"
    btnAudio.classList.add("active")
    setStatus("Playing 220 Hz sawtooth through AudioWorklet -> native VST3.")
    drawLiveWaveform()
}

function drawLiveWaveform() {
    if (!analyserNode) return
    const buf = new Float32Array(analyserNode.fftSize)
    const render = () => {
        if (!analyserNode) return
        analyserNode.getFloatTimeDomainData(buf)
        ctx2d.clearRect(0, 0, canvas.width, canvas.height)
        ctx2d.strokeStyle = "#a1a1aa"
        ctx2d.lineWidth = 1.5
        ctx2d.beginPath()
        const step = canvas.width / buf.length
        for (let i = 0; i < buf.length; i++) {
            const y = (0.5 - buf[i] * 0.45) * canvas.height
            if (i === 0) ctx2d.moveTo(0, y)
            else ctx2d.lineTo(i * step, y)
        }
        ctx2d.stroke()
        rafId = requestAnimationFrame(render)
    }
    rafId = requestAnimationFrame(render)
}

function stopWebAudio() {
    if (rafId) {
        cancelAnimationFrame(rafId)
        rafId = null
    }
    analyserNode = null
    ctx2d.clearRect(0, 0, canvas.width, canvas.height)
    if (oscNode) {
        try {
            oscNode.stop()
        } catch {}
        oscNode.disconnect()
        oscNode = null
    }
    if (workletNode) {
        workletNode.disconnect()
        workletNode = null
    }
    if (audioCtx) {
        audioCtx.close()
        audioCtx = null
    }
    btnAudio.textContent = "Play Test Tone"
    btnAudio.classList.remove("active")
}

selectEl.addEventListener("change", () => selectPlugin(selectEl.value))
btnRescan.addEventListener("click", scan)

btnEditor.addEventListener("click", async () => {
    if (!activeHandle) return
    if (!editorOpen) {
        await window.vstApi.openEditor(activeHandle)
        editorOpen = true
        btnEditor.textContent = "Close Native Editor"
        setStatus("Native editor window opened.")
    } else {
        await window.vstApi.closeEditor(activeHandle)
        editorOpen = false
        btnEditor.textContent = "Open Native Editor"
        setStatus("Native editor window closed.")
    }
})

btnAudio.addEventListener("click", async () => {
    if (audioCtx) {
        stopWebAudio()
        setStatus("Web Audio stopped.")
    } else {
        try {
            await startWebAudio()
        } catch (err) {
            setStatus(`Audio error: ${err.message}`)
        }
    }
})

window.vstApi.getBackendInfo().then((info) => {
    backendEl.textContent = `Backend: ${info.backend} v${info.version} (${info.platform}/${info.arch})`
    scan()
})
