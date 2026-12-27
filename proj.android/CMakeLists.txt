cmake_minimum_required(VERSION 3.22)
project(projectsts LANGUAGES C CXX ASM)

if(NOT ANDROID OR NOT EXISTS "${COCOS2DX_ROOT_PATH}/external/png/prebuilt/android/${ANDROID_ABI}/libpng.a")
    message(FATAL_ERROR "Use Cocos2d-x 3.17.2 with the full v3-deps-158 Android binaries")
endif()

list(PREPEND CMAKE_MODULE_PATH "${COCOS2DX_ROOT_PATH}/cmake/Modules")
include(CocosBuildSet)
set(BUILD_EDITOR_COCOSBUILDER OFF CACHE BOOL "")
set(BUILD_EDITOR_COCOSTUDIO OFF CACHE BOOL "")
set(BUILD_EDITOR_SPINE OFF CACHE BOOL "")
set(BUILD_EXTENSIONS OFF CACHE BOOL "")
add_subdirectory("${COCOS2DX_ROOT_PATH}/cocos" "${ENGINE_BINARY_PATH}/cocos/core")
# 与引擎的 Win32 工程共用预编译头，仅在编译引擎 C++ 时启用。
target_precompile_headers(cocos2d PRIVATE
    "$<$<COMPILE_LANGUAGE:CXX>:${COCOS2DX_ROOT_PATH}/cocos/precheader.h>")
add_subdirectory("${COCOS2DX_ROOT_PATH}/cocos/platform/android" "${ENGINE_BINARY_PATH}/cocos/platform")

# 只编译主工程 Classes，排除示例与带 main 的测试程序。
file(GLOB_RECURSE GAME_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/../Classes/*.cpp")
add_library(projectsts SHARED main.cpp ${GAME_SOURCES})
target_compile_features(projectsts PRIVATE cxx_std_17)
target_include_directories(projectsts PRIVATE ../Classes "${COCOS2DX_ROOT_PATH}/external")
target_link_libraries(projectsts PRIVATE -Wl,--whole-archive cpp_android_spec -Wl,--no-whole-archive cocos2d)
target_link_options(projectsts PRIVATE -Wl,-z,max-page-size=16384)
set_target_properties(projectsts PROPERTIES
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/jni/${ANDROID_ABI}")
