cmake_minimum_required(VERSION 3.24)
project(coc_vr LANGUAGES CXX)

if(NOT CMAKE_SIZEOF_VOID_P EQUAL 4)
  message(FATAL_ERROR "O jogo e 32-bit: configure com -A Win32")
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)
set(BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(BUILD_API_LAYERS OFF CACHE BOOL "" FORCE)
set(BUILD_CONFORMANCE_TESTS OFF CACHE BOOL "" FORCE)
set(DYNAMIC_LOADER OFF CACHE BOOL "" FORCE)
FetchContent_Declare(openxr
  GIT_REPOSITORY https://github.com/KhronosGroup/OpenXR-SDK.git
  GIT_TAG release-1.1.65
  GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(openxr)

FetchContent_Declare(minhook
  GIT_REPOSITORY https://github.com/TsudaKageyu/minhook.git
  GIT_TAG v1.3.4
  GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(minhook)

add_subdirectory(tools/xrprobe)
add_subdirectory(src/cocvr)
add_subdirectory(src/capture)
add_subdirectory(tools/holdmathtest)
add_subdirectory(tools/armtest)
add_subdirectory(tools/handtest)
add_subdirectory(tools/holdtest)
add_subdirectory(tools/pointtest)
add_subdirectory(tools/lighttest)
add_subdirectory(tools/q2bridge)
