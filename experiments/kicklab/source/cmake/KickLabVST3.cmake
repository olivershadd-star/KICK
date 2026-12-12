# SPDX-License-Identifier: AGPL-3.0-or-later
set(KICK_VST3_SDK_PATH "" CACHE PATH "Local checkout of the Steinberg VST 3 SDK")
set(KICK_VST3_VERSION "${PROJECT_VERSION}" CACHE STRING "KICK Lab VST3 version")
set(SMTG_ENABLE_VSTGUI_SUPPORT OFF CACHE BOOL "" FORCE)
set(SMTG_ENABLE_VST3_PLUGIN_EXAMPLES OFF CACHE BOOL "" FORCE)
set(SMTG_ENABLE_VST3_HOSTING_EXAMPLES OFF CACHE BOOL "" FORCE)
set(SMTG_CREATE_PLUGIN_LINK OFF CACHE BOOL "" FORCE)
set(SMTG_RUN_VST_VALIDATOR OFF CACHE BOOL "" FORCE)
if(CMAKE_CROSSCOMPILING)
    set(SMTG_CREATE_MODULE_INFO OFF CACHE BOOL "" FORCE)
endif()

if(KICK_VST3_SDK_PATH)
    set(SDK_ROOT "${KICK_VST3_SDK_PATH}")
    add_subdirectory("${SDK_ROOT}" "${CMAKE_CURRENT_BINARY_DIR}/vst3-sdk" EXCLUDE_FROM_ALL)
else()
    include(FetchContent)
    FetchContent_Declare(kick_vst3_sdk
        GIT_REPOSITORY https://github.com/steinbergmedia/vst3sdk.git
        GIT_TAG 3cdf9ca5d1f5b1b21e0a86832aa4abe55607bd96
        GIT_SUBMODULES base cmake pluginterfaces public.sdk
        GIT_SUBMODULES_RECURSE FALSE
    )
    FetchContent_GetProperties(kick_vst3_sdk)
    if(NOT kick_vst3_sdk_POPULATED)
        FetchContent_Populate(kick_vst3_sdk)
    endif()
    set(SDK_ROOT "${kick_vst3_sdk_SOURCE_DIR}")
    add_subdirectory("${SDK_ROOT}" "${kick_vst3_sdk_BINARY_DIR}" EXCLUDE_FROM_ALL)
endif()

smtg_enable_vst3_sdk()
smtg_add_vst3plugin(KickLabVST3 PACKAGE_NAME "KICK Lab"
    SOURCES_LIST src/vst3.cpp src/windows.cpp
    "${SDK_ROOT}/public.sdk/source/vst/vstsinglecomponenteffect.cpp")
target_link_libraries(KickLabVST3 PRIVATE kicklab_engine sdk winmm avrt comdlg32 shell32 gdi32 gdiplus ole32 advapi32 uuid)
target_compile_definitions(KickLabVST3 PRIVATE
    UNICODE _UNICODE KICKLAB_HOSTED
    KICKLAB_VERSION=L"${KICK_VST3_VERSION}" KICKLAB_PLUGIN_VERSION="${KICK_VST3_VERSION}")
if(MSVC)
    target_compile_options(KickLabVST3 PRIVATE /utf-8)
    target_link_options(KickLabVST3 PRIVATE /STACK:8388608)
elseif(MINGW)
    target_link_options(KickLabVST3 PRIVATE -static)
endif()
if(NOT CMAKE_CONFIGURATION_TYPES)
    set_target_properties(KickLabVST3 PROPERTIES
        LIBRARY_OUTPUT_DIRECTORY "$<TARGET_PROPERTY:KickLabVST3,SMTG_PLUGIN_PACKAGE_PATH>/Contents/x86_64-win")
endif()

set(kick_bundle "$<TARGET_GENEX_EVAL:KickLabVST3,$<TARGET_PROPERTY:KickLabVST3,SMTG_PLUGIN_PACKAGE_PATH>>")
add_custom_command(TARGET KickLabVST3 POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/demo-kit"
        "${kick_bundle}/Contents/Resources/demo-kit"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${SDK_ROOT}/LICENSE.txt"
        "${kick_bundle}/Contents/Resources/VST3-SDK-LICENSE.txt"
    VERBATIM)
add_executable(KickLab-VST3-Host-Test tests/vst3_host_test.cpp
    "${SDK_ROOT}/public.sdk/source/common/memorystream.cpp"
    "${SDK_ROOT}/public.sdk/source/vst/hosting/module_win32.cpp")
target_link_libraries(KickLab-VST3-Host-Test PRIVATE sdk_hosting sdk_common user32)
target_compile_definitions(KickLab-VST3-Host-Test PRIVATE UNICODE _UNICODE)
if(MINGW)
    target_link_options(KickLab-VST3-Host-Test PRIVATE -static)
endif()
if(NOT CMAKE_CROSSCOMPILING)
    add_dependencies(KickLabVST3 validator)
    add_test(NAME VST3Validator COMMAND $<TARGET_FILE:validator> "${kick_bundle}")
    add_test(NAME VST3Host COMMAND KickLab-VST3-Host-Test "${kick_bundle}")
endif()
