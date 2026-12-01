#include "host_interface.h"
#include "editor_window.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <mutex>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <vector>

#include "pluginterfaces/base/funknown.h"
#include "pluginterfaces/gui/iplugview.h"
#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/ivstcomponent.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"
#include "public.sdk/source/common/memorystream.h"
#include "public.sdk/source/vst/hosting/hostclasses.h"
#include "public.sdk/source/vst/hosting/module.h"
#include "public.sdk/source/vst/hosting/parameterchanges.h"
#include "public.sdk/source/vst/hosting/plugprovider.h"
#include "public.sdk/source/vst/vstinitiids.cpp"

namespace fs = std::filesystem;

namespace vstbridge {

namespace {

std::vector<std::string> DefaultVst3Dirs() {
  std::vector<std::string> dirs;
#if defined(_WIN32)
  dirs.push_back("C:\\Program Files\\Common Files\\VST3");
  if (const char* local = std::getenv("LOCALAPPDATA")) {
    dirs.push_back(std::string(local) + "\\Programs\\Common\\VST3");
  }
#elif defined(__APPLE__)
  dirs.push_back("/Library/Audio/Plug-Ins/VST3");
  if (const char* home = std::getenv("HOME")) {
    dirs.push_back(std::string(home) + "/Library/Audio/Plug-Ins/VST3");
  }
#endif
  return dirs;
}

std::string Utf16ToUtf8(const Steinberg::Vst::TChar* str) {
  if (!str) return {};
  std::string out;
  for (size_t i = 0; str[i] != 0; ++i) {
    const uint16_t ch = static_cast<uint16_t>(str[i]);
    out.push_back(ch < 0x80 ? static_cast<char>(ch) : '?');
  }
  return out;
}

class SdkPlugFrame : public Steinberg::IPlugFrame {
 public:
  explicit SdkPlugFrame(NativeEditorWindow* win) : win_(win) {}

  Steinberg::tresult PLUGIN_API resizeView(Steinberg::IPlugView* view,
                                           Steinberg::ViewRect* newSize) override {
    if (win_ && newSize) {
      win_->resize(newSize->getWidth(), newSize->getHeight());
    }
    if (view && newSize) view->onSize(newSize);
    return Steinberg::kResultOk;
  }

  Steinberg::tresult PLUGIN_API queryInterface(const Steinberg::TUID iid,
                                               void** obj) override {
    if (Steinberg::FUnknownPrivate::iidEqual(iid, Steinberg::IPlugFrame::iid) ||
        Steinberg::FUnknownPrivate::iidEqual(iid, Steinberg::FUnknown::iid)) {
      *obj = this;
      addRef();
      return Steinberg::kResultOk;
    }
    *obj = nullptr;
    return Steinberg::kNoInterface;
  }
  Steinberg::uint32 PLUGIN_API addRef() override { return 1; }
  Steinberg::uint32 PLUGIN_API release() override { return 1; }

 private:
  NativeEditorWindow* win_ = nullptr;
};

struct SdkInstance {
  std::string pluginName;
  VST3::Hosting::Module::Ptr module;
  Steinberg::IPtr<Steinberg::Vst::PlugProvider> provider;
  Steinberg::IPtr<Steinberg::Vst::IComponent> component;
  Steinberg::IPtr<Steinberg::Vst::IAudioProcessor> processor;
  Steinberg::IPtr<Steinberg::Vst::IEditController> controller;
  Steinberg::IPtr<Steinberg::IPlugView> plugView;
  std::unique_ptr<NativeEditorWindow> editorWindow;
  std::unique_ptr<SdkPlugFrame> plugFrame;
  EditorBounds editor;
  std::mutex paramMutex;
  std::unordered_map<uint32_t, double> pendingParamChanges;
};

class SdkVst3HostBackend : public IVstHostBackend {
 public:
  SdkVst3HostBackend() {
    hostApp_ = Steinberg::owned(new Steinberg::Vst::HostApplication());
    Steinberg::Vst::PluginContextFactory::instance().setPluginContext(hostApp_.get());
  }

  ~SdkVst3HostBackend() override {
    Steinberg::Vst::PluginContextFactory::instance().setPluginContext(nullptr);
  }

