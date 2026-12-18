cmake_minimum_required(VERSION 3.21)
project(Pitchuragi LANGUAGES C CXX RC)

if(NOT WIN32)
  message(FATAL_ERROR "Pitchuragi targets Windows only")
endif()

set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set_property(GLOBAL PROPERTY USE_FOLDERS ON)
# static CRT: no VC++ redistributable needed on user machines
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

set(TP ${CMAKE_SOURCE_DIR}/third_party)
set(BASIS ${TP}/basis_universal)
if(NOT EXISTS ${BASIS}/transcoder/basisu_transcoder.cpp)
  message(FATAL_ERROR "third_party missing. Run: git submodule update --init")
endif()

find_package(Python3 REQUIRED COMPONENTS Interpreter)

# ---- generated assets (embedded font, Slug shaders, icons) ----
set(GEN_HEADER ${CMAKE_SOURCE_DIR}/src/gen_assets.h)
file(GLOB ICON_RGBA ${CMAKE_SOURCE_DIR}/assets/*.rgba)
add_custom_command(
  OUTPUT ${GEN_HEADER}
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/gen_assets.py
  DEPENDS ${CMAKE_SOURCE_DIR}/tools/gen_assets.py ${ICON_RGBA}
  WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
  COMMENT "Generating gen_assets.h")
add_custom_target(gen_assets DEPENDS ${GEN_HEADER})

# ---- Basis Universal transcoder + zstd ----
add_library(basis_transcoder STATIC
  ${BASIS}/transcoder/basisu_transcoder.cpp
  ${BASIS}/zstd/zstd.c)
target_compile_definitions(basis_transcoder PRIVATE BASISD_SUPPORT_KTX2_ZSTD=1)
target_include_directories(basis_transcoder PRIVATE ${BASIS}/transcoder)
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
  target_compile_options(basis_transcoder PRIVATE -Wno-everything)
endif()

# ---- Basis Universal encoder (linked straight into the exe, used from C) ----
set(ENC ${BASIS}/encoder)
set(ENC_NAMES
  backend basis_file comp enc etc frontend gpu_texture pvrtc1_4 resampler
  resample_filters ssim uastc_enc bc7e_scalar dds_export bc7enc kernels_sse
  bc15_spmd bc15_spmd_sse opencl uastc_hdr_4x4_enc astc_hdr_6x6_enc
  astc_hdr_common astc_ldr_common astc_ldr_encode astc_ldr_fencode
  xbc7_encode tinyexr wasm_api)
set(ENC_SRCS)
foreach(n ${ENC_NAMES})
  list(APPEND ENC_SRCS ${ENC}/basisu_${n}.cpp)
endforeach()
list(APPEND ENC_SRCS
  src/basis_shim.cpp
  ${ENC}/jpgd.cpp ${ENC}/pvpngreader.cpp
  ${ENC}/3rdparty/basisu_wuffs.cpp ${ENC}/3rdparty/android_astc_decomp.cpp)

add_library(basis_encoder STATIC ${ENC_SRCS})
target_compile_definitions(basis_encoder PRIVATE
  BASISU_SUPPORT_SSE=1 BASISU_SUPPORT_OPENCL=0 BASISD_SUPPORT_KTX2_ZSTD=1
  _CRT_SECURE_NO_WARNINGS)
target_include_directories(basis_encoder PRIVATE ${BASIS}/transcoder ${ENC})
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
  target_compile_options(basis_encoder PRIVATE -msse4.1 -Wno-everything)
endif()

# ---- viewer ----
add_executable(pitchuragi WIN32 src/main.c assets/app.rc)
add_dependencies(pitchuragi gen_assets)
target_include_directories(pitchuragi PRIVATE
  src ${TP}/sokol ${TP}/stb ${TP}/clay ${TP}/cslug ${ENC})
target_compile_definitions(pitchuragi PRIVATE SOKOL_GLCORE _CRT_SECURE_NO_WARNINGS)
if(CMAKE_C_COMPILER_ID MATCHES "Clang|GNU")
  target_compile_options(pitchuragi PRIVATE
    -Wall -Wno-unused-function -Wno-missing-braces -Wno-unused-variable)
endif()
target_link_libraries(pitchuragi PRIVATE
  basis_transcoder basis_encoder user32 gdi32 shell32 kernel32 comdlg32)
# C main, C++ libs: link with the C++ driver so the runtime is pulled in
set_target_properties(pitchuragi PROPERTIES LINKER_LANGUAGE CXX)

# ---- installer: setup stub + appended viewer exe ----
add_executable(setup_stub WIN32 src/setup.c assets/app.rc)
target_compile_definitions(setup_stub PRIVATE UNICODE _UNICODE _CRT_SECURE_NO_WARNINGS)
target_link_libraries(setup_stub PRIVATE user32 shell32 ole32 advapi32 uuid)
if(CMAKE_C_COMPILER_FRONTEND_VARIANT STREQUAL "GNU")
  target_link_options(setup_stub PRIVATE -Wl,/entry:wWinMainCRTStartup)
else()
  target_link_options(setup_stub PRIVATE /entry:wWinMainCRTStartup)
endif()

add_custom_command(
  OUTPUT ${CMAKE_BINARY_DIR}/Pitchuragi-Setup.exe
  COMMAND ${CMAKE_COMMAND}
          -DSTUB=$<TARGET_FILE:setup_stub> -DPAYLOAD=$<TARGET_FILE:pitchuragi>
          -DOUT=${CMAKE_BINARY_DIR}/Pitchuragi-Setup.exe
          -P ${CMAKE_SOURCE_DIR}/cmake/make_setup.cmake
  DEPENDS setup_stub pitchuragi ${CMAKE_SOURCE_DIR}/cmake/make_setup.cmake
  COMMENT "Packing Pitchuragi-Setup.exe")
add_custom_target(installer ALL DEPENDS ${CMAKE_BINARY_DIR}/Pitchuragi-Setup.exe)
