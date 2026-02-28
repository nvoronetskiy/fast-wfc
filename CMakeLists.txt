cmake_minimum_required(VERSION 3.14)
project(fastwfc VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(DEFAULT_BUILD_TYPE "Release")

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  message(STATUS "Setting build type to '${DEFAULT_BUILD_TYPE}'")
  set(CMAKE_BUILD_TYPE "${DEFAULT_BUILD_TYPE}" CACHE STRING "" FORCE)
endif()

include(GNUInstallDirs)

# -----------------------------------------------------------------------------
# vcpkg (manifest mode) - all deps from vcpkg.json
# -----------------------------------------------------------------------------
# cmake -B build -DCMAKE_TOOLCHAIN_FILE=<vcpkg>/scripts/buildsystems/vcpkg.cmake

# -----------------------------------------------------------------------------
# Output directories: lib / bin
# -----------------------------------------------------------------------------
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)

# -----------------------------------------------------------------------------
# Library
# -----------------------------------------------------------------------------
add_subdirectory(src)

# Examples
add_subdirectory(examples)

# Tests
add_subdirectory(tests)

# -----------------------------------------------------------------------------
# Install / Export
# -----------------------------------------------------------------------------
install(EXPORT FastWFCConfig
  FILE FastWFCConfig.cmake
  NAMESPACE FastWFC::
  DESTINATION share/fastwfc/cmake)
export(TARGETS fastwfc FILE FastWFCConfig.cmake NAMESPACE FastWFC::)

# -----------------------------------------------------------------------------
# Testing
# -----------------------------------------------------------------------------
enable_testing()
