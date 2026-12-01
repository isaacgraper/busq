cmake_minimum_required(VERSION 3.25)

project(busq VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(BUSQ_BUILD_TESTS "Build busq unit tests" ON)

find_package(yaml-cpp CONFIG REQUIRED)
find_package(nlohmann_json CONFIG REQUIRED)
find_package(CLI11 CONFIG REQUIRED)

if(TARGET yaml-cpp::yaml-cpp)
    set(BUSQ_YAML_TARGET yaml-cpp::yaml-cpp)
else()
    set(BUSQ_YAML_TARGET yaml-cpp)
endif()

add_library(busq_core STATIC
    src/busq/crc.cpp
    src/busq/field.cpp
    src/busq/frame.cpp
    src/busq/hex.cpp
    src/busq/log.cpp
    src/busq/config.cpp
    src/busq/command.cpp
    src/busq/fake_transport.cpp
    src/busq/session.cpp
)

target_include_directories(busq_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(busq_core PUBLIC ${BUSQ_YAML_TARGET} nlohmann_json::nlohmann_json)
target_compile_features(busq_core PUBLIC cxx_std_20)

if(MSVC)
    target_compile_options(busq_core PRIVATE /W4 /permissive-)
else()
    target_compile_options(busq_core PRIVATE -Wall -Wextra -Wpedantic)
endif()

add_executable(busq src/cli/main.cpp)
target_link_libraries(busq PRIVATE busq_core CLI11::CLI11)
target_compile_definitions(busq PRIVATE BUSQ_VERSION="${PROJECT_VERSION}")

if(BUSQ_BUILD_TESTS)
    enable_testing()
    find_package(doctest CONFIG REQUIRED)

    add_executable(busq_tests
        tests/main.cpp
        tests/test_config.cpp
        tests/test_crc.cpp
        tests/test_field.cpp
        tests/test_frame.cpp
        tests/test_session.cpp
    )
    target_link_libraries(busq_tests PRIVATE busq_core doctest::doctest)

    if(MSVC)
        target_compile_options(busq_tests PRIVATE /wd4834)
    endif()

    add_test(NAME busq_tests COMMAND busq_tests)
endif()
