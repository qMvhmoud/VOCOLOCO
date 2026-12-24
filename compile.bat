@echo off
setlocal
cd /d "%~dp0" || exit /b 1
if not defined CMAKE_BUILD_PARALLEL_LEVEL set "CMAKE_BUILD_PARALLEL_LEVEL=4"
cmake -S . -B build\windows -G "Visual Studio 17 2022" -A x64 -DVOCO_PLUGIN=ON -DBUILD_TESTING=ON %*
if errorlevel 1 exit /b 1
cmake --build build\windows --config Release
if errorlevel 1 exit /b 1
ctest --test-dir build\windows -C Release --output-on-failure
if errorlevel 1 exit /b 1
echo VST3 and EXE in build\windows\VocoStudy_artefacts\Release\
