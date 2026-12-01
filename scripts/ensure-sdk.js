const { spawnSync } = require("child_process")
const fs = require("fs")
const path = require("path")

const sdkDir = path.join(__dirname, "..", "native", "third_party", "vst3sdk")

function ensureSdk() {
    if (fs.existsSync(path.join(sdkDir, "pluginterfaces"))) {
        return true
    }

    const res = spawnSync("git", ["clone", "--depth", "1", "--recurse-submodules", "--shallow-submodules", "https://github.com/steinbergmedia/vst3sdk.git", sdkDir], { stdio: "inherit", shell: true })
    return res.status === 0
}

if (require.main === module) {
    if (!ensureSdk()) {
        process.exit(1)
    }
}

module.exports = { ensureSdk, sdkDir }