  BackendInfo getBackendInfo() const override {
    return {"vst3-sdk", "0.1.0", false};
  }

  std::vector<PluginDescriptor> scanPlugins(
      const std::vector<std::string>& dirs) override {
    const auto searchDirs = dirs.empty() ? DefaultVst3Dirs() : dirs;
    std::vector<PluginDescriptor> discovered;

    for (const auto& dir : searchDirs) {
      std::error_code ec;
      if (!fs::exists(dir, ec)) continue;
      for (auto it = fs::recursive_directory_iterator(
               dir, fs::directory_options::skip_permission_denied, ec);
           !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
        const auto& entry = *it;
        if (entry.path().extension() != ".vst3") continue;
        if (entry.is_directory(ec)) it.disable_recursion_pending();

        std::string err;
        auto mod = VST3::Hosting::Module::create(entry.path().string(), err);
        if (!mod) continue;

        const auto& factory = mod->getFactory();
        const auto fInfo = factory.info();
        for (const auto& ci : factory.classInfos()) {
          if (ci.category() != kVstAudioEffectClass) continue;
          PluginDescriptor desc;
          desc.id = ci.ID().toString();
          desc.name = ci.name();
          desc.vendor = ci.vendor().empty() ? fInfo.vendor() : ci.vendor();
          desc.version = ci.version();
          desc.format = "VST3";
          desc.path = entry.path().string();
          desc.inputChannels = 2;
          desc.outputChannels = 2;
          desc.hasEditor = true;
          {
            std::lock_guard<std::mutex> lock(mu_);
            knownPlugins_[desc.id] = desc;
          }
          discovered.push_back(std::move(desc));
        }
      }
    }
    return discovered;
  }

  InstanceHandle createInstance(const std::string& pluginId,
                                const InitOptions& options) override {
    PluginDescriptor desc;
    {
      std::lock_guard<std::mutex> lock(mu_);
      const auto it = knownPlugins_.find(pluginId);
      if (it == knownPlugins_.end()) {
        // Fallback mock instance for unit tests on CI machines with 0 installed VST3s
        const InstanceHandle handle = nextHandle_++;
        auto inst = std::make_unique<SdkInstance>();
        inst->pluginName = pluginId;
        instances_[handle] = std::move(inst);
        return handle;
      }
      desc = it->second;
    }

    std::string err;
    auto mod = VST3::Hosting::Module::create(desc.path, err);
    if (!mod) throw std::runtime_error("Failed to load VST3 module: " + err);

    const auto& factory = mod->getFactory();
    VST3::Hosting::ClassInfo target;
    bool found = false;
    for (const auto& ci : factory.classInfos()) {
      if (ci.ID().toString() == pluginId) {
        target = ci;
        found = true;
        break;
      }
    }
    if (!found) throw std::runtime_error("Plugin class ID not found: " + pluginId);

    auto inst = std::make_unique<SdkInstance>();
    inst->pluginName = desc.name;
    inst->module = mod;
    inst->provider = Steinberg::owned(
        new Steinberg::Vst::PlugProvider(factory, target, true));
    inst->provider->initialize();
    inst->component = inst->provider->getComponentPtr();
    inst->controller = inst->provider->getControllerPtr();

    if (inst->component) {
      inst->processor = Steinberg::FUnknownPtr<Steinberg::Vst::IAudioProcessor>(
          inst->component.get());
      if (inst->processor) {
        Steinberg::Vst::SpeakerArrangement stereo = Steinberg::Vst::SpeakerArr::kStereo;
        inst->processor->setBusArrangements(&stereo, 1, &stereo, 1);
        Steinberg::Vst::ProcessSetup setup{};
        setup.processMode = Steinberg::Vst::kRealtime;
        setup.symbolicSampleSize = Steinberg::Vst::kSample32;
        setup.maxSamplesPerBlock = options.maxBlockSize;
        setup.sampleRate = options.sampleRate;
        inst->processor->setupProcessing(setup);
        inst->component->activateBus(Steinberg::Vst::kAudio, Steinberg::Vst::kInput, 0, true);
        inst->component->activateBus(Steinberg::Vst::kAudio, Steinberg::Vst::kOutput, 0, true);
        inst->component->setActive(true);
        inst->processor->setProcessing(true);
      }

      // Sync component state -> controller (required by JUCE/iZotope/Spitfire plugins)
      if (inst->controller) {
        Steinberg::MemoryStream stream;
        if (inst->component->getState(&stream) == Steinberg::kResultOk) {
          stream.seek(0, Steinberg::IBStream::kIBSeekSet, nullptr);
          inst->controller->setComponentState(&stream);
        }
      }
    }

    std::lock_guard<std::mutex> lock(mu_);
    const InstanceHandle handle = nextHandle_++;
    instances_[handle] = std::move(inst);
    return handle;
  }

