cmake_minimum_required(VERSION 3.21)
project(DownhillSim LANGUAGES CXX)

set(SIM Downhill/Source/DownhillSim)
add_library(DownhillSim STATIC
    ${SIM}/Private/Bike.cpp
    ${SIM}/Private/Ghost.cpp
    ${SIM}/Private/Obstacles.cpp
    ${SIM}/Private/Terrain.cpp)
target_include_directories(DownhillSim PUBLIC ${SIM}/Public)
target_compile_features(DownhillSim PUBLIC cxx_std_17)
set_target_properties(DownhillSim PROPERTIES CXX_EXTENSIONS OFF)
if(MSVC)
    target_compile_options(DownhillSim PRIVATE /W4 /fp:precise)
else()
    target_compile_options(DownhillSim PRIVATE -Wall -Wextra -Wpedantic -ffp-contract=off)
endif()

include(CTest)
if(BUILD_TESTING)
    find_program(NODE node REQUIRED)
    set(TRACE_SCRIPT "${CMAKE_CURRENT_SOURCE_DIR}/../tools/dump-unreal-reference.mjs")
    set(REFERENCE "${CMAKE_CURRENT_BINARY_DIR}/downhill-reference.tsv")
    add_custom_command(OUTPUT "${REFERENCE}" COMMAND "${NODE}" "${TRACE_SCRIPT}" "${REFERENCE}"
        DEPENDS "${TRACE_SCRIPT}" ../src/physics/bike.js ../src/physics/constants.js
            ../src/world/terrain.js ../src/world/noise.js ../src/world/obstacles.js
            ../src/world/pickups.js ../src/ghost.js ../src/splits.js VERBATIM)
    add_executable(DownhillSimTests tests/Parity.cpp)
    add_custom_target(DownhillReference DEPENDS "${REFERENCE}")
    add_dependencies(DownhillSimTests DownhillReference)
    target_link_libraries(DownhillSimTests PRIVATE DownhillSim)
    add_test(NAME DownhillSim.Parity COMMAND DownhillSimTests "${REFERENCE}")
endif()
