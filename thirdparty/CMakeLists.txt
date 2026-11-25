# Third-party vendored dependencies for ReXGlue
include(${PROJECT_SOURCE_DIR}/cmake/rexglue_vulkan_stack.cmake)

set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)

#=============================================================================
# Architecture detection
#=============================================================================
if(APPLE AND CMAKE_OSX_ARCHITECTURES)
    # On Apple, CMAKE_OSX_ARCHITECTURES is the target arch; CMAKE_SYSTEM_PROCESSOR
    # reflects the host (e.g. arm64 on Apple Silicon even when cross-building x86_64).
    if("arm64" IN_LIST CMAKE_OSX_ARCHITECTURES)
        set(IS_ARM64 TRUE)
        set(IS_X86_64 FALSE)
    else()
        set(IS_ARM64 FALSE)
        set(IS_X86_64 TRUE)
    endif()
elseif(CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64)$")
    set(IS_ARM64 FALSE)
    set(IS_X86_64 TRUE)
elseif(CMAKE_SYSTEM_PROCESSOR MATCHES "^(aarch64|ARM64|arm64)$")
    set(IS_ARM64 TRUE)
    set(IS_X86_64 FALSE)
else()
    set(IS_ARM64 FALSE)
    set(IS_X86_64 FALSE)
endif()

#=============================================================================
# Verify git submodules are initialized (only vendored ones)
#=============================================================================
set(REQUIRED_SUBMODULES
    cli11
    libmspack
    FFmpeg
    tomlplusplus
    simde
    xxHash
    spdlog
    fmt
    utfcpp
    imgui
)
# SDL3 everywhere except Switch, where libnx backends replace it.
if(NOT REXGLUE_PLATFORM_SWITCH)
    list(APPEND REQUIRED_SUBMODULES sdl3)
endif()

if(REXGLUE_USE_VULKAN)
    list(APPEND REQUIRED_SUBMODULES
        vulkan-headers vulkan-memory-allocator
        spirv-headers spirv-tools glslang
    )
    if(APPLE)
        list(APPEND REQUIRED_SUBMODULES vulkan-loader moltenvk)
    endif()
endif()


if(REXGLUE_ENABLE_TRACY)
    list(APPEND REQUIRED_SUBMODULES tracy)
endif()

if(REXGLUE_BUILD_TESTS)
    list(APPEND REQUIRED_SUBMODULES catch2)
endif()

foreach(submodule ${REQUIRED_SUBMODULES})
    # A non-empty folder counts as present: real git submodules have .git, and
    # Switch fetches sources without it (tools/fetch_thirdparty.py).
    file(GLOB _submodule_files "${CMAKE_CURRENT_SOURCE_DIR}/${submodule}/*")
    if(NOT _submodule_files)
        message(FATAL_ERROR
            "Third-party source '${submodule}' is missing.\n"
            "Please run: python tools/fetch_thirdparty.py\n"
            "from the repository root directory."
        )
    endif()
endforeach()

#=============================================================================
# Header-only libraries (vendored, not in vcpkg)
#=============================================================================

# disruptorplus - lock-free queue (header-only)
add_library(disruptorplus INTERFACE)
target_include_directories(disruptorplus INTERFACE
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/disruptorplus/include>
    $<INSTALL_INTERFACE:include/disruptorplus>)

# renderdoc - RenderDoc API header (header-only)
add_library(renderdoc INTERFACE)
target_include_directories(renderdoc INTERFACE
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/renderdoc>
    $<INSTALL_INTERFACE:include/renderdoc>)

# tomlplusplus - TOML config file parser (header-only)
add_library(tomlplusplus INTERFACE)
target_include_directories(tomlplusplus SYSTEM INTERFACE
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/tomlplusplus/include>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)

# picosha2 - single-header SHA-256 (header-only), vendored directly (not a
# submodule) since it's a single file. Used by GameDataSelector to verify a
# selected default.xex/title update, and by rex::system::ModCatalog to
# verify a downloaded mod asset's checksum before extracting it.
add_library(picosha2 INTERFACE)
target_include_directories(picosha2 SYSTEM INTERFACE
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/picosha2>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)

# nlohmann/json - single-header JSON (header-only, reuse inja's vendored
# copy rather than re-vendoring). Used by rex::system::ModCatalog to parse
# Firestore's typed JSON wire format.
add_library(nlohmann_json INTERFACE)
target_include_directories(nlohmann_json SYSTEM INTERFACE
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/inja/third_party/include>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)

# miniz - single-file (.c/.h) ZIP read/write, vendored directly (not a
# submodule) since it's small and rarely updated; avoids touching CI's
# submodule checkout depth for one dependency. Used by
# rex::filesystem::ExtractZip (catalog mod installs).
add_library(miniz STATIC miniz/miniz.c)
target_include_directories(miniz PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/miniz>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)
set_target_properties(miniz PROPERTIES POSITION_INDEPENDENT_CODE ON)

# stb_image - single-file image loader (header-only, reuse Tracy's vendored copy)
add_library(stb_image INTERFACE)
target_include_directories(stb_image INTERFACE
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/tracy/profiler/src>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)

# stb_image_write - single-file image writer (header-only, vendored in thirdparty/stb)
add_library(stb_image_write INTERFACE)
target_include_directories(stb_image_write INTERFACE
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/stb>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)

# simde - SIMD Everywhere (header-only, git submodule)
add_library(simde INTERFACE)
target_include_directories(simde INTERFACE
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/simde>
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/simde/simde>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)

#=============================================================================
# Compiled libraries (vendored sources)
#=============================================================================

# tiny-AES-c - AES encryption (used for XEX decryption)
add_library(tiny-aes STATIC
    tiny-aes-c/aes.c
)
target_include_directories(tiny-aes PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/tiny-aes-c)
target_compile_definitions(tiny-aes PUBLIC AES128=1 CBC=1)

