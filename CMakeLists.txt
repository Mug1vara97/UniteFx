cmake_minimum_required(VERSION 3.20)
project(UniteFx LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_library(UniteFx SHARED
    src/dllmain.cpp
    src/ClassFactory.cpp
    src/Logger.cpp
    src/MemMapping.cpp
    src/Config.cpp
    src/ApoBase.cpp
    src/UniteFx.cpp
    src/UniteFxAggregate.cpp
    UniteFx.def
)

target_include_directories(UniteFx PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_compile_definitions(UniteFx PRIVATE
    UNICODE
    _UNICODE
    WIN32_LEAN_AND_MEAN
    NOMINMAX
)

target_link_libraries(UniteFx PRIVATE
    ole32
    oleaut32
    advapi32
    shell32
)

# Version resource
if(MSVC)
    target_sources(UniteFx PRIVATE version.rc)
    target_compile_options(UniteFx PRIVATE /W3 /EHsc /permissive-)
endif()

set_target_properties(UniteFx PROPERTIES
    OUTPUT_NAME "UniteFx"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_executable(InjectTest tools/InjectTest.cpp)
target_compile_definitions(InjectTest PRIVATE UNICODE _UNICODE)
if(MSVC)
    target_compile_options(InjectTest PRIVATE /W3 /EHsc)
endif()
set_target_properties(InjectTest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)
