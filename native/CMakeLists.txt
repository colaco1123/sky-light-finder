cmake_minimum_required(VERSION 3.16)
project(sky_light_sgp4 CXX)

# Native build of the SGP4 core for the unit tests. The browser build is
# freestanding WebAssembly, made by build-wasm.sh (or the `wasm` target below).

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

add_library(sgp4core STATIC src/fmath.cpp src/sgp4.cpp src/heap.cpp src/batch.cpp)
target_include_directories(sgp4core PUBLIC src)
# The same rules as the WebAssembly build: no exceptions, no RTTI, and no
# value-changing floating point optimisations (results must match JavaScript).
target_compile_options(sgp4core PRIVATE -fno-exceptions -fno-rtti -ffp-contract=off -Wall -Wextra -Werror)

add_executable(sgp4_tests tests/test_main.cpp)
target_link_libraries(sgp4_tests PRIVATE sgp4core)
target_include_directories(sgp4_tests PRIVATE tests)
target_compile_options(sgp4_tests PRIVATE -ffp-contract=off -Wall -Wextra)

enable_testing()
add_test(NAME sgp4_tests COMMAND sgp4_tests)

find_program(BUILD_WASM_SH sh)
add_custom_target(wasm
  COMMAND ${BUILD_WASM_SH} ${CMAKE_CURRENT_SOURCE_DIR}/build-wasm.sh ${CMAKE_CURRENT_SOURCE_DIR}/../shared/sgp4.wasm
  COMMENT "Building shared/sgp4.wasm"
  VERBATIM)
