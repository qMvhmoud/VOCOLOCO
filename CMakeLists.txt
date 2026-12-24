cmake_minimum_required(VERSION 3.22)
project(VocoStudy VERSION 1.1.1 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(POLICY CMP0135)
    cmake_policy(SET CMP0135 NEW)
endif()
if(MSVC)
    # Factory names and search terms include Arabic UTF-8 literals.
    add_compile_options("$<$<COMPILE_LANGUAGE:CXX>:/utf-8>" "$<$<COMPILE_LANGUAGE:CXX>:/bigobj>")
endif()

option(VOCO_PLUGIN "Build the JUCE host wrappers" OFF)
set(JUCE_SOURCE_DIR "" CACHE PATH "Optional path to an existing JUCE 8 checkout")
add_library(voco_core STATIC
    src/Engine.cpp src/Tone.cpp src/Pitch.cpp src/Motion.cpp src/Space.cpp
    src/Learn.cpp src/Presets.cpp)
target_include_directories(voco_core PUBLIC src)
set_target_properties(voco_core PROPERTIES POSITION_INDEPENDENT_CODE ON)
include(CTest)
if(BUILD_TESTING)
    add_executable(voco_tests tests/test.cpp)
    target_link_libraries(voco_tests PRIVATE voco_core)
    add_test(NAME core COMMAND voco_tests)
endif()

if(VOCO_PLUGIN)
    if(JUCE_SOURCE_DIR)
        add_subdirectory("${JUCE_SOURCE_DIR}" "${CMAKE_BINARY_DIR}/JUCE" EXCLUDE_FROM_ALL)
    else()
        include(FetchContent)
        FetchContent_Declare(JUCE
            URL "https://codeload.github.com/juce-framework/JUCE/tar.gz/refs/tags/8.0.8"
            URL_HASH SHA256=08abd711eb0345972974d589648f5c8829cb478bc513ddb34836664b0b36d152)
        FetchContent_MakeAvailable(JUCE)
    endif()
    juce_add_binary_data(VocoArt SOURCES
        assets/chassis.jpg assets/washer.png assets/drum.png assets/eye.png assets/glass.png
        assets/knobL.png assets/knobS.png assets/button.png assets/i_duck.png
        assets/i_mic.png assets/i_note.png assets/i_shirt.png assets/i_sock.png)
    set_target_properties(VocoArt PROPERTIES POSITION_INDEPENDENT_CODE ON)
    set(formats VST3 Standalone)
    if(APPLE)
        list(APPEND formats AU)
    endif()
    # JUCE's manifest generator runs the target plugin on the build host.
    set(auto_manifest TRUE)
    if(CMAKE_CROSSCOMPILING AND WIN32 AND NOT CMAKE_CROSSCOMPILING_EMULATOR)
        set(auto_manifest FALSE)
    endif()
    if(MINGW AND CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
        # JUCE 8.0.8 assumes the Windows SDK and MSVC's template parsing rules.
        add_compile_options("$<$<COMPILE_LANGUAGE:CXX>:-fdelayed-template-parsing>"
            "$<$<COMPILE_LANGUAGE:C,CXX>:-include${CMAKE_CURRENT_SOURCE_DIR}/tools/llvm-mingw.h>")
        add_compile_definitions(JUCE_USE_WINDOWS_MEDIA_FORMAT=0)
        link_libraries(wininet ws2_32 version shlwapi winmm dbghelp vfw32 imm32 comctl32
            dwmapi dwrite d2d1 dxgi d3d11 dcomp dxguid sapi ksuser)
    endif()
    juce_add_plugin(VocoStudy
        PRODUCT_NAME "VOCOLOCO Study" COMPANY_NAME "Local Study"
        BUNDLE_ID "local.study.vocoloco" PLUGIN_MANUFACTURER_CODE Vsty
        PLUGIN_CODE VcSt FORMATS ${formats}
        VST3_AUTO_MANIFEST ${auto_manifest}
        IS_SYNTH FALSE NEEDS_MIDI_INPUT FALSE NEEDS_MIDI_OUTPUT FALSE
        MICROPHONE_PERMISSION_ENABLED TRUE
        MICROPHONE_PERMISSION_TEXT "Process the audio input you select."
        COPY_PLUGIN_AFTER_BUILD FALSE)
    if(MINGW AND TARGET juce_vst3_helper)
        target_compile_definitions(juce_vst3_helper PRIVATE JUCE_GLOBAL_MODULE_SETTINGS_INCLUDED=1
            _WIN32_WINNT=0x0a00)
        target_link_options(juce_vst3_helper PRIVATE -municode)
    endif()
    target_sources(VocoStudy PRIVATE src/Plugin.cpp)
    target_compile_definitions(VocoStudy PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0)
    target_link_libraries(VocoStudy PRIVATE voco_core VocoArt juce::juce_audio_utils)
endif()

if(VOCO_PLUGIN AND BUILD_TESTING)
    add_executable(voco_host_tests tests/host.cpp)
    target_link_libraries(voco_host_tests PRIVATE VocoStudy voco_core)
    target_include_directories(voco_host_tests PRIVATE $<TARGET_PROPERTY:VocoStudy,INCLUDE_DIRECTORIES>)
    target_compile_definitions(voco_host_tests PRIVATE $<TARGET_PROPERTY:VocoStudy,COMPILE_DEFINITIONS>)
    add_test(NAME juce_host COMMAND voco_host_tests)
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/Presets/Voco")
        add_executable(voco_file_tests tests/preset_files.cpp)
        target_link_libraries(voco_file_tests PRIVATE VocoStudy voco_core)
        target_include_directories(voco_file_tests PRIVATE $<TARGET_PROPERTY:VocoStudy,INCLUDE_DIRECTORIES>)
        target_compile_definitions(voco_file_tests PRIVATE $<TARGET_PROPERTY:VocoStudy,COMPILE_DEFINITIONS>)
        add_test(NAME preset_files COMMAND voco_file_tests Presets/Voco
            WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")
    endif()
endif()

# Seal all resources after JUCE writes the VST3 manifest. Xcode signs its own bundles.
if(APPLE AND VOCO_PLUGIN AND NOT CMAKE_GENERATOR STREQUAL "Xcode")
    foreach(wrapper IN ITEMS VocoStudy_AU VocoStudy_Standalone VocoStudy_VST3)
        add_custom_command(TARGET ${wrapper} POST_BUILD
            COMMAND /usr/bin/codesign --force --sign - "$<TARGET_BUNDLE_DIR:${wrapper}>"
            VERBATIM)
    endforeach()
endif()