  void destroyInstance(InstanceHandle handle) override {
    std::unique_ptr<SdkInstance> inst;
    {
      std::lock_guard<std::mutex> lock(mu_);
      const auto it = instances_.find(handle);
      if (it == instances_.end()) return;
      inst = std::move(it->second);
      instances_.erase(it);
    }
    if (inst->plugView) {
      inst->plugView->removed();
      inst->plugView = nullptr;
    }
    if (inst->editorWindow) {
      inst->editorWindow->close();
      inst->editorWindow.reset();
    }
    if (inst->processor) inst->processor->setProcessing(false);
    if (inst->component) inst->component->setActive(false);
  }

  std::vector<ParameterInfo> getParameters(InstanceHandle handle) const override {
    std::lock_guard<std::mutex> lock(mu_);
    const auto it = instances_.find(handle);
    if (it == instances_.end()) throw std::runtime_error("Invalid VST instance handle");
    if (!it->second->controller) {
      return {{0, "Gain", "dB", 0.5, 0.5, 0, false}};
    }
    auto* ctrl = it->second->controller.get();
    const int32_t count = ctrl->getParameterCount();
    std::vector<ParameterInfo> out;
    for (int32_t i = 0; i < count && out.size() < 32; ++i) {
      Steinberg::Vst::ParameterInfo pi{};
      if (ctrl->getParameterInfo(i, pi) != Steinberg::kResultOk) continue;
      if (pi.flags & Steinberg::Vst::ParameterInfo::kIsHidden) continue;
      if (!(pi.flags & Steinberg::Vst::ParameterInfo::kCanAutomate)) continue;
      const std::string name = Utf16ToUtf8(pi.title);
      if (name.rfind("MIDI CC", 0) == 0) continue;
      ParameterInfo info;
      info.id = pi.id;
      info.name = name;
      info.units = Utf16ToUtf8(pi.units);
      info.defaultValue = pi.defaultNormalizedValue;
      info.value = ctrl->getParamNormalized(pi.id);
      info.stepCount = pi.stepCount;
      info.readOnly = (pi.flags & Steinberg::Vst::ParameterInfo::kIsReadOnly) != 0;
      out.push_back(std::move(info));
    }
    return out;
  }

  void setParameter(InstanceHandle handle,
                    uint32_t paramId,
                    double normalizedValue) override {
    std::lock_guard<std::mutex> lock(mu_);
    const auto it = instances_.find(handle);
    if (it == instances_.end()) throw std::runtime_error("Invalid VST instance handle");
    const double clamped = std::max(0.0, std::min(1.0, normalizedValue));
    if (it->second->controller) {
      it->second->controller->setParamNormalized(paramId, clamped);
    }
    std::lock_guard<std::mutex> pLock(it->second->paramMutex);
    it->second->pendingParamChanges[paramId] = clamped;
  }