# aes_128 - AES-128 encryption/decryption (used by kernel crypt routines)
# From: https://github.com/openluopworld/aes_128
add_library(aes128 STATIC
    aes_128/aes.c
)
target_include_directories(aes128 PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)
# Suppress warnings in third-party C code
target_compile_options(aes128 PRIVATE -w)

# libmspack - LZX decompression (only lzxd.c needed for XEX decompression)
# Uses cabextract version which has all needed headers in one place
set(MSPACK_DIR "${CMAKE_CURRENT_SOURCE_DIR}/libmspack/cabextract/mspack")
add_library(mspack STATIC
    ${MSPACK_DIR}/lzxd.c
)
target_include_directories(mspack PUBLIC
    $<BUILD_INTERFACE:${MSPACK_DIR}>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)
# Suppress warnings in third-party C code
target_compile_options(mspack PRIVATE -w)

# o1heap - O(1) heap allocator for real-time systems (used by rexcrt heap)
# NOTE: o1heap.c auto-detects CLZ via __builtin_clzl when __clang__/__GNUC__
# are defined, but on Windows unsigned long is 32-bit even on x64.  We inject
# a config header that provides a correct 64-bit CLZ
add_library(o1heap STATIC
    o1heap/o1heap/o1heap.c
)
target_include_directories(o1heap PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/o1heap/o1heap>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)
target_compile_definitions(o1heap PRIVATE
    "O1HEAP_CONFIG_HEADER=\"${CMAKE_CURRENT_SOURCE_DIR}/../include/rex/o1heap_config.h\"")
target_compile_options(o1heap PRIVATE -w)

# xxHash - extremely fast non-cryptographic hash (git submodule)
set(XXHASH_BUILD_XXHSUM OFF CACHE BOOL "" FORCE)
add_subdirectory(xxHash/cmake_unofficial)
target_compile_options(xxhash PRIVATE -w)

# disasm - PowerPC disassembler (existing local library)
add_subdirectory(disasm)
# Suppress warnings in disasm
target_compile_options(disasm PRIVATE -w)

#=============================================================================
# fmt - Formatting library (must come before spdlog)
#=============================================================================
set(FMT_DOC OFF CACHE BOOL "" FORCE)
set(FMT_TEST OFF CACHE BOOL "" FORCE)
set(FMT_INSTALL ON CACHE BOOL "" FORCE)
add_subdirectory(fmt)
target_compile_options(fmt PRIVATE -w)

