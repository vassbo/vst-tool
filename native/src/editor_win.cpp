#include "editor_window.h"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <string>

namespace vstbridge {

namespace {

constexpr wchar_t kEditorClassName[] = L"ElectronVstBridgeEditorWindow";

LRESULT CALLBACK EditorWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
  if (msg == WM_CLOSE) {
    ShowWindow(hwnd, SW_HIDE);
    return 0;
  }
  return DefWindowProcW(hwnd, msg, wParam, lParam);
}

void EnsureWindowClassRegistered() {
  static bool registered = false;
  if (registered) return;
  WNDCLASSEXW wc{};
  wc.cbSize = sizeof(wc);
  wc.style = CS_HREDRAW | CS_VREDRAW;
  wc.lpfnWndProc = EditorWndProc;
  wc.hInstance = GetModuleHandleW(nullptr);
  wc.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
  wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
  wc.lpszClassName = kEditorClassName;
  RegisterClassExW(&wc);
  registered = true;
}

std::wstring Utf8ToWide(const std::string& s) {
  if (s.empty()) return {};
  const int len = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, nullptr, 0);
  std::wstring out(static_cast<size_t>(std::max(0, len - 1)), L'\0');
  if (len > 1) {
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, out.data(), len);
  }
  return out;
}

class Win32EditorWindow : public NativeEditorWindow {
 public:
  Win32EditorWindow(HWND parentHwnd,
                    const std::string& title,
                    int32_t width,
                    int32_t height)
      : parentHwnd_(parentHwnd),
        width_(std::max<int32_t>(100, width)),
        height_(std::max<int32_t>(100, height)) {
    EnsureWindowClassRegistered();
    RECT rc{0, 0, width_, height_};
    const DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_THICKFRAME;
    AdjustWindowRectEx(&rc, style, FALSE, WS_EX_TOOLWINDOW);
    const std::wstring wtitle = Utf8ToWide(title);
    hwnd_ = CreateWindowExW(
        WS_EX_TOOLWINDOW,
        kEditorClassName,
        wtitle.c_str(),
        style,
        CW_USEDEFAULT,
        CW_USEDEFAULT,
        rc.right - rc.left,
        rc.bottom - rc.top,
        parentHwnd_,
        nullptr,
        GetModuleHandleW(nullptr),
        nullptr);
  }

  ~Win32EditorWindow() override { close(); }

  void* nativeViewHandle() const override {
    return reinterpret_cast<void*>(hwnd_);
  }

  EditorBounds show() override {
    if (hwnd_) {
      ShowWindow(hwnd_, SW_SHOW);
      UpdateWindow(hwnd_);
      visible_ = true;
    }
    return {width_, height_, visible_};
  }

  EditorBounds hide() override {
    if (hwnd_) {
      ShowWindow(hwnd_, SW_HIDE);
      visible_ = false;
    }
    return {width_, height_, visible_};
  }

  EditorBounds resize(int32_t width, int32_t height) override {
    width_ = std::max<int32_t>(100, width);
    height_ = std::max<int32_t>(100, height);
    if (hwnd_) {
      RECT rc{0, 0, width_, height_};
      const DWORD style = static_cast<DWORD>(GetWindowLongW(hwnd_, GWL_STYLE));
      const DWORD exStyle = static_cast<DWORD>(GetWindowLongW(hwnd_, GWL_EXSTYLE));
      AdjustWindowRectEx(&rc, style, FALSE, exStyle);
      SetWindowPos(hwnd_, nullptr, 0, 0, rc.right - rc.left, rc.bottom - rc.top,
                   SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    }
    return {width_, height_, visible_};
  }

  void close() override {
    if (hwnd_) {
      DestroyWindow(hwnd_);
      hwnd_ = nullptr;
      visible_ = false;
    }
  }

 private:
  HWND parentHwnd_ = nullptr;
  HWND hwnd_ = nullptr;
  int32_t width_ = 480;
  int32_t height_ = 320;
  bool visible_ = false;
};

}  // namespace

std::unique_ptr<NativeEditorWindow> CreateNativeEditorWindow(
    void* parentNativeHandle,
    const std::string& title,
    int32_t width,
    int32_t height) {
  return std::make_unique<Win32EditorWindow>(
      reinterpret_cast<HWND>(parentNativeHandle), title, width, height);
}

}  // namespace vstbridge
#endif