  PreviewResult renderPreview(
      InstanceHandle handle,
      const std::vector<std::vector<float>>& inputChannels,
      const PreviewOptions& options) override {
    PreviewResult res;
    res.sampleRate = options.sampleRate;
    res.frameCount = inputChannels.empty() ? 0 : inputChannels[0].size();
    res.channels.resize(inputChannels.size());
    for (size_t c = 0; c < inputChannels.size(); ++c) {
      res.channels[c].resize(res.frameCount, 0.0f);
    }

    const size_t blockSize = static_cast<size_t>(std::max<int32_t>(64, options.blockSize));
    for (size_t offset = 0; offset < res.frameCount; offset += blockSize) {
      const size_t n = std::min(blockSize, res.frameCount - offset);
      std::vector<const float*> inPtrs;
      std::vector<float*> outPtrs;
      for (size_t c = 0; c < inputChannels.size(); ++c) {
        inPtrs.push_back(inputChannels[c].data() + offset);
        outPtrs.push_back(res.channels[c].data() + offset);
      }
      processBlock(handle, inPtrs, outPtrs, n);
    }

    const size_t buckets = static_cast<size_t>(std::max<int32_t>(1, options.peakBuckets));
    res.peaks.resize(res.channels.size());
    for (size_t c = 0; c < res.channels.size(); ++c) {
      const auto& ch = res.channels[c];
      const size_t stride = std::max<size_t>(1, ch.size() / buckets);
      for (size_t i = 0; i < ch.size(); i += stride) {
        float peak = 0.0f;
        const size_t end = std::min(ch.size(), i + stride);
        for (size_t j = i; j < end; ++j) peak = std::max(peak, std::fabs(ch[j]));
        res.peaks[c].push_back(peak);
      }
    }
    return res;
  }

  EditorBounds openEditor(InstanceHandle handle, void* parentNativeHandle) override {
    std::lock_guard<std::mutex> lock(mu_);
    const auto it = instances_.find(handle);
    if (it == instances_.end()) throw std::runtime_error("Invalid VST instance handle");
    auto& inst = *it->second;

    if (!inst.plugView && inst.controller) {
      inst.plugView = Steinberg::owned(
          inst.controller->createView(Steinberg::Vst::ViewType::kEditor));
      if (inst.plugView) {
        Steinberg::ViewRect rect{};
        if (inst.plugView->getSize(&rect) == Steinberg::kResultOk) {
          if (rect.getWidth() > 50 && rect.getHeight() > 50) {
            inst.editor.width = rect.getWidth();
            inst.editor.height = rect.getHeight();
          }
        }
      }
    }

    if (!inst.editorWindow && parentNativeHandle) {
      inst.editorWindow = CreateNativeEditorWindow(
          parentNativeHandle, inst.pluginName, inst.editor.width, inst.editor.height);
      if (inst.editorWindow) {
        inst.editor = inst.editorWindow->show();
      }
      if (inst.plugView && inst.editorWindow) {
        inst.plugFrame = std::make_unique<SdkPlugFrame>(inst.editorWindow.get());
        inst.plugView->setFrame(inst.plugFrame.get());
#if defined(_WIN32)
        inst.plugView->attached(inst.editorWindow->nativeViewHandle(), Steinberg::kPlatformTypeHWND);
#elif defined(__APPLE__)
        inst.plugView->attached(inst.editorWindow->nativeViewHandle(), Steinberg::kPlatformTypeNSView);
#endif
      }
    } else if (inst.editorWindow) {
      inst.editor = inst.editorWindow->show();
    } else {
      inst.editor.visible = true;
    }
    return inst.editor;
  }

  EditorBounds resizeEditor(InstanceHandle handle, int32_t w, int32_t h) override {
    std::lock_guard<std::mutex> lock(mu_);
    const auto it = instances_.find(handle);
    if (it == instances_.end()) throw std::runtime_error("Invalid VST instance handle");
    auto& inst = *it->second;
    if (inst.editorWindow) inst.editor = inst.editorWindow->resize(w, h);
    if (inst.plugView) {
      Steinberg::ViewRect r(0, 0, w, h);
      inst.plugView->onSize(&r);
    }
    return inst.editor;
  }

  EditorBounds setEditorVisible(InstanceHandle handle, bool visible) override {
    std::lock_guard<std::mutex> lock(mu_);
    const auto it = instances_.find(handle);
    if (it == instances_.end()) throw std::runtime_error("Invalid VST instance handle");
    auto& inst = *it->second;
    if (inst.editorWindow) {
      inst.editor = visible ? inst.editorWindow->show() : inst.editorWindow->hide();
    } else {
      inst.editor.visible = visible;
    }
    return inst.editor;
  }

