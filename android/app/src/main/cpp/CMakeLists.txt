cmake_minimum_required(VERSION 3.22.1)
project(helpermic_asr LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

# Fixed upstream source and archive checksum: v1.8.2, not a moving branch.
# For offline/local development, pass -DFETCHCONTENT_SOURCE_DIR_WHISPER=/path/to/whisper.cpp.
include(FetchContent)
FetchContent_Declare(whisper
    URL https://github.com/ggml-org/whisper.cpp/archive/4979e04f5dcaccb36057e059bbaed8a2f5288315.tar.gz
    URL_HASH SHA256=ec8e33f4c838ed459ad0a23da255c0262f150a6f54839a17e504ddf1495305d5
)
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
set(WHISPER_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(WHISPER_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(WHISPER_BUILD_SERVER OFF CACHE BOOL "" FORCE)
set(WHISPER_CURL OFF CACHE BOOL "" FORCE)
set(GGML_NATIVE OFF CACHE BOOL "" FORCE)
set(GGML_OPENMP OFF CACHE BOOL "" FORCE)
set(GGML_CPU ON CACHE BOOL "" FORCE)
set(GGML_CPU_KLEIDIAI OFF CACHE BOOL "" FORCE)
set(GGML_BACKEND_DL OFF CACHE BOOL "" FORCE)
set(GGML_BLAS OFF CACHE BOOL "" FORCE)
set(GGML_LLAMAFILE OFF CACHE BOOL "" FORCE)
set(GGML_METAL OFF CACHE BOOL "" FORCE)
set(GGML_VULKAN OFF CACHE BOOL "" FORCE)
set(GGML_CUDA OFF CACHE BOOL "" FORCE)
# ARMv8 baseline is deliberate: do not assume optional dot-product/FP16 instructions.
if(ANDROID_ABI STREQUAL "arm64-v8a")
    # Upstream's informational feature probe invokes clang directly without the
    # NDK --target argument. Supplying GGML_CPU_ARM_ARCH there makes it probe
    # x86 with an ARM -march. Apply the baseline to actual cross-compiled targets.
    set(GGML_CPU_ARM_ARCH "" CACHE STRING "" FORCE)
    add_compile_options(-march=armv8-a)
endif()
FetchContent_MakeAvailable(whisper)

add_library(helpermic_asr SHARED helpermic_asr.cpp)
target_link_libraries(helpermic_asr PRIVATE whisper)
target_compile_options(helpermic_asr PRIVATE -O3 -fvisibility=hidden)
if(ANDROID)
    target_link_libraries(helpermic_asr PRIVATE log android)
    # Also applied explicitly for 16-KiB-page Android devices when using NDK r27.
    target_link_options(helpermic_asr PRIVATE "-Wl,-z,max-page-size=16384")
else()
    # Enables a genuine host JNI smoke test with the same Kotlin/Java native entry points.
    find_package(JNI REQUIRED)
    target_include_directories(helpermic_asr PRIVATE ${JNI_INCLUDE_DIRS})
endif()
