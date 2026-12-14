# SPDX-License-Identifier: Apache-2.0
cmake_minimum_required(VERSION 3.20.0)
# Use the pinned, staged Espressif HAL and RF libraries instead of modifying
# the shared Zephyr workspace. All remaining modules come from the pinned West
# manifest selected by the build environment.
execute_process(COMMAND west list -f "{abspath}"
  WORKING_DIRECTORY "$ENV{ZEPHYR_BASE}"
  OUTPUT_VARIABLE _west_paths OUTPUT_STRIP_TRAILING_WHITESPACE
  RESULT_VARIABLE _west_status)
if(NOT _west_status EQUAL 0)
  message(FATAL_ERROR "Unable to enumerate pinned Zephyr modules")
endif()
string(REPLACE "\n" ";" _west_paths "${_west_paths}")
set(_modules "")
set(_hal_found FALSE)
foreach(_path IN LISTS _west_paths)
  if(_path MATCHES "/modules/hal/espressif/?$")
    list(APPEND _modules "${CMAKE_CURRENT_SOURCE_DIR}/vendor/hal-espressif")
    set(_hal_found TRUE)
  elseif(EXISTS "${_path}/zephyr/module.yml" OR
         (EXISTS "${_path}/zephyr/CMakeLists.txt" AND EXISTS "${_path}/zephyr/Kconfig"))
    list(APPEND _modules "${_path}")
  endif()
endforeach()
if(NOT _hal_found)
  message(FATAL_ERROR "Pinned Espressif HAL not found in West manifest")
endif()
set(ZEPHYR_MODULES "${_modules}" CACHE STRING "Pinned West modules with staged RF libraries" FORCE)
# After Zephyr discovers its modules, use its original verifier against the
# isolated manifest. The project include runs before Zephyr adds drivers.
set(CMAKE_PROJECT_Zephyr-Kernel_INCLUDE "${CMAKE_CURRENT_SOURCE_DIR}/west-verify.cmake")
find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(supermini_monitor)
target_sources(app PRIVATE src/main.c)
