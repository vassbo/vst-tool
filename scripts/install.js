const { spawnSync } = require("child_process")
const { ensureSdk } = require("./ensure-sdk")

function run(cmd, args) {
    const res = spawnSync(cmd, args, { stdio: "inherit", shell: true })
    return res.status === 0
}

// 1. Try downloading a prebuilt native binary (for published releases)
if (run("npx", ["--no-install", "prebuild-install"])) {
    process.exit(0)
}

// 2. Ensure Steinberg VST3 SDK is present before local node-gyp build
ensureSdk()

// 3. Fall back to local node-gyp compilation (no CMake required)
if (run("npx", ["node-gyp", "rebuild"])) {
    process.exit(0)
}

console.warn("[vst-tool] No prebuilt binary found and node-gyp rebuild failed. " + "Falling back to JS mock backend.")
process.exit(0)
