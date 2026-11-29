# No source or target from this directory is linked by the production application.
add_library(SclEditPrototypeCore STATIC
    ${PROJECT_SOURCE_DIR}/src/iec61850/scl/SclSourcePatch.cpp
    ${PROJECT_SOURCE_DIR}/src/iec61850/scl/SclSourcePatch.hpp
    ${PROJECT_SOURCE_DIR}/src/core/SclUnitEdit.cpp
    ${PROJECT_SOURCE_DIR}/src/core/SclEditSession.cpp
    ${PROJECT_SOURCE_DIR}/src/core/SclEditSession.hpp
    ${PROJECT_SOURCE_DIR}/src/core/SclEditExport.cpp)
target_link_libraries(SclEditPrototypeCore PUBLIC SclApplication Qt${QT_VERSION_MAJOR}::Concurrent)
add_executable(SclUnitEditPrototype SclUnitEditPrototype.cpp)
target_link_libraries(SclUnitEditPrototype PRIVATE SclEditPrototypeCore)
target_compile_definitions(SclUnitEditPrototype PRIVATE SCL_FIXTURE_DIR="${PROJECT_SOURCE_DIR}/tests/fixtures/scl")
set_target_properties(SclUnitEditPrototype PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
if(WIN32)
    add_dependencies(SclUnitEditPrototype DeployRuntime)
endif()
if(BUILD_TESTING)
    add_executable(SclUnitEditPrototypeTest ../../integration/SclUnitEditPrototypeTest.cpp)
    target_link_libraries(SclUnitEditPrototypeTest PRIVATE SclEditPrototypeCore Qt${QT_VERSION_MAJOR}::Test)
    target_compile_definitions(SclUnitEditPrototypeTest PRIVATE SCL_FIXTURE_DIR="${PROJECT_SOURCE_DIR}/tests/fixtures/scl")
    set_target_properties(SclUnitEditPrototypeTest PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
    if(WIN32)
        add_dependencies(SclUnitEditPrototypeTest DeployRuntime)
    endif()
    add_test(NAME SclUnitEditPrototypeTest COMMAND SclUnitEditPrototypeTest -o -,txt)
    set_tests_properties(SclUnitEditPrototypeTest PROPERTIES TIMEOUT 60)
endif()