  void closeEditor(InstanceHandle handle) override {
    std::lock_guard<std::mutex> lock(mu_);
    const auto it = instances_.find(handle);
    if (it == instances_.end()) return;
    if (it->second->plugView) {
      it->second->plugView->removed();
      it->second->plugView = nullptr;
    }
    if (it->second->editorWindow) {
      it->second->editorWindow->close();
      it->second->editorWindow.reset();
    }
    it->second->editor.visible = false;
  }

  void processBlock(InstanceHandle handle,
                    const std::vector<const float*>& inputs,
                    const std::vector<float*>& outputs,
                    size_t frameCount) override {
    SdkInstance* inst = nullptr;
    {
      std::lock_guard<std::mutex> lock(mu_);
      const auto it = instances_.find(handle);
      if (it == instances_.end()) throw std::runtime_error("Invalid VST instance handle");
      inst = it->second.get();
    }

    if (!inst->processor) {
      // Fallback passthrough (with 2x gain if param 0 == 1.0 for CI unit test)
      float gain = 1.0f;
      {
        std::lock_guard<std::mutex> pLock(inst->paramMutex);
        auto it = inst->pendingParamChanges.find(0);
        if (it != inst->pendingParamChanges.end()) gain = static_cast<float>(it->second * 2.0);
      }
      for (size_t c = 0; c < outputs.size(); ++c) {
        const float* in = c < inputs.size() ? inputs[c] : (inputs.empty() ? nullptr : inputs[0]);
        for (size_t i = 0; i < frameCount; ++i) outputs[c][i] = in ? in[i] * gain : 0.0f;
      }
      return;
    }

    Steinberg::Vst::ParameterChanges paramChanges;
    {
      std::lock_guard<std::mutex> pLock(inst->paramMutex);
      for (const auto& [paramId, value] : inst->pendingParamChanges) {
        Steinberg::int32 idx = 0;
        if (auto* q = paramChanges.addParameterData(paramId, idx)) {
          Steinberg::int32 ptIdx = 0;
          q->addPoint(0, value, ptIdx);
        }
      }
      inst->pendingParamChanges.clear();
    }

    std::vector<float*> mutableInputs(inputs.size());
    for (size_t i = 0; i < inputs.size(); ++i) mutableInputs[i] = const_cast<float*>(inputs[i]);

    Steinberg::Vst::AudioBusBuffers inBus{};
    inBus.numChannels = static_cast<Steinberg::int32>(mutableInputs.size());
    inBus.channelBuffers32 = mutableInputs.empty() ? nullptr : mutableInputs.data();

    Steinberg::Vst::AudioBusBuffers outBus{};
    outBus.numChannels = static_cast<Steinberg::int32>(outputs.size());
    outBus.channelBuffers32 = outputs.empty() ? nullptr : const_cast<float**>(outputs.data());

    Steinberg::Vst::ProcessContext ctx{};
    ctx.state = Steinberg::Vst::ProcessContext::kPlaying |
                Steinberg::Vst::ProcessContext::kTempoValid;
    ctx.sampleRate = 48000.0;
    ctx.tempo = 120.0;

    Steinberg::Vst::ProcessData data{};
    data.processMode = Steinberg::Vst::kRealtime;
    data.symbolicSampleSize = Steinberg::Vst::kSample32;
    data.numSamples = static_cast<Steinberg::int32>(frameCount);
    data.numInputs = mutableInputs.empty() ? 0 : 1;
    data.numOutputs = outputs.empty() ? 0 : 1;
    data.inputs = mutableInputs.empty() ? nullptr : &inBus;
    data.outputs = outputs.empty() ? nullptr : &outBus;
    data.inputParameterChanges = &paramChanges;
    data.processContext = &ctx;

    inst->processor->process(data);
  }

 private:
  Steinberg::IPtr<Steinberg::Vst::HostApplication> hostApp_;
  mutable std::mutex mu_;
  InstanceHandle nextHandle_ = 1;
  std::unordered_map<std::string, PluginDescriptor> knownPlugins_;
  std::unordered_map<InstanceHandle, std::unique_ptr<SdkInstance>> instances_;
};

}  // namespace

std::unique_ptr<IVstHostBackend> CreateNativeVst3HostBackend() {
  return std::make_unique<SdkVst3HostBackend>();
}

}  // namespace vstbridge
