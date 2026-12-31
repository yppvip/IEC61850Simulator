cmake_minimum_required(VERSION 3.21)

project(IEC61850Simulator VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_AUTOMOC ON)

if(MSVC)
    add_compile_options(/utf-8)
endif()

find_package(QT NAMES Qt6 Qt5 REQUIRED COMPONENTS Concurrent Core Gui Network Test Widgets)
find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Concurrent Core Gui Network Sql Test Widgets)
find_package(Python3 3.8 REQUIRED COMPONENTS Interpreter)

add_library(UiPreferencesCore STATIC src/core/AppSettings.cpp src/core/AppSettings.hpp
    src/core/UiTaskJournal.cpp src/core/UiTaskJournal.hpp src/core/UiDiagnostics.cpp src/core/UiDiagnostics.hpp
    src/core/UiText.cpp src/core/UiText.hpp)
target_include_directories(UiPreferencesCore PUBLIC src/core)
target_link_libraries(UiPreferencesCore PUBLIC Qt${QT_VERSION_MAJOR}::Core)

add_library(ConnectionProfilesCore STATIC src/core/ConnectionProfileStore.cpp src/core/ConnectionProfileStore.hpp)
target_include_directories(ConnectionProfilesCore PUBLIC src/core)
target_link_libraries(ConnectionProfilesCore PUBLIC Qt${QT_VERSION_MAJOR}::Core UiPreferencesCore)
add_library(MonitoringCore STATIC src/core/MonitoringService.cpp src/core/MonitoringService.hpp src/core/MonitoringQuery.cpp src/core/MonitoringQuery.hpp)
target_include_directories(MonitoringCore PUBLIC src/core)
target_link_libraries(MonitoringCore PUBLIC ConnectionProfilesCore Qt${QT_VERSION_MAJOR}::Concurrent)

add_library(ModelReadCore STATIC
    src/core/modelread/ModelReadConnectionService.cpp src/core/modelread/ModelReadConnectionService.hpp
    src/core/modelread/ModelReadOnlineResult.cpp src/core/modelread/ModelReadOnlineResult.hpp
    src/core/modelread/ModelReadSettings.cpp src/core/modelread/ModelReadSettings.hpp
    src/core/modelread/ModelReadDiscovery.cpp src/core/modelread/ModelReadDiscovery.hpp)
target_include_directories(ModelReadCore PUBLIC src/core)
target_link_libraries(ModelReadCore PUBLIC Qt${QT_VERSION_MAJOR}::Core)
include(cmake/ModelReadMms.cmake)
if(IEC61850_ENABLE_MODEL_READ_ONLINE OR IEC61850_ENABLE_IED_SIM_MMS)
    AddModelReadMms()
endif()
if(IEC61850_ENABLE_MODEL_READ_ONLINE)
    target_sources(ModelReadCore PRIVATE src/iec61850/mms/MmsAssociation.cpp src/iec61850/mms/MmsModelReader.cpp)
    target_compile_definitions(ModelReadCore PRIVATE IEC61850_ENABLE_MODEL_READ_ONLINE=1)
    target_link_libraries(ModelReadCore PRIVATE ModelReadMmsDependency iphlpapi
        Qt${QT_VERSION_MAJOR}::Network Qt${QT_VERSION_MAJOR}::Concurrent)
endif()

add_library(SimulationCore STATIC src/core/TypedValue.cpp src/core/TypedValue.hpp src/core/SimulationService.cpp src/core/SimulationService.hpp)
target_include_directories(SimulationCore PUBLIC src/core)
target_link_libraries(SimulationCore PUBLIC Qt${QT_VERSION_MAJOR}::Core UiPreferencesCore)
add_library(ObservationCore STATIC src/core/ObservationService.cpp src/core/ObservationService.hpp)
target_include_directories(ObservationCore PUBLIC src/core)
target_link_libraries(ObservationCore PUBLIC SimulationCore MonitoringCore)

# Scope upstream's generic options to this dependency; ADS remains a DLL.
function(AddHiredis)
    set(CMAKE_POLICY_DEFAULT_CMP0077 NEW)
    set(BUILD_SHARED_LIBS OFF)
    set(DISABLE_TESTS ON)
    set(ENABLE_EXAMPLES OFF)
    set(ENABLE_SSL OFF)
    set(ENABLE_NUGET OFF)
    set(CMAKE_AUTOMOC OFF)
    add_subdirectory(third_party/hiredis-1.3.0)
endfunction()
AddHiredis()

add_library(SclAnalysis STATIC
    src/iec61850/scl/SclDocument.hpp
    src/iec61850/scl/SclReader.cpp
    src/iec61850/scl/SclReader.hpp
    src/iec61850/scl/SclReferenceResolver.cpp
    src/iec61850/scl/SclReferenceResolver.hpp
    src/iec61850/scl/SclMmsProjection.cpp
    src/iec61850/scl/SclMmsProjection.hpp
    src/iec61850/scl/SclSignalCatalog.cpp
    src/iec61850/scl/SclSignalCatalog.hpp
    src/iec61850/scl/SclSourceIndex.cpp
    src/iec61850/scl/SclSourceIndex.hpp
    src/iec61850/scl/SclUnitRules.cpp src/iec61850/scl/SclUnitRules.hpp
    src/iec61850/scl/SclTaskControl.hpp)
target_include_directories(SclAnalysis PUBLIC src/iec61850/scl)
target_link_libraries(SclAnalysis PUBLIC Qt${QT_VERSION_MAJOR}::Core)

