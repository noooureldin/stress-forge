cmake_minimum_required(VERSION 3.16)
project(stressforge VERSION 0.2.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Threads REQUIRED)

add_library(stressforge_core
    src/checker.cpp
    src/paths.cpp
    src/process.cpp
    src/runner.cpp
    src/shrink.cpp
)
target_include_directories(stressforge_core PUBLIC include)
target_link_libraries(stressforge_core PUBLIC Threads::Threads)

add_executable(stressforge src/main.cpp)
target_link_libraries(stressforge PRIVATE stressforge_core)

include(CTest)
if(BUILD_TESTING)
    add_executable(stressforge_core_tests tests/core_tests.cpp)
    target_link_libraries(stressforge_core_tests PRIVATE stressforge_core)
    add_test(NAME stressforge_core_tests COMMAND stressforge_core_tests)

    find_package(Python3 COMPONENTS Interpreter QUIET)
    if(Python3_Interpreter_FOUND)
        add_test(
            NAME stressforge_cli_smoke
            COMMAND "${CMAKE_COMMAND}" -E env
                "STRESSFORGE_PYTHON=${Python3_EXECUTABLE}"
                "$<TARGET_FILE:stressforge>"
                "${CMAKE_CURRENT_SOURCE_DIR}/examples/sol_ok.cpp"
                "${CMAKE_CURRENT_SOURCE_DIR}/examples/brute.cpp"
                "${CMAKE_CURRENT_SOURCE_DIR}/examples/gen.cpp"
                --validator "${CMAKE_CURRENT_SOURCE_DIR}/examples/validator.py"
                --tests 8 --seed 10 --jobs 1
                --out "${CMAKE_CURRENT_BINARY_DIR}/cli-smoke"
        )
        add_test(
            NAME stressforge_regression_smoke
            COMMAND "${CMAKE_COMMAND}" -E env
                "STRESSFORGE_PYTHON=${Python3_EXECUTABLE}"
                "$<TARGET_FILE:stressforge>"
                "${CMAKE_CURRENT_SOURCE_DIR}/examples/sol_ok.cpp"
                "${CMAKE_CURRENT_SOURCE_DIR}/examples/brute.cpp"
                --regression-dir "${CMAKE_CURRENT_SOURCE_DIR}/tests/regression"
                --validator "${CMAKE_CURRENT_SOURCE_DIR}/examples/validator.py"
                --out "${CMAKE_CURRENT_BINARY_DIR}/regression-smoke"
        )
    endif()
endif()
