cmake_minimum_required (VERSION 3.31)

# SSO-25 (Lowrey Festival organ), built on YUP (https://github.com/kunitoki/yup).
#
#   cmake -G Ninja -B build -DCMAKE_BUILD_TYPE=Release [-DYUP_DIR=/path/to/yup]
#   cmake --build build --target sso25_vst3_plugin sso25_clap_plugin sso25_standalone_plugin
#
# YUP_DIR: a local YUP checkout. Left empty, CMake clones the commit this port was made with.

# The oldest macOS the Mac build runs on. Without it the compiler targets the macOS of the build
# machine (0.8.2 needed macOS 15 and was refused by every older Mac). 10.14 (Mojave) for the Intel half,
# with the changes of cmake/sso25_old_macs.cmake; the compiler itself makes the Apple silicon half for
# 11.0, the first macOS it had. An iOS toolchain sets its own.
if (NOT CMAKE_TOOLCHAIN_FILE)
    set (CMAKE_OSX_DEPLOYMENT_TARGET "10.14" CACHE STRING "Oldest macOS the build runs on")
endif()

set (target_name sso25)
set (target_version "0.8.5")   # four parts are fine; the AU number: cmake/sso25_au_version.cmake
project (${target_name} VERSION ${target_version})
if (APPLE)
    enable_language (OBJC OBJCXX)   # YUP's Apple sources are Objective-C++
endif()