#=============================================================================
# spdlog - Logging library
#=============================================================================
set(SPDLOG_FMT_EXTERNAL ON CACHE BOOL "" FORCE)
set(SPDLOG_BUILD_EXAMPLE OFF CACHE BOOL "" FORCE)
set(SPDLOG_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(SPDLOG_BUILD_BENCH OFF CACHE BOOL "" FORCE)
set(SPDLOG_INSTALL ON CACHE BOOL "" FORCE)
add_subdirectory(spdlog)
target_compile_options(spdlog PRIVATE -w)

#=============================================================================
# utfcpp - UTF-8 string library (header-only)
#=============================================================================
add_subdirectory(utfcpp)

#=============================================================================
# Vulkan dependencies (only when Vulkan backend is enabled)
#=============================================================================
if(REXGLUE_USE_VULKAN)
    message(STATUS "Vulkan stack: SDK ${REXGLUE_VULKAN_SDK_VERSION}")

    # Vulkan-Headers
    set(VULKAN_HEADERS_ENABLE_TESTS OFF CACHE BOOL "" FORCE)
    set(VULKAN_HEADERS_ENABLE_INSTALL ON CACHE BOOL "" FORCE)
    set(VULKAN_HEADERS_ENABLE_MODULE OFF CACHE BOOL "" FORCE)
    add_subdirectory(vulkan-headers)

    # VulkanMemoryAllocator
    set(VMA_ENABLE_INSTALL ON CACHE BOOL "" FORCE)
    add_subdirectory(vulkan-memory-allocator)

    if(APPLE)
        # Build the loader and MoltenVK revisions shipped by the pinned SDK.
        # They remain runtime-loaded; no Vulkan implementation is linked into
        # rexglue itself.
        set(BUILD_TESTS OFF CACHE BOOL "" FORCE)
        set(BUILD_WERROR OFF CACHE BOOL "" FORCE)
        set(LOADER_CODEGEN OFF CACHE BOOL "" FORCE)
        string(REGEX REPLACE "\\.[0-9]+$" "" VulkanHeaders_VERSION
            "${REXGLUE_VULKAN_SDK_VERSION}")
        add_subdirectory(vulkan-loader EXCLUDE_FROM_ALL)
        set_target_properties(vulkan PROPERTIES EXCLUDE_FROM_ALL FALSE)

        set(MVK_BUILD_SHADER_CONVERTER_TOOL OFF CACHE BOOL "" FORCE)
        set(MVK_EXCLUDE_SPIRV_TOOLS ON CACHE BOOL "" FORCE)
        add_subdirectory(moltenvk)
    endif()
endif()

#=============================================================================
# FidelityFX (optional, fetched on demand)
#=============================================================================
include(${PROJECT_SOURCE_DIR}/cmake/rexglue_fidelityfx.cmake)

#=============================================================================
# imgui - Immediate mode GUI (no CMakeLists.txt, manual target)
#=============================================================================
set(IMGUI_DIR "${CMAKE_CURRENT_SOURCE_DIR}/imgui")
add_library(imgui OBJECT
    ${IMGUI_DIR}/imgui.cpp
    ${IMGUI_DIR}/imgui_demo.cpp
    ${IMGUI_DIR}/imgui_draw.cpp
    ${IMGUI_DIR}/imgui_tables.cpp
    ${IMGUI_DIR}/imgui_widgets.cpp
)
add_library(imgui::imgui ALIAS imgui)
target_include_directories(imgui PUBLIC
    $<BUILD_INTERFACE:${IMGUI_DIR}>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)
target_compile_options(imgui PRIVATE -w)
if(REXGLUE_PLATFORM_SWITCH)
    # Its default "open in shell" uses fork/execvp/waitpid, which Horizon lacks.
    target_compile_definitions(imgui PRIVATE IMGUI_DISABLE_DEFAULT_SHELL_FUNCTIONS)
endif()

#=============================================================================
# SDL3 - Cross-platform media layer
#=============================================================================
set(SDL_INSTALL ON CACHE BOOL "" FORCE)
set(SDL_SHARED OFF CACHE BOOL "" FORCE)
set(SDL_STATIC ON CACHE BOOL "" FORCE)
set(SDL_TEST OFF CACHE BOOL "" FORCE)
set(SDL_UNIX_CONSOLE_BUILD ON CACHE BOOL "" FORCE)

# Video provides the windowing/event layer. Presenters create their own
# D3D12 surfaces from native handles (D3D12 has no other option), but Vulkan
# consumers may not have one to give; Window::GetNativeWindowHandle() only
# ever returns a real handle on Windows, so a Linux/macOS consumer creating
# its own Vulkan surface has to go through SDL's own SDL_Vulkan_* API
# instead, which needs this on.
#
# SDL_RENDER is SDL's own 2D renderer, unrelated to the presenters. It is on
# for exactly one reason: the game data wizard runs before the app has a
# window or an ImGui context, and its extraction step takes minutes, so it
# creates a throwaway window and draws a progress bar into it with
# SDL_RenderDebugText and a couple of filled rects (see
# rex::system::GameDataSelector). Without it that phase is a black screen.
# On Android the bar goes through SDL's Vulkan render backend, the same API
# the game's presenter uses afterwards.
set(SDL_VIDEO ON CACHE BOOL "" FORCE)
if(APPLE)
    # macOS uses SDL for windowing + Metal/Vulkan surface creation.
    set(SDL_METAL ON CACHE BOOL "" FORCE)
    set(SDL_VULKAN ON CACHE BOOL "" FORCE)
else()
    set(SDL_METAL OFF CACHE BOOL "" FORCE)
    # Linux picks X11 or Wayland at runtime, so the surface has to come from
    # whichever driver SDL chose. Windows presenters go straight from the HWND.
    if(UNIX)
        set(SDL_VULKAN ON CACHE BOOL "" FORCE)
    else()
        set(SDL_VULKAN OFF CACHE BOOL "" FORCE)
    endif()
endif()
set(SDL_RENDER ON CACHE BOOL "" FORCE)
set(SDL_HAPTIC OFF CACHE BOOL "" FORCE)
# The touch driver aims with the device's own gyro.
set(SDL_SENSOR ON CACHE BOOL "" FORCE)
set(SDL_POWER OFF CACHE BOOL "" FORCE)
set(SDL_FILESYSTEM OFF CACHE BOOL "" FORCE)
set(SDL_LOCALE ON CACHE BOOL "" FORCE)
set(SDL_FILE OFF CACHE BOOL "" FORCE)
set(SDL_MISC OFF CACHE BOOL "" FORCE)
set(SDL_DIALOG ON CACHE BOOL "" FORCE)
set(SDL_TRAY OFF CACHE BOOL "" FORCE)
set(SDL_CAMERA OFF CACHE BOOL "" FORCE)

# Disable graphics APIs (unused without video) — only on non-Apple
set(SDL_OPENGL OFF CACHE BOOL "" FORCE)
set(SDL_OPENGLES OFF CACHE BOOL "" FORCE)

# Disable dummy drivers
set(SDL_DISKAUDIO OFF CACHE BOOL "" FORCE)
set(SDL_DUMMYAUDIO OFF CACHE BOOL "" FORCE)
set(SDL_DUMMYVIDEO OFF CACHE BOOL "" FORCE)

# Linux video and audio backends (not Android; it uses OpenSL ES / AAudio via
# SDL3 and its own native video driver). Both video drivers are always built
# so the one in use stays a runtime choice.
if(UNIX AND NOT APPLE AND NOT ANDROID)
    set(SDL_X11               ON  CACHE BOOL "" FORCE)
    set(SDL_WAYLAND           ON  CACHE BOOL "" FORCE)
    set(SDL_ALSA              ON  CACHE BOOL "" FORCE)
    set(SDL_ALSA_SHARED       ON  CACHE BOOL "" FORCE)
    set(SDL_PULSEAUDIO        ON  CACHE BOOL "" FORCE)
    set(SDL_PULSEAUDIO_SHARED ON  CACHE BOOL "" FORCE)
    set(SDL_PIPEWIRE          ON  CACHE BOOL "" FORCE)
    set(SDL_PIPEWIRE_SHARED   ON  CACHE BOOL "" FORCE)
endif()

# SDL3 is not built on Switch (libnx backends replace it).
if(NOT REXGLUE_PLATFORM_SWITCH)
    add_subdirectory(sdl3)
endif()

#=============================================================================
# DXC API headers (vendored from DirectXShaderCompiler, runtime-loaded)
#=============================================================================
if(REXGLUE_USE_D3D12)
    add_library(dxc-headers INTERFACE)
    target_include_directories(dxc-headers INTERFACE
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/dxc/include>
        $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}/dxc>)
endif()

