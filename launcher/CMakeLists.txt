cmake_minimum_required(VERSION 3.21)

# The version the About page, the update check and the release it came from agree on.
# .github/workflows/release.yml passes the tag's version (-DXSEMU_LAUNCHER_VERSION=0.1.0-pre.2), which
# may carry a pre-release suffix; project(VERSION) takes numbers only, so it keeps the release family
# and XSEMU_VERSION carries the whole string.
set(XSEMU_LAUNCHER_VERSION "0.1.0" CACHE STRING "Version reported by the launcher and compared with releases")
if(NOT XSEMU_LAUNCHER_VERSION MATCHES "^([0-9]+\\.[0-9]+\\.[0-9]+)(-[0-9A-Za-z]+([.-][0-9A-Za-z]+)*)?$")
    message(FATAL_ERROR "XSEMU_LAUNCHER_VERSION '${XSEMU_LAUNCHER_VERSION}' must be major.minor.patch with an optional pre-release suffix")
endif()
set(XSEMU_LAUNCHER_FAMILY "${CMAKE_MATCH_1}")
# Only a build made for a tag may offer to replace itself with a release: a build from source carries
# a version the releases do not know, so comparing it with the newest tag would both nag forever and
# install a downgrade. scripts/configure-launcher-release.ps1 turns this on for release builds.
option(XSEMU_LAUNCHER_RELEASED "Built for a tagged release, so launcher updates apply" OFF)

project(XSEmuReloaded VERSION ${XSEMU_LAUNCHER_FAMILY} DESCRIPTION "XSEmu Reloaded launcher" LANGUAGES C CXX)

# XSEmu Reloaded (2026-12-07): the GitHub repository ("owner/name") whose releases the launcher offers
# as its updates, and whose runners/catalog.json it reads. Empty: no launcher update check and no
# remote runner list, only the one built in (the runner pins can still be checked against larp's own
# releases). Set it once the project has its own repository.
# XSEmu Reloaded (2026-12-10): the defaults live in Repositorios.cmake, the one place to edit; a value given
# here (-D...) wins. One that starts with "OWNER/" is the placeholder and the launcher treats it as none.
include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/Repositorios.cmake")
set(XSEMU_UPDATE_REPOSITORY "" CACHE STRING "GitHub owner/name of XSEmu Reloaded's releases; empty: Repositorios.cmake")
set(XSEMU_MODMENU_REPOSITORY "" CACHE STRING "GitHub owner/name of the AlicuecanoV6 mod menu's releases; empty: Repositorios.cmake")
set(XSEMU_UPDATE_REPOSITORY_USED "${XSEMU_UPDATE_REPOSITORY}")
if(NOT XSEMU_UPDATE_REPOSITORY_USED)
    set(XSEMU_UPDATE_REPOSITORY_USED "${XSEMU_DEFAULT_UPDATE_REPOSITORY}")
endif()
set(XSEMU_MODMENU_REPOSITORY_USED "${XSEMU_MODMENU_REPOSITORY}")
if(NOT XSEMU_MODMENU_REPOSITORY_USED)
    set(XSEMU_MODMENU_REPOSITORY_USED "${XSEMU_DEFAULT_MODMENU_REPOSITORY}")
endif()
foreach(_repo IN ITEMS XSEMU_UPDATE_REPOSITORY_USED XSEMU_MODMENU_REPOSITORY_USED)
    if(${_repo} AND NOT ${_repo} MATCHES "^[A-Za-z0-9_.-]+/[A-Za-z0-9_.-]+$")
        message(FATAL_ERROR "${_repo} '${${_repo}}' must be owner/name")
    endif()
endforeach()
if(XSEMU_UPDATE_REPOSITORY_USED MATCHES "^OWNER/")
    set(XSEMU_UPDATE_REPOSITORY_USED "")
endif()
message(STATUS "Launcher releases: '${XSEMU_UPDATE_REPOSITORY_USED}'; mod menu releases: '${XSEMU_MODMENU_REPOSITORY_USED}'")
set(XSEMU_EXECUTABLE_NAME "XSEmuReloaded")

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

if(WIN32)
    set(_xsemu_dev_default OFF)
    set(_xsemu_fake_default OFF)
else()
    set(_xsemu_dev_default ON)
    set(_xsemu_fake_default ON)
