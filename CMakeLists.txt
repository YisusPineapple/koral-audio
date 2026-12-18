cmake_minimum_required(VERSION 3.20)
project(koral_native VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_C_STANDARD 17)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

option(KORAL_BUILD_LINUX "Build Linux target" ON)
option(KORAL_BUILD_TESTS "Build native unit tests" ON)
option(KORAL_BUILD_BENCH "Build low-spec performance benchmark" ON)
option(KORAL_LOW_SPEC_BUILD "Optimize binary size and RAM for legacy/weak devices" OFF)
option(KORAL_ARCH_PENRYN_SAFE "Target Penryn/Core2 x86_64 (SSE2/SSSE3, no AVX) e.g. Pentium E5800" OFF)
option(KORAL_ENABLE_OPUS "Enable optional Opus decoding via system libopusfile" OFF)

# 1. C17 Audio & DSP Engine (phazor_ng)
add_library(phazor_ng STATIC
  engine_c/src/phazor_biquad.c
  engine_c/src/phazor_bs2b.c
  engine_c/src/phazor_replaygain.c
  engine_c/src/phazor_engine.c
)
target_include_directories(phazor_ng PUBLIC
  ${CMAKE_CURRENT_SOURCE_DIR}/engine_c/include
)
if(UNIX AND NOT APPLE)
  target_link_libraries(phazor_ng PUBLIC m)
endif()
set_target_properties(phazor_ng PROPERTIES POSITION_INDEPENDENT_CODE ON)

# 2. C++20 Core Library (koral_core)
add_library(koral_core STATIC
  core_cpp/src/track.cpp
  core_cpp/src/codec_registry.cpp
  core_cpp/src/cue_parser.cpp
  core_cpp/src/lrc_parser.cpp
  core_cpp/src/smart_playlist.cpp
  core_cpp/src/queue_controller.cpp
  core_cpp/src/layout_engine.cpp
  core_cpp/src/art_theme.cpp
  core_cpp/src/library_store.cpp
  core_cpp/src/tag_io.cpp
  core_cpp/src/waveform.cpp
  core_cpp/src/loudness_analyzer.cpp
  core_cpp/src/playlist_io.cpp
  core_cpp/src/playlist_cue_manager.cpp
  core_cpp/src/koral_config.cpp
  core_cpp/src/tag_editor.cpp
  core_cpp/src/spectrum_fft.cpp
  core_cpp/src/ui_identity.cpp
  core_cpp/src/transition_engine.cpp
  core_cpp/src/offline_analytics.cpp
  core_cpp/src/silence_scanner.cpp
  core_cpp/src/linux_notifications.cpp
  core_cpp/src/audio_decoder.cpp
  core_cpp/src/audio_output.cpp
)
set_source_files_properties(core_cpp/src/silence_scanner.cpp PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)
# 1b. Vendored single-file audio decoders & miniaudio output (isolated from -Werror)
add_library(koral_third_party STATIC
  core_cpp/src/third_party_impl.c
  third_party/stb_vorbis.c
)
target_include_directories(koral_third_party PUBLIC
  ${CMAKE_CURRENT_SOURCE_DIR}/third_party
)
if(UNIX AND NOT APPLE)
  target_link_libraries(koral_third_party PUBLIC ${CMAKE_DL_LIBS} m)
