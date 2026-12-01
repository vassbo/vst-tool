#pragma once

#include <cstdint>
#include <memory>
#include <string>

#include "host_interface.h"

namespace vstbridge {

/**
 * Platform-native editor host window (owned by an Electron BrowserWindow's
 * HWND on Windows or NSView* on macOS).
 */
class NativeEditorWindow {
 public:
  virtual ~NativeEditorWindow() = default;

  /** Returns the platform view handle to pass to VST3 IPlugView::attached(). */
  virtual void* nativeViewHandle() const = 0;

  virtual EditorBounds show() = 0;
  virtual EditorBounds hide() = 0;
  virtual EditorBounds resize(int32_t width, int32_t height) = 0;
  virtual void close() = 0;
};

std::unique_ptr<NativeEditorWindow> CreateNativeEditorWindow(
    void* parentNativeHandle,
    const std::string& title,
    int32_t width,
    int32_t height);

}  // namespace vstbridge
