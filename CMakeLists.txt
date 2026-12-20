cmake_minimum_required(VERSION 3.25)
project(ComPulsePathformats LANGUAGES CXX)

# Point this at a Pulse SDK include directory:
#   -DPULSE_SDK_INCLUDE=C:/path/to/sdk/native/include
# or set the PULSE_SDK_INCLUDE environment variable.
set(PULSE_SDK_INCLUDE "" CACHE PATH "Public Pulse SDK include directory")
if(NOT PULSE_SDK_INCLUDE)
    if(DEFINED ENV{PULSE_SDK_INCLUDE})
        set(PULSE_SDK_INCLUDE "$ENV{PULSE_SDK_INCLUDE}")
    elseif(EXISTS "${CMAKE_CURRENT_LIST_DIR}/sdk/native/include")
        set(PULSE_SDK_INCLUDE "${CMAKE_CURRENT_LIST_DIR}/sdk/native/include")
    else()
        message(FATAL_ERROR "Set -DPULSE_SDK_INCLUDE=<Pulse SDK>/sdk/native/include")
    endif()
endif()
if(NOT EXISTS "${PULSE_SDK_INCLUDE}/pulse/abi.h")
    message(FATAL_ERROR "pulse/abi.h not found under ${PULSE_SDK_INCLUDE}")
endif()

add_library(com_pulse_pathformats SHARED plugin.cpp)
target_include_directories(com_pulse_pathformats PRIVATE "${PULSE_SDK_INCLUDE}")
target_compile_features(com_pulse_pathformats PRIVATE cxx_std_20)
if(MSVC)
    target_compile_options(com_pulse_pathformats PRIVATE /W4 /permissive- /utf-8 /EHsc)
    set_target_properties(com_pulse_pathformats PROPERTIES MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()