endif()
if(NOT MSVC)
  target_compile_options(koral_third_party PRIVATE -w)
  if(KORAL_ARCH_PENRYN_SAFE AND NOT ANDROID AND CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64|AMD64")
    target_compile_options(koral_third_party PRIVATE -march=core2 -mssse3 -mtune=generic)
  endif()
endif()
set_target_properties(koral_third_party PROPERTIES POSITION_INDEPENDENT_CODE ON)

target_include_directories(koral_core PUBLIC
  ${CMAKE_CURRENT_SOURCE_DIR}/core_cpp/include
)
target_include_directories(koral_core SYSTEM PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/third_party
)
target_link_libraries(koral_core PUBLIC phazor_ng PRIVATE koral_third_party)
if(KORAL_ENABLE_OPUS AND NOT ANDROID)
  find_package(PkgConfig REQUIRED)
  pkg_check_modules(OPUSFILE REQUIRED opusfile)
  target_compile_definitions(koral_core PRIVATE KORAL_HAS_OPUSFILE=1)
  target_include_directories(koral_core SYSTEM PRIVATE ${OPUSFILE_INCLUDE_DIRS})
  target_link_libraries(koral_core PRIVATE ${OPUSFILE_LIBRARIES})
endif()
if(NOT ANDROID)
  find_package(Threads REQUIRED)
  target_link_libraries(koral_core PUBLIC Threads::Threads)
endif()
set_target_properties(koral_core PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_compile_definitions(koral_core PUBLIC KORAL_VERSION_STRING="${PROJECT_VERSION}")

if(KORAL_LOW_SPEC_BUILD)
  target_compile_definitions(phazor_ng PUBLIC KORAL_LOW_SPEC_DEFAULT=1)
  target_compile_definitions(koral_core PUBLIC KORAL_LOW_SPEC_DEFAULT=1)
endif()

# Compiler warnings & safe Penryn/Core2 tuning (SSE2/SSSE3, avoids AVX traps)
foreach(tgt phazor_ng koral_core)
  if(MSVC)
    target_compile_options(${tgt} PRIVATE /W4)
  else()
    target_compile_options(${tgt} PRIVATE -Wall -Wextra -Wpedantic)
    if(KORAL_ARCH_PENRYN_SAFE AND NOT ANDROID AND CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64|AMD64")
      target_compile_options(${tgt} PRIVATE -march=core2 -mssse3 -mtune=generic)
    endif()
  endif()
endforeach()

# 3. Android JNI Shared Library
if(ANDROID)
  find_library(LOG_LIB log)
  find_library(ANDROID_LIB android)
  add_library(koral_jni SHARED
    android/jni/koral_jni.cpp
  )
  target_link_libraries(koral_jni PRIVATE
    koral_core
    phazor_ng
    ${LOG_LIB}
    ${ANDROID_LIB}
  )
endif()

# 4. Linux Executable
if(KORAL_BUILD_LINUX AND NOT ANDROID)
  add_executable(koral_linux
    linux/src/main_linux.cpp
  )
  target_link_libraries(koral_linux PRIVATE koral_core phazor_ng)
  if(KORAL_ARCH_PENRYN_SAFE AND CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64|AMD64")
    target_compile_options(koral_linux PRIVATE -march=core2 -mssse3 -mtune=generic)
  endif()
endif()

# 5. Native Unit Test Suite
if(KORAL_BUILD_TESTS AND NOT ANDROID)
  enable_testing()
  add_executable(koral_tests
    tests/test_suite.cpp
  )
  target_link_libraries(koral_tests PRIVATE koral_core phazor_ng)
  if(KORAL_ARCH_PENRYN_SAFE AND CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64|AMD64")
    target_compile_options(koral_tests PRIVATE -march=core2 -mssse3 -mtune=generic)
  endif()
  add_test(NAME koral_native_tests COMMAND koral_tests)
endif()

# 6. Low-Spec Performance Benchmark
if(KORAL_BUILD_BENCH AND NOT ANDROID)
  add_executable(koral_bench
    tests/bench_low_spec.cpp
  )
  target_link_libraries(koral_bench PRIVATE koral_core phazor_ng)
  if(KORAL_ARCH_PENRYN_SAFE AND CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64|AMD64")
    target_compile_options(koral_bench PRIVATE -march=core2 -mssse3 -mtune=generic)
  endif()
endif()

# 7. Linux Install & CPack Packaging (DEB / RPM / TGZ / AppImage staging)
if(KORAL_BUILD_LINUX AND NOT ANDROID)
  install(TARGETS koral_linux RUNTIME DESTINATION bin)
  install(FILES linux/packaging/koral-audio.desktop DESTINATION share/applications)
  install(FILES linux/packaging/com.koral.audioplayer.metainfo.xml DESTINATION share/metainfo)
  install(FILES linux/packaging/koral-logo.svg DESTINATION share/icons/hicolor/scalable/apps RENAME com.koral.audioplayer.svg)

  set(CPACK_PACKAGE_NAME "koral-audio")
  set(CPACK_PACKAGE_VERSION "${PROJECT_VERSION}")
  set(CPACK_PACKAGE_VENDOR "Koral Audio Contributors")
  set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "100% Offline C++20/C17 Audio Library and DSP Engine")
  set(CPACK_PACKAGE_CONTACT "Jesús Piña <jesuspina0930@gmail.com>")
  if(CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64|AMD64")
    set(CPACK_DEBIAN_PACKAGE_ARCHITECTURE "amd64")
  elseif(CMAKE_SYSTEM_PROCESSOR MATCHES "aarch64|arm64")
    set(CPACK_DEBIAN_PACKAGE_ARCHITECTURE "arm64")
  elseif(CMAKE_SYSTEM_PROCESSOR MATCHES "armv7")
    set(CPACK_DEBIAN_PACKAGE_ARCHITECTURE "armhf")
  elseif(CMAKE_SYSTEM_PROCESSOR MATCHES "i686|i386")
    set(CPACK_DEBIAN_PACKAGE_ARCHITECTURE "i386")
  endif()
  set(CPACK_DEBIAN_PACKAGE_SECTION "sound")
  set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS ON)
  set(CPACK_RPM_PACKAGE_GROUP "Applications/Multimedia")
  include(CPack)
endif()
