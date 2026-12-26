cmake_minimum_required(VERSION 3.16)
project(aerophone VERSION 1.0 LANGUAGES CXX)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release)
endif()
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Threads REQUIRED)

add_library(aerophone_core STATIC
  src/audio_device.cpp src/catalog.cpp src/cockpit.cpp src/helicopter.cpp src/piston.cpp
  src/propeller.cpp src/pulsejet.cpp src/scenario.cpp src/scene.cpp src/spectrum.cpp
  src/terminal.cpp src/turbine.cpp src/core_start.cpp src/coach.cpp src/fan_noise.cpp src/jet_noise.cpp src/wav.cpp)
target_include_directories(aerophone_core PUBLIC src)
target_link_libraries(aerophone_core PUBLIC Threads::Threads ${CMAKE_DL_LIBS})
if(MSVC)
  target_compile_options(aerophone_core PUBLIC /W4 /utf-8)
else()
  target_compile_options(aerophone_core PUBLIC -Wall -Wextra)
endif()
if(WIN32)
  target_link_libraries(aerophone_core PUBLIC winmm)
elseif(APPLE)
  target_link_libraries(aerophone_core PUBLIC "-framework AudioToolbox" "-framework CoreFoundation")
endif()

add_executable(aerophone src/main.cpp)
target_link_libraries(aerophone PRIVATE aerophone_core)

# ctest --parallel runs one test per aircraft.
option(AEROPHONE_TESTS "Build the tests" ON)
if(AEROPHONE_TESTS)
  enable_testing()
  set(aircraft cessna172 rotax912 sr22 beaver corsair spitfire mustang nieuport28
    b737 b757 b777 b777x a380 a350 b747 b787 b727 concorde f104 f16 pc12 c130 tu95 huey v1)
  list(JOIN aircraft " " aircraft_list)

  add_executable(test_models tests/test_models.cpp)
  target_link_libraries(test_models PRIVATE aerophone_core)
  target_compile_definitions(test_models PRIVATE "AEROPHONE_AIRCRAFT=\"${aircraft_list}\"")
  add_test(NAME models COMMAND test_models)

  add_executable(test_aircraft tests/test_aircraft.cpp)
  target_link_libraries(test_aircraft PRIVATE aerophone_core)
  foreach(id IN LISTS aircraft)
    add_test(NAME ${id} COMMAND test_aircraft ${id})
    add_test(NAME ${id}_starts COMMAND test_aircraft ${id} starts)
  endforeach()

  add_test(NAME cli_render COMMAND aerophone render cessna172 --scenario steady --seconds 2 --out cli.wav)
  add_test(NAME cli_analyze COMMAND aerophone analyze cli.wav)
  set_tests_properties(cli_render PROPERTIES FIXTURES_SETUP cli)
  set_tests_properties(cli_analyze PROPERTIES FIXTURES_REQUIRED cli PASS_REGULAR_EXPRESSION "strongest lines")
  add_test(NAME cli_bad_aircraft COMMAND aerophone render zeppelin)
  add_test(NAME cli_bad_number COMMAND aerophone render cessna172 --throttle 2)
  add_test(NAME cli_bad_mix COMMAND aerophone render cessna172 --scenario runup --view flyby)
  add_test(NAME cli_help COMMAND aerophone render --help)
  set_tests_properties(cli_bad_mix PROPERTIES PASS_REGULAR_EXPRESSION "do not go together")
  set_tests_properties(cli_help PROPERTIES PASS_REGULAR_EXPRESSION "--scenario")
  set_tests_properties(cli_bad_aircraft PROPERTIES PASS_REGULAR_EXPRESSION "choose from: cessna172")
  set_tests_properties(cli_bad_number PROPERTIES PASS_REGULAR_EXPRESSION "must be a number from 0 to 1")
endif()