endif()
option(XSEMU_LAUNCHER_TESTS "Build the launcher unit tests" ${_xsemu_fake_default})
option(XSEMU_FAKE_EMULATOR "Build fake-xsemu, a stand-in for XSEmu.exe that speaks the launcher protocol" ${_xsemu_fake_default})
option(XSEMU_DEV_TOOLS "Build the screenshot lever (--state/--grab) and the widget gallery" ${_xsemu_dev_default})
option(XSEMU_DEV_BUSY_MARKER "Allow the external busy-file lock in internal launcher builds" OFF)
option(XSEMU_DEPLOY_QT "Run windeployqt after building and installing (Windows)" ON)

find_package(Qt6 6.4 REQUIRED COMPONENTS Core Gui Widgets Network Svg)

function(xsemu_warnings target)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /permissive- /utf-8 /Zc:__cplusplus)
        target_compile_definitions(${target} PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN UNICODE _UNICODE)
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic -Wshadow=local -Wno-missing-field-initializers)
    endif()
endfunction()

add_library(xsemu_miniz STATIC third_party/miniz/miniz.c)
target_include_directories(xsemu_miniz PUBLIC third_party/miniz)
target_compile_definitions(xsemu_miniz PUBLIC
    MINIZ_NO_STDIO MINIZ_NO_TIME MINIZ_NO_DEFLATE_APIS MINIZ_NO_ZLIB_COMPATIBLE_NAMES)
if(MSVC)
    target_compile_options(xsemu_miniz PRIVATE /W0)
else()
    target_compile_options(xsemu_miniz PRIVATE -w)
endif()
set_target_properties(xsemu_miniz PROPERTIES AUTOMOC OFF AUTORCC OFF COMPILE_WARNING_AS_ERROR OFF)

# runners/catalog.json, built in as the runner list the launcher uses until it has fetched one
# (RunnerCatalog::builtIn): the same file the launcher fetches from main, so there is one list.
set(XSEMU_RUNNER_CATALOG "${CMAKE_CURRENT_SOURCE_DIR}/../runners/catalog.json")
set(XSEMU_RUNNER_CATALOG_CPP "${CMAKE_CURRENT_BINARY_DIR}/RunnerCatalogBuiltIn.cpp")
add_custom_command(OUTPUT "${XSEMU_RUNNER_CATALOG_CPP}"
    COMMAND "${CMAKE_COMMAND}" "-DIN=${XSEMU_RUNNER_CATALOG}" "-DOUT=${XSEMU_RUNNER_CATALOG_CPP}" -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/EmbedFile.cmake"
    DEPENDS "${XSEMU_RUNNER_CATALOG}" "${CMAKE_CURRENT_SOURCE_DIR}/cmake/EmbedFile.cmake"
    COMMENT "Building in runners/catalog.json"
    VERBATIM)
set_source_files_properties("${XSEMU_RUNNER_CATALOG_CPP}" PROPERTIES SKIP_AUTOMOC ON SKIP_AUTOUIC ON)
# XSEmu Reloaded: runners/larp-settings-map.json, built in for LarpSettingsMap (which LARP_* variable is
# which key of larp's settings.ini or menu_style.ini, by larp version)
set(XSEMU_LARP_SETTINGS_MAP "${CMAKE_CURRENT_SOURCE_DIR}/../runners/larp-settings-map.json")
set(XSEMU_LARP_SETTINGS_MAP_CPP "${CMAKE_CURRENT_BINARY_DIR}/LarpSettingsMapBuiltIn.cpp")
add_custom_command(OUTPUT "${XSEMU_LARP_SETTINGS_MAP_CPP}"
    COMMAND "${CMAKE_COMMAND}" "-DIN=${XSEMU_LARP_SETTINGS_MAP}" "-DOUT=${XSEMU_LARP_SETTINGS_MAP_CPP}" "-DFUNC=larpSettingsMapBuiltIn" -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/EmbedFile.cmake"
    DEPENDS "${XSEMU_LARP_SETTINGS_MAP}" "${CMAKE_CURRENT_SOURCE_DIR}/cmake/EmbedFile.cmake"
    COMMENT "Building in runners/larp-settings-map.json"
    VERBATIM)
