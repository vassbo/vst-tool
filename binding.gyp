{
  "targets": [
    {
      "target_name": "electron_vst_bridge",
      "cflags!": ["-fno-exceptions"],
      "cflags_cc!": ["-fno-exceptions"],
      "sources": [
        "native/src/addon.cpp",
        "native/src/vst3_sdk_host.cpp",
        "native/third_party/vst3sdk/base/source/baseiids.cpp",
        "native/third_party/vst3sdk/base/source/fbuffer.cpp",
        "native/third_party/vst3sdk/base/source/fdebug.cpp",
        "native/third_party/vst3sdk/base/source/fdynlib.cpp",
        "native/third_party/vst3sdk/base/source/fobject.cpp",
        "native/third_party/vst3sdk/base/source/fstreamer.cpp",
        "native/third_party/vst3sdk/base/source/fstring.cpp",
        "native/third_party/vst3sdk/base/source/timer.cpp",
        "native/third_party/vst3sdk/base/source/updatehandler.cpp",
        "native/third_party/vst3sdk/base/thread/source/flock.cpp",
        "native/third_party/vst3sdk/pluginterfaces/base/conststringtable.cpp",
        "native/third_party/vst3sdk/pluginterfaces/base/coreiids.cpp",
        "native/third_party/vst3sdk/pluginterfaces/base/funknown.cpp",
        "native/third_party/vst3sdk/pluginterfaces/base/ustring.cpp",
        "native/third_party/vst3sdk/public.sdk/source/common/commoniids.cpp",
        "native/third_party/vst3sdk/public.sdk/source/common/commonstringconvert.cpp",
        "native/third_party/vst3sdk/public.sdk/source/common/memorystream.cpp",
        "native/third_party/vst3sdk/public.sdk/source/vst/hosting/connectionproxy.cpp",
        "native/third_party/vst3sdk/public.sdk/source/vst/hosting/eventlist.cpp",
        "native/third_party/vst3sdk/public.sdk/source/vst/hosting/hostclasses.cpp",
        "native/third_party/vst3sdk/public.sdk/source/vst/hosting/module.cpp",
        "native/third_party/vst3sdk/public.sdk/source/vst/hosting/parameterchanges.cpp",
        "native/third_party/vst3sdk/public.sdk/source/vst/hosting/pluginterfacesupport.cpp",
        "native/third_party/vst3sdk/public.sdk/source/vst/hosting/plugprovider.cpp",
        "native/third_party/vst3sdk/public.sdk/source/vst/hosting/processdata.cpp",
        "native/third_party/vst3sdk/public.sdk/source/vst/utility/stringconvert.cpp"
      ],
      "include_dirs": [
        "<!@(node -p \"require('node-addon-api').include\")",
        "native/src",
        "native/third_party/vst3sdk"
      ],
      "defines": [
        "NAPI_VERSION=8",
        "RELEASE=1"
      ],
      "conditions": [
        [
          "OS=='win'",
          {
            "sources": [
              "native/src/editor_win.cpp",
              "native/third_party/vst3sdk/public.sdk/source/common/threadchecker_win32.cpp",
              "native/third_party/vst3sdk/public.sdk/source/vst/hosting/module_win32.cpp"
            ],
            "libraries": ["-luser32.lib", "-lole32.lib", "-lshell32.lib"],
            "msvs_settings": {
              "VCCLCompilerTool": {
                "ExceptionHandling": 1,
                "AdditionalOptions": ["/std:c++17"]
              }
            }
          }
        ],
        [
          "OS=='mac'",
          {
            "sources": [
              "native/src/editor_mac.mm",
              "native/third_party/vst3sdk/public.sdk/source/common/threadchecker_mac.mm",
              "native/third_party/vst3sdk/public.sdk/source/vst/hosting/module_mac.mm"
            ],
            "xcode_settings": {
              "GCC_ENABLE_CPP_EXCEPTIONS": "YES",
              "CLANG_CXX_LIBRARY": "libc++",
              "CLANG_CXX_LANGUAGE_STANDARD": "c++17",
              "CLANG_ENABLE_OBJC_ARC": "YES",
              "MACOSX_DEPLOYMENT_TARGET": "11.0"
            },
            "link_settings": {
              "libraries": ["-framework Cocoa", "-framework CoreFoundation"]
            }
          }
        ]
      ]
    }
  ]
}