#=============================================================================
# SPIR-V toolchain (only when Vulkan backend is enabled)
#=============================================================================
if(REXGLUE_USE_VULKAN)
    # SPIRV-Headers
    set(SPIRV_HEADERS_ENABLE_TESTS OFF CACHE BOOL "" FORCE)
    set(SPIRV_HEADERS_ENABLE_INSTALL OFF CACHE BOOL "" FORCE)
    add_subdirectory(spirv-headers)

    add_library(spirv-tools-headers INTERFACE)
    target_include_directories(spirv-tools-headers SYSTEM INTERFACE
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/spirv-tools/include>
        $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)

    # glslang/SPIRV - SPIR-V code generation for shader translation
    set(ENABLE_GLSLANG_BINARIES OFF CACHE BOOL "" FORCE)
    set(ENABLE_SPVREMAPPER OFF CACHE BOOL "" FORCE)
    set(ENABLE_HLSL OFF CACHE BOOL "" FORCE)
    set(ENABLE_OPT OFF CACHE BOOL "" FORCE)
    set(BUILD_TESTING OFF CACHE BOOL "" FORCE)
    set(SKIP_GLSLANG_INSTALL ON CACHE BOOL "" FORCE)
    # Enable RTTI for spv::Builder inheritance in SpirvBuilder
    set(ENABLE_RTTI ON CACHE BOOL "" FORCE)

    # Set policy minimum for older glslang versions with outdated cmake_minimum_required
    set(CMAKE_POLICY_VERSION_MINIMUM 3.5 CACHE STRING "" FORCE)
    add_subdirectory(glslang)
    # Create alias for older glslang versions that don't provide it
    if(NOT TARGET glslang::SPIRV)
        add_library(glslang::SPIRV ALIAS SPIRV)
    endif()
endif()

#=============================================================================
# Catch2 - Test framework (only when tests are enabled, not part of SDK install)
#=============================================================================
if(REXGLUE_BUILD_TESTS)
    add_subdirectory(catch2)
endif()

