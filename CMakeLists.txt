cmake_minimum_required(VERSION 3.22)

project(Breathline VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

# The bundled toolchain lives beside the sibling SightLine checkout.
set(BL_JUCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../SightLine/.tools/JUCE-8.0.6"
    CACHE PATH "Path to a JUCE 8 checkout")

set(BL_CORE_SOURCES
    Source/core/FrameAnalyser.cpp
    Source/core/BreathEngine.cpp)

# ---------------------------------------------------------------------------
# Headless DSP tests. No JUCE dependency; this is what build.sh tests runs.
# ---------------------------------------------------------------------------
add_executable(BreathlineTests Tests/main.cpp ${BL_CORE_SOURCES})
target_include_directories(BreathlineTests PRIVATE Source)

if (MINGW)
    target_compile_options(BreathlineTests PRIVATE -Wall -Wextra -Wno-unused-parameter)
    target_link_options(BreathlineTests PRIVATE -static -static-libgcc -static-libstdc++)
endif()

# ---------------------------------------------------------------------------
# The plugin.
# ---------------------------------------------------------------------------
if (EXISTS "${BL_JUCE_DIR}/CMakeLists.txt")
    add_subdirectory("${BL_JUCE_DIR}" "${CMAKE_BINARY_DIR}/juce" EXCLUDE_FROM_ALL)

    if(APPLE)
        set(IOLINE_ICON_ARGS
            ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/Assets/icon-1024.png"
            ICON_SMALL "${CMAKE_CURRENT_SOURCE_DIR}/Assets/icon-256.png")
    endif()
    juce_add_plugin(Breathline
        ${IOLINE_ICON_ARGS}
        COMPANY_NAME              "Cdbx"
        BUNDLE_ID                 "com.codebuff.breathline"
        PLUGIN_MANUFACTURER_CODE  Cdbx
        PLUGIN_CODE               Brth
        PRODUCT_NAME              "breathline"
        DESCRIPTION "Inhale reduction and stereo-linked de-essing for vocals"
        IS_SYNTH                  FALSE
        NEEDS_MIDI_INPUT          FALSE
        NEEDS_MIDI_OUTPUT         FALSE
        IS_MIDI_EFFECT            FALSE
        EDITOR_WANTS_KEYBOARD_FOCUS FALSE
        COPY_PLUGIN_AFTER_BUILD   FALSE
        FORMATS                   VST3 AU Standalone
        VST3_CATEGORIES           "Fx")

    target_sources(Breathline PRIVATE
        Source/PluginProcessor.cpp
        Source/PluginEditor.cpp
        Source/Parameters.cpp
        Source/ui/BreathGraph.cpp
        ${BL_CORE_SOURCES})

    target_include_directories(Breathline PRIVATE Source)

    target_compile_definitions(Breathline PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_DISPLAY_SPLASH_SCREEN=0
        JUCE_REPORT_APP_USAGE=0
        JUCE_STRICT_REFCOUNTEDPOINTER=1)

    # Windows system libraries. Only linked on Windows; macOS builds use the
    # system frameworks JUCE pulls in itself.
    if (WIN32)
        set(BL_WIN_LIBS
            wininet winmm ws2_32 ole32 oleaut32 uuid version shlwapi user32 gdi32
            shell32 comdlg32 imm32 rstrtmgr dwmapi d2d1 d3d11 dxgi dcomp
            windowscodecs setupapi crypt32 secur32 winhttp uxtheme oleacc propsys
            hid shcore dbghelp comctl32 avrt ksuser)
    endif()

    target_link_libraries(Breathline PRIVATE
        juce::juce_audio_utils
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags
        ${BL_WIN_LIBS})

    if (WIN32)
        # The shell icon is drawn from the interface mark by ./build.sh icon and
        # packed into Source/platform/breathline.ico. Both binaries carry it.
        target_sources(Breathline_Standalone PRIVATE
            Source/platform/win_manifest.rc
            Source/platform/win_icon.rc)

        target_sources(Breathline_VST3 PRIVATE
            Source/platform/dll_manifest.rc
            Source/platform/dll_icon.rc)

        set_source_files_properties(
            Source/platform/win_manifest.rc
            Source/platform/win_icon.rc
            Source/platform/dll_manifest.rc
            Source/platform/dll_icon.rc
            PROPERTIES COMPILE_FLAGS "--include-dir=${CMAKE_CURRENT_SOURCE_DIR}/Source/platform")

        # The .rc files name breathline.ico, which CMake cannot see inside them,
        # so without this ./build.sh icon would leave the previously linked icon
        # in both binaries.
        set_source_files_properties(
            Source/platform/win_icon.rc
            Source/platform/dll_icon.rc
            PROPERTIES OBJECT_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/Source/platform/breathline.ico")
    endif()

    if (MINGW)
        foreach (blTarget Breathline Breathline_VST3 Breathline_Standalone)
            if (TARGET ${blTarget})
                target_link_options(${blTarget} PRIVATE -static -static-libgcc -static-libstdc++)
            endif()
        endforeach()
    endif()

    # -----------------------------------------------------------------------
    # Console smoke harness: runs a synthetic vocal through the real processor,
    # checks the invariants, and writes editor snapshots to PNG.
    # -----------------------------------------------------------------------
    add_executable(BreathlineSmoke
        Tests/smoke.cpp
        Source/PluginProcessor.cpp
        Source/PluginEditor.cpp
        Source/Parameters.cpp
        Source/ui/BreathGraph.cpp
        ${BL_CORE_SOURCES})

    target_include_directories(BreathlineSmoke PRIVATE Source)

    if (WIN32)
        # JUCE calls TaskDialogIndirect, which only exists in the version 6
        # common controls, so every GUI-linked binary carries the manifest that
        # asks for them. No shell icon: this is a console tool.
        target_sources(BreathlineSmoke PRIVATE Source/platform/win_manifest.rc)
    endif()

    target_compile_definitions(BreathlineSmoke PRIVATE
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_DISPLAY_SPLASH_SCREEN=0
        JUCE_MODAL_LOOPS_PERMITTED=1
        JUCE_STRICT_REFCOUNTEDPOINTER=1)

    target_link_libraries(BreathlineSmoke PRIVATE
        juce::juce_audio_utils
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags
        ${BL_WIN_LIBS})

    if (MINGW)
        target_link_options(BreathlineSmoke PRIVATE -static -static-libgcc -static-libstdc++)
    endif()

    set_target_properties(BreathlineSmoke PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")

    # -----------------------------------------------------------------------
    # Icon generator: draws the interface mark at every Windows icon size and
    # packs Source/platform/breathline.ico, which the two .rc files above embed.
    # Run with ./build.sh icon.
    # -----------------------------------------------------------------------
    juce_add_console_app(BreathlineIcon PRODUCT_NAME "breathline-icon")

    target_sources(BreathlineIcon PRIVATE Tools/IconGen.cpp)

    if (WIN32)
        target_sources(BreathlineIcon PRIVATE Source/platform/win_manifest.rc)
    endif()

    target_include_directories(BreathlineIcon PRIVATE Source)

    target_compile_definitions(BreathlineIcon PRIVATE
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_DISPLAY_SPLASH_SCREEN=0)

    target_link_libraries(BreathlineIcon PRIVATE
        juce::juce_gui_basics
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags
        ${BL_WIN_LIBS})

    if (MINGW)
        target_link_options(BreathlineIcon PRIVATE -static -static-libgcc -static-libstdc++)
    endif()

    set_target_properties(BreathlineIcon PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
else()
    message(WARNING "JUCE not found at ${BL_JUCE_DIR}; only the DSP tests will build.")
endif()
