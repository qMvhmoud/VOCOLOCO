# Build VOCOLOCO Study

[العربية](compile.ar.md) · [Install a prebuilt release](README.md#install)

Start in the project folder. Use **CMake 3.22 or later**. The first plugin build downloads JUCE 8.0.8, verifies its SHA-256 and keeps it inside the build directory. The preset bank and 13 images in `assets/` are included. Each script builds Release, runs CTest and stops on a failure. Neither script installs plugins or uploads anything.

```sh
git clone https://github.com/qMvhmoud/VOCOLOCO.git
cd VOCOLOCO
```

## macOS

Install Xcode or its Command Line Tools and CMake. With Homebrew, use `brew install cmake`. Run in Terminal.

```sh
./compile.sh
```

If you downloaded the source ZIP, you can run `sh compile.sh`. The default build targets Apple Silicon and Intel with a minimum deployment target of macOS 11. For a faster Apple Silicon build, use `./compile.sh -DCMAKE_OSX_ARCHITECTURES=arm64`.

Open `build/macos/VocoStudy_artefacts/Release/`. The `VST3`, `AU` and `Standalone` folders contain the `.vst3`, `.component` and `.app` bundles. The Makefiles build signs them ad hoc after packaging.

## Windows x64

Install Visual Studio 2022 or Build Tools 2022 with **Desktop development with C++**, the MSVC x64 compiler and a Windows SDK. Make sure both `cmake` and `ctest` are on PATH. Open **Command Prompt** in the project folder and run the following command.

```bat
compile.bat
```

In PowerShell use `.\compile.bat`. Open `build\windows\VocoStudy_artefacts\Release\`. The `Standalone` folder contains `VOCOLOCO Study.exe`. Copy the complete `VOCOLOCO Study.vst3` folder from `VST3`, including `Contents`.

## Offline builds and checks

To use an existing JUCE 8.0.8 checkout, pass its root to the script. Use a fresh build directory when changing the toolchain or JUCE source.

```sh
./compile.sh -DJUCE_SOURCE_DIR="/path/to/JUCE"
```

```bat
compile.bat "-DJUCE_SOURCE_DIR=C:\dev\JUCE"
```

For the engine alone, use the commands below on either system. They need a C++17 toolchain and CMake. No JUCE download is involved.

```sh
cmake -S . -B build/core -DCMAKE_BUILD_TYPE=Release
cmake --build build/core --config Release
ctest --test-dir build/core -C Release --output-on-failure
```

A plugin build also checks host state, XML, audio processing and all six editor pages, preset navigation, Arabic search, resizing and knob gestures offscreen. To check all 813 preset files, first run `python3 tools/export_chains.py` on macOS with a C++17 compiler. Run this once in a checkout without `Presets/` or `Presets.zip`. Run the build script again to include the new test.

## How the Windows release was built on macOS

The release uses an experimental cross-build. The native Visual Studio script hasn’t been run on a Windows machine. For the cross-build, put [LLVM-MinGW 20261215](https://github.com/mstorsjo/llvm-mingw/releases/tag/20261215) (UCRT), Ninja and Wine on PATH. Use a dedicated Wine prefix with Bitstream Vera Sans and Arial (regular and bold) installed for the editor test. The local release used CMake 3.31.6 and Wine 11.23.

```sh
cmake -S . -B build/win-cross -G Ninja --toolchain tools/windows-x64.cmake \
  -DVOCO_PLUGIN=ON -DCMAKE_BUILD_TYPE=Release -DCMAKE_CROSSCOMPILING_EMULATOR=wine
cmake --build build/win-cross --parallel 4
ctest --test-dir build/win-cross --output-on-failure
```

Wine loads the Windows VST3 to generate its manifest and runs the test executables. Look under `build/win-cross/VocoStudy_artefacts/Release/`. JUCE 8.0.8 doesn’t officially support MinGW. [The compatibility header](tools/llvm-mingw.h) supplies the Windows x64 configuration, COM identifiers and missing SDK constants from Microsoft’s [CaretPosition](https://learn.microsoft.com/en-us/windows/win32/api/uiautomationcore/ne-uiautomationcore-caretposition) and [Direct2D saturation](https://learn.microsoft.com/en-us/windows/win32/api/d2d1effects/ne-d2d1effects-d2d1_saturation_prop) definitions. The cross-build disables the unused Windows Media file codec.