add_library(SclApplication STATIC src/core/SclAnalysisService.cpp src/core/SclAnalysisService.hpp
    src/core/SclUnitEvidence.cpp src/core/SclUnitEvidence.hpp
    src/core/SclUnitPresentation.cpp src/core/SclUnitPresentation.hpp
    src/core/SclUnitQuerySession.cpp src/core/SclUnitQuerySession.hpp
    src/core/SclHierarchyQuery.cpp src/core/SclHierarchyQuery.hpp
    src/core/SclMmsQuery.cpp src/core/SclMmsQuery.hpp
    src/core/SclMmsPresentation.cpp
    src/core/SclObjectEvidence.cpp src/core/SclObjectEvidence.hpp
    src/core/SclObjectStructure.cpp src/core/SclObjectStructure.hpp
    src/core/SclReferenceValues.cpp src/core/SclReferenceValues.hpp
    src/core/SclReferenceTrace.cpp src/core/SclReferenceTrace.hpp
    src/core/SclConnections.cpp src/core/SclConnections.hpp
    src/core/SclVirtualCircuitQuery.cpp src/core/SclVirtualCircuitQuery.hpp
    src/core/SclVirtualCircuitPresentation.cpp src/core/SclVirtualCircuitPresentation.hpp
    src/core/SclRelationGraph.cpp src/core/SclRelationGraph.hpp
    src/core/SclTaskIndex.cpp src/core/SclTaskIndex.hpp src/core/SclTaskQuery.cpp src/core/SclTaskDetails.cpp
    src/core/SclDescriptionResolver.cpp src/core/SclDescriptionResolver.hpp
    src/core/SclBrowseIndex.cpp src/core/SclBrowseIndex.hpp
    src/core/SclSearch.cpp src/core/SclSearch.hpp
    src/core/SclIssueExport.cpp src/core/SclIssueExport.hpp
    src/core/SclTopology.cpp src/core/SclTopology.hpp src/core/SclTopologyResources.qrc)
set_target_properties(SclApplication PROPERTIES AUTORCC ON)
target_include_directories(SclApplication PUBLIC src/core)
target_link_libraries(SclApplication PUBLIC SclAnalysis UiPreferencesCore PRIVATE Qt${QT_VERSION_MAJOR}::Concurrent)
add_library(IedSimCore STATIC
    src/core/iedsim/IedSimModel.cpp src/core/iedsim/IedSimModel.hpp
    src/core/iedsim/IedSimRuntime.cpp src/core/iedsim/IedSimRuntime.hpp
    src/core/iedsim/IedSimGoose.cpp src/core/iedsim/IedSimGoose.hpp
    src/core/iedsim/IedSimSv.cpp src/core/iedsim/IedSimSv.hpp src/core/iedsim/IedSimSvWaveform.hpp
    src/iec61850/sv/SvFrame.cpp src/iec61850/sv/SvFrame.hpp
    src/iec61850/goose/GooseFrame.cpp src/iec61850/goose/GooseFrame.hpp
    src/core/iedsim/IedSimScenario.cpp src/core/iedsim/IedSimScenario.hpp)
target_link_libraries(IedSimCore PUBLIC SclApplication PRIVATE SimulationCore)
add_library(IedSimMmsCore STATIC src/core/iedsim/IedSimMmsService.cpp src/core/iedsim/IedSimMmsService.hpp
    src/iec61850/mms/MmsServerAdapter.cpp src/iec61850/mms/MmsServerAdapter.hpp)
target_link_libraries(IedSimMmsCore PUBLIC IedSimCore)
target_sources(IedSimMmsCore PRIVATE src/core/iedsim/IedSimWorkbenchSession.cpp src/core/iedsim/IedSimWorkbenchSession.hpp)
target_link_libraries(IedSimMmsCore PRIVATE Qt${QT_VERSION_MAJOR}::Concurrent UiPreferencesCore)
if(IEC61850_ENABLE_IED_SIM_MMS)
    target_compile_definitions(IedSimMmsCore PRIVATE IEC61850_ENABLE_IED_SIM_MMS=1)
    target_link_libraries(IedSimMmsCore PRIVATE ModelReadMmsDependency iphlpapi ws2_32)
endif()

add_library(ModelReadScl STATIC src/core/modelread/ModelReadSclComparison.cpp
    src/core/modelread/ModelReadSclComparison.hpp
    src/core/modelread/ModelReadSclEvidence.cpp src/core/modelread/ModelReadSclEvidence.hpp
    src/core/modelread/ModelReadSettingFields.cpp src/core/modelread/ModelReadSettingFields.hpp
    src/core/modelread/ModelReadExport.cpp src/core/modelread/ModelReadExport.hpp
    src/core/modelread/ModelReadSettingsScl.cpp src/core/modelread/ModelReadSettingsScl.hpp
    src/core/modelread/terminology/ModelReadTerminology.cpp src/core/modelread/terminology/ModelReadTerminology.hpp)
target_link_libraries(ModelReadScl PUBLIC ModelReadCore SclApplication PRIVATE Qt${QT_VERSION_MAJOR}::Network Qt${QT_VERSION_MAJOR}::Sql)
set(ModelReadTerminologySource "${CMAKE_CURRENT_SOURCE_DIR}/res/modelread/terminology/Gbt32890-2016.json")
set(ModelReadTerminologyDatabase "${CMAKE_CURRENT_BINARY_DIR}/bin/modelread/Terminology.sqlite")
set(ModelReadTerminologyGenerator "${CMAKE_CURRENT_SOURCE_DIR}/scripts/BuildModelReadTerminology.py")
add_custom_command(OUTPUT "${ModelReadTerminologyDatabase}"
    COMMAND Python3::Interpreter "${ModelReadTerminologyGenerator}" "${ModelReadTerminologySource}" "${ModelReadTerminologyDatabase}"
    DEPENDS "${ModelReadTerminologySource}" "${ModelReadTerminologyGenerator}"
    VERBATIM)
add_custom_target(ModelReadTerminologyData DEPENDS "${ModelReadTerminologyDatabase}")
add_dependencies(ModelReadScl ModelReadTerminologyData)

option(IEC61850_ENABLE_SCL_UNIT_EXPORT "Enable reviewed T11.4 unit export contracts (no general permission override)" OFF)
add_library(SclEditCore STATIC
    src/iec61850/scl/SclSourcePatch.cpp src/iec61850/scl/SclSourcePatch.hpp
    src/core/SclUnitEdit.cpp src/core/SclEditSession.cpp src/core/SclEditSession.hpp src/core/SclEditExport.cpp)
target_link_libraries(SclEditCore PUBLIC SclApplication Qt${QT_VERSION_MAJOR}::Concurrent)
if(IEC61850_ENABLE_SCL_UNIT_EXPORT)
    target_compile_definitions(SclEditCore PUBLIC IEC61850_ENABLE_SCL_UNIT_EXPORT=1)
endif()

add_library(RedisClient STATIC src/core/RedisClient.cpp src/core/RedisClient.hpp)
target_include_directories(RedisClient PUBLIC src/core)
target_link_libraries(RedisClient PUBLIC Qt${QT_VERSION_MAJOR}::Core
    PRIVATE Qt${QT_VERSION_MAJOR}::Concurrent hiredis::hiredis)