# Windows: the C++ runtime goes inside the plugin (no Visual C++ Redistributable needed on the user's machine)
set (CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
set (SMTG_USE_STATIC_CRT ON CACHE BOOL "" FORCE)   # the VST3 SDK sets its own runtime flag

set (YUP_DIR "" CACHE PATH "Path to a YUP checkout (leave empty to download)")
set (YUP_GIT_COMMIT 825dbebe31adee7edb45b6364842a30e1fef6ba6)

# Only what the plugin needs: no YUP examples, tests or plugin validators.
set (YUP_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set (YUP_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set (YUP_BUILD_PLUGINS OFF CACHE BOOL "" FORCE)
set (YUP_ENABLE_VST3_VALIDATOR OFF CACHE BOOL "" FORCE)
set (YUP_ENABLE_CLAP_VALIDATOR OFF CACHE BOOL "" FORCE)
set (YUP_ENABLE_AUVAL_VALIDATOR OFF CACHE BOOL "" FORCE)
set (YUP_ENABLE_PLUGINVAL OFF CACHE BOOL "" FORCE)

# YUP registers every module and downloads the third-party sources of each one, even of the
# modules this plugin never links (audio file codecs, sqlite). An empty marker stands in for those,
# so that a build machine without access to their download hosts still configures.
foreach (unused flac_library libogg libvorbis opus_library sqlite3_library)
    file (WRITE "${CMAKE_BINARY_DIR}/externals/${unused}/NOT_USED_BY_SSO25" "")
endforeach()

if (YUP_DIR)
    add_subdirectory (${YUP_DIR} yup)
else()
    include (FetchContent)
    FetchContent_Declare (yup
        GIT_REPOSITORY https://github.com/kunitoki/yup.git
        GIT_TAG ${YUP_GIT_COMMIT})
    FetchContent_MakeAvailable (yup)
endif()

# The changes SSO-25 makes to the downloaded YUP code (identity of 1.0.0, MIDI controllers, host
# and window fixes): each looks for the exact YUP code it changes and stops the configure when that
# code is not there any more. See cmake/sso25_yup_patches.cmake.
if (YUP_DIR)
    set (sso25_yup_src "${YUP_DIR}")
else()
    set (sso25_yup_src "${yup_SOURCE_DIR}")
endif()
include (cmake/sso25_yup_patches.cmake)

# In the browser (Emscripten): only the Standalone app, on a web page; see cmake/sso25_web.cmake
set (sso25_web_args "")
if (EMSCRIPTEN)
    include (cmake/sso25_web.cmake)
    set (sso25_web_args CUSTOM_SHELL "${sso25_web_shell}")
endif()

# The panel lettering: Liberation without the alphabets the panel never uses (Resources/fonts/subset.py; SIL Open
# Font License: Resources/fonts/OFL.txt)
yup_add_embedded_binary_resources (sso25_assets
    OUT_DIR assets
    HEADER BinaryData.h
    NAMESPACE BinaryData
    RESOURCE_NAMES SansBold SansRegular MonoRegular SerifRegular SerifItalic
    RESOURCES
        ${CMAKE_CURRENT_LIST_DIR}/Resources/fonts/SSO25Sans-Bold.ttf
        ${CMAKE_CURRENT_LIST_DIR}/Resources/fonts/SSO25Sans-Regular.ttf
        ${CMAKE_CURRENT_LIST_DIR}/Resources/fonts/SSO25Mono-Regular.ttf
        ${CMAKE_CURRENT_LIST_DIR}/Resources/fonts/SSO25Serif-Regular.ttf
        ${CMAKE_CURRENT_LIST_DIR}/Resources/fonts/SSO25SerifTabs-BoldItalic.ttf)

yup_audio_plugin (
    TARGET_NAME ${target_name}
    TARGET_VERSION ${target_version}
    TARGET_APP_ID "com.derickgtwk.sso25"
    TARGET_APP_NAMESPACE "derickgtwk"
    TARGET_CXX_STANDARD 20
    TARGET_IDE_GROUP "SSO-25"
    # the CLAP id and the name of SSO-25 1.0.0 (JUCE), so that projects saved with it open; DAWs find
    # a plugin by its IDs, the vendor is only shown (1.0.0 said "Lowrey Project")
    PLUGIN_ID "com.derickgtwk.sso25"
    PLUGIN_NAME "SSO-25"
    PLUGIN_VENDOR "derickgtwk"
    PLUGIN_EMAIL ""
    PLUGIN_VERSION "${target_version}"
    PLUGIN_DESCRIPTION "Lowrey Lincolnwood spinet organ"
    PLUGIN_URL "https://github.com/Derickgtwk/sso25"
    PLUGIN_IS_SYNTH ON
    PLUGIN_IS_MONO OFF
    PLUGIN_CLAP_FEATURES instrument synthesizer stereo
    PLUGIN_VST3_CATEGORIES Instrument Synth
    PLUGIN_CREATE_CLAP ON
    PLUGIN_CREATE_VST3 ON
    PLUGIN_CREATE_AU ON
    PLUGIN_CREATE_LV2 ON
    PLUGIN_CREATE_STANDALONE ON
    PLUGIN_AU_MANUFACTURER "Lwry"
    PLUGIN_AU_SUBTYPE "Lfst"
    PLUGIN_COPY_AFTER_BUILD OFF
    ${sso25_web_args}
    MODULES
        yup::yup_gui
        yup::yup_gui_dialogs
        yup::yup_gui_theme
        yup::yup_audio_processors)
if (EMSCRIPTEN)
    target_link_options (sso25_standalone_plugin PRIVATE "SHELL:--pre-js \"${CMAKE_CURRENT_SOURCE_DIR}/cmake/sso25_web_pre.js\"")
    set_property (TARGET sso25_standalone_plugin APPEND PROPERTY LINK_DEPENDS "${sso25_web_shell}" "${CMAKE_CURRENT_SOURCE_DIR}/cmake/sso25_web_pre.js")
endif()
if (APPLE AND NOT EMSCRIPTEN AND NOT IOS)
    include (cmake/sso25_au_version.cmake)
    sso25_fix_au_version ("${CMAKE_CURRENT_BINARY_DIR}/${target_name}_au_plugin.plist" "${target_version}")
endif()
sso25_patch_sdl()   # SDL exists from here on (cmake/sso25_host_fixes.cmake)
sso25_patch_sdl_graphics()   # (cmake/sso25_linux_graphics.cmake)

target_sources (${target_name}_shared PRIVATE
    Source/PluginProcessor.cpp
    Source/FactoryPresets.cpp
    Source/PluginEditor.cpp
    Source/Skin.cpp
    Source/DiagLog.cpp)
target_include_directories (${target_name}_shared PRIVATE Source)
target_include_directories (${target_name}_shared PRIVATE ${CMAKE_BINARY_DIR}/assets)
add_dependencies (${target_name}_shared sso25_assets)

# Standalone drivers. Linux: JACK besides ALSA, which is also how the Standalone plays through
# PipeWire (pipewire-jack). libjack is opened when the app starts, so the app still runs where JACK
# is not installed (the JACK driver is then not in the list). YUP's device code is built in the
# shared code; the plugins never open a device.
if (UNIX AND NOT APPLE)
    target_compile_definitions (${target_name}_shared PRIVATE YUP_JACK=1)
endif()

# Windows: ASIO in the Standalone app (owner, 2026-12-13), from Steinberg's ASIO SDK under its GPLv3
# license, so the Windows Standalone app is distributed under the GPL version 3 (the plugins don't
# have ASIO; Source/standalone/AsioDeviceType.cpp). The SDK is downloaded here and checked; without
# it (no network, or -DSSO25_ASIO=OFF) the app is built with WASAPI and DirectSound only.
option (SSO25_ASIO "Windows Standalone: ASIO driver (Steinberg ASIO SDK, GPLv3)" ON)
if (WIN32 AND SSO25_ASIO AND TARGET ${target_name}_standalone_plugin)
    set (sso25_asio_dir "${CMAKE_BINARY_DIR}/externals/asiosdk")
    if (NOT EXISTS "${sso25_asio_dir}/ASIOSDK/common/iasiodrv.h")
        file (DOWNLOAD "https://download.steinberg.net/sdk_downloads/ASIO-SDK_2.3.4_2025-10-15.zip"
            "${CMAKE_BINARY_DIR}/externals/asiosdk.zip"
            EXPECTED_HASH SHA256=d5ebf0c20dd2c5f43771fd0c1418f4b361bf52434ee670097cfa6b3a335e2eca
            STATUS sso25_asio_status)
        list (GET sso25_asio_status 0 sso25_asio_code)
        if (sso25_asio_code EQUAL 0)
            file (ARCHIVE_EXTRACT INPUT "${CMAKE_BINARY_DIR}/externals/asiosdk.zip" DESTINATION "${sso25_asio_dir}")
        endif()
    endif()
    if (EXISTS "${sso25_asio_dir}/ASIOSDK/common/iasiodrv.h")
        message (STATUS "SSO-25: Standalone with ASIO (ASIO SDK 2.3.4, GPLv3)")
        target_sources (${target_name}_standalone_plugin PRIVATE Source/standalone/AsioDeviceType.cpp)
        target_include_directories (${target_name}_standalone_plugin PRIVATE "${sso25_asio_dir}/ASIOSDK/common")
        target_compile_definitions (${target_name}_standalone_plugin PRIVATE SSO25_ASIO=1)
    else()
        message (WARNING "SSO-25: the ASIO SDK could not be downloaded; the Standalone is built without ASIO")
    endif()
endif()

# The font objects go into every plugin binary (an OBJECT library linked straight to each target).
foreach (binary standalone_plugin vst3_plugin clap_plugin lv2_plugin lv2_ttl_generator au_plugin)
    if (TARGET ${target_name}_${binary})
        target_link_libraries (${target_name}_${binary} PRIVATE sso25_assets)
    endif()
endforeach()

# Windows 7: a stand-in for the only function newer than Windows 7 that the C++ library asks for, and
# the shader compiler loaded only when the window opens, so that the plugin loads where the update that
# brings it is missing (Source/Windows7.cpp, cmake/sso25_d3d_device.inl). For such a computer the panel's
# shaders are compiled here, by a tool made of rive's own shader code, and go inside every plugin file.
if (MSVC)
    set (sso25_rive "${sso25_yup_src}/thirdparty/rive")
    add_executable (sso25_shader_pack cmake/sso25_shader_pack.cpp)
    target_compile_features (sso25_shader_pack PRIVATE cxx_std_20)
    target_compile_definitions (sso25_shader_pack PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN _USE_MATH_DEFINES)
    target_include_directories (sso25_shader_pack PRIVATE
        "${sso25_rive}" "${sso25_rive}/include" "${sso25_rive}/source" "${sso25_rive}/source/renderer"
        "${sso25_rive}/source/renderer/generated/shaders")
    target_link_libraries (sso25_shader_pack PRIVATE d3dcompiler)
    set (sso25_shader_pack_h "${CMAKE_BINARY_DIR}/shaders/sso25_shader_pack.h")
    file (MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/shaders")
    add_custom_command (OUTPUT "${sso25_shader_pack_h}"
        COMMAND sso25_shader_pack "${sso25_shader_pack_h}"
        DEPENDS sso25_shader_pack COMMENT "Compiling the panel's shaders" VERBATIM)
    add_custom_target (sso25_shader_pack_header DEPENDS "${sso25_shader_pack_h}")

    foreach (binary standalone_plugin vst3_plugin clap_plugin lv2_plugin)
        if (TARGET ${target_name}_${binary})
            target_sources (${target_name}_${binary} PRIVATE Source/Windows7.cpp Source/WindowsShaders.cpp)
            target_include_directories (${target_name}_${binary} PRIVATE "${CMAKE_BINARY_DIR}/shaders")
            add_dependencies (${target_name}_${binary} sso25_shader_pack_header)
            target_link_libraries (${target_name}_${binary} PRIVATE delayimp)
            target_link_options (${target_name}_${binary} PRIVATE "/DELAYLOAD:D3DCOMPILER_47.dll")
        endif()
    endforeach()
endif()

# Linux: the VST3 exports only its entry points, as YUP already does for the CLAP and LV2. It exported
# all of SDL 3 too (over 4000 names), and Linux lets a name the DAW has loaded first replace the
# plugin's own: in a DAW that uses SDL 2 the organ's SDL 3 calls went to SDL 2, no window opened and
# the DAW hung. CI checks the names (build.yml).
if (UNIX AND NOT APPLE AND TARGET ${target_name}_vst3_plugin)
    set (sso25_vst3_exports "${CMAKE_CURRENT_BINARY_DIR}/${target_name}_vst3_plugin_exports.map")
    file (WRITE "${sso25_vst3_exports}" "{\n  global:\n    GetPluginFactory;\n    ModuleEntry;\n    ModuleExit;\n  local:\n    *;\n};\n")
    target_link_options (${target_name}_vst3_plugin PRIVATE "LINKER:--version-script=${sso25_vst3_exports}")
endif()

# Offline engine test (no framework): renders demo WAVs and checks tuning, locking and foldback.
add_executable (EngineTest tests/EngineTest.cpp)
target_include_directories (EngineTest PRIVATE Source)
target_compile_features (EngineTest PRIVATE cxx_std_17)
find_package (Threads REQUIRED)   # the editor note queue test runs a producer thread
target_link_libraries (EngineTest PRIVATE Threads::Threads)
if (MSVC)
    # its many engines (50 KB each) are locals, and MSVC gives each its own place in main's frame: more than
    # Windows' 1 MB of stack. The size Linux and macOS give a main thread:
    target_link_options (EngineTest PRIVATE /STACK:8388608)
endif()

# Envelope tests (keying, sustain, firing system): time constants, steps, NaN/Inf, denormals
add_executable (EnvelopeTest tests/EnvelopeTest.cpp)
target_include_directories (EnvelopeTest PRIVATE Source)
target_compile_features (EnvelopeTest PRIVATE cxx_std_17)
# Glide / vibrato line tests (Dwg. 6): time constants, real pitch, steps, block size, rest states
add_executable (GlideTest tests/GlideTest.cpp)
target_include_directories (GlideTest PRIVATE Source)
target_compile_features (GlideTest PRIVATE cxx_std_17)
# Marimba Repeat tests: strike rate, first strike, release, block size, off = unchanged
add_executable (RepeatTest tests/RepeatTest.cpp)
target_include_directories (RepeatTest PRIVATE Source)
target_compile_features (RepeatTest PRIVATE cxx_std_17)
# Percussion tests: length, new strikes, the bass that stays, Flute / Reed, repeat and sync, off = unchanged
add_executable (PercussionTest tests/PercussionTest.cpp)
target_include_directories (PercussionTest PRIVATE Source)
target_compile_features (PercussionTest PRIVATE cxx_std_17)
# Rest test: built as the web version is, without flush-to-zero: nothing keeps the processor busy once the keys are up
add_executable (RestTest tests/RestTest.cpp)
target_include_directories (RestTest PRIVATE Source)
target_compile_features (RestTest PRIVATE cxx_std_17)

# A minimal VST3 host that loads the built plugin and plays it (tests the binary as a DAW would load it).
include (FetchContent)
FetchContent_GetProperties (vst3sdk SOURCE_DIR sso25_vst3sdk_dir)
if (APPLE)   # the test hosts' windows, mouse and pictures there (tests/host_window.h)
    add_library (HostWindowMac STATIC EXCLUDE_FROM_ALL tests/host_window_mac.mm)
    target_compile_features (HostWindowMac PRIVATE cxx_std_17)
    target_compile_options (HostWindowMac PRIVATE -fobjc-arc)
    target_link_libraries (HostWindowMac PUBLIC "-framework Cocoa")
    # The test hosts themselves (std::filesystem, for one) need no Mac older than the ones they run on
    target_compile_options (HostWindowMac PUBLIC -mmacosx-version-min=11.0)
    target_link_options (HostWindowMac PUBLIC -mmacosx-version-min=11.0)
endif()
if (APPLE)
    add_executable (AuZoo EXCLUDE_FROM_ALL tests/AuZoo.mm)   # generated hosts of the Audio Unit
    target_compile_features (AuZoo PRIVATE cxx_std_17)
    target_compile_options (AuZoo PRIVATE -fobjc-arc)
    target_link_libraries (AuZoo PRIVATE HostWindowMac "-framework AudioToolbox" "-framework CoreAudio" "-framework Metal" "-framework QuartzCore")
endif()
if (sso25_vst3sdk_dir)
    add_executable (Vst3Host tests/Vst3Host.cpp ${sso25_vst3sdk_dir}/pluginterfaces/base/funknown.cpp)
    target_include_directories (Vst3Host PRIVATE ${sso25_vst3sdk_dir})
    target_compile_features (Vst3Host PRIVATE cxx_std_17)
    if (WIN32)
        target_link_libraries (Vst3Host PRIVATE psapi)
    elseif (APPLE)
        target_link_libraries (Vst3Host PRIVATE HostWindowMac)
    elseif (UNIX)
        target_link_libraries (Vst3Host PRIVATE ${CMAKE_DL_LIBS})
    endif()
    # A zoo of generated hosts (threads, many instances, the editor, DAW habits) built on Vst3Host
    add_executable (Vst3Zoo tests/Vst3Zoo.cpp ${sso25_vst3sdk_dir}/pluginterfaces/base/funknown.cpp)
    target_include_directories (Vst3Zoo PRIVATE ${sso25_vst3sdk_dir} tests)
    target_compile_features (Vst3Zoo PRIVATE cxx_std_17)
    if (WIN32)
        target_link_libraries (Vst3Zoo PRIVATE psapi)
    elseif (APPLE)
        target_link_libraries (Vst3Zoo PRIVATE HostWindowMac)
    elseif (UNIX)
        find_package (X11 REQUIRED)
        find_package (Threads REQUIRED)
        target_link_libraries (Vst3Zoo PRIVATE ${CMAKE_DL_LIBS} X11::X11 X11::Xtst Threads::Threads)   # XTest clicks in the panel
    endif()
endif()

# A minimal CLAP host: the same MIDI checks as Vst3Host's "midi" mode, through CLAP.
if (EXISTS "${CMAKE_BINARY_DIR}/externals/clap/include/clap/clap.h")
    add_executable (ClapHost tests/ClapHost.cpp)
    target_include_directories (ClapHost PRIVATE "${CMAKE_BINARY_DIR}/externals/clap/include")
    target_compile_features (ClapHost PRIVATE cxx_std_17)
    if (APPLE)
        target_link_libraries (ClapHost PRIVATE HostWindowMac)
    elseif (UNIX)
        find_package (X11 REQUIRED)   # the "gui" mode opens the plugin window in an X11 window
        target_link_libraries (ClapHost PRIVATE ${CMAKE_DL_LIBS} X11::X11)
    endif()
    # A zoo of generated CLAP hosts (threads, many instances, the window, CLAP thread rules)
    add_executable (ClapZoo tests/ClapZoo.cpp)
    target_include_directories (ClapZoo PRIVATE "${CMAKE_BINARY_DIR}/externals/clap/include")
    target_compile_features (ClapZoo PRIVATE cxx_std_17)
    if (APPLE)
        target_link_libraries (ClapZoo PRIVATE HostWindowMac)
    elseif (UNIX)
        find_package (Threads REQUIRED)
        target_link_libraries (ClapZoo PRIVATE ${CMAKE_DL_LIBS} X11::X11 X11::Xtst Threads::Threads)   # XTest drags the resize corner
    endif()
endif()
