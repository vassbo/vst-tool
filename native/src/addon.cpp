#include <napi.h>

#include <memory>
#include <string>
#include <vector>

#include "host_interface.h"

namespace {

std::unique_ptr<vstbridge::IVstHostBackend> g_backend;

vstbridge::IVstHostBackend& GetBackend() {
  if (!g_backend) {
    g_backend = vstbridge::CreateNativeVst3HostBackend();
  }
  return *g_backend;
}

Napi::Object ToJsParam(Napi::Env env, const vstbridge::ParameterInfo& p) {
  Napi::Object obj = Napi::Object::New(env);
  obj.Set("id", Napi::Number::New(env, p.id));
  obj.Set("name", Napi::String::New(env, p.name));
  obj.Set("units", Napi::String::New(env, p.units));
  obj.Set("defaultValue", Napi::Number::New(env, p.defaultValue));
  obj.Set("value", Napi::Number::New(env, p.value));
  obj.Set("stepCount", Napi::Number::New(env, p.stepCount));
  obj.Set("readOnly", Napi::Boolean::New(env, p.readOnly));
  return obj;
}

Napi::Object ToJsBounds(Napi::Env env, const vstbridge::EditorBounds& b) {
  Napi::Object obj = Napi::Object::New(env);
  obj.Set("width", Napi::Number::New(env, b.width));
  obj.Set("height", Napi::Number::New(env, b.height));
  obj.Set("visible", Napi::Boolean::New(env, b.visible));
  return obj;
}

class ScanPluginsWorker : public Napi::AsyncWorker {
 public:
  ScanPluginsWorker(Napi::Env env, std::vector<std::string> dirs)
      : Napi::AsyncWorker(env),
        deferred_(Napi::Promise::Deferred::New(env)),
        dirs_(std::move(dirs)) {}

  Napi::Promise Promise() { return deferred_.Promise(); }

 protected:
  void Execute() override {
    try {
      results_ = GetBackend().scanPlugins(dirs_);
    } catch (const std::exception& ex) {
      SetError(ex.what());
    }
  }

  void OnOK() override {
    Napi::Env env = Env();
    Napi::Array arr = Napi::Array::New(env, results_.size());
    for (size_t i = 0; i < results_.size(); ++i) {
      const auto& d = results_[i];
      Napi::Object o = Napi::Object::New(env);
      o.Set("id", Napi::String::New(env, d.id));
      o.Set("name", Napi::String::New(env, d.name));
      o.Set("vendor", Napi::String::New(env, d.vendor));
      o.Set("version", Napi::String::New(env, d.version));
      o.Set("format", Napi::String::New(env, d.format));
      o.Set("path", Napi::String::New(env, d.path));
      o.Set("inputChannels", Napi::Number::New(env, d.inputChannels));
      o.Set("outputChannels", Napi::Number::New(env, d.outputChannels));
      o.Set("hasEditor", Napi::Boolean::New(env, d.hasEditor));
      Napi::Array params = Napi::Array::New(env, d.parameters.size());
      for (size_t j = 0; j < d.parameters.size(); ++j) {
        params.Set(j, ToJsParam(env, d.parameters[j]));
      }
      o.Set("parameters", params);
      arr.Set(i, o);
    }
    deferred_.Resolve(arr);
  }

  void OnError(const Napi::Error& e) override { deferred_.Reject(e.Value()); }

 private:
  Napi::Promise::Deferred deferred_;
  std::vector<std::string> dirs_;
  std::vector<vstbridge::PluginDescriptor> results_;
};

class RenderPreviewWorker : public Napi::AsyncWorker {
 public:
  RenderPreviewWorker(Napi::Env env,
                      vstbridge::InstanceHandle handle,
                      std::vector<std::vector<float>> inputChannels,
                      vstbridge::PreviewOptions opts)
      : Napi::AsyncWorker(env),
        deferred_(Napi::Promise::Deferred::New(env)),
        handle_(handle),
        inputChannels_(std::move(inputChannels)),
        opts_(std::move(opts)) {}

  Napi::Promise Promise() { return deferred_.Promise(); }

 protected:
  void Execute() override {
    try {
      result_ = GetBackend().renderPreview(handle_, inputChannels_, opts_);
    } catch (const std::exception& ex) {
      SetError(ex.what());
    }
  }