set_source_files_properties("${XSEMU_LARP_SETTINGS_MAP_CPP}" PROPERTIES SKIP_AUTOMOC ON SKIP_AUTOUIC ON)
# XSEmu Reloaded: runners/vodka-versions.json, built in for VodkaVersions (VODKA's settings.ini keys the
# launcher shares with its F10 menu, and where its shader cache is rebuilt)
set(XSEMU_VODKA_VERSIONS "${CMAKE_CURRENT_SOURCE_DIR}/../runners/vodka-versions.json")
set(XSEMU_VODKA_VERSIONS_CPP "${CMAKE_CURRENT_BINARY_DIR}/VodkaVersionsBuiltIn.cpp")
add_custom_command(OUTPUT "${XSEMU_VODKA_VERSIONS_CPP}"
    COMMAND "${CMAKE_COMMAND}" "-DIN=${XSEMU_VODKA_VERSIONS}" "-DOUT=${XSEMU_VODKA_VERSIONS_CPP}" "-DFUNC=vodkaVersionsBuiltIn" -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/EmbedFile.cmake"
    DEPENDS "${XSEMU_VODKA_VERSIONS}" "${CMAKE_CURRENT_SOURCE_DIR}/cmake/EmbedFile.cmake"
    COMMENT "Building in runners/vodka-versions.json"
    VERBATIM)
set_source_files_properties("${XSEMU_VODKA_VERSIONS_CPP}" PROPERTIES SKIP_AUTOMOC ON SKIP_AUTOUIC ON)
# XSEmu Reloaded: runners/diagnosis-rules.json, built in for Diagnosis (the session classifier's rules)
set(XSEMU_DIAGNOSIS_RULES "${CMAKE_CURRENT_SOURCE_DIR}/../runners/diagnosis-rules.json")
set(XSEMU_DIAGNOSIS_RULES_CPP "${CMAKE_CURRENT_BINARY_DIR}/DiagnosisRulesBuiltIn.cpp")
add_custom_command(OUTPUT "${XSEMU_DIAGNOSIS_RULES_CPP}"
    COMMAND "${CMAKE_COMMAND}" "-DIN=${XSEMU_DIAGNOSIS_RULES}" "-DOUT=${XSEMU_DIAGNOSIS_RULES_CPP}" "-DFUNC=diagnosisRulesBuiltIn" -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/EmbedFile.cmake"
    DEPENDS "${XSEMU_DIAGNOSIS_RULES}" "${CMAKE_CURRENT_SOURCE_DIR}/cmake/EmbedFile.cmake"
    COMMENT "Building in runners/diagnosis-rules.json"
    VERBATIM)
set_source_files_properties("${XSEMU_DIAGNOSIS_RULES_CPP}" PROPERTIES SKIP_AUTOMOC ON SKIP_AUTOUIC ON)
# XSEmu Reloaded, plan 5: runners/tuning-rules.json, built in for TuningRules (Analyze my PC's proposals)
set(XSEMU_TUNING_RULES "${CMAKE_CURRENT_SOURCE_DIR}/../runners/tuning-rules.json")
set(XSEMU_TUNING_RULES_CPP "${CMAKE_CURRENT_BINARY_DIR}/TuningRulesBuiltIn.cpp")
add_custom_command(OUTPUT "${XSEMU_TUNING_RULES_CPP}"
    COMMAND "${CMAKE_COMMAND}" "-DIN=${XSEMU_TUNING_RULES}" "-DOUT=${XSEMU_TUNING_RULES_CPP}" "-DFUNC=tuningRulesBuiltIn" -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/EmbedFile.cmake"
    DEPENDS "${XSEMU_TUNING_RULES}" "${CMAKE_CURRENT_SOURCE_DIR}/cmake/EmbedFile.cmake"
    COMMENT "Building in runners/tuning-rules.json"
    VERBATIM)
set_source_files_properties("${XSEMU_TUNING_RULES_CPP}" PROPERTIES SKIP_AUTOMOC ON SKIP_AUTOUIC ON)
# XSEmu Reloaded: the launcher builds in its own list (larp only); the tests build in upstream XSEmu's
# list at 78213461 (v0.7.3 + jaxe) instead (scripts/test_data/upstream_catalog.json), which has a runner of every kind
# for them to try the launcher's logic on. tst_runnercatalog also checks the real list on its own.
set(XSEMU_UPSTREAM_CATALOG "${CMAKE_CURRENT_SOURCE_DIR}/../scripts/test_data/upstream_catalog.json")
set(XSEMU_UPSTREAM_CATALOG_CPP "${CMAKE_CURRENT_BINARY_DIR}/RunnerCatalogUpstream.cpp")
add_custom_command(OUTPUT "${XSEMU_UPSTREAM_CATALOG_CPP}"
    COMMAND "${CMAKE_COMMAND}" "-DIN=${XSEMU_UPSTREAM_CATALOG}" "-DOUT=${XSEMU_UPSTREAM_CATALOG_CPP}" -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/EmbedFile.cmake"
    DEPENDS "${XSEMU_UPSTREAM_CATALOG}" "${CMAKE_CURRENT_SOURCE_DIR}/cmake/EmbedFile.cmake"
    COMMENT "Building in upstream XSEmu's runner list for the tests"
    VERBATIM)
