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
    libraries/WaterPumpControl/src/control/Control.cpp
    libraries/WaterPumpControl/src/protocol/Protocol.cpp
)
target_include_directories(water_pump_control PUBLIC libraries/WaterPumpControl/src)

add_executable(control_tests
    tests/native/ControlTests.cpp
)
target_link_libraries(control_tests PRIVATE water_pump_control unity)

add_test(NAME control_tests COMMAND control_tests)

add_library(giga_touch_ui
    sketches/Giga/TouchActions.cpp
    sketches/Giga/TouchUi.cpp
    tests/native/arduino/GigaDisplayFakes.cpp
)
target_include_directories(giga_touch_ui PUBLIC tests/native/arduino)
target_link_libraries(giga_touch_ui PUBLIC water_pump_control)

add_executable(giga_sketch_tests
    tests/native/GigaSketchTests.cpp
)
target_link_libraries(giga_sketch_tests PRIVATE giga_touch_ui unity)

add_test(NAME giga_sketch_tests COMMAND giga_sketch_tests)

add_executable(giga_touch_ui_tests
    tests/native/GigaTouchUiTests.cpp
)
target_link_libraries(giga_touch_ui_tests PRIVATE giga_touch_ui unity)

add_test(NAME giga_touch_ui_tests COMMAND giga_touch_ui_tests)

add_executable(opta_sketch_tests
    tests/native/OptaSketchTests.cpp
    sketches/Opta/RetainedStorage.cpp
)
target_include_directories(opta_sketch_tests PRIVATE tests/native/arduino)
target_link_libraries(opta_sketch_tests PRIVATE water_pump_control unity)

add_test(NAME opta_sketch_tests COMMAND opta_sketch_tests)

add_executable(documentation_tests
    tests/native/DocumentationTests.cpp
)
add_test(NAME documentation_tests COMMAND documentation_tests ${CMAKE_SOURCE_DIR})
