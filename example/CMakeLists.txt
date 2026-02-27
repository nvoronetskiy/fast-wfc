# -----------------------------------------------------------------------------
# wfc_demo - demo application (rapidxml, stb from vcpkg)
# -----------------------------------------------------------------------------

find_package(Stb REQUIRED)  # Only reached if Stb was found in root
# rapidxml: header-only, no CMake config in vcpkg
find_path(RAPIDXML_INCLUDE_DIR NAMES rapidxml.hpp PATH_SUFFIXES rapidxml)
if(RAPIDXML_INCLUDE_DIR)
  get_filename_component(RAPIDXML_INCLUDE_DIR "${RAPIDXML_INCLUDE_DIR}/.." ABSOLUTE)
endif()
if(NOT RAPIDXML_INCLUDE_DIR)
  message(FATAL_ERROR "rapidxml not found. Install via vcpkg (manifest mode).")
endif()

add_executable(wfc_demo src/lib/main.cpp)

target_link_libraries(wfc_demo PRIVATE fastwfc)
target_include_directories(wfc_demo PRIVATE
  ${CMAKE_SOURCE_DIR}/src
  ${Stb_INCLUDE_DIR}
  ${RAPIDXML_INCLUDE_DIR}
)

# Results go here when running from example/
if(NOT EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/results)
  file(MAKE_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/results)
endif()
