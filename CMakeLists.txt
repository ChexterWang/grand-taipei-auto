cmake_minimum_required(VERSION 3.20)
project(GrandTaipeiAuto VERSION 0.5.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

set(FETCHCONTENT_UPDATES_DISCONNECTED ON CACHE BOOL "Skip re-fetching dependencies after first download")

include(FetchContent)

set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(BUILD_GAMES OFF CACHE BOOL "" FORCE)
FetchContent_Declare(raylib GIT_REPOSITORY https://github.com/raysan5/raylib.git GIT_TAG 5.5 GIT_SHALLOW TRUE)

set(JSON_BuildTests OFF CACHE INTERNAL "")
FetchContent_Declare(nlohmann_json GIT_REPOSITORY https://github.com/nlohmann/json.git GIT_TAG v3.11.3 GIT_SHALLOW TRUE)

FetchContent_Declare(entt GIT_REPOSITORY https://github.com/skypjack/entt.git GIT_TAG v3.14.0 GIT_SHALLOW TRUE)

set(SPDLOG_BUILD_EXAMPLE OFF CACHE BOOL "" FORCE)
FetchContent_Declare(spdlog GIT_REPOSITORY https://github.com/gabime/spdlog.git GIT_TAG v1.15.0 GIT_SHALLOW TRUE)

# Dear ImGui 釘死正式版 tag，不要用 master：master 是移動靶，1.92+ 新增的
# AddFontDefault() bitmap/vector 啟發式一致性檢查曾使 Debug 版在第 2 幀斷言中止。
# 升級請改此 tag 並重跑 ctest + 啟動遊戲驗證（rlImGui main 需 ImGui 1.92+）。
FetchContent_Declare(imgui GIT_REPOSITORY https://github.com/ocornut/imgui.git GIT_TAG v1.93.1 GIT_SHALLOW TRUE)
FetchContent_Declare(rlimgui GIT_REPOSITORY https://github.com/raylib-extras/rlImGui.git GIT_TAG main GIT_SHALLOW TRUE)

option(GTA_BUILD_TESTS "Build headless C++ simulation unit tests" ON)
if(GTA_BUILD_TESTS)
    FetchContent_Declare(doctest GIT_REPOSITORY https://github.com/doctest/doctest.git GIT_TAG v2.4.11 GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(doctest)
endif()

FetchContent_MakeAvailable(raylib nlohmann_json entt spdlog imgui rlimgui)

add_library(imgui_lib STATIC
    ${imgui_SOURCE_DIR}/imgui.cpp
    ${imgui_SOURCE_DIR}/imgui_draw.cpp
    ${imgui_SOURCE_DIR}/imgui_tables.cpp
    ${imgui_SOURCE_DIR}/imgui_widgets.cpp
)
target_include_directories(imgui_lib PUBLIC ${imgui_SOURCE_DIR})

add_library(rlimgui_lib STATIC ${rlimgui_SOURCE_DIR}/rlImGui.cpp)
target_include_directories(rlimgui_lib PUBLIC ${rlimgui_SOURCE_DIR} ${imgui_SOURCE_DIR})
target_link_libraries(rlimgui_lib PUBLIC raylib imgui_lib)

add_library(gta_core STATIC
    src/config/ConfigLoader.cpp
    src/config/LeaderboardIO.cpp
)
target_include_directories(gta_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(gta_core PUBLIC nlohmann_json::nlohmann_json EnTT::EnTT)

add_executable(GrandTaipeiAuto
    src/main.cpp
    src/assets/AssetManager.cpp
    src/audio/AudioManager.cpp
    src/render/SpriteRenderer.cpp
    src/ui/DebugPanel.cpp
)
target_include_directories(GrandTaipeiAuto PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(GrandTaipeiAuto PRIVATE
    gta_core
    rlimgui_lib
    spdlog::spdlog
)

if(MSVC)
    target_compile_options(gta_core PRIVATE /W4 /utf-8)
    target_compile_options(GrandTaipeiAuto PRIVATE /W4 /utf-8)
else()
    target_compile_options(gta_core PRIVATE -Wall -Wextra -Wpedantic)
    target_compile_options(GrandTaipeiAuto PRIVATE -Wall -Wextra -Wpedantic)
endif()

add_custom_command(TARGET GrandTaipeiAuto POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        ${CMAKE_CURRENT_SOURCE_DIR}/assets
        $<TARGET_FILE_DIR:GrandTaipeiAuto>/assets
    COMMENT "Syncing assets/ directory to build output..."
)

if(GTA_BUILD_TESTS)
    enable_testing()
    add_executable(gta_tests tests/test_core_sim.cpp)
    target_compile_definitions(gta_tests PRIVATE USE_DOCTEST)
    target_link_libraries(gta_tests PRIVATE gta_core doctest::doctest)
    if(MSVC)
        # sim/*.hpp 含 UTF-8 中文字串；未加 /utf-8 時在非 UTF-8 系統碼頁（如 CP950）無法編譯
        target_compile_options(gta_tests PRIVATE /utf-8)
    endif()
    add_test(NAME CoreSimTests COMMAND gta_tests)
endif()
