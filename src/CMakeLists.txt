# -----------------------------------------------------------------------------
# fastwfc - core library
# -----------------------------------------------------------------------------

find_package(Immer CONFIG REQUIRED)
# immer: for future backtracking (persistent data structures)

file(GLOB_RECURSE FASTWFC_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/fastwfc/*.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/fastwfc/*.hpp")

add_library(fastwfc STATIC ${FASTWFC_SOURCES})

if(Immer_FOUND)
  target_link_libraries(fastwfc PUBLIC immer)
endif()

source_group(TREE ${CMAKE_SOURCE_DIR} PREFIX "" FILES ${FASTWFC_SOURCES})

target_include_directories(fastwfc
  PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
  PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/fastwfc)

set_target_properties(fastwfc PROPERTIES OUTPUT_NAME fastwfc)

install(TARGETS fastwfc EXPORT FastWFCConfig
  ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR})

install(DIRECTORY fastwfc/ DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/fastwfc FILES_MATCHING PATTERN "*.hpp")

# -----------------------------------------------------------------------------
# fastwfc_helpers - rectangular lattice, quad propagators, bitmap I/O
# -----------------------------------------------------------------------------

find_package(Stb REQUIRED)
find_package(nlohmann_json CONFIG REQUIRED)
string(REPLACE "\\" "/" _repo_root "${CMAKE_SOURCE_DIR}")
add_library(fastwfc_helpers STATIC
  fastwfc_helpers/bitmap_io.cpp
  fastwfc_helpers/debug_visualization.cpp
  fastwfc_helpers/output_dir.cpp
  fastwfc_helpers/pattern_extractor.cpp
  fastwfc_helpers/hexagonal.cpp
  fastwfc_helpers/map_renderer.cpp
)
target_compile_definitions(fastwfc_helpers PRIVATE "REPO_ROOT=\"${_repo_root}\"")
target_include_directories(fastwfc_helpers
  PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
  PRIVATE ${Stb_INCLUDE_DIR})
target_link_libraries(fastwfc_helpers PUBLIC fastwfc nlohmann_json::nlohmann_json)
