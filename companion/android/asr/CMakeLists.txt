cmake_minimum_required(VERSION 3.22)
project(mica_speech LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Only the CPU transcription library. No network, plug-ins or hardware
# probing on the machine which builds Pocket.
foreach(option BUILD_SHARED_LIBS GGML_NATIVE GGML_BACKEND_DL GGML_OPENMP
    GGML_CCACHE GGML_LLAMAFILE GGML_CPU_REPACK GGML_CPU_KLEIDIAI GGML_METAL
    GGML_ACCELERATE GGML_SSE42 GGML_AVX GGML_AVX2 GGML_FMA GGML_F16C
    WHISPER_BUILD_TESTS WHISPER_BUILD_EXAMPLES WHISPER_BUILD_SERVER WHISPER_CURL)
  set(${option} OFF CACHE BOOL "" FORCE)
endforeach()
add_compile_options(-ffile-prefix-map=${WHISPER_SOURCE}=/whisper
                    -ffile-prefix-map=${CMAKE_CURRENT_SOURCE_DIR}=/mica
                    -ffile-prefix-map=${CMAKE_CURRENT_BINARY_DIR}=/build)
add_subdirectory("${WHISPER_SOURCE}" whisper EXCLUDE_FROM_ALL)
add_library(mica_speech SHARED notes.cpp)
target_link_libraries(mica_speech PRIVATE whisper)
target_link_options(mica_speech PRIVATE -Wl,--exclude-libs,ALL -Wl,--gc-sections
                    -Wl,-z,max-page-size=16384 -Wl,-z,now -Wl,-z,relro -Wl,--strip-all)
