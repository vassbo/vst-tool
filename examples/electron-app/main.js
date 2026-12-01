const { app, BrowserWindow, ipcMain, MessageChannelMain } = require("electron")
const fs = require("fs")
const path = require("path")
const { VstHost, attachAudioBridgePort } = require("../..")

const workletSource = fs.readFileSync(path.join(__dirname, "..", "..", "dist", "renderer", "worklet-processor.js"), "utf8")

const host = new VstHost()
let mainWindow = null
let detachPort = null

function createWindow() {
    mainWindow = new BrowserWindow({
        width: 820,
        height: 640,
        webPreferences: {
            preload: path.join(__dirname, "preload.js"),
            contextIsolation: true,
            nodeIntegration: false
        }
    })
    mainWindow.loadFile(path.join(__dirname, "index.html"))
}

ipcMain.handle("vst:backend-info", () => host.getBackendInfo())
ipcMain.handle("vst:worklet-source", () => workletSource)
ipcMain.handle("vst:scan", (_e, dirs) => host.scanPlugins(dirs))
ipcMain.handle("vst:create", (_e, pluginId, opts) => host.createInstance(pluginId, opts))
ipcMain.handle("vst:destroy", (_e, handle) => {
    if (detachPort) {
        detachPort()
        detachPort = null
    }
    host.destroyInstance(handle)
})
ipcMain.handle("vst:get-params", (_e, handle) => host.getParameters(handle))
ipcMain.handle("vst:set-param", (_e, handle, paramId, value) => host.setParameter(handle, paramId, value))
ipcMain.handle("vst:open-editor", (_e, handle) => {
    if (!mainWindow) throw new Error("No BrowserWindow available")
    return host.openEditor(handle, mainWindow.getNativeWindowHandle())
})
ipcMain.handle("vst:close-editor", (_e, handle) => host.closeEditor(handle))

// Create a MessageChannelMain and send one port to the renderer's AudioWorklet
ipcMain.on("vst:connect-audio-port", (event, handle) => {
    if (detachPort) {
        detachPort()
        detachPort = null
    }
    const { port1, port2 } = new MessageChannelMain()
    detachPort = attachAudioBridgePort(host, handle, port1)
    event.sender.postMessage("vst:audio-port", null, [port2])
})

app.whenReady().then(createWindow)
app.on("window-all-closed", () => {
    if (detachPort) detachPort()
    if (process.platform !== "darwin") app.quit()
})