  void OnOK() override {
    Napi::Env env = Env();
    Napi::Object out = Napi::Object::New(env);
    Napi::Array chArr = Napi::Array::New(env, result_.channels.size());
    for (size_t c = 0; c < result_.channels.size(); ++c) {
      const auto& vec = result_.channels[c];
      Napi::Float32Array f32 = Napi::Float32Array::New(env, vec.size());
      for (size_t i = 0; i < vec.size(); ++i) f32[i] = vec[i];
      chArr.Set(c, f32);
    }
    Napi::Array peaksArr = Napi::Array::New(env, result_.peaks.size());
    for (size_t c = 0; c < result_.peaks.size(); ++c) {
      const auto& pvec = result_.peaks[c];
      Napi::Array pa = Napi::Array::New(env, pvec.size());
      for (size_t i = 0; i < pvec.size(); ++i) {
        pa.Set(i, Napi::Number::New(env, pvec[i]));
      }
      peaksArr.Set(c, pa);
    }
    out.Set("channels", chArr);
    out.Set("sampleRate", Napi::Number::New(env, result_.sampleRate));
    out.Set("frameCount", Napi::Number::New(env, static_cast<double>(result_.frameCount)));
    out.Set("peaks", peaksArr);
    deferred_.Resolve(out);
  }

  void OnError(const Napi::Error& e) override { deferred_.Reject(e.Value()); }