set_source_files_properties("${XSEMU_UPSTREAM_CATALOG_CPP}" PROPERTIES SKIP_AUTOMOC ON SKIP_AUTOUIC ON)
# an object library, so the tests in tests/ can take it (a generated file is built only in its own folder)
add_library(xsemu_catalog_upstream OBJECT "${XSEMU_UPSTREAM_CATALOG_CPP}")
target_link_libraries(xsemu_catalog_upstream PRIVATE Qt6::Core)
set_target_properties(xsemu_catalog_upstream PROPERTIES AUTOMOC OFF AUTORCC OFF)
# XSEmu Reloaded: the real runner list for the tests whose subject is it (RunnerDetect's marks are
# LarpCity's packages only)
add_library(xsemu_catalog_real OBJECT "${XSEMU_RUNNER_CATALOG_CPP}")
target_link_libraries(xsemu_catalog_real PRIVATE Qt6::Core)
set_target_properties(xsemu_catalog_real PROPERTIES AUTOMOC OFF AUTORCC OFF)

# ---- core: services without any UI (tested) ----
add_library(xsemu_core STATIC
    src/core/AppSettings.cpp src/core/AppSettings.h
    src/core/CoverArtService.cpp src/core/CoverArtService.h
    src/core/CustomRunner.cpp src/core/CustomRunner.h
    src/core/DevFixtures.cpp src/core/DevFixtures.h
    src/core/DiscordPresence.cpp src/core/DiscordPresence.h
    src/core/DiskSpace.cpp src/core/DiskSpace.h
    src/core/EmulatorController.cpp src/core/EmulatorController.h
    src/core/Format.cpp src/core/Format.h
    src/core/CacheTools.cpp src/core/CacheTools.h
    src/core/CopyVerify.cpp src/core/CopyVerify.h
    src/core/Streamline.cpp src/core/Streamline.h
    src/core/CloudFolders.cpp src/core/CloudFolders.h
    src/core/Game.cpp src/core/Game.h
    src/core/GameManifest.cpp src/core/GameManifest.h
    src/core/GameOverrides.cpp src/core/GameOverrides.h
    src/core/GameTuning.cpp src/core/GameTuning.h
    src/core/PcCheck.cpp src/core/PcCheck.h
    src/core/PcScan.cpp src/core/PcScan.h
    src/core/ControlsIni.cpp src/core/ControlsIni.h
    src/core/SteamShortcuts.cpp src/core/SteamShortcuts.h
    src/core/SessionScripts.cpp src/core/SessionScripts.h
    src/core/BugReport.cpp src/core/BugReport.h
    src/core/GamepadInput.cpp src/core/GamepadInput.h
    src/core/SessionLearning.cpp src/core/SessionLearning.h
    src/core/SessionCheckpoint.cpp src/core/SessionCheckpoint.h
    src/core/KnownIssues.cpp src/core/KnownIssues.h
    src/core/PresetSigning.cpp src/core/PresetSigning.h
    src/core/QuietMode.cpp src/core/QuietMode.h
    src/core/GamePause.cpp src/core/GamePause.h
    src/core/GraphicsPreset.cpp src/core/GraphicsPreset.h
    src/core/HardwareInfo.cpp src/core/HardwareInfo.h
    src/core/LaunchConfig.cpp src/core/LaunchConfig.h
    src/core/ModDeploy.cpp src/core/ModDeploy.h
    src/core/LarpSettingsMap.cpp src/core/LarpSettingsMap.h src/core/LarpIni.cpp src/core/LarpIni.h src/core/LarpSettingsSync.cpp src/core/LarpSettingsSync.h "${XSEMU_LARP_SETTINGS_MAP_CPP}"
    src/core/VodkaSettingsFile.cpp src/core/VodkaSettingsFile.h src/core/VodkaVersions.cpp src/core/VodkaVersions.h "${XSEMU_VODKA_VERSIONS_CPP}"
    src/core/ModLibrary.cpp src/core/ModLibrary.h
    src/core/ModMenu.cpp src/core/ModMenu.h
    src/core/ModMenuUpdate.cpp src/core/ModMenuUpdate.h
    src/core/TranslatedMenu.cpp src/core/TranslatedMenu.h
    src/core/NativeWindow.cpp src/core/NativeWindow.h
    src/core/NvidiaProfile.cpp src/core/NvidiaProfile.h
    src/core/Language.cpp src/core/Language.h i18n/i18n.qrc
    src/core/Library.cpp src/core/Library.h
    src/core/Paths.cpp src/core/Paths.h
    src/core/ProcessGate.cpp src/core/ProcessGate.h
    src/core/EmulatorBuild.cpp src/core/EmulatorBuild.h
    src/core/ProcessTree.cpp src/core/ProcessTree.h
    src/core/Release.cpp src/core/Release.h
    src/core/UpdateService.cpp src/core/UpdateService.h
    src/core/ProgressParsers.cpp src/core/ProgressParsers.h
    src/core/Runner.cpp src/core/Runner.h
    src/core/RunnerCatalog.cpp src/core/RunnerCatalog.h
    src/core/RunnerDetect.cpp src/core/RunnerDetect.h
    src/core/RunnerInstall.cpp src/core/RunnerInstall.h
    src/core/RunnerManager.cpp src/core/RunnerManager.h
    src/core/RunnerReports.cpp src/core/RunnerReports.h
    src/core/SessionReport.cpp src/core/SessionReport.h
    src/core/GpuProcessMemory.cpp src/core/GpuProcessMemory.h
    src/core/Diagnosis.cpp src/core/Diagnosis.h "${XSEMU_DIAGNOSIS_RULES_CPP}"
    src/core/TuningRules.cpp src/core/TuningRules.h src/core/TuningLog.cpp src/core/TuningLog.h "${XSEMU_TUNING_RULES_CPP}"
    src/core/PerfLogGroup.cpp src/core/PerfLogGroup.h src/core/PresentWatch.cpp src/core/PresentWatch.h
    src/core/DeepDiagnosis.cpp src/core/DeepDiagnosis.h
    src/core/RunnerSetup.cpp src/core/RunnerSetup.h
    src/core/RunnerUpdate.cpp src/core/RunnerUpdate.h
    src/core/SaveArchive.cpp src/core/SaveArchive.h src/core/SaveData.h
    src/core/SaveImport.cpp src/core/SaveImport.h
    src/core/SaveNativeZip.cpp src/core/SaveNativeZip.h
    src/core/SaveStore.cpp src/core/SaveStore.h
    src/core/SaveSnapshots.cpp src/core/SaveSnapshots.h
    src/core/SaveZip.cpp src/core/SaveZip.h
    src/core/SavePartidas.cpp src/core/SavePartidas.h
    src/core/SaveSync.cpp src/core/SaveSync.h
    src/core/XsemuImport.cpp src/core/XsemuImport.h
    src/core/SaveTransfer.cpp src/core/SaveTransfer.h
    src/core/SaveWgs.cpp src/core/SaveWgs.h
    src/core/Protocol.cpp src/core/Protocol.h
    src/core/ShaderCacheInfo.cpp src/core/ShaderCacheInfo.h
    src/core/SettingsIndex.cpp src/core/SettingsIndex.h
    src/core/SettingsProfile.cpp src/core/SettingsProfile.h
    src/core/ShaderCacheMonitor.cpp src/core/ShaderCacheMonitor.h
    src/core/TitleConfig.cpp src/core/TitleConfig.h
    src/core/Toolchains.cpp src/core/Toolchains.h
    src/core/WarmupController.cpp src/core/WarmupController.h
    src/core/WineLauncher.cpp src/core/WineLauncher.h
)
target_include_directories(xsemu_core PUBLIC src src/core)
# NVAPI's public headers (MIT, NVIDIA), for NvidiaProfile; the driver's nvapi64.dll is loaded at run time
target_include_directories(xsemu_core SYSTEM PRIVATE third_party/nvapi)
target_compile_definitions(xsemu_core PUBLIC XSEMU_VERSION="${XSEMU_LAUNCHER_VERSION}"
    XSEMU_UPDATE_REPOSITORY="${XSEMU_UPDATE_REPOSITORY_USED}" XSEMU_MODMENU_REPOSITORY="${XSEMU_MODMENU_REPOSITORY_USED}"
    XSEMU_EXECUTABLE_NAME="${XSEMU_EXECUTABLE_NAME}")
