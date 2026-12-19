cmake_minimum_required(VERSION 3.10)

# WASM Client Libraries Build Configuration
# This CMakeLists.txt builds CSCommon and RealSpace2 as static libraries for WASM

project(WasmClientLibs)

# Emscripten sets CMAKE_SYSTEM_NAME to "Emscripten"
if(NOT CMAKE_SYSTEM_NAME STREQUAL "Emscripten")
    message(WARNING "This CMakeLists.txt is designed for Emscripten builds.")
endif()

# Set C++ standard
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Default to Debug if not specified
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE "Debug" CACHE STRING "Build type" FORCE)
endif()
message(STATUS "Build type: ${CMAKE_BUILD_TYPE}")

# Browser UI regression harness exports. This option is deliberately off by
# default so production artifacts contain no test API.
option(GUNZ_UI_TEST_HARNESS "Build browser UI test probes" OFF)
if(GUNZ_UI_TEST_HARNESS)
    add_compile_definitions(GUNZ_UI_TEST_HARNESS=1)
    set(GUNZ_UI_TEST_EXPORTS ",'_WasmGetUiTestStatus','_WasmUiTestKey','_WasmUiTestMouseButton','_WasmUiTestRequestSuicide','_WasmUiTestToggleHelp','_WasmUiTestShowQuestKo','_WasmUiTestSetQuestHpAp','_WasmUiTestCreateStage','_WasmUiTestStartStage','_WasmUiTestDismissGenericConfirm','_WasmUiTestCreateCharacter','_WasmUiTestJoinStage','_WasmUiTestSetTeam','_WasmUiTestSetReady','_WasmUiTestReportKilledBy','_WasmUiTestSetTdmStage','_WasmUiTestSetQuestStage','_WasmUiTestFinishGame','_WasmUiTestEnterLobby','_WasmUiTestSelectCurrentCharacter','_WasmUiTestLoginWithPassword','_WasmUiTestShowGreeter','_WasmUiTestReturnToLogin','_WasmUiTestShowResizeConfirm','_WasmUiTestShowNetworkPortConfirm','_WasmUiTestShowGenericConfirm','_WasmUiTestShowCombatTdmInfo','_WasmUiTestHideCombatTdmInfo','_WasmUiTestIsWidgetVisible','_WasmUiTestOpenClanCreateDialog','_WasmUiTestSelectLobbyFriendTab','_WasmUiTestSelectLobbyClanTab','_WasmUiTestSelectLobbyChannelTab','_WasmUiTestFocusActionKey','_WasmUiTestGetActionKey'")
    string(APPEND GUNZ_UI_TEST_EXPORTS ",'_WasmUiTestShowScreenEffect'")
    string(APPEND GUNZ_UI_TEST_EXPORTS ",'_WasmUiTestSelectQuestStageItem'")
    string(APPEND GUNZ_UI_TEST_EXPORTS ",'_WasmUiTestLeaveBattle','_WasmUiTestForcedEntry'")
else()
    set(GUNZ_UI_TEST_EXPORTS "")
endif()

# Warning suppressions apply to all build types
add_compile_options(-Wno-inconsistent-missing-override -Wno-nonportable-include-path)

# Build-type-specific flags
if(CMAKE_BUILD_TYPE STREQUAL "Release")
    add_compile_options(-O3 -DNDEBUG -flto)
    add_link_options(-O3 -flto)
    add_compile_definitions(_PUBLISH)  # suppress all mlog/MLog/DMLog across ALL targets
else()
    add_compile_options(-g -O0)
    add_link_options(-g)
endif()

# Disable precompiled headers for WASM
set(CMAKE_DISABLE_PRECOMPILE_HEADERS ON)

# blake2b: C-only, no C++ dependencies (must not inherit MDebugShim.h)
add_library(blake2b STATIC ../sdk/blake2/blake2b-ref.c)
target_include_directories(blake2b PUBLIC ../sdk/blake2)
target_compile_definitions(blake2b PRIVATE NATIVE_LITTLE_ENDIAN)

