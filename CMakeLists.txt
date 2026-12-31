# Builds the plugin for Linux and Windows. Usage: build.sh (Linux), .github/workflows/build.yml (both)
cmake_minimum_required(VERSION 3.25)
project(PolyGlide-DreamSynth VERSION 1.1.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(VST3_SDK_DIR "" CACHE PATH "Steinberg VST3 SDK 3.8.1 with submodules and patches/vst3sdk-3.8.1.patch")
option(PORTABLE "Linux: needs no xcb-util packages and no libstdc++ on the user's computer" OFF)
set(SMTG_ENABLE_VST3_PLUGIN_EXAMPLES OFF CACHE BOOL "" FORCE)
set(SMTG_ENABLE_VST3_HOSTING_EXAMPLES OFF CACHE BOOL "Also build editorhost, a small program that shows the window")
set(SMTG_CREATE_PLUGIN_LINK OFF CACHE BOOL "" FORCE)
set(SMTG_RUN_VST_VALIDATOR OFF CACHE BOOL "" FORCE)
set(SMTG_USE_STATIC_CRT ON CACHE BOOL "" FORCE)      # Windows: no Visual C++ package needed
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")      # the same for the plugin itself
add_subdirectory(${VST3_SDK_DIR} vst3sdk)

smtg_add_vst3plugin(PolyGlide-DreamSynth
    src/entry.cpp
    src/PluginProcessor.cpp src/PluginProcessor.h
    src/PluginController.cpp src/PluginController.h
    src/PluginEditor.cpp src/PluginEditor.h
    src/AudioFile.cpp src/AudioFile.h
    src/version.h
    ${VST3_SDK_DIR}/public.sdk/source/vst/vstguieditor.cpp)
target_link_libraries(PolyGlide-DreamSynth PRIVATE sdk vstgui_support)

file(GLOB presets CONFIGURE_DEPENDS Presets/*.pgpreset)
foreach(preset IN LISTS presets)
    smtg_target_add_plugin_resource(PolyGlide-DreamSynth ${preset} Presets)
endforeach()

if(MSVC)
    target_compile_options(PolyGlide-DreamSynth PRIVATE /utf-8)
elseif(WIN32)
    target_link_options(PolyGlide-DreamSynth PRIVATE -static)
elseif(UNIX AND NOT APPLE)
    # entry.cpp only includes the entry point for Windows
    target_sources(PolyGlide-DreamSynth PRIVATE ${VST3_SDK_DIR}/public.sdk/source/main/linuxmain.cpp)
    if(PORTABLE)
        # Not every desktop has the small xcb-util libraries. They lie beside the plugin, which looks there first;
        # RPATH (not RUNPATH) also counts for what they need themselves.
        target_link_options(PolyGlide-DreamSynth PRIVATE -static-libstdc++ -static-libgcc -Wl,--exclude-libs,ALL
            "-Wl,-rpath,$ORIGIN" -Wl,--disable-new-dtags)
        foreach(lib libxcb-cursor.so.0 libxcb-util.so.1 libxcb-image.so.0 libxcb-render-util.so.0)
            find_library(bundled_${lib} NAMES ${lib} REQUIRED)
            add_custom_command(TARGET PolyGlide-DreamSynth PRE_LINK
                COMMAND ${CMAKE_COMMAND} -E copy ${bundled_${lib}} $<TARGET_FILE_DIR:PolyGlide-DreamSynth>/${lib})
        endforeach()
    endif()
endif()