if(XSEMU_LAUNCHER_RELEASED)
    target_compile_definitions(xsemu_core PUBLIC XSEMU_RELEASED=1)
else()
    target_compile_definitions(xsemu_core PUBLIC XSEMU_RELEASED=0)
endif()
if(XSEMU_DEV_BUSY_MARKER)
    target_compile_definitions(xsemu_core PUBLIC XSEMU_DEV_BUSY_MARKER)
endif()
target_link_libraries(xsemu_core PUBLIC Qt6::Core Qt6::Network PRIVATE xsemu_miniz)
if(WIN32)
    target_link_libraries(xsemu_core PUBLIC dxgi psapi user32 shell32 ole32 bcrypt pdh powrprof advapi32 netapi32 wintrust crypt32 dwmapi)
elseif(UNIX AND NOT APPLE)
    # other processes' windows (NativeWindow) on X11
    find_package(PkgConfig QUIET)
    if(PkgConfig_FOUND)
        pkg_check_modules(XCB QUIET IMPORTED_TARGET xcb)
        if(XCB_FOUND)
            target_link_libraries(xsemu_core PUBLIC PkgConfig::XCB)
            target_compile_definitions(xsemu_core PRIVATE XSEMU_XCB)
        endif()
    endif()
endif()
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    # the GPU from Vulkan (HardwareInfo): the headers only, the loader is opened at run time
    find_path(XSEMU_VULKAN_INCLUDE vulkan/vulkan_core.h)
    if(NOT XSEMU_VULKAN_INCLUDE)
        message(FATAL_ERROR "The Vulkan headers are needed on Linux (Ubuntu: libvulkan-dev).")
    endif()
    target_include_directories(xsemu_core PRIVATE ${XSEMU_VULKAN_INCLUDE})
    target_link_libraries(xsemu_core PUBLIC ${CMAKE_DL_LIBS})