 private:
  Napi::Promise::Deferred deferred_;
  vstbridge::InstanceHandle handle_;
  std::vector<std::vector<float>> inputChannels_;
  vstbridge::PreviewOptions opts_;
  vstbridge::PreviewResult result_;
};

Napi::Value GetBackendInfo(const Napi::CallbackInfo& info) {
  Napi::Env env = info.Env();
  const auto b = GetBackend().getBackendInfo();
  Napi::Object obj = Napi::Object::New(env);
  obj.Set("backend", Napi::String::New(env, b.backend));
  obj.Set("version", Napi::String::New(env, b.version));
  obj.Set("mock", Napi::Boolean::New(env, b.mock));
#if defined(_WIN32)
  obj.Set("platform", Napi::String::New(env, "win32"));
#elif defined(__APPLE__)
  obj.Set("platform", Napi::String::New(env, "darwin"));
#else
  obj.Set("platform", Napi::String::New(env, "linux"));
#endif
#if defined(__aarch64__) || defined(_M_ARM64)
  obj.Set("arch", Napi::String::New(env, "arm64"));
#else
  obj.Set("arch", Napi::String::New(env, "x64"));
#endif
  return obj;
}

Napi::Value ScanPlugins(const Napi::CallbackInfo& info) {
  Napi::Env env = info.Env();
  std::vector<std::string> dirs;
  if (info.Length() >= 1 && info[0].IsArray()) {
    Napi::Array arr = info[0].As<Napi::Array>();
    for (uint32_t i = 0; i < arr.Length(); ++i) {
      if (arr.Get(i).IsString()) {
        dirs.push_back(arr.Get(i).As<Napi::String>().Utf8Value());
      }
    }
  }
  auto* worker = new ScanPluginsWorker(env, std::move(dirs));
  auto promise = worker->Promise();
  worker->Queue();
  return promise;
}

Napi::Value CreateInstance(const Napi::CallbackInfo& info) {
  Napi::Env env = info.Env();
  if (info.Length() < 2 || !info[0].IsString() || !info[1].IsObject()) {
    Napi::TypeError::New(env, "Expected (pluginId: string, options: object)")
        .ThrowAsJavaScriptException();
    return env.Null();
  }
  std::string pluginId = info[0].As<Napi::String>().Utf8Value();
  Napi::Object o = info[1].As<Napi::Object>();
  vstbridge::InitOptions opts;
  if (o.Has("sampleRate")) opts.sampleRate = o.Get("sampleRate").ToNumber().DoubleValue();
  if (o.Has("maxBlockSize")) opts.maxBlockSize = o.Get("maxBlockSize").ToNumber().Int32Value();
  if (o.Has("inputChannels")) opts.inputChannels = o.Get("inputChannels").ToNumber().Int32Value();
  if (o.Has("outputChannels")) opts.outputChannels = o.Get("outputChannels").ToNumber().Int32Value();

  // Run on the main/UI thread so VST3 COM & Win32/AppKit editor thread affinity matches Electron.
  auto deferred = Napi::Promise::Deferred::New(env);
  try {
    const auto handle = GetBackend().createInstance(pluginId, opts);
    deferred.Resolve(Napi::Number::New(env, handle));
  } catch (const std::exception& ex) {
    deferred.Reject(Napi::Error::New(env, ex.what()).Value());
  }
  return deferred.Promise();
}

void DestroyInstance(const Napi::CallbackInfo& info) {
  if (info.Length() < 1 || !info[0].IsNumber()) return;
  GetBackend().destroyInstance(info[0].As<Napi::Number>().Uint32Value());
}

Napi::Value GetParameters(const Napi::CallbackInfo& info) {
  Napi::Env env = info.Env();
  if (info.Length() < 1 || !info[0].IsNumber()) {
    Napi::TypeError::New(env, "Expected handle").ThrowAsJavaScriptException();
    return env.Null();
  }
  try {
    const auto params =
        GetBackend().getParameters(info[0].As<Napi::Number>().Uint32Value());
    Napi::Array arr = Napi::Array::New(env, params.size());
    for (size_t i = 0; i < params.size(); ++i) arr.Set(i, ToJsParam(env, params[i]));
    return arr;
  } catch (const std::exception& ex) {
    Napi::Error::New(env, ex.what()).ThrowAsJavaScriptException();
    return env.Null();
  }
}

void SetParameter(const Napi::CallbackInfo& info) {
  Napi::Env env = info.Env();
  if (info.Length() < 3) {
    Napi::TypeError::New(env, "Expected (handle, paramId, value)")
        .ThrowAsJavaScriptException();
    return;
  }
  try {
    GetBackend().setParameter(info[0].As<Napi::Number>().Uint32Value(),
                              info[1].As<Napi::Number>().Uint32Value(),
                              info[2].As<Napi::Number>().DoubleValue());
  } catch (const std::exception& ex) {
    Napi::Error::New(env, ex.what()).ThrowAsJavaScriptException();
  }
}

Napi::Value RenderPreview(const Napi::CallbackInfo& info) {
  Napi::Env env = info.Env();
  if (info.Length() < 3 || !info[0].IsNumber() || !info[1].IsArray() || !info[2].IsObject()) {
    Napi::TypeError::New(env, "Expected (handle, Float32Array[], options)")
        .ThrowAsJavaScriptException();
    return env.Null();
  }
  const auto handle = info[0].As<Napi::Number>().Uint32Value();
  Napi::Array chArr = info[1].As<Napi::Array>();
  std::vector<std::vector<float>> channels;
  channels.reserve(chArr.Length());
  for (uint32_t c = 0; c < chArr.Length(); ++c) {
    Napi::Float32Array f32 = chArr.Get(c).As<Napi::Float32Array>();
    channels.emplace_back(f32.Data(), f32.Data() + f32.ElementLength());
  }
  Napi::Object o = info[2].As<Napi::Object>();
  vstbridge::PreviewOptions opts;
  if (o.Has("sampleRate")) opts.sampleRate = o.Get("sampleRate").ToNumber().DoubleValue();
  if (o.Has("blockSize")) opts.blockSize = o.Get("blockSize").ToNumber().Int32Value();
  if (o.Has("peakBuckets")) opts.peakBuckets = o.Get("peakBuckets").ToNumber().Int32Value();

  auto* worker = new RenderPreviewWorker(env, handle, std::move(channels), std::move(opts));
  auto promise = worker->Promise();
  worker->Queue();
  return promise;
}

Napi::Value OpenEditor(const Napi::CallbackInfo& info) {
  Napi::Env env = info.Env();
  if (info.Length() < 2 || !info[0].IsNumber() || !info[1].IsBuffer()) {
    Napi::TypeError::New(env, "Expected (handle, nativeWindowHandleBuffer)")
        .ThrowAsJavaScriptException();
    return env.Null();
  }
  void* nativePtr = nullptr;
  auto buf = info[1].As<Napi::Buffer<uint8_t>>();
  if (buf.Length() >= sizeof(void*)) {
    nativePtr = *reinterpret_cast<void**>(buf.Data());
  }
  try {
    return ToJsBounds(env, GetBackend().openEditor(info[0].As<Napi::Number>().Uint32Value(), nativePtr));
  } catch (const std::exception& ex) {
    Napi::Error::New(env, ex.what()).ThrowAsJavaScriptException();
    return env.Null();
  }
}

Napi::Value ResizeEditor(const Napi::CallbackInfo& info) {
  Napi::Env env = info.Env();
  if (info.Length() < 3) {
    Napi::TypeError::New(env, "Expected (handle, width, height)")
        .ThrowAsJavaScriptException();
    return env.Null();
  }
  try {
    return ToJsBounds(
        env, GetBackend().resizeEditor(info[0].As<Napi::Number>().Uint32Value(),
                                       info[1].As<Napi::Number>().Int32Value(),
                                       info[2].As<Napi::Number>().Int32Value()));
  } catch (const std::exception& ex) {
    Napi::Error::New(env, ex.what()).ThrowAsJavaScriptException();
    return env.Null();
  }
}

Napi::Value SetEditorVisible(const Napi::CallbackInfo& info) {
  Napi::Env env = info.Env();
  if (info.Length() < 2) {
    Napi::TypeError::New(env, "Expected (handle, visible)")
        .ThrowAsJavaScriptException();
    return env.Null();
  }
  try {
    return ToJsBounds(
        env, GetBackend().setEditorVisible(
                 info[0].As<Napi::Number>().Uint32Value(),
                 info[1].As<Napi::Boolean>().Value()));
  } catch (const std::exception& ex) {
    Napi::Error::New(env, ex.what()).ThrowAsJavaScriptException();
    return env.Null();
  }
}

void CloseEditor(const Napi::CallbackInfo& info) {
  if (info.Length() < 1 || !info[0].IsNumber()) return;
  GetBackend().closeEditor(info[0].As<Napi::Number>().Uint32Value());
}

void ProcessBlock(const Napi::CallbackInfo& info) {
  Napi::Env env = info.Env();
  if (info.Length() < 3 || !info[0].IsNumber() || !info[1].IsArray() || !info[2].IsArray()) {
    Napi::TypeError::New(env, "Expected (handle, inputs: Float32Array[], outputs: Float32Array[])")
        .ThrowAsJavaScriptException();
    return;
  }
  const auto handle = info[0].As<Napi::Number>().Uint32Value();
  Napi::Array inArr = info[1].As<Napi::Array>();
  Napi::Array outArr = info[2].As<Napi::Array>();

  std::vector<const float*> inPtrs;
  std::vector<float*> outPtrs;
  size_t frameCount = 0;

  for (uint32_t i = 0; i < inArr.Length(); ++i) {
    Napi::Float32Array f32 = inArr.Get(i).As<Napi::Float32Array>();
    inPtrs.push_back(f32.Data());
    if (i == 0) frameCount = f32.ElementLength();
  }
  for (uint32_t i = 0; i < outArr.Length(); ++i) {
    Napi::Float32Array f32 = outArr.Get(i).As<Napi::Float32Array>();
    outPtrs.push_back(f32.Data());
    if (frameCount == 0) frameCount = f32.ElementLength();
  }

  try {
    GetBackend().processBlock(handle, inPtrs, outPtrs, frameCount);
  } catch (const std::exception& ex) {
    Napi::Error::New(env, ex.what()).ThrowAsJavaScriptException();
  }
}

Napi::Object Init(Napi::Env env, Napi::Object exports) {
  exports.Set("getBackendInfo", Napi::Function::New(env, GetBackendInfo));
  exports.Set("scanPlugins", Napi::Function::New(env, ScanPlugins));
  exports.Set("createInstance", Napi::Function::New(env, CreateInstance));
  exports.Set("destroyInstance", Napi::Function::New(env, DestroyInstance));
  exports.Set("getParameters", Napi::Function::New(env, GetParameters));
  exports.Set("setParameter", Napi::Function::New(env, SetParameter));
  exports.Set("renderPreview", Napi::Function::New(env, RenderPreview));
  exports.Set("openEditor", Napi::Function::New(env, OpenEditor));
  exports.Set("resizeEditor", Napi::Function::New(env, ResizeEditor));
  exports.Set("setEditorVisible", Napi::Function::New(env, SetEditorVisible));
  exports.Set("closeEditor", Napi::Function::New(env, CloseEditor));
  exports.Set("processBlock", Napi::Function::New(env, ProcessBlock));
  return exports;
}

}  // namespace

NODE_API_MODULE(electron_vst_bridge, Init)
