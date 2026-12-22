cmake_minimum_required(VERSION 3.14)
project(WaterPumpSwitchNativeTests LANGUAGES C CXX)

include(FetchContent)
include(CTest)

set(CMAKE_CXX_STANDARD 11)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

FetchContent_Declare(
    unity
    GIT_REPOSITORY https://github.com/ThrowTheSwitch/Unity.git
    GIT_TAG b6763fbd9cedfacaa89e2ad9fd00d615a234e355
)
FetchContent_MakeAvailable(unity)

add_library(water_pump_control
    src/control/Control.cpp
)
target_include_directories(water_pump_control PUBLIC src)

add_executable(control_tests
    tests/native/ControlTests.cpp
)
target_link_libraries(control_tests PRIVATE water_pump_control unity)

add_test(NAME control_tests COMMAND control_tests)
