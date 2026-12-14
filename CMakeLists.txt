# Trishula: Asura's Wrath (Xbox 360, the asuras-wrath-recomp ReXGlue port) for the Switch 2
# under kaiHEN, with its mantra renderer on OunceVK and XMA audio through audren.
#
#   ./setup.sh       (once: the upstream recomp at its pinned commit, our patches, codegen)
#   ./build.sh       (configure, build, nand-guard, cntvct check, elf2nro)
#
# Sources come from the upstream checkout (AW360_UPSTREAM): ReXGlue with our Switch patches
# (REX_PLATFORM_SWITCH) and the game code generated from asurawrath_manifest_nonvol.toml,
# which matches the retail default.xex (image base/size, title id, entry point).
cmake_minimum_required(VERSION 3.20)
project(aw360 LANGUAGES C CXX)

set(CMAKE_C_STANDARD 17)
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_C_EXTENSIONS ON)
set(CMAKE_CXX_EXTENSIONS ON)

get_filename_component(KP "${CMAKE_CURRENT_SOURCE_DIR}/.." ABSOLUTE)
# The upstream checkout: setup.sh's upstream/asuras-wrath-recomp, else the study one beside.
set(AW360_UPSTREAM "" CACHE PATH "asuras-wrath-recomp checkout, patched (setup.sh)")
if(NOT AW360_UPSTREAM)
  if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/upstream/asuras-wrath-recomp")
    set(AW360_UPSTREAM "${CMAKE_CURRENT_SOURCE_DIR}/upstream/asuras-wrath-recomp")
  else()
    set(AW360_UPSTREAM "${KP}/_etude/aw360")
  endif()
endif()
set(AW "${AW360_UPSTREAM}")
set(R "${AW}/thirdparty/rexglue")
set(T "${R}/thirdparty")
set(GEN "${AW}/generated")
# The game code: asurawrath_manifest_diet.toml (registers as C++ locals, mgr-nx-deko's generator
# options; docs/codegen-ab.md), direct calls made by tools/direct_calls.py.
set(AW360_GEN "diet" CACHE STRING
    "generated/<dir> to build: diet (asurawrath_manifest_diet.toml), dietb, nonvol (1.1.0)")

option(AW360_DIAG "Kernel-call breadcrumbs, dumped to sdmc:/aw360/crumbs.txt every 100 ms" OFF)

# Source paths in the binary (assert and log messages) relative, not the builder's home.
set(AW360_PREFIX_MAP "-ffile-prefix-map=${CMAKE_CURRENT_SOURCE_DIR}=trishula"
    "-ffile-prefix-map=${AW}=asuras-wrath-recomp")
add_compile_options(${AW360_PREFIX_MAP})
add_compile_options(-mcpu=cortex-a78c+crypto -O3 -ffunction-sections -fdata-sections
                    -fno-strict-aliasing -D_GNU_SOURCE -DSPDLOG_NO_TZ_OFFSET -DSPDLOG_FMT_EXTERNAL
                    -DFMT_HEADER_ONLY -DSPDLOG_HEADER_ONLY -DREXGLUE_BUILD_CONFIG="Release"
                    -Wno-deprecated-declarations $<$<COMPILE_LANGUAGE:CXX>:-fno-char8_t>
                    "SHELL:-include ${CMAKE_CURRENT_SOURCE_DIR}/include/rex_switch_shim.h")
include_directories(
    "${CMAKE_CURRENT_SOURCE_DIR}/include" "${R}/include" "${R}" "${R}/src"
    "${T}/fmt/include" "${T}/spdlog/include" "${T}/tomlplusplus/include" "${T}/xxHash"
    "${T}/utfcpp/source" "${T}/cli11/include" "${T}/disruptorplus/include" "${T}/simde"
    "${T}/o1heap/o1heap" "${T}" "${T}/libmspack/cabextract/mspack" "${T}/imgui"
    "${GEN}" "${GEN}/${AW360_GEN}" "${T}/renderdoc" "${CMAKE_CURRENT_SOURCE_DIR}/third_party/mini-sdl3/include")

