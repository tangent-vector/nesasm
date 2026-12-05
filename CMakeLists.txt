# CMakeLists.txt
#
# Top-level build configuration file for the project.
#

cmake_minimum_required(VERSION 3.10)
project(nesasm LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED True)

file(GLOB SOURCES CONFIGURE_DEPENDS "source/*.cpp")
file(GLOB HEADERS CONFIGURE_DEPENDS "source/*.h")
add_executable(nesasm)
set_target_properties(nesasm PROPERTIES LINKER_LANGUAGE CXX)
target_sources(nesasm PRIVATE ${SOURCES})
target_sources(nesasm PRIVATE ${HEADERS})

include(CTest)
if(BUILD_TESTING)
    add_test(NAME nesasm-rom-smoke
        COMMAND "${CMAKE_COMMAND}"
            "-DNESASM_EXECUTABLE=$<TARGET_FILE:nesasm>"
            "-DROM_SMOKE_DIRECTORY=${CMAKE_CURRENT_BINARY_DIR}/Testing/nesasm-rom-smoke/$<CONFIG>"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/rom-smoke.cmake"
    )
endif()