# libwebp decoder: C-only, decode-only subset of Google's libwebp 1.3.2
file(GLOB WEBP_DEC_SRCS ../sdk/libwebp/src/dec/*.c)
file(GLOB WEBP_DSP_SRCS ../sdk/libwebp/src/dsp/*.c)
file(GLOB WEBP_UTILS_SRCS ../sdk/libwebp/src/utils/*.c)
add_library(webpdecode STATIC ${WEBP_DEC_SRCS} ${WEBP_DSP_SRCS} ${WEBP_UTILS_SRCS})
target_include_directories(webpdecode
    PUBLIC ../sdk/libwebp/src      # for consumers: #include "webp/decode.h"
    PRIVATE ../sdk/libwebp         # for internal:  #include "src/dec/vp8i_dec.h"
)
# WEBP_USE_THREAD=0: no pthread dependency for WASM single-threaded build
target_compile_definitions(webpdecode PRIVATE WEBP_USE_THREAD=0)

# Add WASM stubs library
add_library(WasmStubs STATIC
    WasmStubs.cpp
    WasmFileUtils.cpp
    WasmCamera.cpp
    MapViewer.cpp
)

target_include_directories(WasmStubs PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
    ../cml/Include
    ../RealSpace2/Include
    ../CSCommon/Include
    wasm-d3d9-wrapper
    ../sdk/rapidxml/include
    ../Gunz
    ../Mint2/Include
)

# Build cml
file(GLOB CML_SOURCES
    "../cml/source/*.cpp"
)
list(FILTER CML_SOURCES EXCLUDE REGEX "stdafx\\.cpp$")
list(FILTER CML_SOURCES EXCLUDE REGEX "LibPak\\.cpp$")
list(FILTER CML_SOURCES EXCLUDE REGEX "MDebug\\.cpp$")
# Exclude MVK.cpp if it conflicts or handled elsewhere?
# User implemented GetKeyName in MVK.cpp for WASM, so we probably want it.
# Check if WasmStubs has duplicates.

add_library(cml STATIC ${CML_SOURCES})
target_include_directories(cml PUBLIC
    ../cml
    ../cml/Include
    ../sdk/rapidxml/include
    ../sdk/zlib/include
)
target_compile_definitions(cml PUBLIC __EMSCRIPTEN__)
target_compile_options(cml PUBLIC "-include${CMAKE_CURRENT_SOURCE_DIR}/MDebugShim.h")

# Link WasmStubs to cml and blake2b
target_link_libraries(WasmStubs PUBLIC cml blake2b)

target_compile_definitions(WasmStubs PUBLIC
    __EMSCRIPTEN__
)
target_compile_options(WasmStubs PUBLIC "-include${CMAKE_CURRENT_SOURCE_DIR}/MDebugShim.h")

# Build CSCommon
file(GLOB CSCOMMON_SOURCES
    "../CSCommon/Source/*.cpp"
)

# Exclude stdafx.cpp (precompiled header)
list(FILTER CSCOMMON_SOURCES EXCLUDE REGEX "stdafx\\.cpp$")

# Build SafeUDP
file(GLOB SAFEUDP_SOURCES
    "../SafeUDP/source/*.cpp"
)
list(FILTER SAFEUDP_SOURCES EXCLUDE REGEX "stdafx\\.cpp$")

add_library(SafeUDP STATIC
    ${SAFEUDP_SOURCES}
)

target_include_directories(SafeUDP PUBLIC
    ../SafeUDP/Include
    ../CSCommon/Include
    ../cml/Include
    ${CMAKE_CURRENT_SOURCE_DIR}
)
target_compile_definitions(SafeUDP PUBLIC
    __EMSCRIPTEN__
)
target_compile_options(SafeUDP PUBLIC "-include${CMAKE_CURRENT_SOURCE_DIR}/MDebugShim.h")
target_link_libraries(SafeUDP PUBLIC WasmStubs)

# Exclude only MatchServer-specific files
list(FILTER CSCOMMON_SOURCES EXCLUDE REGEX "MServer\\.cpp$")


add_library(CSCommon STATIC
    ${CSCOMMON_SOURCES}
)

target_include_directories(CSCommon PUBLIC
    ../CSCommon          # For stdafx.h
    ${CMAKE_CURRENT_SOURCE_DIR} # For WASM stubs (io.h, etc.)
    ../CSCommon/Include
    ../SafeUDP/Include
    ../cml/Include
    ../sdk                  # For gli/gli.hpp
    ../sdk/rapidxml/include
    ../RealSpace2/Include  # CSCommon depends on some RealSpace2 headers
    wasm-d3d9-wrapper # D3D9 definitions for WASM
    ../sdk/libsodium/include
)

target_compile_definitions(CSCommon PUBLIC
    __EMSCRIPTEN__
)
target_compile_options(CSCommon PUBLIC "-include${CMAKE_CURRENT_SOURCE_DIR}/MDebugShim.h")

# Link WasmStubs to CSCommon
target_link_libraries(CSCommon PUBLIC WasmStubs SafeUDP)

# Build RealSpace2
file(GLOB REALSPACE2_SOURCES
    "../RealSpace2/Source/*.cpp"
)

# Exclude stdafx.cpp and potentially problematic files
list(FILTER REALSPACE2_SOURCES EXCLUDE REGEX "stdafx\\.cpp$")
list(FILTER REALSPACE2_SOURCES EXCLUDE REGEX "Vulkan")
list(FILTER REALSPACE2_SOURCES EXCLUDE REGEX "vulkan")

add_library(RealSpace2 STATIC
    ${REALSPACE2_SOURCES}
)

target_include_directories(RealSpace2 PUBLIC
    ../RealSpace2         # For stdafx.h
    ${CMAKE_CURRENT_SOURCE_DIR} # For WASM stubs
    ../RealSpace2/Include
    ../CSCommon
    ../CSCommon/Include
    ../cml/Include
    ../sdk                  # For gli/gli.hpp
    wasm-d3d9-wrapper # D3D9 definitions for WASM
    ../sdk/bullet/include # Bullet Physics
)

target_compile_definitions(RealSpace2 PUBLIC
    __EMSCRIPTEN__
)
target_compile_options(RealSpace2 PUBLIC "-include${CMAKE_CURRENT_SOURCE_DIR}/MDebugShim.h")

# Link dependencies
target_link_libraries(RealSpace2 PUBLIC
    CSCommon
    WasmStubs
    webpdecode
)

# Build Mint2
file(GLOB MINT2_SOURCES
    "../Mint2/Source/*.cpp"
)
list(FILTER MINT2_SOURCES EXCLUDE REGEX "stdafx\\.cpp$")

add_library(Mint2 STATIC
    ${MINT2_SOURCES}
)

target_include_directories(Mint2 PUBLIC
    ../Mint2             # For stdafx.h
    ${CMAKE_CURRENT_SOURCE_DIR} # For WASM stubs (io.h, etc.)
    ../Mint2/Include
    ../RealSpace2/Include
    ../cml/Include
    wasm-d3d9-wrapper
    ../sdk/rapidxml/include
)

target_compile_definitions(Mint2 PUBLIC __EMSCRIPTEN__)
target_compile_options(Mint2 PUBLIC "-include${CMAKE_CURRENT_SOURCE_DIR}/MDebugShim.h")

# Output library information
message(STATUS "WASM Client Libraries configured:")
message(STATUS "  - WasmStubs")
message(STATUS "  - CSCommon")
message(STATUS "  - RealSpace2")
message(STATUS "  - Mint2") 

add_executable(RInitDisplayTest
    RInitDisplayTest.cpp
    wasm-d3d9-wrapper/d3d9.cpp
)

target_include_directories(RInitDisplayTest PRIVATE
    ../RealSpace2/Include
    ../CSCommon/Include
    ../cml/Include
    wasm-d3d9-wrapper
    ../sdk
    ../sdk/rapidxml/include
    ../CSCommon
)

target_link_libraries(RInitDisplayTest PRIVATE
    RealSpace2
    CSCommon
    WasmStubs
)

target_compile_definitions(RInitDisplayTest PRIVATE
    __EMSCRIPTEN__
)

target_link_options(RInitDisplayTest PRIVATE
    "-sUSE_WEBGL2=1"
    "-sFULL_ES2=1"
    "-sFULL_ES3=1"
    "-sALLOW_MEMORY_GROWTH=1"
    "-sASSERTIONS=1"
    "-sERROR_ON_UNDEFINED_SYMBOLS=0" 
    "--bind"
)


# GunZ Full Client Application
file(GLOB GUNZ_SOURCES
    "../Gunz/*.cpp"
)

# Exclude unnecessary files
list(FILTER GUNZ_SOURCES EXCLUDE REGEX "WinMain\\.cpp$")
list(FILTER GUNZ_SOURCES EXCLUDE REGEX "main\\.cpp$")
list(FILTER GUNZ_SOURCES EXCLUDE REGEX "stdafx\\.cpp$")
list(FILTER GUNZ_SOURCES EXCLUDE REGEX "upnp\\.cpp$")
list(FILTER GUNZ_SOURCES EXCLUDE REGEX "NATUPnP\\.cpp$")
list(FILTER GUNZ_SOURCES EXCLUDE REGEX "ZDirectInput\\.cpp$") # We will use a stub/wrapper if needed, but it's already in WasmStubs or WasmMain
list(FILTER GUNZ_SOURCES EXCLUDE REGEX "ZSoundEngine\\.cpp$")
list(FILTER GUNZ_SOURCES EXCLUDE REGEX "ZSoundFMod\\.cpp$")  # Replaced by WasmSoundEngine.cpp
list(FILTER GUNZ_SOURCES EXCLUDE REGEX "ZMoviePlayer\\.cpp$")
list(FILTER GUNZ_SOURCES EXCLUDE REGEX "ZSteam\\.cpp$")

add_executable(GunzWasm
    WasmMain.cpp
    WasmBridge.cpp
    WasmFileUtils.cpp
    AssetLoader.cpp
    WasmSoundEngine.cpp
    wasm-d3d9-wrapper/d3d9.cpp
    d3d9_text.cpp
    DebugTextureTest.cpp
    ${GUNZ_SOURCES}
)

target_include_directories(GunzWasm PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ../Gunz
    ../RealSpace2/Include
    ../CSCommon/Include
    ../cml/Include
    ../Mint2/Include
    wasm-d3d9-wrapper
    ../sdk
    ../sdk/rapidxml/include
    ../CSCommon
    ../SafeUDP/Include
    ../sdk/zlib/include
    ../RealSound/Include
    ${CMAKE_CURRENT_SOURCE_DIR}/../sdk/libsodium/include
)

target_link_libraries(GunzWasm PRIVATE
    WasmStubs
    RealSpace2
    CSCommon
    Mint2
)

target_compile_definitions(GunzWasm PRIVATE
    __EMSCRIPTEN__
    $<$<NOT:$<STREQUAL:${CMAKE_BUILD_TYPE},Release>>:_ZPROFILER>
    _LOCATOR
    _QUEST
    _QUEST_ITEM
    _MONSTER_BIBLE
    # DEBUG_TEXTURE_TEST  # Uncomment to enable MRS texture loading debug test
)


target_compile_options(GunzWasm PRIVATE "-include${CMAKE_CURRENT_SOURCE_DIR}/MDebugShim.h")

# Set Emscripten specific flags for GunzWasm
# Debug builds: include -g for debugging; Release: strip debug info and assertions
if(CMAKE_BUILD_TYPE STREQUAL "Release")
    set(GUNZ_LINK_DEBUG "")
    set(GUNZ_LINK_ASSERTIONS "-s ASSERTIONS=0")
    set(GUNZ_LINK_CLOSURE "--closure 1")
    set(GUNZ_STACK_CHECK "")
else()
    set(GUNZ_LINK_DEBUG "-g")
    set(GUNZ_LINK_ASSERTIONS "-s ASSERTIONS=1")
    set(GUNZ_LINK_CLOSURE "")
    set(GUNZ_STACK_CHECK "-s STACK_OVERFLOW_CHECK=2")
endif()
set(GUNZ_POST_JS_SOURCES
    ${CMAKE_CURRENT_SOURCE_DIR}/managers_post.js
    ${CMAKE_CURRENT_SOURCE_DIR}/js/features/daily-bounty/daily-bounty.js
    ${CMAKE_CURRENT_SOURCE_DIR}/js/features/google-session-login/google-session-login.js
)
set(GUNZ_POST_JS_BUNDLE ${CMAKE_CURRENT_BINARY_DIR}/gunz_post.js)
add_custom_command(
    OUTPUT ${GUNZ_POST_JS_BUNDLE}
    COMMAND ${CMAKE_COMMAND}
        -DOUTPUT=${GUNZ_POST_JS_BUNDLE}
        "-DINPUTS=${GUNZ_POST_JS_SOURCES}"
        -P ${CMAKE_CURRENT_SOURCE_DIR}/concat_post_js.cmake
    DEPENDS ${GUNZ_POST_JS_SOURCES} ${CMAKE_CURRENT_SOURCE_DIR}/concat_post_js.cmake
    COMMENT "Bundling GunzWasm post-js"
    VERBATIM
)
add_custom_target(GunzWasmPostJs DEPENDS ${GUNZ_POST_JS_BUNDLE})
add_dependencies(GunzWasm GunzWasmPostJs)
set_target_properties(GunzWasm PROPERTIES
    LINK_FLAGS "${GUNZ_LINK_DEBUG} ${GUNZ_LINK_CLOSURE} --bind -s USE_ZLIB=1 -s USE_WEBGL2=1 -s FULL_ES3=1 -s FULL_ES2=1 -s ALLOW_MEMORY_GROWTH=1 -s INITIAL_MEMORY=536870912 -s STACK_SIZE=8388608 ${GUNZ_STACK_CHECK} ${GUNZ_LINK_ASSERTIONS} -s ERROR_ON_UNDEFINED_SYMBOLS=0 -s EXPORTED_FUNCTIONS=['_main','_UpdateTextInput','_UpdateTextInputForWidget','_WasmNet_OnRecvUDP','_WasmNet_OnRead','_WasmNet_OnEvent','_OnAssetLoaded','_WasmAudio_OnMusicEnd','_malloc','_free','_WasmLoginWithGoogle','_WasmLoginWithSession','_WasmGetWidgetRect','_WasmShowPasswordForm','_WasmCancelGoogleLogin','_WasmSetPendingSessionToken','_WasmGetPendingSessionToken','_WasmGetPendingGoogleIdToken','_WasmShowLoginOKButton','_WasmPrepareStoredGoogleSession','_WasmClearGoogleSessionState','_WasmResizeDisplay','_WasmGetLogicalWidth','_WasmGetLogicalHeight'${GUNZ_UI_TEST_EXPORTS}] -s EXPORTED_RUNTIME_METHODS=['ccall','cwrap','FS','stringToUTF8','UTF8ToString','lengthBytesUTF8','addRunDependency','removeRunDependency','HEAPU8','callMain'] -s CASE_INSENSITIVE_FS=1 --shell-file=${CMAKE_CURRENT_SOURCE_DIR}/gunz_shell.html --post-js ${GUNZ_POST_JS_BUNDLE}"
    SUFFIX ".html"
)
# Re-link whenever the HTML shell template or post-js bundle changes
set_property(TARGET GunzWasm APPEND PROPERTY LINK_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/gunz_shell.html)
set_property(TARGET GunzWasm APPEND PROPERTY LINK_DEPENDS ${GUNZ_POST_JS_BUNDLE})
set_property(TARGET GunzWasm APPEND PROPERTY LINK_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/js/features/daily-bounty/daily-bounty.css)
set_property(TARGET GunzWasm APPEND PROPERTY LINK_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/js/shell/gunz-shell.css)

add_custom_command(TARGET GunzWasm POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E rm -rf $<TARGET_FILE_DIR:GunzWasm>/js
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        ${CMAKE_CURRENT_SOURCE_DIR}/js
        $<TARGET_FILE_DIR:GunzWasm>/js
)

# Minimal 2D Test - Phase 1: Colored triangle validation
# Phase 2: Texture upload
# Phase 3: File loading and real asset rendering
add_executable(GunzWasm_Minimal2D
    Minimal2DTest.cpp
    wasm-d3d9-wrapper/d3d9.cpp
)

target_include_directories(GunzWasm_Minimal2D PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    wasm-d3d9-wrapper
)

target_link_libraries(GunzWasm_Minimal2D PRIVATE
    # No engine dependencies for maximum stability
)

target_compile_definitions(GunzWasm_Minimal2D PRIVATE
    __EMSCRIPTEN__
)

# No forced include of MDebugShim.h for this minimal test
# target_compile_options(GunzWasm_Minimal2D PRIVATE "-include${CMAKE_CURRENT_SOURCE_DIR}/MDebugShim.h")

target_link_options(GunzWasm_Minimal2D PRIVATE
    "-sUSE_WEBGL2=1"
    "-sFULL_ES2=1"
    "-sFULL_ES3=1"
    "-sALLOW_MEMORY_GROWTH=1"
    "-sASSERTIONS=1"
    "-sERROR_ON_UNDEFINED_SYMBOLS=0"
    "-sCASE_INSENSITIVE_FS=1"
    "--preload-file=loginbg.jpg"
    "--shell-file=${CMAKE_CURRENT_SOURCE_DIR}/minimal2d_shell.html"
)

set_target_properties(GunzWasm_Minimal2D PROPERTIES SUFFIX ".html")

message(STATUS "Minimal2D test target configured (Phase 1-3: triangle → texture → MRS)")

# MapViewer Application (Standalone)
add_executable(MapViewerWasm
    WasmBindings.cpp
    WasmFileUtils.cpp
    wasm-d3d9-wrapper/d3d9.cpp
)

target_include_directories(MapViewerWasm PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ../RealSpace2/Include
    ../CSCommon/Include
    ../cml/Include
    wasm-d3d9-wrapper
    ../sdk
    ../sdk/rapidxml/include
    ../CSCommon
)

target_link_libraries(MapViewerWasm PRIVATE
    WasmStubs
    RealSpace2
    CSCommon
)

target_compile_definitions(MapViewerWasm PRIVATE
    __EMSCRIPTEN__
)

target_compile_options(MapViewerWasm PRIVATE "-include${CMAKE_CURRENT_SOURCE_DIR}/MDebugShim.h")

# Set Emscripten specific flags for MapViewerWasm
# Similar to GunzWasm but leaner; reuses GUNZ_LINK_DEBUG / GUNZ_LINK_ASSERTIONS
set_target_properties(MapViewerWasm PROPERTIES
    LINK_FLAGS "${GUNZ_LINK_DEBUG} -s USE_ZLIB=1 -s USE_WEBGL2=1 -s FULL_ES3=1 -s FULL_ES2=1 -s ALLOW_MEMORY_GROWTH=1 -s INITIAL_MEMORY=268435456 -s STACK_SIZE=4194304 ${GUNZ_STACK_CHECK} ${GUNZ_LINK_ASSERTIONS} -s ERROR_ON_UNDEFINED_SYMBOLS=0 -s EXPORTED_RUNTIME_METHODS=['ccall','cwrap','FS','stackSave','stackRestore','stackAlloc'] -s CASE_INSENSITIVE_FS=1 --shell-file=${CMAKE_CURRENT_SOURCE_DIR}/mapviewer_shell.html"
    SUFFIX ".html"
)

message(STATUS "MapViewerWasm target configured")
