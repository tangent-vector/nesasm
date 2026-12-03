# CMakeLists.txt
#
# Top-level build configuration file for the project.
#

cmake_minimum_required(VERSION 3.10)
project(nesasm LANGUAGES CXX)

file(GLOB SOURCES CONFIGURE_DEPENDS "source/*.cpp")
file(GLOB HEADERS CONFIGURE_DEPENDS "source/*.h")
add_executable(nesasm)
target_compile_features(nesasm PRIVATE cxx_std_17)
set_target_properties(nesasm PROPERTIES LINKER_LANGUAGE CXX)
target_sources(nesasm PRIVATE ${SOURCES})
target_sources(nesasm PRIVATE ${HEADERS})
