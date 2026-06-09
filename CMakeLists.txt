cmake_minimum_required(VERSION 3.16)

project(emotion_calculator
    VERSION 0.1.0
    DESCRIPTION "A股市场情绪计算器: ADL/换手率/折价率 + PCA -> IS_total / HFS / LFS"
    LANGUAGES CXX)

# -------------------------------------------------------------------
# 编译选项
# -------------------------------------------------------------------
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

if(MSVC)
    add_compile_options(/W4 /utf-8)
else()
    add_compile_options(-Wall -Wextra -Wpedantic)
endif()

# 允许在没有 libcurl 的环境下也能编译离线版本(仅 CSV replay 数据源)
option(EMOTION_WITH_CURL    "Enable HTTP fetching via libcurl"          ON)
option(EMOTION_WITH_SQLITE  "Enable SQLite3 storage backend"            ON)
option(EMOTION_BUILD_TESTS  "Build unit tests"                          ON)

# -------------------------------------------------------------------
# 依赖
#   - 优先使用 vcpkg / 系统包管理器提供的 find_package
#   - Eigen 与 nlohmann_json 都是 header-only, 极易移植到 ZYNQ
# -------------------------------------------------------------------
find_package(Eigen3        CONFIG REQUIRED)
find_package(nlohmann_json CONFIG REQUIRED)

if(EMOTION_WITH_CURL)
    find_package(CURL REQUIRED)
endif()

if(EMOTION_WITH_SQLITE)
    find_package(unofficial-sqlite3 CONFIG QUIET)
    if(NOT unofficial-sqlite3_FOUND)
        find_package(SQLite3 REQUIRED)
    endif()
endif()

# -------------------------------------------------------------------
# 公共库 (核心逻辑, 不含 main)
# -------------------------------------------------------------------
set(EMOTION_CORE_SOURCES
    src/logger.cpp
    src/date_utils.cpp
    src/rolling_stats.cpp
    src/indicators.cpp
    src/pca_sentiment.cpp
    src/config.cpp
    src/parser.cpp
    src/storage.cpp
    src/fetcher_csv_replay.cpp
)

if(EMOTION_WITH_CURL)
    list(APPEND EMOTION_CORE_SOURCES src/fetcher_tushare.cpp)
endif()

add_library(emotion_core STATIC ${EMOTION_CORE_SOURCES})

target_include_directories(emotion_core PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(emotion_core PUBLIC
    Eigen3::Eigen
    nlohmann_json::nlohmann_json
)

if(EMOTION_WITH_CURL)
    target_link_libraries(emotion_core PUBLIC CURL::libcurl)
    target_compile_definitions(emotion_core PUBLIC EMOTION_WITH_CURL=1)
endif()

if(EMOTION_WITH_SQLITE)
    if(unofficial-sqlite3_FOUND)
        target_link_libraries(emotion_core PUBLIC unofficial::sqlite3::sqlite3)
    else()
        target_link_libraries(emotion_core PUBLIC SQLite::SQLite3)
    endif()
    target_compile_definitions(emotion_core PUBLIC EMOTION_WITH_SQLITE=1)
endif()

# -------------------------------------------------------------------
# 可执行文件
# -------------------------------------------------------------------
add_executable(emotion_calc src/main.cpp)
target_link_libraries(emotion_calc PRIVATE emotion_core)

set_target_properties(emotion_calc PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin
)

# -------------------------------------------------------------------
# 单元测试 (使用极简自写 framework, 不引入额外依赖, 便于嵌入式裁剪)
# -------------------------------------------------------------------
if(EMOTION_BUILD_TESTS)
    enable_testing()
    add_executable(emotion_tests
        tests/test_main.cpp
        tests/test_rolling_stats.cpp
        tests/test_indicators.cpp
        tests/test_pca_sentiment.cpp
    )
    target_link_libraries(emotion_tests PRIVATE emotion_core)
    set_target_properties(emotion_tests PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin
    )
    add_test(NAME emotion_tests COMMAND emotion_tests)
endif()

# -------------------------------------------------------------------
# 安装规则 (便于交叉编译后部署到 ZYNQ rootfs)
# -------------------------------------------------------------------
install(TARGETS emotion_calc RUNTIME DESTINATION bin)
install(FILES   config.json  DESTINATION etc/emotion_calculator)
