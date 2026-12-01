#include "editor_window.h"

#ifdef __APPLE__
#import <Cocoa/Cocoa.h>

#include <algorithm>

namespace vstbridge {

namespace {

/**
 * macOS NSWindow/NSView host for VST3 IPlugView::attached(kPlatformTypeNSView).
 * AppKit requires window operations on the main thread; calls from other threads
 * are dispatched synchronously to dispatch_get_main_queue().
 *
 * NOTE: Runtime behavior on macOS is verified in macOS CI, not on Windows dev machines.
 */
void RunOnMainThread(void (^block)(void)) {
  if ([NSThread isMainThread]) {
    block();
  } else {
    dispatch_sync(dispatch_get_main_queue(), block);
  }
}

class MacEditorWindow : public NativeEditorWindow {
 public:
  MacEditorWindow(void* parentNativeHandle,
                  const std::string& title,
                  int32_t width,
                  int32_t height)
      : width_(std::max<int32_t>(100, width)),
        height_(std::max<int32_t>(100, height)) {
    NSView* parentView = (__bridge NSView*)parentNativeHandle;
    RunOnMainThread(^{
      NSRect frame = NSMakeRect(0, 0, width_, height_);
      NSWindowStyleMask style = NSWindowStyleMaskTitled |
                                NSWindowStyleMaskClosable |
                                NSWindowStyleMaskResizable;
      window_ = [[NSWindow alloc] initWithContentRect:frame
                                            styleMask:style
                                              backing:NSBackingStoreBuffered
                                                defer:NO];
      [window_ setTitle:[NSString stringWithUTF8String:title.c_str()]];
      [window_ setReleasedWhenClosed:NO];
      contentView_ = [window_ contentView];
      if (parentView && [parentView window]) {
        [[parentView window] addChildWindow:window_ ordered:NSWindowAbove];
      }
    });
  }

  ~MacEditorWindow() override { close(); }

  void* nativeViewHandle() const override {
    return (__bridge void*)contentView_;
  }

  EditorBounds show() override {
    RunOnMainThread(^{
      if (window_) {
        [window_ makeKeyAndOrderFront:nil];
        visible_ = true;
      }
    });
    return {width_, height_, visible_};
  }

  EditorBounds hide() override {
    RunOnMainThread(^{
      if (window_) {
        [window_ orderOut:nil];
        visible_ = false;
      }
    });
    return {width_, height_, visible_};
  }

  EditorBounds resize(int32_t width, int32_t height) override {
    width_ = std::max<int32_t>(100, width);
    height_ = std::max<int32_t>(100, height);
    RunOnMainThread(^{
      if (window_) {
        [window_ setContentSize:NSMakeSize(width_, height_)];
      }
    });
    return {width_, height_, visible_};
  }

  void close() override {
    RunOnMainThread(^{
      if (window_) {
        if ([window_ parentWindow]) {
          [[window_ parentWindow] removeChildWindow:window_];
        }
        [window_ close];
        window_ = nil;
        contentView_ = nil;
        visible_ = false;
      }
    });
  }

 private:
  NSWindow* window_ = nil;
  NSView* contentView_ = nil;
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
  return std::make_unique<MacEditorWindow>(parentNativeHandle, title, width, height);
}

}  // namespace vstbridge
#endif