# ---- ReXGlue ---------------------------------------------------------------------------
set(CORE
    arena bit_map bit_stream byte_stream clock cvar exception_handler filesystem
    filesystem_wildcard hash logging memory mutex ring_buffer string_buffer threading
    timer_queue utf8 vec128
    atomic_posix clock_posix dbg_posix filesystem_posix system_posix threading_posix
    platform/console_posix platform/env_posix math_gcc dynlib_posix socket_posix
    memory_switch mapped_memory_switch seh_switch exception_handler_switch
    fiber_android fiber_android_arm64)
list(TRANSFORM CORE PREPEND "${R}/src/core/")
list(TRANSFORM CORE APPEND ".cpp")
list(APPEND CORE "${R}/src/graphics/xenos.cpp" "${R}/src/graphics/pipeline/texture/info.cpp"
    "${R}/src/graphics/pipeline/texture/info_formats.cpp" "${R}/src/graphics/pipeline/texture/extent.cpp"
    "${R}/src/graphics/pipeline/texture/util.cpp" "${R}/src/graphics/pipeline/texture/conversion.cpp")

set(SYSTEM
    runtime embedded_metadata achievement_manager achievements kernel_state view_trace xmemory
    kernel_module user_module xthread xevent xfile xmutant xsemaphore xtimer xiocompletion
    xnotifylistener xenumerator xsocket xsymboliclink xobject xmodule guest_path
    util/object_table util/native_list util/xdbf_utils util/gameinfo_utils
    xam/app_manager xam/content_manager xam/user_profile
    ppc_types elf_module entry_table export_resolver lzx mmio_handler map_parser module
    function_dispatcher thread thread_state xex_module)
list(TRANSFORM SYSTEM PREPEND "${R}/src/system/")
list(TRANSFORM SYSTEM APPEND ".cpp")

# The lists in ReXGlue's CMakeLists (cert_monitor, debug_monitor and vfs_dump are left out there).
set(KERNEL kernel_init.cpp xam/xam_module.cpp xam/xam_avatar.cpp xam/xam_content.cpp xam/xam_content_aggregate.cpp xam/xam_content_device.cpp xam/xam_debug.cpp xam/xam_enum.cpp xam/xam_info.cpp xam/xam_input.cpp xam/xam_locale.cpp xam/xam_msg.cpp xam/xam_net.cpp xam/xam_notify.cpp xam/xam_nui.cpp xam/xam_party.cpp xam/xam_task.cpp xam/xam_ui.cpp xam/xam_user.cpp xam/xam_video.cpp xam/xam_voice.cpp xam/xam_misc.cpp xam/apps/xam_app.cpp xam/apps/xgi_app.cpp xam/apps/xlivebase_app.cpp xam/apps/xmp_app.cpp xbdm/xbdm_module.cpp xbdm/xbdm_misc.cpp xboxkrnl/xboxkrnl_crypt.cpp xboxkrnl/xboxkrnl_debug.cpp xboxkrnl/xboxkrnl_error.cpp xboxkrnl/xboxkrnl_hal.cpp xboxkrnl/xboxkrnl_hid.cpp xboxkrnl/xboxkrnl_io.cpp xboxkrnl/xboxkrnl_io_info.cpp xboxkrnl/xboxkrnl_memory.cpp xboxkrnl/xboxkrnl_misc.cpp xboxkrnl/xboxkrnl_module.cpp xboxkrnl/xboxkrnl_modules.cpp xboxkrnl/xboxkrnl_ob.cpp xboxkrnl/xboxkrnl_rtl.cpp xboxkrnl/xboxkrnl_strings.cpp xboxkrnl/xboxkrnl_threading.cpp xboxkrnl/xboxkrnl_video.cpp xboxkrnl/xboxkrnl_xconfig.cpp xboxkrnl/xboxkrnl_audio.cpp xboxkrnl/xboxkrnl_audio_xma.cpp crt/heap.cpp crt/file.cpp crt/memory.cpp crt/string.cpp crt/threading.cpp)
list(TRANSFORM KERNEL PREPEND "${R}/src/kernel/")
set(FILESYSTEM device.cpp entry.cpp virtual_file_system.cpp devices/disc_image_device.cpp devices/disc_image_entry.cpp devices/disc_image_file.cpp devices/host_path_device.cpp devices/host_path_entry.cpp devices/host_path_file.cpp devices/null_device.cpp devices/null_entry.cpp devices/null_file.cpp devices/stfs_container_device.cpp devices/stfs_container_entry.cpp devices/stfs_container_file.cpp)
list(TRANSFORM FILESYSTEM PREPEND "${R}/src/filesystem/")
set(AUDIO "${R}/src/audio/audio_driver.cpp" "${R}/src/audio/audio_system.cpp"
    "${R}/src/audio/downmix.cpp" "${R}/src/audio/xma_register_file.cpp"
    "${R}/src/audio/xma_decoder.cpp"
    "${R}/src/audio/nop/nop_audio_system.cpp")