# Keep ADS version discovery independent of the vendored source directory's Git state.
set(ADS_VERSION "5.0.0" CACHE STRING "Qt Advanced Docking System version" FORCE)
set(BUILD_STATIC OFF CACHE BOOL "Build QtADS as a static library" FORCE)
set(BUILD_EXAMPLES OFF CACHE BOOL "Build QtADS examples" FORCE)
add_subdirectory(third_party/Qt-Advanced-Docking-System-5.0.0)

add_library(UiFoundation STATIC
    src/gui/UiCommandRegistry.cpp src/gui/UiCommandRegistry.hpp
    src/gui/UiLiveTranslations.cpp src/gui/UiLiveTranslations.hpp
    src/gui/SettingsView.cpp src/gui/SettingsView.hpp
    src/gui/ThemeTokens.cpp src/gui/ThemeTokens.hpp
    src/gui/ThemeManager.cpp src/gui/ThemeManager.hpp
    src/gui/UiIcons.cpp src/gui/UiIcons.hpp
    src/gui/UiComponents.cpp src/gui/UiComponents.hpp
    src/gui/UiLayoutStore.cpp src/gui/UiLayoutStore.hpp
    src/gui/ResponsiveDockController.cpp src/gui/ResponsiveDockController.hpp
    src/gui/WorkbenchModule.cpp src/gui/WorkbenchModule.hpp
    res/Ui.qrc)
set_target_properties(UiFoundation PROPERTIES AUTORCC ON)
target_include_directories(UiFoundation PUBLIC src/core src/gui)
target_link_libraries(UiFoundation PUBLIC UiPreferencesCore Qt${QT_VERSION_MAJOR}::Widgets ads::qtadvanceddocking-qt${QT_VERSION_MAJOR})

set(AppTarget IEC61850Simulator)
set(MonitoringGuiSources src/gui/MonitoringView.cpp src/gui/MonitoringView.hpp)
set(ObservationGuiSources src/gui/ObservationView.cpp src/gui/ObservationView.hpp src/core/SclObservationCatalogue.cpp src/core/SclObservationCatalogue.hpp)
set(SimulationGuiSources src/gui/SimulationView.cpp src/gui/SimulationView.hpp src/gui/TypedValueEditor.cpp src/gui/TypedValueEditor.hpp
    src/gui/iedsim/IedSimWorkbench.cpp src/gui/iedsim/IedSimWorkbench.hpp
    src/core/SclSimulationSeed.cpp src/core/SclSimulationSeed.hpp)
set(SclMmsGuiSources src/gui/SclMmsView.cpp src/gui/SclMmsView.hpp src/gui/SclMmsNavigation.cpp
    src/gui/SclUnitButton.cpp src/gui/SclUnitButton.hpp
    src/gui/SclMmsEvidence.cpp
    src/gui/SclReferenceMenu.cpp src/gui/SclReferenceMenu.hpp)
add_executable(${AppTarget}
    ${ObservationGuiSources}
    ${MonitoringGuiSources}
    ${SimulationGuiSources}
    src/gui/UiComponentGallery.cpp src/gui/UiComponentGallery.hpp
    src/gui/SclUnitEditView.cpp src/gui/SclUnitEditView.hpp
    ${SclMmsGuiSources}
    app/ui/Main.cpp
    res/Application.qrc
    src/core/RedisAvailabilityChecker.cpp
    src/core/RedisAvailabilityChecker.hpp
    src/core/ApplicationLogger.cpp
    src/core/ApplicationLogger.hpp
    src/core/RedisConfiguration.cpp
    src/core/RedisConfiguration.hpp
    src/gui/MainWindow.cpp src/gui/MainWindowShell.cpp src/gui/UtilityViews.cpp src/gui/CommandPalette.cpp
    src/gui/MainWindow.hpp
    src/gui/ModelReadView.cpp src/gui/ModelReadView.hpp
    src/gui/modelread/ModelReadResultView.cpp src/gui/modelread/ModelReadResultView.hpp
    src/gui/modelread/ModelReadSettingsView.cpp src/gui/modelread/ModelReadSettingsView.hpp
    src/gui/modelread/ModelReadP3Views.cpp src/gui/modelread/ModelReadP3Views.hpp
    src/gui/SclWorkspaceNavigation.cpp src/gui/SclWorkspace.cpp
    src/gui/SclWorkspace.hpp
    src/gui/SclWorkspaceInspector.cpp src/gui/SclInspector.cpp src/gui/SclInspector.hpp
    src/gui/SclSheetHeader.cpp src/gui/SclSheetHeader.hpp
    src/gui/SclReferenceTraceView.cpp src/gui/SclReferenceTraceView.hpp
    src/gui/SclOfflineCheckView.cpp src/gui/SclOfflineCheckView.hpp
    src/gui/SclDataSetView.cpp src/gui/SclDataSetView.hpp
    src/gui/SclTaskPages.cpp src/gui/SclTaskPages.hpp
    src/gui/SclVirtualCircuitView.cpp src/gui/SclVirtualCircuitView.hpp
    src/gui/SclTableInteraction.cpp src/gui/SclTableInteraction.hpp
    src/gui/SclTaskBrowser.cpp src/gui/SclTaskBrowser.hpp
    src/gui/SclConnectionView.cpp src/gui/SclConnectionView.hpp
    src/gui/SclSourcePreview.cpp
    src/gui/SclSourcePreview.hpp
    src/gui/SclWorkspaceTopology.cpp src/gui/SclWorkspaceEvidence.cpp
    src/gui/SclSearchSession.cpp
    src/gui/SclSearchSession.hpp
    src/gui/SclWorkspaceSearch.cpp
)

set_target_properties(${AppTarget} PROPERTIES AUTORCC ON)
if(WIN32)
    enable_language(RC)
    target_sources(${AppTarget} PRIVATE res/Application.rc)
endif()

target_include_directories(${AppTarget}
    PRIVATE
        src/core
        src/gui
)

