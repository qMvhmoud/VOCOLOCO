#pragma once

// Experimental x64 port for JUCE 8.0.8 and LLVM-MinGW 20261215.
// Only JUCE's platform detection needs overriding. Keep the toolchain's
// own macros in force when including the standard library and Windows SDK.
#if defined(__MINGW32__) && defined(JUCE_GLOBAL_MODULE_SETTINGS_INCLUDED)
 #if !defined(_WIN64) || !defined(__x86_64__)
  #error "This JUCE port is for Windows x64 only"
 #endif
 #define JUCE_64BIT 1
 #pragma push_macro("__MINGW32__")
 #undef __MINGW32__
 #include <juce_core/system/juce_TargetPlatform.h>
 #pragma pop_macro("__MINGW32__")

 // Windows SDK enum values missing in the pinned MinGW headers.
 enum {
     CaretPosition_Unknown = 0,
     CaretPosition_EndOfLine = 1,
     CaretPosition_BeginningOfLine = 2,
     D2D1_SATURATION_PROP_SATURATION = 0
 };

 #ifdef __cplusplus
  #pragma push_macro("_WIN32_WINNT")
  #include <guiddef.h>
  #pragma pop_macro("_WIN32_WINNT")
  // JUCE calls __uuidof on two smart pointers. MinGW needs the underlying
  // interface IDs explicitly, both supplied by the DXGUID library.
  namespace juce { template <class T> class ComSmartPtr; }
  struct IDXGIDevice;
  struct IDXGISurface;
  extern "C" const GUID IID_IDXGIDevice, IID_IDXGISurface;
  template <> inline const GUID& __mingw_uuidof<juce::ComSmartPtr<IDXGIDevice>>() {
      return IID_IDXGIDevice;
  }
  template <> inline const GUID& __mingw_uuidof<juce::ComSmartPtr<IDXGISurface>>() {
      return IID_IDXGISurface;
  }
 #endif
#endif