endif()
xsemu_warnings(xsemu_core)

# ---- the launcher ----
file(GLOB_RECURSE XSEMU_UI_SOURCES CONFIGURE_DEPENDS
    src/app/*.cpp src/app/*.h
    src/theme/*.cpp src/theme/*.h
    src/widgets/*.cpp src/widgets/*.h
    src/shell/*.cpp src/shell/*.h
    src/pages/*.cpp src/pages/*.h
)
# An object library so the in-game end-to-end test drives the same widgets the launcher ships.
add_library(xsemu_ui OBJECT ${XSEMU_UI_SOURCES} resources/launcher.qrc)
target_include_directories(xsemu_ui PUBLIC src)
target_link_libraries(xsemu_ui PUBLIC xsemu_core Qt6::Gui Qt6::Widgets Qt6::Svg)
if(XSEMU_DEV_TOOLS)
    target_compile_definitions(xsemu_ui PUBLIC XSEMU_DEV_TOOLS XSEMU_FIXTURES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures")
endif()
xsemu_warnings(xsemu_ui)

set(XSEMU_RESOURCES)
if(WIN32)
    list(APPEND XSEMU_RESOURCES resources/branding/app.rc)
endif()

add_executable(${XSEMU_EXECUTABLE_NAME} WIN32 src/main.cpp "${XSEMU_RUNNER_CATALOG_CPP}" ${XSEMU_RESOURCES})
target_link_libraries(${XSEMU_EXECUTABLE_NAME} PRIVATE xsemu_ui)
xsemu_warnings(${XSEMU_EXECUTABLE_NAME})

# ---- the AlicuecanoV6 mod menu package (XSEmu Reloaded) ----
# The package the public release carries is kept in the repository (mods/AlicuecanoV6: built binaries,
# without the third-party reference photos; its source is mods/fuentes). It is copied into
# <launcher folder>\mods\AlicuecanoV6, where ModMenu::bundledDir() finds it. A local build can point
# XSEMU_MODMENU_DIR at another package (-DXSEMU_MODMENU_DIR=<folder with paquete.json>).
set(XSEMU_MODMENU_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../mods/AlicuecanoV6" CACHE PATH
    "The AlicuecanoV6 package folder (with paquete.json) to carry beside the launcher")
if(WIN32 AND EXISTS "${XSEMU_MODMENU_DIR}/paquete.json")
    add_custom_command(TARGET ${XSEMU_EXECUTABLE_NAME} POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E remove_directory "$<TARGET_FILE_DIR:${XSEMU_EXECUTABLE_NAME}>/mods/AlicuecanoV6"
        COMMAND "${CMAKE_COMMAND}" -E copy_directory "${XSEMU_MODMENU_DIR}" "$<TARGET_FILE_DIR:${XSEMU_EXECUTABLE_NAME}>/mods/AlicuecanoV6"
        COMMENT "AlicuecanoV6 mod menu package")
elseif(WIN32)
    message(STATUS "AlicuecanoV6 package not found at ${XSEMU_MODMENU_DIR}: the launcher is built without it")
endif()

# ---- the programs with the translated F10 menu (XSEmu Reloaded) ----
# <folder>/<runner id>/ with vodka-f10.exe, paquete.json, the licence and the full source of each build
# (TranslatedMenu.h). They are not in the repository (each program is over 40 MB): a build without the
# folder does not offer the option.
set(XSEMU_F10_DIR "" CACHE PATH "The folder with the programs with a translated F10 menu to carry beside the launcher")
if(WIN32 AND XSEMU_F10_DIR AND IS_DIRECTORY "${XSEMU_F10_DIR}")
    add_custom_command(TARGET ${XSEMU_EXECUTABLE_NAME} POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E remove_directory "$<TARGET_FILE_DIR:${XSEMU_EXECUTABLE_NAME}>/f10"
        COMMAND "${CMAKE_COMMAND}" -E copy_directory "${XSEMU_F10_DIR}" "$<TARGET_FILE_DIR:${XSEMU_EXECUTABLE_NAME}>/f10"
        COMMENT "Programs with a translated F10 menu")
endif()

# ---- fake-xsemu ----
if(XSEMU_FAKE_EMULATOR)
    add_subdirectory(tools/fake-xsemu)
    add_dependencies(${XSEMU_EXECUTABLE_NAME} fake-xsemu)
endif()

# ---- install / deploy ----
include(GNUInstallDirs)
install(TARGETS ${XSEMU_EXECUTABLE_NAME} RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR} BUNDLE DESTINATION .)
if(WIN32 AND EXISTS "${XSEMU_MODMENU_DIR}/paquete.json")
    install(DIRECTORY "${XSEMU_MODMENU_DIR}/" DESTINATION "${CMAKE_INSTALL_BINDIR}/mods/AlicuecanoV6")
endif()
if(WIN32 AND XSEMU_F10_DIR AND IS_DIRECTORY "${XSEMU_F10_DIR}")
    install(DIRECTORY "${XSEMU_F10_DIR}/" DESTINATION "${CMAKE_INSTALL_BINDIR}/f10")
endif()
if(WIN32 AND XSEMU_DEPLOY_QT)
    get_target_property(_qmake Qt6::qmake IMPORTED_LOCATION)
    get_filename_component(_qtbin "${_qmake}" DIRECTORY)
    find_program(WINDEPLOYQT windeployqt HINTS "${_qtbin}")
    if(WINDEPLOYQT)
        add_custom_command(TARGET ${XSEMU_EXECUTABLE_NAME} POST_BUILD
            COMMAND "${WINDEPLOYQT}" --no-translations --no-system-d3d-compiler --no-opengl-sw "$<TARGET_FILE:${XSEMU_EXECUTABLE_NAME}>"
            COMMENT "windeployqt (build tree)")
        install(CODE "execute_process(COMMAND \"${WINDEPLOYQT}\" --no-translations --no-system-d3d-compiler --no-opengl-sw \"\${CMAKE_INSTALL_PREFIX}/${CMAKE_INSTALL_BINDIR}/${XSEMU_EXECUTABLE_NAME}.exe\" COMMAND_ERROR_IS_FATAL ANY)")
    else()
        message(WARNING "windeployqt not found next to qmake; the launcher will not be deployed")
    endif()
endif()

# ---- tests ----
if(XSEMU_LAUNCHER_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
