#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace vstbridge {

struct ParameterInfo {
  uint32_t id = 0;
  std::string name;
  std::string units;
  double defaultValue = 0.0;
  double value = 0.0;
  int32_t stepCount = 0;
  bool readOnly = false;
};

struct PluginDescriptor {
  std::string id;
  std::string name;
  std::string vendor;
  std::string version;
  std::string format;  // "VST3" | "Mock"
  std::string path;
  int32_t inputChannels = 2;
  int32_t outputChannels = 2;
  bool hasEditor = false;
  std::vector<ParameterInfo> parameters;
};

struct InitOptions {
  double sampleRate = 48000.0;
  int32_t maxBlockSize = 512;
  int32_t inputChannels = 2;
  int32_t outputChannels = 2;
};

struct MidiEvent {
  int32_t sampleOffset = 0;
  uint8_t status = 0;
  uint8_t data1 = 0;
  uint8_t data2 = 0;
};

struct PreviewOptions {
  double sampleRate = 48000.0;
  int32_t blockSize = 512;
  int32_t peakBuckets = 128;
  std::vector<MidiEvent> midiEvents;
};

struct PreviewResult {
  std::vector<std::vector<float>> channels;
  double sampleRate = 48000.0;
  size_t frameCount = 0;
  std::vector<std::vector<float>> peaks;
};

struct EditorBounds {
  int32_t width = 480;
  int32_t height = 320;
  bool visible = false;
};

struct BackendInfo {
  std::string backend;
  std::string version;
  bool mock = true;
};

using InstanceHandle = uint32_t;

class IVstHostBackend {
 public:
  virtual ~IVstHostBackend() = default;

  virtual BackendInfo getBackendInfo() const = 0;
  virtual std::vector<PluginDescriptor> scanPlugins(
      const std::vector<std::string>& dirs) = 0;
  virtual InstanceHandle createInstance(const std::string& pluginId,
                                        const InitOptions& options) = 0;
  virtual void destroyInstance(InstanceHandle handle) = 0;
  virtual std::vector<ParameterInfo> getParameters(
      InstanceHandle handle) const = 0;
  virtual void setParameter(InstanceHandle handle,
                            uint32_t paramId,
                            double normalizedValue) = 0;
  virtual PreviewResult renderPreview(
      InstanceHandle handle,
      const std::vector<std::vector<float>>& inputChannels,
      const PreviewOptions& options) = 0;
  virtual EditorBounds openEditor(InstanceHandle handle,
                                  void* parentNativeHandle) = 0;
  virtual EditorBounds resizeEditor(InstanceHandle handle,
                                    int32_t width,
                                    int32_t height) = 0;
  virtual EditorBounds setEditorVisible(InstanceHandle handle,
                                        bool visible) = 0;
  virtual void closeEditor(InstanceHandle handle) = 0;
  virtual void processBlock(InstanceHandle handle,
                            const std::vector<const float*>& inputs,
                            const std::vector<float*>& outputs,
                            size_t frameCount) = 0;
};

std::unique_ptr<IVstHostBackend> CreateNativeVst3HostBackend();

}  // namespace vstbridge
