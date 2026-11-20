cmake_minimum_required(VERSION 3.20)

project(AndroidDeviceLab VERSION 1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

# --- НАСТРОЙКА ЗАВИСИМОСТЕЙ (ВРЕМЕННО ОТКЛЮЧЕНО) ---
# include(FetchContent)
# FetchContent_Declare(spdlog ... )
# FetchContent_Declare(nlohmann_json ... )
# FetchContent_Declare(googletest ... )
# FetchContent_MakeAvailable(spdlog nlohmann_json googletest)

# --- НАСТРОЙКА Qt 6 ---
set(CMAKE_PREFIX_PATH "C:/Qt/6.8.7/msvc2022_64") # <-- УБЕДИТЕСЬ, ЧТО ПУТЬ ВЕРНЫЙ!
find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets)

# --- СБОРКА ОСНОВНОГО ПРИЛОЖЕНИЯ ---
add_executable(AndroidDeviceLab
    src/main.cpp
    src/core/AppContext.cpp
    src/logging/Logger.cpp
)

target_include_directories(AndroidDeviceLab PRIVATE include)

target_link_libraries(AndroidDeviceLab PRIVATE 
    Qt6::Core 
    Qt6::Gui 
    Qt6::Widgets
    # spdlog::spdlog
    # nlohmann_json::nlohmann_json
)

# --- ТЕСТЫ (ВРЕМЕННО ОТКЛЮЧЕНЫ) ---
# enable_testing()
# add_executable(AndroidDeviceLabTests tests/main_test.cpp)
# target_link_libraries(AndroidDeviceLabTests PRIVATE GTest::gtest_main)