#=============================================================================
# Tracy Profiler (optional)
#=============================================================================
if(REXGLUE_ENABLE_TRACY)
    set(TRACY_ROOT ${CMAKE_CURRENT_SOURCE_DIR}/tracy)
    set(TRACY_PUBLIC_DIR ${TRACY_ROOT}/public)

    find_package(Threads REQUIRED)

    add_library(TracyClient SHARED ${TRACY_PUBLIC_DIR}/TracyClient.cpp)
    add_library(Tracy::TracyClient ALIAS TracyClient)

    target_compile_features(TracyClient PUBLIC cxx_std_11)

    target_include_directories(TracyClient SYSTEM PUBLIC
        $<BUILD_INTERFACE:${TRACY_PUBLIC_DIR}>
        $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}/tracy>
    )

    target_link_libraries(TracyClient PUBLIC Threads::Threads ${CMAKE_DL_LIBS})

    if(WIN32 AND CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
        target_link_libraries(TracyClient PUBLIC ws2_32 dbghelp)
    endif()

    target_compile_definitions(TracyClient
        PRIVATE
            TRACY_EXPORTS
        PUBLIC
            TRACY_IMPORTS
            TRACY_ENABLE
            TRACY_ON_DEMAND
            TRACY_DELAYED_INIT
            TRACY_MANUAL_LIFETIME
            TRACY_FIBERS
    )

    target_compile_options(TracyClient PRIVATE -w)

    install(DIRECTORY ${TRACY_PUBLIC_DIR}/tracy
            DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/tracy
            FILES_MATCHING PATTERN "*.hpp" PATTERN "*.h" PATTERN "*.hmm")
    install(DIRECTORY ${TRACY_PUBLIC_DIR}/client
            DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/tracy
            FILES_MATCHING PATTERN "*.hpp" PATTERN "*.h")
    install(DIRECTORY ${TRACY_PUBLIC_DIR}/common
            DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/tracy
            FILES_MATCHING PATTERN "*.hpp" PATTERN "*.h")
endif()

#=============================================================================
# FFmpeg - Audio/video codec library (for XMA decoding)
# Only builds libavutil and libavcodec: the WMA/XMA audio decoders, plus WMV3
# video for ASF movies (rex/audio/asf_movie_decoder.h)
#=============================================================================

set(FFMPEG_DIR "${CMAKE_CURRENT_SOURCE_DIR}/FFmpeg")

# Overlay generated FFmpeg list files
set(FFMPEG_OVERLAY_SRC_DIR "${CMAKE_CURRENT_SOURCE_DIR}/ffmpeg-overlay")
set(FFMPEG_OVERLAY_BUILD_DIR "${CMAKE_CURRENT_BINARY_DIR}/ffmpeg-overlay")
file(MAKE_DIRECTORY "${FFMPEG_OVERLAY_BUILD_DIR}/libavcodec")
configure_file(
  "${FFMPEG_OVERLAY_SRC_DIR}/codec_list.c" "${FFMPEG_OVERLAY_BUILD_DIR}/libavcodec/codec_list.c"
  COPYONLY
)
configure_file(
  "${FFMPEG_OVERLAY_SRC_DIR}/parser_list.c" "${FFMPEG_OVERLAY_BUILD_DIR}/libavcodec/parser_list.c"
  COPYONLY
)
configure_file(
  "${FFMPEG_OVERLAY_SRC_DIR}/bsf_list.c" "${FFMPEG_OVERLAY_BUILD_DIR}/libavcodec/bsf_list.c"
  COPYONLY
)

# The vendored per-platform configs (FFmpeg/config_<os>_<arch>.h, picked by
# FFmpeg/config.h) only enable the audio decoders. Components switched on
# here are flipped to 1 in a copy of the target's config, which libavcodec
# force-includes; its FFMPEG_CONFIG_H include guard then suppresses the
# stock header when config.h dispatches to it.
#   WMAV2_DECODER: config_linux_aarch64.h wrongly leaves it off.
#   VC1/WMV3_DECODER and the rest: WMV3 video (ASF title movies) and what
#   FFmpeg's configure selects for it.
set(FFMPEG_FORCED_CONFIGS
    WMAV2_DECODER
    VC1_DECODER WMV3_DECODER
    H263_DECODER H263_PARSER H263DSP
    MPEGVIDEO MPEG_ER ERROR_RESILIENCE ME_CMP
    BLOCKDSP FDCTDSP H264CHROMA H264QPEL HPELDSP IDCTDSP INTRAX8
    PIXBLOCKDSP QPELDSP STARTCODE VC1DSP VIDEODSP
)
if(WIN32)
    set(_ffmpeg_os windows)
elseif(APPLE)
    set(_ffmpeg_os macos)
elseif(ANDROID)
    set(_ffmpeg_os android)
else()
    set(_ffmpeg_os linux)
endif()
if(IS_ARM64)
    set(_ffmpeg_arch aarch64)
else()
    set(_ffmpeg_arch x86_64)
endif()
file(READ "${FFMPEG_DIR}/config_${_ffmpeg_os}_${_ffmpeg_arch}.h" _ffmpeg_config)
foreach(_name IN LISTS FFMPEG_FORCED_CONFIGS)
    string(REGEX REPLACE "#define CONFIG_${_name} 0" "#define CONFIG_${_name} 1"
           _ffmpeg_config "${_ffmpeg_config}")
endforeach()
set(FFMPEG_FORCED_CONFIG_HEADER "${FFMPEG_OVERLAY_BUILD_DIR}/ffmpeg_forced_config.h")
file(CONFIGURE OUTPUT "${FFMPEG_FORCED_CONFIG_HEADER}" CONTENT "${_ffmpeg_config}" @ONLY)

# Common defines for both libraries
set(FFMPEG_COMMON_DEFINES
    HAVE_AV_CONFIG_H
    _USE_MATH_DEFINES  # For M_PI/etc
)

# Platform-specific include paths for atomics
if(WIN32)
    set(FFMPEG_ATOMICS_INCLUDE "${FFMPEG_DIR}/compat/atomics/win32")
else()
    set(FFMPEG_ATOMICS_INCLUDE "${FFMPEG_DIR}/compat/atomics/gcc")
endif()

#=============================================================================
# ARM64 setup for FFmpeg (NEON optimizations)
#=============================================================================
if(IS_ARM64)
  enable_language(ASM)
  set(CMAKE_ASM_FLAGS "${CMAKE_ASM_FLAGS} -march=armv8-a")
endif()

# libavutil - FFmpeg utility library (must build first)
add_library(libavutil STATIC
    ${FFMPEG_DIR}/libavutil/adler32.c
    ${FFMPEG_DIR}/libavutil/aes.c
    ${FFMPEG_DIR}/libavutil/aes_ctr.c
    ${FFMPEG_DIR}/libavutil/audio_fifo.c
    ${FFMPEG_DIR}/libavutil/avstring.c
    ${FFMPEG_DIR}/libavutil/avsscanf.c
    ${FFMPEG_DIR}/libavutil/base64.c
    ${FFMPEG_DIR}/libavutil/blowfish.c
    ${FFMPEG_DIR}/libavutil/bprint.c
    ${FFMPEG_DIR}/libavutil/buffer.c
    ${FFMPEG_DIR}/libavutil/cast5.c
    ${FFMPEG_DIR}/libavutil/camellia.c
    ${FFMPEG_DIR}/libavutil/channel_layout.c
    ${FFMPEG_DIR}/libavutil/color_utils.c
    ${FFMPEG_DIR}/libavutil/cpu.c
    ${FFMPEG_DIR}/libavutil/crc.c
    ${FFMPEG_DIR}/libavutil/des.c
    ${FFMPEG_DIR}/libavutil/dict.c
    ${FFMPEG_DIR}/libavutil/display.c
    ${FFMPEG_DIR}/libavutil/dovi_meta.c
    ${FFMPEG_DIR}/libavutil/downmix_info.c
    ${FFMPEG_DIR}/libavutil/encryption_info.c
    ${FFMPEG_DIR}/libavutil/error.c
    ${FFMPEG_DIR}/libavutil/eval.c
    ${FFMPEG_DIR}/libavutil/fifo.c
    ${FFMPEG_DIR}/libavutil/file.c
    ${FFMPEG_DIR}/libavutil/file_open.c
    ${FFMPEG_DIR}/libavutil/float_dsp.c
    ${FFMPEG_DIR}/libavutil/fixed_dsp.c
    ${FFMPEG_DIR}/libavutil/frame.c
    ${FFMPEG_DIR}/libavutil/hash.c
    ${FFMPEG_DIR}/libavutil/hdr_dynamic_metadata.c
    ${FFMPEG_DIR}/libavutil/hmac.c
    ${FFMPEG_DIR}/libavutil/hwcontext.c
    ${FFMPEG_DIR}/libavutil/imgutils.c
    ${FFMPEG_DIR}/libavutil/integer.c
    ${FFMPEG_DIR}/libavutil/intmath.c
    ${FFMPEG_DIR}/libavutil/lfg.c
    ${FFMPEG_DIR}/libavutil/lls.c
    ${FFMPEG_DIR}/libavutil/log.c
    ${FFMPEG_DIR}/libavutil/log2_tab.c
    ${FFMPEG_DIR}/libavutil/mathematics.c
    ${FFMPEG_DIR}/libavutil/mastering_display_metadata.c
    ${FFMPEG_DIR}/libavutil/md5.c
    ${FFMPEG_DIR}/libavutil/mem.c
    ${FFMPEG_DIR}/libavutil/murmur3.c
    ${FFMPEG_DIR}/libavutil/opt.c
    ${FFMPEG_DIR}/libavutil/parseutils.c
    ${FFMPEG_DIR}/libavutil/pixdesc.c
    ${FFMPEG_DIR}/libavutil/pixelutils.c
    ${FFMPEG_DIR}/libavutil/random_seed.c
    ${FFMPEG_DIR}/libavutil/rational.c
    ${FFMPEG_DIR}/libavutil/reverse.c
    ${FFMPEG_DIR}/libavutil/rc4.c
    ${FFMPEG_DIR}/libavutil/ripemd.c
    ${FFMPEG_DIR}/libavutil/samplefmt.c
    ${FFMPEG_DIR}/libavutil/sha.c
    ${FFMPEG_DIR}/libavutil/sha512.c
    ${FFMPEG_DIR}/libavutil/slicethread.c
    ${FFMPEG_DIR}/libavutil/spherical.c
    ${FFMPEG_DIR}/libavutil/stereo3d.c
    ${FFMPEG_DIR}/libavutil/threadmessage.c
    ${FFMPEG_DIR}/libavutil/time.c
    ${FFMPEG_DIR}/libavutil/timecode.c
    ${FFMPEG_DIR}/libavutil/tree.c
    ${FFMPEG_DIR}/libavutil/twofish.c
    ${FFMPEG_DIR}/libavutil/utils.c
    ${FFMPEG_DIR}/libavutil/xga_font_data.c
    ${FFMPEG_DIR}/libavutil/xtea.c
    ${FFMPEG_DIR}/libavutil/tea.c
    ${FFMPEG_DIR}/libavutil/tx.c
    ${FFMPEG_DIR}/libavutil/tx_float.c
    ${FFMPEG_DIR}/libavutil/tx_double.c
    ${FFMPEG_DIR}/libavutil/tx_int32.c
    ${FFMPEG_DIR}/libavutil/video_enc_params.c
    ${FFMPEG_DIR}/libavutil/film_grain_params.c
)

# Add x86 optimizations
if(IS_X86_64)
    target_sources(libavutil PRIVATE
        ${FFMPEG_DIR}/libavutil/x86/cpu.c
        ${FFMPEG_DIR}/libavutil/x86/fixed_dsp_init.c
        ${FFMPEG_DIR}/libavutil/x86/float_dsp_init.c
        ${FFMPEG_DIR}/libavutil/x86/imgutils_init.c
        ${FFMPEG_DIR}/libavutil/x86/lls_init.c
    )
endif()

# ARM64 optimizations for libavutil
if(IS_ARM64)
    target_sources(libavutil PRIVATE
        ${FFMPEG_DIR}/libavutil/aarch64/cpu.c
        ${FFMPEG_DIR}/libavutil/aarch64/float_dsp_init.c
        ${FFMPEG_DIR}/libavutil/aarch64/float_dsp_neon.S
    )
    target_compile_definitions(libavutil PRIVATE
        HAVE_NEON=1
        HAVE_ARMV8=1
        HAVE_INLINE_ASM=1
    )
endif()

target_include_directories(libavutil
    PUBLIC
        $<BUILD_INTERFACE:${FFMPEG_DIR}>
        $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
    PRIVATE ${FFMPEG_ATOMICS_INCLUDE}
)
target_compile_definitions(libavutil PRIVATE ${FFMPEG_COMMON_DEFINES})
target_compile_options(libavutil PRIVATE -w)  # Suppress warnings in third-party code
if(WIN32)
    target_link_libraries(libavutil PRIVATE bcrypt)
endif()

# libavcodec - FFmpeg codec library (depends on libavutil)
add_library(libavcodec STATIC
    ${FFMPEG_DIR}/libavcodec/ac3_parser.c
    ${FFMPEG_DIR}/libavcodec/adts_parser.c
    ${FFMPEG_DIR}/libavcodec/allcodecs.c
    ${FFMPEG_DIR}/libavcodec/avcodec.c
    ${FFMPEG_DIR}/libavcodec/avdct.c
    ${FFMPEG_DIR}/libavcodec/avpacket.c
    ${FFMPEG_DIR}/libavcodec/avpicture.c
    ${FFMPEG_DIR}/libavcodec/bitstream.c
    ${FFMPEG_DIR}/libavcodec/bitstream_filter.c
    ${FFMPEG_DIR}/libavcodec/bitstream_filters.c
    ${FFMPEG_DIR}/libavcodec/bsf.c
    ${FFMPEG_DIR}/libavcodec/codec_desc.c
    ${FFMPEG_DIR}/libavcodec/codec_par.c
    ${FFMPEG_DIR}/libavcodec/d3d11va.c
    ${FFMPEG_DIR}/libavcodec/decode.c
    ${FFMPEG_DIR}/libavcodec/dirac.c
    ${FFMPEG_DIR}/libavcodec/dv_profile.c
    ${FFMPEG_DIR}/libavcodec/encode.c
    ${FFMPEG_DIR}/libavcodec/imgconvert.c
    ${FFMPEG_DIR}/libavcodec/jni.c
    ${FFMPEG_DIR}/libavcodec/mathtables.c
    ${FFMPEG_DIR}/libavcodec/mediacodec.c
    ${FFMPEG_DIR}/libavcodec/mpeg12framerate.c
    ${FFMPEG_DIR}/libavcodec/options.c
    ${FFMPEG_DIR}/libavcodec/parser.c
    ${FFMPEG_DIR}/libavcodec/parsers.c
    ${FFMPEG_DIR}/libavcodec/profiles.c
    ${FFMPEG_DIR}/libavcodec/qsv_api.c
    ${FFMPEG_DIR}/libavcodec/raw.c
    ${FFMPEG_DIR}/libavcodec/utils.c
    ${FFMPEG_DIR}/libavcodec/vorbis_parser.c
    ${FFMPEG_DIR}/libavcodec/xiph.c
    ${FFMPEG_DIR}/libavcodec/faandct.c
    ${FFMPEG_DIR}/libavcodec/faanidct.c
    ${FFMPEG_DIR}/libavcodec/fdctdsp.c
    ${FFMPEG_DIR}/libavcodec/jfdctfst.c
    ${FFMPEG_DIR}/libavcodec/jfdctint.c
    ${FFMPEG_DIR}/libavcodec/idctdsp.c
    ${FFMPEG_DIR}/libavcodec/simple_idct.c
    ${FFMPEG_DIR}/libavcodec/jrevdct.c
    ${FFMPEG_DIR}/libavcodec/mdct_float.c
    ${FFMPEG_DIR}/libavcodec/mdct_fixed_32.c
    ${FFMPEG_DIR}/libavcodec/sinewin.c
    ${FFMPEG_DIR}/libavcodec/wma_freqs.c
    ${FFMPEG_DIR}/libavcodec/wmaprodec.c
    ${FFMPEG_DIR}/libavcodec/wmadec.c
    ${FFMPEG_DIR}/libavcodec/wma.c
    ${FFMPEG_DIR}/libavcodec/wma_common.c
    ${FFMPEG_DIR}/libavcodec/mpegaudio.c
    ${FFMPEG_DIR}/libavcodec/mpegaudiodata.c
    ${FFMPEG_DIR}/libavcodec/mpegaudiodecheader.c
    ${FFMPEG_DIR}/libavcodec/mpegaudiodec_common.c
    ${FFMPEG_DIR}/libavcodec/mpegaudiodec_float.c
    ${FFMPEG_DIR}/libavcodec/mpegaudiodec_fixed.c
    ${FFMPEG_DIR}/libavcodec/mpegaudiodsp.c
    ${FFMPEG_DIR}/libavcodec/mpegaudiodsp_data.c
    ${FFMPEG_DIR}/libavcodec/mpegaudiodsp_float.c
    ${FFMPEG_DIR}/libavcodec/mpegaudiodsp_fixed.c
    ${FFMPEG_DIR}/libavcodec/mpegaudio_parser.c
    ${FFMPEG_DIR}/libavcodec/dct.c
    ${FFMPEG_DIR}/libavcodec/dct32_float.c
    ${FFMPEG_DIR}/libavcodec/dct32_fixed.c
    ${FFMPEG_DIR}/libavcodec/rdft.c
    ${FFMPEG_DIR}/libavcodec/aactab.c
    ${FFMPEG_DIR}/libavcodec/atrac.c
    ${FFMPEG_DIR}/libavcodec/atrac3.c
    ${FFMPEG_DIR}/libavcodec/null_bsf.c
    ${FFMPEG_DIR}/libavcodec/pthread.c
    ${FFMPEG_DIR}/libavcodec/pthread_slice.c
    ${FFMPEG_DIR}/libavcodec/pthread_frame.c
    ${FFMPEG_DIR}/libavcodec/avfft.c
    ${FFMPEG_DIR}/libavcodec/fft_float.c
    ${FFMPEG_DIR}/libavcodec/fft_fixed_32.c
    ${FFMPEG_DIR}/libavcodec/fft_init_table.c
    # WMV3 video (see FFMPEG_FORCED_CONFIGS)
    ${FFMPEG_DIR}/libavcodec/vc1dec.c
    ${FFMPEG_DIR}/libavcodec/vc1_block.c
    ${FFMPEG_DIR}/libavcodec/vc1_loopfilter.c
    ${FFMPEG_DIR}/libavcodec/vc1_mc.c
    ${FFMPEG_DIR}/libavcodec/vc1_pred.c
    ${FFMPEG_DIR}/libavcodec/vc1.c
    ${FFMPEG_DIR}/libavcodec/vc1data.c
    ${FFMPEG_DIR}/libavcodec/vc1dsp.c
    ${FFMPEG_DIR}/libavcodec/msmpeg4dec.c
    ${FFMPEG_DIR}/libavcodec/msmpeg4.c
    ${FFMPEG_DIR}/libavcodec/msmpeg4data.c
    ${FFMPEG_DIR}/libavcodec/wmv2dsp.c
    ${FFMPEG_DIR}/libavcodec/wmv2data.c
    ${FFMPEG_DIR}/libavcodec/intrax8.c
    ${FFMPEG_DIR}/libavcodec/intrax8dsp.c
    ${FFMPEG_DIR}/libavcodec/h263dec.c
    ${FFMPEG_DIR}/libavcodec/h263.c
    ${FFMPEG_DIR}/libavcodec/ituh263dec.c
    ${FFMPEG_DIR}/libavcodec/h263data.c
    ${FFMPEG_DIR}/libavcodec/h263_parser.c
    ${FFMPEG_DIR}/libavcodec/h263dsp.c
    ${FFMPEG_DIR}/libavcodec/mpeg4video.c
    ${FFMPEG_DIR}/libavcodec/mpeg4videodec.c
    ${FFMPEG_DIR}/libavcodec/mpegvideo.c
    ${FFMPEG_DIR}/libavcodec/mpegvideodsp.c
    ${FFMPEG_DIR}/libavcodec/mpegvideo_motion.c
    ${FFMPEG_DIR}/libavcodec/mpegutils.c
    ${FFMPEG_DIR}/libavcodec/mpegvideodata.c
    ${FFMPEG_DIR}/libavcodec/mpegpicture.c
    ${FFMPEG_DIR}/libavcodec/rl.c
    ${FFMPEG_DIR}/libavcodec/mpeg_er.c
    ${FFMPEG_DIR}/libavcodec/error_resilience.c
    ${FFMPEG_DIR}/libavcodec/me_cmp.c
    ${FFMPEG_DIR}/libavcodec/blockdsp.c
    ${FFMPEG_DIR}/libavcodec/h264chroma.c
    ${FFMPEG_DIR}/libavcodec/h264qpel.c
    ${FFMPEG_DIR}/libavcodec/hpeldsp.c
    ${FFMPEG_DIR}/libavcodec/pixblockdsp.c
    ${FFMPEG_DIR}/libavcodec/qpeldsp.c
    ${FFMPEG_DIR}/libavcodec/startcode.c
    ${FFMPEG_DIR}/libavcodec/videodsp.c
)

# Windows-specific source
if(WIN32)
    target_sources(libavcodec PRIVATE
        ${FFMPEG_DIR}/libavcodec/file_open.c
    )
endif()

# Add x86 optimizations 
if(IS_X86_64)
    target_sources(libavcodec PRIVATE
        ${FFMPEG_DIR}/libavcodec/x86/constants.c
        ${FFMPEG_DIR}/libavcodec/x86/fdctdsp_init.c
        ${FFMPEG_DIR}/libavcodec/x86/fft_init.c
        ${FFMPEG_DIR}/libavcodec/x86/idctdsp_init.c
        ${FFMPEG_DIR}/libavcodec/x86/fdct.c
        ${FFMPEG_DIR}/libavcodec/x86/mpegaudiodsp.c
        ${FFMPEG_DIR}/libavcodec/x86/dct_init.c
        ${FFMPEG_DIR}/libavcodec/x86/blockdsp_init.c
        ${FFMPEG_DIR}/libavcodec/x86/h263dsp_init.c
        ${FFMPEG_DIR}/libavcodec/x86/h264_qpel.c
        ${FFMPEG_DIR}/libavcodec/x86/h264chroma_init.c
        ${FFMPEG_DIR}/libavcodec/x86/hpeldsp_init.c
        ${FFMPEG_DIR}/libavcodec/x86/me_cmp_init.c
        ${FFMPEG_DIR}/libavcodec/x86/mpegvideo.c
        ${FFMPEG_DIR}/libavcodec/x86/mpegvideodsp.c
        ${FFMPEG_DIR}/libavcodec/x86/pixblockdsp_init.c
        ${FFMPEG_DIR}/libavcodec/x86/qpeldsp_init.c
        ${FFMPEG_DIR}/libavcodec/x86/vc1dsp_init.c
        ${FFMPEG_DIR}/libavcodec/x86/videodsp_init.c
    )
endif()

# ARM64 optimizations for libavcodec
if(IS_ARM64)
    target_sources(libavcodec PRIVATE
        ${FFMPEG_DIR}/libavcodec/aarch64/fft_init_aarch64.c
        ${FFMPEG_DIR}/libavcodec/aarch64/fft_neon.S
        ${FFMPEG_DIR}/libavcodec/aarch64/mdct_neon.S
        ${FFMPEG_DIR}/libavcodec/aarch64/simple_idct_neon.S
        ${FFMPEG_DIR}/libavcodec/aarch64/videodsp.S
        ${FFMPEG_DIR}/libavcodec/aarch64/neon.S
        ${FFMPEG_DIR}/libavcodec/aarch64/mpegaudiodsp_init.c
        ${FFMPEG_DIR}/libavcodec/aarch64/mpegaudiodsp_neon.S
        ${FFMPEG_DIR}/libavcodec/aarch64/h264chroma_init_aarch64.c
        ${FFMPEG_DIR}/libavcodec/aarch64/h264cmc_neon.S
        ${FFMPEG_DIR}/libavcodec/aarch64/h264qpel_init_aarch64.c
        ${FFMPEG_DIR}/libavcodec/aarch64/h264qpel_neon.S
        ${FFMPEG_DIR}/libavcodec/aarch64/hpeldsp_init_aarch64.c
        ${FFMPEG_DIR}/libavcodec/aarch64/hpeldsp_neon.S
        ${FFMPEG_DIR}/libavcodec/aarch64/idctdsp_init_aarch64.c
        ${FFMPEG_DIR}/libavcodec/aarch64/pixblockdsp_init_aarch64.c
        ${FFMPEG_DIR}/libavcodec/aarch64/pixblockdsp_neon.S
        ${FFMPEG_DIR}/libavcodec/aarch64/vc1dsp_init_aarch64.c
        ${FFMPEG_DIR}/libavcodec/aarch64/videodsp_init.c
    )
    # mpegvideo.c calls ff_mpv_common_init_neon when HAVE_INTRINSICS_NEON,
    # which every aarch64 config except Windows sets.
    if(NOT WIN32)
        target_sources(libavcodec PRIVATE
            ${FFMPEG_DIR}/libavcodec/neon/mpegvideo.c
        )
    endif()
    target_compile_definitions(libavcodec PRIVATE
        HAVE_NEON=1
        HAVE_ARMV8=1
        HAVE_INLINE_ASM=1
    )
endif()

target_include_directories(libavcodec BEFORE PRIVATE "${FFMPEG_OVERLAY_BUILD_DIR}")

target_include_directories(libavcodec
    PUBLIC
        $<BUILD_INTERFACE:${FFMPEG_DIR}>
        $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
    PRIVATE ${FFMPEG_ATOMICS_INCLUDE}
)
target_compile_definitions(libavcodec PRIVATE ${FFMPEG_COMMON_DEFINES})
target_compile_options(libavcodec PRIVATE -w)  # Suppress warnings in third-party code

# See FFMPEG_FORCED_CONFIGS.
target_compile_options(libavcodec PRIVATE -include "${FFMPEG_FORCED_CONFIG_HEADER}")

target_link_libraries(libavcodec PUBLIC libavutil)
if(WIN32)
    target_link_libraries(libavcodec PRIVATE bcrypt)
endif()

# Hidden visibility is required on aarch64. The NEON .S files use ADRP/ADD
# PC-relative addressing (movrel) for symbols like ff_cos_*, which the linker
# only accepts against locally bound symbols when emitting a shared object.
set_target_properties(libavutil libavcodec PROPERTIES
    C_VISIBILITY_PRESET hidden
    VISIBILITY_INLINES_HIDDEN ON
    FOLDER "FFmpeg")