set(INPUT "${R}/src/input/input_system.cpp" "${R}/src/input/device_assignment.cpp"
    "${R}/src/input/state_merge.cpp" "${R}/src/input/nop/nop_input_driver.cpp")
set(GRAPHICS flags register_file registers pipeline/shader/shader format/ucode sampler_info
    graphics_system command_processor util/draw_extent_estimator util/draw packet_disassembler)
list(TRANSFORM GRAPHICS PREPEND "${R}/src/graphics/")
list(TRANSFORM GRAPHICS APPEND ".cpp")
set(THIRDPARTY "${T}/aes_128/aes.c" "${T}/libmspack/cabextract/mspack/lzxd.c"
    "${T}/o1heap/o1heap/o1heap.c" "${T}/xxHash/xxhash.c")
set_source_files_properties(${THIRDPARTY} PROPERTIES COMPILE_OPTIONS "-w")
set_source_files_properties("${T}/o1heap/o1heap/o1heap.c" PROPERTIES COMPILE_DEFINITIONS
    "O1HEAP_CONFIG_HEADER=\"${R}/include/rex/o1heap_config.h\"")

add_library(rexglue_switch STATIC ${CORE} ${SYSTEM} ${KERNEL} ${FILESYSTEM} ${AUDIO} ${INPUT}
    ${GRAPHICS} ${THIRDPARTY})

