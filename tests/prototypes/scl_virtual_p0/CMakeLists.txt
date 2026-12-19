cmake_minimum_required(VERSION 3.21)
project(SclVirtualCircuitP0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
find_package(Qt6 REQUIRED COMPONENTS Core Concurrent)

get_filename_component(RepositoryRoot "${CMAKE_CURRENT_SOURCE_DIR}/../../.." ABSOLUTE)
set(TASK5_BASELINE "${RepositoryRoot}/build/windows-ucrt64-debug" CACHE PATH
    "Existing build to link against without rebuilding it")

foreach(Library SclAnalysis SclApplication UiPreferencesCore)
    add_library(${Library} STATIC IMPORTED)
    set_target_properties(${Library} PROPERTIES
        IMPORTED_LOCATION "${TASK5_BASELINE}/lib${Library}.a")
endforeach()

add_executable(SclVirtualCircuitP0 SclVirtualCircuitP0.cpp)
target_include_directories(SclVirtualCircuitP0 PRIVATE
    "${RepositoryRoot}/src/core" "${RepositoryRoot}/src/iec61850/scl")
target_link_libraries(SclVirtualCircuitP0 PRIVATE
    SclApplication SclAnalysis UiPreferencesCore Qt6::Core Qt6::Concurrent psapi)
