const { contextBridge, ipcRenderer } = require("electron")

contextBridge.exposeInMainWorld("vstApi", {
    getWorkletSource: () => ipcRenderer.invoke("vst:worklet-source"),
    getBackendInfo: () => ipcRenderer.invoke("vst:backend-info"),
    scanPlugins: (dirs) => ipcRenderer.invoke("vst:scan", dirs),
    createInstance: (pluginId, opts) => ipcRenderer.invoke("vst:create", pluginId, opts),
    destroyInstance: (handle) => ipcRenderer.invoke("vst:destroy", handle),
    getParameters: (handle) => ipcRenderer.invoke("vst:get-params", handle),
    setParameter: (handle, paramId, value) => ipcRenderer.invoke("vst:set-param", handle, paramId, value),
    openEditor: (handle) => ipcRenderer.invoke("vst:open-editor", handle),
    closeEditor: (handle) => ipcRenderer.invoke("vst:close-editor", handle),
    connectAudioPort: (handle) => {
        ipcRenderer.once("vst:audio-port", (event) => {
            window.postMessage({ type: "vst:audio-port" }, "*", [event.ports[0]])
        })
        ipcRenderer.send("vst:connect-audio-port", handle)
    }
})
