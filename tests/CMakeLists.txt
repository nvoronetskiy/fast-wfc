# -----------------------------------------------------------------------------
# wfc_tests - unit tests (GLOB, IDE structure = disk structure)
# Catch2 from vcpkg only
# -----------------------------------------------------------------------------

find_package(Catch2 CONFIG REQUIRED)

file(GLOB WFC_TESTS_CPP "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp")

add_executable(wfc_tests ${WFC_TESTS_CPP})

# IDE: structure matches disk
source_group(TREE ${CMAKE_SOURCE_DIR} PREFIX "" FILES ${WFC_TESTS_CPP})

target_link_libraries(wfc_tests PRIVATE
  fastwfc_helpers
  Catch2::Catch2WithMain
)

target_include_directories(wfc_tests PRIVATE
  ${CMAKE_SOURCE_DIR}/src
  ${CMAKE_SOURCE_DIR}/src/fastwfc
  ${CMAKE_SOURCE_DIR}/src/fastwfc_helpers
)

include(CTest)
add_test(NAME wfc_tests COMMAND wfc_tests)
