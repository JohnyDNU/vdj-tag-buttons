cmake_minimum_required(VERSION 3.20)
# std::filesystem needs macOS 10.15. Ignored on other platforms.
set(CMAKE_OSX_DEPLOYMENT_TARGET "10.15" CACHE STRING "Minimum macOS version")
# The only place the plugin version is set: VirtualDJ shows it in the
# plugin info, and the CI names the packages after it.
project(VdjTagButtons VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Link the C++ runtime statically so the DLL does not depend on the
# Visual C++ redistributable being installed on the DJ machine.
if(MSVC)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    add_compile_options(/W4 /utf-8 /permissive-)
    # Release: optimise for size (a UI plugin, not audio code), drop unused
    # functions and data, and merge identical ones across the whole program.
    add_compile_options($<$<CONFIG:Release>:/O1> $<$<CONFIG:Release>:/Gy>
                        $<$<CONFIG:Release>:/Gw> $<$<CONFIG:Release>:/GL>)
    add_link_options($<$<CONFIG:Release>:/LTCG> $<$<CONFIG:Release>:/OPT:REF>
                     $<$<CONFIG:Release>:/OPT:ICF>)
    set(CMAKE_STATIC_LINKER_FLAGS_RELEASE "${CMAKE_STATIC_LINKER_FLAGS_RELEASE} /LTCG")
else()
    add_compile_options(-Wall -Wextra -Wno-missing-field-initializers)
endif()

# --------------------------------------------------------------------------
# Core logic: no VirtualDJ headers, unit-testable on any platform.
add_library(tagbuttons_core STATIC
    src/core/field_value.cpp
    src/core/host.cpp
    src/core/image.cpp
    src/core/skin_builder.cpp
    src/core/strings.cpp
    src/core/storage.cpp
    src/core/track_editor.cpp
    src/core/word_list.cpp
)
target_include_directories(tagbuttons_core PUBLIC src)
set_target_properties(tagbuttons_core PROPERTIES POSITION_INDEPENDENT_CODE ON)

# --------------------------------------------------------------------------
# Tests
include(CTest)
if(BUILD_TESTING)
    add_executable(core_tests tests/core_tests.cpp)
    target_link_libraries(core_tests PRIVATE tagbuttons_core)
    add_test(NAME core_tests COMMAND core_tests)
endif()

# --------------------------------------------------------------------------
# Plugin (Windows and macOS: VirtualDJ has no other desktop version). The
# SDK headers are not committed; scripts/fetch-sdk.* put them into sdk/.
set(VDJ_SDK_DIR "${CMAKE_CURRENT_SOURCE_DIR}/sdk" CACHE PATH "Folder with vdjPlugin8.h")

if(NOT (WIN32 OR APPLE))
    message(STATUS "Not Windows or macOS: only the core library and tests are built.")
elseif(EXISTS "${VDJ_SDK_DIR}/vdjPlugin8.h")
    # Two variants from the same source:
    #   TagButtons   - general plugin (Plugins64/Other or AutoStart)
    #   TagButtonsFx - pass-through sound effect (Plugins64/SoundEffect)
    function(add_tag_buttons_plugin_options target is_dsp)
        # SYSTEM: no warnings from the third-party SDK headers.
        target_include_directories(${target} SYSTEM PRIVATE "${VDJ_SDK_DIR}")
        target_include_directories(${target} PRIVATE src)
        target_compile_definitions(${target} PRIVATE TAGBUTTONS_DSP=${is_dsp}
            TAGBUTTONS_VERSION="${PROJECT_VERSION}")
        target_link_libraries(${target} PRIVATE tagbuttons_core)
        if(MSVC)
            # The SDK declares DllGetClassObject with dllexport; the linker warns
            # that COM entry points should be PRIVATE. VirtualDJ resolves it by name.
            target_link_options(${target} PRIVATE /ignore:4104)
        endif()
    endfunction()

    function(add_tag_buttons_plugin target is_dsp)
        set(sources src/plugin/tag_buttons_plugin.cpp src/plugin/debug_log.cpp)
        if(APPLE)
            add_library(${target} MODULE ${sources})
            set_target_properties(${target} PROPERTIES
                BUNDLE TRUE
                BUNDLE_EXTENSION bundle
                CXX_VISIBILITY_PRESET hidden
                MACOSX_BUNDLE_GUI_IDENTIFIER "com.github.vdj-tag-buttons.${target}"
                MACOSX_BUNDLE_BUNDLE_NAME "${target}"
                MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
                MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}")
            target_link_libraries(${target} PRIVATE "-framework CoreFoundation")
        else()
            add_library(${target} SHARED ${sources})
        endif()
        add_tag_buttons_plugin_options(${target} ${is_dsp})
    endfunction()

    add_tag_buttons_plugin(TagButtons 0)
    add_tag_buttons_plugin(TagButtonsFx 1)

    # Plugin tests: the plugin class against a fake VirtualDJ (the SDK's
    # callback interface), once per variant.
    if(BUILD_TESTING AND WIN32)
        foreach(variant IN ITEMS 0 1)
            set(test_target plugin_tests_${variant})
            add_executable(${test_target} tests/plugin_tests.cpp
                src/plugin/tag_buttons_plugin.cpp src/plugin/debug_log.cpp)
            add_tag_buttons_plugin_options(${test_target} ${variant})
            add_test(NAME ${test_target} COMMAND ${test_target})
        endforeach()
    endif()
else()
    message(WARNING "vdjPlugin8.h not found in ${VDJ_SDK_DIR}: only the core library and tests will be built. Run scripts/fetch-sdk.ps1, .cmd or .sh.")
endif()
