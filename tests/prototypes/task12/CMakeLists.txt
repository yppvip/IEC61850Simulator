cmake_minimum_required(VERSION 3.21)
project(Task12TechnologyProbe LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_AUTOMOC ON)
find_package(Qt6 REQUIRED COMPONENTS Widgets Test)
get_filename_component(RepositoryRoot "${CMAKE_CURRENT_SOURCE_DIR}/../../.." ABSOLUTE)
# Import the already-built, fixed ADS version; never rebuild a frozen baseline.
set(TASK12_BASELINE "${RepositoryRoot}/build/task12-t120" CACHE PATH "T12.0 build containing ADS headers/runtime")
add_library(Task12Ads SHARED IMPORTED)
set_target_properties(Task12Ads PROPERTIES
    IMPORTED_IMPLIB "${TASK12_BASELINE}/x64/lib/libqtadvanceddocking-qt6d.dll.a"
    IMPORTED_LOCATION "${TASK12_BASELINE}/bin/libqtadvanceddocking-qt6d.dll"
    INTERFACE_INCLUDE_DIRECTORIES "${RepositoryRoot}/third_party/Qt-Advanced-Docking-System-5.0.0/src"
    INTERFACE_COMPILE_DEFINITIONS ADS_SHARED_IMPORT)
add_executable(UiTechnologyProbe UiTechnologyProbe.cpp
    "${RepositoryRoot}/src/gui/SclTableInteraction.cpp")
target_include_directories(UiTechnologyProbe PRIVATE "${RepositoryRoot}/src/gui")
target_compile_definitions(UiTechnologyProbe PRIVATE TASK12_ROOT="${RepositoryRoot}")
target_link_libraries(UiTechnologyProbe PRIVATE Qt6::Widgets Qt6::Test Task12Ads)
set_target_properties(UiTechnologyProbe PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