# ---- audio: XMA decoding (FFmpeg's xmaframes, rexglue's copy) + audren output -----------------
option(AW360_AUDIO "Decode XMA with FFmpeg and play it through audren; OFF: silent" ON)
if(AW360_AUDIO)
  enable_language(ASM)
  set(FFMPEG_DIR "${T}/FFmpeg")
  include(ffmpeg/sources.cmake)
  list(APPEND FFMPEG_AVUTIL_SOURCES "${FFMPEG_DIR}/libavutil/aarch64/cpu.c"
      "${FFMPEG_DIR}/libavutil/aarch64/float_dsp_init.c"
      "${FFMPEG_DIR}/libavutil/aarch64/float_dsp_neon.S")
  file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/ffmpeg-overlay/libavcodec")
  foreach(f codec_list.c parser_list.c bsf_list.c)
    configure_file("${T}/ffmpeg-overlay/${f}"
        "${CMAKE_CURRENT_BINARY_DIR}/ffmpeg-overlay/libavcodec/${f}" COPYONLY)
  endforeach()
  add_library(aw360_avutil STATIC ${FFMPEG_AVUTIL_SOURCES})
  add_library(aw360_avcodec STATIC ${FFMPEG_AVCODEC_SOURCES})
  # FFmpeg's Bink video decoder, for the PC app's native Bink decoding (bink_native.cpp, in
  # place of the game's recompiled decoder: the title and episode movies are CPU-bound, and
  # the CPU runs slower on the dock). Plain C, as on PC (bink_ffmpeg_stubs.c).
  add_library(aw360_bink STATIC "${FFMPEG_DIR}/libavcodec/bink.c"
      "${FFMPEG_DIR}/libavcodec/binkdsp.c" "${FFMPEG_DIR}/libavcodec/blockdsp.c"
      "${FFMPEG_DIR}/libavcodec/hpeldsp.c" "${AW}/src/game/bink_ffmpeg_stubs.c")
  foreach(lib aw360_avutil aw360_avcodec aw360_bink)
    # Not the project-wide options and include paths (the rex shim is C++ and is force-included
    # even into FFmpeg's .S files): FFmpeg gets only the CPU flags and its own headers.
    set_property(TARGET ${lib} PROPERTY COMPILE_OPTIONS -mcpu=cortex-a78c+crypto -O3
        -ffunction-sections -fdata-sections -fno-strict-aliasing ${AW360_PREFIX_MAP})
    set_property(TARGET ${lib} PROPERTY INCLUDE_DIRECTORIES "")
    # ffmpeg/config.h (the Switch's) before FFmpeg's own, which has no Switch case.
    target_include_directories(${lib} BEFORE PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/ffmpeg")
    target_include_directories(${lib} PRIVATE "${FFMPEG_DIR}" "${FFMPEG_DIR}/compat/atomics/gcc")
    target_compile_definitions(${lib} PRIVATE HAVE_AV_CONFIG_H _USE_MATH_DEFINES)
    target_compile_options(${lib} PRIVATE -w $<$<COMPILE_LANGUAGE:C>:-std=gnu11>)
    set_target_properties(${lib} PROPERTIES C_VISIBILITY_PRESET hidden)
  endforeach()
  target_include_directories(aw360_avcodec BEFORE PRIVATE
      "${CMAKE_CURRENT_BINARY_DIR}/ffmpeg-overlay")
  target_link_libraries(aw360_avcodec PUBLIC aw360_avutil)
  target_link_libraries(aw360_bink PUBLIC aw360_avcodec)
  target_include_directories(rexglue_switch PRIVATE "${FFMPEG_DIR}")
  target_sources(rexglue_switch PRIVATE "${R}/src/audio/xma_context.cpp")
else()
  # Stage 1's stand-in for libavutil/log.h (xma_decoder.cpp only installs a log callback).
  target_include_directories(rexglue_switch BEFORE PRIVATE
      "${CMAKE_CURRENT_SOURCE_DIR}/include-noffmpeg")
endif()

# ---- the game ---------------------------------------------------------------------------
file(GLOB GAME_SOURCES "${GEN}/${AW360_GEN}/*.cpp")
# The function registry and init tables run once at boot; at -O3 GCC spends 21 minutes on the
# registry alone (2.7 MB of one function), the build's longest step by far.
set_source_files_properties("${GEN}/${AW360_GEN}/asurawrath_register.cpp"
    "${GEN}/${AW360_GEN}/asurawrath_init.cpp" PROPERTIES COMPILE_OPTIONS "-O1")
# AW360_LTO: ThinLTO on the game code (Clang bitcode, LLVM's gold plugin in GNU ld), so that the
# direct calls tools/direct_calls.py writes are inlined across files too. An object library: no
# bitcode archive to index. The registry and init tables stay out of it (huge, run once).
option(AW360_LTO "ThinLTO on the generated game code" ON)
if(AW360_LTO)
  add_library(asura_recomp OBJECT ${GAME_SOURCES})
  # SPDLOG_NO_TLS: spdlog's thread_id() cache is a thread_local, emulated in this Clang code and
  # native in the GCC code; under LTO the linker keeps the bitcode one, which then turns into
  # __emutls_v.*, and the GCC objects lose theirs (undefined spdlog::details::os::thread_id()::tid).
  # It is the only thread_local the game code pulls in.
  target_compile_options(asura_recomp PRIVATE -flto=thin -DSPDLOG_NO_TLS)
  set_source_files_properties("${GEN}/${AW360_GEN}/asurawrath_register.cpp"
      "${GEN}/${AW360_GEN}/asurawrath_init.cpp" PROPERTIES COMPILE_OPTIONS "-O1;-fno-lto")
else()
  add_library(asura_recomp STATIC ${GAME_SOURCES})
endif()
# The game's code through Clang (tools/clang-launch.sh): the generated C++ is written for it,
# and it comes out ~40 % smaller than GCC's and builds 4x faster.
set_target_properties(asura_recomp PROPERTIES
    CXX_COMPILER_LAUNCHER "${CMAKE_CURRENT_SOURCE_DIR}/tools/clang-launch.sh")
target_compile_options(asura_recomp PRIVATE -Wno-unused -Wno-unused-label -Wno-unused-variable)

# ---- the renderer: the PC port's mantra on OunceVK ---------------------------------------
# AW360_RENDER=OFF builds the CPU probe (null GPU) as before.
option(AW360_RENDER "Draw with mantra (Vulkan, OunceVK); OFF: the null GPU" ON)
set(MANTRA "${AW}/src/mantra_renderer")
set(MANTRA_SOURCES plugin_main native_graphics_system native_command_processor shader_cache
    vk_image copy_pipelines rendering_backend_dynamic rendering_backend_render_pass render_targets
    shader_interface solid_fill buffer_cache draw_pipelines pipeline_store guest_draw texture_cache
    texture_decode_bc memexport)
list(TRANSFORM MANTRA_SOURCES PREPEND "${MANTRA}/")
list(TRANSFORM MANTRA_SOURCES APPEND ".cpp")
set(MANTRA_GFX primitive_processor pipeline/render_target/cache shared_memory
    pipeline/texture/cache pipeline/shader/interpreter pipeline/shader/translator
    pipeline/shader/translator_disasm)
list(TRANSFORM MANTRA_GFX PREPEND "${R}/src/graphics/")
list(TRANSFORM MANTRA_GFX APPEND ".cpp")
set(REX_UI presenter window windowed_app_context graphics_util graphics_upload_buffer_pool
    immediate_drawer
    vulkan/linked_type_descriptor_set_allocator vulkan/single_layout_descriptor_set_pool
    vulkan/ui_samplers vulkan/vulkan_device vulkan/vulkan_immediate_drawer vulkan/vulkan_instance
    vulkan/vulkan_mem_alloc vulkan/vulkan_presenter vulkan/vulkan_provider
    vulkan/vulkan_submission_tracker vulkan/vulkan_upload_buffer_pool vulkan/vulkan_util)
list(TRANSFORM REX_UI PREPEND "${R}/src/ui/")
list(TRANSFORM REX_UI APPEND ".cpp")

# mantra's host shaders (GLSL -> SPIR-V words), as in its own CMakeLists.
set(MANTRA_SHADER_OUT "${CMAKE_CURRENT_BINARY_DIR}/mantra_shaders")
file(MAKE_DIRECTORY "${MANTRA_SHADER_OUT}")
set(MANTRA_SHADER_INCS)
foreach(_spec "fullscreen.vert|fullscreen.vert|" "copy.frag|copy.frag|"
              "copy_ms.frag|copy.frag|-DMULTISAMPLE" "rect_list.geom|rect_list.geom|")
  string(REPLACE "|" ";" _parts "${_spec}")
  list(GET _parts 0 _name)
  list(GET _parts 1 _src)
  list(GET _parts 2 _args)
  add_custom_command(OUTPUT "${MANTRA_SHADER_OUT}/${_name}.inc"
      COMMAND glslc --target-env=vulkan1.1 -O -mfmt=num ${_args} "${MANTRA}/shaders/${_src}"
              -o "${MANTRA_SHADER_OUT}/${_name}.inc"
      DEPENDS "${MANTRA}/shaders/${_src}" VERBATIM)
  list(APPEND MANTRA_SHADER_INCS "${MANTRA_SHADER_OUT}/${_name}.inc")
endforeach()

if(AW360_RENDER)
  add_library(mantra_switch STATIC ${MANTRA_SOURCES} ${MANTRA_GFX} ${REX_UI} ${MANTRA_SHADER_INCS}
      src/mantra_platform_switch.cpp src/switch_window.cpp)
  # ReXGlue's Vulkan headers (with Vulkan-Hpp; OunceVK ships the C ones only), then VMA.
  target_include_directories(mantra_switch BEFORE PRIVATE "${T}/vulkan-headers/include")
  target_include_directories(mantra_switch PRIVATE "${MANTRA}" "${MANTRA_SHADER_OUT}" "${AW}/src"
      "${T}/vulkan-memory-allocator/include")
  target_compile_options(mantra_switch PRIVATE -fno-fast-math -Wno-unused-variable)
  # No dlopen on the Switch: Vulkan-Hpp's DynamicLoader is left out (OunceVK is linked in).
  target_compile_definitions(mantra_switch PRIVATE VULKAN_HPP_ENABLE_DYNAMIC_LOADER_TOOL=0)
endif()

add_executable(aw360 src/main_switch.cpp src/null_graphics.cpp src/switch_pad.cpp
    src/switch_platform.cpp src/rex_stubs.cpp src/silent_audio.cpp src/switch_audio.cpp src/switch_frame_rate.cpp
    # The PC app's fix for the game's GPU spin-waits (yield, then 100 us sleeps): without
    # it a waiting thread burns a whole core and the per-thread figures mean nothing.
    "${AW}/src/game/spin_wait.cpp"
    # The PC app's script step scaling for frame rates above 30 (AW360_FPS, switch_frame_rate.cpp).
    "${AW}/src/game/script_frame_scale.cpp")
target_include_directories(aw360 PRIVATE "${AW}/src/game")
if(AW360_AUDIO)
  # The PC app's native Bink decoding (FFmpeg's decoder; ASURA_BINK=0 in env.txt: the game's).
  target_sources(aw360 PRIVATE "${AW}/src/game/bink_native.cpp")
  set_source_files_properties("${AW}/src/game/bink_native.cpp" PROPERTIES
      INCLUDE_DIRECTORIES "${CMAKE_CURRENT_SOURCE_DIR}/ffmpeg;${FFMPEG_DIR}")
  target_link_libraries(aw360 PRIVATE aw360_bink)
endif()
set_target_properties(aw360 PROPERTIES OUTPUT_NAME aw360 SUFFIX ".elf")
# Only the kernel and our own code: the game's objects keep their flags and are not rebuilt.
if(AW360_DIAG)
    target_compile_definitions(rexglue_switch PRIVATE AW360_DIAG)
    target_compile_definitions(aw360 PRIVATE AW360_DIAG)
endif()
if(AW360_RENDER)
    target_compile_definitions(aw360 PRIVATE AW360_RENDER)
    target_link_libraries(aw360 PRIVATE mantra_switch)
endif()
if(AW360_LTO)
  target_link_libraries(aw360 PRIVATE asura_recomp rexglue_switch)
  execute_process(COMMAND "${CMAKE_CURRENT_SOURCE_DIR}/tools/clang-launch.sh" --gold-plugin
      OUTPUT_VARIABLE AW360_LLVMGOLD OUTPUT_STRIP_TRAILING_WHITESPACE)
  if(NOT EXISTS "${AW360_LLVMGOLD}")
    message(FATAL_ERROR "AW360_LTO: no LLVMgold.so next to clang (${AW360_LLVMGOLD}); -DAW360_LTO=OFF")
  endif()
  cmake_host_system_information(RESULT _ncpu QUERY NUMBER_OF_LOGICAL_CORES)
  # The code generation flags of the compile line do not reach the LTO back end: pass them.
  # -emulated-tls above all: without it thread_local becomes native TLS (mrs tpidr_el0), but
  # libounce keeps the thread pointer elsewhere (-mtp=soft); build.sh checks the ELF for it.
  target_link_options(aw360 PRIVATE "-Wl,-plugin,${AW360_LLVMGOLD}" -Wl,-plugin-opt=mcpu=cortex-a78c
      -Wl,-plugin-opt=O3 -Wl,-plugin-opt=jobs=${_ncpu} -Wl,-plugin-opt=-emulated-tls
      -Wl,-plugin-opt=-function-sections -Wl,-plugin-opt=-data-sections
      "-Wl,-plugin-opt=cache-dir=${CMAKE_CURRENT_BINARY_DIR}/thinlto-cache")
else()
  target_link_libraries(aw360 PRIVATE -Wl,--whole-archive asura_recomp -Wl,--no-whole-archive
      rexglue_switch)
endif()
# Hot functions first in .text (tools/hot_order.py, from console profiles).
option(AW360_HOT_ORDER "Group the hot functions (hot_functions.ld)" ON)
if(AW360_HOT_ORDER AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/hot_functions.ld")
  target_link_options(aw360 PRIVATE
      "-Wl,--section-ordering-file=${CMAKE_CURRENT_SOURCE_DIR}/hot_functions.ld")
  set_property(TARGET aw360 APPEND PROPERTY LINK_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/hot_functions.ld")
endif()
if(AW360_AUDIO)
  target_compile_definitions(aw360 PRIVATE AW360_AUDIO)
  target_link_libraries(aw360 PRIVATE aw360_avcodec aw360_avutil)
else()
  target_sources(aw360 PRIVATE src/xma_context_silent.cpp)
endif()
if(AW360_RENDER)
    target_link_libraries(aw360 PRIVATE vulkan)  # OunceVK (libvulkan.a: -louncevk -lstdc++ -lm)
endif()
target_link_options(aw360 PRIVATE -Wl,--gc-sections -Wl,--wrap=pthread_create -Wl,--wrap=open -Wl,--wrap=close -Wl,--wrap=ftruncate -Wl,--wrap=fsync -Wl,--wrap=stat
    -Wl,-Map,${CMAKE_CURRENT_BINARY_DIR}/aw360.map)
