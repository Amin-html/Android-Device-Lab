cmake_minimum_required(VERSION 3.20)
project(AndroidDeviceLab VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

include(FetchContent)
option(ADL_STATIC_CRT "Link the MSVC runtime statically (portable CLI build; not for the Qt GUI)" OFF)
if(MSVC AND ADL_STATIC_CRT)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    set(gtest_force_shared_crt OFF CACHE BOOL "" FORCE)
else()
    set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
endif()
FetchContent_Declare(spdlog GIT_REPOSITORY https://github.com/gabime/spdlog.git GIT_TAG v1.14.1 GIT_SHALLOW TRUE)
FetchContent_Declare(nlohmann_json
    URL https://github.com/nlohmann/json/releases/download/v3.11.3/json.tar.xz
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
FetchContent_Declare(googletest GIT_REPOSITORY https://github.com/google/googletest.git GIT_TAG v1.15.2 GIT_SHALLOW TRUE)
set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(spdlog nlohmann_json googletest)

if(MSVC)
    add_compile_options(/utf-8 /W4)
endif()

option(ADL_BUILD_GUI "Build the Qt GUI application" ON)

# Ядро без GUI: его же линкуют приложение, тесты и утилиты проверки
add_library(adl_core STATIC
    src/core/AppConfig.cpp
    src/core/AppContext.cpp
    src/core/ProcessLauncher.cpp
    src/core/ProcessRunner.cpp
    src/adb/AdbClient.cpp
    src/adb/AdbLocator.cpp
    src/adb/AdbParsers.cpp
    src/logging/Logger.cpp
    src/emulator/BluestacksInstall.cpp
    src/emulator/EmulatorManager.cpp
    src/emulator/VmInfoParsers.cpp
    src/settings/AndroidDisplay.cpp
    src/settings/BluestacksConf.cpp
    src/settings/ConfigBackup.cpp
    src/settings/EmulatorSettings.cpp
    src/diagnostics/AppCache.cpp
    src/diagnostics/Diagnostics.cpp
    src/launcher/GameLauncher.cpp
    src/performance/PerformanceMonitor.cpp
)
target_include_directories(adl_core PUBLIC include)
target_link_libraries(adl_core PUBLIC spdlog::spdlog nlohmann_json::nlohmann_json)
if(WIN32)
    target_link_libraries(adl_core PRIVATE advapi32 psapi pdh)
endif()

# Консольные утилиты проверки (без Qt)
add_executable(adl_probe tools/adl_probe.cpp)
target_link_libraries(adl_probe PRIVATE adl_core)
add_executable(adl_emulator_probe tools/adl_emulator_probe.cpp)
target_link_libraries(adl_emulator_probe PRIVATE adl_core)
add_executable(adl_diag tools/adl_diag.cpp)
target_link_libraries(adl_diag PRIVATE adl_core)
add_executable(adl_settings tools/adl_settings.cpp)
target_link_libraries(adl_settings PRIVATE adl_core)
add_executable(adl_apps tools/adl_apps.cpp)
target_link_libraries(adl_apps PRIVATE adl_core)
add_executable(adl_perf tools/adl_perf.cpp)
target_link_libraries(adl_perf PRIVATE adl_core)

# GUI (требует Qt 6)
if(ADL_BUILD_GUI)
    find_package(Qt6 6.4 REQUIRED COMPONENTS Core Gui Widgets Concurrent)

    add_executable(AndroidDeviceLab WIN32 src/main.cpp src/gui/Backend.cpp src/gui/MainWindow.cpp)
    target_include_directories(AndroidDeviceLab PRIVATE src)
    target_link_libraries(AndroidDeviceLab PRIVATE adl_core Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Concurrent)
    set_target_properties(AndroidDeviceLab PROPERTIES AUTOMOC ON AUTORCC ON AUTOUIC ON)

    if(WIN32)
        get_target_property(_qmake Qt6::qmake IMPORTED_LOCATION)
        get_filename_component(_qt_bin "${_qmake}" DIRECTORY)
        find_program(WINDEPLOYQT windeployqt HINTS "${_qt_bin}")
        if(WINDEPLOYQT)
            add_custom_command(TARGET AndroidDeviceLab POST_BUILD
                COMMAND "${WINDEPLOYQT}" --no-translations "$<TARGET_FILE:AndroidDeviceLab>")
        endif()
    endif()
endif()

# Тесты
enable_testing()
add_executable(AndroidDeviceLabTests
    tests/main_test.cpp
    tests/test_process_runner.cpp
    tests/test_process_launcher.cpp
    tests/test_adb_parsers.cpp
    tests/test_adb_locator.cpp
    tests/test_adb_client.cpp
    tests/test_emulator.cpp
    tests/test_emulator_control.cpp
    tests/test_settings_conf.cpp
    tests/test_diagnostics.cpp
    tests/test_emulator_settings.cpp
    tests/test_launcher.cpp
    tests/test_performance.cpp
    tests/test_app_config.cpp
    tests/test_android_display.cpp
)
target_link_libraries(AndroidDeviceLabTests PRIVATE adl_core GTest::gtest_main)
include(GoogleTest)
gtest_discover_tests(AndroidDeviceLabTests)

# Установка / portable-пакет
install(TARGETS adl_probe adl_emulator_probe adl_diag adl_settings adl_apps adl_perf
        RUNTIME DESTINATION bin)
if(ADL_BUILD_GUI)
    install(TARGETS AndroidDeviceLab RUNTIME DESTINATION .)
endif()
install(FILES README.md DESTINATION .)