target_link_libraries(${AppTarget}
    PRIVATE
        Qt${QT_VERSION_MAJOR}::Core
        Qt${QT_VERSION_MAJOR}::Gui
        Qt${QT_VERSION_MAJOR}::Network
        Qt${QT_VERSION_MAJOR}::Widgets
        Qt${QT_VERSION_MAJOR}::Concurrent
        RedisClient
        ModelReadScl
        SimulationCore
        IedSimMmsCore
        MonitoringCore
        ObservationCore
        UiFoundation
        SclEditCore
        ads::qtadvanceddocking-qt${QT_VERSION_MAJOR}
)

set_target_properties(${AppTarget} PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_custom_command(TARGET ${AppTarget} POST_BUILD
    COMMAND ${CMAKE_COMMAND}
        -DSourcePath="${CMAKE_CURRENT_SOURCE_DIR}/config/Redis.json"
        -DDestinationPath="$<TARGET_FILE_DIR:${AppTarget}>/config/Redis.json"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/CopyDefaultRuntimeConfig.cmake"
    COMMENT "Creating the default Redis configuration when it is missing"
)

# ADS builds its DLL in its own output directory. Deploy all runtime DLLs known
# to CMake alongside the executable; do not use tools/QtADS as a runtime path.
if(WIN32)
    add_custom_command(TARGET ${AppTarget} POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            $<TARGET_RUNTIME_DLLS:${AppTarget}>
            $<TARGET_FILE_DIR:${AppTarget}>
        COMMAND_EXPAND_LISTS
        COMMENT "Deploying runtime DLLs next to ${AppTarget}"
    )

    # TARGET_RUNTIME_DLLS does not include Qt plugins or third-party DLLs
    # imported by prebuilt Qt/MinGW binaries. Use the selected Qt installation
    # and compiler, never another toolchain found on PATH.
    get_target_property(QtCoreLocation Qt${QT_VERSION_MAJOR}::Core IMPORTED_LOCATION_RELEASE)
    if(NOT QtCoreLocation)
        get_target_property(QtCoreLocation Qt${QT_VERSION_MAJOR}::Core IMPORTED_LOCATION)
    endif()
    get_filename_component(QtRuntimeDirectory "${QtCoreLocation}" DIRECTORY)
    get_filename_component(CompilerRuntimeDirectory "${CMAKE_CXX_COMPILER}" DIRECTORY)
    find_program(QtDeployTool NAMES windeployqt6.exe windeployqt.exe
        HINTS "${QtRuntimeDirectory}" NO_DEFAULT_PATH REQUIRED)
    add_custom_target(DeployRuntime ALL
        COMMAND "${CMAKE_COMMAND}"
            "-DApplicationPath=$<TARGET_FILE:${AppTarget}>"
            "-DQtDeployTool=${QtDeployTool}"
            "-DQtRuntimeDirectory=${QtRuntimeDirectory}"
            "-DCompilerRuntimeDirectory=${CompilerRuntimeDirectory}"
            "-DCMAKE_OBJDUMP=${CMAKE_OBJDUMP}"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/DeployWindowsRuntime.cmake"
        DEPENDS ${AppTarget}
        COMMENT "Deploying Qt plugins and transitive Windows runtime dependencies"
        VERBATIM)
endif()

include(GNUInstallDirs)
install(TARGETS ${AppTarget}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)

install(FILES $<TARGET_FILE:qtadvanceddocking-qt${QT_VERSION_MAJOR}>
    DESTINATION ${CMAKE_INSTALL_BINDIR}
    OPTIONAL
)
install(FILES config/Redis.json DESTINATION ${CMAKE_INSTALL_BINDIR}/config)
install(FILES "${ModelReadTerminologyDatabase}" DESTINATION ${CMAKE_INSTALL_BINDIR}/modelread)
install(FILES third_party/hiredis-1.3.0/COPYING DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/hiredis)

option(IEC61850_BUILD_MMS_PROTOTYPE "Build the synthetic T6.1 MMS interaction prototype" OFF)
option(IEC61850_BUILD_SCL_EDIT_PROTOTYPE "Build the isolated T11.3 SCL unit edit prototype" OFF)
include(CTest)
if(BUILD_TESTING)
    add_executable(IedSimSvTest tests/unit/IedSimSvTest.cpp)
    target_link_libraries(IedSimSvTest PRIVATE IedSimMmsCore Qt${QT_VERSION_MAJOR}::Test)
    target_compile_definitions(IedSimSvTest PRIVATE IED_SIM_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/iedsim")
    set_target_properties(IedSimSvTest PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
    add_test(NAME IedSimSvTest COMMAND IedSimSvTest -o -,txt)
    set_tests_properties(IedSimSvTest PROPERTIES TIMEOUT 120)
    add_executable(IedSimMmsServiceTest tests/unit/IedSimMmsServiceTest.cpp)
    target_link_libraries(IedSimMmsServiceTest PRIVATE IedSimMmsCore Qt${QT_VERSION_MAJOR}::Test Qt${QT_VERSION_MAJOR}::Network)
    target_compile_definitions(IedSimMmsServiceTest PRIVATE IED_SIM_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/iedsim")
    set_target_properties(IedSimMmsServiceTest PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
    add_test(NAME IedSimMmsServiceTest COMMAND IedSimMmsServiceTest -o -,txt)
    set_tests_properties(IedSimMmsServiceTest PROPERTIES TIMEOUT 30)
    if(IEC61850_ENABLE_IED_SIM_MMS)
        add_executable(IedSimPerformanceHost tests/prototypes/iedsim_t47/PerformanceHost.cpp)
        target_link_libraries(IedSimPerformanceHost PRIVATE IedSimMmsCore psapi)
        target_compile_definitions(IedSimPerformanceHost PRIVATE IED_SIM_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/iedsim")
        set_target_properties(IedSimPerformanceHost PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
        add_executable(IedSimMmsInteropHost tests/unit/IedSimMmsInteropHost.cpp)
        target_link_libraries(IedSimMmsInteropHost PRIVATE IedSimMmsCore)
        target_compile_definitions(IedSimMmsInteropHost PRIVATE IED_SIM_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/iedsim")
        set_target_properties(IedSimMmsInteropHost PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
    endif()
    add_executable(IedSimCoreTest tests/unit/IedSimCoreTest.cpp)
    target_link_libraries(IedSimCoreTest PRIVATE IedSimCore Qt${QT_VERSION_MAJOR}::Test)
    target_compile_definitions(IedSimCoreTest PRIVATE IED_SIM_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/iedsim")
    set_target_properties(IedSimCoreTest PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
    add_test(NAME IedSimCoreTest COMMAND IedSimCoreTest -o -,txt)
    set_tests_properties(IedSimCoreTest PROPERTIES TIMEOUT 60)
    add_executable(SclUnitEvidenceTest tests/unit/SclUnitEvidenceTest.cpp)
    target_link_libraries(SclUnitEvidenceTest PRIVATE SclApplication Qt${QT_VERSION_MAJOR}::Test)
    target_compile_definitions(SclUnitEvidenceTest PRIVATE SCL_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/scl")
    add_test(NAME SclUnitEvidenceTest COMMAND SclUnitEvidenceTest -o -,txt)
    set_tests_properties(SclUnitEvidenceTest PROPERTIES TIMEOUT 30)
    add_executable(SclReaderTest tests/unit/SclReaderTest.cpp)
    target_link_libraries(SclReaderTest PRIVATE SclAnalysis Qt${QT_VERSION_MAJOR}::Test)
    target_compile_definitions(SclReaderTest PRIVATE SCL_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/scl")
    add_test(NAME SclReaderTest COMMAND SclReaderTest)

    add_executable(SclReferenceResolverTest tests/unit/SclReferenceResolverTest.cpp)
    target_link_libraries(SclReferenceResolverTest PRIVATE SclAnalysis Qt${QT_VERSION_MAJOR}::Test)
    target_compile_definitions(SclReferenceResolverTest PRIVATE SCL_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/scl")
    add_test(NAME SclReferenceResolverTest COMMAND SclReferenceResolverTest)

    add_executable(SclMmsProjectionTest tests/unit/SclMmsProjectionTest.cpp)
    target_link_libraries(SclMmsProjectionTest PRIVATE SclAnalysis Qt${QT_VERSION_MAJOR}::Test)
    target_compile_definitions(SclMmsProjectionTest PRIVATE SCL_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/scl")
    add_test(NAME SclMmsProjectionTest COMMAND SclMmsProjectionTest)
    set_tests_properties(SclMmsProjectionTest PROPERTIES TIMEOUT 30)

    add_executable(SclMmsQueryTest tests/unit/SclMmsQueryTest.cpp)
    target_link_libraries(SclMmsQueryTest PRIVATE SclApplication Qt${QT_VERSION_MAJOR}::Concurrent Qt${QT_VERSION_MAJOR}::Test)
    target_compile_definitions(SclMmsQueryTest PRIVATE SCL_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/scl")
    add_test(NAME SclMmsQueryTest COMMAND SclMmsQueryTest)
    set_tests_properties(SclMmsQueryTest PROPERTIES TIMEOUT 30)

    add_executable(SclObjectEvidenceTest tests/unit/SclObjectEvidenceTest.cpp)
    target_link_libraries(SclObjectEvidenceTest PRIVATE SclApplication Qt${QT_VERSION_MAJOR}::Concurrent Qt${QT_VERSION_MAJOR}::Test)
    target_compile_definitions(SclObjectEvidenceTest PRIVATE SCL_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/scl")
    add_test(NAME SclObjectEvidenceTest COMMAND SclObjectEvidenceTest -o -,txt)
    set_tests_properties(SclObjectEvidenceTest PROPERTIES TIMEOUT 30)
    add_executable(SclOfflineCheckTest tests/unit/SclOfflineCheckTest.cpp)
    target_link_libraries(SclOfflineCheckTest PRIVATE SclApplication Qt${QT_VERSION_MAJOR}::Test)
    target_compile_definitions(SclOfflineCheckTest PRIVATE SCL_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/scl")
    add_test(NAME SclOfflineCheckTest COMMAND SclOfflineCheckTest -o -,txt)
    set_tests_properties(SclOfflineCheckTest PROPERTIES TIMEOUT 30)

    add_executable(SclHierarchyQueryTest tests/unit/SclHierarchyQueryTest.cpp)
    target_link_libraries(SclHierarchyQueryTest PRIVATE SclApplication Qt${QT_VERSION_MAJOR}::Test)
    target_compile_definitions(SclHierarchyQueryTest PRIVATE SCL_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/scl")
    add_test(NAME SclHierarchyQueryTest COMMAND SclHierarchyQueryTest)
    set_tests_properties(SclHierarchyQueryTest PROPERTIES TIMEOUT 30)

    add_executable(SclTaskIndexTest tests/unit/SclTaskIndexTest.cpp)
    target_link_libraries(SclTaskIndexTest PRIVATE SclApplication Qt${QT_VERSION_MAJOR}::Test)
    target_compile_definitions(SclTaskIndexTest PRIVATE SCL_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/scl")
    add_test(NAME SclTaskIndexTest COMMAND SclTaskIndexTest)
    add_executable(SclVirtualCircuitTest tests/unit/SclVirtualCircuitTest.cpp)
    target_link_libraries(SclVirtualCircuitTest PRIVATE SclApplication Qt${QT_VERSION_MAJOR}::Test)
    add_test(NAME SclVirtualCircuitTest COMMAND SclVirtualCircuitTest -o -,txt)
    set_tests_properties(SclVirtualCircuitTest PROPERTIES TIMEOUT 60)

    # Local performance/scale probe; CTest does not require an external SCD.
    add_executable(SclAnalysisProbe tests/integration/SclAnalysisProbe.cpp)
    target_link_libraries(SclAnalysisProbe PRIVATE SclAnalysis)
    if(WIN32)
        target_link_libraries(SclAnalysisProbe PRIVATE psapi)
    endif()

    add_executable(SclFixtureBaselineTest tests/unit/SclFixtureBaselineTest.cpp)
    add_executable(UiSettingsTest tests/unit/UiSettingsTest.cpp)
    target_link_libraries(UiSettingsTest PRIVATE UiPreferencesCore SimulationCore ModelReadCore Qt${QT_VERSION_MAJOR}::Test)
    set_target_properties(UiSettingsTest PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
    add_test(NAME UiSettingsTest COMMAND UiSettingsTest -o -,txt)
    set_tests_properties(UiSettingsTest PROPERTIES TIMEOUT 30)
    add_executable(ObservationServiceTest tests/unit/ObservationServiceTest.cpp src/core/SclObservationCatalogue.cpp src/core/SclObservationCatalogue.hpp)
    target_link_libraries(ObservationServiceTest PRIVATE ObservationCore SclApplication Qt${QT_VERSION_MAJOR}::Test)
    target_compile_definitions(ObservationServiceTest PRIVATE SCL_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/scl")
    set_target_properties(ObservationServiceTest PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
    add_test(NAME ObservationServiceTest COMMAND ObservationServiceTest -o -,txt)
    set_tests_properties(ObservationServiceTest PROPERTIES TIMEOUT 30)
    add_executable(MonitoringServiceTest tests/unit/MonitoringServiceTest.cpp)
    add_library(ModelReadDemoFixtures STATIC src/core/ModelReadService.cpp src/core/ModelReadService.hpp res/ModelRead.qrc)
    set_target_properties(ModelReadDemoFixtures PROPERTIES AUTORCC ON)
    target_include_directories(ModelReadDemoFixtures PUBLIC src/core)
    target_link_libraries(ModelReadDemoFixtures PUBLIC ConnectionProfilesCore Qt${QT_VERSION_MAJOR}::Core)
    target_link_libraries(MonitoringServiceTest PRIVATE MonitoringCore ModelReadDemoFixtures Qt${QT_VERSION_MAJOR}::Test)
    set_target_properties(MonitoringServiceTest PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
    add_test(NAME MonitoringServiceTest COMMAND MonitoringServiceTest -o -,txt)
    set_tests_properties(MonitoringServiceTest PROPERTIES TIMEOUT 30)
    add_executable(ModelReadServiceTest tests/unit/ModelReadServiceTest.cpp)
    add_executable(SimulationServiceTest tests/unit/SimulationServiceTest.cpp)
    target_link_libraries(SimulationServiceTest PRIVATE SimulationCore Qt${QT_VERSION_MAJOR}::Test)
    set_target_properties(SimulationServiceTest PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
    add_test(NAME SimulationServiceTest COMMAND SimulationServiceTest -o -,txt)
    set_tests_properties(SimulationServiceTest PROPERTIES TIMEOUT 30)
    target_link_libraries(ModelReadServiceTest PRIVATE ModelReadDemoFixtures SclAnalysis Qt${QT_VERSION_MAJOR}::Network Qt${QT_VERSION_MAJOR}::Test)
    set_target_properties(ModelReadServiceTest PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
    add_test(NAME ModelReadServiceTest COMMAND ModelReadServiceTest -o -,txt)
    add_executable(ModelReadSclTest tests/unit/ModelReadSclTest.cpp)
    target_link_libraries(ModelReadSclTest PRIVATE ModelReadScl Qt${QT_VERSION_MAJOR}::Test)
    set_target_properties(ModelReadSclTest PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
    add_test(NAME ModelReadSclTest COMMAND ModelReadSclTest -o -,txt)
    set_tests_properties(ModelReadServiceTest PROPERTIES TIMEOUT 30)
    if(IEC61850_ENABLE_MODEL_READ_ONLINE)
        add_executable(ModelReadConnectionTest tests/unit/ModelReadConnectionTest.cpp)
        target_link_libraries(ModelReadConnectionTest PRIVATE ModelReadCore ModelReadMmsDependency
            Qt${QT_VERSION_MAJOR}::Network Qt${QT_VERSION_MAJOR}::Test)
        set_target_properties(ModelReadConnectionTest PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
        add_test(NAME ModelReadConnectionTest COMMAND ModelReadConnectionTest -o -,txt)
        set_tests_properties(ModelReadConnectionTest PROPERTIES TIMEOUT 30)
    endif()
    target_link_libraries(SclFixtureBaselineTest PRIVATE Qt${QT_VERSION_MAJOR}::Core Qt${QT_VERSION_MAJOR}::Test)
    target_compile_definitions(SclFixtureBaselineTest PRIVATE SCL_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/scl")
    add_test(NAME SclFixtureBaselineTest COMMAND SclFixtureBaselineTest)

    if(TARGET Qt${QT_VERSION_MAJOR}::QOffscreenIntegrationPlugin)
        add_executable(UiFoundationTest tests/integration/UiFoundationTest.cpp
            src/gui/UiComponentGallery.cpp src/gui/UiComponentGallery.hpp
            src/gui/SclTableInteraction.cpp src/gui/SclTableInteraction.hpp)
        target_link_libraries(UiFoundationTest PRIVATE UiFoundation Qt${QT_VERSION_MAJOR}::Test)
        set_target_properties(UiFoundationTest PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
        add_test(NAME UiFoundationTest COMMAND UiFoundationTest -o -,txt)
        set_tests_properties(UiFoundationTest PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 45)
        add_executable(SclTaskPagesTest tests/integration/SclTaskPagesTest.cpp
            ${SclMmsGuiSources}
            src/gui/SclTableInteraction.cpp src/gui/SclTableInteraction.hpp
            src/gui/SclConnectionView.cpp src/gui/SclConnectionView.hpp
            src/gui/SclVirtualCircuitView.cpp src/gui/SclVirtualCircuitView.hpp
            src/gui/SclTaskPages.cpp src/gui/SclTaskPages.hpp)
        target_include_directories(SclTaskPagesTest PRIVATE src/gui)
        target_link_libraries(SclTaskPagesTest PRIVATE SclApplication Qt${QT_VERSION_MAJOR}::Concurrent
            Qt${QT_VERSION_MAJOR}::Widgets Qt${QT_VERSION_MAJOR}::Test)
        add_test(NAME SclTaskPagesTest COMMAND SclTaskPagesTest)
        set_tests_properties(SclTaskPagesTest PROPERTIES
            ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QPA_PLATFORM_PLUGIN_PATH=$<TARGET_FILE_DIR:${AppTarget}>/platforms"
            TIMEOUT 30)
        add_executable(MainWindowBaselineTest
            ${ObservationGuiSources}
            ${MonitoringGuiSources}
            ${SimulationGuiSources}
            src/gui/UiComponentGallery.cpp src/gui/UiComponentGallery.hpp
            src/gui/SclUnitEditView.cpp src/gui/SclUnitEditView.hpp
            ${SclMmsGuiSources}
            src/gui/SclTableInteraction.cpp src/gui/SclTableInteraction.hpp
            res/Application.qrc
            tests/integration/MainWindowBaselineTest.cpp
            src/gui/ModelReadView.cpp src/gui/ModelReadView.hpp
            src/gui/modelread/ModelReadResultView.cpp src/gui/modelread/ModelReadResultView.hpp
            src/gui/modelread/ModelReadSettingsView.cpp src/gui/modelread/ModelReadSettingsView.hpp
            src/gui/modelread/ModelReadP3Views.cpp src/gui/modelread/ModelReadP3Views.hpp
            src/gui/SclConnectionView.cpp src/gui/SclConnectionView.hpp
            src/gui/SclVirtualCircuitView.cpp src/gui/SclVirtualCircuitView.hpp
            src/gui/SclTaskPages.cpp src/gui/SclTaskPages.hpp
            src/gui/SclTaskBrowser.cpp src/gui/SclTaskBrowser.hpp
            src/gui/MainWindow.cpp src/gui/MainWindowShell.cpp src/gui/UtilityViews.cpp src/gui/CommandPalette.cpp src/gui/MainWindow.hpp src/gui/SclWorkspaceNavigation.cpp src/gui/SclWorkspace.cpp src/gui/SclWorkspace.hpp
            src/gui/SclWorkspaceInspector.cpp src/gui/SclInspector.cpp src/gui/SclInspector.hpp
            src/gui/SclSheetHeader.cpp src/gui/SclSheetHeader.hpp
            src/gui/SclDataSetView.cpp src/gui/SclDataSetView.hpp
            src/gui/SclSearchSession.cpp src/gui/SclSearchSession.hpp src/gui/SclWorkspaceSearch.cpp
            src/gui/SclSourcePreview.cpp src/gui/SclSourcePreview.hpp src/gui/SclWorkspaceTopology.cpp src/gui/SclWorkspaceEvidence.cpp)
        target_sources(MainWindowBaselineTest PRIVATE src/gui/SclReferenceTraceView.cpp src/gui/SclReferenceTraceView.hpp)
        target_sources(MainWindowBaselineTest PRIVATE src/gui/SclOfflineCheckView.cpp src/gui/SclOfflineCheckView.hpp)
        target_include_directories(MainWindowBaselineTest PRIVATE src/gui)
        target_link_libraries(MainWindowBaselineTest PRIVATE Qt${QT_VERSION_MAJOR}::Widgets Qt${QT_VERSION_MAJOR}::Network
            Qt${QT_VERSION_MAJOR}::Test Qt${QT_VERSION_MAJOR}::Concurrent SclEditCore UiFoundation ModelReadScl SimulationCore IedSimMmsCore MonitoringCore ObservationCore ads::qtadvanceddocking-qt${QT_VERSION_MAJOR})
        if(IEC61850_ENABLE_MODEL_READ_ONLINE)
            target_compile_definitions(MainWindowBaselineTest PRIVATE IEC61850_ENABLE_MODEL_READ_UI_TEST=1)
            target_link_libraries(MainWindowBaselineTest PRIVATE ModelReadMmsDependency)
        endif()
        set_target_properties(MainWindowBaselineTest PROPERTIES AUTORCC ON RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
        target_compile_definitions(MainWindowBaselineTest PRIVATE
            BASELINE_ARTIFACT_DIR="${CMAKE_BINARY_DIR}/p0-artifacts"
            SCL_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/scl"
            IED_SIM_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/iedsim")
        if(WIN32)
            target_link_libraries(MainWindowBaselineTest PRIVATE psapi)
            add_custom_command(TARGET MainWindowBaselineTest POST_BUILD
                COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_RUNTIME_DLLS:MainWindowBaselineTest>
                    $<TARGET_FILE_DIR:MainWindowBaselineTest>
                COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:MainWindowBaselineTest>/platforms"
                COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:Qt${QT_VERSION_MAJOR}::QOffscreenIntegrationPlugin>"
                    "$<TARGET_FILE_DIR:MainWindowBaselineTest>/platforms/"
                COMMAND_EXPAND_LISTS)
        endif()
        add_test(NAME MainWindowBaselineTest COMMAND MainWindowBaselineTest -o -,txt)
        # Keep all assertions and the original per-test timeout. Cross-process
        # layout checks have their own serial batch on slower migration hosts.
        set_tests_properties(MainWindowBaselineTest PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;IEC61850_UI_LAYOUT_SEPARATE=1" TIMEOUT 30)
        add_test(NAME SclLayoutWorkflow COMMAND MainWindowBaselineTest LayoutAcrossProcesses SclWorkspaceLayout ResetLayoutAndHelp -o -,txt)
        set_tests_properties(SclLayoutWorkflow PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 30)
        add_test(NAME Task12NavigationWorkflow COMMAND MainWindowBaselineTest NavigationRoutes NavigationLenses NavigationIdentity NavigationStructure -o -,txt)
        set_tests_properties(Task12NavigationWorkflow PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 30)
        add_test(NAME Task12InspectorWorkflow COMMAND MainWindowBaselineTest InspectorWorkflow InspectorUnitsAndSheets -o -,txt)
        add_test(NAME Task12ModelReadWorkflow COMMAND MainWindowBaselineTest ModelReadWorkflow -o -,txt)
        add_test(NAME Task12MonitoringWorkflow COMMAND MainWindowBaselineTest MonitoringWorkflow -o -,txt)
        add_test(NAME Task12ObservationWorkflow COMMAND MainWindowBaselineTest ObservationWorkflow -o -,txt)
        set_tests_properties(Task12ObservationWorkflow PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 30)
        set_tests_properties(Task12MonitoringWorkflow PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 30)
        add_test(NAME Task12SimulationWorkflow COMMAND MainWindowBaselineTest SimulationWorkflow -o -,txt)
        add_test(NAME Task4IedSimWorkflow COMMAND MainWindowBaselineTest IedSimWorkflow -o -,txt)
        set_tests_properties(Task4IedSimWorkflow PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 100)
        add_test(NAME Task4IedSimIntegratedWorkflow COMMAND MainWindowBaselineTest IedSimIntegratedWorkflow -o -,txt)
        set_tests_properties(Task4IedSimIntegratedWorkflow PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 60)
        add_test(NAME Task4IedSimScale COMMAND MainWindowBaselineTest IedSimScale -o -,txt)
        add_test(NAME Task4IedSimSvWorkflow COMMAND MainWindowBaselineTest IedSimSvWorkflow -o -,txt)
        set_tests_properties(Task4IedSimSvWorkflow PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 60)
        add_test(NAME Task4IedSimGooseWorkflow COMMAND MainWindowBaselineTest IedSimGooseWorkflow -o -,txt)
        set_tests_properties(Task4IedSimGooseWorkflow PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 60)
        add_test(NAME Task4IedSimExtendedWorkflow COMMAND MainWindowBaselineTest IedSimExtendedWorkflow -o -,txt)
        set_tests_properties(Task4IedSimExtendedWorkflow PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 60)
        set_tests_properties(Task4IedSimScale PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 100)
        set_tests_properties(Task12SimulationWorkflow PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 30)
        set_tests_properties(Task12ModelReadWorkflow PROPERTIES
            ENVIRONMENT "QT_QPA_PLATFORM=offscreen;IEC61850_UI_THEME=dark;IEC61850_UI_LANGUAGE=zh" TIMEOUT 30)
        set_tests_properties(Task12InspectorWorkflow PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 30)
        add_test(NAME Task12SettingsWorkflow COMMAND MainWindowBaselineTest SettingsWorkflow -o -,txt)
        add_test(NAME Task12UtilityWorkflow COMMAND MainWindowBaselineTest CommandWorkflow UtilityWorkflow -o -,txt)
        set_tests_properties(Task12SettingsWorkflow Task12UtilityWorkflow PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 30)
        add_test(NAME Task12ShellWorkflow COMMAND MainWindowBaselineTest ShellNavigation ShellIsolation ShellMigration ShellUserLayout -o -,txt)
        set_tests_properties(Task12ShellWorkflow PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 30)
        add_test(NAME SclObjectEvidenceWorkflow COMMAND MainWindowBaselineTest SclTask10EvidenceWorkflow -o -,txt)
        add_test(NAME SclAdvancedEvidenceWorkflow COMMAND MainWindowBaselineTest SclTask10AdvancedWorkflow -o -,txt)
        add_test(NAME SclOfflineCheckWorkflow COMMAND MainWindowBaselineTest SclTask10OfflineWorkflow -o -,txt)
        add_test(NAME SclUnitWorkflow COMMAND MainWindowBaselineTest SclTask11UnitWorkflow -o -,txt)
        add_test(NAME SclUnitEditWorkflow COMMAND MainWindowBaselineTest SclTask11EditWorkflow -o -,txt)
        set_tests_properties(SclUnitEditWorkflow PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 90)
        set_tests_properties(SclUnitWorkflow PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 90)
        set_tests_properties(SclOfflineCheckWorkflow PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 60)
        set_tests_properties(SclAdvancedEvidenceWorkflow PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 90)
        set_tests_properties(SclObjectEvidenceWorkflow PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 60)
        add_test(NAME SclMmsAttributeWorkflow COMMAND MainWindowBaselineTest SclTask8AttributeWorkflow)
        add_test(NAME SclVirtualCircuitWorkflow COMMAND MainWindowBaselineTest SclVirtualWorkflow -o -,txt)
        set_tests_properties(SclVirtualCircuitWorkflow PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 90)
        add_test(NAME SclVirtualQualityWorkflow COMMAND MainWindowBaselineTest SclVirtualQuality -o -,txt)
        set_tests_properties(SclVirtualQualityWorkflow PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 90)
        set_tests_properties(SclMmsAttributeWorkflow PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 30)
        add_test(NAME SclReferenceMenus COMMAND MainWindowBaselineTest SclTask8ReferenceMenus)
        set_tests_properties(SclReferenceMenus PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 30)
        add_test(NAME SclReferenceTraceWorkflow COMMAND MainWindowBaselineTest SclTask9TraceWorkflow)
        set_tests_properties(SclReferenceTraceWorkflow PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 45)
        add_test(NAME SclMmsStressTest COMMAND MainWindowBaselineTest SclMmsStress)
        set_tests_properties(SclMmsStressTest PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 90)
    endif()

    add_executable(RedisClientTest tests/unit/RedisClientTest.cpp)
    target_link_libraries(RedisClientTest PRIVATE RedisClient Qt${QT_VERSION_MAJOR}::Network Qt${QT_VERSION_MAJOR}::Test)
    add_test(NAME RedisClientTest COMMAND RedisClientTest)
    set_tests_properties(RedisClientTest PROPERTIES TIMEOUT 20)

    if(WIN32 AND TARGET Qt${QT_VERSION_MAJOR}::QOffscreenIntegrationPlugin)
        add_executable(RedisStartupTest tests/integration/RedisStartupTest.cpp)
        target_link_libraries(RedisStartupTest PRIVATE RedisClient Qt${QT_VERSION_MAJOR}::Network Qt${QT_VERSION_MAJOR}::Test)
        add_dependencies(RedisStartupTest ${AppTarget})
        add_custom_command(TARGET RedisStartupTest POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:${AppTarget}>/platforms"
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "$<TARGET_FILE:Qt${QT_VERSION_MAJOR}::QOffscreenIntegrationPlugin>"
                "$<TARGET_FILE_DIR:${AppTarget}>/platforms/"
        )
        add_test(NAME RedisStartupTest COMMAND RedisStartupTest
            "$<TARGET_FILE:${AppTarget}>" "${CMAKE_CURRENT_SOURCE_DIR}/tools/Redis/redis-server.exe")
        set_tests_properties(RedisStartupTest PROPERTIES TIMEOUT 40)
    endif()

    add_executable(RedisConfigurationTest
        tests/unit/RedisConfigurationTest.cpp
        src/core/RedisConfiguration.cpp
        src/core/RedisConfiguration.hpp
    )
    target_include_directories(RedisConfigurationTest PRIVATE src/core)
    target_link_libraries(RedisConfigurationTest PRIVATE Qt${QT_VERSION_MAJOR}::Core Qt${QT_VERSION_MAJOR}::Test)
    add_test(NAME RedisConfigurationTest COMMAND RedisConfigurationTest)
endif()

if(IEC61850_BUILD_MMS_PROTOTYPE)
    add_subdirectory(tests/prototypes)
endif()
if(IEC61850_BUILD_SCL_EDIT_PROTOTYPE)
    add_subdirectory(tests/prototypes/scl_edit)
endif()
